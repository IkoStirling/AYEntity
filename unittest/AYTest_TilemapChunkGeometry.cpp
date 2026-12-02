#include <AYEntity/TilemapChunkGeometry.h>
#include <AYEntity/TilemapVisibilityRuntime.h>
#include <AYResource/assetsImpl/TilemapAsset.h>
#include <AYMath/MathUtils.h>
#include <AYTest.h>

#include <limits>

using namespace ayt::entity;
using namespace ayt::resource;

TEST_SUITE(TilemapChunkGeometryTests)

TEST_CASE(VisibilityMapsCameraToChunkRange)
{
    const TilemapChunkRect full = visibleTilemapChunks(
        nullptr, 0.0f, 0.0f, 34u, 17u, 32.0f, 32.0f,
        16u, 16u, 0u);
    CHECK_INT_EQ(full.minChunkX, 0u);
    CHECK_INT_EQ(full.minChunkY, 0u);
    CHECK_INT_EQ(full.maxChunkX, 3u);
    CHECK_INT_EQ(full.maxChunkY, 2u);

    TilemapCameraVisibility camera;
    camera.valid = true;
    camera.minX = 512.0f;
    camera.maxX = 1024.0f;
    camera.minY = 0.0f;
    camera.maxY = 512.0f;
    const TilemapChunkRect exact = visibleTilemapChunks(
        &camera, 0.0f, 0.0f, 34u, 17u, 32.0f, 32.0f,
        16u, 16u, 0u);
    CHECK_INT_EQ(exact.minChunkX, 1u);
    CHECK_INT_EQ(exact.maxChunkX, 2u);
    CHECK_INT_EQ(exact.minChunkY, 0u);
    CHECK_INT_EQ(exact.maxChunkY, 1u);

    const TilemapChunkRect prefetched = visibleTilemapChunks(
        &camera, 0.0f, 0.0f, 34u, 17u, 32.0f, 32.0f,
        16u, 16u, 1u);
    CHECK_INT_EQ(prefetched.minChunkX, 0u);
    CHECK_INT_EQ(prefetched.maxChunkX, 3u);
    CHECK_INT_EQ(prefetched.minChunkY, 0u);
    CHECK_INT_EQ(prefetched.maxChunkY, 2u);
}

TEST_CASE(VisibilityOutsideFiniteMapIsEmpty)
{
    TilemapCameraVisibility camera;
    camera.valid = true;
    camera.minX = 5000.0f;
    camera.maxX = 5100.0f;
    camera.minY = 5000.0f;
    camera.maxY = 5100.0f;
    CHECK_TRUE(visibleTilemapChunks(
        &camera, 0.0f, 0.0f, 4u, 4u, 16.0f, 16.0f,
        2u, 2u, 1u).empty());
}

TEST_CASE(WorldLitChunkUsesConservativePerspectiveFrustum)
{
    const ayt::math::Float4x4 view = ayt::math::lh::lookAt(
        ayt::math::FVector3(0.0f, 0.0f, -5.0f),
        ayt::math::FVector3(0.0f, 0.0f, 0.0f),
        ayt::math::FVector3(0.0f, 1.0f, 0.0f));
    const ayt::math::Float4x4 projection = ayt::math::lh::perspective(
        ayt::math::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);

    CHECK_TRUE(tilemapChunkIntersectsFrustum(
        view, projection, ayt::math::Float4x4::identity(),
        -1.0f, -1.0f, 1.0f, 1.0f));

    ayt::math::Float4x4 outside = ayt::math::Float4x4::identity();
    outside.row[0].w = 1000.0f;
    CHECK_FALSE(tilemapChunkIntersectsFrustum(
        view, projection, outside, -1.0f, -1.0f, 1.0f, 1.0f));

    ayt::math::Float4x4 behind = ayt::math::Float4x4::identity();
    behind.row[2].w = -10.0f;
    CHECK_FALSE(tilemapChunkIntersectsFrustum(
        view, projection, behind, -1.0f, -1.0f, 1.0f, 1.0f));

    ayt::math::Float4x4 beyondFar = ayt::math::Float4x4::identity();
    beyondFar.row[2].w = 200.0f;
    CHECK_FALSE(tilemapChunkIntersectsFrustum(
        view, projection, beyondFar, -1.0f, -1.0f, 1.0f, 1.0f));

    ayt::math::Float4x4 invalidView = view;
    invalidView.row[0].x = std::numeric_limits<float>::quiet_NaN();
    CHECK_TRUE(tilemapChunkIntersectsFrustum(
        invalidView, projection, ayt::math::Float4x4::identity(),
        -1.0f, -1.0f, 1.0f, 1.0f));
}

TEST_CASE(ChunkGeometryBatchesCellsAndBakesAtlasUv)
{
    TilemapAsset map;
    map.create(2u, 3u, 32u, 16u,
               TilemapPackMode::Narrow16, 5u, nullptr, 0u);
    CHECK_TRUE(map.isLoaded());
    AtlasGridDesc atlas;
    atlas.tilesPerRow = 8u;
    atlas.tilesPerColumn = 4u;
    atlas.tileWidthTexels = 32u;
    atlas.tileHeightTexels = 16u;
    TilemapChunkGeometry geometry = buildTilemapChunkGeometry(
        map, 0u, 0u, 2u, 3u, atlas);
    CHECK_INT_EQ(geometry.cells, 6u);
    CHECK_INT_EQ(static_cast<uint32_t>(geometry.vertices.size()), 24u);
    CHECK_INT_EQ(static_cast<uint32_t>(geometry.indices.size()), 36u);
    CHECK_FLOAT_EQ(geometry.vertices[0].x, 0.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[0].y, 0.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].x, 32.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].y, 16.0f, 1e-6f);
    // Dense atlas UVs retain AY2D's half-texel inset.
    CHECK_FLOAT_EQ(geometry.vertices[0].u, 5.0f / 8.0f + 0.5f / 256.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[0].v, 1.0f / 4.0f - 0.5f / 64.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].u, 6.0f / 8.0f - 0.5f / 256.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].v, 0.5f / 64.0f, 1e-6f);
    for (size_t corner = 0; corner < 4; ++corner) {
        const auto& vertex = geometry.vertices[corner];
        CHECK_FLOAT_EQ(vertex.uMin, 5.0f / 8.0f + 0.5f / 256.0f, 1e-6f);
        CHECK_FLOAT_EQ(vertex.vMin, 0.5f / 64.0f, 1e-6f);
        CHECK_FLOAT_EQ(vertex.uMax, 6.0f / 8.0f - 0.5f / 256.0f, 1e-6f);
        CHECK_FLOAT_EQ(vertex.vMax, 1.0f / 4.0f - 0.5f / 64.0f, 1e-6f);
    }
    CHECK_INT_EQ(geometry.indices[0], 0u);
    CHECK_INT_EQ(geometry.indices[5], 3u);
    CHECK_INT_EQ(geometry.indices[6], 4u);
}

TEST_CASE(FormalAtlasUsesIndependentTexelSizeAndGutter)
{
    TilemapAsset map;
    map.create(1u, 1u, 64u, 48u,
               TilemapPackMode::Narrow16, 5u, nullptr, 0u);
    AtlasGridDesc atlas;
    atlas.tilesPerRow = 8u;
    atlas.tilesPerColumn = 4u;
    atlas.tileWidthTexels = 32u;
    atlas.tileHeightTexels = 16u;
    atlas.atlasWidthTexels = 256u;
    atlas.atlasHeightTexels = 64u;
    atlas.gutter = 1u;

    const TilemapChunkGeometry geometry = buildTilemapChunkGeometry(
        map, 0u, 0u, 1u, 1u, atlas);
    CHECK_INT_EQ(geometry.cells, 1u);
    CHECK_FLOAT_EQ(geometry.vertices[0].x, 0.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].x, 64.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].y, 48.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[0].u,
                   5.0f / 8.0f + 1.5f / 256.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[0].v,
                   1.0f / 4.0f - 1.5f / 64.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].u,
                   6.0f / 8.0f - 1.5f / 256.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].v,
                   1.5f / 64.0f, 1e-6f);
}

TEST_CASE(V3GeometryUsesLayerSourceRectAndTintBatches)
{
    TilemapAsset map;
    map.create(2u, 1u, 16u, 16u,
               TilemapPackMode::Narrow16, 0u, nullptr, 0u);
    const UInt32 bottom[] = {2u, 3u};
    const UInt32 top[] = {3u, 2u};
    CHECK_TRUE(map.setLayer(0u, true, bottom, 2u));
    CHECK_TRUE(map.setLayer(1u, true, top, 2u));
    CHECK_TRUE(map.addAtlasSource(7u, "sheet.png", 64u, 32u));
    CHECK_TRUE(map.addTileVisual({2u, 7u, 16u, 0u, 16u, 16u,
                                  0xff0000ffu}));
    CHECK_TRUE(map.addTileVisual({3u, 7u, 32u, 16u, 16u, 16u,
                                  0xffffffffu}));

    const std::vector<TilemapChunkBatch> batches = buildTilemapChunkBatches(
        map, 1u, 0u, 0u, 2u, 1u);
    CHECK_INT_EQ(static_cast<uint32_t>(batches.size()), 2u);
    CHECK_INT_EQ(batches[0].atlasId, 7u);
    CHECK_INT_EQ(batches[0].tintRgba, 0xffffffffu);
    CHECK_INT_EQ(batches[0].geometry.cells, 1u);
    CHECK_FLOAT_EQ(batches[0].geometry.vertices[0].u, 32.5f / 64.0f, 1e-6f);
    CHECK_FLOAT_EQ(batches[0].geometry.vertices[0].v, 31.5f / 32.0f, 1e-6f);
    CHECK_FLOAT_EQ(batches[0].geometry.vertices[2].v, 16.5f / 32.0f, 1e-6f);
    for (const auto& vertex : batches[0].geometry.vertices) {
        CHECK_FLOAT_EQ(vertex.uMin, 32.5f / 64.0f, 1e-6f);
        CHECK_FLOAT_EQ(vertex.vMin, 16.5f / 32.0f, 1e-6f);
        CHECK_FLOAT_EQ(vertex.uMax, 47.5f / 64.0f, 1e-6f);
        CHECK_FLOAT_EQ(vertex.vMax, 31.5f / 32.0f, 1e-6f);
    }
    CHECK_INT_EQ(batches[1].tintRgba, 0xff0000ffu);
    CHECK_FLOAT_EQ(batches[1].geometry.vertices[0].x, 16.0f, 1e-6f);
}

TEST_CASE(Full64By64ShadowChunkUsesTheLastUint16Vertex)
{
    TilemapAsset map;
    map.create(64u, 64u, 16u, 16u,
               TilemapPackMode::Narrow16, 0u, nullptr, 0u);
    const std::vector<UInt8> masks(64u * 64u, 0x0fu);
    CHECK_TRUE(map.setShadowData(0x00000080u, masks.data(), static_cast<UInt32>(masks.size())));
    const auto geometry = buildTilemapShadowGeometry(map, 0u, 0u, 64u, 64u);
    CHECK_INT_EQ(geometry.cells, 64u * 64u * 4u);
    CHECK_INT_EQ(geometry.vertices.size(), 65536u);
    CHECK_INT_EQ(geometry.indices.size(), 98304u);
    if (!geometry.indices.empty()) CHECK_INT_EQ(geometry.indices.back(), 65535u);
}

TEST_CASE(V3ShadowGeometryUsesSemanticQuadrants)
{
    TilemapAsset map;
    map.create(1u, 1u, 16u, 8u,
               TilemapPackMode::Narrow16, 0u, nullptr, 0u);
    const UInt8 mask = 0x09u; // top-left + bottom-right
    CHECK_TRUE(map.setShadowData(0x00000080u, &mask, 1u));
    const TilemapChunkGeometry geometry = buildTilemapShadowGeometry(
        map, 0u, 0u, 1u, 1u);
    CHECK_INT_EQ(geometry.cells, 2u);
    CHECK_INT_EQ(static_cast<uint32_t>(geometry.vertices.size()), 8u);
    CHECK_FLOAT_EQ(geometry.vertices[0].x, 0.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[0].y, 4.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].x, 8.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[2].y, 8.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[4].x, 8.0f, 1e-6f);
    CHECK_FLOAT_EQ(geometry.vertices[4].y, 0.0f, 1e-6f);
}

TEST_SUITE_END
