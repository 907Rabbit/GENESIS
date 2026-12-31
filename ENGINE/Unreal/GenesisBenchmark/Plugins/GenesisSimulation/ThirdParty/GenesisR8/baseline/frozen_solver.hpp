#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace genesis::frozen3b {

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    bool operator==(const Vec3&) const = default;
};

Vec3 operator+(Vec3 a, Vec3 b);
Vec3 operator-(Vec3 a, Vec3 b);
Vec3 operator*(Vec3 a, double s);
double dot(Vec3 a, Vec3 b);
double norm(Vec3 a);

enum class BodyKind : std::uint8_t { Dynamic = 0, Static = 1, Kinematic = 2 };

struct Body {
    std::uint64_t id = 0;
    BodyKind kind = BodyKind::Dynamic;
    double mass = 0.0;
    Vec3 velocity;
    bool active = true;
    bool operator==(const Body&) const = default;
};

struct Contact {
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    Vec3 normal{1.0, 0.0, 0.0};
    bool operator==(const Contact&) const = default;
};

struct Input {
    std::vector<Body> bodies;
    std::vector<Contact> contacts;
};

enum class Status {
    SupportedSolution,
    NoResponseRequired,
    InvalidInput,
    UnsupportedNumericalRange,
    SingularOrRedundantUnsupported,
    InfeasibleConstraints,
    WorkloadLimitExceeded,
    NonConverged
};

const char* status_name(Status status);

struct Result {
    Status status = Status::InvalidInput;
    std::vector<Body> bodies;
    std::vector<double> impulses;
    std::uint32_t active_sets_examined = 0;
    std::uint32_t projected_sweeps = 0;
    double maximum_feasibility_residual = 0.0;
    double maximum_complementarity_residual = 0.0;
    double maximum_momentum_residual = 0.0;
    double maximum_energy_residual = 0.0;
    std::uint32_t island_count = 0;
    std::uint32_t validated_contacts = 0;
    std::string detail;
};

Result solve_direct(const Input& input);
Result solve_projected(const Input& input, std::uint32_t max_sweeps = 1024);

// Shared final-publication validator. This is the authoritative baseline
// feasibility, momentum, complementarity and energy validation used by the
// standalone wrapper; callers must not replace it with a duplicate wrapper
// physics implementation.
bool validate_assembled_response_shared(const Input& source, const Result& result, std::string& reason);

Input canonical_input(const Input& input);
bool valid_input(const Input& input, std::string& reason);
bool approximately_equal(const Vec3& a, const Vec3& b, double tolerance = 1e-8);

} // namespace genesis::frozen3b
