#pragma once
// AYEntity/SceneSerializer.h — World scene save/load (.scn schema7).

#include <AYSerializer/SerializeError.h>
#include <AYSerializer/SerializerCore.h>

#include <cstdint>
#include <string>

namespace ayt::entity
{

class World;

/// Schema7 persists connected-space regions, directed portals and Spatial
/// Entity region membership; prior schemas load with an empty graph.
constexpr uint32_t kSceneSchemaVersion = 7;
/// JSON-only project migration can repair component identities without registered spatial semantics.
constexpr uint32_t kSceneComponentIdentitySchemaVersion = 4;
constexpr const char* kSceneSchemaVersionField = "__schemaVersion";
// H1 (lh-rh-split-entity audit 2026-08-24): embed the engine's
// coordinate-convention cache tag alongside __schemaVersion so a
// scene cooked under a different handedness / V-origin / winding
// is rejected at load time instead of silently producing mirrored
// geometry when the renderer / backend swaps. See
// AYMath/CoordinateConvention.h for the canonical tag source.
constexpr const char* kCoordinateConventionField = "__coordConvention";

/// Envelope-level schema step (from → from+1). Missing steps are no-ops
/// so older files load when only component-level MigrationManager matters.
using SceneSchemaMigrateFn = bool (*)(uint32_t fromVersion, uint32_t toVersion);

void registerSceneSchemaMigration(uint32_t fromVersion, uint32_t toVersion,
                                  SceneSchemaMigrateFn fn);

/// Run registered steps from `loadedVersion` up to `kSceneSchemaVersion`.
bool migrateSceneSchemaToCurrent(uint32_t loadedVersion);

/// Save the registered JSON scene envelope. Other format values return false
/// before writing to the destination.
bool saveScene(const World& world, const std::string& path,
               ayt::serializer::Format format = ayt::serializer::Format::Json,
               const std::string& actorAssetsRoot = {});
/// Load a scene from a UTF-8 file path. Read explicit components before
/// running their post-deserialization hooks,
/// so dependency synthesis does not depend on the component order in the file.
/// A failed load restores each previously loaded Actor from its original asset root.
bool loadScene(World& world, const std::string& path,
               ayt::serializer::SerializeError* outError = nullptr,
               const std::string& actorAssetsRoot = {});

} // namespace ayt::entity
