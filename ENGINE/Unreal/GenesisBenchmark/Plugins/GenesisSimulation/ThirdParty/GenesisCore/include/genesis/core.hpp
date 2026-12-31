#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace genesis {

using EntityId = std::uint64_t;
constexpr EntityId invalid_entity_id = 0;

struct EntityIdParts {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
};

EntityId make_entity_id(std::uint32_t index, std::uint32_t generation);
EntityIdParts split_entity_id(EntityId id);
bool valid_entity_id(EntityId id);

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    bool operator==(const Vec3&) const = default;
};

struct SpatialCell {
    std::int64_t x = 0;
    std::int64_t y = 0;
    std::int64_t z = 0;
    bool operator==(const SpatialCell&) const = default;
    bool operator<(const SpatialCell& other) const;
};

struct SpatialRegion {
    std::int64_t x = 0;
    std::int64_t y = 0;
    std::int64_t z = 0;
    bool operator==(const SpatialRegion&) const = default;
    bool operator<(const SpatialRegion& other) const;
};

using SpatialPositionResolver = std::function<std::optional<Vec3>(EntityId)>;

class SpatialIndex {
public:
    static constexpr std::int64_t max_cell_coordinate = 1'000'000'000;
    static constexpr std::int64_t max_region_span_cells = 1024;
    static constexpr std::uint64_t max_query_cells = 1'000'000;

    explicit SpatialIndex(double cell_size = 100.0, std::int64_t region_span_cells = 16);

    double cell_size() const;
    std::int64_t region_span_cells() const;
    SpatialCell cell_for_position(const Vec3& position) const;
    SpatialRegion region_for_cell(const SpatialCell& cell) const;
    SpatialRegion region_for_position(const Vec3& position) const;

    bool insert(EntityId id, const Vec3& position);
    bool remove(EntityId id);
    bool update(EntityId id, const Vec3& position);
    std::optional<SpatialCell> cell_of(EntityId id) const;
    std::vector<EntityId> cell_entities(const SpatialCell& cell) const;
    std::vector<EntityId> region_entities(const SpatialRegion& region) const;
    std::vector<EntityId> neighboring_entities(const SpatialCell& center, std::int64_t radius_cells) const;
    std::vector<EntityId> query_aabb(const Vec3& minimum, const Vec3& maximum, const SpatialPositionResolver& resolver) const;
    std::vector<EntityId> query_radius(const Vec3& center, double radius, const SpatialPositionResolver& resolver) const;
    std::vector<EntityId> activation_query(std::uint64_t observer_id, const Vec3& position, double activation_radius,
                                           std::optional<double> deactivation_radius, const SpatialPositionResolver& resolver);
    void clear_activation(std::uint64_t observer_id);
    std::size_t size() const;
    void clear();

private:
    std::vector<EntityId> candidate_entities(const SpatialCell& minimum, const SpatialCell& maximum) const;
    static std::int64_t floor_div(std::int64_t value, std::int64_t divisor);

    double cell_size_;
    std::int64_t region_span_cells_;
    std::map<SpatialCell, std::set<EntityId>> cells_;
    std::map<SpatialRegion, std::set<EntityId>> regions_;
    std::map<EntityId, SpatialCell> entity_cells_;
    std::map<std::uint64_t, std::set<EntityId>> active_observers_;
};

enum class ColliderShapeType : std::uint8_t {
    Sphere = 0,
    Aabb = 1
};

struct CollisionAabb {
    Vec3 minimum;
    Vec3 maximum;
    bool operator==(const CollisionAabb&) const = default;
};

struct CollisionShape {
    ColliderShapeType type = ColliderShapeType::Sphere;
    double radius = 0.5;
    Vec3 half_extents{0.5, 0.5, 0.5};
    std::uint32_t category_bits = 1U;
    std::uint32_t collision_mask = 0xffffffffU;
    bool enabled = true;
    bool operator==(const CollisionShape&) const = default;
};

struct CollisionProxy {
    EntityId entity = invalid_entity_id;
    Vec3 center;
    CollisionShape shape;
    bool operator==(const CollisionProxy&) const = default;
};

struct CollisionCandidatePair {
    EntityId first = invalid_entity_id;
    EntityId second = invalid_entity_id;
    bool operator==(const CollisionCandidatePair&) const = default;
    bool operator<(const CollisionCandidatePair& other) const;
};

struct CollisionWorkloadLimits {
    std::uint64_t max_proxy_count = 100'000;
    std::uint64_t max_cells_per_proxy = 4'096;
    std::uint64_t max_total_cell_memberships = 1'000'000;
    std::uint64_t max_pair_examinations = 10'000'000;
    std::uint64_t max_unique_candidate_pairs = 1'000'000;
    bool operator==(const CollisionWorkloadLimits&) const = default;
};

struct CollisionQueryConfiguration {
    bool enabled = false;
    double cell_size = 100.0;
    std::int64_t region_span_cells = 16;
    CollisionWorkloadLimits limits;
    bool operator==(const CollisionQueryConfiguration&) const = default;
};

// Pair response is disabled by default. Once enabled, it establishes an
// authoritative dependency on both physics and broad-phase processing; the
// dependency must hold for every reachable and serializable world state.
enum class PairResponseMode : std::uint8_t {
    LegacyIsolatedPair = 0,
    SimultaneousContactExact = 1
};

struct PairResponseConfiguration {
    bool enabled = false;
    double restitution = 0.0;
    std::uint64_t max_narrow_phase_candidates = 256;
    std::uint64_t max_impulse_evaluations = 64;
    PairResponseMode mode = PairResponseMode::LegacyIsolatedPair;
    bool operator==(const PairResponseConfiguration&) const = default;
};

enum class CollisionQueryStatus : std::uint8_t {
    Success,
    Disabled,
    InvalidInput,
    InvalidConfiguration,
    InvalidGeometry,
    ProxyCountLimitExceeded,
    PerProxyCellLimitExceeded,
    AggregateMembershipLimitExceeded,
    PairExaminationLimitExceeded,
    CandidateCountLimitExceeded,
    InternalInvariantViolation
};

struct CollisionQueryResult {
    CollisionQueryStatus status = CollisionQueryStatus::Success;
    std::vector<CollisionCandidatePair> candidates;
    std::uint64_t proxy_count = 0;
    std::uint64_t enabled_proxy_count = 0;
    std::uint64_t disabled_proxy_count = 0;
    std::uint64_t aggregate_cell_memberships = 0;
    std::uint64_t occupied_cell_count = 0;
    std::uint64_t pair_examinations = 0;
    std::uint64_t unique_candidate_count = 0;
    std::uint64_t validated_proxy_count = 0;
    std::uint64_t preflight_cell_memberships = 0;
    std::uint64_t actual_bucket_membership_insertions = 0;
    std::uint64_t potential_pair_examinations = 0;
    std::uint64_t actual_pair_examinations = 0;
    std::uint64_t actual_unique_candidate_insertions = 0;
    std::string failure_reason;
    std::string failure_stage;
    bool succeeded() const { return status == CollisionQueryStatus::Success || status == CollisionQueryStatus::Disabled; }
};

bool valid_collision_shape(const CollisionShape& shape);
CollisionAabb collision_bounds(const CollisionProxy& proxy);
bool collision_aabb_overlap(const CollisionAabb& left, const CollisionAabb& right);

class ConservativeBroadPhase {
public:
    explicit ConservativeBroadPhase(double cell_size = 100.0, std::int64_t region_span_cells = 16);

    double cell_size() const;
    std::vector<CollisionCandidatePair> generate_candidates(const std::vector<CollisionProxy>& proxies) const;
    CollisionQueryResult query(const std::vector<CollisionProxy>& proxies, const CollisionWorkloadLimits& limits) const;
    std::vector<CollisionCandidatePair> brute_force_candidates(const std::vector<CollisionProxy>& proxies) const;
    static std::string serialize(const std::vector<CollisionProxy>& proxies);
    static std::vector<CollisionProxy> deserialize(std::string_view encoded);

private:
    double cell_size_;
    std::int64_t region_span_cells_;
};

struct Quat {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double w = 1.0;
    bool operator==(const Quat&) const = default;
};

struct Transform {
    Vec3 position;
    Quat orientation;
    Vec3 scale{1.0, 1.0, 1.0};
    bool operator==(const Transform&) const = default;
};

enum class BodyType : std::uint8_t {
    Dynamic = 0,
    Static = 1,
    Kinematic = 2
};

struct PhysicalState {
    double mass = 0.0;
    Vec3 velocity;
    bool active = true;
    std::uint32_t collision_mask = 0xffffffffU;
    BodyType body_type = BodyType::Dynamic;
    Vec3 accumulated_force;
    bool operator==(const PhysicalState&) const = default;
};

struct PhysicalSimulationConfig {
    double fixed_interval_seconds = 1.0 / 60.0;
    Vec3 gravity{0.0, -9.81, 0.0};
    double floor_height = 0.0;
    double restitution = 0.0;
    bool floor_collision = true;
    bool operator==(const PhysicalSimulationConfig&) const = default;
};

struct PhysicalBodyInput {
    EntityId entity = invalid_entity_id;
    Transform transform;
    PhysicalState physical;
};

struct PhysicalBodyOutput {
    EntityId entity = invalid_entity_id;
    Transform transform;
    PhysicalState physical;
    bool operator==(const PhysicalBodyOutput&) const = default;
};

struct PhysicalContact {
    EntityId entity = invalid_entity_id;
    Vec3 point;
    Vec3 normal{0.0, 1.0, 0.0};
    bool bounced = false;
    bool contact_detected = false;
    bool penetration_corrected = false;
    bool velocity_changed = false;
    bool operator==(const PhysicalContact&) const = default;
};

struct PairResponseRecord {
    CollisionCandidatePair pair{};
    std::uint8_t narrow_phase_status = 0;
    std::uint8_t contact_classification = 0;
    std::uint8_t impulse_status = 0;
    Vec3 impulse_a{};
    Vec3 impulse_b{};
    Vec3 candidate_velocity_a{};
    Vec3 candidate_velocity_b{};
    double scalar_impulse = 0.0;
    bool operator==(const PairResponseRecord&) const = default;
};

struct PhysicalStepResult {
    std::vector<PhysicalBodyOutput> bodies;
    std::vector<PhysicalContact> contacts;
    bool operator==(const PhysicalStepResult&) const = default;
};

class DeterministicPhysics {
public:
    explicit DeterministicPhysics(PhysicalSimulationConfig config = {});

    const PhysicalSimulationConfig& config() const;
    PhysicalStepResult step(const std::vector<PhysicalBodyInput>& inputs) const;

private:
    PhysicalSimulationConfig config_;
};

struct DrawableState {
    double construction_line_visibility = 1.0;
    double hatching_completion = 1.0;
    double graphite_density = 1.0;
    double erasure_amount = 0.0;
    double residual_graphite = 0.0;
    bool operator==(const DrawableState&) const = default;
};

bool valid_transform(const Transform& value);
bool valid_physical_state(const PhysicalState& value);
bool valid_drawable_state(const DrawableState& value);

struct EntityRegistrySnapshot {
    std::vector<std::uint32_t> generations;
    std::vector<std::uint8_t> alive;
    std::vector<std::uint32_t> free_indices;
};

class EntityRegistry {
public:
    static constexpr std::size_t max_slots = 100'000;

    EntityId create();
    bool restore(EntityId id);
    bool remove(EntityId id);
    bool alive(EntityId id) const;
    std::vector<EntityId> ids() const;
    std::size_t size() const;
    EntityRegistrySnapshot snapshot() const;
    void restore_snapshot(const EntityRegistrySnapshot& snapshot);

private:
    struct Slot {
        std::uint32_t generation = 1;
        bool alive = false;
    };

    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_indices_;
};

class SimulationClock {
public:
    explicit SimulationClock(std::uint64_t fixed_interval_microseconds = 16666);

    std::uint64_t tick() const;
    std::uint64_t fixed_interval_microseconds() const;
    bool paused() const;
    void restore(std::uint64_t tick, bool paused);
    void pause();
    void resume();
    bool can_advance(std::uint64_t ticks) const;
    bool advance();
    void step();

private:
    std::uint64_t fixed_interval_microseconds_;
    std::uint64_t tick_ = 0;
    bool paused_ = false;
};

enum class ComponentType : std::uint8_t {
    Transform = 1,
    Physical = 2,
    Drawable = 3,
    Collider = 4
};

struct DrawableTransition {
    DrawableState from;
    DrawableState target;
    std::uint64_t start_tick = 0;
    std::uint64_t duration_ticks = 0;
};

struct ConfigurePhysicsCommand {
    PhysicalSimulationConfig config;
    bool enabled = true;
};

struct UpdateColliderCommand {
    EntityId id = invalid_entity_id;
    CollisionShape value;
};

struct ConfigureCollisionCommand {
    CollisionQueryConfiguration configuration;
};

struct ConfigurePairResponseCommand {
    PairResponseConfiguration configuration;
};

enum class CommandType : std::uint8_t {
    CreateEntity,
    RemoveEntity,
    RegisterComponent,
    RemoveComponent,
    UpdateTransform,
    UpdatePhysical,
    UpdateDrawable,
    StartDrawableTransition,
    AdvanceSimulation,
    PauseSimulation,
    ResumeSimulation,
    StepSimulation
};

struct CreateEntityCommand {};
struct RemoveEntityCommand { EntityId id = invalid_entity_id; };
struct RegisterComponentCommand { EntityId id = invalid_entity_id; ComponentType type = ComponentType::Transform; };
struct RemoveComponentCommand { EntityId id = invalid_entity_id; ComponentType type = ComponentType::Transform; };
struct UpdateTransformCommand { EntityId id = invalid_entity_id; Transform value; };
struct UpdatePhysicalCommand { EntityId id = invalid_entity_id; PhysicalState value; };
struct UpdateDrawableCommand { EntityId id = invalid_entity_id; DrawableState value; };
struct StartDrawableTransitionCommand { EntityId id = invalid_entity_id; DrawableState target; std::uint64_t duration_ticks = 0; };
struct AdvanceSimulationCommand { std::uint64_t ticks = 1; };
struct PauseSimulationCommand {};
struct ResumeSimulationCommand {};
struct StepSimulationCommand { std::uint64_t ticks = 1; };
struct ApplyForceCommand { EntityId id = invalid_entity_id; Vec3 force; };
struct ApplyImpulseCommand { EntityId id = invalid_entity_id; Vec3 impulse; };
struct SetBodyTypeCommand { EntityId id = invalid_entity_id; BodyType body_type = BodyType::Dynamic; };
struct SetKinematicVelocityCommand { EntityId id = invalid_entity_id; Vec3 velocity; };
struct ClearForcesCommand { EntityId id = invalid_entity_id; };

using CommandPayload = std::variant<CreateEntityCommand, RemoveEntityCommand, RegisterComponentCommand,
                                    RemoveComponentCommand, UpdateTransformCommand, UpdatePhysicalCommand,
                                    UpdateDrawableCommand, StartDrawableTransitionCommand, AdvanceSimulationCommand,
                                    PauseSimulationCommand, ResumeSimulationCommand, StepSimulationCommand,
                                    ConfigurePhysicsCommand, ApplyForceCommand, ApplyImpulseCommand,
                                    SetBodyTypeCommand, SetKinematicVelocityCommand, ClearForcesCommand,
                                    UpdateColliderCommand, ConfigureCollisionCommand, ConfigurePairResponseCommand>;

struct SimulationCommand {
    std::uint64_t sequence = 0;
    CommandPayload payload;
};

enum class EventType : std::uint8_t {
    EntityCreated,
    EntityRemoved,
    ComponentChanged,
    TransformChanged,
    PhysicalChanged,
    DrawableChanged,
    DrawableTransitionStarted,
    SimulationAdvanced,
    SimulationPaused,
    SimulationResumed,
    SimulationStepped,
    PhysicsConfigured,
    ForceApplied,
    ImpulseApplied,
    BodyTypeChanged,
    KinematicVelocityChanged,
    ForcesCleared,
    ColliderChanged,
    CollisionConfigured,
    PhysicalContact,
    PairResponseCommitted,
    CommandRejected
};

struct WorldEvent {
    std::uint64_t tick = 0;
    std::uint64_t sequence = 0;
    EventType type = EventType::CommandRejected;
    EntityId entity = invalid_entity_id;
    bool accepted = false;
    std::string reason;
    std::optional<PhysicalContact> contact;
};

struct CommandResult {
    bool accepted = false;
    EntityId created_entity = invalid_entity_id;
    std::string message;
};

struct RenderSnapshot {
    EntityId entity = invalid_entity_id;
    std::optional<Transform> transform;
    std::optional<PhysicalState> physical;
    std::optional<DrawableState> drawable;
};

class SimulationWorld {
public:
    static constexpr std::size_t max_live_entities = EntityRegistry::max_slots;
    static constexpr std::size_t max_serialized_bytes = 16U * 1024U * 1024U;
    static constexpr std::uint64_t max_advancement_ticks_per_command = 10'000;

    explicit SimulationWorld(std::uint64_t seed = 0, std::uint64_t fixed_interval_microseconds = 16666,
                             double spatial_cell_size = 100.0, std::int64_t region_span_cells = 16);

    std::uint64_t seed() const;
    const SimulationClock& clock() const;
    const SpatialIndex& spatial_index() const;
    std::vector<EntityId> activation_query(std::uint64_t observer_id, const Vec3& position, double activation_radius,
                                           std::optional<double> deactivation_radius = std::nullopt);
    void clear_activation(std::uint64_t observer_id);
    EntityId create_entity();
    bool remove_entity(EntityId id);
    bool alive(EntityId id) const;
    std::vector<EntityId> entity_ids() const;

    bool register_component(EntityId id, ComponentType type);
    bool remove_component(EntityId id, ComponentType type);
    bool has_component(EntityId id, ComponentType type) const;
    bool set_transform(EntityId id, const Transform& value);
    bool set_physical(EntityId id, const PhysicalState& value);
    bool set_drawable(EntityId id, const DrawableState& value);
    bool set_collider(EntityId id, const CollisionShape& value);
    const Transform* transform(EntityId id) const;
    const PhysicalState* physical(EntityId id) const;
    const DrawableState* drawable(EntityId id) const;
    const CollisionShape* collider(EntityId id) const;
    const Vec3* accumulated_force(EntityId id) const;
    BodyType body_type(EntityId id) const;
    bool start_drawable_transition(EntityId id, const DrawableState& target, std::uint64_t duration_ticks);

    // Physics is opt-in. The simulation clock remains the single timestep authority;
    // configuration is normalized to its fixed interval when enabled.
    bool configure_physics(const PhysicalSimulationConfig& config, bool enabled = true);
    bool set_physics_enabled(bool enabled);
    bool physics_enabled() const;
    const PhysicalSimulationConfig& physics_config() const;
    std::vector<PhysicalContact> contacts() const;
    bool apply_force(EntityId id, const Vec3& force);
    bool apply_impulse(EntityId id, const Vec3& impulse);
    bool set_body_type(EntityId id, BodyType body_type);
    bool set_kinematic_velocity(EntityId id, const Vec3& velocity);
    bool clear_forces(EntityId id);
    bool configure_collision(const CollisionQueryConfiguration& configuration);
    bool set_collision_enabled(bool enabled);
    const CollisionQueryConfiguration& collision_configuration() const;
    bool configure_pair_response(const PairResponseConfiguration& configuration);
    const PairResponseConfiguration& pair_response_configuration() const;
    std::vector<PairResponseRecord> pair_responses() const;
    std::vector<CollisionProxy> extract_collision_proxies() const;
    CollisionQueryResult query_collisions() const;

    CommandResult apply(const SimulationCommand& command);
    std::vector<WorldEvent> events() const;
    std::vector<RenderSnapshot> render_snapshot() const;

    std::string serialize() const;
    static SimulationWorld deserialize(std::string_view encoded);
    std::string canonical_state() const;
    std::uint64_t canonical_hash() const;
    static SimulationWorld replay(const SimulationWorld& initial, const std::vector<SimulationCommand>& commands);

private:
    bool advance_one_tick(bool controlled_step, std::uint64_t sequence = 0);
    bool advance_ticks(std::uint64_t ticks, bool controlled_step, std::uint64_t sequence = 0);
    void record(std::uint64_t sequence, EventType type, EntityId entity, bool accepted, std::string reason = {});
    CommandResult reject(const SimulationCommand& command, std::string reason);
    std::uint32_t component_bit(ComponentType type) const;
    bool valid_component_request(EntityId id, ComponentType type) const;
    bool validate_collision_configuration(const CollisionQueryConfiguration& configuration) const;
    bool validate_pair_response_configuration(const PairResponseConfiguration& configuration) const;
    bool validate_collision_geometry(const std::map<EntityId, Transform>& transforms) const;
    bool validate_collision_state() const;

    std::uint64_t seed_;
    SimulationClock clock_;
    EntityRegistry registry_;
    SpatialIndex spatial_index_;
    std::map<EntityId, std::uint32_t> components_;
    std::map<EntityId, Transform> transforms_;
    std::map<EntityId, PhysicalState> physical_;
    std::map<EntityId, DrawableState> drawable_;
    std::map<EntityId, CollisionShape> colliders_;
    std::map<EntityId, DrawableTransition> transitions_;
    PhysicalSimulationConfig physics_config_;
    bool physics_enabled_ = false;
    bool physics_config_explicit_ = false;
    CollisionQueryConfiguration collision_configuration_;
    bool collision_configuration_explicit_ = false;
    PairResponseConfiguration pair_response_configuration_;
    bool pair_response_configuration_explicit_ = false;
    std::vector<PhysicalContact> contacts_;
    std::vector<PairResponseRecord> pair_response_records_;
    std::vector<WorldEvent> events_;
    std::uint64_t last_sequence_ = 0;
};

struct GearResult {
    double rpm;
    double torque;
    double watts;
};

GearResult gear(unsigned input_teeth, unsigned output_teeth, double rpm, double torque, double efficiency);

struct CircuitResult {
    double current;
    double watts;
};

CircuitResult resistor(double voltage, double resistance);

double slice_radius(double radius, double w);

std::uint64_t cell_seed(std::uint64_t seed, std::int32_t x, std::int32_t y);

struct Organism {
    unsigned trait;
};

struct World {
    std::uint64_t seed;
    std::uint64_t generation = 0;
    std::vector<Organism> organisms;

    void advance(unsigned optimum, unsigned capacity);
};

} // namespace genesis
