#include <AYEntity.h>
#include <AYEntity/AnimationSystem.h>
#include <AYEntity/EntityModule.h>
#include <AYEntity/SceneSerializer.h>
#include <AYEntity/components/AnimationComponent.h>
#include <AYEntity/components/SkeletonComponent.h>
#include <AYResource/AssetPath.h>
#include <AYResource/ResourceBootstrap.h>
#include <AYResource/assetsImpl/Animation.h>
#include <AYTest.h>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <regex>

using namespace ayt::entity;

namespace {
bool close(float a, float b) { return std::fabs(a - b) < 0.001f; }
}

TEST_SUITE(RigidNodeAnimation)

TEST_CASE(explicit_relative_node_plays_without_overwriting_placement)
{
    auto& world = World::instance();
    world.initialize();
    registerEntityComponents();
    CHECK(ayt::resource::initializeLoaders());

    ayt::resource::Animation clip;
    clip.setName("Local rotor");
    clip.setDuration(1);
    clip.setTicksPerSecond(20);
    ayt::resource::AnimTrack movement;
    movement.nodeName = "Rotor";
    movement.property = "position";
    movement.valueType = ayt::resource::AnimTrackType::Vector3;
    movement.times = {0, 20};
    movement.values = {3, 7, 0, 7, 7, 0};
    clip.addTrack(movement);
    movement.nodeName = "OtherRotor";
    clip.addTrack(movement);
    movement.property = "scale";
    movement.nodeName = "Rotor";
    movement.times = {0};
    movement.values = {17, 17, 17};
    clip.addTrack(movement);

    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto file = std::filesystem::temp_directory_path() / ("rigid-node-" + std::to_string(suffix) + ".anm");
    std::vector<UInt8> bytes;
    CHECK(clip.saveToBinary(bytes));
    {
        std::ofstream output(file, std::ios::binary);
        output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

    const auto assetRoots = ayt::resource::assetRoots();
    ayt::resource::setAssetRoot(file.parent_path().string());
    const auto makePart = [&](float x, float rate, std::string binding) {
        auto* entity = world.createSpatialEntity();
        entity->setName("Rotor");
        entity->getComponent<Transform>()->setPosition(x, 2, 3);
        entity->getComponent<Transform>()->setScale(2);
        auto* animation = entity->addComponent<AnimationComponent>();
        animation->clipPath = file.filename().string();
        animation->rigidNodeTrack = std::move(binding);
        animation->playRate = rate;
        return entity;
    };
    auto* a = makePart(10, 1, "Rotor");
    auto* b = makePart(20, 2, "Rotor");
    auto* unbound = makePart(30, 1, "");
    auto* wrong = makePart(40, 1, "missing");
    auto* skeletal = makePart(50, 1, "Rotor");
    skeletal->addComponent<SkeletonComponent>()->externalPoseOwner = skeletal;
    auto* animation = a->getComponent<AnimationComponent>();

    AnimationSystem system;
    system.onUpdate(0.25f);
    CHECK(close(a->worldMatrix()(0, 3), 11));
    CHECK(close(b->worldMatrix()(0, 3), 22));
    CHECK(close(unbound->worldMatrix()(0, 3), 30));
    CHECK(close(wrong->worldMatrix()(0, 3), 40));
    CHECK(close(skeletal->worldMatrix()(0, 3), 50));
    CHECK(close(a->worldMatrix()(1, 3), 2));
    CHECK(close(a->worldMatrix()(0, 0), 2));
    CHECK(close(a->getComponent<Transform>()->position.x, 10));

    animation->autoplay = false;
    a->getComponent<Transform>()->setPosition(19, 2, 3);
    system.onUpdate(0.25f);
    CHECK(close(a->worldMatrix()(0, 3), 20));
    CHECK(close(b->worldMatrix()(0, 3), 20));
    animation->autoplay = true;
    system.onUpdate(0.25f);
    CHECK(close(a->worldMatrix()(0, 3), 21));

    animation->restartRigidNodePlayback();
    system.onUpdate(0.25f);
    CHECK(close(a->worldMatrix()(0, 3), 20));
    animation->looping = false;
    system.onUpdate(2);
    CHECK(close(a->worldMatrix()(0, 3), 23));
    animation->stopRigidNodePlayback();
    system.onUpdate(0.25f);
    CHECK(close(a->worldMatrix()(0, 3), 19));
    animation->autoplay = true;
    system.onUpdate(0.25f);
    CHECK(close(a->worldMatrix()(0, 3), 20));

    CHECK(a->setWorldPose({9, 2, 3}, ayt::math::FQuaternion::identity()));
    CHECK(close(a->worldMatrix()(0, 3), 9));
    CHECK(close(a->getComponent<Transform>()->position.x, 8));
    a->removeComponent<AnimationComponent>();
    CHECK(close(a->worldMatrix()(0, 3), 8));

    world.shutdown();
    ayt::resource::setAssetRoots(assetRoots);
    std::filesystem::remove(file);
}

TEST_CASE(binding_roundtrip_accepts_legacy_scene_without_selector)
{
    auto& world = World::instance();
    world.initialize();
    registerEntityComponents();
    auto* entity = world.createSpatialEntity();
    entity->setName("RigidWheel");
    auto* animation = entity->addComponent<AnimationComponent>();
    animation->clipPath = "animations/wheel.anm";
    animation->rigidNodeTrack = "Rotor";

    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() / ("rigid-node-scene-" + std::to_string(suffix) + ".scn");
    CHECK(saveScene(world, path.string()));
    world.destroyEntity(entity);
    CHECK(loadScene(world, path.string()));
    auto* loaded = world.findEntity("RigidWheel");
    CHECK_NOT_NULL(loaded);
    CHECK(loaded->getComponent<AnimationComponent>()->rigidNodeTrack == "Rotor");

    std::string scene;
    {
        std::ifstream input(path);
        scene.assign(std::istreambuf_iterator<char>(input), {});
    }
    const std::regex beforeComma(R"json("rigidNodeTrack"\s*:\s*"Rotor"\s*,)json");
    const std::regex afterComma(R"json(,\s*"rigidNodeTrack"\s*:\s*"Rotor")json");
    auto legacy = std::regex_replace(scene, beforeComma, "");
    legacy = std::regex_replace(legacy, afterComma, "");
    CHECK(legacy != scene);
    {
        std::ofstream output(path);
        output << legacy;
    }
    world.destroyEntity(loaded);
    CHECK(loadScene(world, path.string()));
    loaded = world.findEntity("RigidWheel");
    CHECK_NOT_NULL(loaded);
    animation = loaded->getComponent<AnimationComponent>();
    CHECK(animation->clipPath == "animations/wheel.anm");
    CHECK(animation->rigidNodeTrack.empty());
    world.shutdown();
    std::filesystem::remove(path);
}

TEST_SUITE_END
