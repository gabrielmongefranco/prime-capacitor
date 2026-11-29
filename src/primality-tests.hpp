/*
This file is part of Prime Capacitor
primality-tests.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-29
Summary: Internal interface of the two exact primality tests: the fixed-base
         test and the bounded-base test.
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

#ifndef PRIME_CAPACITOR_PRIMALITY_TESTS_HPP
#define PRIME_CAPACITOR_PRIMALITY_TESTS_HPP

#include <cstddef>
#include <cstdint>

#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {

/// Below this value the bases 2, 7, and 61 are enough for the fixed-base test.
/// The smallest composite number that passes all three is 4,759,123,141
/// (Gerhard Jaeschke, "On strong pseudoprimes to several bases", 1993).
inline constexpr std::uint64_t three_base_limit = 4759123141u;

/// The smallest n for which the bound of Lamzouri, Li, and Soundararajan
/// holds. Below it the bounded-base test uses Bach's larger bound.
inline constexpr std::uint64_t sharper_bound_start = 3000;

/// The largest prime base that the bounded-base test uses for n: ln(n)^2 for
/// n of at least 3,000, and Bach's 2 * ln(n)^2 below that.
///
/// Every strong liar of an odd composite n lies in a proper subgroup of the
/// units modulo n; Bach's 1990 proof of his witness bound uses the same fact.
/// Lamzouri, Li, and Soundararajan (Math. Comp. 2015, Theorem 1.1(2)) proved
/// that a prime of at most ln(n)^2 lies outside any proper subgroup when
/// n >= 3,000 has no prime factor below ln(n)^2. Such a prime is a witness. If
/// n does have a prime factor p at most ln(n)^2, then p is one of the bases,
/// and a base that shares a factor with n always fails the test. Both results
/// need only the generalized Riemann hypothesis for Dirichlet L-functions.
///
/// The bound is computed from bit_length(n) * ln(2), which is never smaller
/// than ln(n), with whole numbers only, so no rounding can make it too small.
std::uint32_t bounded_base_limit(std::uint64_t n) noexcept;

/// The largest prime base for a number of at least 3,000 with this many bits:
/// bits^2 * ln(2)^2, rounded down. It is exact in 64-bit arithmetic for every
/// bit length up to 2^17.
constexpr std::uint64_t bounded_base_limit_for_bit_length(std::uint64_t bits) noexcept {
    // ln(2)^2 = 0.48045301391..., rounded up, as a fraction of one billion.
    return bits * bits * 480453014u / 1000000000u;
}

/// Bach's bound for a number with this many bits: bits^2 * 2 * ln(2)^2,
/// rounded down. The bounded-base test uses it only for n below 3,000.
constexpr std::uint64_t bach_base_limit_for_bit_length(std::uint64_t bits) noexcept {
    // 2 * ln(2)^2 = 0.96090602783..., rounded up, as a fraction of one billion.
    return bits * bits * 960906028u / 1000000000u;
}

/// The number of prime bases that the bounded-base test tries when n is an
/// odd prime: the primes that are at most bounded_base_limit(n) and below n.
std::size_t bounded_base_count(std::uint64_t n) noexcept;

/// Decides whether n is prime with trial division and Miller-Rabin tests.
/// n must be odd and at least small_prime_limit, because trial division treats
/// every divisor as proof that n is composite.
bool is_large_odd_prime(std::uint64_t n, Mode mode) noexcept;

/// The number of candidates that the searches test together.
inline constexpr std::size_t search_batch_size = 4;

/// Returns the index of the first prime in candidates[0 .. count), or count
/// when none of them is prime. count must be at most search_batch_size.
///
/// Every candidate must be odd and at least small_prime_limit. The function
/// runs Miller-Rabin tests only, so the caller should remove candidates with a
/// small factor first.
std::size_t find_first_prime(const std::uint64_t* candidates, std::size_t count, Mode mode) noexcept;

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_PRIMALITY_TESTS_HPP
