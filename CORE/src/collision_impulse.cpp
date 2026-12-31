#include "genesis/collision_impulse.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace genesis {
namespace {
struct BigUnsigned {
    // Impulse-only arithmetic.  This is deliberately separate from the protected
    // geometric representation.  The bound covers the products used by energy
    // validation for the qualified finite-input subdomain; overflow is explicit, never truncation.
    static constexpr std::size_t limbs = 128;
    std::array<std::uint64_t, limbs> word{};
    bool overflow = false;
    std::uint16_t top = 0;
};
struct BigSigned {
    BigUnsigned magnitude{};
    bool negative = false;
};
struct ExactBinary { BigSigned mantissa; int exponent = 0; };

BigUnsigned big_from_u64(std::uint64_t value) { BigUnsigned out; out.word[0] = value; out.top = value == 0 ? 0 : 1; return out; }
bool big_zero(const BigUnsigned& value) { return !value.overflow && value.top == 0; }
void trim_top(BigUnsigned& value) { while (value.top != 0 && value.word[value.top - 1] == 0) --value.top; }
std::size_t used_limbs(const BigUnsigned& value) {
    return value.top;
}
int big_compare(const BigUnsigned& a, const BigUnsigned& b) {
    const std::size_t used = std::max(used_limbs(a), used_limbs(b));
    for (std::size_t i = used; i-- > 0;) { if (a.word[i] != b.word[i]) return a.word[i] < b.word[i] ? -1 : 1; }
    return 0;
}
BigUnsigned big_shift_left(BigUnsigned value, unsigned shift) {
    if (value.overflow) return value;
    if (shift >= BigUnsigned::limbs * 64) { value.overflow = !big_zero(value); return value; }
    const unsigned whole = shift / 64, bits = shift % 64; BigUnsigned out;
    out.overflow = value.overflow;
    for (std::size_t i = 0, used = used_limbs(value); i < used && i + whole < BigUnsigned::limbs; ++i) {
        out.word[i + whole] |= value.word[i] << bits;
        if (bits != 0 && i + whole + 1 < BigUnsigned::limbs) out.word[i + whole + 1] |= value.word[i] >> (64 - bits);
    }
    for (std::size_t i = 0, used = used_limbs(value); i < used; ++i) {
        if (i + whole >= BigUnsigned::limbs && value.word[i] != 0) out.overflow = true;
        if (bits != 0 && i + whole + 1 >= BigUnsigned::limbs && (value.word[i] >> (64 - bits)) != 0) out.overflow = true;
    }
    out.top = static_cast<std::uint16_t>(std::min<std::size_t>(BigUnsigned::limbs, value.top + whole + (bits != 0 ? 1 : 0)));
    trim_top(out);
    return out;
}
BigUnsigned big_shift_right(BigUnsigned value, unsigned shift) {
    if (shift >= BigUnsigned::limbs * 64) { value.word = {}; value.top = 0; return value; }
    const unsigned whole = shift / 64, bits = shift % 64; BigUnsigned out; out.overflow = value.overflow;
    for (std::size_t i = whole, used = used_limbs(value); i < used; ++i) {
        out.word[i - whole] |= value.word[i] >> bits;
        if (bits != 0 && i > whole) out.word[i - whole - 1] |= value.word[i] << (64 - bits);
    }
    out.top = value.top > whole ? static_cast<std::uint16_t>(value.top - whole) : 0;
    trim_top(out);
    return out;
}
BigUnsigned big_add(const BigUnsigned& a, const BigUnsigned& b) {
    BigUnsigned out; std::uint64_t carry = 0;
    const std::size_t used = std::max(used_limbs(a), used_limbs(b));
    for (std::size_t i = 0; i < used; ++i) {
        const std::uint64_t old = a.word[i]; out.word[i] = old + b.word[i];
        const std::uint64_t c1 = out.word[i] < old ? 1 : 0; const std::uint64_t old2 = out.word[i]; out.word[i] += carry;
        carry = c1 || out.word[i] < old2 ? 1 : 0;
    }
    out.top = static_cast<std::uint16_t>(used);
    if (carry != 0) { if (used >= BigUnsigned::limbs) out.overflow = true; else { out.word[used] = carry; out.top = static_cast<std::uint16_t>(used + 1); } }
    out.overflow = out.overflow || a.overflow || b.overflow;
    trim_top(out);
    return out;
}
BigUnsigned big_subtract(const BigUnsigned& a, const BigUnsigned& b) {
    BigUnsigned out; std::uint64_t borrow = 0;
    const std::size_t used = std::max(used_limbs(a), used_limbs(b));
    for (std::size_t i = 0; i < used; ++i) {
        const std::uint64_t bi = b.word[i] + borrow; const bool carry = bi < b.word[i];
        out.word[i] = a.word[i] - bi; borrow = carry || a.word[i] < bi ? 1 : 0;
    }
    out.top = static_cast<std::uint16_t>(used);
    out.overflow = a.overflow || b.overflow || borrow != 0;
    trim_top(out);
    return out;
}
void add_word_at(BigUnsigned& out, std::size_t index, std::uint64_t value) {
    while (value != 0) {
        if (index >= BigUnsigned::limbs) { out.overflow = true; return; }
        const std::uint64_t old = out.word[index];
        out.word[index] += value;
        value = out.word[index] < old ? 1U : 0U;
        if (out.word[index] != 0 && out.top < index + 1) out.top = static_cast<std::uint16_t>(index + 1);
        ++index;
    }
}
void multiply_u64(std::uint64_t a, std::uint64_t b, std::uint64_t& low, std::uint64_t& high) {
    const std::uint64_t a0 = a & 0xffffffffULL, a1 = a >> 32;
    const std::uint64_t b0 = b & 0xffffffffULL, b1 = b >> 32;
    const std::uint64_t p0 = a0 * b0, p1 = a0 * b1, p2 = a1 * b0, p3 = a1 * b1;
    low = p0;
    high = p3;
    const std::uint64_t old_low_1 = low;
    low += p1 << 32;
    high += (p1 >> 32) + (low < old_low_1 ? 1U : 0U);
    const std::uint64_t old_low_2 = low;
    low += p2 << 32;
    high += (p2 >> 32) + (low < old_low_2 ? 1U : 0U);
}
BigUnsigned big_mul_u64(const BigUnsigned& a, std::uint64_t factor) {
    BigUnsigned out; out.overflow = a.overflow;
    if (out.overflow) return out;
    for (std::size_t i = 0, used = used_limbs(a); i < used && factor != 0; ++i) if (a.word[i] != 0) {
        std::uint64_t low = 0, high = 0; multiply_u64(a.word[i], factor, low, high);
        add_word_at(out, i, low); add_word_at(out, i + 1, high);
    }
    return out;
}
BigUnsigned big_mul(const BigUnsigned& a, const BigUnsigned& b) {
    BigUnsigned out; out.overflow = a.overflow || b.overflow;
    if (out.overflow) return out;
    const std::size_t a_used = used_limbs(a), b_used = used_limbs(b);
    for (std::size_t i = 0; i < a_used; ++i) if (a.word[i] != 0) {
        for (std::size_t j = 0; j < b_used; ++j) if (b.word[j] != 0) {
            std::uint64_t low = 0, high = 0; multiply_u64(a.word[i], b.word[j], low, high);
            const std::size_t low_index = i + j;
            if (low_index >= BigUnsigned::limbs) {
                if (low != 0 || high != 0) out.overflow = true;
                continue;
            }
            add_word_at(out, low_index, low);
            if (high != 0) {
                if (low_index + 1 >= BigUnsigned::limbs) out.overflow = true;
                else add_word_at(out, low_index + 1, high);
            }
        }
    }
    return out;
}
BigSigned signed_from_u64(std::uint64_t value, bool negative = false) { BigSigned out; out.magnitude = big_from_u64(value); out.negative = negative && value != 0; return out; }
BigSigned signed_negate(BigSigned value) { if (!value.magnitude.overflow && !big_zero(value.magnitude)) value.negative = !value.negative; return value; }
BigSigned signed_shift_left(const BigSigned& value, unsigned shift) { BigSigned out = value; out.magnitude = big_shift_left(value.magnitude, shift); if (big_zero(out.magnitude)) out.negative = false; return out; }
BigSigned signed_add(const BigSigned& a, const BigSigned& b) {
    if (a.magnitude.overflow || b.magnitude.overflow) { BigSigned out; out.magnitude.overflow = true; return out; }
    if (a.negative == b.negative) { BigSigned out; out.magnitude = big_add(a.magnitude, b.magnitude); out.negative = a.negative; return out; }
    const int order = big_compare(a.magnitude, b.magnitude); if (order == 0) return {};
    BigSigned out; out.magnitude = order > 0 ? big_subtract(a.magnitude, b.magnitude) : big_subtract(b.magnitude, a.magnitude); out.negative = order > 0 ? a.negative : b.negative; return out;
}
BigSigned signed_mul_u64(const BigSigned& value, std::uint64_t factor) { BigSigned out = value; out.magnitude = big_mul_u64(value.magnitude, factor); if (big_zero(out.magnitude)) out.negative = false; return out; }
BigSigned signed_subtract(const BigSigned& a, const BigSigned& b) { return signed_add(a, signed_negate(b)); }

bool exact_valid(const ExactBinary& value) { return !value.mantissa.magnitude.overflow; }
ExactBinary invalid_exact() { ExactBinary out; out.mantissa.magnitude.overflow = true; return out; }

bool finite_vec(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 scale(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 negate(const Vec3& a) { return {-a.x, -a.y, -a.z}; }
double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
bool same_pair(const CollisionCandidatePair& a, const CollisionCandidatePair& b) { return a == b; }
bool valid_body_type(BodyType type) { return type == BodyType::Dynamic || type == BodyType::Static || type == BodyType::Kinematic; }

CollisionImpulseResult base_result(const CollisionImpulseInput& input) {
    CollisionImpulseResult result;
    result.pair = input.pair;
    result.initial_velocity_a = input.body_a.velocity;
    result.initial_velocity_b = input.body_b.velocity;
    result.candidate_velocity_a = input.body_a.velocity;
    result.candidate_velocity_b = input.body_b.velocity;
    return result;
}
CollisionImpulseResult reject(CollisionImpulseResult result, CollisionImpulseStatus status, const char* reason) {
    result.status = status;
    result.normal_impulse_magnitude = 0.0;
    result.impulse_a = {};
    result.impulse_b = {};
    result.candidate_velocity_a = result.initial_velocity_a;
    result.candidate_velocity_b = result.initial_velocity_b;
    result.relative_normal_velocity_after = 0.0;
    result.failure_reason = reason;
    return result;
}
bool finite_body(const CollisionImpulseBody& body) {
    return valid_body_type(body.body_type) && valid_entity_id(body.entity) && std::isfinite(body.mass) && body.mass >= 0.0 && finite_vec(body.velocity);
}
Vec3 effective_velocity(const CollisionImpulseBody& body) { return body.body_type == BodyType::Static ? Vec3{} : body.velocity; }
bool supported_unit_normal(const Vec3& n, double& squared) {
    if (!finite_vec(n)) return false;
    squared = dot(n, n);
    return std::isfinite(squared) && std::abs(squared - 1.0) <= 1.0e-10 && squared > 0.0;
}
bool valid_contact_contract(const CollisionImpulseInput& input) {
    const auto& c = input.contact;
    if (c.status != NarrowPhaseStatus::Contact || !same_pair(c.pair, input.pair)) return false;
    if (c.classification != ContactClassification::Touching && c.classification != ContactClassification::Penetrating) return false;
    double normal_squared = 0.0;
    if (!supported_unit_normal(c.normal, normal_squared) || !std::isfinite(c.penetration) || c.penetration < 0.0) return false;
    (void)normal_squared;
    if (c.classification == ContactClassification::Touching && c.penetration != 0.0) return false;
    if (c.classification == ContactClassification::Penetrating && c.penetration <= 0.0) return false;
    return true;
}
bool valid_body_binding(const CollisionImpulseInput& input) {
    return input.body_a.entity == input.pair.first && input.body_b.entity == input.pair.second && input.pair.first != invalid_entity_id && input.pair.second != invalid_entity_id && input.pair.first < input.pair.second && input.body_a.entity != input.body_b.entity;
}

ExactBinary exact_binary(double value) {
    const std::uint64_t bits = std::bit_cast<std::uint64_t>(value);
    const bool negative = (bits >> 63) != 0;
    const std::uint64_t fraction = bits & ((std::uint64_t{1} << 52) - 1);
    const unsigned exponent_bits = static_cast<unsigned>((bits >> 52) & 0x7ffU);
    ExactBinary out;
    if (exponent_bits == 0) { out.mantissa = signed_from_u64(fraction); out.exponent = -1074; }
    else { out.mantissa = signed_from_u64((std::uint64_t{1} << 52) | fraction); out.exponent = static_cast<int>(exponent_bits) - 1023 - 52; }
    if (negative) out.mantissa = signed_negate(out.mantissa);
    return out;
}
ExactBinary exact_difference(double right, double left) {
    const ExactBinary r = exact_binary(right), l = exact_binary(left);
    const int common = r.exponent < l.exponent ? r.exponent : l.exponent;
    ExactBinary out; out.exponent = common;
    out.mantissa = signed_add(signed_shift_left(r.mantissa, static_cast<unsigned>(r.exponent - common)), signed_negate(signed_shift_left(l.mantissa, static_cast<unsigned>(l.exponent - common))));
    if (!exact_valid(out)) return invalid_exact();
    return out;
}
ExactBinary exact_add_binary(const ExactBinary& a, const ExactBinary& b) {
    if (!exact_valid(a) || !exact_valid(b)) return invalid_exact();
    const int common = std::min(a.exponent, b.exponent); ExactBinary out; out.exponent = common;
    out.mantissa = signed_add(signed_shift_left(a.mantissa, static_cast<unsigned>(a.exponent-common)), signed_shift_left(b.mantissa, static_cast<unsigned>(b.exponent-common)));
    return exact_valid(out) ? out : invalid_exact();
}
ExactBinary exact_subtract_binary(const ExactBinary& a, const ExactBinary& b) {
    if (!exact_valid(a) || !exact_valid(b)) return invalid_exact();
    const int common = std::min(a.exponent, b.exponent); ExactBinary out; out.exponent = common;
    out.mantissa = signed_add(signed_shift_left(a.mantissa, static_cast<unsigned>(a.exponent-common)), signed_negate(signed_shift_left(b.mantissa, static_cast<unsigned>(b.exponent-common))));
    return exact_valid(out) ? out : invalid_exact();
}
ExactBinary exact_abs(ExactBinary value) { value.mantissa.negative = false; return value; }
ExactBinary exact_normalize(ExactBinary value) {
    if (!exact_valid(value)) return invalid_exact();
    if (big_zero(value.mantissa.magnitude)) { value.mantissa.negative = false; return value; }
    unsigned trailing = 0;
    for (std::size_t i = 0; i < BigUnsigned::limbs; ++i) {
        if (value.mantissa.magnitude.word[i] == 0) { trailing += 64; continue; }
        trailing += std::countr_zero(value.mantissa.magnitude.word[i]);
        break;
    }
    if (trailing != 0) { value.mantissa.magnitude = big_shift_right(value.mantissa.magnitude, trailing); value.exponent += static_cast<int>(trailing); }
    return value;
}
ExactBinary exact_product_binary(const ExactBinary& a, const ExactBinary& b) {
    if (!exact_valid(a) || !exact_valid(b)) return invalid_exact();
    const ExactBinary na = exact_normalize(a), nb = exact_normalize(b);
    ExactBinary out; out.exponent = na.exponent + nb.exponent;
    const auto is_small = [](const BigSigned& value) {
        for (std::size_t i = 1; i < BigUnsigned::limbs; ++i) if (value.magnitude.word[i] != 0) return false;
        return true;
    };
    if (is_small(na.mantissa)) {
        out.mantissa = signed_mul_u64(nb.mantissa, na.mantissa.magnitude.word[0]);
        if (na.mantissa.negative) out.mantissa = signed_negate(out.mantissa);
    } else if (is_small(nb.mantissa)) {
        out.mantissa = signed_mul_u64(na.mantissa, nb.mantissa.magnitude.word[0]);
        if (nb.mantissa.negative) out.mantissa = signed_negate(out.mantissa);
    } else {
        out.mantissa.magnitude = big_mul(na.mantissa.magnitude, nb.mantissa.magnitude);
        out.mantissa.negative = na.mantissa.negative != nb.mantissa.negative;
        if (big_zero(out.mantissa.magnitude)) out.mantissa.negative = false;
    }
    if (!exact_valid(out)) return invalid_exact();
    return out;
}
ExactBinary exact_transfer(double mass, double before, double after) {
    return exact_product_binary(exact_binary(mass), exact_difference(after, before));
}
bool exact_error_within_scale(const ExactBinary& error, const ExactBinary& scale) {
    if (!exact_valid(error) || !exact_valid(scale)) return false;
    if (big_zero(error.mantissa.magnitude)) return true;
    if (big_zero(scale.mantissa.magnitude)) return false;
    const int error_exponent = error.exponent + 40;
    BigUnsigned lhs = error.mantissa.magnitude, rhs = scale.mantissa.magnitude;
    if (error_exponent < scale.exponent) rhs = big_shift_left(rhs, static_cast<unsigned>(scale.exponent-error_exponent));
    else if (scale.exponent < error_exponent) lhs = big_shift_left(lhs, static_cast<unsigned>(error_exponent-scale.exponent));
    if (lhs.overflow || rhs.overflow) return false;
    return big_compare(lhs, rhs) <= 0;
}
// Energy uses a wider, independently bounded accumulation allowance than the
// per-component impulse contract: the published candidate energy is formed from
// two products and a cancellation-prone sum.  2^-32 is still far below the
// interaction-scale separation of the D2-011 reproducer.
bool exact_energy_error_within_scale(const ExactBinary& error, const ExactBinary& scale) {
    if (!exact_valid(error) || !exact_valid(scale)) return false;
    if (big_zero(error.mantissa.magnitude)) return true;
    if (big_zero(scale.mantissa.magnitude)) return false;
    const int error_exponent = error.exponent + 32;
    BigUnsigned lhs = error.mantissa.magnitude, rhs = scale.mantissa.magnitude;
    if (error_exponent < scale.exponent) rhs = big_shift_left(rhs, static_cast<unsigned>(scale.exponent - error_exponent));
    else if (scale.exponent < error_exponent) lhs = big_shift_left(lhs, static_cast<unsigned>(error_exponent - scale.exponent));
    if (lhs.overflow || rhs.overflow) return false;
    return big_compare(lhs, rhs) <= 0;
}
bool exact_transfer_matches(double mass, double before, double after, double published, double interaction_scale) {
    ExactBinary expected = exact_binary(published); expected.mantissa = signed_negate(expected.mantissa);
    const ExactBinary residual = exact_add_binary(exact_transfer(mass, before, after), expected);
    return exact_error_within_scale(residual, exact_binary(interaction_scale));
}
bool exact_component_matches(double coefficient, double direction, double published, double interaction_scale) {
    ExactBinary expected = exact_binary(published); expected.mantissa = signed_negate(expected.mantissa);
    const ExactBinary residual = exact_add_binary(exact_product_binary(exact_binary(coefficient), exact_binary(direction)), expected);
    return exact_error_within_scale(residual, exact_binary(interaction_scale));
}
bool exact_pair_conserves(double mass_a, double before_a, double after_a, double mass_b, double before_b, double after_b, double interaction_scale) {
    const ExactBinary sum = exact_add_binary(exact_transfer(mass_a, before_a, after_a), exact_transfer(mass_b, before_b, after_b));
    return exact_error_within_scale(sum, exact_binary(interaction_scale));
}
ExactBinary exact_normal_velocity_binary(const Vec3& va, const Vec3& vb, const Vec3& normal) {
    const ExactBinary d[3] = {exact_difference(vb.x, va.x), exact_difference(vb.y, va.y), exact_difference(vb.z, va.z)};
    const ExactBinary n[3] = {exact_binary(normal.x), exact_binary(normal.y), exact_binary(normal.z)};
    int common = std::numeric_limits<int>::max();
    for (int i = 0; i < 3; ++i) if (!big_zero(d[i].mantissa.magnitude) && !big_zero(n[i].mantissa.magnitude)) common = std::min(common, d[i].exponent + n[i].exponent);
    if (common == std::numeric_limits<int>::max()) return {};
    BigSigned sum;
    for (int i = 0; i < 3; ++i) if (!big_zero(d[i].mantissa.magnitude) && !big_zero(n[i].mantissa.magnitude)) {
        BigSigned term = signed_mul_u64(d[i].mantissa, n[i].mantissa.magnitude.word[0]);
        if (n[i].mantissa.negative) term = signed_negate(term);
        sum = signed_add(sum, signed_shift_left(term, static_cast<unsigned>(d[i].exponent + n[i].exponent - common)));
    }
    ExactBinary out; out.mantissa = sum; out.exponent = common; return exact_valid(out) ? out : invalid_exact();
}
double exact_to_double(const ExactBinary& exact) {
    if (!exact_valid(exact)) return std::numeric_limits<double>::quiet_NaN();
    if (big_zero(exact.mantissa.magnitude)) return 0.0;
    const BigUnsigned magnitude = exact.mantissa.magnitude;
    unsigned top = 0;
    for (std::size_t i = BigUnsigned::limbs; i-- > 0;) if (magnitude.word[i] != 0) { top = static_cast<unsigned>(i * 64 + 63 - std::countl_zero(magnitude.word[i])); break; }
    const unsigned shift = top > 52 ? top - 52 : 0;
    BigUnsigned rounded_big{};
    for (std::size_t i = 0; i < BigUnsigned::limbs; ++i) if (i + shift / 64 < BigUnsigned::limbs) {
        rounded_big.word[i] = magnitude.word[i + shift / 64] >> (shift % 64);
        if (shift % 64 != 0 && i + shift / 64 + 1 < BigUnsigned::limbs) rounded_big.word[i] |= magnitude.word[i + shift / 64 + 1] << (64 - shift % 64);
    }
    rounded_big.top = static_cast<std::uint16_t>(std::min<std::size_t>(BigUnsigned::limbs, magnitude.top > shift / 64 ? magnitude.top - shift / 64 : 0));
    trim_top(rounded_big);
    std::uint64_t rounded = rounded_big.word[0];
    if (shift != 0) {
        const BigUnsigned truncated = big_shift_left(rounded_big, shift), remainder = big_subtract(magnitude, truncated), half = big_shift_left(big_from_u64(1), shift - 1);
        if (big_compare(remainder, half) > 0 || (big_compare(remainder, half) == 0 && (rounded & 1U) != 0)) ++rounded;
    }
    double value = std::ldexp(static_cast<double>(rounded), exact.exponent + static_cast<int>(shift));
    if (exact.mantissa.negative) value = -value;
    return value;
}
bool exact_normal_velocity(const Vec3& va, const Vec3& vb, const Vec3& normal, ExactBinary& exact, double& value, int& sign) {
    exact = exact_normal_velocity_binary(va, vb, normal);
    if (!exact_valid(exact)) return false;
    sign = big_zero(exact.mantissa.magnitude) ? 0 : (exact.mantissa.negative ? -1 : 1);
    value = exact_to_double(exact);
    return std::isfinite(value);
}
bool exact_published_matches(const ExactBinary& exact, double published) {
    if (!std::isfinite(published)) return false;
    const ExactBinary residual = exact_subtract_binary(exact_binary(published), exact);
    return exact_error_within_scale(residual, exact_abs(exact));
}
bool exact_restitution_matches(const ExactBinary& incoming, const ExactBinary& outgoing, double restitution) {
    const ExactBinary residual = exact_add_binary(outgoing, exact_product_binary(exact_binary(restitution), incoming));
    return exact_error_within_scale(residual, exact_abs(incoming));
}
bool exact_impulse_coefficient_matches(const ExactBinary& incoming, double restitution, const CollisionImpulseInput& input, double normal_squared, double published) {
    if (!std::isfinite(published) || published <= 0.0) return false;
    const ExactBinary normal_sq = exact_add_binary(exact_product_binary(exact_binary(input.contact.normal.x), exact_binary(input.contact.normal.x)), exact_add_binary(exact_product_binary(exact_binary(input.contact.normal.y), exact_binary(input.contact.normal.y)), exact_product_binary(exact_binary(input.contact.normal.z), exact_binary(input.contact.normal.z))));
    if (big_zero(normal_sq.mantissa.magnitude) || !std::isfinite(normal_squared)) return false;
    const ExactBinary one_plus_restitution = exact_add_binary(exact_binary(1.0), exact_binary(restitution));
    ExactBinary numerator = exact_product_binary(one_plus_restitution, exact_abs(incoming));
    ExactBinary denominator = normal_sq;
    const bool dynamic_a = input.body_a.body_type == BodyType::Dynamic, dynamic_b = input.body_b.body_type == BodyType::Dynamic;
    if (dynamic_a) numerator = exact_product_binary(numerator, exact_binary(input.body_a.mass));
    if (dynamic_b) numerator = exact_product_binary(numerator, exact_binary(input.body_b.mass));
    if (dynamic_a && dynamic_b) denominator = exact_product_binary(denominator, exact_add_binary(exact_binary(input.body_a.mass), exact_binary(input.body_b.mass)));
    const ExactBinary residual = exact_subtract_binary(exact_product_binary(exact_binary(published), denominator), numerator);
    return exact_error_within_scale(residual, exact_abs(numerator));
}
ExactBinary exact_energy_component(double mass, double before, double after, double boundary) {
    const ExactBinary before_relative = exact_difference(before, boundary);
    const ExactBinary after_relative = exact_difference(after, boundary);
    const ExactBinary delta = exact_subtract_binary(after_relative, before_relative);
    const ExactBinary sum = exact_add_binary(after_relative, before_relative);
    ExactBinary result = exact_product_binary(exact_binary(mass), exact_product_binary(delta, sum));
    if (!exact_valid(result)) return invalid_exact();
    result.exponent -= 1; // m/2 * (after-before) * (after+before)
    return result;
}
ExactBinary exact_energy_delta(double mass, const Vec3& before, const Vec3& after, const Vec3& boundary) {
    return exact_add_binary(
        exact_energy_component(mass, before.x, after.x, boundary.x),
        exact_add_binary(exact_energy_component(mass, before.y, after.y, boundary.y), exact_energy_component(mass, before.z, after.z, boundary.z)));
}
ExactBinary exact_normal_squared_binary(const Vec3& normal) {
    return exact_add_binary(
        exact_product_binary(exact_binary(normal.x), exact_binary(normal.x)),
        exact_add_binary(exact_product_binary(exact_binary(normal.y), exact_binary(normal.y)), exact_product_binary(exact_binary(normal.z), exact_binary(normal.z))));
}
ExactBinary exact_one_minus_restitution_squared(double restitution) {
    return exact_subtract_binary(exact_binary(1.0), exact_product_binary(exact_binary(restitution), exact_binary(restitution)));
}
bool exact_collision_energy_matches(const CollisionImpulseInput& input, const Vec3& candidate_a, const Vec3& candidate_b, const ExactBinary& incoming) {
    const bool dynamic_a = input.body_a.body_type == BodyType::Dynamic;
    const bool dynamic_b = input.body_b.body_type == BodyType::Dynamic;
    if (!dynamic_a && !dynamic_b) return true;
    const ExactBinary normal_squared = exact_normal_squared_binary(input.contact.normal);
    const ExactBinary incoming_squared = exact_product_binary(incoming, incoming);
    const ExactBinary loss_factor = exact_one_minus_restitution_squared(input.restitution);
    if (!exact_valid(normal_squared) || !exact_valid(incoming_squared) || !exact_valid(loss_factor)) return false;

    ExactBinary actual{};
    ExactBinary scale{};
    ExactBinary residual{};
    if (dynamic_a && dynamic_b) {
        actual = exact_add_binary(
            exact_energy_delta(input.body_a.mass, input.body_a.velocity, candidate_a, Vec3{}),
            exact_energy_delta(input.body_b.mass, input.body_b.velocity, candidate_b, Vec3{}));
        const ExactBinary mass_product = exact_product_binary(exact_binary(input.body_a.mass), exact_binary(input.body_b.mass));
        const ExactBinary mass_sum = exact_add_binary(exact_binary(input.body_a.mass), exact_binary(input.body_b.mass));
        const ExactBinary denominator = exact_product_binary(exact_binary(2.0), exact_product_binary(normal_squared, mass_sum));
        const ExactBinary expected_numerator = exact_product_binary(mass_product, exact_product_binary(loss_factor, incoming_squared));
        scale = exact_product_binary(mass_product, incoming_squared);
        residual = exact_add_binary(exact_product_binary(actual, denominator), expected_numerator);
    } else {
        const bool dynamic_is_a = dynamic_a;
        const CollisionImpulseBody& body = dynamic_is_a ? input.body_a : input.body_b;
        const Vec3& before = dynamic_is_a ? input.body_a.velocity : input.body_b.velocity;
        const Vec3& after = dynamic_is_a ? candidate_a : candidate_b;
        const CollisionImpulseBody& boundary_body = dynamic_is_a ? input.body_b : input.body_a;
        const Vec3 boundary = boundary_body.body_type == BodyType::Kinematic ? boundary_body.velocity : Vec3{};
        actual = exact_energy_delta(body.mass, before, after, boundary);
        const ExactBinary mass = exact_binary(body.mass);
        const ExactBinary denominator = exact_product_binary(exact_binary(2.0), normal_squared);
        const ExactBinary expected_numerator = exact_product_binary(mass, exact_product_binary(loss_factor, incoming_squared));
        scale = exact_product_binary(mass, incoming_squared);
        residual = exact_add_binary(exact_product_binary(actual, denominator), expected_numerator);
    }
    if (!exact_valid(actual) || !exact_valid(scale) || !exact_valid(residual)) return false;
    return exact_energy_error_within_scale(residual, exact_abs(scale));
}
bool safe_product(double a, double b, double& out) {
    if (!std::isfinite(a) || !std::isfinite(b)) return false;
    int ea = 0, eb = 0; const double ma = std::frexp(a, &ea), mb = std::frexp(b, &eb);
    out = std::ldexp(ma * mb, ea + eb); return std::isfinite(out);
}
bool safe_product3(double a, double b, double c, double& out) {
    double ab = 0.0; return safe_product(a, b, ab) && safe_product(ab, c, out);
}
struct ResponseFractions {
    double fraction_a = 0.0;
    double fraction_b = 0.0;
    double reduced_mass = 0.0;
};
bool stable_response_fractions(const CollisionImpulseBody& a, const CollisionImpulseBody& b, ResponseFractions& out) {
    const bool da = a.body_type == BodyType::Dynamic, db = b.body_type == BodyType::Dynamic;
    if (!da && !db) return false;
    if (da && !db) { out.fraction_a = 1.0; out.fraction_b = 0.0; out.reduced_mass = a.mass; return std::isfinite(out.reduced_mass) && out.reduced_mass > 0.0; }
    if (!da && db) { out.fraction_a = 0.0; out.fraction_b = 1.0; out.reduced_mass = b.mass; return std::isfinite(out.reduced_mass) && out.reduced_mass > 0.0; }
    const double lo = std::min(a.mass, b.mass), hi = std::max(a.mass, b.mass);
    const double ratio = lo / hi, denominator = 1.0 + ratio;
    if (!std::isfinite(ratio) || !std::isfinite(denominator) || denominator <= 0.0) return false;
    if (a.mass <= b.mass) { out.fraction_a = 1.0 / denominator; out.fraction_b = ratio / denominator; }
    else { out.fraction_a = ratio / denominator; out.fraction_b = 1.0 / denominator; }
    out.reduced_mass = lo / denominator;
    return std::isfinite(out.fraction_a) && std::isfinite(out.fraction_b) && std::isfinite(out.reduced_mass) && out.reduced_mass > 0.0;
}
bool safe_quotient(double numerator, double denominator, double& out) {
    if (!std::isfinite(numerator) || !std::isfinite(denominator) || denominator == 0.0) return false;
    int en = 0, ed = 0; const double mn = std::frexp(numerator, &en), md = std::frexp(denominator, &ed);
    out = std::ldexp(mn / md, en - ed); return std::isfinite(out);
}
double interaction_bound(double incoming, double expected, double actual) {
    const double scale = std::max({std::abs(incoming), std::abs(expected), std::abs(actual)});
    return 4096.0 * std::numeric_limits<double>::epsilon() * scale;
}
bool close_interaction(double actual, double expected, double incoming) {
    if (!std::isfinite(actual) || !std::isfinite(expected) || !std::isfinite(incoming)) return false;
    const double bound = interaction_bound(incoming, expected, actual);
    return std::abs(actual - expected) <= bound;
}
bool valid_dynamic_increment(double before, double after, double expected, double interaction_scale) {
    if (!std::isfinite(after) || !std::isfinite(expected) || !std::isfinite(interaction_scale)) return false;
    const double actual = after - before;
    if (!std::isfinite(actual)) return false;
    return std::abs(actual - expected) <= interaction_bound(interaction_scale, expected, actual);
}
bool valid_momentum_transfer(double mass, double before, double after, double expected_impulse, double interaction_scale) {
    return exact_transfer_matches(mass, before, after, expected_impulse, interaction_scale);
}
bool has_dynamic(const CollisionImpulseInput& input) { return input.body_a.body_type == BodyType::Dynamic || input.body_b.body_type == BodyType::Dynamic; }
}

CollisionImpulseResult evaluate_collision_impulse(const CollisionImpulseInput& input) {
    CollisionImpulseResult result = base_result(input);
    if (!valid_body_binding(input)) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "canonical non-self entity binding required");
    if (!finite_body(input.body_a) || !finite_body(input.body_b) || !std::isfinite(input.restitution) || input.restitution < 0.0 || input.restitution > 1.0) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "finite body fields, valid classifications and restitution in [0,1] required");
    if (!input.body_a.response_body_bound || !input.body_b.response_body_bound) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "explicit response-body binding required");
    if (input.contact.status == NarrowPhaseStatus::UnsupportedNumericalRange) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "narrow phase contact is numerically unsupported");
    if (input.contact.status == NarrowPhaseStatus::Separated || input.contact.status == NarrowPhaseStatus::Filtered || input.contact.status == NarrowPhaseStatus::Disabled) return reject(std::move(result), CollisionImpulseStatus::NoEligibleContact, "contact status is not eligible for impulse response");
    if (!valid_contact_contract(input)) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "qualified contact contract rejected");
    if (!input.body_a.active || !input.body_b.active) return reject(std::move(result), CollisionImpulseStatus::NoEligibleContact, "inactive body pair is ineligible");
    if (input.body_a.body_type == BodyType::Dynamic && input.body_a.mass <= 0.0) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "dynamic body requires positive mass");
    if (input.body_b.body_type == BodyType::Dynamic && input.body_b.mass <= 0.0) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "dynamic body requires positive mass");
    if (input.body_a.body_type == BodyType::Kinematic && input.body_a.mass <= 0.0) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "kinematic body requires positive mass");
    if (input.body_b.body_type == BodyType::Kinematic && input.body_b.mass <= 0.0) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "kinematic body requires positive mass");

    const Vec3 va = effective_velocity(input.body_a), vb = effective_velocity(input.body_b);
    ExactBinary exact_incoming;
    double normal_velocity = 0.0; int normal_sign = 0;
    if (!exact_normal_velocity(va, vb, input.contact.normal, exact_incoming, normal_velocity, normal_sign)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "exact normal velocity is not finite");
    if (!exact_published_matches(exact_incoming, normal_velocity)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "published incoming normal velocity is outside exact relative tolerance");
    result.relative_normal_velocity_before = normal_velocity;
    if (normal_sign >= 0) { result.relative_normal_velocity_after = normal_velocity; result.status = CollisionImpulseStatus::ValidContactNoImpulse; result.failure_reason = "separating or resting relative normal velocity"; return result; }
    if (!has_dynamic(input)) { result.relative_normal_velocity_after = normal_velocity; result.status = CollisionImpulseStatus::NoRespondingBody; result.failure_reason = "approaching contact has no dynamic response body"; return result; }

    double normal_squared = 0.0;
    if (!supported_unit_normal(input.contact.normal, normal_squared)) return reject(std::move(result), CollisionImpulseStatus::InvalidInput, "supported contact normal required");
    ResponseFractions fractions;
    if (!stable_response_fractions(input.body_a, input.body_b, fractions)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "stable response fractions are not representable");
    double response_numerator = 0.0, response_speed = 0.0, impulse_magnitude = 0.0;
    if (!safe_product(1.0 + input.restitution, -normal_velocity, response_numerator) || !safe_quotient(response_numerator, normal_squared, response_speed) || response_speed <= 0.0 || !safe_product(fractions.reduced_mass, response_speed, impulse_magnitude) || impulse_magnitude <= 0.0) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "stable impulse magnitude is not representable");
    if (!exact_impulse_coefficient_matches(exact_incoming, input.restitution, input, normal_squared, impulse_magnitude)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "published impulse coefficient is outside exact interaction tolerance");
    const Vec3 impulse_b = scale(input.contact.normal, impulse_magnitude), impulse_a = negate(impulse_b);
    if (!finite_vec(impulse_a) || !finite_vec(impulse_b) || !exact_component_matches(impulse_magnitude, input.contact.normal.x, impulse_b.x, impulse_magnitude) || !exact_component_matches(impulse_magnitude, input.contact.normal.y, impulse_b.y, impulse_magnitude) || !exact_component_matches(impulse_magnitude, input.contact.normal.z, impulse_b.z, impulse_magnitude) || !exact_component_matches(-impulse_magnitude, input.contact.normal.x, impulse_a.x, impulse_magnitude) || !exact_component_matches(-impulse_magnitude, input.contact.normal.y, impulse_a.y, impulse_magnitude) || !exact_component_matches(-impulse_magnitude, input.contact.normal.z, impulse_a.z, impulse_magnitude)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "interaction impulse is not representable");
    Vec3 delta_a{}, delta_b{};
    const auto delta = [&](double fraction, const Vec3& direction, Vec3& output) {
        double factor = 0.0; if (!safe_product(response_speed, fraction, factor)) return false;
        return safe_product(factor, direction.x, output.x) && safe_product(factor, direction.y, output.y) && safe_product(factor, direction.z, output.z);
    };
    if (input.body_a.body_type == BodyType::Dynamic && !delta(fractions.fraction_a, negate(input.contact.normal), delta_a)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "body A velocity increment is not representable");
    if (input.body_b.body_type == BodyType::Dynamic && !delta(fractions.fraction_b, input.contact.normal, delta_b)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "body B velocity increment is not representable");
    const Vec3 candidate_a = input.body_a.body_type == BodyType::Dynamic ? add(input.body_a.velocity, delta_a) : input.body_a.velocity;
    const Vec3 candidate_b = input.body_b.body_type == BodyType::Dynamic ? add(input.body_b.velocity, delta_b) : input.body_b.velocity;
    if (!finite_vec(candidate_a) || !finite_vec(candidate_b)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "candidate velocity overflow");
    const double scale_a = std::max(std::abs(delta_a.x), std::max(std::abs(delta_a.y), std::abs(delta_a.z))), scale_b = std::max(std::abs(delta_b.x), std::max(std::abs(delta_b.y), std::abs(delta_b.z)));
    if (input.body_a.body_type == BodyType::Dynamic && (!valid_dynamic_increment(input.body_a.velocity.x, candidate_a.x, delta_a.x, scale_a) || !valid_dynamic_increment(input.body_a.velocity.y, candidate_a.y, delta_a.y, scale_a) || !valid_dynamic_increment(input.body_a.velocity.z, candidate_a.z, delta_a.z, scale_a) || !valid_momentum_transfer(input.body_a.mass, input.body_a.velocity.x, candidate_a.x, impulse_a.x, impulse_magnitude) || !valid_momentum_transfer(input.body_a.mass, input.body_a.velocity.y, candidate_a.y, impulse_a.y, impulse_magnitude) || !valid_momentum_transfer(input.body_a.mass, input.body_a.velocity.z, candidate_a.z, impulse_a.z, impulse_magnitude))) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "body A published response loses required momentum transfer");
    if (input.body_b.body_type == BodyType::Dynamic && (!valid_dynamic_increment(input.body_b.velocity.x, candidate_b.x, delta_b.x, scale_b) || !valid_dynamic_increment(input.body_b.velocity.y, candidate_b.y, delta_b.y, scale_b) || !valid_dynamic_increment(input.body_b.velocity.z, candidate_b.z, delta_b.z, scale_b) || !valid_momentum_transfer(input.body_b.mass, input.body_b.velocity.x, candidate_b.x, impulse_b.x, impulse_magnitude) || !valid_momentum_transfer(input.body_b.mass, input.body_b.velocity.y, candidate_b.y, impulse_b.y, impulse_magnitude) || !valid_momentum_transfer(input.body_b.mass, input.body_b.velocity.z, candidate_b.z, impulse_b.z, impulse_magnitude))) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "body B published response loses required momentum transfer");
    if (input.body_a.body_type == BodyType::Dynamic && input.body_b.body_type == BodyType::Dynamic) {
        if (!exact_pair_conserves(input.body_a.mass, input.body_a.velocity.x, candidate_a.x, input.body_b.mass, input.body_b.velocity.x, candidate_b.x, impulse_magnitude) || !exact_pair_conserves(input.body_a.mass, input.body_a.velocity.y, candidate_a.y, input.body_b.mass, input.body_b.velocity.y, candidate_b.y, impulse_magnitude) || !exact_pair_conserves(input.body_a.mass, input.body_a.velocity.z, candidate_a.z, input.body_b.mass, input.body_b.velocity.z, candidate_b.z, impulse_magnitude)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "pair momentum residual is not representable");
    }
    const Vec3 ea = input.body_a.body_type == BodyType::Static ? Vec3{} : candidate_a, eb = input.body_b.body_type == BodyType::Static ? Vec3{} : candidate_b;
    ExactBinary exact_outgoing;
    double after = 0.0; int after_sign = 0;
    if (!exact_normal_velocity(ea, eb, input.contact.normal, exact_outgoing, after, after_sign)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "post-response normal velocity is not finite");
    if (!exact_published_matches(exact_outgoing, after) || !exact_restitution_matches(exact_incoming, exact_outgoing, input.restitution)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "published response violates exact restitution invariant");
    if (!exact_collision_energy_matches(input, candidate_a, candidate_b, exact_incoming)) return reject(std::move(result), CollisionImpulseStatus::UnsupportedNumericalRange, "collision-induced energy relationship is not representable");
    result.status = CollisionImpulseStatus::AppliedImpulse; result.relative_normal_velocity_after = after; result.normal_impulse_magnitude = impulse_magnitude; result.impulse_a = impulse_a; result.impulse_b = impulse_b; result.candidate_velocity_a = candidate_a; result.candidate_velocity_b = candidate_b; result.failure_reason = "impulse applied to standalone candidate state"; return result;
}
}
