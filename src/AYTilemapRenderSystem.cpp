#include "AYEntity/TilemapRenderSystem.h"

#include "AYEntity/2DUvMath.h"
#include "AYEntity.h"
#include "AYEntity/EntityModule.h"
#include "AYEntity/TilemapAnimationRuntime.h"
#include "AYEntity/TilemapChunkGeometry.h"
#include "AYEntity/TilemapVisibilityRuntime.h"
#include "detail/CameraVisibility.h"
#include "AYEntity/World.h"
#include "AYEntity/components/TilemapComponent.h"
#include "AYEntity/components/TransformComponent.h"
#include "AYRenderer/RendererSubSystem.h"
#include "AYRenderer/TilemapShaderSources.h"
#include <AYGameLoop.h>

#include <AYMath/MathTransform.h>
#include <AYResource/ResourceManager.h>
#include <AYResource/AssetPath.h>
#include <AYResource/assetsDefs/ITilemap.h>
#include <AYResource/assetsDefs/IAtlas.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace ayt::entity
{

namespace
{

uint32_t clampChunkDimension(int32_t value) noexcept
{
    if (value <= 0) return 16u;
    return std::min(64u, static_cast<uint32_t>(value));
}

uint32_t clampSamplingQuality(int32_t value) noexcept
{
    return value >= 0 && value <= 3 ? static_cast<uint32_t>(value) : 1u;
}

std::string legacyChunkKey(uint32_t layer, uint32_t x, uint32_t y)
{
    return "legacy/" + std::to_string(layer) + "/" + std::to_string(x) + "/" + std::to_string(y);
}

std::string v3ChunkKey(uint32_t layer, uint32_t x, uint32_t y,
                       uint32_t atlasId, uint32_t tintRgba)
{
    return "v3/" + std::to_string(layer) + "/"
         + std::to_string(x) + "/" + std::to_string(y) + "/"
         + std::to_string(atlasId) + "/" + std::to_string(tintRgba);
}

std::string v3GroupKey(uint32_t layer, uint32_t x, uint32_t y)
{
    return "v3/" + std::to_string(layer) + "/"
         + std::to_string(x) + "/" + std::to_string(y);
}

std::vector<std::pair<uint32_t, uint32_t>> animationDependencies(
    const ayt::resource::ITilemap& map, uint32_t layer,
    uint32_t beginCol, uint32_t beginRow, uint32_t endCol, uint32_t endRow,
    const TilemapAnimationRuntimeEntry* animation)
{
    std::vector<std::pair<uint32_t, uint32_t>> result;
    if (animation == nullptr || animation->table.empty()) return result;
    const uint16_t* narrow = map.getLayerTileIds16(layer);
    const uint32_t* wide = map.getLayerTileIds32(layer);
    const uint32_t count = map.getLayerTileIdCount(layer);
    for (uint32_t row = beginRow; row < endRow; ++row) {
        for (uint32_t col = beginCol; col < endCol; ++col) {
            const uint64_t index = static_cast<uint64_t>(row) * map.getCols() + col;
            if (index >= count) continue;
            const uint32_t id = narrow != nullptr ? narrow[index]
                : wide != nullptr ? wide[index] : 0u;
            if (id < animation->table.size() && !animation->table[id].empty()) {
                result.emplace_back(id, animation->resolved[id]);
            }
        }
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

bool animationDependenciesChanged(
    const std::vector<std::pair<uint32_t, uint32_t>>& dependencies,
    const TilemapAnimationRuntimeEntry* animation) noexcept
{
    if (animation == nullptr) return !dependencies.empty();
    for (const auto& [source, frame] : dependencies) {
        if (source >= animation->resolved.size()
            || animation->resolved[source] != frame) return true;
    }
    return false;
}

std::string shadowChunkKey(uint32_t x, uint32_t y)
{
    return "shadow/" + std::to_string(x) + "/" + std::to_string(y);
}

ayt::math::FVector4 unpackRgba(uint32_t rgba) noexcept
{
    constexpr float scale = 1.0f / 255.0f;
    return ayt::math::FVector4(
        static_cast<float>((rgba >> 24u) & 0xffu) * scale,
        static_cast<float>((rgba >> 16u) & 0xffu) * scale,
        static_cast<float>((rgba >> 8u) & 0xffu) * scale,
        static_cast<float>(rgba & 0xffu) * scale);
}

bool isAxisAlignedPositive(const Transform& transform) noexcept
{
    constexpr float epsilon = 1.0e-5f;
    return std::fabs(transform.rotation.x) <= epsilon
        && std::fabs(transform.rotation.y) <= epsilon
        && std::fabs(transform.rotation.z) <= epsilon
        && std::fabs(transform.rotation.w - 1.0f) <= epsilon
        && transform.scale.x > 0.0f && transform.scale.y > 0.0f;
}

const char* samplingSource(uint32_t quality) noexcept
{
    return ayt::render::tilemapChunkShaderSource(
        static_cast<ayt::render::TilemapSamplingQuality>(quality));
}

ayt::render::VertexLayoutDesc tilemapVertexLayout()
{
    using namespace ayt::render;
    auto layout = VertexLayoutDesc::position3TexCoord2();
    layout.add({VertexAttribute::Color0, 4, VertexComponentType::Float, false});
    return layout;
}

std::string cacheKey(const TilemapComponent& component,
                     uint32_t chunkCols, uint32_t chunkRows)
{
    return component.tilemapPath + "|" + component.atlasPath + "|"
         + component.atlasTexturePath + "|"
         + std::to_string(component.atlasTilesPerRow) + "x"
         + std::to_string(component.atlasTilesPerColumn) + "|"
         + std::to_string(chunkCols) + "x" + std::to_string(chunkRows);
}

ayt::render::RenderDomain2D renderDomainOf(
    const TilemapComponent& component) noexcept
{
    return component.isWorldLit() ? ayt::render::RenderDomain2D::WorldLit
                                  : ayt::render::RenderDomain2D::SceneOverlay;
}

std::string worldLitMaterialKey(const TilemapComponent& component,
                                uint32_t entityId,
                                const std::string& albedoPath)
{
    std::string key = "tilemap-world-lit\x1f";
    const auto append = [&key](const std::string& value) {
        key += value;
        key.push_back('\x1f');
    };
    append(albedoPath);
    append(component.normalTexturePath);
    append(component.roughnessTexturePath);
    append(component.emissiveTexturePath);
    // Surface scalars are mutable Inspector state, so one material is owned
    // per entity/map set and updated in place rather than cached per value.
    append(std::to_string(entityId));
    return key;
}

float finiteClamped(float value, float fallback, float minimum,
                    float maximum) noexcept
{
    return std::clamp(std::isfinite(value) ? value : fallback,
                      minimum, maximum);
}

} // namespace

void TilemapRenderSystem::onStart()
{
    // Visibility belongs to the active World frame. Drop a stale snapshot
    // left by a previously shut-down/test World; StreamingSystem republishes
    // before render on every production frame (priority 430 < 510).
    TilemapVisibilityRuntime::instance().clear();
    ayt::render::RendererSubSystem* rss =
        ayt::render::RendererSubSystem::findRegistered();
    if (rss == nullptr) {
        std::fprintf(stderr,
                     "[TilemapRenderSystem] RendererSubSystem not registered; "
                     "tilemap draws will not be submitted.\n");
        return;
    }
    World* owner = &World::instance();
    rss->addSceneBuilderForOwner(
        owner, [this, owner](ayt::render::RenderScene& scene) {
            if (&World::instance() == owner) buildRenderScene(scene);
        });
    _started = true;
}

void TilemapRenderSystem::buildRenderScene(ayt::render::RenderScene& scene)
{
    ++_frameIndex;
    _lastStats = {};
    _payloads.clear();

    ayt::render::RendererSubSystem* rss =
        ayt::render::RendererSubSystem::findRegistered();
    if (rss == nullptr) return;
    ayt::render::Renderer& renderer = rss->renderer();
    ayt::math::Float4x4 mainCameraView;
    ayt::math::Float4x4 mainCameraProjection;
    const bool haveMainCamera = renderer.mainCameraMatrices(
        mainCameraView, mainCameraProjection);

    struct ChunkDraw {
        ayt::render::DrawItem item;
        ayt::render::DrawPayload2D payload;
    };
    std::vector<ChunkDraw> draws;

    render::OverlayCamera2D hostCamera;
    const bool haveHostCamera = rss->activeViewportId()==0 && rss->overlayCamera2DOverride(hostCamera);
    const TilemapCameraVisibility visibility = scene.hasOverlayCamera2D() || haveHostCamera
        ? detail::cameraVisibility2D(scene,haveHostCamera ? &hostCamera : nullptr) : (rss->cameraViewports().empty()
            ? TilemapVisibilityRuntime::instance().current() : TilemapCameraVisibility{});
    World& world = World::instance();
    const float interpolationAlpha =
        ayt::game::GameLoop::instance().getInterpolationFactor();
    auto& resourceManager = ayt::resource::ResourceManager::instance();
    std::unordered_map<std::string, std::shared_ptr<ayt::resource::ITilemap>> tilemapsThisFrame;
    for (Entity* entity : world.query<Transform, TilemapComponent>()) {
        if (entity == nullptr) continue;
        Transform* transform = entity->getComponent<Transform>();
        TilemapComponent* component = entity->getComponent<TilemapComponent>();
        if (transform == nullptr || component == nullptr || !component->visible
            || !component->isValid()) {
            continue;
        }
        const ayt::render::RenderDomain2D renderDomain =
            renderDomainOf(*component);
        const bool worldLit =
            renderDomain == ayt::render::RenderDomain2D::WorldLit;
        const auto worldMatrix = entity->worldMatrix(interpolationAlpha);
        const auto region = entity->effectiveSpaceRegion();
        const uint32_t layer = static_cast<uint32_t>(component->layer) & 0x1Fu;
        if (!worldLit && visibility.valid
            && (visibility.layerMask & (1u << layer)) == 0u) {
            continue;
        }

        const uint32_t chunkCols = clampChunkDimension(component->chunkColumns);
        const uint32_t chunkRows = clampChunkDimension(component->chunkRows);
        CachedTilemapResources& resources =
            _cache[cacheKey(*component, chunkCols, chunkRows)];
        const auto [sample, firstUse] = tilemapsThisFrame.try_emplace(component->tilemapPath);
        if (firstUse) {
            const std::string tilemapPath =
                ayt::resource::resolveAssetPath({}, component->tilemapPath);
            sample->second = resourceManager.load<ayt::resource::ITilemap>(tilemapPath);
        }
        if (sample->second && resources.tilemap != sample->second) {
            for (auto& [key, chunk] : resources.chunks) {
                (void)key;
                if (chunk.mesh.isValid()) renderer.destroyMesh(chunk.mesh);
            }
            resources.chunks.clear();
            resources.authoredChunks.clear();
            resources.authoredAtlases.clear();
            resources.tilemap = sample->second;
        }
        if (!resources.tilemap) {
            if (_frameIndex <= 5u) {
                std::fprintf(stderr, "[TilemapRenderSystem] load<ITilemap> failed: '%s'\n",
                             component->tilemapPath.c_str());
            }
            continue;
        }

        const bool hasAuthoredVisuals = resources.tilemap->getAtlasCount() > 0u
            && resources.tilemap->getVisualCount() > 0u;

        if (!hasAuthoredVisuals && !component->atlasPath.empty()
            && !resources.atlas) {
            const std::string atlasPath =
                ayt::resource::resolveAssetPath({}, component->atlasPath);
            resources.atlas = ayt::resource::ResourceManager::instance()
                .load<ayt::resource::IAtlas>(atlasPath);
        }
        const std::string texturePath = resources.atlas
            ? resources.atlas->getTexturePath() : component->atlasTexturePath;
        const uint32_t quality = resources.atlas
            ? clampSamplingQuality(
                static_cast<int32_t>(resources.atlas->getFilter()))
            : clampSamplingQuality(component->samplingQuality);

        const auto resolveMaterial = [&] (
            const std::string& albedoPath, uint32_t samplingQuality,
            ayt::render::TextureHandle& overlayTexture,
            std::array<ayt::render::MaterialHandle, 4>& overlayMaterials) {
            ayt::render::MaterialHandle resolvedMaterial;
            if (!worldLit) {
                if (!overlayTexture.isValid() && !albedoPath.empty()) {
                    overlayTexture = renderer.loadTexture(albedoPath);
                }
                ayt::render::MaterialHandle& overlayMaterial =
                    overlayMaterials[samplingQuality];
                if (!overlayMaterial.isValid() && overlayTexture.isValid()) {
                    overlayMaterial = renderer.createMaterialFromPhoskia(
                        samplingSource(samplingQuality),
                        albedoPath + "#tilemap_chunk_q"
                            + std::to_string(samplingQuality));
                    if (overlayMaterial.isValid()) {
                        renderer.setMaterialTexture(
                            overlayMaterial, "albedoMap", overlayTexture);
                    }
                }
                return overlayTexture.isValid() ? overlayMaterial
                                                : resolvedMaterial;
            }
            const std::string surfaceKey = worldLitMaterialKey(
                *component, entity->getId(), albedoPath);
            CachedWorldLitMaterial& surface = _worldLitMaterials[surfaceKey];
            if (!surface.albedo.isValid() && !albedoPath.empty()) {
                surface.albedo = renderer.loadTexture(albedoPath, /*srgb=*/true);
            }
            const auto loadOptionalMap = [&](const std::string& path,
                                             ayt::render::TextureHandle& texture,
                                             bool srgb) {
                if (path.empty() || texture.isValid()) {
                    return true;
                }
                texture = renderer.loadTexture(path, srgb);
                if (!texture.isValid() && _frameIndex <= 5u) {
                    std::fprintf(stderr,
                                 "[TilemapRenderSystem] optional map load "
                                 "failed: '%s'\n", path.c_str());
                }
                return texture.isValid();
            };
            const bool optionalMapsReady =
                loadOptionalMap(component->normalTexturePath,
                                surface.normal, /*srgb=*/false)
                && loadOptionalMap(component->roughnessTexturePath,
                                   surface.roughness, /*srgb=*/false)
                && loadOptionalMap(component->emissiveTexturePath,
                                   surface.emissive, /*srgb=*/true);
            if (!surface.albedo.isValid() || !optionalMapsReady) {
                return resolvedMaterial;
            }
            if (!surface.material.isValid()) {
                ayt::render::Material2DDesc desc;
                desc.albedo = surface.albedo;
                desc.normal = surface.normal;
                desc.roughnessMap = surface.roughness;
                desc.emissiveMap = surface.emissive;
                desc.metallic = component->metallic;
                desc.roughness = component->roughness;
                desc.ambientOcclusion = component->ambientOcclusion;
                desc.emissiveStrength = component->emissiveStrength;
                desc.alphaCutoff = component->alphaCutoff;
                desc.alphaMode = ayt::render::Material2DAlphaMode::Cutout;
                desc.invertNormalY = component->invertNormalY;
                desc.doubleSided = true;
                surface.material = renderer.createMaterial2D(
                    desc, surfaceKey + "material");
            }
            if (!surface.material.isValid()) {
                return resolvedMaterial;
            }
            renderer.setMaterialFloat(
                surface.material, "metallic",
                finiteClamped(component->metallic, 0.0f, 0.0f, 1.0f));
            renderer.setMaterialFloat(
                surface.material, "roughness",
                finiteClamped(component->roughness, 0.75f, 0.045f, 1.0f));
            renderer.setMaterialFloat(
                surface.material, "ao",
                finiteClamped(component->ambientOcclusion, 1.0f, 0.0f, 1.0f));
            renderer.setMaterialFloat(
                surface.material, "normalYSign",
                component->invertNormalY ? -1.0f : 1.0f);
            const float emissive = finiteClamped(
                component->emissiveStrength, 0.0f, 0.0f, 64.0f);
            renderer.setMaterialVec3(surface.material, "emissive",
                                     emissive, emissive, emissive);
            renderer.setMaterialSurfaceProperties(
                surface.material,
                static_cast<int>(ayt::render::Material2DAlphaMode::Cutout),
                finiteClamped(component->alphaCutoff, 0.5f, 0.0f, 1.0f),
                /*doubleSided=*/true);
            return surface.material;
        };

        ayt::render::MaterialHandle legacyMaterial;
        if (!hasAuthoredVisuals) {
            legacyMaterial = resolveMaterial(
                texturePath, quality, resources.texture, resources.materials);
            if (!legacyMaterial.isValid()) continue;
        }

        const uint32_t cols = resources.tilemap->getCols();
        const uint32_t rows = resources.tilemap->getRows();
        const float tileW = static_cast<float>(resources.tilemap->getTileWidth());
        const float tileH = static_cast<float>(resources.tilemap->getTileHeight());
        if (cols == 0u || rows == 0u || tileW <= 0.0f || tileH <= 0.0f) continue;

        // Overlay uses its independent orthographic camera rectangle. WorldLit
        // starts from the finite map and rejects individual chunks against the
        // current perspective camera below; no authored main camera fails open.
        const TilemapCameraVisibility* cull =
            !worldLit && (!entity->spatialParent() && isAxisAlignedPositive(*transform))
                ? &visibility : nullptr;
        const uint32_t margin = component->prefetchMarginChunks > 0
            ? static_cast<uint32_t>(component->prefetchMarginChunks) : 0u;
        const TilemapChunkRect range = visibleTilemapChunks(
            cull, worldMatrix(0, 3), worldMatrix(1, 3), cols, rows,
            cull ? tileW * transform->scale.x : tileW,
            cull ? tileH * transform->scale.y : tileH,
            chunkCols, chunkRows, margin);
        if (range.empty()) continue;

        TilemapAnimationRuntimeEntry* animation =
            TilemapAnimationRuntime::instance().find(component->tilemapPath);
        const uint64_t animationRevision = animation == nullptr
            ? 0u : animation->revision;
        const std::vector<uint32_t>* resolved = animation == nullptr
            ? nullptr : &animation->resolved;
        const uint32_t atlasCols = resources.atlas
            ? resources.atlas->getTilesPerRow()
            : (component->atlasTilesPerRow > 0
                ? static_cast<uint32_t>(component->atlasTilesPerRow) : 1u);
        const uint32_t atlasRows = resources.atlas
            ? resources.atlas->getTilesPerColumn()
            : (component->atlasTilesPerColumn > 0
                ? static_cast<uint32_t>(component->atlasTilesPerColumn) : 1u);
        AtlasGridDesc atlasGrid;
        atlasGrid.tilesPerRow = atlasCols;
        atlasGrid.tilesPerColumn = atlasRows;
        atlasGrid.tileWidthTexels = resources.atlas
            ? resources.atlas->getTileWidth()
            : resources.tilemap->getTileWidth();
        atlasGrid.tileHeightTexels = resources.atlas
            ? resources.atlas->getTileHeight()
            : resources.tilemap->getTileHeight();
        atlasGrid.atlasWidthTexels = resources.atlas
            ? resources.atlas->getAtlasWidth()
            : atlasGrid.tileWidthTexels * atlasCols;
        atlasGrid.atlasHeightTexels = resources.atlas
            ? resources.atlas->getAtlasHeight()
            : atlasGrid.tileHeightTexels * atlasRows;
        atlasGrid.gutter = resources.atlas ? resources.atlas->getGutter() : 0u;
        const float atlasWidth = static_cast<float>(atlasGrid.atlasWidthTexels);
        const float atlasHeight = static_cast<float>(atlasGrid.atlasHeightTexels);

        for (uint32_t chunkY = range.minChunkY;
             chunkY < range.maxChunkY; ++chunkY) {
            for (uint32_t chunkX = range.minChunkX;
                 chunkX < range.maxChunkX; ++chunkX) {
                const uint32_t beginCol = chunkX * chunkCols;
                const uint32_t beginRow = chunkY * chunkRows;
                const uint32_t endCol = std::min(cols, beginCol + chunkCols);
                const uint32_t endRow = std::min(rows, beginRow + chunkRows);
                if (worldLit && haveMainCamera) {
                    const float marginX = static_cast<float>(margin)
                                        * static_cast<float>(chunkCols) * tileW;
                    const float marginY = static_cast<float>(margin)
                                        * static_cast<float>(chunkRows) * tileH;
                    if (!tilemapChunkIntersectsFrustum(
                            mainCameraView, mainCameraProjection, worldMatrix,
                            static_cast<float>(beginCol) * tileW - marginX,
                            static_cast<float>(beginRow) * tileH - marginY,
                            static_cast<float>(endCol) * tileW + marginX,
                            static_cast<float>(endRow) * tileH + marginY)) {
                        continue;
                    }
                }

                ++_lastStats.visibleChunks;
                if (hasAuthoredVisuals) {
                    const auto* atlasEntries = resources.tilemap->getAtlasEntries();
                    const uint32_t atlasCount = resources.tilemap->getAtlasCount();
                    const uint32_t layerCount = resources.tilemap->getLayerCount();
                    for (uint32_t sourceLayer = 0u;
                         sourceLayer < layerCount; ++sourceLayer) {
                        if (!resources.tilemap->isLayerVisible(sourceLayer)) continue;
                        const std::string groupKey =
                            v3GroupKey(sourceLayer, chunkX, chunkY);
                        CachedAuthoredChunk& group =
                            resources.authoredChunks[groupKey];
                        const uint64_t definitionRevision =
                            animation ? animation->definitionRevision : 0;
                        bool rebuild = !group.ready
                            || group.animationDefinitionRevision != definitionRevision
                            || animationDependenciesChanged(
                                group.animationTiles, animation);
                        if (!rebuild) {
                            for (const CachedAuthoredBatch& batch : group.batches) {
                                const auto mesh = resources.chunks.find(batch.meshKey);
                                if (mesh == resources.chunks.end()
                                    || !mesh->second.mesh.isValid()) {
                                    rebuild = true;
                                    break;
                                }
                            }
                        }
                        if (rebuild) {
                            ++_lastStats.authoredChunksBatched;
                            std::vector<TilemapChunkBatch> batches =
                                buildTilemapChunkBatches(
                                    *resources.tilemap, sourceLayer,
                                    beginCol, beginRow, endCol, endRow, resolved);
                            std::vector<CachedAuthoredBatch> nextBatches;
                            nextBatches.reserve(batches.size());
                            bool ready = true;
                            for (TilemapChunkBatch& batch : batches) {
                                const ayt::resource::TilemapAtlasEntry* atlasEntry = nullptr;
                                for (uint32_t i = 0u; i < atlasCount; ++i) {
                                    if (atlasEntries[i].atlasId == batch.atlasId) {
                                        atlasEntry = atlasEntries + i;
                                        break;
                                    }
                                }
                                if (atlasEntry == nullptr
                                    || atlasEntry->sourcePath == nullptr) {
                                    ready = false;
                                    continue;
                                }
                                auto& atlasGpu = resources.authoredAtlases[batch.atlasId];
                                if (!resolveMaterial(atlasEntry->sourcePath, quality,
                                                     atlasGpu.texture,
                                                     atlasGpu.materials).isValid()) {
                                    ready = false;
                                    continue;
                                }
                                const std::string key = v3ChunkKey(
                                    sourceLayer, chunkX, chunkY,
                                    batch.atlasId, batch.tintRgba);
                                CachedChunkMesh& cached = resources.chunks[key];
                                if (cached.mesh.isValid()) renderer.destroyMesh(cached.mesh);
                                _lastStats.cellsVisited += batch.geometry.cells;
                                cached.mesh = {};
                                if (!batch.geometry.vertices.empty()
                                    && !batch.geometry.indices.empty()) {
                                    cached.mesh = renderer.createMesh(
                                        batch.geometry.vertices.data(),
                                        static_cast<uint32_t>(batch.geometry.vertices.size()),
                                        tilemapVertexLayout(),
                                        batch.geometry.indices.data(),
                                        static_cast<uint32_t>(batch.geometry.indices.size()));
                                }
                                cached.animationRevision = animationRevision;
                                cached.lastUsedFrame = _frameIndex;
                                cached.authoredGroupKey = groupKey;
                                ++_lastStats.chunkMeshesBuilt;
                                if (!cached.mesh.isValid()) {
                                    ready = false;
                                    continue;
                                }
                                nextBatches.push_back({key, atlasEntry->sourcePath,
                                    batch.atlasId, batch.tintRgba,
                                    batch.atlasWidth, batch.atlasHeight});
                            }
                            for (const CachedAuthoredBatch& old : group.batches) {
                                const auto stillUsed = std::find_if(
                                    nextBatches.begin(), nextBatches.end(),
                                    [&old](const CachedAuthoredBatch& current) {
                                        return current.meshKey == old.meshKey;
                                    });
                                if (stillUsed == nextBatches.end()) {
                                    const auto stale = resources.chunks.find(old.meshKey);
                                    if (stale != resources.chunks.end()) {
                                        if (stale->second.mesh.isValid())
                                            renderer.destroyMesh(stale->second.mesh);
                                        resources.chunks.erase(stale);
                                    }
                                }
                            }
                            group.batches = std::move(nextBatches);
                            group.animationTiles = animationDependencies(
                                *resources.tilemap, sourceLayer,
                                beginCol, beginRow, endCol, endRow, animation);
                            group.animationDefinitionRevision = definitionRevision;
                            group.ready = ready;
                        }
                        group.lastUsedFrame = _frameIndex;
                        for (const CachedAuthoredBatch& batch : group.batches) {
                            auto mesh = resources.chunks.find(batch.meshKey);
                            if (mesh == resources.chunks.end()
                                || !mesh->second.mesh.isValid()) {
                                group.ready = false;
                                continue;
                            }
                            auto& atlasGpu = resources.authoredAtlases[batch.atlasId];
                            const ayt::render::MaterialHandle batchMaterial =
                                resolveMaterial(batch.texturePath, quality,
                                                atlasGpu.texture,
                                                atlasGpu.materials);
                            if (!batchMaterial.isValid()) {
                                group.ready = false;
                                continue;
                            }
                            mesh->second.lastUsedFrame = _frameIndex;
                            ChunkDraw draw;
                            draw.payload.sourceRectMin = {0.0f, 0.0f};
                            draw.payload.sourceRectMax = {1.0f, 1.0f};
                            const auto tint = unpackRgba(batch.tintRgba);
                            const float strength = tint.w;
                            draw.payload.tintRGBA = {
                                1.f + (tint.x - 1.f) * strength,
                                1.f + (tint.y - 1.f) * strength,
                                1.f + (tint.z - 1.f) * strength,
                                1.f};
                            draw.payload.atlasTexelSize = {
                                batch.atlasWidth > 0u
                                    ? 1.0f / static_cast<float>(batch.atlasWidth) : 0.0f,
                                batch.atlasHeight > 0u
                                    ? 1.0f / static_cast<float>(batch.atlasHeight) : 0.0f};
                            draw.payload.packedSortKey = drawSortKey(
                                component->layer,
                                component->sortingKey + static_cast<int32_t>(sourceLayer));
                            draw.payload.renderDomain = renderDomain;
                            draw.payload.uvMapping = ayt::render::UvMapping2D::BakedAtlas;
                            draw.payload.samplingQuality =
                                static_cast<ayt::render::TilemapSamplingQuality>(quality);
                            draw.item.mesh = mesh->second.mesh;
                            draw.item.material = batchMaterial;
                            draw.item.world = worldMatrix;
                            draw.item.spaceRegionId = region;
                            draw.item.shadowFlags = worldLit
                                ? ayt::render::makeShadowFlags(
                                    component->castShadow, /*receive=*/true)
                                : ayt::render::ShadowFlags::None;
                            draws.push_back(draw);
                        }
                    }
                } else {
                    for (uint32_t sourceLayer = 0;
                         sourceLayer < resources.tilemap->getLayerCount(); ++sourceLayer) {
                        if (!resources.tilemap->isLayerVisible(sourceLayer)) continue;
                        const std::string key = legacyChunkKey(sourceLayer, chunkX, chunkY);
                        CachedChunkMesh& cached = resources.chunks[key];
                        if (!cached.mesh.isValid()
                            || cached.animationRevision != animationRevision) {
                            if (cached.mesh.isValid()) renderer.destroyMesh(cached.mesh);
                            TilemapChunkGeometry geometry = buildTilemapChunkGeometry(
                                *resources.tilemap, beginCol, beginRow, endCol, endRow,
                                atlasGrid, resolved, sourceLayer);
                            _lastStats.cellsVisited += geometry.cells;
                            if (!geometry.vertices.empty() && !geometry.indices.empty()) {
                                cached.mesh = renderer.createMesh(
                                    geometry.vertices.data(),
                                    static_cast<uint32_t>(geometry.vertices.size()),
                                    tilemapVertexLayout(),
                                    geometry.indices.data(),
                                    static_cast<uint32_t>(geometry.indices.size()));
                            }
                            cached.animationRevision = animationRevision;
                            ++_lastStats.chunkMeshesBuilt;
                        }
                        cached.lastUsedFrame = _frameIndex;
                        if (cached.mesh.isValid()) {
                            ChunkDraw draw;
                            draw.payload.sourceRectMin = {0.0f, 0.0f};
                            draw.payload.sourceRectMax = {1.0f, 1.0f};
                            draw.payload.tintRGBA = {1.0f, 1.0f, 1.0f, 1.0f};
                            draw.payload.atlasTexelSize = {
                                atlasWidth > 0.0f ? 1.0f / atlasWidth : 0.0f,
                                atlasHeight > 0.0f ? 1.0f / atlasHeight : 0.0f};
                            draw.payload.packedSortKey = drawSortKey(
                                component->layer, component->sortingKey + static_cast<int32_t>(sourceLayer));
                            draw.payload.renderDomain = renderDomain;
                            draw.payload.uvMapping =
                                ayt::render::UvMapping2D::BakedAtlas;
                            draw.payload.samplingQuality =
                                static_cast<ayt::render::TilemapSamplingQuality>(quality);
                            draw.item.mesh = cached.mesh;
                            draw.item.material = legacyMaterial;
                            draw.item.world = worldMatrix;
                            draw.item.spaceRegionId = region;
                            draw.item.shadowFlags = worldLit
                                ? ayt::render::makeShadowFlags(
                                    component->castShadow, /*receive=*/true)
                                : ayt::render::ShadowFlags::None;
                            draws.push_back(draw);
                        }
                    }
                }

                if (resources.tilemap->getShadowMaskCount() > 0u) {
                    if (!resources.shadowMaterial.isValid()) {
                        resources.shadowMaterial =
                            renderer.createMaterialFromPhoskia(
                                ayt::render::kTilemapSemanticShadowPhoskiaSource,
                                component->tilemapPath + "#semantic_shadow");
                        if (resources.shadowMaterial.isValid()) {
                            renderer.setMaterialBlendMode(
                                resources.shadowMaterial,
                                ayt::render::BlendMode::Alpha);
                        }
                    }
                    const std::string key = shadowChunkKey(chunkX, chunkY);
                    CachedChunkMesh& cached = resources.chunks[key];
                    if (!cached.mesh.isValid()) {
                        TilemapChunkGeometry geometry =
                            buildTilemapShadowGeometry(
                                *resources.tilemap, beginCol, beginRow,
                                endCol, endRow);
                        _lastStats.cellsVisited += geometry.cells;
                        if (!geometry.vertices.empty()
                            && !geometry.indices.empty()) {
                            cached.mesh = renderer.createMesh(
                                geometry.vertices.data(),
                                static_cast<uint32_t>(geometry.vertices.size()),
                                tilemapVertexLayout(),
                                geometry.indices.data(),
                                static_cast<uint32_t>(geometry.indices.size()));
                        }
                        ++_lastStats.chunkMeshesBuilt;
                    }
                    cached.lastUsedFrame = _frameIndex;
                    if (cached.mesh.isValid()
                        && resources.shadowMaterial.isValid()) {
                        ChunkDraw draw;
                        draw.payload.sourceRectMin = {0.0f, 0.0f};
                        draw.payload.sourceRectMax = {1.0f, 1.0f};
                        draw.payload.tintRGBA = unpackRgba(
                            resources.tilemap->getShadowColorRgba());
                        draw.payload.atlasTexelSize = {0.0f, 0.0f};
                        draw.payload.packedSortKey = drawSortKey(
                            component->layer,
                            component->sortingKey + static_cast<int32_t>(
                                resources.tilemap->getLayerCount()));
                        draw.payload.renderDomain = worldLit
                            ? ayt::render::RenderDomain2D::WorldLitSemanticShadow
                            : renderDomain;
                        draw.payload.uvMapping =
                            ayt::render::UvMapping2D::BakedAtlas;
                        draw.payload.samplingQuality =
                            ayt::render::TilemapSamplingQuality::Linear;
                        draw.item.mesh = cached.mesh;
                        draw.item.material = resources.shadowMaterial;
                        draw.item.world = worldMatrix;
                        draw.item.spaceRegionId = region;
                        draw.item.shadowFlags = ayt::render::ShadowFlags::None;
                        draws.push_back(draw);
                    }
                }
            }
        }

        const uint32_t limit = component->residentChunkLimit > 0
            ? static_cast<uint32_t>(component->residentChunkLimit) : 256u;
        while (resources.chunks.size() > limit) {
            auto victim = resources.chunks.end();
            for (auto it = resources.chunks.begin(); it != resources.chunks.end(); ++it) {
                if (it->second.lastUsedFrame == _frameIndex) continue;
                if (victim == resources.chunks.end()
                    || it->second.lastUsedFrame < victim->second.lastUsedFrame) {
                    victim = it;
                }
            }
            if (victim == resources.chunks.end()) break;
            if (!victim->second.authoredGroupKey.empty()) {
                resources.authoredChunks.erase(
                    victim->second.authoredGroupKey);
            }
            renderer.destroyMesh(victim->second.mesh);
            resources.chunks.erase(victim);
            ++_lastStats.chunkMeshesEvicted;
        }
        // Empty authored chunks have no GPU mesh to participate in the LRU.
        // Keep their no-work cache bounded as the camera traverses the map.
        while (resources.authoredChunks.size() > limit) {
            auto victim = resources.authoredChunks.end();
            for (auto it = resources.authoredChunks.begin();
                 it != resources.authoredChunks.end(); ++it) {
                if (it->second.lastUsedFrame == _frameIndex) continue;
                if (victim == resources.authoredChunks.end()
                    || it->second.lastUsedFrame < victim->second.lastUsedFrame)
                    victim = it;
            }
            if (victim == resources.authoredChunks.end()) break;
            resources.authoredChunks.erase(victim);
        }
    }

    std::stable_sort(draws.begin(), draws.end(),
        [](const ChunkDraw& a, const ChunkDraw& b) {
            return a.payload.packedSortKey < b.payload.packedSortKey;
        });
    _payloads.reserve(draws.size());
    for (ChunkDraw& draw : draws) {
        _payloads.push_back(draw.payload);
        draw.item.payload = &_payloads.back();
        scene.add(draw.item);
    }
    _lastStats.drawItemsEmitted = static_cast<uint32_t>(draws.size());
    for (const auto& pair : _cache) {
        _lastStats.residentChunkMeshes +=
            static_cast<uint32_t>(pair.second.chunks.size());
    }
}

void registerTilemapRenderSystem()
{
    World::instance().registerSystem<TilemapRenderSystem>(
        TilemapRenderSystem::kPriority);
}

} // namespace ayt::entity
