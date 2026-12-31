#pragma once

#include "genesis/core.hpp"

#include <string>

namespace genesis {

enum class NarrowPhaseStatus : std::uint8_t {
    Contact,
    Separated,
    Filtered,
    Disabled,
    InvalidInput,
    UnsupportedNumericalRange
};

enum class ContactClassification : std::uint8_t {
    None,
    Touching,
    Penetrating
};

struct NarrowPhaseResult {
    NarrowPhaseStatus status = NarrowPhaseStatus::InvalidInput;
    CollisionCandidatePair pair{};
    ContactClassification classification = ContactClassification::None;
    Vec3 normal{};
    double penetration = 0.0;
    Vec3 witness_a{};
    Vec3 witness_b{};
    Vec3 midpoint{};
    std::string failure_reason;
    bool has_contact() const { return status == NarrowPhaseStatus::Contact; }
};

struct NarrowPhasePredicateCounters {
    std::uint64_t predicate_calls = 0;
    std::uint64_t exact_predicate_evaluations = 0;
    std::uint64_t certified_fast_path_decisions = 0;
    std::uint64_t exact_fallback_invocations = 0;
    std::uint64_t arithmetic_capacity_failures = 0;
    std::uint64_t unsupported_output_geometry = 0;
};

struct NarrowPhaseExactArithmeticSelfTestResult {
    std::uint64_t cases = 0;
    std::uint64_t passed = 0;
    std::uint64_t failed = 0;
    std::uint32_t capacity_bits = 0;
};

// Evaluates only the canonical geometric pair. The normal points from pair.first
// toward pair.second. No world or component state is mutated.
NarrowPhaseResult evaluate_narrow_phase(const CollisionProxy& left, const CollisionProxy& right);

NarrowPhasePredicateCounters narrow_phase_predicate_counters();
void reset_narrow_phase_predicate_counters();
NarrowPhaseExactArithmeticSelfTestResult run_narrow_phase_exact_arithmetic_self_test();

}
