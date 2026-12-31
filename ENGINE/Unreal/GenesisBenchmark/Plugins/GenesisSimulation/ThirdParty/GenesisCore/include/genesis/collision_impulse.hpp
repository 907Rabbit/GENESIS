#pragma once

#include "genesis/narrow_phase.hpp"

#include <string>

namespace genesis {

enum class CollisionImpulseStatus : std::uint8_t {
    AppliedImpulse,
    ValidContactNoImpulse,
    NoEligibleContact,
    NoRespondingBody,
    InvalidInput,
    UnsupportedNumericalRange
};

struct CollisionImpulseBody {
    EntityId entity = invalid_entity_id;
    BodyType body_type = BodyType::Dynamic;
    bool active = true;
    bool response_body_bound = true;
    double mass = 0.0;
    Vec3 velocity{};
};

struct CollisionImpulseInput {
    CollisionCandidatePair pair{};
    NarrowPhaseResult contact{};
    CollisionImpulseBody body_a{};
    CollisionImpulseBody body_b{};
    double restitution = 0.0;
};

struct CollisionImpulseResult {
    CollisionImpulseStatus status = CollisionImpulseStatus::InvalidInput;
    CollisionCandidatePair pair{};
    double relative_normal_velocity_before = 0.0;
    double relative_normal_velocity_after = 0.0;
    double normal_impulse_magnitude = 0.0;
    Vec3 impulse_a{};
    Vec3 impulse_b{};
    Vec3 initial_velocity_a{};
    Vec3 initial_velocity_b{};
    Vec3 candidate_velocity_a{};
    Vec3 candidate_velocity_b{};
    std::string failure_reason;
    bool applied() const { return status == CollisionImpulseStatus::AppliedImpulse; }
};

CollisionImpulseResult evaluate_collision_impulse(const CollisionImpulseInput& input);

}
