#include "frozen_checked_arithmetic.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace genesis::frozen3b::checked {
namespace {
Integer invalid() { Integer value; value.valid = false; return value; }
bool is_zero_value(const Integer& value) { return value.zero(); }
int compare_abs(const Integer& a, const Integer& b) {
    for (std::size_t i = Integer::kWords; i-- > 0;) if (a.limb[i] != b.limb[i]) return a.limb[i] < b.limb[i] ? -1 : 1;
    return 0;
}
Integer add_abs(const Integer& a, const Integer& b) {
    Integer out; std::uint64_t carry = 0;
    for (std::size_t i = 0; i < Integer::kWords; ++i) {
        const auto first = a.limb[i] + carry;
        const auto carry_first = first < a.limb[i] ? 1ULL : 0ULL;
        out.limb[i] = first + b.limb[i];
        carry = carry_first || out.limb[i] < first ? 1ULL : 0ULL;
    }
    if (carry) out.valid = false;
    return out;
}
Integer sub_abs(const Integer& a, const Integer& b) {
    if (compare_abs(a, b) < 0) return invalid();
    Integer out; std::uint64_t borrow = 0;
    for (std::size_t i = 0; i < Integer::kWords; ++i) {
        const auto sub = b.limb[i] + borrow;
        const auto overflow = sub < b.limb[i] ? 1ULL : 0ULL;
        out.limb[i] = a.limb[i] - sub;
        borrow = overflow || a.limb[i] < sub ? 1ULL : 0ULL;
    }
    return out;
}
Integer negate(Integer value) { if (!value.valid || is_zero_value(value)) return value; value.negative = !value.negative; return value; }
}

Integer Integer::parse_hex(const std::string& text) {
    if (text.empty()) return invalid();
    Integer out; std::size_t start = text[0] == '-' ? 1 : 0;
    if (start == text.size() || text.compare(start, 2, "0x") != 0) return invalid();
    out.negative = start == 1;
    for (std::size_t position = text.size(); position-- > start + 2;) {
        const char c = text[position]; unsigned nibble = 0;
        if (c >= '0' && c <= '9') nibble = static_cast<unsigned>(c - '0');
        else if (c >= 'a' && c <= 'f') nibble = static_cast<unsigned>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') nibble = static_cast<unsigned>(c - 'A' + 10);
        else return invalid();
        const std::size_t bit = (text.size() - 1 - position) * 4;
        if (bit >= kBits) { if (nibble) return invalid(); continue; }
        out.limb[bit / 64] |= static_cast<std::uint64_t>(nibble) << (bit % 64);
        if (bit % 64 > 60 && (nibble >> (64 - bit % 64))) return invalid();
    }
    return out;
}

Integer Integer::from_bit(std::size_t bit) {
    Integer out; if (bit >= kBits) return invalid(); out.limb[bit / 64] = std::uint64_t{1} << (bit % 64); return out;
}

std::string Integer::hex() const {
    if (!valid) return "INVALID";
    std::size_t top = kWords; while (top && limb[top - 1] == 0) --top;
    if (!top) return "0x0";
    std::ostringstream out; out << (negative ? "-0x" : "0x") << std::hex << limb[top - 1];
    for (std::size_t i = top - 1; i-- > 0;) out << std::setw(16) << std::setfill('0') << std::hex << limb[i];
    return out.str();
}

bool Integer::zero() const { return valid && compare_abs(*this, Integer{}) == 0; }
int Integer::compare(const Integer& other) const { if (!valid || !other.valid) return 0; return negative != other.negative ? (negative ? -1 : 1) * (zero() && other.zero() ? 0 : 1) : (negative ? -1 : 1) * compare_abs(*this, other); }
bool Integer::shift_left(std::size_t bits) { *this = ::genesis::frozen3b::checked::shift_left(*this, bits); return valid; }

Integer Integer::add(const Integer& a, const Integer& b) {
    if (!a.valid || !b.valid) return invalid();
    if (a.negative == b.negative) { auto out = add_abs(a, b); out.negative = a.negative; return out; }
    if (compare_abs(a, b) >= 0) { auto out = sub_abs(a, b); out.negative = a.negative; return out; }
    auto out = sub_abs(b, a); out.negative = b.negative; return out;
}
Integer Integer::subtract(const Integer& a, const Integer& b) { return Integer::add(a, negate(b)); }
Integer shift_left(const Integer& a, std::size_t bits) {
    if (!a.valid || bits >= Integer::kBits) return bits == 0 ? a : invalid();
    Integer out; out.negative = a.negative; const std::size_t words = bits / 64, offset = bits % 64;
    for (std::size_t i = 0; i < Integer::kWords; ++i) {
        if (!a.limb[i]) continue; const auto j = i + words;
        if (j >= Integer::kWords) return invalid();
        out.limb[j] |= a.limb[i] << offset;
        if (offset) { if (j + 1 >= Integer::kWords && (a.limb[i] >> (64 - offset))) return invalid(); out.limb[j + 1] |= a.limb[i] >> (64 - offset); }
    }
    return out;
}
Integer Integer::multiply(const Integer& a, const Integer& b) {
    if (!a.valid || !b.valid) return invalid();
    Integer out; out.negative = a.negative != b.negative;
    for (std::size_t bit = 0; bit < Integer::kBits; ++bit) if (b.limb[bit / 64] & (std::uint64_t{1} << (bit % 64))) {
        auto shifted = ::genesis::frozen3b::checked::shift_left(a, bit); if (!shifted.valid) return invalid(); shifted.negative = false;
        out = add_abs(out, shifted); if (!out.valid) return invalid();
    }
    out.negative = (out.zero() ? false : a.negative != b.negative); return out;
}
bool equal(const Integer& a, const Integer& b) { return a.valid == b.valid && (!a.valid || (a.negative == b.negative && a.limb == b.limb)); }
Integer add(const Integer& a, const Integer& b) { return Integer::add(a, b); }
Integer subtract(const Integer& a, const Integer& b) { return Integer::subtract(a, b); }
Integer multiply(const Integer& a, const Integer& b) { return Integer::multiply(a, b); }
} // namespace genesis::frozen3b::checked
