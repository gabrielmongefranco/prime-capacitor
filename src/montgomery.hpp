/*
This file is part of Prime Capacitor
montgomery.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Montgomery modular arithmetic for odd 64-bit moduli. It multiplies
         modulo n without dividing by n, which is what makes the primality
         tests fast.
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

#ifndef PRIME_CAPACITOR_MONTGOMERY_HPP
#define PRIME_CAPACITOR_MONTGOMERY_HPP

#include <cstdint>

#include "bit-operations.hpp"

namespace prime_capacitor::detail {

/// The inverse of an odd number modulo 2^64.
///
/// Newton's iteration doubles the number of correct low bits each round. The
/// starting value (3 * odd) XOR 2 is correct to 5 bits, so four rounds give 80
/// correct bits, which is more than the 64 that are kept.
constexpr std::uint64_t inverse_modulo_2_to_64(std::uint64_t odd) noexcept {
    std::uint64_t inverse = (3 * odd) ^ 2;
    for (int round = 0; round < 4; ++round) {
        inverse *= 2 - odd * inverse;
    }
    return inverse;
}

/// Arithmetic modulo one odd modulus n, with 3 <= n < 2^64, on values held in
/// Montgomery form. The Montgomery form of x is (x * 2^64) mod n. Every value
/// passed in or returned is below n.
class MontgomeryModulus {
public:
    /// Prepares the constants for an odd modulus of at least 3. This costs one
    /// 64-bit division and a few multiplications.
    explicit MontgomeryModulus(std::uint64_t odd_modulus) noexcept
        : modulus_(odd_modulus),
          inverse_(inverse_modulo_2_to_64(odd_modulus)),
          // 0 - n wraps to 2^64 - n, which has the same remainder as 2^64.
          one_((0 - odd_modulus) % odd_modulus),
          minus_one_(odd_modulus - one_) {}

    std::uint64_t modulus() const noexcept { return modulus_; }

    /// The Montgomery form of 1.
    std::uint64_t one() const noexcept { return one_; }

    /// The Montgomery form of n - 1, which is -1 modulo n.
    std::uint64_t minus_one() const noexcept { return minus_one_; }

    /// Returns (product / 2^64) mod n for a product below n * 2^64.
    ///
    /// m is chosen so that m * n has the same low 64 bits as the product. The
    /// difference is then an exact multiple of 2^64, and its high half is
    /// high(product) - high(m * n), which lies strictly between -n and n.
    std::uint64_t reduce(Product128 product) const noexcept {
        const std::uint64_t m = product.low * inverse_;
        const std::uint64_t mn_high = multiply_high(m, modulus_);
        const std::uint64_t difference = product.high - mn_high;
        return product.high < mn_high ? difference + modulus_ : difference;
    }

    /// The product of two values in Montgomery form, in Montgomery form.
    std::uint64_t multiply(std::uint64_t a, std::uint64_t b) const noexcept {
        return reduce(multiply_full(a, b));
    }

    /// The square of a value in Montgomery form, in Montgomery form.
    std::uint64_t square(std::uint64_t a) const noexcept { return reduce(multiply_full(a, a)); }

    /// Twice a value, modulo n. Works the same on plain and Montgomery values.
    std::uint64_t double_value(std::uint64_t a) const noexcept {
        const std::uint64_t sum = a + a;
        // The true sum is at least n when it wrapped past 2^64 or reached n.
        // The two checks are combined without a branch, because the outcome is
        // as unpredictable as a coin flip.
        const std::uint64_t needs_reduction = static_cast<std::uint64_t>(sum < a) | static_cast<std::uint64_t>(sum >= modulus_);
        return sum - (modulus_ & (0 - needs_reduction));
    }

    /// The square of a value in Montgomery form, doubled when double_mask has
    /// every bit set and left as it is when double_mask is 0. No other mask
    /// value is allowed, and the modulus must be below 2^63.
    ///
    /// The doubling is applied to the 128-bit square before the reduction,
    /// which is cheaper than doubling afterwards. The doubled square is below
    /// 2 * n^2, and that is below n * 2^64 only when n is below 2^63.
    ///
    /// The doubling adds the masked value to itself instead of shifting by a
    /// variable count. On x86 processors a variable shift waits for the
    /// result flags of the instruction before it, which would make
    /// calculations that run side by side wait for each other.
    std::uint64_t square_and_double(std::uint64_t a, std::uint64_t double_mask) const noexcept {
        Product128 product = multiply_full(a, a);
        const std::uint64_t carry = (product.low & double_mask) >> 63;
        product.high += (product.high & double_mask) + carry;
        product.low += product.low & double_mask;
        return reduce(product);
    }

    /// (2^128) mod n, the factor that converts a plain value to Montgomery form.
    ///
    /// The Montgomery form of 2 squared six times is the Montgomery form of
    /// 2^64, and the Montgomery form of 2^64 is (2^64 * 2^64) mod n.
    std::uint64_t compute_conversion_factor() const noexcept {
        std::uint64_t value = double_value(one_);
        for (int round = 0; round < 6; ++round) {
            value = square(value);
        }
        return value;
    }

    /// Converts any 64-bit value to Montgomery form, given the factor from
    /// compute_conversion_factor. The value does not need to be below n.
    std::uint64_t to_montgomery(std::uint64_t value, std::uint64_t conversion_factor) const noexcept {
        return multiply(value, conversion_factor);
    }

    /// Converts a value in Montgomery form back to a plain value below n.
    std::uint64_t from_montgomery(std::uint64_t value) const noexcept { return reduce(Product128{value, 0}); }

private:
    std::uint64_t modulus_;
    std::uint64_t inverse_;   // The inverse of n modulo 2^64.
    std::uint64_t one_;
    std::uint64_t minus_one_;
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_MONTGOMERY_HPP
