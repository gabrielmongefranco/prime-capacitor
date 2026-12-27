/*
This file is part of Prime Capacitor
square-filter.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-27
Last Modified: 2026-12-27
Summary: The cheap test that rules out most numbers before a square root is
         taken: a remainder by a small divisor, tables of the squares modulo
         four small numbers, and the exact square test the filter stands in
         front of. Fermat's method in the key audit and the certified-order
         factor search both use it.
Notes: See README file for documentation and full license information.

Copyright © 2026 Gabriel Mongefranco

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>.
*/

#ifndef PRIME_CAPACITOR_SQUARE_FILTER_HPP
#define PRIME_CAPACITOR_SQUARE_FILTER_HPP

#include <cstdint>
#include <vector>

#include "prime-capacitor/big-integer.hpp"

namespace prime_capacitor::detail {

/// A square is tested against these numbers before a square root is taken.
/// Squares fill 12 of the 64 residues modulo 64, 16 of 63, 21 of 65, and 6
/// of 11, so about 1 number in 120 reaches the root.
inline constexpr std::uint32_t square_filter_64 = 64;
inline constexpr std::uint32_t square_filter_63 = 63;
inline constexpr std::uint32_t square_filter_65 = 65;
inline constexpr std::uint32_t square_filter_11 = 11;

/// The remainder of a value by a divisor that fits in 32 bits. The value is
/// read one half-word at a time, so the running remainder never needs more
/// than 64 bits.
inline std::uint32_t remainder_by_small(const BigInteger& value, const std::uint32_t divisor) noexcept {
    std::uint64_t remainder = 0;
    const std::vector<std::uint64_t>& words = value.words();
    for (std::size_t index = words.size(); index-- > 0;) {
        remainder = ((remainder << 32) | (words[index] >> 32)) % divisor;
        remainder = ((remainder << 32) | (words[index] & 0xFFFFFFFFu)) % divisor;
    }
    return static_cast<std::uint32_t>(remainder);
}

/// True when the value is a perfect square; sets root to its square root.
/// This is the exact test, and it costs a full square root, which is why the
/// filter below stands in front of it.
inline bool is_square(const BigInteger& value, BigInteger& root) {
    root = integer_square_root(value);
    return root * root == value;
}

/// The squares modulo the given number, as a table of flags.
inline std::vector<bool> squares_modulo(const std::uint32_t modulus) {
    std::vector<bool> squares(modulus, false);
    for (std::uint32_t value = 0; value < modulus; ++value) {
        squares[value * value % modulus] = true;
    }
    return squares;
}

/// The four tables together. A caller that walks values one at a time with
/// no useful increment asks possible_square for each of them; a caller that
/// steps by 1, as Fermat's method in the key audit does, follows its own
/// residues instead and reads the tables directly.
class SquareFilter {
public:
    SquareFilter()
        : squares_64_(squares_modulo(square_filter_64)), squares_63_(squares_modulo(square_filter_63)),
          squares_65_(squares_modulo(square_filter_65)), squares_11_(squares_modulo(square_filter_11)) {}

    /// False when the value is certainly not a square. True means only that
    /// the cheap test found nothing against it.
    bool possible_square(const BigInteger& value) const noexcept {
        return squares_64_[remainder_by_small(value, square_filter_64)]
               && squares_63_[remainder_by_small(value, square_filter_63)]
               && squares_65_[remainder_by_small(value, square_filter_65)]
               && squares_11_[remainder_by_small(value, square_filter_11)];
    }

    const std::vector<bool>& table_64() const noexcept { return squares_64_; }
    const std::vector<bool>& table_63() const noexcept { return squares_63_; }
    const std::vector<bool>& table_65() const noexcept { return squares_65_; }
    const std::vector<bool>& table_11() const noexcept { return squares_11_; }

private:
    std::vector<bool> squares_64_;
    std::vector<bool> squares_63_;
    std::vector<bool> squares_65_;
    std::vector<bool> squares_11_;
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_SQUARE_FILTER_HPP
