#include <AYEntity.h>
#include <AYEntity/ComponentFactory.h>
#include <AYEntity/ComponentRegistration.h>
#include <AYEntity/ComponentRegistry.h>
#include <AYEntity/components/HealthComponent.h>
#include <AYTest.h>

#include <cstring>
#include <limits>

namespace ayt::entity::test
{
namespace
{

class RegistryProbeComponent final : public IComponent
{
public:
    const char* getName() const override { return "RegistryProbeComponent"; }
};

class RegistryOtherComponent final : public IComponent
{
public:
    const char* getName() const override { return "RegistryOtherComponent"; }
};

class ExplicitUseComponent final : public IComponent
{
public:
    const char* getName() const override { return "ExplicitUseComponent"; }
};

class MultiProbeComponent final : public IComponent
{
public:
    const char* getName() const override { return "MultiProbeComponent"; }
    int value = 0;
};

} // namespace

TEST_SUITE(ComponentRegistryTests)

TEST_CASE(registration_is_explicit_idempotent_and_sealable)
{
    ComponentRegistry registry;

    ComponentRegistryResult first = registerComponent<RegistryProbeComponent>(
        registry,
        "test.RegistryProbe",
        "Registry Probe",
        "Tests");
    CHECK_TRUE(first.succeeded());
    CHECK(registry.size() == 1);

    const ComponentDescriptor* descriptor =
        registry.find<RegistryProbeComponent>();
    CHECK_NOT_NULL(descriptor);
    CHECK(descriptor->name == "test.RegistryProbe");
    CHECK(descriptor->displayName == "Registry Probe");
    CHECK(descriptor->category == "Tests");
    CHECK_TRUE(descriptor->editorAddable);
    CHECK_FALSE(descriptor->sceneSerializable);
    CHECK(registry.find("test.RegistryProbe") == descriptor);

    ComponentRegistryResult duplicate = registerComponent<RegistryProbeComponent>(
        registry,
        "test.RegistryProbe",
        "Registry Probe",
        "Tests");
    CHECK_TRUE(duplicate.succeeded());
    CHECK(registry.size() == 1);

    ComponentRegistryResult duplicateName =
        registerComponent<RegistryOtherComponent>(
            registry,
            "test.RegistryProbe",
            "Other",
            "Tests");
    CHECK_FALSE(duplicateName.succeeded());
    CHECK(duplicateName.code() == ComponentRegistryError::DuplicateName);

    ComponentRegistryResult duplicateType =
        registerComponent<RegistryProbeComponent>(
            registry,
            "test.RegistryProbeAlias",
            "Registry Probe",
            "Tests");
    CHECK_FALSE(duplicateType.succeeded());
    CHECK(duplicateType.code() == ComponentRegistryError::DuplicateType);

    registry.seal();
    CHECK_TRUE(registry.isSealed());
    ComponentRegistryResult sameAfterSeal =
        registerComponent<RegistryProbeComponent>(
            registry,
            "test.RegistryProbe",
            "Registry Probe",
            "Tests");
    CHECK_TRUE(sameAfterSeal.succeeded());
    CHECK(registry.size() == 1);

    ComponentRegistryResult afterSeal = registerComponent<RegistryOtherComponent>(
        registry,
        "test.RegistryOther");
    CHECK_FALSE(afterSeal.succeeded());
    CHECK(afterSeal.code() == ComponentRegistryError::Sealed);
}

TEST_CASE(component_registration_compares_scene_deserialization_hooks)
{
    ComponentRegistry registry;
    auto descriptor = detail::makeComponentDescriptor<RegistryProbeComponent>(
        "test.RegistryProbe", "Registry Probe", "Tests");
    const auto firstHook = +[](Entity& e, IComponent&) { e.setName("first"); };
    const auto secondHook = +[](Entity& e, IComponent&) { e.setName("second"); };
    descriptor.afterSceneDeserialize = firstHook;
    CHECK(registry.registerComponent(descriptor).succeeded());
    CHECK(registry.registerComponent(descriptor).succeeded());
    descriptor.afterSceneDeserialize = secondHook;
    CHECK(registry.registerComponent(descriptor).code() ==
          ComponentRegistryError::ConflictingRegistration);
    registry.seal();
    CHECK(registry.registerComponent(descriptor).code() ==
          ComponentRegistryError::ConflictingRegistration);
    CHECK(registry.find<RegistryProbeComponent>()->afterSceneDeserialize == firstHook);
}

TEST_CASE(typed_add_checks_registration_only_when_creating_storage)
{
    ComponentRegistry& registry = ComponentRegistry::instance();
    CHECK_FALSE(registry.isSealed());
    CHECK(registry.find<ExplicitUseComponent>() == nullptr);

    World& world = World::processWorld();
    world.initialize();
    Entity* entity = world.createEntity();
    CHECK_NOT_NULL(entity);
    CHECK(entity->addComponent<ExplicitUseComponent>() == nullptr);

    ComponentRegistryResult registration =
        registerComponent<ExplicitUseComponent>(
            registry,
            "test.ExplicitUse",
            "Explicit Use",
            "Tests");
    CHECK_TRUE(registration.succeeded());
    CHECK_NOT_NULL(entity->addComponent<ExplicitUseComponent>());
    CHECK_NOT_NULL(entity->addComponent<ExplicitUseComponent>());

    world.destroyEntity(entity);
    world.shutdown();
}

TEST_CASE(factory_uses_registry_canonical_name)
{
    HealthComponent health;
    CHECK(std::strcmp(health.getName(), "Health") == 0);
    const char* registeredName =
        ComponentFactory::registeredTypeName(health);
    CHECK_NOT_NULL(registeredName);
    CHECK(std::strcmp(registeredName, "HealthComponent") == 0);
    CHECK_TRUE(ComponentFactory::isSceneSerializable(registeredName));
}

TEST_CASE(health_clamps_maximum_and_notifies_actual_transitions)
{
    HealthComponent health;
    health.setHp(80);
    std::vector<std::pair<Int32,Int32>> changes;
    size_t deaths = 0;
    health.onHpChanged = [&](HealthComponent* component, Int32 oldHp, Int32 newHp) {
        CHECK(component == &health && component->getHp() == newHp);
        changes.emplace_back(oldHp, newHp);
    };
    health.onDeath = [&](HealthComponent* component) {
        CHECK(component == &health && component->isDead());
        CHECK(!changes.empty() && changes.back().second == 0);
        ++deaths;
    };

    health.setMaxHp(50);
    CHECK(health.getHp() == 50);
    CHECK_FLOAT_EQ(health.getHpPercent(), 1.0f, 1e-6f);
    health.heal(5);
    CHECK(health.getHp() == 50);
    health.damage(20);
    health.heal(10);
    health.damage(50);
    health.kill();
    CHECK(deaths == 1);
    health.restore();
    health.kill();
    CHECK(deaths == 2);
    const std::vector<std::pair<Int32,Int32>> expected{
        {80,50}, {50,30}, {30,40}, {40,0}, {0,50}, {50,0}};
    CHECK(changes == expected);

    HealthComponent large;
    const auto largest = std::numeric_limits<Int32>::max();
    large.setMaxHp(largest);
    large.healPercent(1.0f);
    CHECK(large.getHp() == largest);
    large.heal(largest);
    CHECK(large.getHp() == largest);
    large.damagePercent(1.0f);
    CHECK(large.getHp() == 0);
}

TEST_CASE(reusable_entity_query_observes_late_component_storage)
{
    auto& world = World::processWorld();
    CHECK(world.initialize());
    auto reusable = world.query<HealthComponent>();
    const auto count = [&]() {
        int total = 0;
        for (const auto* entity : reusable) {
            if (entity) ++total;
        }
        return total;
    };
    CHECK(count() == 0);
    const auto end = reusable.end();
    CHECK(world.createDataEntity()->addComponent<HealthComponent>() != nullptr);
    CHECK(reusable.begin() != end);
    CHECK(count() == 1);
    CHECK(world.createDataEntity()->addComponent<HealthComponent>() != nullptr);
    CHECK(count() == 2);
    world.shutdown();
    CHECK(world.initialize());
    CHECK(count() == 0);
    CHECK(world.createDataEntity()->addComponent<HealthComponent>() != nullptr);
    CHECK(count() == 1);
    world.shutdown();
}

TEST_CASE(multiple_instances_keep_distinct_identity_and_one_query_membership)
{
    ComponentRegistry& registry = ComponentRegistry::instance();
    CHECK_TRUE(registerComponent<MultiProbeComponent>(registry,
        "test.MultiProbe", "Multi Probe", "Tests",
        ComponentMultiplicity::Multiple).succeeded());
    World& world = World::processWorld();
    world.initialize();
    Entity* entity = world.createEntity();
    CHECK(entity->addComponent<MultiProbeComponent>() == nullptr);
    auto* first = entity->createComponent<MultiProbeComponent>();
    auto* second = entity->createComponent<MultiProbeComponent>();
    CHECK_NOT_NULL(first);
    CHECK_NOT_NULL(second);
    first->value = 10;
    second->value = 20;
    const std::string firstId = entity->componentInstance(first)->id;
    const std::string secondId = entity->componentInstance(second)->id;
    CHECK(firstId != secondId);
    CHECK(entity->getComponent<MultiProbeComponent>() == nullptr);
    CHECK_INT_EQ(static_cast<int>(entity->getComponents<MultiProbeComponent>().size()), 2);
    int entityMatches = 0;
    for (Entity* found : world.query<MultiProbeComponent>()) {
        CHECK(found == entity);
        ++entityMatches;
    }
    CHECK_INT_EQ(entityMatches, 1);
    CHECK(entity->removeComponentById(firstId));
    CHECK(entity->findComponentById(firstId) == nullptr);
    CHECK(entity->findComponentById(secondId) == second);
    CHECK_INT_EQ(second->value, 20);
    CHECK_INT_EQ(static_cast<int>(entity->getComponents<MultiProbeComponent>().size()), 1);
    world.destroyEntity(entity);
    world.shutdown();
}

TEST_CASE(restored_identity_rejects_collisions_on_either_side_without_mutation)
{
    auto& registry = ComponentRegistry::instance();
    CHECK(registerComponent<MultiProbeComponent>(registry, "test.MultiProbe",
        "Multi Probe", "Tests", ComponentMultiplicity::Multiple).succeeded());
    World& world = World::processWorld();
    world.initialize();
    auto* entity = world.createEntity();
    auto* first = entity->createComponent<MultiProbeComponent>();
    auto* second = entity->createComponent<MultiProbeComponent>();
    const auto firstId = entity->componentInstance(first)->id;
    const auto secondId = entity->componentInstance(second)->id;
    CHECK_FALSE(entity->setComponentInstanceId(first, secondId));
    CHECK_FALSE(entity->setComponentInstanceId(second, firstId));
    CHECK(entity->componentInstance(first)->id == firstId);
    CHECK(entity->componentInstance(second)->id == secondId);
    CHECK_FALSE(entity->componentInstance(first)->restoredIdentity);
    const auto restored = makeComponentInstanceId();
    CHECK(entity->setComponentInstanceId(first, restored));
    CHECK(entity->setComponentInstanceId(first, restored));
    CHECK_FALSE(entity->setComponentInstanceId(first, firstId));
    CHECK(entity->findComponentById(restored) == first);
    CHECK(entity->findComponentById(secondId) == second);
    world.shutdown();
}

TEST_SUITE_END

} // namespace ayt::entity::test
