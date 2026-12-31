#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace genesis::multicontact {

struct Vec3 { double x=0.0, y=0.0, z=0.0; bool operator==(const Vec3&) const = default; };
struct Body {
    std::uint64_t id=0;
    std::uint8_t kind=0; // 0 dynamic, 1 static, 2 kinematic
    double mass=0.0;
    Vec3 velocity{};
    bool active=true;
    bool operator==(const Body&) const = default;
};
struct Contact { std::uint64_t a=0, b=0; Vec3 normal{1.0,0.0,0.0}; bool operator==(const Contact&) const = default; };
struct Input { std::vector<Body> bodies; std::vector<Contact> contacts; bool operator==(const Input&) const = default; };

enum class Status { SupportedSolution, NoResponseRequired, InvalidInput, UnsupportedNumericalRange,
                    SingularOrRedundantUnsupported, InfeasibleConstraints, WorkloadLimitExceeded, NonConverged };
const char* status_name(Status);

struct Result {
    Status status=Status::InvalidInput;
    std::vector<Body> bodies;
    std::vector<double> impulses;
    std::uint32_t island_count=0;
    std::uint32_t contacts_validated=0;
    double feasibility_residual=0.0;
    double complementarity_residual=0.0;
    double optimality_residual=0.0;
    double certificate_energy_residual=0.0;
    double certificate_interaction_scale=0.0;
    double normalized_certificate_residual=0.0;
    bool optimality_certified=false;
    enum class DiagnosticDisposition : std::uint8_t { ExactZero, FiniteRounded, UnderflowToZero, Overflow, UnsupportedConversion };
    struct IslandDiagnostic {
        double energy=0.0, scale=0.0, normalized=0.0;
        bool representable=true;
        DiagnosticDisposition energy_disposition=DiagnosticDisposition::ExactZero;
        DiagnosticDisposition scale_disposition=DiagnosticDisposition::ExactZero;
        DiagnosticDisposition normalized_disposition=DiagnosticDisposition::ExactZero;
    };
    DiagnosticDisposition normalized_disposition=DiagnosticDisposition::ExactZero;
    std::vector<IslandDiagnostic> island_certificates;
    std::string detail;
};
struct CertificationCounters {
    std::uint64_t attempts=0, accepted=0, rejected=0, unsupported=0;
    std::uint64_t public_calls=0, published=0;
    std::uint64_t accepted_public_calls=0, rejected_public_calls=0;
    std::uint64_t zero_interaction_checks=0;
    std::uint64_t structural_validation_failures=0;
    std::uint64_t preservation_validation_failures=0;
    std::uint64_t injected_failures=0, natural_failures=0;
    std::uint64_t partial_rejections=0;
    std::uint64_t shared_validator_invocations=0;
    std::uint64_t shared_validator_accepts=0;
    std::uint64_t shared_validator_rejects=0;
    std::uint64_t final_structural_checks=0;
    std::uint64_t final_component_momentum_checks=0;
    std::uint64_t final_energy_checks=0;
    std::uint64_t final_no_response_checks=0;
    std::uint64_t final_optimality_checks=0;
    std::uint64_t discarded_populated_candidates=0;
    std::uint64_t rejected_responses_checked=0;
    std::uint64_t rejections_with_empty_physical_arrays=0;
    std::uint64_t rejections_retaining_physical_arrays=0;
};
void reset_certification_counters();
CertificationCounters certification_counters();
struct ProfileCounters {
    std::uint64_t input_preparation_ns=0;
    std::uint64_t candidate_generation_ns=0;
    std::uint64_t output_assembly_ns=0;
    std::uint64_t structural_validation_ns=0;
    std::uint64_t shared_physical_validation_ns=0;
    std::uint64_t optimality_certification_ns=0;
    std::uint64_t diagnostic_conversion_ns=0;
};
void reset_profile_counters();
ProfileCounters profile_counters();
namespace test_support {
enum class CorruptionKind : std::uint8_t {
    UnconnectedDynamicVelocity, InactiveDynamicVelocity, StaticStoredVelocity,
    KinematicVelocity, Mass, Classification, ActiveState,
    MissingBody, UnexpectedBody, DuplicateBody, MissingImpulse, UnexpectedImpulse,
    NonzeroIneligibleImpulse, IncorrectImpulseOwnership, LaterIsland,
    ArithmeticUnsupported
};
Result publish_corrupted_direct_candidate(const Input&, double corrupted_velocity_x);
Result publish_corrupted_direct_candidate_for_body(const Input&, std::uint64_t body_id, double corrupted_velocity_x);
Result publish_zero_impulse_approaching_direct_candidate(const Input&);
Result publish_zero_impulse_approaching_projected_candidate(const Input&);
Result publish_b1_008_direct_candidate(const Input&);
Result publish_b1_008_projected_candidate(const Input&);
Result publish_b1_009_direct_candidate(const Input&);
Result publish_b1_009_projected_candidate(const Input&);
Result publish_corrupted_candidate(const Input&, CorruptionKind);
bool island_certificate_accepts(double energy,double scale);
double nonnegative_contact_sum(const std::vector<double>& contributions);
struct DiagnosticProbe { double value=0.0; Result::DiagnosticDisposition disposition=Result::DiagnosticDisposition::UnsupportedConversion; };
DiagnosticProbe diagnostic_probe(std::int32_t binary_exponent);
}

// Stable engine-neutral API. The implementation is deliberately isolated from CORE
// and is initially backed by the frozen, byte-identified 3B-0 mathematics.
Result solve_direct(const Input&);
Result solve_projected(const Input&, std::uint32_t max_sweeps=1024);
bool valid_input(const Input&, std::string& reason);
Input canonicalize(const Input&);

enum class ExactComparisonStatus { Equal, Less, Greater, Unsupported };
struct ExactComparison { ExactComparisonStatus status=ExactComparisonStatus::Unsupported; bool arithmetic_valid=false; };
ExactComparison compare_binary_products(double a,double b,double c,double d);
ExactComparison compare_fraction_products(std::int64_t an,std::int64_t ad,std::int64_t bn,std::int64_t bd);
ExactComparison compare_hex_products(const std::string& a,const std::string& b,const std::string& c,const std::string& d);

} // namespace genesis::multicontact
