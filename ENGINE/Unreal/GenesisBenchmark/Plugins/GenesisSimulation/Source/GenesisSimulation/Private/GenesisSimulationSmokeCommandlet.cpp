#include "GenesisSimulationSmokeCommandlet.h"
#include "genesis/core.hpp"
#include "genesis/scheduler.hpp"
#include <cmath>

UGenesisSimulationSmokeCommandlet::UGenesisSimulationSmokeCommandlet()
{
    IsClient = false; IsEditor = true; IsServer = true; LogToConsole = true;
}

int32 UGenesisSimulationSmokeCommandlet::Main(const FString&)
{
    try
    {
        genesis::SimulationWorld world(0, 1000);
        genesis::scheduler::Scheduler scheduler(world, {1000, 8, 64});
        const auto id = world.create_entity();
        if (!world.register_component(id, genesis::ComponentType::Transform) ||
            !world.register_component(id, genesis::ComponentType::Physical)) return 10;
        genesis::Transform transform; transform.position = {0.0, 1.0, 0.0};
        genesis::PhysicalState physical; physical.mass = 1.0; physical.velocity = {1.0, 0.0, 0.0};
        physical.body_type = genesis::BodyType::Dynamic;
        if (!world.set_transform(id, transform) || !world.set_physical(id, physical)) return 11;
        genesis::PhysicalSimulationConfig config; config.fixed_interval_seconds = 0.001; config.gravity = {0.0,0.0,0.0}; config.floor_collision = false;
        if (!world.configure_physics(config, true)) return 12;
        auto first = scheduler.advance_elapsed(3000);
        const auto* t3 = world.transform(id);
        if (!first.accepted || world.clock().tick() != 3 || !t3 || !(t3->position.x > 0.0029)) return 13;
        scheduler.pause(); auto paused = scheduler.advance_elapsed(5000);
        if (paused.processed_ticks != 0 || world.clock().tick() != 3) return 14;
        scheduler.resume(); if (!scheduler.manual_step(1).accepted || world.clock().tick() != 4) return 15;
        if (!scheduler.enqueue(genesis::SimulationCommand{10, genesis::CreateEntityCommand{}})) return 16;
        if (!scheduler.advance_elapsed(1000).accepted || world.clock().tick() != 5) return 17;
        const auto saved_world = world.serialize(); const auto saved_scheduler = scheduler.serialize();
        auto restored_world = genesis::SimulationWorld::deserialize(saved_world);
        auto restored_scheduler = genesis::scheduler::Scheduler::restore(restored_world, saved_scheduler);
        if (!scheduler.advance_elapsed(3000).accepted || !restored_scheduler.advance_elapsed(3000).accepted) return 18;
        if (world.canonical_state() != restored_world.canonical_state() || scheduler.serialize() != restored_scheduler.serialize()) return 19;
        UE_LOG(LogTemp, Display, TEXT("GENESIS_SMOKE PASS tick=%llu position_x=%.17g velocity_x=1 world_hash=%llu"),
            static_cast<unsigned long long>(world.clock().tick()), t3 ? t3->position.x : 0.0,
            static_cast<unsigned long long>(world.canonical_hash()));
        return 0;
    }
    catch (const std::exception& e)
    {
        UE_LOG(LogTemp, Error, TEXT("GENESIS_SMOKE EXCEPTION %s"), UTF8_TO_TCHAR(e.what()));
        return 20;
    }
}
