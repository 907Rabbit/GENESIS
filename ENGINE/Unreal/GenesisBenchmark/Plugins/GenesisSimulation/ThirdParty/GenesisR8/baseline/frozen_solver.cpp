#include "frozen_solver.hpp"
#include "frozen_checked_arithmetic.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <tuple>

namespace genesis::frozen3b {
namespace {

using ExactUInt = checked::Integer;
constexpr std::size_t kExactLimbs = ExactUInt::kWords;

struct ExactInt {
    ExactUInt magnitude{};
    bool negative = false;
};

struct cpp_rational {
    ExactInt value{};
    int exponent = 0;
    cpp_rational() = default;
    cpp_rational(int input) {
        if (input < 0) { value.negative = true; input = -input; }
        value.magnitude.limb[0] = static_cast<std::uint64_t>(input);
    }
    bool valid() const { return value.magnitude.valid; }
    bool zero() const { return valid() && value.magnitude.zero(); }
    int sign() const { return !valid() ? 0 : zero() ? 0 : value.negative ? -1 : 1; }
};

cpp_rational make_exact(ExactUInt magnitude, bool negative, int exponent) {
    cpp_rational out; out.value.magnitude = magnitude; out.value.negative = negative && !magnitude.zero(); out.exponent = exponent; return out;
}

cpp_rational operator-(const cpp_rational& input) { return make_exact(input.value.magnitude, !input.value.negative, input.exponent); }
std::size_t exact_bit_length(const cpp_rational& value) {
    if (!value.valid()) return 0;
    std::size_t index = kExactLimbs;
    while (index > 0 && value.value.magnitude.limb[index - 1] == 0) --index;
    if (index == 0) return 0;
    return (index - 1) * 64 + (64 - std::countl_zero(value.value.magnitude.limb[index - 1]));
}
bool operator<(const cpp_rational& a, const cpp_rational& b);
bool operator==(const cpp_rational& a, const cpp_rational& b) {
    return a.valid() && b.valid() && !(a < b) && !(b < a);
}
bool operator!=(const cpp_rational& a, const cpp_rational& b) { return !(a == b); }
bool operator<(const cpp_rational& a, const cpp_rational& b) {
    if (!a.valid() || !b.valid()) return false;
    if (a.sign() != b.sign()) return a.sign() < b.sign();
    if (a.zero()) return false;
    if (a.value.negative) return (-b) < (-a);
    const std::size_t a_bits = exact_bit_length(a), b_bits = exact_bit_length(b);
    const int a_top = a.exponent + static_cast<int>(a_bits), b_top = b.exponent + static_cast<int>(b_bits);
    if (a_top != b_top) return a_top < b_top;
    const int common = std::min(a.exponent, b.exponent);
    ExactUInt am = a.value.magnitude, bm = b.value.magnitude;
    if (!am.shift_left(static_cast<std::size_t>(a.exponent - common)) || !bm.shift_left(static_cast<std::size_t>(b.exponent - common))) return false;
    return am.compare(bm) < 0;
}
bool operator>(const cpp_rational& a, const cpp_rational& b) { return b < a; }
cpp_rational operator+(const cpp_rational& a, const cpp_rational& b) {
    if (!a.valid() || !b.valid()) { cpp_rational invalid; invalid.value.magnitude.valid = false; return invalid; }
    if (a.zero()) return b; if (b.zero()) return a;
    const int common = std::min(a.exponent, b.exponent);
    ExactUInt am = a.value.magnitude, bm = b.value.magnitude;
    if (!am.shift_left(static_cast<std::size_t>(a.exponent - common)) || !bm.shift_left(static_cast<std::size_t>(b.exponent - common))) { cpp_rational invalid; invalid.value.magnitude.valid = false; return invalid; }
    if (a.value.negative == b.value.negative) return make_exact(ExactUInt::add(am, bm), a.value.negative, common);
    const int comparison = am.compare(bm);
    return comparison >= 0 ? make_exact(ExactUInt::subtract(am, bm), a.value.negative, common) : make_exact(ExactUInt::subtract(bm, am), b.value.negative, common);
}
cpp_rational& operator+=(cpp_rational& a, const cpp_rational& b) { a = a + b; return a; }
cpp_rational operator-(const cpp_rational& a, const cpp_rational& b) { return a + (-b); }
cpp_rational operator*(const cpp_rational& a, const cpp_rational& b) { return make_exact(ExactUInt::multiply(a.value.magnitude, b.value.magnitude), a.value.negative != b.value.negative, a.exponent + b.exponent); }

constexpr std::size_t kMaxBodies = 8;
constexpr std::size_t kMaxContacts = 8;
constexpr double kEpsilon = std::numeric_limits<double>::epsilon();
constexpr double kRelativeGuard = 512.0 * kEpsilon;

cpp_rational exact_abs(cpp_rational value);
cpp_rational exact_dot_vec(Vec3 a, Vec3 b);
cpp_rational exact_binary(double value);
std::array<cpp_rational, 3> exact_velocity_difference(const Body& after, const Body& before);

struct Row {
    std::map<std::uint64_t, Vec3> coefficients;
    Contact contact;
    double boundary = 0.0;
};

cpp_rational exact_dynamic_delta_scale(const Row& row, const std::map<std::uint64_t, Body>& before, const std::map<std::uint64_t, Body>& after) {
    cpp_rational scale(0);
    for (const auto id : {row.contact.a, row.contact.b}) {
        const auto& old_body = before.at(id); const auto& new_body = after.at(id);
        if (old_body.kind != BodyKind::Dynamic || !old_body.active) continue;
        const auto delta = exact_velocity_difference(new_body, old_body);
        const auto term = exact_binary(row.contact.normal.x) * delta[0] +
                          exact_binary(row.contact.normal.y) * delta[1] +
                          exact_binary(row.contact.normal.z) * delta[2];
        if (!term.valid()) { cpp_rational invalid; invalid.value.magnitude.valid = false; return invalid; }
        scale = scale + exact_abs(term);
        if (!scale.valid()) return scale;
    }
    return scale;
}

struct Prepared {
    Input input;
    std::map<std::uint64_t, Body> bodies;
    std::vector<Row> rows;
    std::vector<std::vector<double>> matrix;
    std::vector<int> row_exponents;
    std::vector<double> wminus;
    std::vector<double> wminus_scaled;
    std::vector<int> exact_wminus_sign;
    std::vector<cpp_rational> exact_wminus;
    std::uint32_t island_count = 0;
    bool numerical_issue = false;
};

cpp_rational exact_binary(double value) {
    if (!std::isfinite(value)) { cpp_rational invalid; invalid.value.magnitude.valid = false; return invalid; }
    const std::uint64_t bits = std::bit_cast<std::uint64_t>(value);
    const bool negative = (bits >> 63U) != 0;
    const unsigned exponent_bits = static_cast<unsigned>((bits >> 52U) & 0x7ffU);
    const std::uint64_t fraction = bits & ((std::uint64_t{1} << 52U) - 1U);
    if (exponent_bits == 0U && fraction == 0U) return cpp_rational(0);
    ExactUInt mantissa{};
    mantissa.limb[0] = exponent_bits == 0U ? fraction : ((std::uint64_t{1} << 52U) | fraction);
    const int exponent = exponent_bits == 0U ? -1074 : static_cast<int>(exponent_bits) - 1023 - 52;
    return make_exact(mantissa, negative, exponent);
}

cpp_rational exact_abs(cpp_rational value) {
    if (value.valid()) value.value.negative = false;
    return value;
}

enum class ExactComparison { Less, Equal, Greater, Unsupported };

ExactComparison exact_compare(const cpp_rational& a, const cpp_rational& b) {
    if (!a.valid() || !b.valid()) return ExactComparison::Unsupported;
    const int sa = a.sign(), sb = b.sign();
    if (sa != sb) return sa < sb ? ExactComparison::Less : ExactComparison::Greater;
    if (sa == 0) return ExactComparison::Equal;
    if (sa < 0) {
        const auto reversed = exact_compare(-a, -b);
        if (reversed == ExactComparison::Less) return ExactComparison::Greater;
        if (reversed == ExactComparison::Greater) return ExactComparison::Less;
        return reversed;
    }
    const std::size_t a_bits = exact_bit_length(a), b_bits = exact_bit_length(b);
    const int a_top = a.exponent + static_cast<int>(a_bits), b_top = b.exponent + static_cast<int>(b_bits);
    if (a_top != b_top) return a_top < b_top ? ExactComparison::Less : ExactComparison::Greater;
    const int common = std::min(a.exponent, b.exponent);
    ExactUInt am = a.value.magnitude, bm = b.value.magnitude;
    if (!am.shift_left(static_cast<std::size_t>(a.exponent - common)) ||
        !bm.shift_left(static_cast<std::size_t>(b.exponent - common))) return ExactComparison::Unsupported;
    const int comparison = am.compare(bm);
    return comparison < 0 ? ExactComparison::Less : comparison > 0 ? ExactComparison::Greater : ExactComparison::Equal;
}

cpp_rational exact_max(cpp_rational a, const cpp_rational& b) {
    if (!a.valid() || !b.valid()) { cpp_rational invalid; invalid.value.magnitude.valid = false; return invalid; }
    const auto comparison = exact_compare(a, b);
    if (comparison == ExactComparison::Unsupported) { cpp_rational invalid; invalid.value.magnitude.valid = false; return invalid; }
    return comparison == ExactComparison::Less ? b : a;
}

cpp_rational exact_tolerance(const cpp_rational& scale) {
    if (!scale.valid()) { cpp_rational invalid; invalid.value.magnitude.valid = false; return invalid; }
    return make_exact(scale.value.magnitude, false, scale.exponent - 42);
}

bool exact_within_tolerance(const cpp_rational& value, const cpp_rational& scale) {
    if (!value.valid() || !scale.valid()) return false;
    if (scale.zero()) return value.zero();
    const cpp_rational magnitude = exact_abs(value), limit = exact_tolerance(scale);
    const auto comparison = exact_compare(limit, magnitude);
    return comparison == ExactComparison::Greater || comparison == ExactComparison::Equal;
}


cpp_rational exact_dot_difference(Vec3 normal, Vec3 b, Vec3 a) {
    return exact_binary(normal.x) * (exact_binary(b.x) - exact_binary(a.x)) +
           exact_binary(normal.y) * (exact_binary(b.y) - exact_binary(a.y)) +
           exact_binary(normal.z) * (exact_binary(b.z) - exact_binary(a.z));
}

cpp_rational exact_dot_vec(Vec3 a, Vec3 b) {
    return exact_binary(a.x) * exact_binary(b.x) + exact_binary(a.y) * exact_binary(b.y) + exact_binary(a.z) * exact_binary(b.z);
}

std::array<cpp_rational, 3> exact_velocity_difference(const Body& after, const Body& before) {
    return {exact_binary(after.velocity.x) - exact_binary(before.velocity.x),
            exact_binary(after.velocity.y) - exact_binary(before.velocity.y),
            exact_binary(after.velocity.z) - exact_binary(before.velocity.z)};
}

struct exact_fraction {
    cpp_rational numerator;
    ExactUInt denominator{};
    exact_fraction() { denominator.limb[0] = 1; }
    explicit exact_fraction(cpp_rational value) : numerator(std::move(value)) { denominator.limb[0] = 1; }
    bool valid() const { return numerator.valid() && denominator.valid && !denominator.zero(); }
};

exact_fraction fraction_invalid() { exact_fraction out; out.numerator.value.magnitude.valid = false; return out; }
exact_fraction fraction_from_dyadic(const cpp_rational& value) { return value.valid() ? exact_fraction(value) : fraction_invalid(); }

exact_fraction fraction_from_mass(cpp_rational value, double mass) {
    const auto exact_mass = exact_binary(mass);
    if (!value.valid() || !exact_mass.valid() || exact_mass.zero() || exact_mass < 0) return fraction_invalid();
    exact_fraction out;
    out.numerator = make_exact(value.value.magnitude, value.value.negative, value.exponent - exact_mass.exponent);
    out.denominator = exact_mass.value.magnitude;
    return out;
}

exact_fraction fraction_add(const exact_fraction& a, const exact_fraction& b) {
    if (!a.valid() || !b.valid()) return fraction_invalid();
    const auto left_den = make_exact(b.denominator, false, 0), right_den = make_exact(a.denominator, false, 0);
    const auto left = a.numerator * left_den, right = b.numerator * right_den;
    exact_fraction out; out.denominator = ExactUInt::multiply(a.denominator, b.denominator); out.numerator = left + right;
    return out.valid() ? out : fraction_invalid();
}

exact_fraction fraction_negate(exact_fraction value) { value.numerator = -value.numerator; return value; }
exact_fraction fraction_sub(const exact_fraction& a, const exact_fraction& b) { return fraction_add(a, fraction_negate(b)); }
exact_fraction fraction_scale_pow2(const exact_fraction& value, int exponent) {
    if (!value.valid()) return fraction_invalid();
    exact_fraction out = value; out.numerator.exponent += exponent; return out;
}
exact_fraction fraction_abs(exact_fraction value) { value.numerator = exact_abs(value.numerator); return value; }
enum class FractionComparison { Less, Equal, Greater, Unsupported };

bool fraction_within(FractionComparison value) {
    return value == FractionComparison::Less || value == FractionComparison::Equal;
}

FractionComparison fraction_compare(const exact_fraction& a, const exact_fraction& b);
exact_fraction fraction_max(exact_fraction a, const exact_fraction& b) {
    if (!a.valid() || !b.valid()) return fraction_invalid();
    const auto comparison = fraction_compare(a, b);
    if (comparison == FractionComparison::Unsupported) return fraction_invalid();
    return comparison == FractionComparison::Less ? b : a;
}

FractionComparison fraction_compare(const exact_fraction& a, const exact_fraction& b) {
    // Invalid operands and checked cross-product overflow are deliberately a
    // fourth state.  They must never collapse into mathematical equality.
    if (!a.valid() || !b.valid()) return FractionComparison::Unsupported;
    const auto left = a.numerator * make_exact(b.denominator, false, 0);
    const auto right = b.numerator * make_exact(a.denominator, false, 0);
    if (!left.valid() || !right.valid()) return FractionComparison::Unsupported;
    switch (exact_compare(left, right)) {
        case ExactComparison::Less: return FractionComparison::Less;
        case ExactComparison::Greater: return FractionComparison::Greater;
        case ExactComparison::Equal: return FractionComparison::Equal;
        case ExactComparison::Unsupported: return FractionComparison::Unsupported;
    }
    return FractionComparison::Unsupported;
}

FractionComparison fraction_within_tolerance(const exact_fraction& value, const exact_fraction& scale) {
    if (!value.valid() || !scale.valid()) return FractionComparison::Unsupported;
    if (scale.numerator.zero()) return value.numerator.zero() ? FractionComparison::Equal : FractionComparison::Greater;
    return fraction_compare(fraction_abs(value), fraction_scale_pow2(scale, -42));
}

int exact_sign(const cpp_rational& value) { return value == 0 ? 0 : value < 0 ? -1 : 1; }

long double exact_relative_magnitude(const cpp_rational& numerator, const cpp_rational& denominator) {
    if (!numerator.valid() || !denominator.valid() || numerator.zero()) return 0.0L;
    if (denominator.zero()) return std::numeric_limits<long double>::infinity();
    auto top = [](const cpp_rational& value) {
        std::size_t index = kExactLimbs;
        while (index > 0 && value.value.magnitude.limb[index - 1] == 0) --index;
        if (index == 0) return std::pair<int, long double>{0, 0.0L};
        const auto word = value.value.magnitude.limb[index - 1];
        const int bits = 64 - static_cast<int>(std::countl_zero(word));
        return std::pair<int, long double>{value.exponent + static_cast<int>((index - 1) * 64) + bits,
                                           std::ldexp(static_cast<long double>(word), -bits)};
    };
    const auto a = top(numerator), b = top(denominator);
    const int exponent_difference = a.first - b.first;
    return std::ldexp(a.second / b.second, exponent_difference);
}

enum class Validation { Accepted, Unsupported, Invalid };

Vec3 neg(Vec3 v) { return {-v.x, -v.y, -v.z}; }

bool finite_vec(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finite_add(double a, double b, double& out) {
    out = a + b;
    return std::isfinite(out);
}

bool finite_mul(double a, double b, double& out) {
    out = a * b;
    return std::isfinite(out);
}

bool finite_dot(Vec3 a, Vec3 b, double& out) {
    double x = 0.0, y = 0.0, z = 0.0, xy = 0.0;
    if (!finite_mul(a.x, b.x, x) || !finite_mul(a.y, b.y, y) || !finite_mul(a.z, b.z, z)) return false;
    if (!finite_add(x, y, xy) || !finite_add(xy, z, out)) return false;
    return true;
}

bool finite_vec_add(Vec3 a, Vec3 b, Vec3& out) {
    return finite_add(a.x, b.x, out.x) && finite_add(a.y, b.y, out.y) && finite_add(a.z, b.z, out.z);
}

bool finite_vec_scale(Vec3 a, double s, Vec3& out) {
    return finite_mul(a.x, s, out.x) && finite_mul(a.y, s, out.y) && finite_mul(a.z, s, out.z);
}

std::map<std::uint64_t, Body> body_map(const Input& input) {
    std::map<std::uint64_t, Body> result;
    for (const auto& body : input.bodies) result.emplace(body.id, body);
    return result;
}

bool contact_less(const Contact& lhs, const Contact& rhs) {
    return std::tie(lhs.a, lhs.b, lhs.normal.x, lhs.normal.y, lhs.normal.z) <
           std::tie(rhs.a, rhs.b, rhs.normal.x, rhs.normal.y, rhs.normal.z);
}

Input normalize_contacts(const Input& source) {
    Input result = source;
    for (auto& contact : result.contacts) {
        if (contact.a > contact.b) {
            std::swap(contact.a, contact.b);
            contact.normal = neg(contact.normal);
        }
    }
    std::sort(result.bodies.begin(), result.bodies.end(), [](const Body& a, const Body& b) { return a.id < b.id; });
    std::sort(result.contacts.begin(), result.contacts.end(), contact_less);
    return result;
}

bool safe_ratio(double numerator, double denominator, double& out) {
    if (!std::isfinite(numerator) || !std::isfinite(denominator) || denominator == 0.0) return false;
    if (numerator == 0.0) { out = 0.0; return true; }
    int en = 0, ed = 0;
    const double mn = std::frexp(numerator, &en);
    const double md = std::frexp(denominator, &ed);
    out = std::scalbn(mn / md, en - ed);
    return std::isfinite(out);
}

bool scaled_ratio(double numerator, double denominator, int row_exponent, double& out) {
    if (!std::isfinite(numerator) || !std::isfinite(denominator) || denominator == 0.0) return false;
    if (numerator == 0.0) { out = 0.0; return true; }
    int en = 0, ed = 0;
    const double mn = std::frexp(numerator, &en);
    const double md = std::frexp(denominator, &ed);
    out = std::scalbn(mn / md, en - ed - row_exponent);
    return std::isfinite(out);
}

int ratio_exponent(double numerator, double denominator) {
    if (numerator == 0.0) return std::numeric_limits<int>::min();
    int en = 0, ed = 0;
    (void)std::frexp(numerator, &en);
    (void)std::frexp(denominator, &ed);
    return en - ed;
}

Vec3 effective_velocity(const Body& body) {
    if (body.kind == BodyKind::Static) return {};
    return body.velocity;
}

bool approximately_scaled(double value, double reference, double tolerance = kRelativeGuard) {
    const double scale = std::max({std::abs(value), std::abs(reference), std::numeric_limits<double>::denorm_min()});
    return std::abs(value - reference) <= tolerance * scale;
}

bool solve_scaled_linear(const std::vector<std::vector<double>>& matrix,
                         const std::vector<double>& rhs,
                         std::vector<double>& solution,
                         bool& singular,
                         bool& inconsistent) {
    const std::size_t n = matrix.size();
    singular = false;
    inconsistent = false;
    if (n == 0) { solution.clear(); return true; }
    std::vector<std::vector<double>> a(n, std::vector<double>(n + 1, 0.0));
    for (std::size_t r = 0; r < n; ++r) {
        if (matrix[r].size() != n || !std::isfinite(rhs[r])) return false;
        double scale = 0.0;
        for (std::size_t c = 0; c < n; ++c) {
            if (!std::isfinite(matrix[r][c])) return false;
            scale = std::max(scale, std::abs(matrix[r][c]));
            a[r][c] = matrix[r][c];
        }
        a[r][n] = rhs[r];
        if (scale > 0.0) for (std::size_t c = 0; c <= n; ++c) a[r][c] /= scale;
    }
    std::size_t row = 0;
    for (std::size_t column = 0; column < n && row < n; ++column) {
        std::size_t pivot = row;
        for (std::size_t candidate = row + 1; candidate < n; ++candidate)
            if (std::abs(a[candidate][column]) > std::abs(a[pivot][column])) pivot = candidate;
        double pivot_scale = 0.0;
        for (std::size_t c = column; c < n; ++c) pivot_scale = std::max(pivot_scale, std::abs(a[pivot][c]));
        if (pivot_scale == 0.0 || std::abs(a[pivot][column]) <= 256.0 * kEpsilon * pivot_scale) continue;
        std::swap(a[pivot], a[row]);
        const double divisor = a[row][column];
        for (std::size_t c = column; c <= n; ++c) {
            a[row][c] /= divisor;
            if (!std::isfinite(a[row][c])) return false;
        }
        for (std::size_t r = 0; r < n; ++r) {
            if (r == row) continue;
            const double factor = a[r][column];
            if (factor == 0.0) continue;
            for (std::size_t c = column; c <= n; ++c) {
                a[r][c] -= factor * a[row][c];
                if (!std::isfinite(a[r][c])) return false;
            }
        }
        ++row;
    }
    for (std::size_t r = 0; r < n; ++r) {
        double coefficient_scale = 0.0;
        for (std::size_t c = 0; c < n; ++c) coefficient_scale = std::max(coefficient_scale, std::abs(a[r][c]));
        if (coefficient_scale <= 256.0 * kEpsilon && std::abs(a[r][n]) > 256.0 * kEpsilon) inconsistent = true;
    }
    singular = row < n;
    if (singular || inconsistent) return false;
    solution.assign(n, 0.0);
    for (std::size_t r = 0; r < n; ++r) {
        std::size_t pivot = 0;
        while (pivot < n && std::abs(a[r][pivot]) <= 256.0 * kEpsilon) ++pivot;
        if (pivot == n) return false;
        solution[pivot] = a[r][n];
        if (!std::isfinite(solution[pivot])) return false;
    }
    return true;
}

void build_island_count(Prepared& prepared) {
    std::map<std::uint64_t, std::uint64_t> parent;
    for (const auto& body : prepared.input.bodies)
        if (body.kind == BodyKind::Dynamic && body.active) parent[body.id] = body.id;
    auto find = [&](auto&& self, std::uint64_t id) -> std::uint64_t {
        auto& p = parent[id];
        if (p == id) return id;
        p = self(self, p);
        return p;
    };
    auto unite = [&](std::uint64_t a, std::uint64_t b) {
        if (parent.find(a) == parent.end() || parent.find(b) == parent.end()) return;
        const auto ra = find(find, a); const auto rb = find(find, b);
        if (ra != rb) parent[ra] = rb;
    };
    for (const auto& row : prepared.rows) {
        if (row.coefficients.size() == 2) {
            auto a = row.coefficients.begin(); auto b = std::next(a);
            unite(a->first, b->first);
        }
    }
    std::set<std::uint64_t> roots;
    for (const auto& [id, unused] : parent) roots.insert(find(find, id));
    prepared.island_count = static_cast<std::uint32_t>(roots.size());
}

bool prepare(const Input& source, Prepared& prepared, std::string& reason) {
    if (!valid_input(source, reason)) return false;
    prepared = {};
    prepared.input = normalize_contacts(source);
    prepared.bodies = body_map(prepared.input);
    for (const auto& contact : prepared.input.contacts) {
        const auto& a = prepared.bodies.at(contact.a);
        const auto& b = prepared.bodies.at(contact.b);
        if (!a.active || !b.active) continue;
        Row row; row.contact = contact;
        if (a.kind == BodyKind::Dynamic) row.coefficients[a.id] = neg(contact.normal);
        if (b.kind == BodyKind::Dynamic) {
            const auto it = row.coefficients.find(b.id);
            row.coefficients[b.id] = it == row.coefficients.end() ? contact.normal : it->second + contact.normal;
        }
        Vec3 boundary_velocity{};
        if (a.kind != BodyKind::Dynamic && !finite_vec_add(boundary_velocity, neg(effective_velocity(a)), boundary_velocity)) {
            reason = "nonfinite boundary velocity"; return false;
        }
        if (b.kind != BodyKind::Dynamic && !finite_vec_add(boundary_velocity, effective_velocity(b), boundary_velocity)) {
            reason = "nonfinite boundary velocity"; return false;
        }
        if (!finite_dot(contact.normal, boundary_velocity, row.boundary)) {
            reason = "nonfinite boundary velocity"; return false;
        }
        prepared.rows.push_back(row);
    }
    build_island_count(prepared);
    prepared.wminus.assign(prepared.rows.size(), 0.0);
    prepared.exact_wminus_sign.assign(prepared.rows.size(), 0);
    prepared.exact_wminus.assign(prepared.rows.size(), cpp_rational(0));
    for (std::size_t r = 0; r < prepared.rows.size(); ++r) {
        const auto& a = prepared.bodies.at(prepared.rows[r].contact.a);
        const auto& b = prepared.bodies.at(prepared.rows[r].contact.b);
        const auto exact_contact = exact_dot_difference(prepared.rows[r].contact.normal, effective_velocity(b), effective_velocity(a));
        if (!exact_contact.valid()) prepared.numerical_issue = true;
        prepared.exact_wminus[r] = exact_contact;
        prepared.exact_wminus_sign[r] = exact_sign(exact_contact);
        double value = prepared.rows[r].boundary;
        for (const auto& [id, coefficient] : prepared.rows[r].coefficients) {
            double term = 0.0;
            if (!finite_dot(coefficient, prepared.bodies.at(id).velocity, term) || !finite_add(value, term, value)) {
                prepared.numerical_issue = true; reason = "nonfinite normal velocity"; return false;
            }
        }
        prepared.wminus[r] = value;
        if (prepared.wminus[r] == 0.0 && prepared.exact_wminus_sign[r] != 0)
            prepared.wminus[r] = std::copysign(std::numeric_limits<double>::denorm_min(), static_cast<double>(prepared.exact_wminus_sign[r]));
    }
    prepared.row_exponents.assign(prepared.rows.size(), 0);
    for (std::size_t r = 0; r < prepared.rows.size(); ++r) {
        int max_exponent = std::numeric_limits<int>::min();
        for (std::size_t c = 0; c < prepared.rows.size(); ++c) {
            for (const auto& [id, left] : prepared.rows[r].coefficients) {
                const auto it = prepared.rows[c].coefficients.find(id);
                if (it == prepared.rows[c].coefficients.end()) continue;
                double numerator = 0.0;
                if (!finite_dot(left, it->second, numerator)) { prepared.numerical_issue = true; continue; }
                max_exponent = std::max(max_exponent, ratio_exponent(numerator, prepared.bodies.at(id).mass));
            }
        }
        prepared.row_exponents[r] = max_exponent == std::numeric_limits<int>::min() ? 0 : max_exponent;
    }
    prepared.matrix.assign(prepared.rows.size(), std::vector<double>(prepared.rows.size(), 0.0));
    prepared.wminus_scaled.assign(prepared.rows.size(), 0.0);
    for (std::size_t r = 0; r < prepared.rows.size(); ++r) {
        prepared.wminus_scaled[r] = std::scalbn(prepared.wminus[r], -prepared.row_exponents[r]);
        if (prepared.wminus[r] != 0.0 && prepared.wminus_scaled[r] == 0.0) prepared.numerical_issue = true;
        for (std::size_t c = 0; c < prepared.rows.size(); ++c) {
            double value = 0.0;
            for (const auto& [id, left] : prepared.rows[r].coefficients) {
                const auto it = prepared.rows[c].coefficients.find(id);
                if (it == prepared.rows[c].coefficients.end()) continue;
                double numerator = 0.0, term = 0.0;
                if (!finite_dot(left, it->second, numerator) ||
                    !scaled_ratio(numerator, prepared.bodies.at(id).mass, prepared.row_exponents[r], term) ||
                    !finite_add(value, term, value)) prepared.numerical_issue = true;
            }
            prepared.matrix[r][c] = value;
        }
    }
    return true;
}

std::vector<double> scaled_contact_velocity(const Prepared& prepared, const std::vector<double>& lambda) {
    std::vector<double> result = prepared.wminus_scaled;
    for (std::size_t r = 0; r < result.size(); ++r) {
        for (std::size_t c = 0; c < result.size(); ++c) {
            const double term = prepared.matrix[r][c] * lambda[c];
            if (std::isfinite(term)) result[r] += term;
            else result[r] = std::numeric_limits<double>::quiet_NaN();
        }
    }
    return result;
}

bool reconstruct(const Prepared& prepared, const std::vector<double>& lambda, std::vector<Body>& result) {
    result = prepared.input.bodies;
    for (auto& body : result) {
        if (body.kind != BodyKind::Dynamic || !body.active) continue;
        Vec3 delta{};
        for (std::size_t r = 0; r < prepared.rows.size(); ++r) {
            const auto it = prepared.rows[r].coefficients.find(body.id);
            if (it == prepared.rows[r].coefficients.end()) continue;
            double ratio = 0.0; Vec3 part{};
            if (!safe_ratio(lambda[r], body.mass, ratio) || !finite_vec_scale(it->second, ratio, part) || !finite_vec_add(delta, part, delta)) return false;
        }
        if (!finite_vec_add(body.velocity, delta, body.velocity)) return false;
    }
    return true;
}

double vector_norm(Vec3 v) {
    const double maximum = std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)});
    if (!std::isfinite(maximum)) return std::numeric_limits<double>::infinity();
    if (maximum == 0.0) return 0.0;
    return maximum * std::sqrt((v.x / maximum) * (v.x / maximum) + (v.y / maximum) * (v.y / maximum) + (v.z / maximum) * (v.z / maximum));
}

Validation validate_candidate(const Prepared& prepared, const std::vector<double>& lambda, const std::vector<Body>& candidate, Result& result) {
    const auto candidates = body_map(Input{candidate, {}});
    for (const auto& before : prepared.input.bodies) {
        const auto& after = candidates.at(before.id);
        if (before.kind != BodyKind::Dynamic || !before.active) {
            if (!(after.velocity == before.velocity)) return Validation::Invalid;
        }
        if (!finite_vec(after.velocity)) return Validation::Unsupported;
    }
    std::vector<double> wplus;
    for (const auto& row : prepared.rows) {
        const auto& a = candidates.at(row.contact.a); const auto& b = candidates.at(row.contact.b);
        Vec3 relative{}; double value = 0.0;
        if (!finite_vec_add(effective_velocity(b), neg(effective_velocity(a)), relative) || !finite_dot(row.contact.normal, relative, value)) return Validation::Unsupported;
        wplus.push_back(value);
    }
    for (std::size_t i = 0; i < lambda.size(); ++i) {
        if (!std::isfinite(lambda[i])) { result.detail = "nonfinite impulse"; return Validation::Unsupported; }
        const auto& exact_row = prepared.rows[i];
        const auto& exact_a = candidates.at(exact_row.contact.a);
        const auto& exact_b = candidates.at(exact_row.contact.b);
        const auto exact_wplus = exact_dot_difference(exact_row.contact.normal,
                                                      effective_velocity(exact_b),
                                                      effective_velocity(exact_a));
        const auto exact_lambda = exact_binary(lambda[i]);
        if (!exact_wplus.valid() || !exact_lambda.valid()) { result.detail = "exact output certification capacity exceeded"; return Validation::Unsupported; }
        if (exact_lambda < 0) { result.detail = "exact negative impulse"; return Validation::Invalid; }
        const auto exact_scale_delta = exact_dynamic_delta_scale(exact_row, prepared.bodies, candidates);
        const auto exact_scale = exact_max(exact_abs(prepared.exact_wminus[i]), exact_scale_delta);
        if (!exact_scale.valid()) { result.detail = "exact interaction scale exceeded capacity"; return Validation::Unsupported; }
        const double scale = std::max({std::abs(prepared.wminus[i]), std::abs(wplus[i]), std::numeric_limits<double>::denorm_min()});
        if (lambda[i] < -kRelativeGuard * std::max(std::abs(lambda[i]), std::numeric_limits<double>::denorm_min())) { result.detail = "negative impulse"; return Validation::Invalid; }
        // Exact stored-input/output arithmetic is decisive for every eligible
        // contact, including zero-impulse contacts.  The interaction scale is
        // local to this row and cannot be hidden by a larger island response.
        if (exact_wplus < 0 || exact_lambda != 0) {
            const auto exact_contact_certification = fraction_within_tolerance(
                fraction_from_dyadic(exact_wplus), fraction_from_dyadic(exact_scale));
            if (!fraction_within(exact_contact_certification)) { result.detail = exact_wplus < 0 ? "exact primal infeasibility" : "exact complementarity failure"; return Validation::Unsupported; }
        }
        if (wplus[i] < -kRelativeGuard * scale) { result.detail = "negative contact velocity"; return Validation::Unsupported; }
        double product = 0.0;
        if (!finite_mul(lambda[i], wplus[i], product)) { result.detail = "nonfinite complementarity"; return Validation::Unsupported; }
        result.maximum_feasibility_residual = std::max(result.maximum_feasibility_residual, std::max(0.0, -wplus[i]));
        result.maximum_complementarity_residual = std::max(result.maximum_complementarity_residual, std::abs(product));
    }
    std::map<std::uint64_t, Vec3> expected_impulse;
    for (const auto& body : prepared.input.bodies) if (body.kind == BodyKind::Dynamic && body.active) expected_impulse[body.id] = {};
    for (std::size_t r = 0; r < prepared.rows.size(); ++r) {
        for (const auto& [id, coefficient] : prepared.rows[r].coefficients) {
            Vec3 part{};
            if (!finite_vec_scale(coefficient, lambda[r], part) || !finite_vec_add(expected_impulse[id], part, expected_impulse[id])) { result.detail = "nonfinite expected impulse"; return Validation::Unsupported; }
        }
    }
    std::map<std::uint64_t, std::array<cpp_rational, 3>> exact_expected_impulse;
    for (const auto& body : prepared.input.bodies)
        if (body.kind == BodyKind::Dynamic && body.active) exact_expected_impulse.emplace(body.id, std::array<cpp_rational, 3>{cpp_rational(0), cpp_rational(0), cpp_rational(0)});
    for (std::size_t r = 0; r < prepared.rows.size(); ++r) {
        const auto exact_lambda = exact_binary(lambda[r]);
        if (!exact_lambda.valid()) { result.detail = "exact momentum impulse conversion failed"; return Validation::Unsupported; }
        for (const auto& [id, coefficient] : prepared.rows[r].coefficients) {
            const auto x = exact_lambda * exact_binary(coefficient.x), y = exact_lambda * exact_binary(coefficient.y), z = exact_lambda * exact_binary(coefficient.z);
            if (!x.valid() || !y.valid() || !z.valid()) { result.detail = "exact momentum transfer capacity exceeded"; return Validation::Unsupported; }
            exact_expected_impulse[id][0] += x; exact_expected_impulse[id][1] += y; exact_expected_impulse[id][2] += z;
            if (!exact_expected_impulse[id][0].valid() || !exact_expected_impulse[id][1].valid() || !exact_expected_impulse[id][2].valid()) { result.detail = "exact momentum accumulation failed"; return Validation::Unsupported; }
        }
    }
    for (const auto& before : prepared.input.bodies) {
        if (before.kind != BodyKind::Dynamic || !before.active) continue;
        const auto& after = candidates.at(before.id);
        Vec3 actual{};
        if (!finite_vec_scale(after.velocity - before.velocity, before.mass, actual)) { result.detail = "nonfinite actual impulse"; return Validation::Unsupported; }
        const double error = vector_norm(actual - expected_impulse[before.id]);
        const double scale = std::max({vector_norm(actual), vector_norm(expected_impulse[before.id]), std::numeric_limits<double>::denorm_min()});
        result.maximum_momentum_residual = std::max(result.maximum_momentum_residual, error);
        if (error > 4096.0 * kEpsilon * scale) { result.detail = "momentum transfer mismatch"; return Validation::Unsupported; }
        const auto exact_mass = exact_binary(before.mass);
        const auto delta = exact_velocity_difference(after, before);
        const std::array<cpp_rational, 3> exact_actual{
            exact_mass * delta[0], exact_mass * delta[1], exact_mass * delta[2]};
        if (!exact_mass.valid() || !exact_actual[0].valid() || !exact_actual[1].valid() || !exact_actual[2].valid()) { result.detail = "exact actual momentum conversion failed"; return Validation::Unsupported; }
        for (std::size_t component = 0; component < 3; ++component) {
            const auto residual = exact_actual[component] - exact_expected_impulse[before.id][component];
            const auto component_scale = exact_max(exact_abs(exact_actual[component]), exact_abs(exact_expected_impulse[before.id][component]));
            if (!residual.valid() || !component_scale.valid() || !exact_within_tolerance(residual, component_scale)) { result.detail = "exact component momentum mismatch"; return Validation::Unsupported; }
        }
    }
    auto exact_diff = [](double after, double before) { return exact_binary(after) - exact_binary(before); };
    auto exact_sum = [](double after, double before) { return exact_binary(after) + exact_binary(before); };
    exact_fraction delta_energy_exact, primal_energy_exact, q_energy_exact, work_exact, wlambda_exact, complementarity_exact;
    exact_fraction p_exact, r_exact;
    for (const auto& before : prepared.input.bodies) {
        if (before.kind != BodyKind::Dynamic || !before.active) continue;
        const auto& after = candidates.at(before.id);
        const auto dx = exact_diff(after.velocity.x, before.velocity.x), dy = exact_diff(after.velocity.y, before.velocity.y), dz = exact_diff(after.velocity.z, before.velocity.z);
        const auto sx = exact_sum(after.velocity.x, before.velocity.x), sy = exact_sum(after.velocity.y, before.velocity.y), sz = exact_sum(after.velocity.z, before.velocity.z);
        const auto delta_dot_sum = dx * sx + dy * sy + dz * sz;
        const auto delta_norm = dx * dx + dy * dy + dz * dz;
        const auto mass = exact_binary(before.mass);
        if (!delta_dot_sum.valid() || !delta_norm.valid() || !mass.valid()) { result.detail = "exact energy input conversion failed"; return Validation::Unsupported; }
        auto delta_term = make_exact(mass.value.magnitude, mass.value.negative, mass.exponent - 1) * delta_dot_sum;
        auto p_term = make_exact(mass.value.magnitude, mass.value.negative, mass.exponent - 1) * delta_norm;
        auto q_numerator = exact_expected_impulse[before.id][0] * exact_expected_impulse[before.id][0] +
                           exact_expected_impulse[before.id][1] * exact_expected_impulse[before.id][1] +
                           exact_expected_impulse[before.id][2] * exact_expected_impulse[before.id][2];
        if (!delta_term.valid() || !p_term.valid() || !q_numerator.valid()) { result.detail = "exact energy arithmetic capacity exceeded"; return Validation::Unsupported; }
        delta_energy_exact = fraction_add(delta_energy_exact, fraction_from_dyadic(delta_term));
        p_exact = fraction_add(p_exact, fraction_from_dyadic(p_term));
        auto q_term = fraction_scale_pow2(fraction_from_mass(q_numerator, before.mass), -1);
        auto actual_exact = std::array<cpp_rational, 3>{mass * dx, mass * dy, mass * dz};
        auto residual_norm = (actual_exact[0] - exact_expected_impulse[before.id][0]) * (actual_exact[0] - exact_expected_impulse[before.id][0]) +
                             (actual_exact[1] - exact_expected_impulse[before.id][1]) * (actual_exact[1] - exact_expected_impulse[before.id][1]) +
                             (actual_exact[2] - exact_expected_impulse[before.id][2]) * (actual_exact[2] - exact_expected_impulse[before.id][2]);
        auto r_term = fraction_scale_pow2(fraction_from_mass(residual_norm, before.mass), -1);
        q_energy_exact = fraction_add(q_energy_exact, q_term);
        r_exact = fraction_add(r_exact, r_term);
        if (!delta_energy_exact.valid() || !p_exact.valid() || !q_energy_exact.valid() || !r_exact.valid()) { result.detail = "exact energy fraction capacity exceeded"; return Validation::Unsupported; }
    }
    for (std::size_t i = 0; i < lambda.size(); ++i) {
        const auto exact_lambda = exact_binary(lambda[i]);
        const auto& row = prepared.rows[i];
        const auto& a = prepared.bodies.at(row.contact.a); const auto& b = prepared.bodies.at(row.contact.b);
        const Vec3 va = a.kind == BodyKind::Kinematic ? a.velocity : Vec3{};
        const Vec3 vb = b.kind == BodyKind::Kinematic ? b.velocity : Vec3{};
        const auto exact_boundary = exact_dot_difference(row.contact.normal, vb, va);
        const auto exact_wplus = exact_dot_difference(row.contact.normal, effective_velocity(candidates.at(row.contact.b)), effective_velocity(candidates.at(row.contact.a)));
        if (!exact_lambda.valid() || !exact_boundary.valid() || !exact_wplus.valid()) { result.detail = "exact runtime work conversion failed"; return Validation::Unsupported; }
        work_exact = fraction_sub(work_exact, fraction_from_dyadic(exact_lambda * exact_boundary));
        wlambda_exact = fraction_add(wlambda_exact, fraction_from_dyadic(exact_lambda * prepared.exact_wminus[i]));
        complementarity_exact = fraction_add(complementarity_exact, fraction_from_dyadic(exact_lambda * exact_wplus));
        if (!work_exact.valid() || !wlambda_exact.valid() || !complementarity_exact.valid()) { result.detail = "exact runtime work capacity exceeded"; return Validation::Unsupported; }
    }
    const auto expected_energy_exact = fraction_sub(work_exact, q_energy_exact);
    const auto energy_scale_exact = fraction_max(fraction_abs(delta_energy_exact), fraction_abs(expected_energy_exact));
    const auto energy_certification = fraction_within_tolerance(fraction_sub(delta_energy_exact, expected_energy_exact), energy_scale_exact);
    if (!expected_energy_exact.valid() || !fraction_within(energy_certification)) { result.detail = "exact runtime energy certification failed"; return Validation::Unsupported; }
    const auto dual_exact = fraction_negate(fraction_add(q_energy_exact, wlambda_exact));
    const auto left_exact = fraction_sub(p_exact, dual_exact);
    const auto right_exact = fraction_add(r_exact, complementarity_exact);
    const auto primal_dual_scale_exact = fraction_max(fraction_abs(left_exact), fraction_abs(right_exact));
    const auto primal_dual_certification = fraction_within_tolerance(fraction_sub(left_exact, right_exact), primal_dual_scale_exact);
    if (!left_exact.valid() || !right_exact.valid() || !fraction_within(primal_dual_certification)) { result.detail = "exact runtime primal-dual certification failed"; return Validation::Unsupported; }
    double delta_energy = 0.0;
    for (const auto& before : prepared.input.bodies) {
        if (before.kind != BodyKind::Dynamic || !before.active) continue;
        const auto& after = candidates.at(before.id);
        double term = 0.0;
        if (!finite_dot(after.velocity - before.velocity, after.velocity + before.velocity, term)) { result.detail = "nonfinite actual energy"; return Validation::Unsupported; }
        double half_term = 0.5 * term;
        if (!std::isfinite(half_term) || !finite_mul(before.mass, half_term, term) || !finite_add(delta_energy, term, delta_energy)) { result.detail = "nonfinite actual energy"; return Validation::Unsupported; }
    }
    double expected_energy = 0.0;
    for (std::size_t i = 0; i < lambda.size(); ++i) {
        double contact_delta = wplus[i] - prepared.wminus[i], term = 0.0;
        double half_contact_delta = 0.5 * contact_delta;
        if (!std::isfinite(half_contact_delta) || !finite_mul(lambda[i], half_contact_delta, term) || !finite_add(expected_energy, -term, expected_energy) ||
            !finite_mul(lambda[i], prepared.rows[i].boundary, term) || !finite_add(expected_energy, -term, expected_energy)) { result.detail = "nonfinite expected energy"; return Validation::Unsupported; }
    }
    const double energy_error = std::abs(delta_energy - expected_energy);
    const double energy_scale = std::max({std::abs(delta_energy), std::abs(expected_energy), std::numeric_limits<double>::denorm_min()});
    result.maximum_energy_residual = energy_error;
    if (!std::isfinite(energy_error) || energy_error > 16384.0 * kEpsilon * energy_scale) { result.detail = "energy relationship mismatch d=" + std::to_string(delta_energy) + " e=" + std::to_string(expected_energy) + " err=" + std::to_string(energy_error); for (const auto& b : candidate) result.detail += " v" + std::to_string(b.id) + "=" + std::to_string(b.velocity.x); return Validation::Unsupported; }
    bool has_kinematic = false;
    for (const auto& body : prepared.input.bodies) has_kinematic = has_kinematic || (body.kind == BodyKind::Kinematic && body.active);
    if (!has_kinematic && delta_energy > 16384.0 * kEpsilon * std::max(std::abs(expected_energy), std::numeric_limits<double>::denorm_min())) { result.detail = "energy increased"; return Validation::Unsupported; }
    result.validated_contacts = static_cast<std::uint32_t>(prepared.rows.size());
    return Validation::Accepted;
}

Result invalid_result(Status status, std::string detail, const Prepared* prepared = nullptr) {
    Result result; result.status = status; result.detail = std::move(detail);
    if (prepared) result.island_count = prepared->island_count;
    return result;
}

bool all_nonapproaching(const Prepared& prepared) {
    for (std::size_t i = 0; i < prepared.rows.size(); ++i)
        if (!prepared.rows[i].coefficients.empty() && prepared.exact_wminus_sign[i] < 0) return false;
    return true;
}

bool candidate_feasible(const Prepared& prepared, const std::vector<double>& lambda) {
    const auto w = scaled_contact_velocity(prepared, lambda);
    double scale = 1.0;
    for (double value : w) scale = std::max(scale, std::abs(value));
    const double tolerance = kRelativeGuard * scale;
    for (double value : lambda) if (!std::isfinite(value) || value < -tolerance) return false;
    for (double value : w) if (!std::isfinite(value) || value < -tolerance) return false;
    return true;
}

bool exact_farkas_certificate(const Prepared& prepared, const std::vector<double>& y) {
    std::map<std::uint64_t, std::array<cpp_rational, 3>> totals;
    for (const auto& body : prepared.input.bodies)
        if (body.kind == BodyKind::Dynamic && body.active) totals.emplace(body.id, std::array<cpp_rational, 3>{cpp_rational(0), cpp_rational(0), cpp_rational(0)});
    cpp_rational boundary_sum = 0;
    for (std::size_t r = 0; r < prepared.rows.size(); ++r) {
        const cpp_rational weight = exact_binary(y[r]);
        if (!weight.valid() || weight < 0) return false;
        for (const auto& [id, coefficient] : prepared.rows[r].coefficients) {
            const auto x = weight * exact_binary(coefficient.x), yv = weight * exact_binary(coefficient.y), z = weight * exact_binary(coefficient.z);
            if (!x.valid() || !yv.valid() || !z.valid()) return false;
            totals[id][0] += x; totals[id][1] += yv; totals[id][2] += z;
            if (!totals[id][0].valid() || !totals[id][1].valid() || !totals[id][2].valid()) return false;
        }
        const auto& a = prepared.bodies.at(prepared.rows[r].contact.a);
        const auto& b = prepared.bodies.at(prepared.rows[r].contact.b);
        const Vec3 va = a.kind == BodyKind::Kinematic ? a.velocity : Vec3{};
        const Vec3 vb = b.kind == BodyKind::Kinematic ? b.velocity : Vec3{};
        const auto term = weight * exact_dot_difference(prepared.rows[r].contact.normal, vb, va);
        if (!term.valid()) return false;
        boundary_sum += term;
        if (!boundary_sum.valid()) return false;
    }
    for (const auto& [id, total] : totals) if (total[0] != 0 || total[1] != 0 || total[2] != 0) return false;
    return boundary_sum.valid() && boundary_sum < 0;
}

bool exact_two_row_positive_definite(const Prepared& prepared) {
    if (prepared.rows.size() != 2) return false;
    if (prepared.rows[0].coefficients.size() != 1 || prepared.rows[1].coefficients.size() != 1) return false;
    const auto first = prepared.rows[0].coefficients.begin();
    const auto second = prepared.rows[1].coefficients.begin();
    if (first->first != second->first) return false;
    const cpp_rational n0 = exact_dot_vec(prepared.rows[0].contact.normal, prepared.rows[0].contact.normal);
    const cpp_rational n1 = exact_dot_vec(prepared.rows[1].contact.normal, prepared.rows[1].contact.normal);
    const cpp_rational cross = exact_dot_vec(prepared.rows[0].contact.normal, prepared.rows[1].contact.normal);
    const auto determinant = n0 * n1 - cross * cross;
    return determinant.valid() && determinant > 0;
}

bool farkas_certificate(const Prepared& prepared) {
    const std::size_t n = prepared.rows.size();
    if (n == 0 || n > 8) return false;
    // Search bounded null-space certificates y >= 0 for A^T y = 0 and y^T w < 0.
    // The row-scaled system is equivalent to the physical system because every
    // row scale is strictly positive.
    for (std::size_t anchor = 0; anchor < n; ++anchor) {
        std::vector<std::size_t> unknowns;
        for (std::size_t i = 0; i < n; ++i) if (i != anchor) unknowns.push_back(i);
        std::vector<std::size_t> equations;
        for (std::size_t omitted = 0; omitted < n; ++omitted) {
            equations.clear();
            for (std::size_t e = 0; e < n; ++e) if (e != omitted) equations.push_back(e);
            std::vector<std::vector<double>> matrix(unknowns.size(), std::vector<double>(unknowns.size(), 0.0));
            std::vector<double> rhs(unknowns.size(), 0.0), solution;
            for (std::size_t r = 0; r < unknowns.size(); ++r) {
                for (std::size_t c = 0; c < unknowns.size(); ++c) matrix[r][c] = prepared.matrix[equations[r]][unknowns[c]];
                rhs[r] = -prepared.matrix[equations[r]][anchor];
            }
            bool singular = false, inconsistent = false;
            if (!solve_scaled_linear(matrix, rhs, solution, singular, inconsistent)) continue;
            std::vector<double> y(n, 0.0); y[anchor] = 1.0;
            for (std::size_t i = 0; i < unknowns.size(); ++i) y[unknowns[i]] = solution[i];
            bool valid = true; double certificate = 0.0;
            for (std::size_t e = 0; e < n; ++e) {
                double residual = 0.0;
                for (std::size_t i = 0; i < n; ++i) residual += prepared.matrix[e][i] * y[i];
                const double scale = std::max(1.0, std::abs(residual));
                if (!std::isfinite(residual) || std::abs(residual) > 4096.0 * kEpsilon * scale || y[e] < -4096.0 * kEpsilon) valid = false;
                certificate += y[e] * prepared.wminus_scaled[e];
            }
            if (valid && std::isfinite(certificate) && certificate < 0.0 && !exact_two_row_positive_definite(prepared) && exact_farkas_certificate(prepared, y)) return true;
        }
    }
    return false;
}

} // namespace

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double norm(Vec3 a) { return vector_norm(a); }

const char* status_name(Status status) {
    switch (status) {
        case Status::SupportedSolution: return "SupportedSolution";
        case Status::NoResponseRequired: return "NoResponseRequired";
        case Status::InvalidInput: return "InvalidInput";
        case Status::UnsupportedNumericalRange: return "UnsupportedNumericalRange";
        case Status::SingularOrRedundantUnsupported: return "SingularOrRedundantUnsupported";
        case Status::InfeasibleConstraints: return "InfeasibleConstraints";
        case Status::WorkloadLimitExceeded: return "WorkloadLimitExceeded";
        case Status::NonConverged: return "NonConverged";
    }
    return "Unknown";
}

bool valid_input(const Input& input, std::string& reason) {
    if (input.bodies.empty() || input.bodies.size() > kMaxBodies) { reason = "body workload limit"; return false; }
    if (input.contacts.size() > kMaxContacts) { reason = "contact workload limit"; return false; }
    std::set<std::uint64_t> ids;
    for (const auto& body : input.bodies) {
        if (static_cast<unsigned>(body.kind) > static_cast<unsigned>(BodyKind::Kinematic)) { reason = "unknown body kind"; return false; }
        if (!ids.insert(body.id).second) { reason = "duplicate generation-aware body identity"; return false; }
        if (!finite_vec(body.velocity) || !std::isfinite(body.mass)) { reason = "nonfinite body field"; return false; }
        if (body.kind == BodyKind::Dynamic && !(body.mass > 0.0)) { reason = "dynamic mass must be positive"; return false; }
        if ((body.kind == BodyKind::Static || body.kind == BodyKind::Kinematic) && body.mass < 0.0) { reason = "boundary mass invalid"; return false; }
    }
    const auto bodies = body_map(input);
    for (const auto& contact : input.contacts) {
        if (contact.a == contact.b || bodies.find(contact.a) == bodies.end() || bodies.find(contact.b) == bodies.end()) { reason = "invalid or self contact identity"; return false; }
        if (!finite_vec(contact.normal)) { reason = "nonfinite contact normal"; return false; }
        const double length = norm(contact.normal);
        if (!std::isfinite(length) || !(length > 0.0) || std::abs(length - 1.0) > 1e-6) { reason = "normal violates near-unit policy"; return false; }
    }
    return true;
}

Input canonical_input(const Input& input) { return normalize_contacts(input); }

bool approximately_equal(const Vec3& a, const Vec3& b, double tolerance) { return norm(a - b) <= tolerance; }

Result solve_direct_global(const Input& source) {
    Prepared prepared; std::string reason;
    if (!prepare(source, prepared, reason)) {
        if (reason.find("workload") != std::string::npos) return invalid_result(Status::WorkloadLimitExceeded, reason);
        if (reason.find("normal") != std::string::npos || reason.find("nonfinite") != std::string::npos) return invalid_result(Status::UnsupportedNumericalRange, reason);
        return invalid_result(Status::InvalidInput, reason);
    }
    if (prepared.rows.empty() || all_nonapproaching(prepared)) {
        Result result; result.status = Status::NoResponseRequired; result.bodies = prepared.input.bodies; result.island_count = prepared.island_count; return result;
    }
    if (prepared.numerical_issue) return invalid_result(Status::UnsupportedNumericalRange, "checked arithmetic could not represent a mandatory matrix value", &prepared);
    bool saw_singular = false, saw_unsupported = false; std::string validation_detail;
    const std::size_t count = prepared.rows.size();
    for (std::size_t mask = 1; mask < (std::size_t{1} << count); ++mask) {
        std::vector<std::size_t> active;
        for (std::size_t i = 0; i < count; ++i) if ((mask >> i) & 1U) active.push_back(i);
        std::vector<std::vector<double>> sub(active.size(), std::vector<double>(active.size(), 0.0));
        std::vector<double> rhs(active.size(), 0.0), local;
        for (std::size_t r = 0; r < active.size(); ++r) {
            rhs[r] = -prepared.wminus_scaled[active[r]];
            for (std::size_t c = 0; c < active.size(); ++c) sub[r][c] = prepared.matrix[active[r]][active[c]];
        }
        bool singular = false, inconsistent = false;
        if (!solve_scaled_linear(sub, rhs, local, singular, inconsistent)) {
            if (singular && !inconsistent) saw_singular = true;
            else if (!inconsistent) saw_unsupported = true;
            continue;
        }
        std::vector<double> lambda(count, 0.0);
        for (std::size_t i = 0; i < active.size(); ++i) lambda[active[i]] = local[i];
        if (!candidate_feasible(prepared, lambda)) continue;
        std::vector<Body> bodies;
        if (!reconstruct(prepared, lambda, bodies)) { saw_unsupported = true; continue; }
        Result result; result.status = Status::SupportedSolution; result.bodies = std::move(bodies); result.impulses = lambda;
        result.active_sets_examined = static_cast<std::uint32_t>(mask + 1); result.island_count = prepared.island_count;
        const auto validation = validate_candidate(prepared, lambda, result.bodies, result);
        if (validation == Validation::Accepted) return result;
        if (validation == Validation::Unsupported) { saw_unsupported = true; validation_detail = result.detail; for (double value : lambda) validation_detail += " J=" + std::to_string(value); }
    }
    if (saw_unsupported) return invalid_result(Status::UnsupportedNumericalRange, validation_detail.empty() ? "candidate failed checked physical output validation" : validation_detail, &prepared);
    if (farkas_certificate(prepared)) return invalid_result(Status::InfeasibleConstraints, "Farkas certificate y>=0, A^T y=0, y^T wminus<0", &prepared);
    if (saw_singular) return invalid_result(Status::SingularOrRedundantUnsupported, "rank uncertainty or redundant active constraints", &prepared);
    return invalid_result(Status::UnsupportedNumericalRange, "no certified active-set candidate", &prepared);
}

Result solve_projected_global(const Input& source, std::uint32_t max_sweeps) {
    Prepared prepared; std::string reason;
    if (!prepare(source, prepared, reason)) {
        if (reason.find("workload") != std::string::npos) return invalid_result(Status::WorkloadLimitExceeded, reason);
        if (reason.find("normal") != std::string::npos || reason.find("nonfinite") != std::string::npos) return invalid_result(Status::UnsupportedNumericalRange, reason);
        return invalid_result(Status::InvalidInput, reason);
    }
    if (prepared.rows.empty() || all_nonapproaching(prepared)) {
        Result result; result.status = Status::NoResponseRequired; result.bodies = prepared.input.bodies; result.island_count = prepared.island_count; return result;
    }
    if (prepared.numerical_issue) return invalid_result(Status::UnsupportedNumericalRange, "checked arithmetic could not represent a mandatory matrix value", &prepared);
    if (farkas_certificate(prepared)) return invalid_result(Status::InfeasibleConstraints, "Farkas certificate y>=0, A^T y=0, y^T wminus<0", &prepared);
    if (max_sweeps == 0) return invalid_result(Status::NonConverged, "projected sweep limit reached", &prepared);
    std::vector<double> lambda(prepared.rows.size(), 0.0);
    for (std::uint32_t sweep = 1; sweep <= max_sweeps; ++sweep) {
        for (std::size_t i = 0; i < lambda.size(); ++i) {
            const double diagonal = prepared.matrix[i][i];
            if (!(diagonal > 0.0) || !std::isfinite(diagonal)) return invalid_result(Status::UnsupportedNumericalRange, "non-positive scaled diagonal", &prepared);
            double residual = prepared.wminus_scaled[i];
            for (std::size_t j = 0; j < lambda.size(); ++j) residual += prepared.matrix[i][j] * lambda[j];
            const double next = lambda[i] - residual / diagonal;
            if (!std::isfinite(next)) return invalid_result(Status::UnsupportedNumericalRange, "nonfinite projected impulse", &prepared);
            lambda[i] = std::max(0.0, next);
        }
        if (!candidate_feasible(prepared, lambda)) continue;
        std::vector<Body> bodies;
        if (!reconstruct(prepared, lambda, bodies)) return invalid_result(Status::UnsupportedNumericalRange, "nonfinite projected output", &prepared);
        Result result; result.status = Status::SupportedSolution; result.bodies = std::move(bodies); result.impulses = lambda;
        result.projected_sweeps = sweep; result.island_count = prepared.island_count;
        const auto validation = validate_candidate(prepared, lambda, result.bodies, result);
        if (validation == Validation::Accepted) return result;
        if (validation == Validation::Invalid) return invalid_result(Status::InvalidInput, "projected candidate violated immutable input contract", &prepared);
        return invalid_result(Status::UnsupportedNumericalRange, "projected candidate failed physical output validation", &prepared);
    }
    return invalid_result(Status::NonConverged, "projected sweep limit reached", &prepared);
}

namespace {
struct IslandInput { Input input; std::vector<std::size_t> contact_indices; };

std::vector<IslandInput> partition_islands(const Input& source) {
    const Input canonical = normalize_contacts(source);
    std::map<std::uint64_t, std::uint64_t> parent;
    std::map<std::uint64_t, Body> body_by_id;
    for (const auto& body : canonical.bodies) {
        body_by_id.emplace(body.id, body);
        if (body.kind == BodyKind::Dynamic && body.active) parent.emplace(body.id, body.id);
    }
    auto find = [&](auto&& self, std::uint64_t id) -> std::uint64_t {
        auto& p = parent[id]; if (p == id) return id; p = self(self, p); return p;
    };
    auto unite = [&](std::uint64_t a, std::uint64_t b) {
        if (!parent.count(a) || !parent.count(b)) return;
        const auto ra = find(find, a), rb = find(find, b); if (ra != rb) parent[ra] = rb;
    };
    for (const auto& contact : canonical.contacts) {
        const auto& a = body_by_id.at(contact.a); const auto& b = body_by_id.at(contact.b);
        if (a.kind == BodyKind::Dynamic && a.active && b.kind == BodyKind::Dynamic && b.active) unite(a.id, b.id);
    }
    std::map<std::uint64_t, std::vector<std::size_t>> groups;
    for (const auto& [id, unused] : parent) groups[find(find, id)];
    for (std::size_t index = 0; index < canonical.contacts.size(); ++index) {
        const auto& contact = canonical.contacts[index];
        const auto& a = body_by_id.at(contact.a); const auto& b = body_by_id.at(contact.b);
        // Local solver rows and published impulse slots must have a one-to-one
        // identity.  Ineligible contacts are intentionally omitted from the
        // island input rather than allowed to consume a local response slot.
        if (!a.active || !b.active) continue;
        std::uint64_t dynamic_id = 0;
        if (a.kind == BodyKind::Dynamic && a.active) dynamic_id = a.id;
        if (b.kind == BodyKind::Dynamic && b.active) dynamic_id = dynamic_id ? dynamic_id : b.id;
        if (dynamic_id) groups[find(find, dynamic_id)].push_back(index);
    }
    std::vector<IslandInput> result;
    for (const auto& [root, indices] : groups) {
        if (indices.empty()) continue;
        IslandInput island;
        std::set<std::uint64_t> ids;
        for (const auto& [id, unused] : parent) if (find(find, id) == root) ids.insert(id);
        for (const auto index : indices) { ids.insert(canonical.contacts[index].a); ids.insert(canonical.contacts[index].b); island.contact_indices.push_back(index); }
        for (const auto& body : canonical.bodies) if (ids.count(body.id)) island.input.bodies.push_back(body);
        for (const auto index : indices) island.input.contacts.push_back(canonical.contacts[index]);
        result.push_back(std::move(island));
    }
    return result;
}

bool validate_assembled_response(const Input& source, const Input& canonical, const Result& result, std::string& reason) {
    if (result.impulses.size() != canonical.contacts.size()) { reason = "published impulse vector is not canonical-contact sized"; return false; }
    const auto before = body_map(canonical);
    const auto after = body_map(Input{result.bodies, {}});
    if (before.size() != after.size()) { reason = "published body identity set changed"; return false; }
    for (const auto& body : canonical.bodies) {
        const auto found = after.find(body.id);
        if (found == after.end()) { reason = "published body identity missing"; return false; }
        if (body.kind != BodyKind::Dynamic || !body.active) {
            if (!(found->second.velocity == body.velocity)) { reason = "non-dynamic or inactive velocity changed"; return false; }
        }
    }

    // Re-run the same exact stored-input/output certification independently for
    // every responding island.  A global compact validation can let a large
    // unrelated island hide a residual in a smaller island.
    const auto islands = partition_islands(canonical);
    for (std::size_t i = 0; i < canonical.contacts.size(); ++i) {
        const auto& contact = canonical.contacts[i];
        const auto& a = before.at(contact.a); const auto& b = before.at(contact.b);
        const double impulse = result.impulses[i];
        if (!std::isfinite(impulse) || impulse < 0.0) { reason = "published impulse is invalid"; return false; }
        const bool eligible = a.active && b.active &&
            ((a.kind == BodyKind::Dynamic && a.active) || (b.kind == BodyKind::Dynamic && b.active));
        if (!eligible) {
            if (impulse != 0.0) { reason = "ineligible contact published a nonzero impulse"; return false; }
        }
    }
    for (const auto& island : islands) {
        std::vector<double> local_impulses;
        local_impulses.reserve(island.contact_indices.size());
        for (const auto index : island.contact_indices) {
            if (index >= result.impulses.size()) { reason = "assembled island contact ownership out of range"; return false; }
            local_impulses.push_back(result.impulses[index]);
        }
        std::set<std::uint64_t> ids;
        for (const auto& body : island.input.bodies) ids.insert(body.id);
        std::vector<Body> local_bodies;
        for (const auto& body : result.bodies) if (ids.count(body.id)) local_bodies.push_back(body);
        Prepared prepared;
        if (!prepare(island.input, prepared, reason)) return false;
        Result certified = result;
        if (validate_candidate(prepared, local_impulses, local_bodies, certified) != Validation::Accepted) {
            reason = certified.detail.empty() ? "assembled per-island exact certification failed" : certified.detail;
            return false;
        }
    }
    (void)source;
    return true;
}

Result solve_partitioned(const Input& source, bool projected, std::uint32_t max_sweeps) {
    std::string reason;
    if (!valid_input(source, reason)) return projected ? solve_projected_global(source, max_sweeps) : solve_direct_global(source);
    const auto islands = partition_islands(source);
    const Input canonical = normalize_contacts(source);
    if (islands.empty()) {
        Result none; none.status = Status::NoResponseRequired; none.bodies = canonical.bodies; none.impulses.assign(canonical.contacts.size(), 0.0); return none;
    }
    Result merged; merged.status = Status::SupportedSolution; merged.bodies = canonical.bodies; merged.impulses.assign(canonical.contacts.size(), 0.0); merged.island_count = static_cast<std::uint32_t>(islands.size());
    bool any_response = false;
    for (const auto& island : islands) {
        const Result local = projected ? solve_projected_global(island.input, max_sweeps) : solve_direct_global(island.input);
        merged.active_sets_examined += local.active_sets_examined; merged.projected_sweeps = std::max(merged.projected_sweeps, local.projected_sweeps);
        merged.validated_contacts += local.validated_contacts;
        merged.maximum_feasibility_residual = std::max(merged.maximum_feasibility_residual, local.maximum_feasibility_residual);
        merged.maximum_complementarity_residual = std::max(merged.maximum_complementarity_residual, local.maximum_complementarity_residual);
        merged.maximum_momentum_residual = std::max(merged.maximum_momentum_residual, local.maximum_momentum_residual);
        merged.maximum_energy_residual = std::max(merged.maximum_energy_residual, local.maximum_energy_residual);
        if (local.status == Status::NoResponseRequired) continue;
        if (local.status != Status::SupportedSolution) return invalid_result(local.status, "island certification failed: " + local.detail);
        any_response = true;
        for (std::size_t j = 0; j < island.contact_indices.size() && j < local.impulses.size(); ++j) merged.impulses[island.contact_indices[j]] = local.impulses[j];
        for (const auto& body : local.bodies) for (auto& destination : merged.bodies) if (destination.id == body.id && destination.kind == BodyKind::Dynamic) destination.velocity = body.velocity;
    }
    if (!any_response) merged.status = Status::NoResponseRequired;
    if (merged.status == Status::SupportedSolution) {
        std::string assembly_reason;
        if (!validate_assembled_response(source, canonical, merged, assembly_reason)) return invalid_result(Status::UnsupportedNumericalRange, "assembled response rejected: " + assembly_reason);
    }
    return merged;
}
}

bool validate_assembled_response_shared(const Input& source, const Result& result, std::string& reason) {
    const Input canonical = canonical_input(source);
    if (result.status != Status::SupportedSolution && result.status != Status::NoResponseRequired) {
        reason = "shared validator received non-publication status";
        return false;
    }
    if (result.status == Status::NoResponseRequired) {
        if (result.bodies.size() != canonical.bodies.size() || result.impulses.size() != canonical.contacts.size()) {
            reason = "no-response publication cardinality mismatch";
            return false;
        }
        std::map<std::uint64_t, const Body*> published;
        for (const auto& body : result.bodies) {
            if (!published.emplace(body.id, &body).second) { reason = "no-response duplicate body"; return false; }
        }
        for (const auto& body : canonical.bodies) {
            const auto it = published.find(body.id);
            if (it == published.end()) { reason = "no-response body missing"; return false; }
            const auto same_bits = [](double a, double b) { return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b); };
            const auto& after = *it->second;
            if (after.kind != body.kind || after.active != body.active || !same_bits(after.mass, body.mass) ||
                !same_bits(after.velocity.x, body.velocity.x) || !same_bits(after.velocity.y, body.velocity.y) ||
                !same_bits(after.velocity.z, body.velocity.z)) {
                reason = "no-response publication changed stored body";
                return false;
            }
        }
        Prepared prepared;
        if (!prepare(canonical, prepared, reason)) return false;
        for (const auto impulse : result.impulses) {
            if (impulse != 0.0 || !std::isfinite(impulse)) { reason = "no-response publication has nonzero impulse"; return false; }
        }
        for (const auto& wminus : prepared.exact_wminus) {
            if (wminus.sign() < 0) { reason = "no-response publication hides an approaching contact"; return false; }
        }
        return true;
    }
    const Input canonical_source = canonical;
    return validate_assembled_response(source, canonical_source, result, reason);
}

Result solve_direct(const Input& source) { return solve_partitioned(source, false, 0); }
Result solve_projected(const Input& source, std::uint32_t max_sweeps) { return solve_partitioned(source, true, max_sweeps); }

} // namespace genesis::frozen3b
