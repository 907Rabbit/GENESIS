#include "Misc/AutomationTest.h"
#include "genesis/core.hpp"
#include "genesis/scheduler.hpp"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisSimulationIntegratedSmoke, "Genesis.Simulation.IntegratedSmoke", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisSimulationIntegratedSmoke::RunTest(const FString&)
{
    genesis::SimulationWorld world(0, 1000);
    genesis::scheduler::Scheduler scheduler(world, {1000, 64, 64});
    const auto id = world.create_entity();
    TestTrue(TEXT("entity created"), id != genesis::invalid_entity_id);
    TestTrue(TEXT("transform component"), world.register_component(id, genesis::ComponentType::Transform));
    TestTrue(TEXT("physical component"), world.register_component(id, genesis::ComponentType::Physical));
    genesis::Transform transform; transform.position = {0, 0, 0};
    genesis::PhysicalState physical; physical.mass = 1; physical.velocity = {1, 0, 0}; physical.body_type = genesis::BodyType::Dynamic;
    TestTrue(TEXT("transform assignment"), world.set_transform(id, transform));
    TestTrue(TEXT("physical assignment"), world.set_physical(id, physical));
    genesis::PhysicalSimulationConfig config; config.fixed_interval_seconds = .001; config.gravity = {0,0,0}; config.floor_collision = false;
    TestTrue(TEXT("physics configuration"), world.configure_physics(config, true));
    const auto result = scheduler.advance_elapsed(3000);
    TestTrue(TEXT("scheduler accepted"), result.accepted);
    TestEqual(TEXT("tick count"), world.clock().tick(), uint64(3));
    const auto* final_transform = world.transform(id);
    TestTrue(TEXT("authoritative displacement"), final_transform && final_transform->position.x > .0029);
    TestTrue(TEXT("metres to centimetres"), final_transform && FMath::IsNearlyEqual(final_transform->position.x * 100.0, 0.3, 0.01));
    return true;
}
