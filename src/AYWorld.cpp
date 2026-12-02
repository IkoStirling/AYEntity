// AYWorld.cpp - World implementation

#include <AYEntity/World.h>
#include <AYEntity/EntityImpl.h>
#include <AYEntity/WorldLifecycle.h>
#include <AYEntity/EntitySimulationDriver.h>
#include <AYEntity/components/SimTransformComponent.h>
#include <AYEntity/components/DetSimTransformComponent.h>
#include <AYEntity/DeterministicSystem.h>
#include <stdexcept>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>
#include <cmath>

namespace ayt::entity
{

namespace {

World* g_activeWorld = nullptr;
thread_local World* g_presentationWorld = nullptr;

class PresentationWorldScope {
public:
    explicit PresentationWorldScope(World& world)
        : _previous(std::exchange(g_presentationWorld, &world)) {}
    ~PresentationWorldScope() { g_presentationWorld = _previous; }

private:
    World* _previous;
};

} // namespace

World::World() {
    _connectedSpaces._ownerCheck.owner = this;
    _connectedSpaces._ownerCheck.occupied = [](const World& world, SpaceRegionId region) {
        return std::any_of(world._liveEntityIds.begin(),world._liveEntityIds.end(),[&](uint32_t id) {
            const auto* entity = world.findEntity(id);
            return entity && entity->isSpatial() && entity->effectiveSpaceRegion() == region;
        });
    };
}

World::~World() {
    // If this World was still the active redirect target (e.g. Scene deleted
    // without SceneManager::setCurrent first), drop the dangling pointer.
    if (g_activeWorld == this) {
        g_activeWorld = nullptr;
    }
    shutdown();
}

World& World::processWorld() {
    // MSVC cannot emit a function-local `static World` when the default
    // ctor is private (helper is outside the class). Heap singleton is
    // equivalent for the process-wide World.
    static World* world = nullptr;
    if (world == nullptr) {
        world = new World();
    }
    return *world;
}

World& World::instance() {
    if (g_presentationWorld) return *g_presentationWorld;
    return g_activeWorld ? *g_activeWorld : processWorld();
}

void World::setActiveWorld(World* world) noexcept
{
    g_activeWorld = world;
}

World* World::activeWorld() noexcept
{
    return g_activeWorld;
}

bool World::initialize() {
    if (_initialized) return true;
    _presentationAlpha = 1.f;
    _initialized = true;
    ::printf("[World] Initialized\n");
    return true;
}

void World::shutdown() {
    if (!_initialized) return;
    // The optional Host binding seals healthy recordings and releases its
    // session while registered state and ownership are still valid.
    if (auto* observer = std::exchange(_hostedSimulationObserver, nullptr))
        observer->worldShutdown(*this);
    _deterministicOwner = nullptr;

    // Integrations release World-owned state before systems disappear. The
    // callback registry belongs to AYEntityCore and therefore keeps World
    // independent of renderer, physics, scripting, and networking libraries.
    notifyWorldBeforeShutdown(*this);

    // F7 — call removeAllComponents BEFORE onDetachFromWorld so each
    // entity's per-type storages can drop the (id → T*) entry. After
    // detach _world is null and SparseSet._dense would keep a
    // dangling pointer that the next query<T>() dereferences.
    for (uint32_t id : _liveEntityIds) {
        if (auto* entity = findEntity(id)) {
            entity->removeAllComponents();
            entity->onDetachFromWorld();
        }
    }

    _entities.clear();
    _liveEntityIds.clear();
    _entityPool.clear();
    _entityNameMap.clear();
    _componentStorages.clear();
    _systems.clear();
    _connectedSpaces = {};
    _nextEntityId = 1;
    ++_contentGeneration;
    _initialized = false;

    // Shared EntityHandlePool must not be wiped by Scene-owned Worlds —
    // another World (fallback or Edit) may still hold live handles (LM-1).
    if (this == &processWorld()) {
        EntityHandlePool::instance().reset();
    }

    ::printf("[World] Shutdown\n");
}

void World::update(float dt) {
    updatePresentation(dt, 1.0f);
}

void World::beginSimulationStep() {
    // Snapshot once per fixed tick, before any Sim system writes. This makes
    // interpolation independent of how many Sim systems touch the component.
    if (auto* storage = getStorage<SimTransformComponent>()) {
        for (SimTransformComponent* transform : storage->getDense()) {
            if (transform != nullptr) transform->beginSimulationStep();
        }
    }

    if (auto* storage = getStorage<DetSimTransformComponent>()) {
        for (auto* transform : storage->getDense()) {
            if (transform != nullptr) transform->beginSimulationStep();
        }
    }
}

void World::fixedUpdate(float fixedDt) {
    if (_deterministicOwner) throw std::logic_error("Session owns World Sim execution");
    beginSimulationStep();
    updateLane(SystemLane::Sim, fixedDt);
}

void World::fixedUpdate(math::DetFloat32 fixedDt) {
    if (_deterministicOwner) throw std::logic_error("Session owns World Sim execution");
    if (!fixedDt.isFinite() || !(fixedDt > math::DetFloat32{})) {
        throw std::invalid_argument("Deterministic World dt must be finite and positive");
    }
    beginSimulationStep();
    for (auto& system : _systems) {
        if (system->getLane() != SystemLane::Sim) continue;
        system->startOnce();
        if (auto* deterministic = dynamic_cast<IDeterministicSystem*>(system.get())) {
            deterministic->onDeterministicUpdate(fixedDt);
        } else {
            system->onUpdate(fixedDt.toFloat());
        }
    }
}

void World::updatePresentation(float dt, float interpolationAlpha) {
    const PresentationWorldScope executingWorld(*this);
    if (!std::isfinite(interpolationAlpha)) interpolationAlpha = 0.f;
    if (interpolationAlpha < 0.0f) interpolationAlpha = 0.0f;
    if (interpolationAlpha > 1.0f) interpolationAlpha = 1.0f;
    _presentationAlpha = interpolationAlpha;

    // Bridge must publish float transforms before presentation systems submit
    // render work for this frame.
    updateLane(SystemLane::Bridge, interpolationAlpha);
    updateLane(SystemLane::Present, dt);

    const auto presenting = _liveEntityIds;
    const auto generation = _contentGeneration;
    for (uint32_t id : presenting) {
        if (_contentGeneration != generation) break;
        if (auto* entity = findEntity(id); entity && entity->isValid()) entity->onUpdate(dt);
    }
}

void World::updateLane(SystemLane lane, float timeValue) {
    for (auto& system : _systems) {
        if (system->getLane() != lane) continue;
        system->startOnce();
        system->onUpdate(timeValue);
    }
}

Entity* World::createEntity() {
    if (_deterministicOwner) throw std::logic_error("Use session structural commands");
    return createEntityInternal();
}

Entity* World::createEntityInternal() {
    const uint32_t entityId = _nextEntityId;
    auto entity = std::unique_ptr<Entity>(new Entity());
    if (entityId >= _entityPool.size()) _entityPool.resize(static_cast<size_t>(entityId) + 1);
    _liveEntityIds.push_back(entityId);
    try {
        _entities.push_back(std::move(entity));
        _entityPool[entityId] = EntityHandlePool::instance().allocateScoped(entityId);
    } catch (...) {
        _liveEntityIds.pop_back();
        if (_entities.size() == entityId) _entities.pop_back();
        throw;
    }
    auto* created = _entities.back().get();
    created->onAttachToWorld(this, entityId);
    ++_nextEntityId;
    ::printf("[World] Created entity %u\n", entityId);

    return created;
}

void World::destroyEntity(Entity* e) {
    if (_deterministicOwner) throw std::logic_error("Use session structural commands");
    // After shutdown(), entity storage is freed. Callers may still hold
    // raw Entity* (EditorPlayRuntime clear* during ~dtor after tests call
    // World::shutdown). Must not touch e when the world is down.
    if (!_initialized || !e) return;
    const auto existing = std::find_if(_liveEntityIds.begin(), _liveEntityIds.end(),
        [this,e](uint32_t id) { return findEntity(id) == e; });
    if (existing == _liveEntityIds.end()) return;
    if (!e->isValid()) return;
    std::string error;
    if (!canDestroyEntity(e,&error)) throw std::logic_error(error);
    destroyEntityInternal(e);
}

void World::destroyEntityInternal(Entity* e) {
    std::vector<Entity*> removal;
    const auto collect = [&](const auto& self, Entity* item) -> void {
        for (auto* child : item->ownedEntities()) self(self, child);
        removal.push_back(item);
    };
    collect(collect, e);
    // Detach survivors before removing any ancestor that contributes to their world pose.
    for (auto* item : removal) {
        for (auto* child : item->spatialChildren()) {
            if (std::find(removal.begin(), removal.end(), child) != removal.end()) continue;
            std::string error;
            if (!child->setSpatialParent(nullptr, ReparentMode::KeepWorld, &error))
                throw std::logic_error(error);
        }
    }
    for (auto* item : removal) destroySingleEntity(item);
}

void World::destroySingleEntity(Entity* e) {
    uint32_t id = e->getId();

    // F7 — drop the entity's component storage entries BEFORE
    // onDetachFromWorld nulls _world. Without this the storages
    // would keep dangling T* pointers in their _dense arrays.
    e->removeAllComponents();
    e->onDetachFromWorld();

    if (id < _entityPool.size()) {
        EntityHandlePool::instance().release(_entityPool[id]);
    }
    const size_t entityIndex = static_cast<size_t>(id - 1u);
    if (entityIndex < _entities.size()
        && _entities[entityIndex].get() == e) {
        _entities[entityIndex].reset();
        _liveEntityIds.erase(std::lower_bound(_liveEntityIds.begin(),_liveEntityIds.end(),id));
    }

    ::printf("[World] Destroyed entity %u\n", id);
}

Entity* World::findEntity(const char* name) const {
    if (!name) return nullptr;
    auto it = _entityNameMap.find(name);
    return (it == _entityNameMap.end()) ? nullptr : findEntity(it->second.back());
}

Entity* World::findEntity(uint32_t id) const {
    if (id == INVALID_ID) return nullptr;
    const size_t entityIndex = static_cast<size_t>(id - 1u);
    return entityIndex < _entities.size() ? _entities[entityIndex].get() : nullptr;
}

std::vector<Entity*> World::getAllEntities() const {
    std::vector<Entity*> result;
    result.reserve(_liveEntityIds.size());
    for (uint32_t id : _liveEntityIds) {
        if (auto* entity = findEntity(id); entity && entity->isValid()) result.push_back(entity);
    }
    return result;
}

std::vector<Entity*> World::queryByNames(const std::vector<const char*>& componentNames) {
    std::vector<Entity*> result;
    for (uint32_t id : _liveEntityIds) {
        auto* entity = findEntity(id);
        if (!entity || !entity->isValid()) continue;
        bool match = true;
        for (const char* name : componentNames) {
            if (!entity->hasComponentByName(name)) {
                match = false;
                break;
            }
        }
        if (match) {
            result.push_back(entity);
        }
    }
    return result;
}

Entity* World::getEntityByHandle(const EntityHandle& handle) {
    if (handle.id == 0 || handle.id >= _entityPool.size()
        || _entityPool[handle.id] != handle) return nullptr;
    return findEntity(handle.id);
}

EntityHandle World::getEntityHandle(uint32_t id) {
    if (id >= _entityPool.size()) return EntityHandle{};
    return _entityPool[id];
}

int32_t World::getSystemPriorityAt(size_t index) const
{
    if (index >= _systems.size()) return 0;
    return _systems[index]->getPriority();
}

const char* World::getSystemNameAt(size_t index) const
{
    if (index >= _systems.size()) return "";
    return _systems[index]->getName();
}

SystemLane World::getSystemLaneAt(size_t index) const
{
    if (index >= _systems.size()) return SystemLane::Present;
    return _systems[index]->getLane();
}

ISystem* World::findSystemByName(const char* name) const
{
    if (!name) return nullptr;
    for (const auto& sys : _systems) {
        if (sys && sys->getName()
            && std::strcmp(sys->getName(), name) == 0) {
            return sys.get();
        }
    }
    return nullptr;
}

} // namespace ayt::entity
