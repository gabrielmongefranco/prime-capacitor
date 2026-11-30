/*
This file is part of Prime Capacitor
prime-exponents.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Internal helpers that give the exponent of a prime in n! by
         Legendre's formula and in b^n - 1 and b^n + 1 by the
         lifting-the-exponent lemma, without building those numbers.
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

#ifndef PRIME_CAPACITOR_PRIME_EXPONENTS_HPP
#define PRIME_CAPACITOR_PRIME_EXPONENTS_HPP

#include <cstddef>
#include <cstdint>
#include <stdexcept>

#include "prime-capacitor/big-integer.hpp"

#include "bit-operations.hpp"
#include "modular-arithmetic.hpp"

namespace prime_capacitor::detail {

/// The exponent of the prime p in n!, by Legendre's formula: the sum of
/// floor(n / p^i) for i = 1, 2, 3, ... The sum is below n, so it always fits.
/// p must be prime; the function does not check.
inline std::uint64_t factorial_exponent_of_prime(std::uint64_t n, std::uint64_t p) noexcept {
    std::uint64_t total = 0;
    while (n != 0) {
        n /= p;
        total += n;
    }
    return total;
}

/// The largest bit length of p^t that exponent_of_prime_in_power_plus_or_minus_one
/// will build while it looks for the exponent: half the capacity of a
/// BigInteger, so that products modulo p^t still fit.
inline constexpr std::size_t maximum_prime_power_bits_for_exponent = big_integer_capacity_bits / 2;

/// The exponent of the prime p in b^n - 1, or in b^n + 1 when plus_one is
/// true, without building b^n. b must be at least 2, n at least 1, and p
/// prime; the function does not check.
///
/// For p = 2 it uses the lemma's form for 2. For an odd p it writes n as
/// p^s * m with m not divisible by p. Since x^p = x modulo p, b^n leaves the
/// same remainder as b^m, so p divides b^n - 1 (or b^n + 1) exactly when it
/// divides b^m - 1 (or b^m + 1). When it does, the lifting-the-exponent lemma
/// gives the exponent as the exponent of p in b^m - 1 (or b^m + 1) plus s.
/// That exponent is found from b^m modulo p^t, with t = 2, 4, 8, and so on
/// until the remainder shows it.
///
/// Throws std::length_error in the unlikely case that p^t passes
/// maximum_prime_power_bits_for_exponent before the exponent is found, which
/// needs an exponent of more than about 2^20 / log2(p). Throws
/// std::bad_alloc when memory runs out.
inline std::uint64_t exponent_of_prime_in_power_plus_or_minus_one(std::uint64_t b, std::uint64_t n, std::uint64_t p,
                                                                  bool plus_one) {
    if (p == 2) {
        if ((b & 1u) == 0) {
            return 0; // b^n +- 1 is odd.
        }
        // b + 1 is 2^64 when b is the largest 64-bit value.
        const std::uint64_t twos_in_b_plus_1 = b == UINT64_MAX ? 64 : count_trailing_zeros(b + 1);
        const std::uint64_t twos_in_b_minus_1 = count_trailing_zeros(b - 1);
        if ((n & 1u) != 0) {
            return plus_one ? twos_in_b_plus_1 : twos_in_b_minus_1;
        }
        if (plus_one) {
            return 1; // b^n = 1 modulo 8 for even n, so b^n + 1 = 2 modulo 8.
        }
        return twos_in_b_minus_1 + twos_in_b_plus_1 + count_trailing_zeros(n) - 1;
    }
    if (b % p == 0) {
        return 0; // b^n +- 1 leaves a remainder of +-1.
    }
    std::uint64_t m = n;
    std::uint64_t s = 0;
    while (m % p == 0) {
        m /= p;
        ++s;
    }
    const OddModulusArithmetic modulo_p(p);
    const std::uint64_t remainder = modulo_p.from_form(modulo_p.power(modulo_p.to_form(b), m));
    if (remainder != (plus_one ? p - 1 : 1)) {
        return 0;
    }
    // Look for the exponent of p in b^m +- 1 modulo p^t for growing t.
    const BigInteger prime(p);
    const BigInteger base(b);
    const BigInteger exponent(m);
    BigInteger prime_power = prime * prime;
    for (;;) {
        BigInteger value = power_modulo(base, exponent, prime_power);
        if (plus_one) {
            value = value.plus(1);
            if (value == prime_power) {
                value = BigInteger();
            }
        } else {
            value = value.minus(1); // value is 1 modulo p, so at least 1.
        }
        if (!value.is_zero()) {
            std::uint64_t found = 0;
            for (;;) {
                BigInteger::DivisionResult division = value.divide(prime);
                if (!division.remainder.is_zero()) {
                    break;
                }
                value = division.quotient;
                ++found;
            }
            return found + s;
        }
        if (2 * prime_power.bit_length() > maximum_prime_power_bits_for_exponent) {
            throw std::length_error("The exponent of the prime is too large to find with numbers of this size.");
        }
        prime_power = prime_power * prime_power;
    }
}

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_PRIME_EXPONENTS_HPP
