#include "genesis/narrow_phase.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace genesis {
namespace {

constexpr double normal_tolerance = 1e-10;
constexpr long double projection_relative_tolerance = 4096.0L * std::numeric_limits<double>::epsilon();

struct WideVec { long double x, y, z; };

bool finite(double value) { return std::isfinite(value); }
bool finite(const Vec3& value) { return finite(value.x) && finite(value.y) && finite(value.z); }
bool finite(const WideVec& value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z); }

WideVec wide(const Vec3& value) { return {value.x, value.y, value.z}; }
WideVec add(const WideVec& a, const WideVec& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
WideVec sub(const WideVec& a, const WideVec& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
WideVec scale(const WideVec& value, long double factor) { return {value.x * factor, value.y * factor, value.z * factor}; }
WideVec negate(const WideVec& value) { return {-value.x, -value.y, -value.z}; }
long double dot(const WideVec& a, const WideVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

NarrowPhaseResult invalid(const CollisionCandidatePair& pair, NarrowPhaseStatus status, const char* reason) {
    NarrowPhaseResult out;
    out.status = status;
    out.pair = pair;
    out.failure_reason = reason;
    return out;
}

bool difference(double a, double b, long double& out) {
    out = static_cast<long double>(a) - static_cast<long double>(b);
    return std::isfinite(out) && std::abs(out) <= static_cast<long double>(std::numeric_limits<double>::max());
}

bool robust_norm(const WideVec& value, long double& out) {
    if (!finite(value)) return false;
    const long double scale_value = std::max({std::abs(value.x), std::abs(value.y), std::abs(value.z)});
    if (scale_value == 0.0L) { out = 0.0L; return true; }
    const long double x = value.x / scale_value;
    const long double y = value.y / scale_value;
    const long double z = value.z / scale_value;
    const long double normalized = std::sqrt(x * x + y * y + z * z);
    out = scale_value * normalized;
    return std::isfinite(out);
}

bool safe_unit(const WideVec& value, WideVec& out) {
    if (!finite(value)) return false;
    const long double scale_value = std::max({std::abs(value.x), std::abs(value.y), std::abs(value.z)});
    if (scale_value == 0.0L) return false;
    const long double x = value.x / scale_value;
    const long double y = value.y / scale_value;
    const long double z = value.z / scale_value;
    const long double length = std::sqrt(x * x + y * y + z * z);
    if (!std::isfinite(length) || length == 0.0L) return false;
    out = {x / length, y / length, z / length};
    return finite(out);
}

bool loses_positive_addend(long double a, long double b) {
    if (!(a > 0.0L && b > 0.0L)) return false;
    const double da = static_cast<double>(a);
    const double db = static_cast<double>(b);
    if (!std::isfinite(da) || !std::isfinite(db) || da <= 0.0 || db <= 0.0) return true;
    const double rounded = da + db;
    return !std::isfinite(rounded) || rounded == da || rounded == db;
}

bool supported_dimension(double value) {
    return std::isfinite(value) && value > 0.0 && value >= std::numeric_limits<double>::min();
}

bool supported_shape_domain(const CollisionShape& shape) {
    if (shape.type == ColliderShapeType::Sphere) return supported_dimension(shape.radius);
    if (shape.type == ColliderShapeType::Aabb) {
        return supported_dimension(shape.half_extents.x) && supported_dimension(shape.half_extents.y) &&
               supported_dimension(shape.half_extents.z);
    }
    return false;
}

enum class PredicateSign { Negative, Zero, Positive, Indeterminate };

constexpr std::size_t exact_limb_count = 140;
constexpr unsigned exact_limb_bits = 32;
constexpr unsigned exact_capacity_bits = static_cast<unsigned>(exact_limb_count * exact_limb_bits);

struct ExactMagnitude {
    std::uint32_t limb[exact_limb_count]{};
};

struct ExactInteger {
    bool negative = false;
    ExactMagnitude magnitude{};
};

thread_local NarrowPhasePredicateCounters predicate_counters{};

int compare_magnitude(const ExactMagnitude& a, const ExactMagnitude& b) {
    for (std::size_t i = exact_limb_count; i-- > 0;) {
        if (a.limb[i] < b.limb[i]) return -1;
        if (a.limb[i] > b.limb[i]) return 1;
    }
    return 0;
}

bool magnitude_zero(const ExactMagnitude& value) {
    for (const auto limb : value.limb) if (limb != 0U) return false;
    return true;
}

void normalize(ExactInteger& value) {
    if (magnitude_zero(value.magnitude)) value.negative = false;
}

bool set_bit(ExactMagnitude& value, unsigned bit) {
    if (bit >= exact_capacity_bits) return false;
    value.limb[bit / exact_limb_bits] |= std::uint32_t(1U) << (bit % exact_limb_bits);
    return true;
}

bool decode_binary64(double value, ExactInteger& out) {
    const std::uint64_t bits = std::bit_cast<std::uint64_t>(value);
    const unsigned exponent = static_cast<unsigned>((bits >> 52U) & 0x7ffU);
    const std::uint64_t fraction = bits & ((std::uint64_t(1) << 52U) - 1U);
    if (exponent == 0x7ffU) return false;
    const bool negative = (bits >> 63U) != 0U;
    const std::uint64_t significand = exponent == 0U ? fraction : (std::uint64_t(1) << 52U) | fraction;
    const unsigned shift = exponent == 0U ? 0U : exponent - 1U;
    out = {};
    for (unsigned bit = 0; bit <= 52U; ++bit) {
        if (((significand >> bit) & 1U) != 0U && !set_bit(out.magnitude, bit + shift)) return false;
    }
    out.negative = negative && !magnitude_zero(out.magnitude);
    return true;
}

bool add_magnitude(const ExactMagnitude& a, const ExactMagnitude& b, ExactMagnitude& out) {
    const ExactMagnitude lhs = a;
    const ExactMagnitude rhs = b;
    out = {};
    std::uint64_t carry = 0;
    for (std::size_t i = 0; i < exact_limb_count; ++i) {
        const std::uint64_t sum = std::uint64_t(lhs.limb[i]) + std::uint64_t(rhs.limb[i]) + carry;
        out.limb[i] = static_cast<std::uint32_t>(sum);
        carry = sum >> exact_limb_bits;
    }
    return carry == 0;
}

bool subtract_magnitude(const ExactMagnitude& a, const ExactMagnitude& b, ExactMagnitude& out) {
    if (compare_magnitude(a, b) < 0) return false;
    const ExactMagnitude lhs = a;
    const ExactMagnitude rhs = b;
    out = {};
    std::uint64_t borrow = 0;
    for (std::size_t i = 0; i < exact_limb_count; ++i) {
        const std::uint64_t ai = lhs.limb[i];
        const std::uint64_t bi = std::uint64_t(rhs.limb[i]) + borrow;
        if (ai < bi) {
            out.limb[i] = static_cast<std::uint32_t>((std::uint64_t(1) << exact_limb_bits) + ai - bi);
            borrow = 1;
        } else {
            out.limb[i] = static_cast<std::uint32_t>(ai - bi);
            borrow = 0;
        }
    }
    return borrow == 0;
}

bool add_exact(const ExactInteger& a, const ExactInteger& b, ExactInteger& out) {
    if (a.negative == b.negative) {
        if (!add_magnitude(a.magnitude, b.magnitude, out.magnitude)) return false;
        out.negative = a.negative;
        normalize(out);
        return true;
    }
    const int comparison = compare_magnitude(a.magnitude, b.magnitude);
    if (comparison == 0) { out = {}; return true; }
    out.negative = comparison > 0 ? a.negative : b.negative;
    const ExactMagnitude& larger = comparison > 0 ? a.magnitude : b.magnitude;
    const ExactMagnitude& smaller = comparison > 0 ? b.magnitude : a.magnitude;
    if (!subtract_magnitude(larger, smaller, out.magnitude)) return false;
    normalize(out);
    return true;
}

bool subtract_exact(const ExactInteger& a, const ExactInteger& b, ExactInteger& out) {
    ExactInteger negated = b;
    negated.negative = !negated.negative && !magnitude_zero(negated.magnitude);
    return add_exact(a, negated, out);
}

bool multiply_magnitude(const ExactMagnitude& a, const ExactMagnitude& b, ExactMagnitude& out) {
    const ExactMagnitude lhs = a;
    const ExactMagnitude rhs = b;
    out = {};
    for (std::size_t i = 0; i < exact_limb_count; ++i) {
        std::uint64_t carry = 0;
        for (std::size_t j = 0; j < exact_limb_count; ++j) {
            const std::size_t index = i + j;
            const std::uint64_t product = std::uint64_t(lhs.limb[i]) * std::uint64_t(rhs.limb[j]);
            if (index >= exact_limb_count) {
                if (product != 0U || carry != 0U) return false;
                continue;
            }
            const std::uint64_t sum = std::uint64_t(out.limb[index]) + product + carry;
            out.limb[index] = static_cast<std::uint32_t>(sum);
            carry = sum >> exact_limb_bits;
        }
        std::size_t index = i + exact_limb_count;
        while (carry != 0U) {
            if (index >= exact_limb_count) return false;
            const std::uint64_t sum = std::uint64_t(out.limb[index]) + carry;
            out.limb[index] = static_cast<std::uint32_t>(sum);
            carry = sum >> exact_limb_bits;
            ++index;
        }
    }
    return true;
}

bool multiply_exact(const ExactInteger& a, const ExactInteger& b, ExactInteger& out) {
    if (!multiply_magnitude(a.magnitude, b.magnitude, out.magnitude)) return false;
    out.negative = a.negative != b.negative;
    normalize(out);
    return true;
}

PredicateSign exact_sign(const ExactInteger& value) {
    if (magnitude_zero(value.magnitude)) return PredicateSign::Zero;
    return value.negative ? PredicateSign::Negative : PredicateSign::Positive;
}

bool exact_integer_to_scaled_long_double(const ExactInteger& value, int binary_scale, long double& out) {
    if (magnitude_zero(value.magnitude)) { out = 0.0L; return true; }
    unsigned highest = exact_capacity_bits;
    while (highest > 0U) {
        const unsigned bit = highest - 1U;
        if (((value.magnitude.limb[bit / exact_limb_bits] >> (bit % exact_limb_bits)) & 1U) != 0U) break;
        --highest;
    }
    if (highest == 0U) { out = 0.0L; return true; }
    const unsigned first = highest > 64U ? highest - 64U : 0U;
    long double mantissa = 0.0L;
    for (unsigned bit = highest; bit-- > first;) {
        mantissa = mantissa * 2.0L + static_cast<long double>((value.magnitude.limb[bit / exact_limb_bits] >> (bit % exact_limb_bits)) & 1U);
    }
    const int exponent = binary_scale + static_cast<int>(first);
    out = std::ldexp(mantissa, exponent);
    if (value.negative) out = -out;
    return std::isfinite(out);
}

bool absolute_difference(const ExactInteger& a, const ExactInteger& b, ExactInteger& out) {
    if (!subtract_exact(a, b, out)) return false;
    out.negative = false;
    normalize(out);
    return true;
}

PredicateSign exact_sphere_sphere_predicate(const CollisionProxy& a, const CollisionProxy& b, ExactInteger* q_out = nullptr) {
    ++predicate_counters.predicate_calls;
    ++predicate_counters.exact_predicate_evaluations;
    ExactInteger ax{}, ay{}, az{}, bx{}, by{}, bz{}, dx{}, dy{}, dz{}, radius_a{}, radius_b{}, radius_sum{};
    ExactInteger dx2{}, dy2{}, dz2{}, distance_squared{}, radius_squared{}, q{};
    if (!decode_binary64(a.center.x, ax) || !decode_binary64(a.center.y, ay) || !decode_binary64(a.center.z, az) ||
        !decode_binary64(b.center.x, bx) || !decode_binary64(b.center.y, by) || !decode_binary64(b.center.z, bz) ||
        !decode_binary64(a.shape.radius, radius_a) || !decode_binary64(b.shape.radius, radius_b) ||
        !subtract_exact(bx, ax, dx) || !subtract_exact(by, ay, dy) || !subtract_exact(bz, az, dz) ||
        !add_exact(radius_a, radius_b, radius_sum) || !multiply_exact(dx, dx, dx2) || !multiply_exact(dy, dy, dy2) ||
        !multiply_exact(dz, dz, dz2) || !add_exact(dx2, dy2, distance_squared) || !add_exact(distance_squared, dz2, distance_squared) ||
        !multiply_exact(radius_sum, radius_sum, radius_squared) || !subtract_exact(distance_squared, radius_squared, q)) {
        ++predicate_counters.arithmetic_capacity_failures;
        return PredicateSign::Indeterminate;
    }
    if (q_out != nullptr) *q_out = q;
    return exact_sign(q);
}

PredicateSign exact_sphere_box_predicate(const CollisionProxy& sphere, const CollisionProxy& box) {
    ++predicate_counters.predicate_calls;
    ++predicate_counters.exact_predicate_evaluations;
    ExactInteger sphere_center[3]{}, box_center[3]{}, relative[3]{}, extent[3]{}, gap[3]{};
    const double sphere_values[3] = {sphere.center.x, sphere.center.y, sphere.center.z};
    const double box_values[3] = {box.center.x, box.center.y, box.center.z};
    const double extent_values[3] = {box.shape.half_extents.x, box.shape.half_extents.y, box.shape.half_extents.z};
    bool outside = false;
    for (int i = 0; i < 3; ++i) {
        if (!decode_binary64(sphere_values[i], sphere_center[i]) || !decode_binary64(box_values[i], box_center[i]) ||
            !decode_binary64(extent_values[i], extent[i]) || !subtract_exact(sphere_center[i], box_center[i], relative[i])) {
            ++predicate_counters.arithmetic_capacity_failures;
            return PredicateSign::Indeterminate;
        }
        if (relative[i].negative) relative[i].negative = false;
        if (!subtract_exact(relative[i], extent[i], gap[i])) {
            ++predicate_counters.arithmetic_capacity_failures;
            return PredicateSign::Indeterminate;
        }
        if (exact_sign(gap[i]) == PredicateSign::Positive) outside = true;
    }
    if (!outside) return PredicateSign::Negative;
    ExactInteger distance_squared{}, radius{}, radius_squared{}, gap_squared{}, q{};
    if (!decode_binary64(sphere.shape.radius, radius) || !multiply_exact(radius, radius, radius_squared)) {
        ++predicate_counters.arithmetic_capacity_failures;
        return PredicateSign::Indeterminate;
    }
    for (int i = 0; i < 3; ++i) {
        if (exact_sign(gap[i]) != PredicateSign::Positive) continue;
        if (!multiply_exact(gap[i], gap[i], gap_squared) || !add_exact(distance_squared, gap_squared, distance_squared)) {
            ++predicate_counters.arithmetic_capacity_failures;
            return PredicateSign::Indeterminate;
        }
    }
    if (!subtract_exact(distance_squared, radius_squared, q)) {
        ++predicate_counters.arithmetic_capacity_failures;
        return PredicateSign::Indeterminate;
    }
    return exact_sign(q);
}

PredicateSign exact_aabb_aabb_predicate(const CollisionProxy& a, const CollisionProxy& b) {
    ++predicate_counters.predicate_calls;
    ++predicate_counters.exact_predicate_evaluations;
    ExactInteger ac[3]{}, bc[3]{}, ae[3]{}, be[3]{};
    const double a_centers[3] = {a.center.x, a.center.y, a.center.z};
    const double b_centers[3] = {b.center.x, b.center.y, b.center.z};
    const double a_extents[3] = {a.shape.half_extents.x, a.shape.half_extents.y, a.shape.half_extents.z};
    const double b_extents[3] = {b.shape.half_extents.x, b.shape.half_extents.y, b.shape.half_extents.z};
    bool touching_axis = false;
    for (int i = 0; i < 3; ++i) {
        ExactInteger displacement{}, extent_sum{}, absolute_displacement{}, axis_q{};
        if (!decode_binary64(a_centers[i], ac[i]) || !decode_binary64(b_centers[i], bc[i]) || !decode_binary64(a_extents[i], ae[i]) ||
            !decode_binary64(b_extents[i], be[i]) || !subtract_exact(bc[i], ac[i], displacement)) {
            ++predicate_counters.arithmetic_capacity_failures;
            return PredicateSign::Indeterminate;
        }
        absolute_displacement = displacement;
        absolute_displacement.negative = false;
        if (!add_exact(ae[i], be[i], extent_sum) || !subtract_exact(absolute_displacement, extent_sum, axis_q)) {
            ++predicate_counters.arithmetic_capacity_failures;
            return PredicateSign::Indeterminate;
        }
        const PredicateSign sign = exact_sign(axis_q);
        if (sign == PredicateSign::Positive) return PredicateSign::Positive;
        if (sign == PredicateSign::Zero) touching_axis = true;
    }
    return touching_axis ? PredicateSign::Zero : PredicateSign::Negative;
}

struct ExactSphereBoxFeature {
    bool outside = false;
    bool positive_gap[3] = {false, false, false};
    std::size_t containment_face = 0;
    ExactInteger containment_distance{};
};

bool exact_sphere_box_feature(const CollisionProxy& sphere, const CollisionProxy& box, ExactSphereBoxFeature& out) {
    ExactInteger sphere_center[3]{}, box_center[3]{}, relative[3]{}, extent[3]{}, gap[3]{};
    const double sphere_values[3] = {sphere.center.x, sphere.center.y, sphere.center.z};
    const double box_values[3] = {box.center.x, box.center.y, box.center.z};
    const double extent_values[3] = {box.shape.half_extents.x, box.shape.half_extents.y, box.shape.half_extents.z};
    for (int i = 0; i < 3; ++i) {
        if (!decode_binary64(sphere_values[i], sphere_center[i]) || !decode_binary64(box_values[i], box_center[i]) ||
            !decode_binary64(extent_values[i], extent[i]) || !subtract_exact(sphere_center[i], box_center[i], relative[i])) return false;
        ExactInteger absolute_relative = relative[i];
        absolute_relative.negative = false;
        if (!subtract_exact(absolute_relative, extent[i], gap[i])) return false;
        out.positive_gap[i] = exact_sign(gap[i]) == PredicateSign::Positive;
        out.outside = out.outside || out.positive_gap[i];
    }
    if (out.outside) return true;
    ExactInteger distances[6]{};
    for (int axis = 0; axis < 3; ++axis) {
        if (!add_exact(extent[axis], relative[axis], distances[2 * axis]) ||
            !subtract_exact(extent[axis], relative[axis], distances[2 * axis + 1])) return false;
        if (exact_sign(distances[2 * axis]) == PredicateSign::Negative || exact_sign(distances[2 * axis + 1]) == PredicateSign::Negative) return false;
    }
    std::size_t selected = 0;
    for (std::size_t i = 1; i < 6; ++i) if (compare_magnitude(distances[i].magnitude, distances[selected].magnitude) < 0) selected = i;
    out.containment_face = selected;
    out.containment_distance = distances[selected];
    return true;
}

bool exact_aabb_minimum_selection(const CollisionProxy& a, const CollisionProxy& b, std::size_t& selected, ExactInteger& selected_distance) {
    ExactInteger ac[3]{}, bc[3]{}, ae[3]{}, be[3]{};
    const double a_centers[3] = {a.center.x, a.center.y, a.center.z};
    const double b_centers[3] = {b.center.x, b.center.y, b.center.z};
    const double a_extents[3] = {a.shape.half_extents.x, a.shape.half_extents.y, a.shape.half_extents.z};
    const double b_extents[3] = {b.shape.half_extents.x, b.shape.half_extents.y, b.shape.half_extents.z};
    ExactInteger values[6]{};
    for (int axis = 0; axis < 3; ++axis) {
        ExactInteger displacement{}, extent_sum{};
        if (!decode_binary64(a_centers[axis], ac[axis]) || !decode_binary64(b_centers[axis], bc[axis]) ||
            !decode_binary64(a_extents[axis], ae[axis]) || !decode_binary64(b_extents[axis], be[axis]) ||
            !subtract_exact(bc[axis], ac[axis], displacement) || !add_exact(ae[axis], be[axis], extent_sum) ||
            !subtract_exact(extent_sum, displacement, values[2 * axis]) || !add_exact(extent_sum, displacement, values[2 * axis + 1])) return false;
    }
    selected = 0;
    for (std::size_t i = 1; i < 6; ++i) {
        const int comparison = compare_magnitude(values[i].magnitude, values[selected].magnitude);
        if (values[i].negative != values[selected].negative) {
            if (values[i].negative) selected = i;
        } else if ((!values[i].negative && comparison < 0) || (values[i].negative && comparison > 0)) selected = i;
    }
    selected_distance = values[selected];
    return true;
}

bool to_double(long double value, double& out) {
    if (!std::isfinite(value) || std::abs(value) > static_cast<long double>(std::numeric_limits<double>::max())) return false;
    out = static_cast<double>(value);
    return finite(out);
}

bool to_vec(const WideVec& value, Vec3& out) {
    return to_double(value.x, out.x) && to_double(value.y, out.y) && to_double(value.z, out.z);
}

bool derived_bounds_representable(const CollisionProxy& proxy) {
    const WideVec center = wide(proxy.center);
    const WideVec extent = proxy.shape.type == ColliderShapeType::Sphere
        ? WideVec{proxy.shape.radius, proxy.shape.radius, proxy.shape.radius}
        : wide(proxy.shape.half_extents);
    const WideVec minimum = sub(center, extent);
    const WideVec maximum = add(center, extent);
    if (!finite(minimum) || !finite(maximum)) return false;
    for (const auto component : {minimum.x, minimum.y, minimum.z, maximum.x, maximum.y, maximum.z}) {
        if (std::abs(component) > static_cast<long double>(std::numeric_limits<double>::max())) return false;
    }
    return true;
}

WideVec fallback_normal() { return {1.0L, 0.0L, 0.0L}; }

long double tolerance_for(long double value) {
    return projection_relative_tolerance * std::abs(value);
}

bool projected_depth_matches(const WideVec& witness_a, const WideVec& witness_b, const WideVec& normal,
                             long double penetration) {
    const WideVec witness_delta = sub(witness_a, witness_b);
    const long double projected = dot(witness_delta, normal);
    if (!std::isfinite(projected)) return false;
    if (penetration > 0.0L && projected <= 0.0L) return false;
    const long double local_scale = std::max({std::abs(witness_delta.x), std::abs(witness_delta.y), std::abs(witness_delta.z), 1.0L});
    if (penetration == 0.0L) return std::abs(projected) <= tolerance_for(local_scale);
    const long double error = std::abs(projected - penetration);
    return std::isfinite(error) && error <= projection_relative_tolerance * std::abs(penetration);
}

bool public_midpoint(const Vec3& a, const Vec3& b, Vec3& out) {
    const WideVec midpoint{
        static_cast<long double>(a.x) / 2.0L + static_cast<long double>(b.x) / 2.0L,
        static_cast<long double>(a.y) / 2.0L + static_cast<long double>(b.y) / 2.0L,
        static_cast<long double>(a.z) / 2.0L + static_cast<long double>(b.z) / 2.0L};
    return to_vec(midpoint, out);
}

NarrowPhaseResult contact_result(const CollisionCandidatePair& pair, const WideVec& normal, long double penetration,
                                 const WideVec& witness_a, const WideVec& witness_b, ContactClassification classification) {
    if (!finite(witness_a) || !finite(witness_b) || !std::isfinite(penetration) || penetration < 0.0L) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "contact arithmetic is not finite");
    }
    if ((classification == ContactClassification::Touching && penetration != 0.0L) ||
        (classification == ContactClassification::Penetrating && penetration <= 0.0L) ||
        classification == ContactClassification::None) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "contact classification/depth mismatch");
    }
    WideVec published_a = witness_a;
    WideVec published_b = witness_b;
    if (classification == ContactClassification::Touching) {
        const WideVec common = scale(add(witness_a, witness_b), 0.5L);
        published_a = common;
        published_b = common;
    }
    WideVec unit_normal{};
    if (!safe_unit(normal, unit_normal) || !projected_depth_matches(published_a, published_b, unit_normal, penetration)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "contact projection invariant failed");
    }
    Vec3 wa{}, wb{}, mid{};
    if (!to_vec(published_a, wa) || !to_vec(published_b, wb) || !public_midpoint(wa, wb, mid)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "contact output is not representable");
    }
    double nx = 0.0, ny = 0.0, nz = 0.0, depth = 0.0;
    if (!to_double(unit_normal.x, nx) || !to_double(unit_normal.y, ny) || !to_double(unit_normal.z, nz) ||
        !to_double(penetration, depth)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "contact scalar output is not representable");
    }
    const WideVec public_normal{nx, ny, nz};
    const WideVec public_delta = sub(wide(wa), wide(wb));
    const long double public_projection = dot(public_delta, public_normal);
    const long double public_local_scale = std::max({std::abs(public_delta.x), std::abs(public_delta.y), std::abs(public_delta.z), 1.0L});
    const long double public_projection_error = std::abs(public_projection - static_cast<long double>(depth));
    const bool projection_ok = penetration == 0.0L
        ? public_projection_error <= tolerance_for(public_local_scale)
        : public_projection_error <= projection_relative_tolerance * std::abs(static_cast<long double>(depth));
    if (!std::isfinite(public_projection) || (penetration > 0.0L && (depth <= 0.0 || public_projection <= 0.0L)) ||
        !projection_ok) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "rounded witness projection is not representable");
    }
    const double length = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (!finite(length) || std::abs(length - 1.0) > normal_tolerance || depth < 0.0) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "published normal invariant failed");
    }
    NarrowPhaseResult out;
    out.status = NarrowPhaseStatus::Contact;
    out.pair = pair;
    out.classification = classification;
    out.normal = {nx, ny, nz};
    out.penetration = depth;
    out.witness_a = wa;
    out.witness_b = wb;
    out.midpoint = mid;
    return out;
}

NarrowPhaseResult sphere_sphere(const CollisionCandidatePair& pair, const CollisionProxy& a, const CollisionProxy& b) {
    ExactInteger exact_difference{};
    const PredicateSign predicate = exact_sphere_sphere_predicate(a, b, &exact_difference);
    if (predicate == PredicateSign::Indeterminate) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere-sphere predicate is indeterminate");
    if (predicate == PredicateSign::Positive) return {NarrowPhaseStatus::Separated, pair, ContactClassification::None};
    long double dx = 0.0L, dy = 0.0L, dz = 0.0L;
    if (!difference(b.center.x, a.center.x, dx) || !difference(b.center.y, a.center.y, dy) || !difference(b.center.z, a.center.z, dz)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "center difference is not representable");
    }
    const WideVec delta{dx, dy, dz};
    long double distance = 0.0L;
    if (!robust_norm(delta, distance)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "distance overflow");
    const long double sum = static_cast<long double>(a.shape.radius) + static_cast<long double>(b.shape.radius);
    if (!std::isfinite(sum)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "radius sum overflow");
    if (loses_positive_addend(static_cast<long double>(a.shape.radius), static_cast<long double>(b.shape.radius))) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere radius sum loses a positive addend");
    }
    const ContactClassification classification = predicate == PredicateSign::Zero ? ContactClassification::Touching : ContactClassification::Penetrating;
    WideVec normal{};
    if (distance == 0.0L) normal = fallback_normal();
    else if (!safe_unit(delta, normal)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere-sphere normal cannot be normalized");
    long double depth = 0.0L;
    if (predicate == PredicateSign::Negative) {
        long double exact_squared_difference = 0.0L;
        if (!exact_integer_to_scaled_long_double(exact_difference, -2148, exact_squared_difference) || !(exact_squared_difference < 0.0L)) {
            return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "exact sphere penetration magnitude is not representable");
        }
        const long double denominator = sum + distance;
        if (!std::isfinite(denominator) || denominator <= 0.0L) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere penetration denominator is not representable");
        depth = (-exact_squared_difference) / denominator;
    }
    const WideVec wa = add(wide(a.center), scale(normal, a.shape.radius));
    const WideVec wb = add(wide(b.center), scale(normal, -b.shape.radius));
    return contact_result(pair, normal, depth, wa, wb, classification);
}

WideVec clamp_relative(const WideVec& point, const WideVec& extent) {
    return {std::clamp(point.x, -extent.x, extent.x), std::clamp(point.y, -extent.y, extent.y), std::clamp(point.z, -extent.z, extent.z)};
}

NarrowPhaseResult sphere_box(const CollisionCandidatePair& pair, const CollisionProxy& sphere, const CollisionProxy& box,
                            bool sphere_is_canonical_first) {
    const PredicateSign predicate = exact_sphere_box_predicate(sphere, box);
    if (predicate == PredicateSign::Indeterminate) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere-AABB predicate is indeterminate");
    if (predicate == PredicateSign::Positive) return {NarrowPhaseStatus::Separated, pair, ContactClassification::None};
    ExactSphereBoxFeature exact_feature{};
    if (!exact_sphere_box_feature(sphere, box, exact_feature)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere-AABB exact feature selection failed");
    long double rx = 0.0L, ry = 0.0L, rz = 0.0L;
    if (!difference(sphere.center.x, box.center.x, rx) || !difference(sphere.center.y, box.center.y, ry) ||
        !difference(sphere.center.z, box.center.z, rz)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere-box relative center is not representable");
    }
    const WideVec relative{rx, ry, rz};
    const WideVec extent = wide(box.shape.half_extents);
    const WideVec closest = clamp_relative(relative, extent);
    const WideVec delta = sub(closest, relative);
    long double distance = 0.0L;
    if (!robust_norm(delta, distance)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere-box distance overflow");

    WideVec normal_sphere_to_box{};
    WideVec sphere_relative{};
    WideVec box_relative{};
    long double depth = 0.0L;
    const bool outside = exact_feature.outside;
    if (outside) {
        for (int axis = 0; axis < 3; ++axis) {
            const long double absolute_relative = axis == 0 ? std::abs(relative.x) : axis == 1 ? std::abs(relative.y) : std::abs(relative.z);
            const long double axis_extent = axis == 0 ? extent.x : axis == 1 ? extent.y : extent.z;
            if (exact_feature.positive_gap[axis] && !(absolute_relative > axis_extent)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "exact outside gap lost during construction");
        }
        if (distance == 0.0L || distance > static_cast<long double>(sphere.shape.radius)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "exact contact distance is not representable");
        if (!safe_unit(delta, normal_sphere_to_box)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "sphere-box normal cannot be normalized");
        depth = predicate == PredicateSign::Zero ? 0.0L : static_cast<long double>(sphere.shape.radius) - distance;
        sphere_relative = add(relative, scale(normal_sphere_to_box, sphere.shape.radius));
        box_relative = closest;
    } else {
        const long double distances[6] = {
            relative.x + extent.x, extent.x - relative.x,
            relative.y + extent.y, extent.y - relative.y,
            relative.z + extent.z, extent.z - relative.z};
        const std::size_t selected = exact_feature.containment_face;
        static const WideVec escape_axes[6] = {{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
        const WideVec escape = escape_axes[selected];
        long double face_distance = 0.0L;
        if (!exact_integer_to_scaled_long_double(exact_feature.containment_distance, -1074, face_distance) || !std::isfinite(face_distance) || face_distance < 0.0L) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "invalid containment distance");
        if (loses_positive_addend(static_cast<long double>(sphere.shape.radius), face_distance)) {
            return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "containment depth loses a positive addend");
        }
        depth = predicate == PredicateSign::Zero ? 0.0L : static_cast<long double>(sphere.shape.radius) + face_distance;
        box_relative = add(relative, scale(escape, face_distance));
        sphere_relative = add(relative, scale(escape, -sphere.shape.radius));
        normal_sphere_to_box = escape;
    }
    const WideVec sphere_world = add(wide(box.center), sphere_relative);
    const WideVec box_world = add(wide(box.center), box_relative);
    const ContactClassification classification = predicate == PredicateSign::Zero ? ContactClassification::Touching : ContactClassification::Penetrating;
    if (sphere_is_canonical_first) {
        return contact_result(pair, outside ? normal_sphere_to_box : negate(normal_sphere_to_box), depth, sphere_world, box_world, classification);
    }
    return contact_result(pair, outside ? negate(normal_sphere_to_box) : normal_sphere_to_box, depth, box_world, sphere_world, classification);
}

NarrowPhaseResult box_box(const CollisionCandidatePair& pair, const CollisionProxy& a, const CollisionProxy& b) {
    const PredicateSign predicate = exact_aabb_aabb_predicate(a, b);
    if (predicate == PredicateSign::Indeterminate) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "AABB predicate is indeterminate");
    if (predicate == PredicateSign::Positive) return {NarrowPhaseStatus::Separated, pair, ContactClassification::None};
    std::size_t selected = 0;
    ExactInteger exact_selected_distance{};
    if (!exact_aabb_minimum_selection(a, b, selected, exact_selected_distance)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "AABB exact feature selection failed");
    long double dx = 0.0L, dy = 0.0L, dz = 0.0L;
    if (!difference(b.center.x, a.center.x, dx) || !difference(b.center.y, a.center.y, dy) || !difference(b.center.z, a.center.z, dz)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "AABB center difference is not representable");
    }
    const WideVec displacement{dx, dy, dz};
    const WideVec ea = wide(a.shape.half_extents), eb = wide(b.shape.half_extents);
    const long double sums[3] = {ea.x + eb.x, ea.y + eb.y, ea.z + eb.z};
    if (loses_positive_addend(ea.x, eb.x) || loses_positive_addend(ea.y, eb.y) || loses_positive_addend(ea.z, eb.z)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "AABB extent sum loses a positive addend");
    }
    const long double d[3] = {displacement.x, displacement.y, displacement.z};
    const long double values[6] = {sums[0] - d[0], sums[0] + d[0], sums[1] - d[1], sums[1] + d[1], sums[2] - d[2], sums[2] + d[2]};
    for (const auto value : values) if (!std::isfinite(value)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "AABB relative arithmetic overflow");
    if (values[0] < 0.0L || values[1] < 0.0L || values[2] < 0.0L || values[3] < 0.0L || values[4] < 0.0L || values[5] < 0.0L) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "exact contact overlap is not representable");
    }
    long double exact_depth = 0.0L;
    if (!exact_integer_to_scaled_long_double(exact_selected_distance, -1074, exact_depth) || !std::isfinite(exact_depth)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "exact AABB penetration depth is not representable");
    if ((predicate == PredicateSign::Negative && !(exact_depth > 0.0L)) || (predicate == PredicateSign::Zero && exact_depth != 0.0L)) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "exact AABB penetration depth is not representable");
    static const WideVec axes[6] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    const WideVec normal = axes[selected];
    WideVec wa_relative{}, wb_relative{};
    const int axis = static_cast<int>(selected / 2);
    const long double half_a[3] = {ea.x, ea.y, ea.z};
    const long double half_b[3] = {eb.x, eb.y, eb.z};
    const long double delta[3] = {displacement.x, displacement.y, displacement.z};
    long double* wa_components[3] = {&wa_relative.x, &wa_relative.y, &wa_relative.z};
    long double* wb_components[3] = {&wb_relative.x, &wb_relative.y, &wb_relative.z};
    for (int tangent = 0; tangent < 3; ++tangent) {
        if (tangent == axis) continue;
        const long double low = std::max(-half_a[tangent], delta[tangent] - half_b[tangent]);
        const long double high = std::min(half_a[tangent], delta[tangent] + half_b[tangent]);
        if (!std::isfinite(low) || !std::isfinite(high) || low > high) return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "AABB tangent interval is not representable");
        const long double shared = low / 2.0L + high / 2.0L;
        *wa_components[tangent] = shared;
        *wb_components[tangent] = shared;
    }
    const bool positive = selected % 2 == 0;
    *wa_components[axis] = positive ? half_a[axis] : -half_a[axis];
    *wb_components[axis] = positive ? delta[axis] - half_b[axis] : delta[axis] + half_b[axis];
    const WideVec wa = add(wide(a.center), wa_relative);
    const WideVec wb = add(wide(a.center), wb_relative);
    const ContactClassification classification = predicate == PredicateSign::Zero ? ContactClassification::Touching : ContactClassification::Penetrating;
    const long double depth = predicate == PredicateSign::Zero ? 0.0L : exact_depth;
    return contact_result(pair, normal, depth, wa, wb, classification);
}

bool close_scaled(long double a, long double b, long double scale_value) {
    if (a == b) return true;
    const long double tolerance = projection_relative_tolerance * std::max({std::abs(a), std::abs(b), std::abs(scale_value)});
    return std::abs(a - b) <= tolerance;
}

bool sphere_surface(const CollisionProxy& sphere, const Vec3& witness) {
    const WideVec delta{
        static_cast<long double>(witness.x) - static_cast<long double>(sphere.center.x),
        static_cast<long double>(witness.y) - static_cast<long double>(sphere.center.y),
        static_cast<long double>(witness.z) - static_cast<long double>(sphere.center.z)};
    long double distance = 0.0L;
    if (!robust_norm(delta, distance) || distance <= 0.0L) return false;
    return close_scaled(distance, sphere.shape.radius, sphere.shape.radius);
}

bool aabb_surface(const CollisionProxy& box, const Vec3& witness) {
    const long double relative[3] = {
        static_cast<long double>(witness.x) - static_cast<long double>(box.center.x),
        static_cast<long double>(witness.y) - static_cast<long double>(box.center.y),
        static_cast<long double>(witness.z) - static_cast<long double>(box.center.z)};
    const long double extent[3] = {box.shape.half_extents.x, box.shape.half_extents.y, box.shape.half_extents.z};
    bool face = false;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(relative[i]) > extent[i] && !close_scaled(std::abs(relative[i]), extent[i], extent[i])) return false;
        face = face || close_scaled(std::abs(relative[i]), extent[i], extent[i]);
    }
    return face;
}

bool validate_public_surfaces(const CollisionProxy& a, const CollisionProxy& b, const NarrowPhaseResult& result) {
    bool valid = false;
    long double scale_value = 1.0L;
    if (a.shape.type == ColliderShapeType::Sphere && b.shape.type == ColliderShapeType::Sphere) {
        valid = sphere_surface(a, result.witness_a) && sphere_surface(b, result.witness_b);
        scale_value = std::max(static_cast<long double>(a.shape.radius), static_cast<long double>(b.shape.radius));
    } else if (a.shape.type == ColliderShapeType::Sphere && b.shape.type == ColliderShapeType::Aabb) {
        valid = sphere_surface(a, result.witness_a) && aabb_surface(b, result.witness_b);
        scale_value = std::max({static_cast<long double>(a.shape.radius), static_cast<long double>(b.shape.half_extents.x), static_cast<long double>(b.shape.half_extents.y), static_cast<long double>(b.shape.half_extents.z)});
    } else if (a.shape.type == ColliderShapeType::Aabb && b.shape.type == ColliderShapeType::Sphere) {
        valid = aabb_surface(a, result.witness_a) && sphere_surface(b, result.witness_b);
        scale_value = std::max({static_cast<long double>(b.shape.radius), static_cast<long double>(a.shape.half_extents.x), static_cast<long double>(a.shape.half_extents.y), static_cast<long double>(a.shape.half_extents.z)});
    } else if (a.shape.type == ColliderShapeType::Aabb && b.shape.type == ColliderShapeType::Aabb) {
        valid = aabb_surface(a, result.witness_a) && aabb_surface(b, result.witness_b);
        scale_value = std::max({static_cast<long double>(a.shape.half_extents.x), static_cast<long double>(a.shape.half_extents.y), static_cast<long double>(a.shape.half_extents.z), static_cast<long double>(b.shape.half_extents.x), static_cast<long double>(b.shape.half_extents.y), static_cast<long double>(b.shape.half_extents.z)});
    }
    if (!valid) return false;
    if (result.classification == ContactClassification::Touching) {
        const WideVec delta = sub(wide(result.witness_a), wide(result.witness_b));
        long double distance = 0.0L;
        if (!robust_norm(delta, distance) || !close_scaled(distance, 0.0L, scale_value)) return false;
    }
    return true;
}

}

NarrowPhaseExactArithmeticSelfTestResult run_narrow_phase_exact_arithmetic_self_test() {
    NarrowPhaseExactArithmeticSelfTestResult result{};
    result.capacity_bits = exact_capacity_bits;
    const auto check = [&](bool condition) {
        ++result.cases;
        if (condition) ++result.passed; else ++result.failed;
    };
    ExactInteger zero{}, negative_zero{}, one{}, negative_one{}, min_subnormal{}, min_normal{}, max_finite{};
    check(decode_binary64(0.0, zero) && magnitude_zero(zero.magnitude) && !zero.negative);
    check(decode_binary64(-0.0, negative_zero) && magnitude_zero(negative_zero.magnitude) && !negative_zero.negative);
    check(decode_binary64(1.0, one) && exact_sign(one) == PredicateSign::Positive);
    check(decode_binary64(-1.0, negative_one) && exact_sign(negative_one) == PredicateSign::Negative);
    check(decode_binary64(std::numeric_limits<double>::denorm_min(), min_subnormal) && min_subnormal.magnitude.limb[0] == 1U);
    ExactMagnitude expected_min_normal{};
    check(set_bit(expected_min_normal, 52U) && decode_binary64(std::numeric_limits<double>::min(), min_normal) &&
          compare_magnitude(expected_min_normal, min_normal.magnitude) == 0);
    ExactMagnitude expected_max{};
    bool max_bits = true;
    for (unsigned bit = 2045U; bit <= 2097U; ++bit) max_bits = set_bit(expected_max, bit) && max_bits;
    check(max_bits && decode_binary64(std::numeric_limits<double>::max(), max_finite) && compare_magnitude(expected_max, max_finite.magnitude) == 0);
    ExactInteger sum{}, difference{}, product{}, three{}, seven{}, twenty_one{};
    check(add_exact(one, one, sum) && decode_binary64(2.0, difference) && compare_magnitude(sum.magnitude, difference.magnitude) == 0);
    check(subtract_exact(sum, one, difference) && exact_sign(difference) == PredicateSign::Positive && compare_magnitude(difference.magnitude, one.magnitude) == 0);
    const bool decoded_twenty_one = decode_binary64(21.0, twenty_one);
    ExactMagnitude scaled_twenty_one{};
    bool scaled_bits = true;
    for (unsigned bit = 0; bit < exact_capacity_bits; ++bit) {
        if (((twenty_one.magnitude.limb[bit / exact_limb_bits] >> (bit % exact_limb_bits)) & 1U) != 0U) scaled_bits = set_bit(scaled_twenty_one, bit + 1074U) && scaled_bits;
    }
    check(decode_binary64(3.0, three) && decode_binary64(7.0, seven) && decoded_twenty_one && scaled_bits && multiply_exact(three, seven, product) &&
          compare_magnitude(product.magnitude, scaled_twenty_one) == 0);
    ExactInteger high_bit{}, carry_one{}, carry_sum{};
    check(set_bit(high_bit.magnitude, 1023U) && decode_binary64(1.0, carry_one) && add_exact(high_bit, carry_one, carry_sum) &&
          carry_sum.magnitude.limb[31] != 0U);
    ExactInteger wide{}, unit{}, wide_minus{};
    for (auto& limb : wide.magnitude.limb) limb = 0xffffffffU;
    unit.magnitude.limb[0] = 1U;
    check(subtract_exact(wide, unit, wide_minus) && wide_minus.magnitude.limb[0] == 0xfffffffeU);
    ExactInteger bit_two_hundred{}, bit_plus_one{}, cancellation{}, cancellation_expected{};
    check(set_bit(bit_two_hundred.magnitude, 200U) && decode_binary64(1.0, bit_plus_one) && add_exact(bit_two_hundred, bit_plus_one, bit_plus_one) &&
          subtract_exact(bit_plus_one, bit_two_hundred, cancellation) && decode_binary64(1.0, cancellation_expected) &&
          compare_magnitude(cancellation.magnitude, cancellation_expected.magnitude) == 0);
    ExactMagnitude overflowing_product{};
    ExactMagnitude top_bit{};
    check(set_bit(top_bit, exact_capacity_bits - 1U) && !multiply_magnitude(top_bit, top_bit, overflowing_product));
    ExactInteger signed_sum{};
    negative_one.negative = true;
    check(add_exact(one, negative_one, signed_sum) && magnitude_zero(signed_sum.magnitude));
    return result;
}

NarrowPhasePredicateCounters narrow_phase_predicate_counters() {
    return predicate_counters;
}

void reset_narrow_phase_predicate_counters() {
    predicate_counters = {};
}

NarrowPhaseResult evaluate_narrow_phase(const CollisionProxy& left, const CollisionProxy& right) {
    const CollisionCandidatePair pair{std::min(left.entity, right.entity), std::max(left.entity, right.entity)};
    if (!valid_entity_id(left.entity) || !valid_entity_id(right.entity) || left.entity == right.entity) {
        return invalid(pair, NarrowPhaseStatus::InvalidInput, left.entity == right.entity ? "self-pair" : "invalid entity identity");
    }
    if (!finite(left.center) || !finite(right.center) || !valid_collision_shape(left.shape) || !valid_collision_shape(right.shape)) {
        return invalid(pair, NarrowPhaseStatus::InvalidInput, "invalid shape or center");
    }
    if (!supported_shape_domain(left.shape) || !supported_shape_domain(right.shape)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "subnormal or unsupported shape dimension");
    }
    if (!derived_bounds_representable(left) || !derived_bounds_representable(right)) {
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "derived collision bounds are not representable");
    }
    if (!left.shape.enabled || !right.shape.enabled) return invalid(pair, NarrowPhaseStatus::Disabled, "disabled collider");
    if ((left.shape.category_bits & right.shape.collision_mask) == 0U || (right.shape.category_bits & left.shape.collision_mask) == 0U) {
        return invalid(pair, NarrowPhaseStatus::Filtered, "bidirectional filter mismatch");
    }
    const bool left_canonical = left.entity <= right.entity;
    const CollisionProxy& a = left_canonical ? left : right;
    const CollisionProxy& b = left_canonical ? right : left;
    NarrowPhaseResult result;
    if (a.shape.type == ColliderShapeType::Sphere && b.shape.type == ColliderShapeType::Sphere) result = sphere_sphere(pair, a, b);
    else if (a.shape.type == ColliderShapeType::Sphere && b.shape.type == ColliderShapeType::Aabb) result = sphere_box(pair, a, b, true);
    else if (a.shape.type == ColliderShapeType::Aabb && b.shape.type == ColliderShapeType::Sphere) result = sphere_box(pair, b, a, false);
    else if (a.shape.type == ColliderShapeType::Aabb && b.shape.type == ColliderShapeType::Aabb) result = box_box(pair, a, b);
    else result = invalid(pair, NarrowPhaseStatus::InvalidInput, "unsupported shape classification");
    if (result.status == NarrowPhaseStatus::UnsupportedNumericalRange &&
        (result.failure_reason.find("contact") != std::string::npos || result.failure_reason.find("witness") != std::string::npos ||
         result.failure_reason.find("published") != std::string::npos)) {
        ++predicate_counters.unsupported_output_geometry;
    }
    if (result.status == NarrowPhaseStatus::Contact && !validate_public_surfaces(a, b, result)) {
        ++predicate_counters.unsupported_output_geometry;
        return invalid(pair, NarrowPhaseStatus::UnsupportedNumericalRange, "published witnesses are not on declared surfaces");
    }
    result.pair = pair;
    return result;
}

}
