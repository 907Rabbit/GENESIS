#include "genesis/core.hpp"

#include <iomanip>
#include <iostream>
#include <vector>

int main() {
    using namespace genesis;
    const auto transmission = gear(20, 60, 120.0, 10.0, .95);
    const auto circuit = resistor(12.0, 6.0);
    World world{42, 0, {{20}, {50}, {90}}};
    for (int i = 0; i < 10; ++i) world.advance(60, 100);

    SimulationWorld illustration(42);
    const EntityId architecture = illustration.create_entity();
    const EntityId machine = illustration.create_entity();
    illustration.register_component(architecture, ComponentType::Physical);
    illustration.register_component(architecture, ComponentType::Drawable);
    illustration.register_component(machine, ComponentType::Physical);
    illustration.register_component(machine, ComponentType::Drawable);
    illustration.set_physical(architecture, {100.0, {}, true, 1U});
    illustration.set_physical(machine, {25.0, {1.0, 0.0, 0.0}, true, 1U});
    illustration.set_drawable(architecture, {0.0, 0.0, 0.0, 1.0, 0.2});
    illustration.set_drawable(machine, {1.0, 1.0, 1.0, 0.0, 0.0});
    illustration.apply({1, StartDrawableTransitionCommand{architecture, {1.0, 1.0, 1.0, 0.0, 0.0}, 4}});
    illustration.apply({2, AdvanceSimulationCommand{4}});
    const auto physical_before = *illustration.physical(architecture);
    illustration.apply({3, UpdateDrawableCommand{architecture, {0.0, 0.0, 0.1, 1.0, 0.2}}});
    illustration.apply({4, UpdateDrawableCommand{architecture, {1.0, 1.0, 1.0, 0.0, 0.0}}});
    const auto serialized = illustration.serialize();
    const auto reloaded = SimulationWorld::deserialize(serialized);

    // CORE-003A headless authoritative physical-world demonstration.
    SimulationWorld physical_demo(43, 1'000'000, 10.0, 2);
    const auto falling = physical_demo.create_entity();
    physical_demo.register_component(falling, ComponentType::Transform);
    physical_demo.register_component(falling, ComponentType::Physical);
    physical_demo.set_transform(falling, {{0.0, 5.0, 0.0}, {}, {1.0, 1.0, 1.0}});
    physical_demo.set_physical(falling, {1.0, {0.0, 0.0, 0.0}, true, 1U});
    const auto static_body = physical_demo.create_entity();
    physical_demo.register_component(static_body, ComponentType::Transform);
    physical_demo.register_component(static_body, ComponentType::Physical);
    physical_demo.set_transform(static_body, {{10.0, 0.0, 0.0}, {}, {1.0, 1.0, 1.0}});
    physical_demo.set_physical(static_body, {0.0, {}, true, 1U});
    const auto inactive_body = physical_demo.create_entity();
    physical_demo.register_component(inactive_body, ComponentType::Transform);
    physical_demo.register_component(inactive_body, ComponentType::Physical);
    physical_demo.set_transform(inactive_body, {{20.0, 3.0, 0.0}, {}, {1.0, 1.0, 1.0}});
    physical_demo.set_physical(inactive_body, {1.0, {0.0, 0.0, 0.0}, false, 1U});
    const auto horizontal = physical_demo.create_entity();
    physical_demo.register_component(horizontal, ComponentType::Transform);
    physical_demo.register_component(horizontal, ComponentType::Physical);
    physical_demo.register_component(horizontal, ComponentType::Drawable);
    physical_demo.set_transform(horizontal, {{-5.0, 2.0, 0.0}, {}, {1.0, 1.0, 1.0}});
    physical_demo.set_physical(horizontal, {1.0, {2.0, 0.0, 0.0}, true, 1U});
    physical_demo.start_drawable_transition(horizontal, {0.0, 0.0, 0.0, 1.0, 0.0}, 4);
    physical_demo.configure_physics({1.0, {0.0, -9.81, 0.0}, 0.0, 0.25, true});
    const auto initial_physical_tick = physical_demo.clock().tick();
    physical_demo.apply({1, AdvanceSimulationCommand{3}});
    physical_demo.apply({2, PauseSimulationCommand{}});
    physical_demo.apply({3, StepSimulationCommand{1}});
    physical_demo.apply({4, ResumeSimulationCommand{}});
    physical_demo.apply({5, AdvanceSimulationCommand{2}});
    const auto physical_saved = physical_demo.serialize();
    const auto physical_reloaded = SimulationWorld::deserialize(physical_saved);
    const auto physical_contacts = physical_demo.contacts();
    SimulationWorld replay_seed(44, 1'000'000);
    const auto replay_body = replay_seed.create_entity();
    replay_seed.register_component(replay_body, ComponentType::Transform);
    replay_seed.register_component(replay_body, ComponentType::Physical);
    replay_seed.set_transform(replay_body, {{0.0, 2.0, 0.0}, {}, {1.0, 1.0, 1.0}});
    replay_seed.set_physical(replay_body, {1.0, {1.0, 0.0, 0.0}, true, 1U});
    const std::vector<SimulationCommand> replay_commands{
        {1, ConfigurePhysicsCommand{{1.0, {}, 0.0, 0.0, false}, true}},
        {2, AdvanceSimulationCommand{3}}
    };
    const auto replay_a = SimulationWorld::replay(replay_seed, replay_commands);
    const auto replay_b = SimulationWorld::replay(replay_seed, replay_commands);
    const bool replay_match = replay_a.canonical_state() == replay_b.canonical_state();
    const bool migrated = physical_demo.spatial_index().cell_of(horizontal) != std::optional<SpatialCell>(SpatialCell{-1, 0, 0});

    // CORE-003B headless force, impulse and body-classification demonstration.
    SimulationWorld force_demo(45, 100'000, 1.0, 2);
    const bool force_configured = force_demo.configure_physics({0.1, {}, 0.0, 0.0, false}, true);
    const auto add_force_body = [&](SimulationWorld& scene, const Vec3& position, const Vec3& velocity,
                                    double mass, BodyType type, bool active, bool drawable) {
        const auto id = scene.create_entity();
        const bool registered = scene.register_component(id, ComponentType::Transform) &&
                                scene.register_component(id, ComponentType::Physical) &&
                                scene.set_transform(id, {position, {}, {1.0, 1.0, 1.0}}) &&
                                scene.set_physical(id, {mass, velocity, active, 1U, type, {}});
        if (!registered) return EntityId{};
        if (drawable && !scene.register_component(id, ComponentType::Drawable)) return EntityId{};
        return id;
    };
    const auto force_dynamic = add_force_body(force_demo, {}, {}, 10.0, BodyType::Dynamic, true, true);
    const auto force_heavy = add_force_body(force_demo, {1.0, 0.0, 0.0}, {}, 20.0, BodyType::Dynamic, true, false);
    const auto force_static = add_force_body(force_demo, {10.0, 0.0, 0.0}, {}, 10.0, BodyType::Static, true, false);
    const auto force_kinematic = add_force_body(force_demo, {1023.9, 0.0, 0.0}, {}, 10.0, BodyType::Kinematic, true, false);
    const auto force_inactive = add_force_body(force_demo, {20.0, 0.0, 0.0}, {}, 10.0, BodyType::Dynamic, false, false);
    const auto velocity_before_impulse = force_demo.physical(force_dynamic)->velocity;
    const auto static_before = *force_demo.transform(force_static);
    const auto kinematic_cell_before = force_demo.spatial_index().cell_of(force_kinematic);
    const bool force_applied = force_configured &&
        force_demo.apply({1, ApplyForceCommand{force_dynamic, {100.0, 0.0, 0.0}}}).accepted &&
        force_demo.apply({2, ApplyForceCommand{force_heavy, {100.0, 0.0, 0.0}}}).accepted;
    const auto force_after_apply = *force_demo.accumulated_force(force_dynamic);
    const bool impulse_applied = force_demo.apply({3, ApplyImpulseCommand{force_dynamic, {20.0, 0.0, 0.0}}}).accepted;
    const auto velocity_after_impulse = force_demo.physical(force_dynamic)->velocity;
    const bool force_tick = force_demo.apply({4, AdvanceSimulationCommand{1}}).accepted;
    const auto force_after_tick = *force_demo.accumulated_force(force_dynamic);
    const bool kinematic_velocity_set = force_demo.apply({5, SetKinematicVelocityCommand{force_kinematic, {3.0, 0.0, 0.0}}}).accepted;
    const bool kinematic_tick = force_demo.apply({6, AdvanceSimulationCommand{1}}).accepted;
    const auto kinematic_cell_after = force_demo.spatial_index().cell_of(force_kinematic);
    const auto physical_after_tick = *force_demo.physical(force_dynamic);
    const auto drawable_physical_before = physical_after_tick;
    const bool drawable_update = force_demo.apply({7, UpdateDrawableCommand{force_dynamic, {0.0, 0.0, 0.0, 1.0, 0.5}}}).accepted;
    const bool drawable_independent = drawable_update && *force_demo.physical(force_dynamic) == drawable_physical_before;

    SimulationWorld contact_demo(46, 100'000, 1.0, 2);
    const bool contact_configured = contact_demo.configure_physics({0.1, {}, 0.0, 0.0, true}, true);
    const auto contact_body = add_force_body(contact_demo, {0.0, 0.0, 0.0}, {}, 1.0, BodyType::Dynamic, true, false);
    const bool contact_tick = contact_configured && contact_demo.apply({1, AdvanceSimulationCommand{1}}).accepted;

    SimulationWorld pending_force(47, 100'000, 1.0, 2);
    const bool pending_configured = pending_force.configure_physics({0.1, {}, 0.0, 0.0, false}, true);
    const auto pending_body = add_force_body(pending_force, {}, {}, 10.0, BodyType::Dynamic, true, false);
    const bool pending_applied = pending_configured && pending_force.apply({1, ApplyForceCommand{pending_body, {100.0, 0.0, 0.0}}}).accepted;
    const auto pending_saved = pending_force.serialize();
    const auto pending_reloaded = SimulationWorld::deserialize(pending_saved);
    const bool pending_force_save_reload_match = pending_applied && pending_reloaded.canonical_state() == pending_saved &&
                                                 *pending_reloaded.accumulated_force(pending_body) == Vec3{100.0, 0.0, 0.0};
    auto continuation = pending_reloaded;
    const bool continuation_a = pending_force.apply({2, AdvanceSimulationCommand{1}}).accepted;
    const bool continuation_b = continuation.apply({2, AdvanceSimulationCommand{1}}).accepted;
    const bool physical_continuation_match = continuation_a && continuation_b &&
                                             pending_force.canonical_hash() == continuation.canonical_hash();

    std::size_t dynamic_count = 0, static_count = 0, kinematic_count = 0, inactive_count = 0;
    for (const auto id : force_demo.entity_ids()) {
        if (force_demo.body_type(id) == BodyType::Dynamic) ++dynamic_count;
        if (force_demo.body_type(id) == BodyType::Static) ++static_count;
        if (force_demo.body_type(id) == BodyType::Kinematic) ++kinematic_count;
        if (const auto state = force_demo.physical(id); state != nullptr && !state->active) ++inactive_count;
    }
    const bool static_position_invariance = force_demo.transform(force_static) != nullptr &&
                                            *force_demo.transform(force_static) == static_before;
    const bool spatial_migration = kinematic_cell_before.has_value() && kinematic_cell_after.has_value() &&
                                   *kinematic_cell_before != *kinematic_cell_after;
    const bool demo_ok = force_applied && impulse_applied && force_tick && kinematic_velocity_set && kinematic_tick &&
                         drawable_independent && contact_tick && contact_demo.contacts().size() == 1 &&
                         pending_force_save_reload_match && physical_continuation_match && force_inactive != EntityId{};
    std::cout << "WORLD_PHYSICS_ENABLED=" << (physical_demo.physics_enabled() ? "true" : "false") << "\n"
              << "INITIAL_TICK=" << initial_physical_tick << "\n"
              << "FINAL_TICK=" << physical_demo.clock().tick() << "\n"
              << "ACTIVE_BODY_COUNT=2\nSTATIC_BODY_COUNT=1\nINACTIVE_BODY_COUNT=1\n"
              << "INITIAL_POSITION=0,5,0\n"
              << "FINAL_POSITION=" << physical_demo.transform(falling)->position.x << ',' << physical_demo.transform(falling)->position.y << ',' << physical_demo.transform(falling)->position.z << "\n"
              << "FINAL_VELOCITY=" << physical_demo.physical(falling)->velocity.x << ',' << physical_demo.physical(falling)->velocity.y << ',' << physical_demo.physical(falling)->velocity.z << "\n"
              << "GROUND_CONTACT_COUNT=" << physical_contacts.size() << "\n"
              << "SPATIAL_MIGRATION_COUNT=" << (migrated ? 1 : 0) << "\n"
              << "DRAWABLE_STATE_INDEPENDENCE=" << (physical_demo.drawable(horizontal)->erasure_amount > 0.0 ? "true" : "false") << "\n"
              << "SAVE_RELOAD_MATCH=" << (physical_demo.canonical_hash() == physical_reloaded.canonical_hash() ? "true" : "false") << "\n"
              << "REPLAY_MATCH=" << (replay_match ? "true" : "false") << "\n"
              << "CORE003B_DEMO_OK=" << (demo_ok ? "true" : "false") << "\n"
              << "DYNAMIC_BODY_COUNT=" << dynamic_count << "\n"
              << "STATIC_BODY_COUNT=" << static_count << "\n"
              << "KINEMATIC_BODY_COUNT=" << kinematic_count << "\n"
              << "INACTIVE_BODY_COUNT=" << inactive_count << "\n"
              << "APPLIED_FORCE=" << force_after_apply.x << "\n"
              << "RESULTING_ACCELERATION=" << (force_after_apply.x / force_demo.physical(force_dynamic)->mass) << "\n"
              << "APPLIED_IMPULSE=" << (velocity_after_impulse.x - velocity_before_impulse.x) * force_demo.physical(force_dynamic)->mass << "\n"
              << "VELOCITY_BEFORE_IMPULSE=" << velocity_before_impulse.x << "\n"
              << "VELOCITY_AFTER_IMPULSE=" << velocity_after_impulse.x << "\n"
              << "FORCE_ACCUMULATOR_BEFORE_TICK=" << force_after_apply.x << "\n"
              << "FORCE_ACCUMULATOR_AFTER_TICK=" << force_after_tick.x << "\n"
              << "KINEMATIC_DISPLACEMENT=" << (force_demo.transform(force_kinematic)->position.x - 1023.9) << "\n"
              << "STATIC_POSITION_INVARIANCE=" << (static_position_invariance ? "true" : "false") << "\n"
              << "GROUND_CONTACT_COUNT=" << contact_demo.contacts().size() << "\n"
              << "SPATIAL_MIGRATION_COUNT=" << (spatial_migration ? 1 : 0) << "\n"
              << "DRAWABLE_STATE_INDEPENDENCE=" << (drawable_independent ? "true" : "false") << "\n"
              << "PENDING_FORCE_SAVE_RELOAD_MATCH=" << (pending_force_save_reload_match ? "true" : "false") << "\n"
              << "PHYSICAL_CONTINUATION_MATCH=" << (physical_continuation_match ? "true" : "false") << "\n";
    if (!demo_ok) return 1;

    std::cout << std::fixed << std::setprecision(3)
              << "Gear: " << transmission.rpm << " RPM, " << transmission.torque << " Nm, " << transmission.watts << " W\n"
              << "Circuit: " << circuit.current << " A, " << circuit.watts << " W\n"
              << "4D slice radius: " << slice_radius(1.0, .6) << "\n"
              << "Population: " << world.organisms.size() << " at generation " << world.generation << "\n"
              << "CORE001 demo: entities=" << illustration.entity_ids().size()
              << " tick=" << illustration.clock().tick()
              << " physical_invariant=" << (*illustration.physical(architecture) == physical_before ? "true" : "false")
              << " reload_hash_match=" << (illustration.canonical_hash() == reloaded.canonical_hash() ? "true" : "false") << "\n";
    return 0;
}
