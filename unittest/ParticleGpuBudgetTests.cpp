#define NOMINMAX
#include <Windows.h>
#include <bgfx/bgfx.h>

#include <AYEntity.h>
#include <AYEntity/EntityModule.h>
#include <AYEntity/EntityParticleIntegrationModule.h>
#include <AYEntity/ParticleSystem.h>
#include <AYEntity/components/ParticleEmitterComponent.h>
#include <AYGameLoop/SubSystemRegistry.h>
#include <AYParticle/GpuParticle.h>
#include <AYParticle/detail/GpuEmitterCheckpoint.h>
#include <AYRenderer/RendererSubSystem.h>
#include <AYRenderer/detail/GpuRgba32fReadback.h>
#include <AYScene.h>

#include "ParticleGpuState.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace {
using namespace ayt;
using particle::GpuParticleSnapshot;

void require(bool condition, const char* reason)
{
    if (!condition) throw std::runtime_error(reason);
}

struct Assertions {
    int passed = 0;
    int failed = 0;

    void check(bool match, const char* name)
    {
        std::printf("%s %s\n", match ? "PASS" : "FAIL", name);
        match ? ++passed : ++failed;
    }
};

class Fixture {
public:
    void initialize()
    {
        previousWorld = entity::World::activeWorld();
        window = CreateWindowExW(0, L"STATIC", L"Particle checkpoint regression",
            WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(window != nullptr, "could not create hidden D3D11 window");
        render::RendererSubSystem::setWindowProvider({});
        render::RendererSubSystem::setBootstrapBackend(render::Backend::Direct3D11);
        render::RendererSubSystem::setBootstrapWindow(window, 64, 64);
        renderer = new render::RendererSubSystem;
        game::SubSystemRegistry::instance().registerSubSystem(renderer);
        require(renderer->initialize(), "D3D11 renderer initialization");
        require(bgfx::getRendererType() == bgfx::RendererType::Direct3D11, "wrong GPU backend");
        (void)entity::registerEntityCoreComponents(entity::ComponentRegistry::instance());
        (void)entity::registerEntityParticleComponents(entity::ComponentRegistry::instance());
        makeWorld();
    }

    ~Fixture()
    {
        destroyWorld();
        if (renderer != nullptr) {
            renderer->shutdown();
            game::SubSystemRegistry::instance().unregisterSubSystem("Renderer");
        }
        render::RendererSubSystem::setBootstrapWindow(nullptr, 0, 0);
        if (window != nullptr) DestroyWindow(window);
    }

    void makeWorld()
    {
        owningScene = std::make_unique<scene::Scene>(scene::SceneMode::Play, "Particle budget regression");
        entity::World::setActiveWorld(&owningScene->world());
        entity::registerEntityParticleSystems();
        simulation = dynamic_cast<entity::ParticleSimulationSystem*>(
            owningScene->world().findSystemByName("ParticleSimulationSystem"));
        presentation = dynamic_cast<entity::ParticleRenderSystem*>(
            owningScene->world().findSystemByName("ParticleRenderSystem"));
        require(simulation != nullptr && presentation != nullptr, "missing particle World systems");
        presentation->onStart();
    }

    void destroyWorld()
    {
        owningScene.reset();
        entity::World::setActiveWorld(previousWorld);
        object = nullptr;
        emitter = nullptr;
    }

    void spawn()
    {
        object = owningScene->world().createSpatialEntity();
        emitter = object->createComponent<entity::ParticleEmitterComponent>();
        require(emitter != nullptr, "could not create particle component");
        particle::ParticleEffect effect;
        effect.capacity = 16;
        effect.burst = 1;
        effect.rate = 0;
        effect.looping = false;
        effect.duration = 1;
        effect.lifetime = {2, 2};
        effect.velocityMin = effect.velocityMax = {1, 0, 0};
        effect.backend = particle::Backend::Gpu;
        emitter->setEffect(effect);
    }

    void submit()
    {
        renderer->renderer().endFrame();
    }

    void tick(uint32_t budget, float seconds)
    {
        simulation->maxParticles = budget;
        simulation->onUpdate(seconds);
        submit();
        if (emitter != nullptr) {
            std::printf("budget=%u gpu=%d reserved=%u paused=%d cpu=%zu %s\n",
                budget, emitter->usingGpu, simulation->gpuReservedParticles, emitter->playback.paused,
                emitter->runtime->particles().size(), emitter->backendStatus.c_str());
        }
    }

    std::optional<GpuParticleSnapshot> snapshot()
    {
        if (!emitter->usingGpu) return std::nullopt;
        const auto state = presentation->gpuState();
        require(state != nullptr, "particle GPU state disappeared");
        const auto draws = state->draws(emitter->playback.identity);
        require(draws.size() == 1 && draws.front().gpuStream, "GPU stream is unavailable");
        auto& gpu = *static_cast<particle::GpuEmitter*>(draws.front().gpuStream);

        // Inspect the restored GPU data using a separate readback request.
        const auto view = render::kParticleComputeView;
        const auto raw = particle::detail::GpuEmitterCheckpointAccess::capture(gpu, view);
        const auto readback = render::detail::queueGpuRgba32fReadback(
            raw.texture, raw.width, raw.height, view);
        require(readback != nullptr, "could not enqueue GPU state inspection");
        for (int frame = 0; frame < 16 && readback->pending; ++frame) submit();
        require(!readback->pending && readback->pixels.size() >= gpu.capacity() * 5,
                "GPU state inspection did not complete");
        GpuParticleSnapshot result{};
        for (uint32_t slot = 0; slot < gpu.capacity(); ++slot) {
            const auto& position = readback->pixels[slot * 5];
            result.slots[slot].position = {position[0], position[1], position[2]};
            result.slots[slot].age = position[3];
            result.alive += readback->pixels[slot * 5 + 1][3] > 0.0f;
        }
        std::printf("snapshot alive=%u age=%.3f x=%.3f\n",
            result.alive, result.slots[0].age, result.slots[0].position.x);
        return result;
    }

    void remove()
    {
        owningScene->world().destroyEntity(object);
        object = nullptr;
        emitter = nullptr;
    }

    bool budgetReleased() const
    {
        return !emitter->usingGpu && simulation->gpuReservedParticles == 0
            && emitter->runtime->particles().empty();
    }

    entity::Entity* object = nullptr;
    entity::ParticleEmitterComponent* emitter = nullptr;
    entity::ParticleSimulationSystem* simulation = nullptr;
    entity::ParticleRenderSystem* presentation = nullptr;

private:
    HWND window = nullptr;
    render::RendererSubSystem* renderer = nullptr;
    entity::World* previousWorld = nullptr;
    std::unique_ptr<scene::Scene> owningScene;
};

bool atAge(const std::optional<GpuParticleSnapshot>& snapshot, float age)
{
    return snapshot && snapshot->alive == 1
        && std::abs(snapshot->slots[0].age - age) < 1e-5f;
}

void primePaused(Fixture& fixture, Assertions& checks)
{
    fixture.spawn();
    fixture.tick(16, 0);
    checks.check(atAge(fixture.snapshot(), 0), "initial one-particle burst");
    fixture.tick(16, .25f);
    checks.check(atAge(fixture.snapshot(), .25f), "initial particle advances to 0.25s");
    fixture.emitter->pause();
    fixture.tick(16, .25f);
    checks.check(atAge(fixture.snapshot(), .25f), "normal pause freezes the particle");
}

std::optional<GpuParticleSnapshot> awaitRestored(Fixture& fixture, Assertions& checks)
{
    bool waiting = false;
    bool releasedWhileWaiting = true;
    for (int attempt = 0; attempt < 8; ++attempt) {
        fixture.tick(16, .25f);
        if (fixture.emitter->usingGpu) break;
        waiting = true;
        releasedWhileWaiting &= fixture.budgetReleased();
    }
    checks.check(waiting, "recovery crosses a pending GPU frame");
    checks.check(releasedWhileWaiting, "pending frames reserve nothing and do not emit CPU particles");
    checks.check(fixture.emitter->usingGpu && fixture.simulation->gpuReservedParticles == 16,
                 "live GPU capacity is re-reserved on restoration");
    return fixture.snapshot();
}
} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    try {
        const std::string_view selected = argc > 1 ? argv[1] : "all";
        const auto enabled = [selected](std::string_view name) {
            return selected == "all" || selected == name;
        };
        require(enabled("pause") || enabled("resume") || enabled("stop") || enabled("cpu")
                || enabled("gravity") || enabled("world"), "unknown phase");
        Assertions checks;
        {
            Fixture fixture;
            fixture.initialize();
            if (enabled("pause")) {
                std::puts("CASE paused 16 -> 8 -> 16");
                primePaused(fixture, checks);
                fixture.tick(8, .25f);
                checks.check(fixture.budgetReleased(), "low budget releases reservation without CPU births");
                checks.check(fixture.presentation->isGpuPlaybackSuspended(fixture.emitter->playback.identity),
                             "the editor can observe a suspended particle playback");
                const auto paused = awaitRestored(fixture, checks);
                checks.check(atAge(paused, .25f), "checkpoint restores the original paused particle");
                fixture.emitter->resume();
                fixture.tick(16, .25f);
                const auto resumed = fixture.snapshot();
                checks.check(atAge(resumed, .5f), "resume advances the existing particle without replaying the burst");
                checks.check(paused && resumed && resumed->slots[0].position.x > paused->slots[0].position.x,
                             "resumed particle moves forward");
                fixture.remove();
                fixture.tick(16, 0);
            }

            if (enabled("resume")) {
                std::puts("CASE resume before capacity is available");
                primePaused(fixture, checks);
                fixture.tick(8, .25f);
                fixture.emitter->resume();
                fixture.tick(8, .25f);
                checks.check(fixture.budgetReleased(), "resuming under low budget creates no CPU fallback burst");
                checks.check(atAge(awaitRestored(fixture, checks), .5f),
                             "first available GPU tick resumes original time");
                fixture.remove();
                fixture.tick(16, 0);
            }

            if (enabled("stop")) {
                std::puts("CASE stop during pending readback");
                primePaused(fixture, checks);
                fixture.tick(8, .25f);
                fixture.emitter->stop(true);
                for (int frame = 0; frame < 8; ++frame) fixture.tick(16, .25f);
                const auto stopped = fixture.snapshot();
                checks.check(stopped && stopped->alive == 0, "stop discards the in-flight checkpoint");
                fixture.emitter->play();
                fixture.tick(16, 0);
                checks.check(atAge(fixture.snapshot(), 0), "explicit replay starts one new particle");
                fixture.remove();
                fixture.tick(16, 0);
            }

            if (enabled("cpu")) {
                std::puts("CASE switch to CPU during pending readback");
                primePaused(fixture, checks);
                fixture.tick(8, .25f);
                fixture.emitter->backend = int(particle::Backend::Cpu);
                fixture.tick(16, .25f);
                checks.check(!fixture.emitter->usingGpu && fixture.simulation->gpuReservedParticles == 0
                             && fixture.emitter->backendStatus == "CPU"
                             && !fixture.presentation->isGpuPlaybackSuspended(fixture.emitter->playback.identity),
                             "CPU selection cancels the pending GPU checkpoint and releases capacity");
                fixture.emitter->resume();
                fixture.tick(16, .25f);
                checks.check(!fixture.emitter->usingGpu && fixture.simulation->gpuReservedParticles == 0
                             && fixture.emitter->runtime->particles().size() == 1,
                             "CPU simulation can resume after cancelling the checkpoint");
                fixture.remove();
                fixture.tick(16, 0);
            }

            if (enabled("gravity")) {
                std::puts("CASE enable spatial gravity during pending readback");
                struct Gravity final : particle::GravityQuery3D {
                    particle::Vec3 acceleration(particle::Vec3) const override { return {1, 0, 0}; }
                } gravity;
                primePaused(fixture, checks);
                fixture.tick(8, .25f);
                fixture.simulation->setGravityQuery(&gravity);
                fixture.tick(16, .25f);
                checks.check(fixture.budgetReleased() && fixture.emitter->playback.paused
                             && fixture.emitter->backendStatus == "CPU: spatial gravity query",
                             "gravity fallback preserves pause and leaves the GPU reservation released");
                fixture.emitter->resume();
                fixture.tick(16, .25f);
                checks.check(!fixture.emitter->usingGpu && fixture.emitter->runtime->particles().size() == 1,
                             "resuming the existing CPU fallback creates one particle");
                fixture.simulation->setGravityQuery(nullptr);
                fixture.remove();
                fixture.tick(16, 0);
            }

            if (enabled("world")) {
                std::puts("CASE destroy World while readback is pending");
                primePaused(fixture, checks);
                fixture.tick(8, .25f);
                const std::weak_ptr<entity::ParticleGpuState> state = fixture.presentation->gpuState();
                std::puts("destroy: begin World shutdown");
                fixture.destroyWorld();
                checks.check(state.expired(),
                             "World shutdown releases ownership of the pending checkpoint");
                for (int frame = 0; frame < 8; ++frame) fixture.submit();
                fixture.makeWorld();
                fixture.spawn();
                fixture.tick(16, 0);
                checks.check(atAge(fixture.snapshot(), 0), "replacement World starts its own particle generation");
                fixture.remove();
                fixture.tick(16, 0);
            }
            std::printf("ASSERTIONS passed=%d failed=%d\n", checks.passed, checks.failed);
        }
        std::printf("RESULT passed=%d failed=%d\n", checks.passed, checks.failed);
        return checks.failed == 0 ? 0 : 1;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Fixture failed: %s\n", error.what());
        return 2;
    }
}
