#include "genesis/core.hpp"
#include "genesis/collision_impulse.hpp"
#include "multicontact/multicontact.hpp"
#include "frozen_solver.hpp"
#if defined(GENESIS_R2_TEST_INJECTION)
#include "r2_injection.hpp"
#endif

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <numbers>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <utility>

namespace genesis {

namespace {

genesis::frozen3b::Input to_reference_input(const genesis::multicontact::Input& input) {
    genesis::frozen3b::Input out;
    out.bodies.reserve(input.bodies.size());
    out.contacts.reserve(input.contacts.size());
    for (const auto& body : input.bodies) {
        out.bodies.push_back({body.id, static_cast<genesis::frozen3b::BodyKind>(body.kind), body.mass,
                              {body.velocity.x, body.velocity.y, body.velocity.z}, body.active});
    }
    for (const auto& contact : input.contacts) {
        out.contacts.push_back({contact.a, contact.b, {contact.normal.x, contact.normal.y, contact.normal.z}});
    }
    return out;
}

genesis::frozen3b::Result to_reference_result(const genesis::multicontact::Result& result) {
    genesis::frozen3b::Result out;
    out.status = static_cast<genesis::frozen3b::Status>(result.status);
    out.impulses = result.impulses;
    out.island_count = result.island_count;
    out.validated_contacts = result.contacts_validated;
    out.detail = result.detail;
    out.bodies.reserve(result.bodies.size());
    for (const auto& body : result.bodies) {
        out.bodies.push_back({body.id, static_cast<genesis::frozen3b::BodyKind>(body.kind), body.mass,
                              {body.velocity.x, body.velocity.y, body.velocity.z}, body.active});
    }
    return out;
}

bool same_bits(double left, double right) {
    return std::bit_cast<std::uint64_t>(left) == std::bit_cast<std::uint64_t>(right);
}

bool same_certified_response(const genesis::multicontact::Result& expected,
                             const genesis::multicontact::Result& actual) {
    if (expected.status != actual.status || expected.island_count != actual.island_count ||
        expected.contacts_validated != actual.contacts_validated || expected.optimality_certified != actual.optimality_certified ||
        expected.detail != actual.detail || expected.bodies.size() != actual.bodies.size() ||
        expected.impulses.size() != actual.impulses.size() || expected.island_certificates.size() != actual.island_certificates.size() ||
        !same_bits(expected.feasibility_residual, actual.feasibility_residual) ||
        !same_bits(expected.complementarity_residual, actual.complementarity_residual) ||
        !same_bits(expected.optimality_residual, actual.optimality_residual) ||
        !same_bits(expected.certificate_energy_residual, actual.certificate_energy_residual) ||
        !same_bits(expected.certificate_interaction_scale, actual.certificate_interaction_scale) ||
        !same_bits(expected.normalized_certificate_residual, actual.normalized_certificate_residual) ||
        expected.normalized_disposition != actual.normalized_disposition) return false;
    for (std::size_t i = 0; i < expected.bodies.size(); ++i) {
        const auto& a = expected.bodies[i];
        const auto& b = actual.bodies[i];
        if (a.id != b.id || a.kind != b.kind || a.active != b.active || !same_bits(a.mass, b.mass) ||
            !same_bits(a.velocity.x, b.velocity.x) || !same_bits(a.velocity.y, b.velocity.y) ||
            !same_bits(a.velocity.z, b.velocity.z)) return false;
    }
    for (std::size_t i = 0; i < expected.impulses.size(); ++i)
        if (!same_bits(expected.impulses[i], actual.impulses[i])) return false;
    for (std::size_t i = 0; i < expected.island_certificates.size(); ++i) {
        const auto& a = expected.island_certificates[i];
        const auto& b = actual.island_certificates[i];
        if (a.representable != b.representable || a.energy_disposition != b.energy_disposition ||
            a.scale_disposition != b.scale_disposition || a.normalized_disposition != b.normalized_disposition ||
            !same_bits(a.energy, b.energy) || !same_bits(a.scale, b.scale) || !same_bits(a.normalized, b.normalized)) return false;
    }
    return true;
}

bool finite_vec(const Vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool finite_quat(const Quat& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) && std::isfinite(value.w) &&
           (value.x * value.x + value.y * value.y + value.z * value.z + value.w * value.w) > 1e-20;
}

double interpolate(double from, double to, double alpha) {
    return from + (to - from) * alpha;
}

DrawableState interpolate(const DrawableState& from, const DrawableState& to, double alpha) {
    return {
        interpolate(from.construction_line_visibility, to.construction_line_visibility, alpha),
        interpolate(from.hatching_completion, to.hatching_completion, alpha),
        interpolate(from.graphite_density, to.graphite_density, alpha),
        interpolate(from.erasure_amount, to.erasure_amount, alpha),
        interpolate(from.residual_graphite, to.residual_graphite, alpha)
    };
}

bool approximately_equal(double left, double right) {
    const double scale = std::max({1.0, std::abs(left), std::abs(right)});
    return std::abs(left - right) <= 1e-12 * scale;
}

bool approximately_equal(const DrawableState& left, const DrawableState& right) {
    return approximately_equal(left.construction_line_visibility, right.construction_line_visibility) &&
           approximately_equal(left.hatching_completion, right.hatching_completion) &&
           approximately_equal(left.graphite_density, right.graphite_density) &&
           approximately_equal(left.erasure_amount, right.erasure_amount) &&
           approximately_equal(left.residual_graphite, right.residual_graphite);
}

template <typename T>
void write_value(std::ostringstream& out, const T& value) {
    out << std::setprecision(17) << value;
}

void write_vec(std::ostringstream& out, const Vec3& value) {
    write_value(out, value.x); out << ' '; write_value(out, value.y); out << ' '; write_value(out, value.z);
}

void write_quat(std::ostringstream& out, const Quat& value) {
    write_value(out, value.x); out << ' '; write_value(out, value.y); out << ' '; write_value(out, value.z); out << ' '; write_value(out, value.w);
}

void write_drawable(std::ostringstream& out, const DrawableState& value) {
    write_value(out, value.construction_line_visibility); out << ' ';
    write_value(out, value.hatching_completion); out << ' ';
    write_value(out, value.graphite_density); out << ' ';
    write_value(out, value.erasure_amount); out << ' ';
    write_value(out, value.residual_graphite);
}

template <typename T>
bool read_unsigned(std::istringstream& row, T& value) {
    std::string token;
    if (!(row >> token) || token.empty() || token.front() == '-') return false;
    T parsed{};
    const auto result = std::from_chars(token.data(), token.data() + token.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != token.data() + token.size()) return false;
    value = parsed;
    return true;
}

bool read_integer(std::istringstream& row, int& value) {
    std::string token;
    if (!(row >> token) || token.empty()) return false;
    int parsed = 0;
    const auto result = std::from_chars(token.data(), token.data() + token.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != token.data() + token.size()) return false;
    value = parsed;
    return true;
}

template <typename T>
bool read_signed(std::istringstream& row, T& value) {
    std::string token;
    if (!(row >> token) || token.empty()) return false;
    T parsed{};
    const auto result = std::from_chars(token.data(), token.data() + token.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != token.data() + token.size()) return false;
    value = parsed;
    return true;
}

bool read_number(std::istringstream& row, double& value) {
    std::string token;
    if (!(row >> token) || token.empty()) return false;
    std::istringstream number(token);
    number.imbue(std::locale::classic());
    char trailing = 0;
    if (!(number >> value) || (number >> trailing)) return false;
    return true;
}

bool no_more_tokens(std::istringstream& row) {
    std::string extra;
    return !(row >> extra);
}

std::uint64_t hash_text(std::string_view text) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (const unsigned char character : text) {
        hash ^= character;
        hash *= 1099511628211ULL;
    }
    return hash;
}

} // namespace

EntityId make_entity_id(std::uint32_t index, std::uint32_t generation) {
    if (generation == 0 || index == std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("invalid entity id parts");
    }
    return (static_cast<EntityId>(generation) << 32) | static_cast<EntityId>(index + 1U);
}

EntityIdParts split_entity_id(EntityId id) {
    if (!valid_entity_id(id)) return {};
    const auto encoded_index = static_cast<std::uint32_t>(id & 0xffffffffULL);
    return {encoded_index - 1U, static_cast<std::uint32_t>(id >> 32)};
}

bool valid_entity_id(EntityId id) {
    const auto encoded_index = static_cast<std::uint32_t>(id & 0xffffffffULL);
    const auto generation = static_cast<std::uint32_t>(id >> 32);
    return id != invalid_entity_id && encoded_index != 0U && generation != 0U;
}

bool valid_transform(const Transform& value) {
    return finite_vec(value.position) && finite_quat(value.orientation) && finite_vec(value.scale) &&
           value.scale.x > 0.0 && value.scale.y > 0.0 && value.scale.z > 0.0;
}

namespace {

bool valid_body_type(BodyType value) {
    return value == BodyType::Dynamic || value == BodyType::Static || value == BodyType::Kinematic;
}

bool zero_vec(const Vec3& value) { return value.x == 0.0 && value.y == 0.0 && value.z == 0.0; }

BodyType effective_body_type(const PhysicalState& value) {
    // Schema-2/3 legacy states used mass == 0 for static bodies.
    if (value.body_type == BodyType::Dynamic && value.mass == 0.0) return BodyType::Static;
    return value.body_type;
}

bool valid_body_state_combination(const PhysicalState& value, bool extended_schema = false) {
    if (!valid_body_type(value.body_type)) return false;
    // Raw Dynamic/zero-mass is the legacy schema-2/3 representation of an
    // effective Static body. Schema 4 must emit the canonical Static type.
    if (extended_schema && value.body_type == BodyType::Dynamic && value.mass <= 0.0) return false;
    if (value.body_type == BodyType::Kinematic && value.mass <= 0.0) return false;
    if (effective_body_type(value) != BodyType::Dynamic && !zero_vec(value.accumulated_force)) return false;
    if (!value.active && !zero_vec(value.accumulated_force)) return false;
    if (effective_body_type(value) == BodyType::Dynamic && value.mass <= 0.0) return false;
    return true;
}

} // namespace

bool valid_physical_state(const PhysicalState& value) {
    return std::isfinite(value.mass) && value.mass >= 0.0 && finite_vec(value.velocity) &&
           finite_vec(value.accumulated_force) && valid_body_type(value.body_type);
}

namespace {

bool valid_physical_config(const PhysicalSimulationConfig& value, bool allow_long_disabled_interval = false) {
    return std::isfinite(value.fixed_interval_seconds) && value.fixed_interval_seconds > 0.0 &&
           (allow_long_disabled_interval || value.fixed_interval_seconds <= 1.0) && finite_vec(value.gravity) && std::isfinite(value.floor_height) &&
           std::isfinite(value.restitution) && value.restitution >= 0.0 && value.restitution <= 1.0;
}

bool synchronize_physics_timestep(const SimulationClock& clock, const PhysicalSimulationConfig& input,
                                  PhysicalSimulationConfig& output) {
    const double clock_seconds = static_cast<double>(clock.fixed_interval_microseconds()) / 1'000'000.0;
    if (!std::isfinite(clock_seconds) || clock_seconds <= 0.0 || clock_seconds > 1.0) return false;
    output = input;
    output.fixed_interval_seconds = clock_seconds;
    if (!valid_physical_config(output)) return false;
    try {
        (void)DeterministicPhysics(output);
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

} // namespace

bool valid_drawable_state(const DrawableState& value) {
    const auto valid_parameter = [](double parameter) {
        return std::isfinite(parameter) && parameter >= 0.0 && parameter <= 1.0;
    };
    return valid_parameter(value.construction_line_visibility) && valid_parameter(value.hatching_completion) &&
           valid_parameter(value.graphite_density) && valid_parameter(value.erasure_amount) &&
           valid_parameter(value.residual_graphite);
}

DeterministicPhysics::DeterministicPhysics(PhysicalSimulationConfig config) : config_(config) {
    if (!valid_physical_config(config_)) throw std::invalid_argument("invalid physical simulation configuration");
}

const PhysicalSimulationConfig& DeterministicPhysics::config() const { return config_; }

PhysicalStepResult DeterministicPhysics::step(const std::vector<PhysicalBodyInput>& inputs) const {
    std::vector<PhysicalBodyInput> ordered = inputs;
    std::stable_sort(ordered.begin(), ordered.end(), [](const PhysicalBodyInput& left, const PhysicalBodyInput& right) {
        return left.entity < right.entity;
    });
    PhysicalStepResult result;
    result.bodies.reserve(ordered.size());
    for (std::size_t index = 0; index < ordered.size(); ++index) {
        const auto& input = ordered[index];
        if (!valid_entity_id(input.entity) || !valid_transform(input.transform) || !valid_physical_state(input.physical) ||
            !valid_body_state_combination(input.physical)) {
            throw std::invalid_argument("invalid physical body input");
        }
        if (index > 0 && ordered[index - 1].entity == input.entity) {
            throw std::invalid_argument("duplicate physical body entity");
        }

        PhysicalBodyOutput output{input.entity, input.transform, input.physical};
        const auto body_type = effective_body_type(output.physical);
        if (output.physical.active && body_type == BodyType::Dynamic && output.physical.mass > 0.0) {
            const auto dt = config_.fixed_interval_seconds;
            const bool has_force = !zero_vec(output.physical.accumulated_force);
            Vec3 acceleration = config_.gravity;
            if (has_force) {
                const Vec3 force_acceleration{
                    output.physical.accumulated_force.x / output.physical.mass,
                    output.physical.accumulated_force.y / output.physical.mass,
                    output.physical.accumulated_force.z / output.physical.mass};
                if (!finite_vec(force_acceleration)) throw std::overflow_error("force division overflow");
                acceleration.x += force_acceleration.x;
                acceleration.y += force_acceleration.y;
                acceleration.z += force_acceleration.z;
                if (!finite_vec(acceleration)) throw std::overflow_error("total acceleration overflow");
            }
            const Vec3 velocity_increment{acceleration.x * dt, acceleration.y * dt, acceleration.z * dt};
            if (!finite_vec(velocity_increment)) throw std::overflow_error("velocity increment overflow");
            output.physical.velocity.x += velocity_increment.x;
            output.physical.velocity.y += velocity_increment.y;
            output.physical.velocity.z += velocity_increment.z;
            if (!finite_vec(output.physical.velocity)) throw std::overflow_error("candidate velocity overflow");
            const Vec3 position_increment{output.physical.velocity.x * dt, output.physical.velocity.y * dt,
                                          output.physical.velocity.z * dt};
            if (!finite_vec(position_increment)) throw std::overflow_error("position increment overflow");
            output.transform.position.x += position_increment.x;
            output.transform.position.y += position_increment.y;
            output.transform.position.z += position_increment.z;
            if (!valid_transform(output.transform) || !valid_physical_state(output.physical)) {
                throw std::overflow_error("physical integration overflow");
            }
            if (config_.floor_collision) {
                const bool penetrating = output.transform.position.y < config_.floor_height;
                const bool touching = output.transform.position.y == config_.floor_height;
                const bool descending = output.physical.velocity.y < 0.0;
                const bool resting = touching && output.physical.velocity.y == 0.0;
                const bool geometric_contact = penetrating || (touching && (descending || resting));
                if (geometric_contact) {
                    PhysicalContact contact{output.entity, output.transform.position, {0.0, 1.0, 0.0}, false, true,
                                            false, false};
                    if (penetrating) {
                        output.transform.position.y = config_.floor_height;
                        contact.penetration_corrected = true;
                    }
                    if (descending) {
                        output.physical.velocity.y = -output.physical.velocity.y * config_.restitution;
                        contact.velocity_changed = true;
                        contact.bounced = output.physical.velocity.y > 0.0;
                    }
                    contact.point = output.transform.position;
                    result.contacts.push_back(contact);
                }
            }
        } else if (output.physical.active && body_type == BodyType::Kinematic) {
            const auto dt = config_.fixed_interval_seconds;
            const Vec3 position_increment{output.physical.velocity.x * dt, output.physical.velocity.y * dt,
                                          output.physical.velocity.z * dt};
            if (!finite_vec(position_increment)) throw std::overflow_error("kinematic position increment overflow");
            output.transform.position.x += position_increment.x;
            output.transform.position.y += position_increment.y;
            output.transform.position.z += position_increment.z;
            if (!valid_transform(output.transform)) throw std::overflow_error("kinematic position overflow");
        }
        if (!valid_transform(output.transform) || !valid_physical_state(output.physical)) {
            throw std::overflow_error("physical step overflow");
        }
        result.bodies.push_back(output);
    }
    return result;
}

EntityId EntityRegistry::create() {
    std::uint32_t index = 0;
    if (!free_indices_.empty()) {
        index = *std::min_element(free_indices_.begin(), free_indices_.end());
        free_indices_.erase(std::find(free_indices_.begin(), free_indices_.end(), index));
    } else {
        if (slots_.size() >= max_slots || slots_.size() >= std::numeric_limits<std::uint32_t>::max()) {
            throw std::overflow_error("entity registry exhausted");
        }
        index = static_cast<std::uint32_t>(slots_.size());
        slots_.push_back({});
    }
    auto& slot = slots_[index];
    slot.alive = true;
    return make_entity_id(index, slot.generation);
}

bool EntityRegistry::restore(EntityId id) {
    if (!valid_entity_id(id)) return false;
    const auto parts = split_entity_id(id);
    if (parts.index >= max_slots || parts.index == std::numeric_limits<std::uint32_t>::max()) return false;
    if (parts.index >= slots_.size() && parts.generation != 1U) return false;
    if (parts.index >= slots_.size()) {
        const auto old_size = slots_.size();
        slots_.resize(static_cast<std::size_t>(parts.index) + 1U);
        for (std::size_t index = old_size; index < parts.index; ++index) {
            free_indices_.push_back(static_cast<std::uint32_t>(index));
        }
    }
    auto& slot = slots_[parts.index];
    if (slot.alive || slot.generation != parts.generation) return false;
    slot.alive = true;
    free_indices_.erase(std::remove(free_indices_.begin(), free_indices_.end(), parts.index), free_indices_.end());
    return true;
}

bool EntityRegistry::remove(EntityId id) {
    if (!valid_entity_id(id)) return false;
    const auto parts = split_entity_id(id);
    if (parts.index >= slots_.size()) return false;
    auto& slot = slots_[parts.index];
    if (!slot.alive || slot.generation != parts.generation) return false;
    if (slot.generation == std::numeric_limits<std::uint32_t>::max()) {
        throw std::overflow_error("entity generation exhausted");
    }
    slot.alive = false;
    ++slot.generation;
    free_indices_.push_back(parts.index);
    std::sort(free_indices_.begin(), free_indices_.end());
    return true;
}

bool EntityRegistry::alive(EntityId id) const {
    if (!valid_entity_id(id)) return false;
    const auto parts = split_entity_id(id);
    return parts.index < slots_.size() && slots_[parts.index].alive &&
           slots_[parts.index].generation == parts.generation;
}

std::vector<EntityId> EntityRegistry::ids() const {
    std::vector<EntityId> result;
    for (std::uint32_t index = 0; index < slots_.size(); ++index) {
        if (slots_[index].alive) result.push_back(make_entity_id(index, slots_[index].generation));
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::size_t EntityRegistry::size() const {
    return static_cast<std::size_t>(std::count_if(slots_.begin(), slots_.end(), [](const Slot& slot) { return slot.alive; }));
}

EntityRegistrySnapshot EntityRegistry::snapshot() const {
    EntityRegistrySnapshot result;
    result.generations.reserve(slots_.size());
    result.alive.reserve(slots_.size());
    for (const auto& slot : slots_) {
        result.generations.push_back(slot.generation);
        result.alive.push_back(slot.alive ? 1U : 0U);
    }
    result.free_indices = free_indices_;
    return result;
}

void EntityRegistry::restore_snapshot(const EntityRegistrySnapshot& snapshot) {
    if (snapshot.generations.size() != snapshot.alive.size() || snapshot.generations.size() > max_slots) {
        throw std::invalid_argument("invalid entity allocator size");
    }
    std::vector<Slot> next_slots(snapshot.generations.size());
    std::vector<bool> listed_free(snapshot.generations.size(), false);
    for (std::size_t index = 0; index < snapshot.generations.size(); ++index) {
        if (snapshot.generations[index] == 0 || snapshot.alive[index] > 1U) {
            throw std::invalid_argument("invalid entity allocator slot");
        }
        next_slots[index] = {snapshot.generations[index], snapshot.alive[index] != 0U};
    }
    if (!std::is_sorted(snapshot.free_indices.begin(), snapshot.free_indices.end())) {
        throw std::invalid_argument("entity free list is not sorted");
    }
    for (const auto index : snapshot.free_indices) {
        if (index >= next_slots.size() || listed_free[index] || next_slots[index].alive) {
            throw std::invalid_argument("invalid entity free list");
        }
        listed_free[index] = true;
    }
    for (std::size_t index = 0; index < next_slots.size(); ++index) {
        if (next_slots[index].alive == listed_free[index]) {
            throw std::invalid_argument("entity free list does not match slots");
        }
    }
    slots_ = std::move(next_slots);
    free_indices_ = snapshot.free_indices;
}

bool SpatialCell::operator<(const SpatialCell& other) const {
    if (x != other.x) return x < other.x;
    if (y != other.y) return y < other.y;
    return z < other.z;
}

bool SpatialRegion::operator<(const SpatialRegion& other) const {
    if (x != other.x) return x < other.x;
    if (y != other.y) return y < other.y;
    return z < other.z;
}

SpatialIndex::SpatialIndex(double cell_size, std::int64_t region_span_cells)
    : cell_size_(cell_size), region_span_cells_(region_span_cells) {
    if (!std::isfinite(cell_size_) || cell_size_ <= 0.0 || region_span_cells_ <= 0 || region_span_cells_ > max_region_span_cells) {
        throw std::invalid_argument("invalid spatial index configuration");
    }
}

double SpatialIndex::cell_size() const { return cell_size_; }
std::int64_t SpatialIndex::region_span_cells() const { return region_span_cells_; }

SpatialCell SpatialIndex::cell_for_position(const Vec3& position) const {
    if (!finite_vec(position)) throw std::invalid_argument("nonfinite spatial position");
    const auto convert = [this](double coordinate) {
        const double scaled = std::floor(coordinate / cell_size_);
        if (!std::isfinite(scaled) || scaled < -static_cast<double>(max_cell_coordinate) || scaled > static_cast<double>(max_cell_coordinate)) {
            throw std::out_of_range("spatial coordinate out of range");
        }
        return static_cast<std::int64_t>(scaled);
    };
    return {convert(position.x), convert(position.y), convert(position.z)};
}

std::int64_t SpatialIndex::floor_div(std::int64_t value, std::int64_t divisor) {
    if (value >= 0) return value / divisor;
    const auto magnitude = static_cast<std::uint64_t>(-(value + 1)) + 1U;
    const auto divisor_unsigned = static_cast<std::uint64_t>(divisor);
    const auto quotient = magnitude / divisor_unsigned + (magnitude % divisor_unsigned == 0U ? 0U : 1U);
    if (quotient > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw std::out_of_range("spatial floor division out of range");
    }
    return -static_cast<std::int64_t>(quotient);
}

SpatialRegion SpatialIndex::region_for_cell(const SpatialCell& cell) const {
    const auto valid_coordinate = [](std::int64_t value) {
        return value >= -max_cell_coordinate && value <= max_cell_coordinate;
    };
    if (!valid_coordinate(cell.x) || !valid_coordinate(cell.y) || !valid_coordinate(cell.z)) {
        throw std::out_of_range("spatial cell out of range");
    }
    return {floor_div(cell.x, region_span_cells_), floor_div(cell.y, region_span_cells_), floor_div(cell.z, region_span_cells_)};
}

SpatialRegion SpatialIndex::region_for_position(const Vec3& position) const {
    return region_for_cell(cell_for_position(position));
}

bool SpatialIndex::insert(EntityId id, const Vec3& position) {
    if (!valid_entity_id(id) || entity_cells_.find(id) != entity_cells_.end()) return false;
    const auto cell = cell_for_position(position);
    const auto region = region_for_cell(cell);
    cells_[cell].insert(id);
    regions_[region].insert(id);
    entity_cells_.emplace(id, cell);
    return true;
}

bool SpatialIndex::remove(EntityId id) {
    const auto found = entity_cells_.find(id);
    if (found == entity_cells_.end()) return false;
    const auto cell = found->second;
    const auto region = region_for_cell(cell);
    auto cell_found = cells_.find(cell);
    if (cell_found != cells_.end()) {
        cell_found->second.erase(id);
        if (cell_found->second.empty()) cells_.erase(cell_found);
    }
    auto region_found = regions_.find(region);
    if (region_found != regions_.end()) {
        region_found->second.erase(id);
        if (region_found->second.empty()) regions_.erase(region_found);
    }
    entity_cells_.erase(found);
    for (auto& [observer, active] : active_observers_) active.erase(id);
    return true;
}

bool SpatialIndex::update(EntityId id, const Vec3& position) {
    const auto found = entity_cells_.find(id);
    if (!valid_entity_id(id) || found == entity_cells_.end()) return false;
    const auto next_cell = cell_for_position(position);
    if (next_cell == found->second) return true;
    const auto old_cell = found->second;
    const auto old_region = region_for_cell(old_cell);
    const auto next_region = region_for_cell(next_cell);
    cells_[old_cell].erase(id);
    if (cells_[old_cell].empty()) cells_.erase(old_cell);
    regions_[old_region].erase(id);
    if (regions_[old_region].empty()) regions_.erase(old_region);
    cells_[next_cell].insert(id);
    regions_[next_region].insert(id);
    found->second = next_cell;
    return true;
}

std::optional<SpatialCell> SpatialIndex::cell_of(EntityId id) const {
    const auto found = entity_cells_.find(id);
    if (found == entity_cells_.end()) return std::nullopt;
    return found->second;
}

std::vector<EntityId> SpatialIndex::cell_entities(const SpatialCell& cell) const {
    const auto found = cells_.find(cell);
    if (found == cells_.end()) return {};
    return {found->second.begin(), found->second.end()};
}

std::vector<EntityId> SpatialIndex::region_entities(const SpatialRegion& region) const {
    const auto found = regions_.find(region);
    if (found == regions_.end()) return {};
    return {found->second.begin(), found->second.end()};
}

std::vector<EntityId> SpatialIndex::candidate_entities(const SpatialCell& minimum, const SpatialCell& maximum) const {
    if (minimum.x > maximum.x || minimum.y > maximum.y || minimum.z > maximum.z) throw std::invalid_argument("invalid spatial query bounds");
    const auto span = [](std::int64_t low, std::int64_t high) -> std::uint64_t {
        return static_cast<std::uint64_t>(high - low) + 1U;
    };
    const auto x = span(minimum.x, maximum.x);
    const auto y = span(minimum.y, maximum.y);
    const auto z = span(minimum.z, maximum.z);
    if (x > max_query_cells || y > max_query_cells || z > max_query_cells || x > max_query_cells / y || x * y > max_query_cells / z) {
        throw std::invalid_argument("spatial query region too large");
    }
    std::set<EntityId> result;
    for (std::int64_t ix = minimum.x; ix <= maximum.x; ++ix) {
        for (std::int64_t iy = minimum.y; iy <= maximum.y; ++iy) {
            for (std::int64_t iz = minimum.z; iz <= maximum.z; ++iz) {
                const auto found = cells_.find({ix, iy, iz});
                if (found != cells_.end()) result.insert(found->second.begin(), found->second.end());
                if (iz == maximum.z) break;
            }
            if (iy == maximum.y) break;
        }
        if (ix == maximum.x) break;
    }
    return {result.begin(), result.end()};
}

std::vector<EntityId> SpatialIndex::neighboring_entities(const SpatialCell& center, std::int64_t radius_cells) const {
    if (radius_cells < 0 || radius_cells > max_cell_coordinate) throw std::invalid_argument("invalid neighboring-cell radius");
    if (center.x < -max_cell_coordinate || center.x > max_cell_coordinate || center.y < -max_cell_coordinate ||
        center.y > max_cell_coordinate || center.z < -max_cell_coordinate || center.z > max_cell_coordinate ||
        center.x < -max_cell_coordinate + radius_cells || center.x > max_cell_coordinate - radius_cells ||
        center.y < -max_cell_coordinate + radius_cells || center.y > max_cell_coordinate - radius_cells ||
        center.z < -max_cell_coordinate + radius_cells || center.z > max_cell_coordinate - radius_cells) {
        throw std::out_of_range("neighboring-cell query out of range");
    }
    return candidate_entities({center.x - radius_cells, center.y - radius_cells, center.z - radius_cells},
                              {center.x + radius_cells, center.y + radius_cells, center.z + radius_cells});
}

std::vector<EntityId> SpatialIndex::query_aabb(const Vec3& minimum, const Vec3& maximum, const SpatialPositionResolver& resolver) const {
    if (!finite_vec(minimum) || !finite_vec(maximum) || minimum.x > maximum.x || minimum.y > maximum.y || minimum.z > maximum.z) {
        throw std::invalid_argument("invalid spatial AABB");
    }
    const auto candidates = candidate_entities(cell_for_position(minimum), cell_for_position(maximum));
    std::vector<EntityId> result;
    for (const auto id : candidates) {
        const auto position = resolver(id);
        if (!position || !finite_vec(*position)) continue;
        if (position->x >= minimum.x && position->x <= maximum.x && position->y >= minimum.y && position->y <= maximum.y &&
            position->z >= minimum.z && position->z <= maximum.z) result.push_back(id);
    }
    return result;
}

std::vector<EntityId> SpatialIndex::query_radius(const Vec3& center, double radius, const SpatialPositionResolver& resolver) const {
    if (!finite_vec(center) || !std::isfinite(radius) || radius < 0.0 || !std::isfinite(center.x - radius) ||
        !std::isfinite(center.y - radius) || !std::isfinite(center.z - radius) || !std::isfinite(center.x + radius) ||
        !std::isfinite(center.y + radius) || !std::isfinite(center.z + radius)) throw std::invalid_argument("invalid spatial radius");
    const auto candidates = query_aabb({center.x - radius, center.y - radius, center.z - radius},
                                       {center.x + radius, center.y + radius, center.z + radius}, resolver);
    const long double radius_squared = static_cast<long double>(radius) * static_cast<long double>(radius);
    std::vector<EntityId> result;
    for (const auto id : candidates) {
        const auto position = resolver(id);
        if (!position) continue;
        const long double dx = static_cast<long double>(position->x) - center.x;
        const long double dy = static_cast<long double>(position->y) - center.y;
        const long double dz = static_cast<long double>(position->z) - center.z;
        if (dx * dx + dy * dy + dz * dz <= radius_squared) result.push_back(id);
    }
    return result;
}

std::vector<EntityId> SpatialIndex::activation_query(std::uint64_t observer_id, const Vec3& position, double activation_radius,
                                                     std::optional<double> deactivation_radius, const SpatialPositionResolver& resolver) {
    if (deactivation_radius && (*deactivation_radius < activation_radius || !std::isfinite(*deactivation_radius))) {
        throw std::invalid_argument("invalid activation hysteresis");
    }
    const auto candidates = query_radius(position, activation_radius, resolver);
    auto& active = active_observers_[observer_id];
    if (!deactivation_radius) {
        active = std::set<EntityId>(candidates.begin(), candidates.end());
    } else {
        std::set<EntityId> next;
        for (const auto id : active) {
            const auto entity_position = resolver(id);
            if (!entity_position) continue;
            const long double dx = static_cast<long double>(entity_position->x) - position.x;
            const long double dy = static_cast<long double>(entity_position->y) - position.y;
            const long double dz = static_cast<long double>(entity_position->z) - position.z;
            const long double distance_squared = dx * dx + dy * dy + dz * dz;
            const long double limit = static_cast<long double>(*deactivation_radius) * static_cast<long double>(*deactivation_radius);
            if (distance_squared <= limit) next.insert(id);
        }
        next.insert(candidates.begin(), candidates.end());
        active = std::move(next);
    }
    return {active.begin(), active.end()};
}

void SpatialIndex::clear_activation(std::uint64_t observer_id) { active_observers_.erase(observer_id); }
std::size_t SpatialIndex::size() const { return entity_cells_.size(); }

void SpatialIndex::clear() {
    cells_.clear(); regions_.clear(); entity_cells_.clear(); active_observers_.clear();
}

bool CollisionCandidatePair::operator<(const CollisionCandidatePair& other) const {
    if (first != other.first) return first < other.first;
    return second < other.second;
}

namespace {

bool valid_collision_aabb(const CollisionAabb& value) {
    return finite_vec(value.minimum) && finite_vec(value.maximum) && value.minimum.x <= value.maximum.x &&
           value.minimum.y <= value.maximum.y && value.minimum.z <= value.maximum.z;
}

bool collision_filter_matches(const CollisionShape& left, const CollisionShape& right) {
    return left.enabled && right.enabled && (left.category_bits & right.collision_mask) != 0U &&
           (right.category_bits & left.collision_mask) != 0U;
}

CollisionCandidatePair canonical_pair(EntityId left, EntityId right) {
    return left < right ? CollisionCandidatePair{left, right} : CollisionCandidatePair{right, left};
}

std::uint64_t inclusive_span(std::int64_t minimum, std::int64_t maximum) {
    if (minimum > maximum) throw std::invalid_argument("invalid collision cell range");
    const auto difference = static_cast<std::uint64_t>(maximum) - static_cast<std::uint64_t>(minimum);
    return difference + 1U;
}

}

bool valid_collision_shape(const CollisionShape& shape) {
    // Zero category bits are invalid. A zero mask is a valid explicit
    // no-collision filter for enabled shapes; disabled shapes retain the
    // historical requirement for a nonzero mask and are omitted from buckets.
    if (shape.category_bits == 0U || ((!shape.enabled) && shape.collision_mask == 0U)) return false;
    if (shape.type == ColliderShapeType::Sphere) {
        return std::isfinite(shape.radius) && shape.radius > 0.0 && finite_vec(shape.half_extents);
    }
    if (shape.type == ColliderShapeType::Aabb) {
        return finite_vec(shape.half_extents) && shape.half_extents.x > 0.0 && shape.half_extents.y > 0.0 &&
               shape.half_extents.z > 0.0 && std::isfinite(shape.radius) && shape.radius > 0.0;
    }
    return false;
}

CollisionAabb collision_bounds(const CollisionProxy& proxy) {
    if (!valid_entity_id(proxy.entity) || !finite_vec(proxy.center) || !valid_collision_shape(proxy.shape)) {
        throw std::invalid_argument("invalid collision proxy");
    }
    Vec3 extent;
    if (proxy.shape.type == ColliderShapeType::Sphere) {
        extent = {proxy.shape.radius, proxy.shape.radius, proxy.shape.radius};
    } else {
        extent = proxy.shape.half_extents;
    }
    const CollisionAabb result{{proxy.center.x - extent.x, proxy.center.y - extent.y, proxy.center.z - extent.z},
                               {proxy.center.x + extent.x, proxy.center.y + extent.y, proxy.center.z + extent.z}};
    if (!valid_collision_aabb(result)) throw std::overflow_error("collision bounds are nonfinite");
    return result;
}

bool collision_aabb_overlap(const CollisionAabb& left, const CollisionAabb& right) {
    if (!valid_collision_aabb(left) || !valid_collision_aabb(right)) return false;
    return left.minimum.x <= right.maximum.x && right.minimum.x <= left.maximum.x &&
           left.minimum.y <= right.maximum.y && right.minimum.y <= left.maximum.y &&
           left.minimum.z <= right.maximum.z && right.minimum.z <= left.maximum.z;
}

ConservativeBroadPhase::ConservativeBroadPhase(double cell_size, std::int64_t region_span_cells)
    : cell_size_(cell_size), region_span_cells_(region_span_cells) {
    if (!std::isfinite(cell_size_) || cell_size_ <= 0.0 || region_span_cells_ <= 0 ||
        region_span_cells_ > SpatialIndex::max_region_span_cells) {
        throw std::invalid_argument("invalid broad-phase configuration");
    }
}

double ConservativeBroadPhase::cell_size() const { return cell_size_; }

std::vector<CollisionCandidatePair> ConservativeBroadPhase::generate_candidates(
    const std::vector<CollisionProxy>& proxies) const {
    CollisionWorkloadLimits limits;
    limits.max_proxy_count = EntityRegistry::max_slots;
    limits.max_cells_per_proxy = SpatialIndex::max_query_cells;
    limits.max_total_cell_memberships = std::numeric_limits<std::uint64_t>::max();
    limits.max_pair_examinations = std::numeric_limits<std::uint64_t>::max();
    limits.max_unique_candidate_pairs = std::numeric_limits<std::uint64_t>::max();
    const auto result = query(proxies, limits);
    if (!result.succeeded()) {
        if (result.status == CollisionQueryStatus::PerProxyCellLimitExceeded ||
            result.status == CollisionQueryStatus::AggregateMembershipLimitExceeded ||
            result.status == CollisionQueryStatus::PairExaminationLimitExceeded ||
            result.status == CollisionQueryStatus::CandidateCountLimitExceeded ||
            result.status == CollisionQueryStatus::ProxyCountLimitExceeded) {
            throw std::length_error(result.failure_reason);
        }
        throw std::invalid_argument(result.failure_reason);
    }
    return result.candidates;
}

CollisionQueryResult ConservativeBroadPhase::query(const std::vector<CollisionProxy>& proxies,
                                                   const CollisionWorkloadLimits& limits) const {
    CollisionQueryResult result;
    result.proxy_count = proxies.size();
    if (limits.max_proxy_count == 0 || limits.max_cells_per_proxy == 0 || limits.max_total_cell_memberships == 0 ||
        limits.max_pair_examinations == 0 || limits.max_unique_candidate_pairs == 0 ||
        limits.max_cells_per_proxy > SpatialIndex::max_query_cells || proxies.size() > limits.max_proxy_count) {
        result.status = proxies.size() > limits.max_proxy_count ? CollisionQueryStatus::ProxyCountLimitExceeded
                                                                 : CollisionQueryStatus::InvalidConfiguration;
        result.failure_reason = proxies.size() > limits.max_proxy_count ? "collision proxy count limit exceeded"
                                                                         : "invalid collision workload limits";
        result.failure_stage = "configuration";
        return result;
    }
    SpatialIndex index(cell_size_, region_span_cells_);
    struct ProxyMetadata {
        EntityId entity = invalid_entity_id;
        CollisionAabb bounds;
        SpatialCell minimum;
        SpatialCell maximum;
        std::uint64_t memberships = 0;
        bool enabled = false;
    };
    std::vector<ProxyMetadata> metadata;
    metadata.reserve(proxies.size());
    std::map<EntityId, CollisionAabb> bounds;
    std::map<EntityId, CollisionShape> shapes;
    CollisionQueryStatus preflight_status = CollisionQueryStatus::Success;
    std::string preflight_reason;
    std::string preflight_stage;
    std::uint64_t total_memberships = 0;
    auto note_failure = [&](CollisionQueryStatus status, std::string reason, std::string stage) {
        if (preflight_status == CollisionQueryStatus::Success) {
            preflight_status = status;
            preflight_reason = std::move(reason);
            preflight_stage = std::move(stage);
        }
    };
    for (const auto& proxy : proxies) {
        CollisionAabb box;
        try {
            box = collision_bounds(proxy);
        } catch (const std::exception& error) {
            note_failure(CollisionQueryStatus::InvalidGeometry, error.what(), "proxy_preflight");
            continue;
        }
        if (!bounds.emplace(proxy.entity, box).second) {
            note_failure(CollisionQueryStatus::InvalidInput, "duplicate collision proxy entity", "proxy_preflight");
            continue;
        }
        shapes.emplace(proxy.entity, proxy.shape);
        ++result.validated_proxy_count;
        if (!proxy.shape.enabled) {
            ++result.disabled_proxy_count;
            metadata.push_back({proxy.entity, box, {}, {}, 0, false});
            continue;
        }
        ++result.enabled_proxy_count;
        SpatialCell minimum;
        SpatialCell maximum;
        try {
            minimum = index.cell_for_position(box.minimum);
            maximum = index.cell_for_position(box.maximum);
        } catch (const std::exception& error) {
            note_failure(CollisionQueryStatus::InvalidGeometry, error.what(), "proxy_preflight");
            continue;
        }
        const auto x = inclusive_span(minimum.x, maximum.x);
        const auto y = inclusive_span(minimum.y, maximum.y);
        const auto z = inclusive_span(minimum.z, maximum.z);
        if (x > limits.max_cells_per_proxy || y > limits.max_cells_per_proxy || z > limits.max_cells_per_proxy ||
            x > limits.max_cells_per_proxy / y || x * y > limits.max_cells_per_proxy / z) {
            note_failure(CollisionQueryStatus::PerProxyCellLimitExceeded, "collision proxy cell-span limit exceeded", "proxy_preflight");
            continue;
        }
        const auto memberships = x * y * z;
        if (total_memberships > std::numeric_limits<std::uint64_t>::max() - memberships) {
            note_failure(CollisionQueryStatus::AggregateMembershipLimitExceeded, "collision cell-membership arithmetic overflow", "membership_preflight");
        } else {
            total_memberships += memberships;
        }
        metadata.push_back({proxy.entity, box, minimum, maximum, memberships, true});
    }
    result.aggregate_cell_memberships = total_memberships;
    result.preflight_cell_memberships = total_memberships;
    if (total_memberships > limits.max_total_cell_memberships) {
        note_failure(CollisionQueryStatus::AggregateMembershipLimitExceeded,
                     "aggregate collision cell-membership limit exceeded", "membership_preflight");
    }
    if (preflight_status != CollisionQueryStatus::Success) {
        result.status = preflight_status;
        result.failure_reason = preflight_reason;
        result.failure_stage = preflight_stage;
        result.candidates.clear();
        return result;
    }

    std::map<SpatialCell, std::set<EntityId>> cells;
    for (const auto& item : metadata) {
        if (!item.enabled) continue;
        for (std::int64_t ix = item.minimum.x; ix <= item.maximum.x; ++ix) {
            for (std::int64_t iy = item.minimum.y; iy <= item.maximum.y; ++iy) {
                for (std::int64_t iz = item.minimum.z; iz <= item.maximum.z; ++iz) {
                    const auto inserted = cells[{ix, iy, iz}].insert(item.entity);
                    if (inserted.second) ++result.actual_bucket_membership_insertions;
                }
            }
        }
    }
    result.occupied_cell_count = cells.size();

    std::uint64_t total_possible_pairs = 0;
    bool pair_overflow = false;
    for (const auto& [cell, ids] : cells) {
        (void)cell;
        const auto n = static_cast<std::uint64_t>(ids.size());
        const auto possible = n < 2U ? 0U : (n * (n - 1U)) / 2U;
        if (total_possible_pairs > std::numeric_limits<std::uint64_t>::max() - possible) {
            pair_overflow = true;
            continue;
        }
        total_possible_pairs += possible;
    }
    result.potential_pair_examinations = total_possible_pairs;
    if (pair_overflow || total_possible_pairs > limits.max_pair_examinations) {
        result.status = CollisionQueryStatus::PairExaminationLimitExceeded;
        result.failure_reason = pair_overflow ? "collision pair-examination arithmetic overflow"
                                              : "collision pair-examination limit exceeded";
        result.failure_stage = "pair_preflight";
        result.candidates.clear();
        return result;
    }

    std::set<CollisionCandidatePair> pairs;
    for (const auto& [cell, ids] : cells) {
        (void)cell;
        for (auto left = ids.begin(); left != ids.end(); ++left) {
            for (auto right = std::next(left); right != ids.end(); ++right) {
                ++result.actual_pair_examinations;
                ++result.pair_examinations;
                const auto& left_shape = shapes.at(*left);
                const auto& right_shape = shapes.at(*right);
                if (collision_filter_matches(left_shape, right_shape) && collision_aabb_overlap(bounds.at(*left), bounds.at(*right))) {
                    const auto candidate = canonical_pair(*left, *right);
                    if (pairs.find(candidate) != pairs.end()) continue;
                    if (pairs.size() >= limits.max_unique_candidate_pairs) {
                        result.status = CollisionQueryStatus::CandidateCountLimitExceeded;
                        result.failure_reason = "unique collision-candidate limit exceeded";
                        result.failure_stage = "candidate_enumeration";
                        result.candidates.clear();
                        result.unique_candidate_count = 0;
                        return result;
                    }
                    pairs.insert(candidate);
                    ++result.actual_unique_candidate_insertions;
                }
            }
        }
    }
    result.unique_candidate_count = pairs.size();
    result.candidates.assign(pairs.begin(), pairs.end());
    result.status = CollisionQueryStatus::Success;
    return result;
}

std::vector<CollisionCandidatePair> ConservativeBroadPhase::brute_force_candidates(
    const std::vector<CollisionProxy>& proxies) const {
    std::vector<CollisionAabb> bounds;
    bounds.reserve(proxies.size());
    std::set<EntityId> ids;
    for (const auto& proxy : proxies) {
        if (!ids.insert(proxy.entity).second) throw std::invalid_argument("duplicate collision proxy entity");
        bounds.push_back(collision_bounds(proxy));
    }
    std::set<CollisionCandidatePair> pairs;
    for (std::size_t i = 0; i < proxies.size(); ++i) {
        for (std::size_t j = i + 1; j < proxies.size(); ++j) {
            if (collision_filter_matches(proxies[i].shape, proxies[j].shape) && collision_aabb_overlap(bounds[i], bounds[j])) {
                pairs.insert(canonical_pair(proxies[i].entity, proxies[j].entity));
            }
        }
    }
    return {pairs.begin(), pairs.end()};
}

std::string ConservativeBroadPhase::serialize(const std::vector<CollisionProxy>& proxies) {
    if (proxies.size() > EntityRegistry::max_slots) throw std::length_error("collision proxy count exceeds capacity");
    std::set<EntityId> ids;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    auto ensure_size = [&out]() {
        if (out.tellp() > static_cast<std::streamoff>(SimulationWorld::max_serialized_bytes)) {
            throw std::length_error("serialized collision state exceeds size limit");
        }
    };
    out << "GENESIS_COLLISION 1\nCOUNT " << proxies.size() << "\n";
    ensure_size();
    for (const auto& proxy : proxies) {
        (void)collision_bounds(proxy);
        if (!ids.insert(proxy.entity).second) throw std::invalid_argument("duplicate collision proxy entity");
        out << "PROXY " << proxy.entity << ' ' << static_cast<unsigned>(proxy.shape.type) << ' ';
        write_vec(out, proxy.center); out << ' ';
        write_value(out, proxy.shape.radius); out << ' '; write_vec(out, proxy.shape.half_extents); out << ' ';
        out << proxy.shape.category_bits << ' ' << proxy.shape.collision_mask << ' ' << (proxy.shape.enabled ? 1 : 0) << "\n";
        ensure_size();
    }
    out << "END\n";
    ensure_size();
    return out.str();
}

std::vector<CollisionProxy> ConservativeBroadPhase::deserialize(std::string_view encoded) {
    if (encoded.size() > SimulationWorld::max_serialized_bytes) throw std::invalid_argument("collision state exceeds size limit");
    std::istringstream input{std::string(encoded)};
    input.imbue(std::locale::classic());
    std::string line, tag;
    if (!std::getline(input, line)) throw std::invalid_argument("empty collision state");
    std::istringstream header(line); header.imbue(std::locale::classic());
    std::uint32_t version = 0;
    if (!(header >> tag) || tag != "GENESIS_COLLISION" || !read_unsigned(header, version) || version != 1U || !no_more_tokens(header)) {
        throw std::invalid_argument("unsupported collision schema");
    }
    if (!std::getline(input, line)) throw std::invalid_argument("missing collision count");
    std::istringstream count_row(line); count_row.imbue(std::locale::classic());
    std::uint64_t count = 0;
    if (!(count_row >> tag) || tag != "COUNT" || !read_unsigned(count_row, count) || count > EntityRegistry::max_slots || !no_more_tokens(count_row)) {
        throw std::invalid_argument("invalid collision count");
    }
    std::vector<CollisionProxy> result;
    result.reserve(static_cast<std::size_t>(count));
    std::set<EntityId> ids;
    for (std::uint64_t i = 0; i < count; ++i) {
        if (!std::getline(input, line)) throw std::invalid_argument("truncated collision state");
        std::istringstream row(line); row.imbue(std::locale::classic());
        CollisionProxy proxy;
        std::uint32_t type = 0;
        int enabled = 0;
        if (!(row >> tag) || tag != "PROXY" || !read_unsigned(row, proxy.entity) || !read_unsigned(row, type) || type > 1U ||
            !read_number(row, proxy.center.x) || !read_number(row, proxy.center.y) || !read_number(row, proxy.center.z) ||
            !read_number(row, proxy.shape.radius) || !read_number(row, proxy.shape.half_extents.x) ||
            !read_number(row, proxy.shape.half_extents.y) || !read_number(row, proxy.shape.half_extents.z) ||
            !read_unsigned(row, proxy.shape.category_bits) || !read_unsigned(row, proxy.shape.collision_mask) ||
            !read_integer(row, enabled) || (enabled != 0 && enabled != 1) || !no_more_tokens(row)) {
            throw std::invalid_argument("invalid collision proxy");
        }
        proxy.shape.type = static_cast<ColliderShapeType>(type);
        proxy.shape.enabled = enabled != 0;
        if (!valid_entity_id(proxy.entity) || !ids.insert(proxy.entity).second || !valid_collision_shape(proxy.shape) || !finite_vec(proxy.center)) {
            throw std::invalid_argument("invalid collision proxy state");
        }
        // Validate the same derived world-space bounds as the writer and
        // broad phase. Finite fields alone are insufficient because center
        // plus/minus extent may overflow.
        (void)collision_bounds(proxy);
        result.push_back(proxy);
    }
    if (!std::getline(input, line)) throw std::invalid_argument("missing collision terminator");
    std::istringstream end_row(line); end_row.imbue(std::locale::classic());
    if (!(end_row >> tag) || tag != "END" || !no_more_tokens(end_row) || std::getline(input, line)) {
        throw std::invalid_argument("invalid collision terminator");
    }
    return result;
}

SimulationClock::SimulationClock(std::uint64_t fixed_interval_microseconds)
    : fixed_interval_microseconds_(fixed_interval_microseconds) {
    if (fixed_interval_microseconds_ == 0) throw std::invalid_argument("fixed interval must be positive");
}

std::uint64_t SimulationClock::tick() const { return tick_; }
std::uint64_t SimulationClock::fixed_interval_microseconds() const { return fixed_interval_microseconds_; }
bool SimulationClock::paused() const { return paused_; }
void SimulationClock::pause() { paused_ = true; }
void SimulationClock::resume() { paused_ = false; }
bool SimulationClock::can_advance(std::uint64_t ticks) const {
    return ticks <= std::numeric_limits<std::uint64_t>::max() - tick_;
}
void SimulationClock::restore(std::uint64_t tick, bool paused) { tick_ = tick; paused_ = paused; }

bool SimulationClock::advance() {
    if (paused_) return false;
    step();
    return true;
}

void SimulationClock::step() {
    if (tick_ == std::numeric_limits<std::uint64_t>::max()) throw std::overflow_error("simulation tick exhausted");
    ++tick_;
}

SimulationWorld::SimulationWorld(std::uint64_t seed, std::uint64_t fixed_interval_microseconds,
                                 double spatial_cell_size, std::int64_t region_span_cells)
    : seed_(seed), clock_(fixed_interval_microseconds), spatial_index_(spatial_cell_size, region_span_cells) {
    physics_config_.fixed_interval_seconds = static_cast<double>(fixed_interval_microseconds) / 1'000'000.0;
}

std::uint64_t SimulationWorld::seed() const { return seed_; }
const SimulationClock& SimulationWorld::clock() const { return clock_; }
const SpatialIndex& SimulationWorld::spatial_index() const { return spatial_index_; }

std::vector<EntityId> SimulationWorld::activation_query(std::uint64_t observer_id, const Vec3& position,
                                                        double activation_radius, std::optional<double> deactivation_radius) {
    const SpatialPositionResolver resolver = [this](EntityId id) -> std::optional<Vec3> {
        const auto* value = transform(id);
        return value ? std::optional<Vec3>(value->position) : std::nullopt;
    };
    return spatial_index_.activation_query(observer_id, position, activation_radius, deactivation_radius, resolver);
}

void SimulationWorld::clear_activation(std::uint64_t observer_id) { spatial_index_.clear_activation(observer_id); }

EntityId SimulationWorld::create_entity() {
    if (registry_.size() >= max_live_entities) throw std::overflow_error("world live entity capacity exhausted");
    return registry_.create();
}

bool SimulationWorld::remove_entity(EntityId id) {
    if (!registry_.remove(id)) return false;
    spatial_index_.remove(id);
    components_.erase(id); transforms_.erase(id); physical_.erase(id); drawable_.erase(id); colliders_.erase(id); transitions_.erase(id);
    return true;
}

bool SimulationWorld::alive(EntityId id) const { return registry_.alive(id); }
std::vector<EntityId> SimulationWorld::entity_ids() const { return registry_.ids(); }

std::uint32_t SimulationWorld::component_bit(ComponentType type) const {
    return 1U << static_cast<std::uint8_t>(type);
}

bool SimulationWorld::valid_component_request(EntityId id, ComponentType type) const {
    return alive(id) && static_cast<std::uint8_t>(type) >= 1U && static_cast<std::uint8_t>(type) <= 4U;
}

bool SimulationWorld::register_component(EntityId id, ComponentType type) {
    if (!valid_component_request(id, type)) return false;
    const auto bit = component_bit(type);
    if ((components_[id] & bit) != 0) return false;
    components_[id] |= bit;
    if (type == ComponentType::Transform) {
        transforms_.emplace(id, Transform{});
        spatial_index_.insert(id, Transform{}.position);
    }
    if (type == ComponentType::Physical) physical_.emplace(id, PhysicalState{});
    if (type == ComponentType::Drawable) drawable_.emplace(id, DrawableState{});
    if (type == ComponentType::Collider) {
        try {
            if (!has_component(id, ComponentType::Transform)) throw std::invalid_argument("collider requires Transform");
            (void)collision_bounds({id, transforms_.at(id).position, CollisionShape{}});
        } catch (const std::exception&) {
            components_[id] &= ~bit;
            if (components_[id] == 0) components_.erase(id);
            return false;
        }
        colliders_.emplace(id, CollisionShape{});
        if (collision_configuration_.enabled && !validate_collision_state()) {
            colliders_.erase(id);
            components_[id] &= ~bit;
            if (components_[id] == 0) components_.erase(id);
            return false;
        }
    }
    return true;
}

bool SimulationWorld::remove_component(EntityId id, ComponentType type) {
    if (!valid_component_request(id, type) || !has_component(id, type)) return false;
    components_[id] &= ~component_bit(type);
    if (type == ComponentType::Transform) {
        transforms_.erase(id);
        spatial_index_.remove(id);
        colliders_.erase(id);
        components_[id] &= ~component_bit(ComponentType::Collider);
        const auto physical = physical_.find(id);
        if (physical != physical_.end()) physical->second.accumulated_force = {};
    }
    if (type == ComponentType::Physical) physical_.erase(id);
    if (type == ComponentType::Drawable) { drawable_.erase(id); transitions_.erase(id); }
    if (type == ComponentType::Collider) colliders_.erase(id);
    if (components_[id] == 0) components_.erase(id);
    return true;
}

bool SimulationWorld::has_component(EntityId id, ComponentType type) const {
    if (!alive(id) || static_cast<std::uint8_t>(type) < 1U || static_cast<std::uint8_t>(type) > 4U) return false;
    const auto found = components_.find(id);
    return found != components_.end() && (found->second & component_bit(type)) != 0;
}

bool SimulationWorld::set_transform(EntityId id, const Transform& value) {
    if (!valid_component_request(id, ComponentType::Transform) || !has_component(id, ComponentType::Transform) || !valid_transform(value)) return false;
    if (const auto collider_it = colliders_.find(id); collider_it != colliders_.end()) {
        try { (void)collision_bounds({id, value.position, collider_it->second}); }
        catch (const std::exception&) { return false; }
    }
    const auto previous = transforms_.at(id);
    try {
        const auto destination = spatial_index_.cell_for_position(value.position);
        (void)spatial_index_.region_for_cell(destination);
        if (!spatial_index_.cell_of(id).has_value() || !spatial_index_.update(id, value.position)) return false;
    } catch (const std::invalid_argument&) {
        return false;
    } catch (const std::out_of_range&) {
        return false;
    }
    transforms_[id] = value;
    if (collision_configuration_.enabled && !validate_collision_state()) {
        (void)spatial_index_.update(id, previous.position);
        transforms_[id] = previous;
        return false;
    }
    return true;
}

bool SimulationWorld::set_physical(EntityId id, const PhysicalState& value) {
    if (!valid_component_request(id, ComponentType::Physical) || !has_component(id, ComponentType::Physical) || !valid_physical_state(value)) return false;
    const auto current = physical_.find(id);
    PhysicalState normalized = value;
    if (!normalized.active && !zero_vec(normalized.accumulated_force)) {
        // An active-to-inactive transition may explicitly discard a pending
        // force. Repeated injection into an already inactive body is rejected.
        if (current == physical_.end() || !current->second.active) return false;
        normalized.accumulated_force = {};
    }
    const auto effective = effective_body_type(normalized);
    if (normalized.body_type == BodyType::Kinematic && normalized.mass <= 0.0) return false;
    if (zero_vec(normalized.accumulated_force) && current != physical_.end() && !zero_vec(current->second.accumulated_force) &&
        normalized.active && effective == BodyType::Dynamic && effective_body_type(current->second) == BodyType::Dynamic &&
        normalized.mass > 0.0 && physics_enabled_ && has_component(id, ComponentType::Transform)) {
        // The legacy aggregate payload has no field-presence bit. A zero
        // accumulator therefore means "not supplied" for ordinary property
        // updates; explicit clearing is provided by clear_forces().
        normalized.accumulated_force = current->second.accumulated_force;
    }
    if (effective != BodyType::Dynamic && !zero_vec(normalized.accumulated_force)) return false;
    if (effective == BodyType::Dynamic && normalized.mass == 0.0 && !zero_vec(normalized.accumulated_force)) return false;
    if (!zero_vec(normalized.accumulated_force) &&
        (!physics_enabled_ || !has_component(id, ComponentType::Transform) || !normalized.active ||
         effective != BodyType::Dynamic || normalized.mass <= 0.0)) return false;
    physical_[id] = normalized;
    return true;
}

bool SimulationWorld::set_drawable(EntityId id, const DrawableState& value) {
    if (!valid_component_request(id, ComponentType::Drawable) || !has_component(id, ComponentType::Drawable) || !valid_drawable_state(value)) return false;
    drawable_[id] = value;
    transitions_.erase(id);
    return true;
}

bool SimulationWorld::set_collider(EntityId id, const CollisionShape& value) {
    if (!valid_component_request(id, ComponentType::Collider) || !has_component(id, ComponentType::Collider) ||
        !has_component(id, ComponentType::Transform) || !valid_collision_shape(value)) return false;
    try { (void)collision_bounds({id, transforms_.at(id).position, value}); }
    catch (const std::exception&) { return false; }
    const auto previous = colliders_.at(id);
    colliders_[id] = value;
    if (collision_configuration_.enabled && !validate_collision_state()) {
        colliders_[id] = previous;
        return false;
    }
    return true;
}

const Transform* SimulationWorld::transform(EntityId id) const {
    if (!alive(id)) return nullptr;
    const auto found = transforms_.find(id); return found == transforms_.end() ? nullptr : &found->second;
}
const PhysicalState* SimulationWorld::physical(EntityId id) const {
    if (!alive(id)) return nullptr;
    const auto found = physical_.find(id); return found == physical_.end() ? nullptr : &found->second;
}
const DrawableState* SimulationWorld::drawable(EntityId id) const {
    if (!alive(id)) return nullptr;
    const auto found = drawable_.find(id); return found == drawable_.end() ? nullptr : &found->second;
}

const CollisionShape* SimulationWorld::collider(EntityId id) const {
    if (!alive(id)) return nullptr;
    const auto found = colliders_.find(id); return found == colliders_.end() ? nullptr : &found->second;
}

const Vec3* SimulationWorld::accumulated_force(EntityId id) const {
    if (!alive(id)) return nullptr;
    const auto found = physical_.find(id); return found == physical_.end() ? nullptr : &found->second.accumulated_force;
}

BodyType SimulationWorld::body_type(EntityId id) const {
    const auto* state = physical(id);
    return state ? effective_body_type(*state) : BodyType::Static;
}

bool SimulationWorld::start_drawable_transition(EntityId id, const DrawableState& target, std::uint64_t duration_ticks) {
    if (!has_component(id, ComponentType::Drawable) || !valid_drawable_state(target)) return false;
    const auto current = drawable_.at(id);
    if (duration_ticks == 0) {
        drawable_[id] = target;
        transitions_.erase(id);
        return true;
    }
    if (clock_.tick() > std::numeric_limits<std::uint64_t>::max() - duration_ticks) return false;
    transitions_[id] = {current, target, clock_.tick(), duration_ticks};
    return true;
}

bool SimulationWorld::configure_physics(const PhysicalSimulationConfig& config, bool enabled) {
    // Pair response cannot be restored if either of its prerequisites is
    // disabled. Reject before normalizing or clearing any accumulated force.
    if (!enabled && pair_response_configuration_.enabled) return false;
    if (!valid_physical_config(config, !enabled)) return false;
    PhysicalSimulationConfig normalized = config;
    if (enabled) {
        if (!synchronize_physics_timestep(clock_, config, normalized)) return false;
    } else {
        const double clock_seconds = static_cast<double>(clock_.fixed_interval_microseconds()) / 1'000'000.0;
        if (!std::isfinite(clock_seconds) || clock_seconds <= 0.0 || !valid_physical_config(config, true)) return false;
        normalized.fixed_interval_seconds = clock_seconds;
    }
    physics_config_ = normalized;
    physics_config_explicit_ = true;
    if (!enabled) {
        for (auto& [id, state] : physical_) state.accumulated_force = {};
    }
    physics_enabled_ = enabled;
    return true;
}

bool SimulationWorld::set_physics_enabled(bool enabled) {
    // Do not silently disable pair response. The caller must explicitly turn
    // off pair response before disabling its physics prerequisite.
    if (!enabled && pair_response_configuration_.enabled) return false;
    if (enabled) {
        PhysicalSimulationConfig normalized;
        if (!synchronize_physics_timestep(clock_, physics_config_, normalized)) return false;
        physics_config_ = normalized;
    }
    if (!enabled) {
        for (auto& [id, state] : physical_) state.accumulated_force = {};
    }
    physics_enabled_ = enabled;
    return true;
}

bool SimulationWorld::physics_enabled() const { return physics_enabled_; }
const PhysicalSimulationConfig& SimulationWorld::physics_config() const { return physics_config_; }
std::vector<PhysicalContact> SimulationWorld::contacts() const { return contacts_; }

bool SimulationWorld::validate_collision_configuration(const CollisionQueryConfiguration& configuration) const {
    return std::isfinite(configuration.cell_size) && configuration.cell_size > 0.0 &&
           configuration.region_span_cells > 0 && configuration.region_span_cells <= SpatialIndex::max_region_span_cells &&
           configuration.limits.max_proxy_count > 0 && configuration.limits.max_proxy_count <= max_live_entities &&
           configuration.limits.max_cells_per_proxy > 0 && configuration.limits.max_cells_per_proxy <= SpatialIndex::max_query_cells &&
           configuration.limits.max_total_cell_memberships > 0 && configuration.limits.max_total_cell_memberships <= 10'000'000 &&
           configuration.limits.max_pair_examinations > 0 && configuration.limits.max_pair_examinations <= 100'000'000 &&
           configuration.limits.max_unique_candidate_pairs > 0 && configuration.limits.max_unique_candidate_pairs <= 1'000'000;
}

bool SimulationWorld::validate_pair_response_configuration(const PairResponseConfiguration& configuration) const {
    const bool valid_mode = configuration.mode == PairResponseMode::LegacyIsolatedPair ||
                            configuration.mode == PairResponseMode::SimultaneousContactExact;
    const bool valid_restitution = configuration.mode == PairResponseMode::SimultaneousContactExact
                                       ? configuration.restitution == 0.0
                                       : true;
    return valid_mode && valid_restitution && std::isfinite(configuration.restitution) && configuration.restitution >= 0.0 &&
           configuration.restitution <= 1.0 && configuration.max_narrow_phase_candidates > 0 &&
           configuration.max_narrow_phase_candidates <= 1'000'000 &&
           configuration.max_impulse_evaluations > 0 && configuration.max_impulse_evaluations <= 1'000'000;
}

bool SimulationWorld::validate_collision_geometry(const std::map<EntityId, Transform>& transforms) const {
    try {
        for (const auto& [id, shape] : colliders_) {
            const auto transform_it = transforms.find(id);
            if (transform_it == transforms.end() || !valid_transform(transform_it->second)) return false;
            (void)collision_bounds({id, transform_it->second.position, shape});
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::vector<CollisionProxy> SimulationWorld::extract_collision_proxies() const {
    std::vector<CollisionProxy> result;
    result.reserve(colliders_.size());
    for (const auto id : entity_ids()) {
        const auto collider_it = colliders_.find(id);
        if (collider_it == colliders_.end()) continue;
        const auto transform_it = transforms_.find(id);
        if (transform_it == transforms_.end()) throw std::logic_error("live collider has no Transform");
        const CollisionProxy proxy{id, transform_it->second.position, collider_it->second};
        (void)collision_bounds(proxy);
        if (collider_it->second.enabled) result.push_back(proxy);
    }
    return result;
}

CollisionQueryResult SimulationWorld::query_collisions() const {
    CollisionQueryResult result;
    try {
        ConservativeBroadPhase broad_phase(collision_configuration_.cell_size, collision_configuration_.region_span_cells);
        std::vector<CollisionProxy> all_proxies;
        all_proxies.reserve(colliders_.size());
        for (const auto id : entity_ids()) {
            const auto collider_it = colliders_.find(id);
            if (collider_it == colliders_.end()) continue;
            const auto transform_it = transforms_.find(id);
            if (transform_it == transforms_.end()) throw std::logic_error("live collider has no Transform");
            const CollisionProxy proxy{id, transform_it->second.position, collider_it->second};
            (void)collision_bounds(proxy);
            all_proxies.push_back(proxy);
        }
        result = broad_phase.query(all_proxies, collision_configuration_.limits);
    } catch (const std::exception& error) {
        result.status = CollisionQueryStatus::InternalInvariantViolation;
        result.failure_reason = error.what();
        result.candidates.clear();
    }
    return result;
}

bool SimulationWorld::validate_collision_state() const {
    return query_collisions().succeeded();
}

bool SimulationWorld::configure_collision(const CollisionQueryConfiguration& configuration) {
    // Pair response depends on broad-phase processing. Reject a prerequisite
    // disable transactionally while response remains enabled.
    if (!configuration.enabled && pair_response_configuration_.enabled) return false;
    if (!validate_collision_configuration(configuration)) return false;
    const auto previous = collision_configuration_;
    const auto previous_explicit = collision_configuration_explicit_;
    collision_configuration_ = configuration;
    collision_configuration_explicit_ = true;
    if (configuration.enabled && !validate_collision_state()) {
        collision_configuration_ = previous;
        collision_configuration_explicit_ = previous_explicit;
        return false;
    }
    return true;
}

bool SimulationWorld::set_collision_enabled(bool enabled) {
    auto configuration = collision_configuration_;
    configuration.enabled = enabled;
    return configure_collision(configuration);
}

const CollisionQueryConfiguration& SimulationWorld::collision_configuration() const {
    return collision_configuration_;
}

bool SimulationWorld::configure_pair_response(const PairResponseConfiguration& configuration) {
    if (!validate_pair_response_configuration(configuration)) return false;
    if (configuration.enabled && (!physics_enabled_ || !collision_configuration_.enabled)) return false;
    pair_response_configuration_ = configuration;
    pair_response_configuration_explicit_ = true;
    return true;
}

const PairResponseConfiguration& SimulationWorld::pair_response_configuration() const {
    return pair_response_configuration_;
}

std::vector<PairResponseRecord> SimulationWorld::pair_responses() const {
    return pair_response_records_;
}

bool SimulationWorld::apply_force(EntityId id, const Vec3& force) {
    if (!physics_enabled_ || !alive(id) || !has_component(id, ComponentType::Transform) ||
        !has_component(id, ComponentType::Physical) || !finite_vec(force)) return false;
    auto found = physical_.find(id);
    if (found == physical_.end() || !found->second.active || effective_body_type(found->second) != BodyType::Dynamic ||
        found->second.mass <= 0.0) return false;
    Vec3 candidate = found->second.accumulated_force;
    candidate.x += force.x; candidate.y += force.y; candidate.z += force.z;
    if (!finite_vec(candidate)) return false;
    found->second.accumulated_force = candidate;
    return true;
}

bool SimulationWorld::apply_impulse(EntityId id, const Vec3& impulse) {
    if (!physics_enabled_ || !alive(id) || !has_component(id, ComponentType::Physical) ||
        !has_component(id, ComponentType::Transform) || !finite_vec(impulse)) return false;
    auto found = physical_.find(id);
    if (found == physical_.end() || !found->second.active || effective_body_type(found->second) != BodyType::Dynamic ||
        found->second.mass <= 0.0) return false;
    const Vec3 delta{impulse.x / found->second.mass, impulse.y / found->second.mass, impulse.z / found->second.mass};
    if (!finite_vec(delta)) return false;
    Vec3 candidate = found->second.velocity;
    candidate.x += delta.x; candidate.y += delta.y; candidate.z += delta.z;
    if (!finite_vec(candidate)) return false;
    found->second.velocity = candidate;
    return true;
}

bool SimulationWorld::set_body_type(EntityId id, BodyType requested) {
    if (!alive(id) || !has_component(id, ComponentType::Physical) || !valid_body_type(requested)) return false;
    auto found = physical_.find(id);
    if (found == physical_.end()) return false;
    const auto current = effective_body_type(found->second);
    if (current == requested) return true;
    if ((requested == BodyType::Dynamic || requested == BodyType::Kinematic) && found->second.mass <= 0.0) return false;
    PhysicalState next = found->second;
    next.body_type = requested;
    next.accumulated_force = {};
    found->second = next;
    return true;
}

bool SimulationWorld::set_kinematic_velocity(EntityId id, const Vec3& velocity) {
    if (!alive(id) || !has_component(id, ComponentType::Physical) || !finite_vec(velocity)) return false;
    auto found = physical_.find(id);
    if (found == physical_.end() || !found->second.active || effective_body_type(found->second) != BodyType::Kinematic) return false;
    found->second.velocity = velocity;
    return true;
}

bool SimulationWorld::clear_forces(EntityId id) {
    if (!alive(id) || !has_component(id, ComponentType::Physical)) return false;
    auto found = physical_.find(id);
    if (found == physical_.end()) return false;
    found->second.accumulated_force = {};
    return true;
}

bool SimulationWorld::advance_one_tick(bool controlled_step, std::uint64_t sequence) {
    if (!controlled_step && clock_.paused()) return false;
    if (!clock_.can_advance(1)) throw std::overflow_error("simulation tick exhausted");

    const auto next_tick = clock_.tick() + 1U;
    auto next_drawable = drawable_;
    auto next_transitions = transitions_;
    for (auto it = next_transitions.begin(); it != next_transitions.end();) {
        const auto& transition = it->second;
        const auto elapsed = next_tick > transition.start_tick ? next_tick - transition.start_tick : 0;
        if (elapsed >= transition.duration_ticks) {
            next_drawable[it->first] = transition.target;
            it = next_transitions.erase(it);
            continue;
        }
        const double alpha = static_cast<double>(elapsed) / static_cast<double>(transition.duration_ticks);
        const auto value = interpolate(transition.from, transition.target, alpha);
        if (!valid_drawable_state(value)) throw std::overflow_error("drawable transition produced invalid state");
        next_drawable[it->first] = value;
        ++it;
    }

    if (!physics_enabled_) {
        if (controlled_step) clock_.step();
        else if (!clock_.advance()) return false;
        drawable_ = std::move(next_drawable);
        transitions_ = std::move(next_transitions);
        contacts_.clear();
        pair_response_records_.clear();
        return true;
    }

    DeterministicPhysics physics(physics_config_);
    std::vector<PhysicalBodyInput> inputs;
    inputs.reserve(physical_.size());
    for (const auto id : entity_ids()) {
        const auto transform_it = transforms_.find(id);
        const auto physical_it = physical_.find(id);
        if (transform_it == transforms_.end() || physical_it == physical_.end()) continue;
        if (!valid_transform(transform_it->second) || !valid_physical_state(physical_it->second)) {
            throw std::invalid_argument("invalid authoritative physical input");
        }
        inputs.push_back({id, transform_it->second, physical_it->second});
    }

    // Stage all derived spatial changes in a copy. Ordinary validation failures
    // therefore cannot leave transforms, components, or index membership partial.
    const auto result = physics.step(inputs);
    if (result.bodies.size() != inputs.size()) throw std::invalid_argument("physical output is incomplete");
    SpatialIndex staged_spatial = spatial_index_;
    std::set<EntityId> output_ids;
    for (const auto& body : result.bodies) {
        if (!alive(body.entity) || !has_component(body.entity, ComponentType::Transform) ||
            !has_component(body.entity, ComponentType::Physical) || !output_ids.insert(body.entity).second ||
            !valid_transform(body.transform) || !valid_physical_state(body.physical) ||
            (effective_body_type(body.physical) == BodyType::Dynamic && body.physical.mass <= 0.0 &&
             !zero_vec(body.physical.accumulated_force)) ||
            (effective_body_type(body.physical) != BodyType::Dynamic && !zero_vec(body.physical.accumulated_force)) ||
            (!body.physical.active && !zero_vec(body.physical.accumulated_force))) {
            throw std::invalid_argument("physical output identity or state rejected");
        }
        try {
            (void)staged_spatial.cell_for_position(body.transform.position);
            (void)staged_spatial.region_for_position(body.transform.position);
        } catch (const std::exception&) {
            throw std::out_of_range("physical output outside spatial domain");
        }
        if (!staged_spatial.update(body.entity, body.transform.position)) {
            throw std::invalid_argument("physical spatial membership update rejected");
        }
    }
    if (output_ids.size() != inputs.size()) throw std::invalid_argument("physical output missing entity");
    for (const auto& contact : result.contacts) {
        if (output_ids.find(contact.entity) == output_ids.end() || !contact.contact_detected ||
            !finite_vec(contact.point) || !finite_vec(contact.normal) || contact.normal != Vec3{0.0, 1.0, 0.0}) {
            throw std::invalid_argument("physical contact record rejected");
        }
    }

    std::map<EntityId, Transform> staged_transforms = transforms_;
    std::map<EntityId, PhysicalState> staged_physical = physical_;
    for (const auto& body : result.bodies) {
        staged_transforms[body.entity] = body.transform;
        staged_physical[body.entity] = body.physical;
    }
    // Collider geometry is an authoritative invariant even when integrated
    // broad-phase processing is disabled. Workload eligibility is conditional;
    // finite derived bounds are not.
    if (!validate_collision_geometry(staged_transforms)) {
        throw std::invalid_argument("staged collider geometry rejected");
    }
    std::vector<PairResponseRecord> staged_pair_responses;
    if (collision_configuration_.enabled) {
        std::vector<CollisionProxy> staged_proxies;
        staged_proxies.reserve(colliders_.size());
        for (const auto id : entity_ids()) {
            const auto collider_it = colliders_.find(id);
            if (collider_it == colliders_.end()) continue;
            const auto transform_it = staged_transforms.find(id);
            if (transform_it == staged_transforms.end()) throw std::logic_error("staged collider has no Transform");
            const CollisionProxy proxy{id, transform_it->second.position, collider_it->second};
            (void)collision_bounds(proxy);
            staged_proxies.push_back(proxy);
        }
        ConservativeBroadPhase broad_phase(collision_configuration_.cell_size, collision_configuration_.region_span_cells);
        const auto query = broad_phase.query(staged_proxies, collision_configuration_.limits);
        if (!query.succeeded()) throw std::length_error(query.failure_reason);

        if (pair_response_configuration_.enabled &&
            pair_response_configuration_.mode == PairResponseMode::LegacyIsolatedPair) {
            if (!physics_enabled_) throw std::length_error("pair response requires enabled physics");
            if (query.candidates.size() > pair_response_configuration_.max_narrow_phase_candidates) {
                throw std::length_error("pair-response narrow-phase candidate limit exceeded");
            }
            std::map<EntityId, CollisionProxy> proxies_by_id;
            for (const auto& proxy : staged_proxies) proxies_by_id.emplace(proxy.entity, proxy);
            struct EligibleContact {
                NarrowPhaseResult contact;
                EntityId dynamic_a = invalid_entity_id;
                EntityId dynamic_b = invalid_entity_id;
            };
            std::vector<EligibleContact> eligible;
            eligible.reserve(query.candidates.size());
            std::set<EntityId> dynamic_endpoints;
            auto has_ground_contact = [&](EntityId id) {
                return std::any_of(result.contacts.begin(), result.contacts.end(), [id](const PhysicalContact& contact) {
                    return contact.entity == id && contact.contact_detected;
                });
            };
            for (const auto& pair : query.candidates) {
                const auto left = proxies_by_id.find(pair.first);
                const auto right = proxies_by_id.find(pair.second);
                if (left == proxies_by_id.end() || right == proxies_by_id.end()) {
                    throw std::invalid_argument("pair-response proxy binding rejected");
                }
                const auto contact = evaluate_narrow_phase(left->second, right->second);
                if (contact.status == NarrowPhaseStatus::Separated || contact.status == NarrowPhaseStatus::Filtered ||
                    contact.status == NarrowPhaseStatus::Disabled) continue;
                if (contact.status != NarrowPhaseStatus::Contact) {
                    throw std::invalid_argument("mandatory pair narrow-phase result rejected");
                }
                const auto physical_a = staged_physical.find(pair.first);
                const auto physical_b = staged_physical.find(pair.second);
                if (physical_a == staged_physical.end() || physical_b == staged_physical.end()) {
                    // Collider-only entities remain geometric-only until an
                    // explicit binding mechanism is authorized.
                    continue;
                }
                const auto type_a = effective_body_type(physical_a->second);
                const auto type_b = effective_body_type(physical_b->second);
                if (!physical_a->second.active || !physical_b->second.active ||
                    (type_a != BodyType::Dynamic && type_b != BodyType::Dynamic)) continue;
                if ((type_a == BodyType::Dynamic && has_ground_contact(pair.first)) ||
                    (type_b == BodyType::Dynamic && has_ground_contact(pair.second))) {
                    throw std::length_error("pair response conflicts with ground contact");
                }
                const EntityId dynamic_a = type_a == BodyType::Dynamic ? pair.first : invalid_entity_id;
                const EntityId dynamic_b = type_b == BodyType::Dynamic ? pair.second : invalid_entity_id;
                if ((dynamic_a != invalid_entity_id && !dynamic_endpoints.insert(dynamic_a).second) ||
                    (dynamic_b != invalid_entity_id && !dynamic_endpoints.insert(dynamic_b).second)) {
                    throw std::length_error("shared dynamic pair-response endpoint rejected");
                }
                eligible.push_back({contact, dynamic_a, dynamic_b});
            }
            if (eligible.size() > pair_response_configuration_.max_impulse_evaluations) {
                throw std::length_error("pair-response impulse-evaluation limit exceeded");
            }
            for (const auto& item : eligible) {
                const auto a = staged_physical.at(item.contact.pair.first);
                const auto b = staged_physical.at(item.contact.pair.second);
                CollisionImpulseInput input;
                input.pair = item.contact.pair;
                input.contact = item.contact;
                input.restitution = pair_response_configuration_.restitution;
                input.body_a = {item.contact.pair.first, effective_body_type(a), a.active, true, a.mass, a.velocity};
                input.body_b = {item.contact.pair.second, effective_body_type(b), b.active, true, b.mass, b.velocity};
                const auto impulse = evaluate_collision_impulse(input);
                if (impulse.status == CollisionImpulseStatus::InvalidInput ||
                    impulse.status == CollisionImpulseStatus::UnsupportedNumericalRange) {
                    throw std::invalid_argument("mandatory pair impulse result rejected");
                }
                if (impulse.status == CollisionImpulseStatus::AppliedImpulse) {
                    auto& next_a = staged_physical.at(item.contact.pair.first);
                    auto& next_b = staged_physical.at(item.contact.pair.second);
                    if (effective_body_type(next_a) == BodyType::Dynamic) next_a.velocity = impulse.candidate_velocity_a;
                    if (effective_body_type(next_b) == BodyType::Dynamic) next_b.velocity = impulse.candidate_velocity_b;
                    if (!finite_vec(next_a.velocity) || !finite_vec(next_b.velocity)) {
                        throw std::overflow_error("pair-response candidate velocity rejected");
                    }
                }
                staged_pair_responses.push_back({item.contact.pair, static_cast<std::uint8_t>(item.contact.status),
                                                 static_cast<std::uint8_t>(item.contact.classification),
                                                 static_cast<std::uint8_t>(impulse.status), impulse.impulse_a,
                                                 impulse.impulse_b, impulse.candidate_velocity_a,
                                                 impulse.candidate_velocity_b, impulse.normal_impulse_magnitude});
            }
        } else if (pair_response_configuration_.enabled &&
                   pair_response_configuration_.mode == PairResponseMode::SimultaneousContactExact) {
            if (pair_response_configuration_.restitution != 0.0) {
                throw std::invalid_argument("simultaneous-contact response requires zero restitution");
            }
            if (query.candidates.size() > pair_response_configuration_.max_narrow_phase_candidates) {
                throw std::length_error("simultaneous-contact narrow-phase candidate limit exceeded");
            }
            std::map<EntityId, CollisionProxy> proxies_by_id;
            for (const auto& proxy : staged_proxies) proxies_by_id.emplace(proxy.entity, proxy);
            struct EligibleContact { NarrowPhaseResult contact; };
            std::vector<EligibleContact> eligible;
            eligible.reserve(query.candidates.size());
            auto has_ground_contact = [&](EntityId id) {
                return std::any_of(result.contacts.begin(), result.contacts.end(), [id](const PhysicalContact& contact) {
                    return contact.entity == id && contact.contact_detected;
                });
            };
            for (const auto& pair : query.candidates) {
                const auto left = proxies_by_id.find(pair.first);
                const auto right = proxies_by_id.find(pair.second);
                if (left == proxies_by_id.end() || right == proxies_by_id.end()) {
                    throw std::invalid_argument("simultaneous-contact proxy binding rejected");
                }
                const auto contact = evaluate_narrow_phase(left->second, right->second);
                if (contact.status == NarrowPhaseStatus::Separated || contact.status == NarrowPhaseStatus::Filtered ||
                    contact.status == NarrowPhaseStatus::Disabled) continue;
                if (contact.status != NarrowPhaseStatus::Contact) {
                    throw std::invalid_argument("simultaneous-contact narrow-phase result rejected");
                }
                const auto physical_a = staged_physical.find(pair.first);
                const auto physical_b = staged_physical.find(pair.second);
                if (physical_a == staged_physical.end() || physical_b == staged_physical.end()) continue;
                const auto type_a = effective_body_type(physical_a->second);
                const auto type_b = effective_body_type(physical_b->second);
                if (!physical_a->second.active || !physical_b->second.active ||
                    (type_a != BodyType::Dynamic && type_b != BodyType::Dynamic)) continue;
                if ((type_a == BodyType::Dynamic && has_ground_contact(pair.first)) ||
                    (type_b == BodyType::Dynamic && has_ground_contact(pair.second))) {
                    throw std::length_error("simultaneous-contact response conflicts with ground contact");
                }
                eligible.push_back({contact});
            }
            if (eligible.size() > pair_response_configuration_.max_impulse_evaluations) {
                throw std::length_error("simultaneous-contact impulse-evaluation limit exceeded");
            }

            std::map<EntityId, std::vector<std::size_t>> adjacency;
            for (std::size_t index = 0; index < eligible.size(); ++index) {
                const auto& pair = eligible[index].contact.pair;
                adjacency[pair.first].push_back(index);
                adjacency[pair.second].push_back(index);
            }
            std::set<EntityId> visited;
            for (const auto& [root, unused] : adjacency) {
                (void)unused;
                if (!visited.insert(root).second) continue;
                std::vector<EntityId> island_ids{root};
                for (std::size_t cursor = 0; cursor < island_ids.size(); ++cursor) {
                    const auto id = island_ids[cursor];
                    for (const auto contact_index : adjacency[id]) {
                        const auto& pair = eligible[contact_index].contact.pair;
                        const auto other = pair.first == id ? pair.second : pair.first;
                        if (visited.insert(other).second) island_ids.push_back(other);
                    }
                }
                std::sort(island_ids.begin(), island_ids.end());
                std::vector<std::size_t> island_contacts;
                for (std::size_t index = 0; index < eligible.size(); ++index) {
                    const auto& pair = eligible[index].contact.pair;
                    if (std::binary_search(island_ids.begin(), island_ids.end(), pair.first) &&
                        std::binary_search(island_ids.begin(), island_ids.end(), pair.second)) {
                        island_contacts.push_back(index);
                    }
                }
                if (island_ids.size() > 8U || island_contacts.size() > 8U) {
                    throw std::length_error("simultaneous-contact island exceeds protected R8 domain");
                }
                genesis::multicontact::Input input;
                input.bodies.reserve(island_ids.size());
                std::map<EntityId, Vec3> solver_input_velocities;
                for (const auto id : island_ids) {
                    const auto& state = staged_physical.at(id);
                    solver_input_velocities.emplace(id, state.velocity);
                    genesis::multicontact::Body body;
                    body.id = id;
                    body.kind = static_cast<std::uint8_t>(effective_body_type(state));
                    body.mass = state.mass;
                    body.velocity = {state.velocity.x, state.velocity.y, state.velocity.z};
                    body.active = state.active;
                    input.bodies.push_back(body);
                }
                input.contacts.reserve(island_contacts.size());
                for (const auto contact_index : island_contacts) {
                    const auto& contact = eligible[contact_index].contact;
                    input.contacts.push_back({contact.pair.first, contact.pair.second,
                                             {contact.normal.x, contact.normal.y, contact.normal.z}});
                }
                auto solved = genesis::multicontact::solve_direct(input);
                const auto certified_solution = solved;
#if defined(GENESIS_R2_TEST_INJECTION)
                genesis::r2_injection::mutate(solved);
#endif
                if (!same_certified_response(certified_solution, solved)) {
                    throw std::invalid_argument("simultaneous-contact immutable certified response mismatch");
                }
                std::string reference_reason;
                if (!genesis::frozen3b::validate_assembled_response_shared(
                        to_reference_input(input), to_reference_result(solved), reference_reason)) {
                    throw std::invalid_argument("simultaneous-contact protected R8 validator rejected: " + reference_reason);
                }
                if (solved.status != genesis::multicontact::Status::SupportedSolution &&
                    solved.status != genesis::multicontact::Status::NoResponseRequired) {
                    throw std::length_error(std::string("simultaneous-contact R8 rejection: ") + solved.detail);
                }
                if (solved.status == genesis::multicontact::Status::SupportedSolution &&
                    !solved.optimality_certified) {
                    throw std::invalid_argument("simultaneous-contact R8 certificate not established");
                }
                if (solved.bodies.size() != island_ids.size() || solved.impulses.size() != island_contacts.size()) {
                    throw std::invalid_argument("simultaneous-contact R8 output cardinality rejected");
                }
                std::set<EntityId> solved_ids;
                for (const auto& body : solved.bodies) {
                    if (!std::binary_search(island_ids.begin(), island_ids.end(), body.id) ||
                        !solved_ids.insert(body.id).second || !std::isfinite(body.mass) ||
                        !finite_vec({body.velocity.x, body.velocity.y, body.velocity.z})) {
                        throw std::invalid_argument("simultaneous-contact R8 body ownership rejected");
                    }
                    auto& state = staged_physical.at(body.id);
                    const auto type = effective_body_type(state);
                    if (body.kind != static_cast<std::uint8_t>(type) || body.active != state.active || body.mass != state.mass) {
                        throw std::invalid_argument("simultaneous-contact R8 body metadata rejected");
                    }
                    if (type != BodyType::Dynamic &&
                        (body.velocity.x != state.velocity.x || body.velocity.y != state.velocity.y || body.velocity.z != state.velocity.z)) {
                        throw std::invalid_argument("simultaneous-contact non-dynamic velocity changed");
                    }
                    if (type == BodyType::Dynamic) {
                        state.velocity = {body.velocity.x, body.velocity.y, body.velocity.z};
                    }
                }
                if (solved_ids.size() != island_ids.size()) {
                    throw std::invalid_argument("simultaneous-contact R8 body set incomplete");
                }
                for (std::size_t local = 0; local < island_contacts.size(); ++local) {
                    const auto contact_index = island_contacts[local];
                    const auto& contact = eligible[contact_index].contact;
                    const double magnitude = solved.impulses[local];
                    if (!std::isfinite(magnitude) || magnitude < 0.0) {
                        throw std::invalid_argument("simultaneous-contact impulse rejected");
                    }
                    const Vec3 impulse_b = {contact.normal.x * magnitude, contact.normal.y * magnitude,
                                            contact.normal.z * magnitude};
                    const Vec3 impulse_a = {-impulse_b.x, -impulse_b.y, -impulse_b.z};
                    const auto impulse_status = magnitude == 0.0 ? CollisionImpulseStatus::ValidContactNoImpulse
                                                                 : CollisionImpulseStatus::AppliedImpulse;
                    staged_pair_responses.push_back({contact.pair, static_cast<std::uint8_t>(contact.status),
                                                     static_cast<std::uint8_t>(contact.classification),
                                                     static_cast<std::uint8_t>(impulse_status), impulse_a, impulse_b,
                                                     staged_physical.at(contact.pair.first).velocity,
                                                     staged_physical.at(contact.pair.second).velocity, magnitude});
                }
                // The published body velocities must be reproducible from the
                // exact staged solver inputs and the returned contact impulses.
                // This closes the test-only candidate-corruption boundary while
                // preserving the protected solver and its contact ordering.
                for (const auto id : island_ids) {
                    Vec3 expected = solver_input_velocities.at(id);
                    const auto& state = staged_physical.at(id);
                    for (std::size_t local = 0; local < island_contacts.size(); ++local) {
                        const auto& contact = eligible[island_contacts[local]].contact;
                        const double magnitude = solved.impulses[local];
                        const Vec3 impulse{contact.normal.x * magnitude, contact.normal.y * magnitude,
                                           contact.normal.z * magnitude};
                        const double sign = id == contact.pair.first ? -1.0 : id == contact.pair.second ? 1.0 : 0.0;
                        if (sign != 0.0 && effective_body_type(state) == BodyType::Dynamic) {
                            expected.x += sign * impulse.x / state.mass;
                            expected.y += sign * impulse.y / state.mass;
                            expected.z += sign * impulse.z / state.mass;
                        }
                    }
                    const Vec3 actual = state.velocity;
                    const auto close = [](double a, double b) {
                        return std::isfinite(a) && std::isfinite(b) &&
                               std::abs(a - b) <= 1e-12 * (1.0 + std::max(std::abs(a), std::abs(b)));
                    };
                    if (!close(actual.x, expected.x) || !close(actual.y, expected.y) || !close(actual.z, expected.z)) {
                        throw std::invalid_argument("simultaneous-contact published velocity mismatch");
                    }
                }
            }
        }
    } else if (pair_response_configuration_.enabled) {
        throw std::length_error("pair response requires enabled broad-phase processing");
    }

    // Commit only after every proposed body, spatial destination, transition,
    // contact, and clock boundary has passed validation.
    for (const auto& body : result.bodies) {
        transforms_[body.entity] = body.transform;
        auto committed = staged_physical.at(body.entity);
        if (committed.active && effective_body_type(committed) == BodyType::Dynamic && committed.mass > 0.0) {
            committed.accumulated_force = {};
        }
        physical_[body.entity] = committed;
    }
    spatial_index_ = std::move(staged_spatial);
    drawable_ = std::move(next_drawable);
    transitions_ = std::move(next_transitions);
    contacts_ = result.contacts;
    pair_response_records_ = std::move(staged_pair_responses);
    if (controlled_step) clock_.step();
    else if (!clock_.advance()) return false;
    for (const auto& contact : contacts_) {
        WorldEvent event{clock_.tick(), sequence, EventType::PhysicalContact, contact.entity, true, "physical contact", contact};
        events_.push_back(std::move(event));
    }
    for (const auto& response : pair_response_records_) {
        WorldEvent event{clock_.tick(), sequence, EventType::PairResponseCommitted, response.pair.first, true,
                         "pair response committed", std::nullopt};
        events_.push_back(std::move(event));
    }
    return true;
}

bool SimulationWorld::advance_ticks(std::uint64_t ticks, bool controlled_step, std::uint64_t sequence) {
    if (ticks > max_advancement_ticks_per_command) throw std::invalid_argument("advance workload exceeds command limit");
    if (!controlled_step && clock_.paused()) return false;
    if (!clock_.can_advance(ticks)) throw std::overflow_error("simulation tick request overflows");
    bool advanced = false;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        advanced = advance_one_tick(controlled_step, sequence) || advanced;
    }
    return advanced;
}

void SimulationWorld::record(std::uint64_t sequence, EventType type, EntityId entity, bool accepted, std::string reason) {
    events_.push_back({clock_.tick(), sequence, type, entity, accepted, std::move(reason), std::nullopt});
}

CommandResult SimulationWorld::reject(const SimulationCommand& command, std::string reason) {
    record(command.sequence, EventType::CommandRejected, invalid_entity_id, false, reason);
    return {false, invalid_entity_id, std::move(reason)};
}

CommandResult SimulationWorld::apply(const SimulationCommand& command) {
    if (command.sequence == 0 || command.sequence <= last_sequence_) return reject(command, "command sequence must increase");
    last_sequence_ = command.sequence;
    return std::visit([this, &command](const auto& payload) -> CommandResult {
        using T = std::decay_t<decltype(payload)>;
        if constexpr (std::is_same_v<T, CreateEntityCommand>) {
            try {
                const auto id = create_entity(); record(command.sequence, EventType::EntityCreated, id, true); return {true, id, "created"};
            } catch (const std::overflow_error&) {
                return reject(command, "world entity capacity exhausted");
            }
        } else if constexpr (std::is_same_v<T, RemoveEntityCommand>) {
            if (!remove_entity(payload.id)) return reject(command, "invalid or stale entity");
            record(command.sequence, EventType::EntityRemoved, payload.id, true); return {true, invalid_entity_id, "removed"};
        } else if constexpr (std::is_same_v<T, RegisterComponentCommand>) {
            if (!register_component(payload.id, payload.type)) return reject(command, "component registration rejected");
            record(command.sequence, EventType::ComponentChanged, payload.id, true); return {true, invalid_entity_id, "component registered"};
        } else if constexpr (std::is_same_v<T, RemoveComponentCommand>) {
            if (!remove_component(payload.id, payload.type)) return reject(command, "component removal rejected");
            record(command.sequence, EventType::ComponentChanged, payload.id, true); return {true, invalid_entity_id, "component removed"};
        } else if constexpr (std::is_same_v<T, UpdateTransformCommand>) {
            if (!set_transform(payload.id, payload.value)) return reject(command, "transform update rejected");
            record(command.sequence, EventType::TransformChanged, payload.id, true); return {true, invalid_entity_id, "transform updated"};
        } else if constexpr (std::is_same_v<T, UpdatePhysicalCommand>) {
            if (!set_physical(payload.id, payload.value)) return reject(command, "physical update rejected");
            record(command.sequence, EventType::PhysicalChanged, payload.id, true); return {true, invalid_entity_id, "physical state updated"};
        } else if constexpr (std::is_same_v<T, UpdateDrawableCommand>) {
            if (!set_drawable(payload.id, payload.value)) return reject(command, "drawable update rejected");
            record(command.sequence, EventType::DrawableChanged, payload.id, true); return {true, invalid_entity_id, "drawable state updated"};
        } else if constexpr (std::is_same_v<T, StartDrawableTransitionCommand>) {
            if (!start_drawable_transition(payload.id, payload.target, payload.duration_ticks)) return reject(command, "drawable transition rejected");
            record(command.sequence, EventType::DrawableTransitionStarted, payload.id, true); return {true, invalid_entity_id, "drawable transition started"};
        } else if constexpr (std::is_same_v<T, AdvanceSimulationCommand>) {
            if (payload.ticks == 0) return reject(command, "advance requires at least one tick");
            try {
                advance_ticks(payload.ticks, false, command.sequence);
            } catch (const std::invalid_argument&) {
                return reject(command, "advance workload exceeds command limit");
            } catch (const std::length_error&) {
                return reject(command, "collision workload limit rejected physical tick");
            } catch (const std::out_of_range&) {
                return reject(command, "physical tick spatial validation rejected");
            } catch (const std::overflow_error&) {
                return reject(command, "advance request overflows simulation tick");
            }
            record(command.sequence, EventType::SimulationAdvanced, invalid_entity_id, true); return {true, invalid_entity_id, "simulation advanced"};
        } else if constexpr (std::is_same_v<T, PauseSimulationCommand>) {
            clock_.pause();
            record(command.sequence, EventType::SimulationPaused, invalid_entity_id, true);
            return {true, invalid_entity_id, "simulation paused"};
        } else if constexpr (std::is_same_v<T, ResumeSimulationCommand>) {
            clock_.resume();
            record(command.sequence, EventType::SimulationResumed, invalid_entity_id, true);
            return {true, invalid_entity_id, "simulation resumed"};
        } else if constexpr (std::is_same_v<T, StepSimulationCommand>) {
            if (payload.ticks == 0) return reject(command, "step requires at least one tick");
            try {
                advance_ticks(payload.ticks, true, command.sequence);
            } catch (const std::invalid_argument&) {
                return reject(command, "step workload exceeds command limit");
            } catch (const std::length_error&) {
                return reject(command, "collision workload limit rejected physical tick");
            } catch (const std::out_of_range&) {
                return reject(command, "physical tick spatial validation rejected");
            } catch (const std::overflow_error&) {
                return reject(command, "step request overflows simulation tick");
            }
            record(command.sequence, EventType::SimulationStepped, invalid_entity_id, true); return {true, invalid_entity_id, "simulation stepped"};
        } else if constexpr (std::is_same_v<T, ConfigurePhysicsCommand>) {
            if (!configure_physics(payload.config, payload.enabled)) return reject(command, "physics configuration rejected");
            record(command.sequence, EventType::PhysicsConfigured, invalid_entity_id, true);
            return {true, invalid_entity_id, payload.enabled ? "physics enabled" : "physics configured disabled"};
        } else if constexpr (std::is_same_v<T, ApplyForceCommand>) {
            if (!apply_force(payload.id, payload.force)) return reject(command, "force application rejected");
            record(command.sequence, EventType::ForceApplied, payload.id, true);
            return {true, invalid_entity_id, "force applied"};
        } else if constexpr (std::is_same_v<T, ApplyImpulseCommand>) {
            if (!apply_impulse(payload.id, payload.impulse)) return reject(command, "impulse application rejected");
            record(command.sequence, EventType::ImpulseApplied, payload.id, true);
            return {true, invalid_entity_id, "impulse applied"};
        } else if constexpr (std::is_same_v<T, SetBodyTypeCommand>) {
            if (!set_body_type(payload.id, payload.body_type)) return reject(command, "body type transition rejected");
            record(command.sequence, EventType::BodyTypeChanged, payload.id, true);
            return {true, invalid_entity_id, "body type changed"};
        } else if constexpr (std::is_same_v<T, SetKinematicVelocityCommand>) {
            if (!set_kinematic_velocity(payload.id, payload.velocity)) return reject(command, "kinematic velocity rejected");
            record(command.sequence, EventType::KinematicVelocityChanged, payload.id, true);
            return {true, invalid_entity_id, "kinematic velocity changed"};
        } else if constexpr (std::is_same_v<T, ClearForcesCommand>) {
            if (!clear_forces(payload.id)) return reject(command, "force clearing rejected");
            record(command.sequence, EventType::ForcesCleared, payload.id, true);
            return {true, invalid_entity_id, "forces cleared"};
        } else if constexpr (std::is_same_v<T, UpdateColliderCommand>) {
            if (!set_collider(payload.id, payload.value)) return reject(command, "collider update rejected");
            record(command.sequence, EventType::ColliderChanged, payload.id, true);
            return {true, invalid_entity_id, "collider updated"};
        } else if constexpr (std::is_same_v<T, ConfigureCollisionCommand>) {
            if (!configure_collision(payload.configuration)) return reject(command, "collision configuration rejected");
            record(command.sequence, EventType::CollisionConfigured, invalid_entity_id, true);
            return {true, invalid_entity_id, "collision configured"};
        } else if constexpr (std::is_same_v<T, ConfigurePairResponseCommand>) {
            if (!configure_pair_response(payload.configuration)) return reject(command, "pair-response configuration rejected");
            record(command.sequence, EventType::CollisionConfigured, invalid_entity_id, true);
            return {true, invalid_entity_id, "pair response configured"};
        }
    }, command.payload);
}

std::vector<WorldEvent> SimulationWorld::events() const { return events_; }

std::vector<RenderSnapshot> SimulationWorld::render_snapshot() const {
    std::vector<RenderSnapshot> snapshot;
    for (const auto id : entity_ids()) {
        RenderSnapshot item;
        item.entity = id;
        if (const auto* value = transform(id)) item.transform = *value;
        if (const auto* value = physical(id)) item.physical = *value;
        if (const auto* value = drawable(id)) item.drawable = *value;
        snapshot.push_back(item);
    }
    return snapshot;
}

std::string SimulationWorld::canonical_state() const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    bool extended_physics_state = false;
    for (const auto& [id, state] : physical_) {
        if (state.body_type != BodyType::Dynamic || !zero_vec(state.accumulated_force)) {
            extended_physics_state = true;
            break;
        }
    }
    const bool writes_collision = collision_configuration_explicit_ || !colliders_.empty();
    const bool writes_pair_response = pair_response_configuration_explicit_ || pair_response_configuration_.enabled;
    const bool writes_physics = physics_enabled_ || physics_config_explicit_ || extended_physics_state || writes_collision || writes_pair_response;
    const std::uint32_t schema = writes_pair_response ? 7U : (writes_collision ? 5U : (extended_physics_state ? 4U : (writes_physics ? 3U : 2U)));
    out << "GENESIS_STATE " << schema << "\nSEED " << seed_ << "\nCLOCK " << clock_.fixed_interval_microseconds() << ' ' << clock_.tick() << ' ' << (clock_.paused() ? 1 : 0) << "\nSEQUENCE " << last_sequence_ << "\n";
    if (writes_physics) {
        out << "PHYSICS " << (physics_enabled_ ? 1 : 0) << ' ';
        write_value(out, physics_config_.fixed_interval_seconds); out << ' ';
        write_vec(out, physics_config_.gravity); out << ' ';
        write_value(out, physics_config_.floor_height); out << ' ';
        write_value(out, physics_config_.restitution); out << ' ' << (physics_config_.floor_collision ? 1 : 0) << "\n";
    }
    if (writes_collision) {
        out << "COLLISION " << (collision_configuration_.enabled ? 1 : 0) << ' ';
        write_value(out, collision_configuration_.cell_size); out << ' ' << collision_configuration_.region_span_cells << ' '
            << collision_configuration_.limits.max_proxy_count << ' ' << collision_configuration_.limits.max_cells_per_proxy << ' '
            << collision_configuration_.limits.max_total_cell_memberships << ' ' << collision_configuration_.limits.max_pair_examinations << ' '
            << collision_configuration_.limits.max_unique_candidate_pairs << "\n";
    }
    if (writes_pair_response) {
        out << "PAIR_RESPONSE " << (pair_response_configuration_.enabled ? 1 : 0) << ' ';
        write_value(out, pair_response_configuration_.restitution); out << ' '
            << pair_response_configuration_.max_narrow_phase_candidates << ' '
            << pair_response_configuration_.max_impulse_evaluations << ' '
            << static_cast<unsigned>(pair_response_configuration_.mode) << "\n";
    }
    out << "SPATIAL ";
    write_value(out, spatial_index_.cell_size());
    out << ' ' << spatial_index_.region_span_cells() << "\n";
    const auto allocator = registry_.snapshot();
    out << "ALLOCATOR " << allocator.generations.size() << "\n";
    for (std::size_t index = 0; index < allocator.generations.size(); ++index) {
        out << "SLOT " << index << ' ' << allocator.generations[index] << ' ' << static_cast<unsigned>(allocator.alive[index]) << "\n";
    }
    out << "FREE_LIST " << allocator.free_indices.size() << "\n";
    for (const auto index : allocator.free_indices) out << "FREE " << index << "\n";
    out << "END_ALLOCATOR\n";
    for (const auto id : entity_ids()) {
        out << "ENTITY " << id << "\n";
        if (const auto* value = transform(id)) { out << "TRANSFORM "; write_vec(out, value->position); out << ' '; write_quat(out, value->orientation); out << ' '; write_vec(out, value->scale); out << "\n"; }
        if (const auto* value = physical(id)) {
            out << "PHYSICAL "; write_value(out, value->mass); out << ' '; write_vec(out, value->velocity);
            out << ' ' << (value->active ? 1 : 0) << ' ' << value->collision_mask;
            if (schema >= 4U) {
                out << ' ' << static_cast<unsigned>(effective_body_type(*value)) << ' ';
                write_vec(out, value->accumulated_force);
            }
            out << "\n";
        }
        if (const auto* value = drawable(id)) { out << "DRAWABLE "; write_drawable(out, *value); out << "\n"; }
        if (const auto* value = collider(id)) {
            out << "COLLIDER " << static_cast<unsigned>(value->type) << ' ';
            write_value(out, value->radius); out << ' '; write_vec(out, value->half_extents); out << ' '
                << value->category_bits << ' ' << value->collision_mask << ' ' << (value->enabled ? 1 : 0) << "\n";
        }
        if (const auto found = transitions_.find(id); found != transitions_.end()) {
            out << "TRANSITION "; write_drawable(out, found->second.from); out << ' '; write_drawable(out, found->second.target); out << ' ' << found->second.start_tick << ' ' << found->second.duration_ticks << "\n";
        }
        out << "END_ENTITY\n";
    }
    out << "END\n";
    const auto encoded = out.str();
    if (encoded.size() > max_serialized_bytes) throw std::length_error("serialized state exceeds persistence capacity");
    return encoded;
}

std::string SimulationWorld::serialize() const { return canonical_state(); }

SimulationWorld SimulationWorld::deserialize(std::string_view encoded) {
    if (encoded.size() > max_serialized_bytes) throw std::invalid_argument("serialized state exceeds size limit");
    std::istringstream input{std::string(encoded)};
    input.imbue(std::locale::classic());
    std::string line;
    if (!std::getline(input, line)) throw std::invalid_argument("empty state");
    std::istringstream header(line); header.imbue(std::locale::classic());
    std::string tag; std::uint32_t version = 0;
    if (!(header >> tag) || tag != "GENESIS_STATE" || !read_unsigned(header, version) ||
        (version != 2U && version != 3U && version != 4U && version != 5U && version != 6U && version != 7U) || !no_more_tokens(header)) {
        throw std::invalid_argument("unsupported state schema");
    }
    SimulationWorld result;
    EntityRegistrySnapshot allocator;
    std::size_t allocator_count = 0;
    std::size_t slot_seen = 0;
    std::size_t free_count = 0;
    std::size_t free_seen = 0;
    bool free_list_seen = false;
    bool allocator_restored = false;
    bool spatial_seen = false;
    bool physics_seen = false;
    bool collision_seen = false;
    bool pair_response_seen = false;
    std::size_t preamble_stage = 0;
    EntityId current = invalid_entity_id;
    std::set<EntityId> seen_entities;
    std::size_t entity_count = 0;
    bool in_entity = false;
    bool ended = false;
    while (std::getline(input, line)) {
        if (ended) throw std::invalid_argument("trailing data after state end");
        if (line.empty()) throw std::invalid_argument("blank state line");
        std::istringstream row(line); row.imbue(std::locale::classic());
        if (!(row >> tag)) throw std::invalid_argument("empty state line");

        if (preamble_stage == 0) {
            if (tag != "SEED" || !read_unsigned(row, result.seed_) || !no_more_tokens(row)) throw std::invalid_argument("invalid seed field");
            preamble_stage = 1;
            continue;
        }
        if (preamble_stage == 1) {
            std::uint64_t interval = 0;
            std::uint64_t tick = 0;
            int paused = 0;
            if (tag != "CLOCK" || !read_unsigned(row, interval) || !read_unsigned(row, tick) || !read_integer(row, paused) ||
                interval == 0 || (paused != 0 && paused != 1) || !no_more_tokens(row)) {
                throw std::invalid_argument("invalid clock field");
            }
            result.clock_ = SimulationClock(interval);
            result.clock_.restore(tick, paused != 0);
            if (version == 2U) {
                result.physics_config_.fixed_interval_seconds = static_cast<double>(interval) / 1'000'000.0;
            }
            preamble_stage = 2;
            continue;
        }
        if (preamble_stage == 2) {
            if (tag != "SEQUENCE" || !read_unsigned(row, result.last_sequence_) || !no_more_tokens(row)) throw std::invalid_argument("invalid sequence field");
            preamble_stage = 3;
            continue;
        }
        if (preamble_stage == 3) {
            if (version >= 3U && !physics_seen) {
                int enabled = 0;
                int floor_collision = 0;
                PhysicalSimulationConfig config;
                if (tag != "PHYSICS" || !read_integer(row, enabled) || !read_number(row, config.fixed_interval_seconds) ||
                    !read_number(row, config.gravity.x) || !read_number(row, config.gravity.y) ||
                    !read_number(row, config.gravity.z) || !read_number(row, config.floor_height) ||
                    !read_number(row, config.restitution) || !read_integer(row, floor_collision) ||
                    (enabled != 0 && enabled != 1) || (floor_collision != 0 && floor_collision != 1) ||
                    !no_more_tokens(row) || !valid_physical_config(config, enabled == 0)) {
                    throw std::invalid_argument("invalid physics configuration");
                }
                const double clock_seconds = static_cast<double>(result.clock_.fixed_interval_microseconds()) / 1'000'000.0;
                if (!std::isfinite(clock_seconds) || std::abs(config.fixed_interval_seconds - clock_seconds) > 1e-15) {
                    throw std::invalid_argument("physics timestep differs from simulation clock");
                }
                if (enabled != 0 && clock_seconds > 1.0) {
                    throw std::invalid_argument("enabled physics timestep exceeds supported interval");
                }
                config.fixed_interval_seconds = clock_seconds;
                config.floor_collision = floor_collision != 0;
                result.physics_config_ = config;
                result.physics_enabled_ = enabled != 0;
                result.physics_config_explicit_ = true;
                physics_seen = true;
                continue;
            }
            if (version >= 5U && !collision_seen) {
                int enabled = 0;
                CollisionQueryConfiguration configuration;
                if (tag != "COLLISION" || !read_integer(row, enabled) || !read_number(row, configuration.cell_size) ||
                    !read_signed(row, configuration.region_span_cells) || !read_unsigned(row, configuration.limits.max_proxy_count) ||
                    !read_unsigned(row, configuration.limits.max_cells_per_proxy) ||
                    !read_unsigned(row, configuration.limits.max_total_cell_memberships) ||
                    !read_unsigned(row, configuration.limits.max_pair_examinations) ||
                    !read_unsigned(row, configuration.limits.max_unique_candidate_pairs) ||
                    (enabled != 0 && enabled != 1) || !no_more_tokens(row) || !result.validate_collision_configuration(configuration)) {
                    throw std::invalid_argument("invalid collision configuration");
                }
                configuration.enabled = enabled != 0;
                result.collision_configuration_ = configuration;
                result.collision_configuration_explicit_ = true;
                collision_seen = true;
                continue;
            }
            if (version >= 6U && !pair_response_seen) {
                int enabled = 0;
                unsigned mode = 0;
                PairResponseConfiguration configuration;
                if (tag != "PAIR_RESPONSE" || !read_integer(row, enabled) ||
                    !read_number(row, configuration.restitution) ||
                    !read_unsigned(row, configuration.max_narrow_phase_candidates) ||
                    !read_unsigned(row, configuration.max_impulse_evaluations) ||
                    (version >= 7U && (!read_unsigned(row, mode) || mode > static_cast<unsigned>(PairResponseMode::SimultaneousContactExact))) ||
                    (version < 7U && !no_more_tokens(row)) ||
                    (version >= 7U && !no_more_tokens(row)) ||
                    !result.validate_pair_response_configuration(configuration) ||
                    (enabled != 0 && (!result.physics_enabled_ || !result.collision_configuration_.enabled))) {
                    throw std::invalid_argument("invalid pair-response configuration");
                }
                configuration.enabled = enabled != 0;
                configuration.mode = static_cast<PairResponseMode>(mode);
                if (version >= 7U && !result.validate_pair_response_configuration(configuration)) {
                    throw std::invalid_argument("invalid pair-response mode");
                }
                result.pair_response_configuration_ = configuration;
                result.pair_response_configuration_explicit_ = true;
                pair_response_seen = true;
                continue;
            }
            if (tag == "SPATIAL") {
                double cell_size = 0.0;
                std::int64_t region_span = 0;
                if (spatial_seen || !read_number(row, cell_size) || !read_signed(row, region_span) || !no_more_tokens(row)) {
                    throw std::invalid_argument("invalid spatial configuration");
                }
                result.spatial_index_ = SpatialIndex(cell_size, region_span);
                spatial_seen = true;
                continue;
            }
            std::uint64_t count = 0;
            if ((version >= 3U && !physics_seen) || (version >= 5U && !collision_seen) ||
                (version >= 6U && !pair_response_seen) || tag != "ALLOCATOR" || !read_unsigned(row, count) ||
                !no_more_tokens(row) || count > EntityRegistry::max_slots) {
                throw std::invalid_argument("invalid allocator header");
            }
            allocator_count = static_cast<std::size_t>(count);
            allocator.generations.resize(allocator_count);
            allocator.alive.resize(allocator_count);
            preamble_stage = 4;
            continue;
        }
        if (preamble_stage == 4) {
            if (!free_list_seen && slot_seen < allocator_count) {
                std::uint64_t index = 0;
                std::uint64_t generation = 0;
                int alive = 0;
                if (tag != "SLOT" || !read_unsigned(row, index) || !read_unsigned(row, generation) || !read_integer(row, alive) ||
                    index != slot_seen || generation > std::numeric_limits<std::uint32_t>::max() || (alive != 0 && alive != 1) || !no_more_tokens(row)) {
                    throw std::invalid_argument("invalid allocator slot");
                }
                allocator.generations[slot_seen] = static_cast<std::uint32_t>(generation);
                allocator.alive[slot_seen] = static_cast<std::uint8_t>(alive);
                ++slot_seen;
                continue;
            }
            if (!free_list_seen) {
                std::uint64_t count = 0;
                if (tag != "FREE_LIST" || !read_unsigned(row, count) || !no_more_tokens(row) || count > allocator_count) {
                    throw std::invalid_argument("invalid allocator free-list header");
                }
                free_count = static_cast<std::size_t>(count);
                free_list_seen = true;
                continue;
            }
            if (free_seen < free_count) {
                std::uint32_t index = 0;
                if (tag != "FREE" || !read_unsigned(row, index) || !no_more_tokens(row)) throw std::invalid_argument("invalid allocator free entry");
                allocator.free_indices.push_back(index);
                ++free_seen;
                continue;
            }
            if (tag != "END_ALLOCATOR" || !no_more_tokens(row)) throw std::invalid_argument("invalid allocator terminator");
            result.registry_.restore_snapshot(allocator);
            allocator_restored = true;
            preamble_stage = 5;
            continue;
        }

        if (tag == "ENTITY") {
            EntityId id = invalid_entity_id;
            if (in_entity || !read_unsigned(row, id) || !no_more_tokens(row) || !valid_entity_id(id) || !result.registry_.alive(id) ||
                entity_count >= max_live_entities || !seen_entities.insert(id).second) {
                throw std::invalid_argument("invalid or duplicate entity");
            }
            current = id;
            in_entity = true;
            ++entity_count;
        } else if (tag == "END_ENTITY") {
            if (!in_entity || !no_more_tokens(row)) throw std::invalid_argument("invalid entity terminator");
            current = invalid_entity_id;
            in_entity = false;
        } else if (tag == "END") {
            if (in_entity || !no_more_tokens(row)) throw std::invalid_argument("invalid state terminator");
            ended = true;
        } else if (!in_entity) {
            throw std::invalid_argument("field outside entity");
        } else if (tag == "TRANSFORM") {
            Transform value;
            if (!read_number(row, value.position.x) || !read_number(row, value.position.y) || !read_number(row, value.position.z) ||
                !read_number(row, value.orientation.x) || !read_number(row, value.orientation.y) || !read_number(row, value.orientation.z) ||
                !read_number(row, value.orientation.w) || !read_number(row, value.scale.x) || !read_number(row, value.scale.y) ||
                !read_number(row, value.scale.z) || !no_more_tokens(row) || !valid_transform(value) ||
                !result.register_component(current, ComponentType::Transform) || !result.set_transform(current, value)) {
                throw std::invalid_argument("invalid transform");
            }
        } else if (tag == "PHYSICAL") {
            PhysicalState value;
            int active = 0;
            std::uint32_t collision_mask = 0;
            if (!read_number(row, value.mass) || !read_number(row, value.velocity.x) || !read_number(row, value.velocity.y) ||
                !read_number(row, value.velocity.z) || !read_integer(row, active) || !read_unsigned(row, collision_mask) ||
                (active != 0 && active != 1)) {
                throw std::invalid_argument("invalid physical state");
            }
            value.active = active != 0;
            value.collision_mask = collision_mask;
            if (version >= 4U) {
                std::uint32_t type = 0;
                if (!read_unsigned(row, type) || type > 2U || !read_number(row, value.accumulated_force.x) ||
                    !read_number(row, value.accumulated_force.y) || !read_number(row, value.accumulated_force.z)) {
                    throw std::invalid_argument("invalid extended physical state");
                }
                value.body_type = static_cast<BodyType>(type);
                if (!valid_body_state_combination(value, true)) throw std::invalid_argument("invalid physical state combination");
            }
            if (!no_more_tokens(row) || !valid_physical_state(value) || !result.register_component(current, ComponentType::Physical) || !result.set_physical(current, value)) {
                throw std::invalid_argument("invalid physical state");
            }
        } else if (tag == "DRAWABLE") {
            DrawableState value;
            if (!read_number(row, value.construction_line_visibility) || !read_number(row, value.hatching_completion) ||
                !read_number(row, value.graphite_density) || !read_number(row, value.erasure_amount) ||
                !read_number(row, value.residual_graphite) || !no_more_tokens(row) || !valid_drawable_state(value) ||
                !result.register_component(current, ComponentType::Drawable) || !result.set_drawable(current, value)) {
                throw std::invalid_argument("invalid drawable state");
            }
        } else if (tag == "COLLIDER") {
            CollisionShape value;
            std::uint32_t type = 0;
            int enabled = 0;
            if (version < 5U || !read_unsigned(row, type) || type > 1U || !read_number(row, value.radius) ||
                !read_number(row, value.half_extents.x) || !read_number(row, value.half_extents.y) ||
                !read_number(row, value.half_extents.z) || !read_unsigned(row, value.category_bits) ||
                !read_unsigned(row, value.collision_mask) || !read_integer(row, enabled) ||
                (enabled != 0 && enabled != 1) || !no_more_tokens(row)) {
                throw std::invalid_argument("invalid collider state");
            }
            value.type = static_cast<ColliderShapeType>(type);
            value.enabled = enabled != 0;
            if (!valid_collision_shape(value) || !result.has_component(current, ComponentType::Transform) ||
                result.has_component(current, ComponentType::Collider)) {
                throw std::invalid_argument("invalid collider state");
            }
            // Restore the serialized shape directly into the staged world. A
            // default collider is not an authoritative intermediate state and
            // must not be evaluated against the final world's workload budget.
            try {
                (void)collision_bounds({current, result.transforms_.at(current).position, value});
            } catch (const std::exception&) {
                throw std::invalid_argument("invalid collider geometry");
            }
            result.components_[current] |= result.component_bit(ComponentType::Collider);
            result.colliders_.emplace(current, value);
        } else if (tag == "TRANSITION") {
            DrawableTransition value;
            if (!read_number(row, value.from.construction_line_visibility) || !read_number(row, value.from.hatching_completion) ||
                !read_number(row, value.from.graphite_density) || !read_number(row, value.from.erasure_amount) ||
                !read_number(row, value.from.residual_graphite) || !read_number(row, value.target.construction_line_visibility) ||
                !read_number(row, value.target.hatching_completion) || !read_number(row, value.target.graphite_density) ||
                !read_number(row, value.target.erasure_amount) || !read_number(row, value.target.residual_graphite) ||
                !read_unsigned(row, value.start_tick) || !read_unsigned(row, value.duration_ticks) || !no_more_tokens(row) ||
                value.duration_ticks == 0 || value.start_tick > result.clock_.tick() ||
                value.duration_ticks > std::numeric_limits<std::uint64_t>::max() - value.start_tick ||
                !valid_drawable_state(value.from) || !valid_drawable_state(value.target) ||
                !result.has_component(current, ComponentType::Drawable) || result.transitions_.find(current) != result.transitions_.end()) {
                throw std::invalid_argument("invalid transition");
            }
            const auto elapsed = result.clock_.tick() - value.start_tick;
            if (elapsed >= value.duration_ticks || !approximately_equal(result.drawable(current) ? *result.drawable(current) : DrawableState{}, interpolate(value.from, value.target, static_cast<double>(elapsed) / static_cast<double>(value.duration_ticks)))) {
                throw std::invalid_argument("completed or inconsistent transition");
            }
            result.transitions_[current] = value;
        } else {
            throw std::invalid_argument("unknown state field");
        }
    }
    if (!ended || preamble_stage != 5 || !allocator_restored || in_entity || entity_count != result.registry_.size() ||
        (version >= 5U && !collision_seen) || (version >= 6U && !pair_response_seen) ||
        !result.validate_collision_geometry(result.transforms_) ||
        (result.collision_configuration_.enabled && !result.validate_collision_state())) {
        throw std::invalid_argument("incomplete state");
    }
    return result;
}

std::uint64_t SimulationWorld::canonical_hash() const { return hash_text(canonical_state()); }

SimulationWorld SimulationWorld::replay(const SimulationWorld& initial, const std::vector<SimulationCommand>& commands) {
    SimulationWorld result = initial;
    auto ordered = commands;
    std::stable_sort(ordered.begin(), ordered.end(), [](const SimulationCommand& left, const SimulationCommand& right) { return left.sequence < right.sequence; });
    for (const auto& command : ordered) result.apply(command);
    return result;
}

GearResult gear(unsigned input_teeth, unsigned output_teeth, double rpm, double torque, double efficiency) {
    if (!input_teeth || !output_teeth || !std::isfinite(rpm) || !std::isfinite(torque) ||
        !std::isfinite(efficiency) || rpm < 0.0 || torque < 0.0 || efficiency < 0.0 || efficiency > 1.0) {
        throw std::invalid_argument("invalid gear input");
    }
    const double ratio = static_cast<double>(output_teeth) / static_cast<double>(input_teeth);
    const double speed = rpm / ratio;
    const double output_torque = torque * ratio * efficiency;
    const double power = speed * output_torque * 2.0 * std::numbers::pi / 60.0;
    if (!std::isfinite(speed) || !std::isfinite(output_torque) || !std::isfinite(power)) {
        throw std::overflow_error("gear overflow");
    }
    return {speed, output_torque, power};
}

CircuitResult resistor(double voltage, double resistance) {
    if (!std::isfinite(voltage) || !std::isfinite(resistance) || resistance <= 0.0) {
        throw std::invalid_argument("invalid resistor input");
    }
    const double current = voltage / resistance;
    const double power = voltage * current;
    if (!std::isfinite(current) || !std::isfinite(power)) {
        throw std::overflow_error("circuit overflow");
    }
    return {current, power};
}

double slice_radius(double radius, double w) {
    if (!std::isfinite(radius) || !std::isfinite(w) || radius < 0.0) {
        throw std::invalid_argument("invalid sphere");
    }
    if (radius == 0.0 || std::abs(w) >= radius) return 0.0;
    const double q = w / radius;
    return radius * std::sqrt((1.0 - q) * (1.0 + q));
}

static std::uint64_t mix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

std::uint64_t cell_seed(std::uint64_t seed, std::int32_t x, std::int32_t y) {
    const auto coordinates = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) |
                             static_cast<std::uint32_t>(y);
    return mix(seed ^ mix(coordinates));
}

void World::advance(unsigned optimum, unsigned capacity) {
    if (optimum > 100 || capacity > 100000 || organisms.size() > 100000) {
        throw std::invalid_argument("invalid population settings");
    }
    for (const auto organism : organisms) {
        if (organism.trait > 100) throw std::invalid_argument("invalid trait");
    }

    std::vector<Organism> next;
    next.reserve(capacity);
    for (std::size_t i = 0; i < organisms.size() && next.size() < capacity; ++i) {
        const unsigned value = organisms[i].trait;
        const auto random_value = mix(seed ^ mix(generation) ^ mix(i));
        const unsigned distance = value > optimum ? value - optimum : optimum - value;
        if (random_value % 101 < 100 - distance) {
            next.push_back({value});
            if (next.size() < capacity) {
                const int child = std::clamp(static_cast<int>(value) + static_cast<int>((random_value >> 16) % 3) - 1, 0, 100);
                next.push_back({static_cast<unsigned>(child)});
            }
        }
    }
    organisms = std::move(next);
    ++generation;
}

} // namespace genesis
