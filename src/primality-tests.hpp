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

/// The largest prime base that the bounded-base test uses for n.
///
/// Bach's theorem needs every prime base below 2 * ln(n)^2. Because
/// ln(n) < bit_length(n) * ln(2), the value bit_length(n)^2 * 2 * ln(2)^2 is
/// never smaller. The constant 0.960906028 is 2 * ln(2)^2 = 0.96090602783...
/// rounded up, and the arithmetic uses whole numbers only, so no rounding
/// error can make the bound too small.
std::uint32_t bounded_base_limit(std::uint64_t n) noexcept;

/// The largest prime base that the bounded-base test uses for a number with
/// this many bits, computed as described for bounded_base_limit. It is exact
/// in 64-bit arithmetic for every bit length up to 4,096 and well beyond.
constexpr std::uint64_t bounded_base_limit_for_bit_length(std::uint64_t bits) noexcept {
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
