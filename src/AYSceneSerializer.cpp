// AYSceneSerializer.cpp — P4-B .ayscene v0 save/load.

#include "AYEntity/SceneSerializer.h"
#include <AYEntity.h>
#include "AYEntity/ComponentFactory.h"
#include "AYEntity/ComponentRegistry.h"
#include "AYEntity/EntityImpl.h"
#include "AYEntity/World.h"
#include <AYEntity/CameraRuntime.h>
#include "AYEntity/ActorClassAsset.h"
#include "AYEntity/components/ActorInstanceComponent.h"

#include <AYSerializer.h>
#include <AYIO/File.h>
#include <AYMath/CoordinateConvention.h>

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstdio>

namespace ayt::entity
{
namespace
{

constexpr const char* kTypeField = "$type";
constexpr const char* kInstanceIdField = "$instanceId";
constexpr const char* kDisplayNameField = "$displayName";

void writeIdentity(ayt::serializer::ISerializer& s, const Entity& entity,
                   const IComponent& component) {
    const auto* instance = entity.componentInstance(&component);
    std::string id = instance ? instance->id : std::string{};
    std::string label = instance ? instance->displayName : std::string{};
    s.field(kInstanceIdField, id);
    s.field(kDisplayNameField, label);
}

void writeGravity(ayt::serializer::ISerializer& s, const SpatialGravitySettings& g) {
    s.beginObject("gravity");
    Int32 mode = static_cast<Int32>(g.mode), shape = static_cast<Int32>(g.sourceShape);
    UInt32 receiverChannels = g.receiverChannels, sourceChannels = g.sourceChannels;
    Int32 priority = g.sourcePriority;
    float multiplier = g.multiplier, radius = g.sourceRadius, acceleration = g.sourceAcceleration;
    bool enabled = g.sourceEnabled, falloff = g.sourceLinearFalloff;
    float customX = g.customAcceleration.x, customY = g.customAcceleration.y, customZ = g.customAcceleration.z;
    float directionX = g.sourceDirection.x, directionY = g.sourceDirection.y, directionZ = g.sourceDirection.z;
    float extentX = g.sourceHalfExtent.x, extentY = g.sourceHalfExtent.y, extentZ = g.sourceHalfExtent.z;
    s.field("mode", mode); s.field("receiverChannels", receiverChannels);
    s.field("multiplier", multiplier);
    s.field("customX", customX); s.field("customY", customY); s.field("customZ", customZ);
    s.field("sourceEnabled", enabled); s.field("sourceShape", shape);
    s.field("sourceChannels", sourceChannels); s.field("sourcePriority", priority);
    s.field("sourceDirectionX", directionX); s.field("sourceDirectionY", directionY); s.field("sourceDirectionZ", directionZ);
    s.field("sourceExtentX", extentX); s.field("sourceExtentY", extentY); s.field("sourceExtentZ", extentZ);
    s.field("sourceRadius", radius); s.field("sourceAcceleration", acceleration);
    s.field("sourceLinearFalloff", falloff);
    s.endObject();
}

bool readGravity(ayt::serializer::ISerializer& s, Entity& entity) {
    if (static_cast<ayt::serializer::TokenType>(s.peekFieldTokenType("gravity"))
        != ayt::serializer::TokenType::ObjectBegin) return false;
    SpatialGravitySettings g;
    s.beginObject("gravity");
    Int32 mode = 0, shape = 1;
    s.field("mode", mode); s.field("receiverChannels", g.receiverChannels);
    s.field("multiplier", g.multiplier);
    s.field("customX", g.customAcceleration.x); s.field("customY", g.customAcceleration.y); s.field("customZ", g.customAcceleration.z);
    s.field("sourceEnabled", g.sourceEnabled); s.field("sourceShape", shape);
    s.field("sourceChannels", g.sourceChannels); s.field("sourcePriority", g.sourcePriority);
    s.field("sourceDirectionX", g.sourceDirection.x); s.field("sourceDirectionY", g.sourceDirection.y); s.field("sourceDirectionZ", g.sourceDirection.z);
    s.field("sourceExtentX", g.sourceHalfExtent.x); s.field("sourceExtentY", g.sourceHalfExtent.y); s.field("sourceExtentZ", g.sourceHalfExtent.z);
    s.field("sourceRadius", g.sourceRadius); s.field("sourceAcceleration", g.sourceAcceleration);
    s.field("sourceLinearFalloff", g.sourceLinearFalloff);
    s.endObject();
    if (mode < 0 || mode > 3 || shape < 0 || shape > 2) return false;
    g.mode = static_cast<SpatialGravityMode>(mode);
    g.sourceShape = static_cast<SpatialGravityShape>(shape);
    return entity.setSpatialGravity(g);
}

void spacePoseFields(ayt::serializer::ISerializer& s, const char* name, SpacePose& pose) {
    s.beginObject(name);
    s.field("x", pose.position.x); s.field("y", pose.position.y); s.field("z", pose.position.z);
    s.field("qx", pose.rotation.x); s.field("qy", pose.rotation.y);
    s.field("qz", pose.rotation.z); s.field("qw", pose.rotation.w);
    s.endObject();
}

void writeConnectedSpaces(ayt::serializer::ISerializer& s, const ConnectedSpaces& spaces) {
    s.beginArray("spaceRegions");
    for (SpaceRegionId id : spaces.regions()) {
        s.beginObject(nullptr); UInt32 value = id; s.field("id", value); s.endObject();
    }
    s.endArray();
    s.beginArray("spacePortals");
    for (const auto& p : spaces.portals()) {
        s.beginObject(nullptr);
        UInt64 id = p.id; UInt32 source = p.source, destination = p.destination;
        s.field("id", id); s.field("source", source); s.field("destination", destination);
        auto entrance = p.entrance, exit = p.exit;
        spacePoseFields(s, "entrance", entrance); spacePoseFields(s, "exit", exit);
        float width = p.halfWidth, height = p.halfHeight; bool enabled = p.enabled;
        s.field("halfWidth", width); s.field("halfHeight", height); s.field("enabled", enabled);
        s.endObject();
    }
    s.endArray();
}

bool readConnectedSpaces(ayt::serializer::ISerializer& s, ConnectedSpaces& spaces) {
    s.beginArray("spaceRegions");
    while (s.hasMoreArrayElements()) {
        s.beginObject(nullptr); UInt32 id = 0; s.field("id", id); s.endObject();
        if (!spaces.addRegion(id)) return false;
    }
    s.endArray();
    s.beginArray("spacePortals");
    while (s.hasMoreArrayElements()) {
        s.beginObject(nullptr);
        SpacePortal p;
        s.field("id", p.id); s.field("source", p.source); s.field("destination", p.destination);
        spacePoseFields(s, "entrance", p.entrance); spacePoseFields(s, "exit", p.exit);
        s.field("halfWidth", p.halfWidth); s.field("halfHeight", p.halfHeight);
        s.field("enabled", p.enabled); s.endObject();
        if (spaces.portal(p.id) || !spaces.setPortal(p)) return false;
    }
    s.endArray();
    return s.lastError().ok();
}

struct SceneMigKey {
    uint32_t from = 0;
    uint32_t to = 0;
    bool operator==(const SceneMigKey& o) const
    {
        return from == o.from && to == o.to;
    }
};

struct SceneMigKeyHash {
    size_t operator()(const SceneMigKey& k) const
    {
        return (static_cast<size_t>(k.from) << 32) ^ static_cast<size_t>(k.to);
    }
};

std::mutex& sceneMigMu()
{
    static std::mutex m;
    return m;
}

std::unordered_map<SceneMigKey, SceneSchemaMigrateFn, SceneMigKeyHash>& sceneMigMap()
{
    static std::unordered_map<SceneMigKey, SceneSchemaMigrateFn, SceneMigKeyHash> map;
    return map;
}

void clearWorldEntities(World& world)
{
    world.clearEntities();
}

using ActorRootsByEntity = std::unordered_map<std::string, std::string>;

bool writeSceneEnvelope(ayt::serializer::ISerializer& s, const World& world,
                        const std::string& scenePath,
                        const std::string& actorAssetsRoot,
                        ActorRootsByEntity* backupActorRoots = nullptr)
{
    const std::string requestedRoot = actorAssetsRoot.empty()
        ? assetsRootForScene(scenePath) : actorAssetsRoot;
    s.beginObject(nullptr);
    Int32 schemaVersion = static_cast<Int32>(kSceneSchemaVersion);
    s.field(kSceneSchemaVersionField, schemaVersion);
    // H1 (lh-rh-split-entity audit 2026-08-24): embed the engine's
    // canonical coordinate-convention cache tag so a future
    // backend/convention swap can reject mismatched scenes at load
    // time. See CoordinateConvention.h for the tag source of truth.
    std::string coordConvention = ayt::math::EngineCoordinateConvention::cacheTag;
    s.field(kCoordinateConventionField, coordConvention);

    writeConnectedSpaces(s, world.connectedSpaces());

    s.beginArray("entities");
    for (Entity* entity : world.getAllEntities()) {
        if (entity == nullptr || !entity->isValid()) {
            continue;
        }

        s.beginObject(nullptr);
        UInt32 fileId = entity->getId();
        s.field("id", fileId);
        std::string name = entity->getName() ? entity->getName() : "";
        s.field("name", name);

        std::string persistentId = entity->persistentId();
        std::string kind = entity->isSpatial() ? "spatial" : "data";
        std::string parentId = entity->spatialParent() ? entity->spatialParent()->persistentId() : "";
        std::string ownerId = entity->owner() ? entity->owner()->persistentId() : "";
        s.field("persistentId", persistentId); s.field("kind", kind);
        s.field("spatialParent", parentId); s.field("owner", ownerId);
        if (entity->isSpatial()) {
            s.beginObject("spatial");
            writeIdentity(s, *entity, *entity->transform());
            ComponentFactory::serializeComponent(s, *entity->transform());
            writeGravity(s, *entity->spatialGravity());
            UInt32 region = entity->spaceRegion(); s.field("spaceRegion", region);
            s.endObject();
        }
        s.beginArray("components");
        if (auto* actor = entity->getComponent<ActorInstanceComponent>()) {
            ActorInstanceComponent snapshot;
            snapshot.classPath = actor->classPath;
            snapshot.instanceId = actor->instanceId;
            snapshot.propertyOverridesJson = actor->propertyOverridesJson;
            snapshot.classDefaultsJson = actor->classDefaultsJson;
            const bool originalRootDiffers = backupActorRoots && !actor->assetsRoot.empty()
                && actor->assetsRoot != requestedRoot;
            snapshot.assetsRoot = originalRootDiffers ? actor->assetsRoot : requestedRoot;
            std::string error;
            if (snapshot.assetsRoot.empty()
                || !captureActorOverrides(*entity, snapshot, &error)) {
                std::fprintf(stderr, "[AYSceneSerializer] Actor save failed: %s\n",
                             error.empty() ? "Scene must be under Assets" : error.c_str());
                return false;
            }
            if (originalRootDiffers) {
                backupActorRoots->emplace(entity->persistentId(), snapshot.assetsRoot);
            }
            s.beginObject(nullptr);
            std::string typeName = "ActorInstanceComponent";
            s.field(kTypeField, typeName);
            writeIdentity(s, *entity, *actor);
            ComponentFactory::serializeComponent(s, snapshot);
            s.endObject();
            s.endArray();
            s.endObject();
            continue;
        }
        for (IComponent* component : entity->getComponents()) {
            if (component == nullptr || component == entity->transform()) {
                continue;
            }
            const char* registeredTypeName =
                ComponentFactory::registeredTypeName(*component);
            if (registeredTypeName == nullptr
                || !ComponentFactory::isSceneSerializable(registeredTypeName)) {
                continue;
            }

            s.beginObject(nullptr);
            std::string typeName = registeredTypeName;
            s.field(kTypeField, typeName);
            writeIdentity(s, *entity, *component);
            ComponentFactory::serializeComponent(s, *component);
            s.endObject();
        }
        s.endArray();

        s.endObject();
    }
    s.endArray();
    s.endObject();
    return true;
}

bool readSceneEnvelope(ayt::serializer::ISerializer& s, World& world,
                       const std::string& scenePath,
                       const std::string& actorAssetsRoot,
                       ayt::serializer::SerializeError* outError,
                       const ActorRootsByEntity* backupActorRoots = nullptr)
{
    const std::string requestedRoot = actorAssetsRoot.empty()
        ? assetsRootForScene(scenePath) : actorAssetsRoot;
    s.beginObject(nullptr);

    Int32 wireVersion = 0;
    if (static_cast<ayt::serializer::TokenType>(s.peekFieldTokenType(kSceneSchemaVersionField))
        == ayt::serializer::TokenType::Field) {
        s.field(kSceneSchemaVersionField, wireVersion);
    }
    if (wireVersion <= 0) {
        wireVersion = static_cast<Int32>(kSceneSchemaVersion);
    }
    if (static_cast<uint32_t>(wireVersion) > kSceneSchemaVersion) {
        s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                      "unsupported scene schema version");
        if (outError) {
            *outError = s.lastError();
        }
        s.endObject();
        return false;
    }
    if (!migrateSceneSchemaToCurrent(static_cast<uint32_t>(wireVersion))) {
        s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                      "scene schema migration failed");
        if (outError) {
            *outError = s.lastError();
        }
        s.endObject();
        return false;
    }

    // H1 (lh-rh-split-entity audit 2026-08-24): validate the scene's
    // coordinate-convention tag against the engine's canonical tag
    // before doing any per-component work. A mismatch means the scene
    // was cooked under a different handedness / V-origin / winding
    // and would silently produce mirrored geometry when the renderer
    // backend swaps — reject here. Missing tag = back-compat with
    // scenes written before the field existed; warn but accept.
    std::string coordConvention;
    if (static_cast<ayt::serializer::TokenType>(s.peekFieldTokenType(kCoordinateConventionField))
        == ayt::serializer::TokenType::Field) {
        s.field(kCoordinateConventionField, coordConvention);
        if (!ayt::math::EngineCoordinateConvention::matchesAssetTag(coordConvention.c_str())) {
            s.reportError(
                ayt::serializer::SerializeError::Code::InvalidInput,
                std::string("scene coordinate convention mismatch: file='")
                    + coordConvention + "' engine='"
                    + ayt::math::EngineCoordinateConvention::cacheTag
                    + "'. Scene was cooked under a different handedness / V-origin / winding.");
            if (outError) {
                *outError = s.lastError();
            }
            s.endObject();
            return false;
        }
    } else {
        std::fprintf(stderr,
                     "[AYSceneSerializer] WARNING: scene file lacks '%s' field; "
                     "loaded with engine default '%s'. Re-save to embed the tag.\n",
                     kCoordinateConventionField,
                     ayt::math::EngineCoordinateConvention::cacheTag);
    }

    if (wireVersion >= 7 && !readConnectedSpaces(s, world.connectedSpaces())) {
        s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                      "invalid connected space graph");
        if (outError) *outError = s.lastError();
        return false;
    }

    struct PendingRelation { Entity* entity; std::string parent, owner; };
    std::vector<PendingRelation> relations;
    s.beginArray("entities");
    while (s.hasMoreArrayElements()) {
        s.beginObject(nullptr);

        UInt32 fileId = 0;
        std::string name;
        s.field("id", fileId);
        s.field("name", name);

        std::string kind, persistentId, parentId, ownerId;
        if (wireVersion >= 5) {
            s.field("kind", kind); s.field("persistentId", persistentId);
            s.field("spatialParent", parentId); s.field("owner", ownerId);
            if (kind != "spatial" && kind != "data") {
                s.reportError(ayt::serializer::SerializeError::Code::InvalidInput, "invalid Entity kind");
                return false;
            }
        }
        Entity* entity = wireVersion >= 5
            ? world.createEntity(kind == "spatial" ? EntityKind::Spatial : EntityKind::Data)
            : world.createEntity();
        if (entity == nullptr) {
            s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                          "failed to create entity during scene load");
            if (outError) {
                *outError = s.lastError();
            }
            s.endObject();
            s.endArray();
            s.endObject();
            return false;
        }
        if (!name.empty()) {
            entity->setName(name.c_str());
        }
        (void)fileId;
        if (wireVersion >= 5) {
            if (!entity->restorePersistentId(persistentId)) {
                s.reportError(ayt::serializer::SerializeError::Code::InvalidInput, "invalid or duplicate Entity persistentId");
                return false;
            }
            if (entity->isSpatial()) {
                s.beginObject("spatial");
                std::string id, displayName;
                s.field(kInstanceIdField, id); s.field(kDisplayNameField, displayName);
                if (!entity->setComponentInstanceId(entity->transform(), id)
                    || !ComponentFactory::deserializeComponent(s, "Transform", *entity->transform())) {
                    s.reportError(ayt::serializer::SerializeError::Code::InvalidInput, "invalid intrinsic spatial pose");
                    return false;
                }
                entity->setComponentDisplayName(entity->transform(), displayName);
                if (wireVersion >= 6 && !readGravity(s, *entity)) {
                    s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                                  "invalid intrinsic spatial gravity");
                    return false;
                }
                if (wireVersion >= 7) {
                    UInt32 region = 0; s.field("spaceRegion", region);
                    if (!entity->setSpaceRegion(region)) {
                        s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                                      "invalid intrinsic space region");
                        return false;
                    }
                }
                s.endObject();
            }
            relations.push_back({entity, parentId, ownerId});
        }

        std::vector<std::pair<std::string, std::string>> deserializedComponents;
        s.beginArray("components");
        while (s.hasMoreArrayElements()) {
            s.beginObject(nullptr);

            std::string typeName;
            s.field(kTypeField, typeName);
            std::string instanceId;
            std::string displayName;
            if (wireVersion >= 4) {
                s.field(kInstanceIdField, instanceId);
                s.field(kDisplayNameField, displayName);
            } else {
                instanceId = legacyComponentInstanceId(typeName);
            }
            if (typeName.empty()) {
                s.reportError(ayt::serializer::SerializeError::Code::UnknownType,
                              "component entry missing $type");
            } else {
                const auto* descriptor = ComponentRegistry::instance().find(typeName);
                if (wireVersion >= 5 && descriptor && descriptor->intrinsic) {
                    s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                        "Transform is intrinsic in schema5, not a component entry");
                    return false;
                }
                const bool duplicateSingle = descriptor
                    && descriptor->multiplicity == ComponentMultiplicity::Single
                    && (descriptor->intrinsic
                        ? std::any_of(deserializedComponents.begin(), deserializedComponents.end(),
                            [&typeName](const auto& read) { return read.second == typeName; })
                        : entity->hasComponentByName(typeName.c_str()));
                IComponent* component = duplicateSingle
                    ? nullptr
                    : ComponentFactory::addComponent(*entity, typeName.c_str());
                if (component == nullptr) {
                    s.reportError(ayt::serializer::SerializeError::Code::UnknownType,
                                  std::string("duplicate or unknown scene component type: \"") + typeName
                                      + '"');
                } else if (!entity->setComponentInstanceId(component, instanceId)
                           || !entity->setComponentDisplayName(component, displayName)) {
                    const auto* current = entity->componentInstance(component);
                    s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                                  "invalid or duplicate component instance identity: " + typeName
                                      + " on Entity '" + name + "' in " + scenePath
                                      + " (schema=" + std::to_string(wireVersion)
                                      + ", requested=" + instanceId
                                      + ", current=" + (current ? current->id : "missing") + ")");
                } else {
                    if (ComponentFactory::deserializeComponent(
                            s, typeName.c_str(), *component)) {
                        deserializedComponents.emplace_back(instanceId, typeName);
                    }
                }
            }

            s.endObject();
        }
        s.endArray();

        // Dependencies synthesized by migration hooks must not shadow an
        // explicit component later in the file (including legacy Scenes).
        if (s.lastError().ok()) {
            entity->setLegacySpatialMigration(wireVersion < 5
                && std::none_of(deserializedComponents.begin(), deserializedComponents.end(),
                    [](const auto& read) { return read.second == "Transform"; }));
            for (const auto& [instanceId, typeName] : deserializedComponents) {
                auto* component = entity->findComponentById(instanceId);
                if (!component) continue;
                ComponentFactory::afterSceneDeserialize(
                    *entity, typeName.c_str(), *component);
                if (typeName == "ActorInstanceComponent") {
                    auto& actor = static_cast<ActorInstanceComponent&>(*component);
                    actor.assetsRoot = requestedRoot;
                    if (backupActorRoots) {
                        const auto root = backupActorRoots->find(entity->persistentId());
                        if (root != backupActorRoots->end()) actor.assetsRoot = root->second;
                    }
                    std::string actorError;
                    if (!expandActorInstance(*entity, actor, &actorError)) {
                        s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                                      "Actor instance expansion failed: " + actorError);
                        break;
                    }
                }
            }
        }

        entity->setLegacySpatialMigration(false);
        s.endObject();
    }
    s.endArray();
    s.endObject();
    for (const auto& relation : relations) {
        auto* parent = relation.parent.empty() ? nullptr : world.findEntityByPersistentId(relation.parent);
        auto* owner = relation.owner.empty() ? nullptr : world.findEntityByPersistentId(relation.owner);
        std::string error;
        if ((!relation.parent.empty() && !parent) || (!relation.owner.empty() && !owner)
            || (!relation.parent.empty() && !relation.entity->setSpatialParent(parent, ReparentMode::KeepLocal, &error))
            || (!relation.owner.empty() && !relation.entity->setOwner(owner, &error))) {
            s.reportError(ayt::serializer::SerializeError::Code::InvalidInput,
                error.empty() ? "dangling Entity relationship" : error);
            if (outError) *outError = s.lastError();
            return false;
        }
    }

    if (!s.lastError().ok()) {
        if (outError) {
            *outError = s.lastError();
        }
        return false;
    }
    return true;
}

} // namespace

void registerSceneSchemaMigration(uint32_t fromVersion, uint32_t toVersion,
                                  SceneSchemaMigrateFn fn)
{
    if (!fn || toVersion != fromVersion + 1) {
        return;
    }
    std::lock_guard<std::mutex> lock(sceneMigMu());
    sceneMigMap()[{fromVersion, toVersion}] = fn;
}

bool migrateSceneSchemaToCurrent(uint32_t loadedVersion)
{
    if (loadedVersion == kSceneSchemaVersion) {
        return true;
    }
    if (loadedVersion > kSceneSchemaVersion) {
        return false;
    }
    for (uint32_t v = loadedVersion; v < kSceneSchemaVersion; ++v) {
        SceneSchemaMigrateFn fn = nullptr;
        {
            std::lock_guard<std::mutex> lock(sceneMigMu());
            auto it = sceneMigMap().find({v, v + 1});
            if (it != sceneMigMap().end()) {
                fn = it->second;
            }
        }
        if (fn && !fn(v, v + 1)) {
            return false;
        }
    }
    return true;
}

bool saveScene(const World& world, const std::string& path,
               ayt::serializer::Format format, const std::string& actorAssetsRoot)
{
    if (format != ayt::serializer::Format::Json) return false;
    auto serializer = ayt::serializer::createSerializer(format, true);
    if (!serializer) {
        return false;
    }

    if (!writeSceneEnvelope(*serializer, world, path, actorAssetsRoot)) {
        return false;
    }

    // Serialize to an in-memory buffer first, then flush via
    // `ayt::io::File::atomicWrite`. This protects the on-disk scene file
    // from corruption if the editor crashes (or the host loses power)
    // mid-write: a partial JSON/XML/binary file would otherwise replace
    // the previously good copy and leave the user with no recoverable
    // version. atomicWrite uses a `.tmp + rename` pattern under the same
    // directory so the swap is atomic on every platform AYIO targets.
    //
    // Empty serialized output means an empty world — treated as a save
    // failure rather than a no-op, because atomicWrite rejects zero-byte
    // writes (its contract is "delete" rather than "create empty file").
    // Callers that genuinely want to clear a scene must remove the file
    // explicitly; silently producing a 0-byte scene would corrupt the
    // document the next time the user opens it.
    const std::string serialized = serializer->output();
    if (serialized.empty()) {
        return false;
    }
    return ayt::io::File::atomicWrite(path, serialized.data(), serialized.size());
}

bool loadScene(World& world, const std::string& path,
               ayt::serializer::SerializeError* outError,
               const std::string& actorAssetsRoot)
{
    auto serializer = ayt::serializer::createSerializer(ayt::serializer::Format::Json);
    if (!serializer) {
        if (outError) {
            outError->code = ayt::serializer::SerializeError::Code::InvalidInput;
            outError->message = "failed to create JSON serializer";
        }
        return false;
    }

    const auto sourceText = ayt::io::File::readAllTextUtf8(path);
    if (sourceText.empty()) {
        if (outError) {
            outError->code = ayt::serializer::SerializeError::Code::InvalidInput;
            outError->message = "failed to read scene file";
        }
        return false;
    }
    serializer->deserialize(sourceText);
    if (!serializer->lastError().ok()) {
        if (outError) *outError = serializer->lastError();
        return false;
    }

    // Keep a restorable in-memory snapshot before changing the live World.
    // Malformed or missing Actor dependencies must not leave a half-loaded Scene.
    ActorRootsByEntity backupActorRoots;
    auto backup = ayt::serializer::createSerializer(ayt::serializer::Format::Json, true);
    if (!backup || !writeSceneEnvelope(*backup, world, path, actorAssetsRoot, &backupActorRoots)) {
        if (outError) {
            outError->code = ayt::serializer::SerializeError::Code::InvalidInput;
            outError->message = "failed to snapshot current scene before load";
        }
        return false;
    }
    const std::string snapshot = backup->output();
    clearWorldEntities(world);
    if (readSceneEnvelope(*serializer, world, path, actorAssetsRoot, outError)) {
        if (auto* runtime=world.findSystemByName("CameraRuntimeSystem"))
            static_cast<CameraRuntimeSystem*>(runtime)->resetAllViews();
        return true;
    }
    if (outError && outError->message.empty()) {
        *outError = serializer->lastError();
        if (outError->message.empty()) {
            outError->code = ayt::serializer::SerializeError::Code::InvalidInput;
            outError->message = "invalid scene envelope";
        }
    }
    clearWorldEntities(world);
    auto restore = ayt::serializer::createSerializer(ayt::serializer::Format::Json);
    if (restore) restore->deserialize(snapshot);
    if (!restore || !restore->lastError().ok()
        || !readSceneEnvelope(*restore, world, path, actorAssetsRoot, nullptr, &backupActorRoots)) {
        if (outError) outError->message += "; previous scene restoration failed";
    }
    return false;
}

} // namespace ayt::entity
