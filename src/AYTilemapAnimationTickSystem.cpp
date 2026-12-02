// AYTilemapAnimationTickSystem.cpp — CM-3 (2026-08-11) shell, filled
// CM-5 (2026-08-12): drives the per-path animation runtime with the
// wall clock (QPC). One ensure() per tilemap path (the runtime's per-path
// cache), then one tick() per entity — tick() is a no-op for the second
// entity on the same path in the same frame (deltaUs == 0), so shared
// tilemaps advance once regardless of entity count.

#include "AYEntity/TilemapAnimationTickSystem.h"

#include "AYEntity.h"
#include "AYEntity/TilemapAnimationRuntime.h"
#include "AYEntity/World.h"

#include "AYEntity/components/TilemapComponent.h"
#include "AYEntity/components/TransformComponent.h"

#include <AYResource/assetsDefs/ITilemap.h>
#include <AYResource/AssetPath.h>
#include <AYCore.h>
#include <unordered_set>
#include <AYResource/ResourceManager.h>

namespace ayt::entity
{

void TilemapAnimationTickSystem::onUpdate(float /*dt*/)
{
    const int64_t nowUs = static_cast<int64_t>(ayt::performanceNowUs());
    TilemapAnimationRuntime& runtime = TilemapAnimationRuntime::instance();
    World& world = World::instance();

    std::unordered_set<std::string> visited;
    for (Entity* entity : world.query<Transform, TilemapComponent>()) {
        if (entity == nullptr) {
            continue;
        }
        TilemapComponent* tm = entity->getComponent<TilemapComponent>();
        if (tm == nullptr || !tm->isValid()) {
            continue;
        }

        if (!visited.insert(tm->tilemapPath).second) continue;
        const auto assetPath = ayt::resource::resolveAssetPath({}, tm->tilemapPath);
        auto tilemap = ayt::resource::ResourceManager::instance()
                           .load<ayt::resource::ITilemap>(assetPath);
        if (!tilemap) continue;
        auto* entry = runtime.ensure(tm->tilemapPath, *tilemap);
        if (!entry) continue;
        runtime.tick(*entry, nowUs);
    }
}

void registerTilemapAnimationTickSystem()
{
    World::instance().registerSystem<TilemapAnimationTickSystem>(
        TilemapAnimationTickSystem::kPriority);
}

} // namespace ayt::entity
