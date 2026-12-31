#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace genesis::frozen3b::checked {

struct Integer {
    static constexpr std::size_t kBits = 8192;
    static constexpr std::size_t kWords = kBits / 64;
    std::array<std::uint64_t, kWords> limb{};
    bool valid = true;
    bool negative = false;

    static Integer parse_hex(const std::string& text);
    static Integer from_bit(std::size_t bit);
    static Integer add(const Integer& a, const Integer& b);
    static Integer subtract(const Integer& a, const Integer& b);
    static Integer multiply(const Integer& a, const Integer& b);
    int compare(const Integer& other) const;
    bool zero() const;
    bool shift_left(std::size_t bits);
    std::string hex() const;
};

Integer add(const Integer& a, const Integer& b);
Integer subtract(const Integer& a, const Integer& b);
Integer multiply(const Integer& a, const Integer& b);
Integer shift_left(const Integer& a, std::size_t bits);
bool equal(const Integer& a, const Integer& b);

} // namespace genesis::frozen3b::checked
