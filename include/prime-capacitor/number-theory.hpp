/*
This file is part of Prime Capacitor
number-theory.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: C++17 interface for factoring 64-bit integers and for exact helpers
         modulo a prime: square and k-th roots, primitive roots, sums of
         squares, primes in a progression, and proven prime count bounds.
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

#ifndef PRIME_CAPACITOR_NUMBER_THEORY_HPP
#define PRIME_CAPACITOR_NUMBER_THEORY_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "prime-capacitor.h"

namespace prime_capacitor {

// ### Factoring ###

/// One prime factor and the number of times it divides a number.
struct PrimeFactor {
    std::uint64_t prime;
    unsigned exponent;
};

inline bool operator==(const PrimeFactor& a, const PrimeFactor& b) noexcept {
    return a.prime == b.prime && a.exponent == b.exponent;
}
inline bool operator!=(const PrimeFactor& a, const PrimeFactor& b) noexcept { return !(a == b); }

/// The most distinct primes a 64-bit number can have: 15. The product of the
/// first 16 primes is above 2^64.
inline constexpr std::size_t maximum_distinct_prime_factors = PC_MAX_PRIME_FACTORS_U64;

/// Factor. Returns the prime factorization of n as primes in ascending order,
/// each with its exponent. factor(360) is {2, 3}, {3, 2}, {5, 1}. factor(1) is
/// an empty list, because 1 is the product of no primes. The answer is exact.
///
/// Small primes are removed by trial division, and the rest is split with
/// Pollard's rho method in Brent's form. Before returning, the library checks
/// that every prime passes is_prime and that the factors multiply back to n.
/// Inputs near 10^12 take about 1.6 microseconds on average, and inputs
/// near 2^63 about 16. The slowest are products of two primes near 2^32,
/// which take about half a millisecond, because the rho method needs about
/// the square root of the smaller prime in steps.
///
/// Throws std::invalid_argument when n is 0, std::bad_alloc when memory runs
/// out, and InternalError only if the library detects a defect in itself. Safe
/// to use from several threads at once. It does not run in constant time, so
/// do not use it on values that must stay secret.
PRIME_CAPACITOR_API std::vector<PrimeFactor> factor(std::uint64_t n);

/// Called by factor_range for each number with its factorization. Return true
/// to go on to the next number, or false to stop.
using FactorVisitor = std::function<bool(std::uint64_t n, const std::vector<PrimeFactor>& factors)>;

/// Factor a range. Calls visit once for each n from first to last, both
/// included, in ascending order, with the same factorization that factor(n)
/// returns. Stops early when visit returns false.
///
/// The range is sieved in blocks with the primes up to a limit that depends
/// on the length of the range, and each part left over is finished like
/// factor. Up to about 10^12 the sieve leaves only primes, and a long range
/// costs about a tenth as much per number as separate calls to factor. Near
/// 2^64 most of the time goes to the parts left over, and the gain is small.
/// The memory stays near 10 megabytes however long the range is.
///
/// Throws std::invalid_argument when first is 0 or above last or when visit
/// is empty, std::bad_alloc when memory runs out, InternalError only if the
/// library detects a defect in itself, and any exception that visit throws. Safe to use from several
/// threads at once.
PRIME_CAPACITOR_API void factor_range(std::uint64_t first, std::uint64_t last, const FactorVisitor& visit);

/// Prime power. Returns the prime p and the exponent e when n is p^e with e
/// at least 2, such as {2, 6} for 64. Returns no value for 0, 1, a prime, or a
/// number with two different prime factors. Never throws. Safe to use from
/// several threads at once.
PRIME_CAPACITOR_API std::optional<PrimeFactor> prime_power(std::uint64_t n) noexcept;

// ### Helpers Modulo A Prime ###
//
// Each helper checks that its modulus p is prime and throws
// std::invalid_argument when it is not. Each answer is exact and is checked
// before it is returned. A search that runs to an upper limit proven with the
// generalized Riemann hypothesis, which was proven in 2026, never needs to go
// past that limit, but no answer depends on the limit: every search runs until
// it finds its answer. None of these functions runs in constant time. Each is
// safe to use from several threads at once.

/// The smallest quadratic non-residue modulo an odd prime p: the smallest
/// positive a for which no x has x^2 = a (mod p). For example, it is 2 for 5
/// and 7 for 71.
///
/// Lamzouri, Li, and Soundararajan (Corollary 1.1) proved that it is below
/// ln(p)^2 for every prime p of at least 5, which for a 64-bit prime means
/// at most 1,967.
///
/// Throws std::invalid_argument when p is 2 or not prime. Modulo 2 every
/// number is a square.
PRIME_CAPACITOR_API std::uint64_t smallest_nonresidue(std::uint64_t p);

/// Square root modulo a prime. Returns the smaller x of the two with
/// x^2 = a (mod p), with x from 0 to (p - 1) / 2, or no value when a is not a
/// square modulo p. Modulo 2 every number is its own only square root, so the
/// answer for p = 2 is a mod 2. Any a is accepted and reduced modulo p first.
/// Uses the Tonelli-Shanks method.
///
/// Throws std::invalid_argument when p is not prime.
PRIME_CAPACITOR_API std::optional<std::uint64_t> sqrt_mod_prime(std::uint64_t a, std::uint64_t p);

/// K-th root modulo a prime. Returns an x with x^k = a (mod p), or no value
/// when none exists. When several roots exist, the same inputs always give the
/// same one, but it need not be the smallest. Any a is accepted and reduced
/// modulo p first.
///
/// The method splits the group of units modulo p into its parts of prime-power
/// order, which is the approach of Adleman, Manders, and Miller. It factors
/// p - 1, and its time grows with the square root of the largest prime that
/// divides both k and p - 1 more than once in p - 1; for a 64-bit p that is
/// at most a few milliseconds.
///
/// Throws std::invalid_argument when k is 0 or p is not prime.
PRIME_CAPACITOR_API std::optional<std::uint64_t> kth_root_mod_prime(std::uint64_t a, std::uint64_t k,
                                                                    std::uint64_t p);

/// Primitive root. Returns the smallest g whose powers modulo the prime p give
/// every number from 1 to p - 1. For example, it is 2 for 5 and 3 for 7. For
/// p = 2 it is 1. The method factors p - 1 and tests g = 2, 3, 4, ... until
/// one has order p - 1.
///
/// Throws std::invalid_argument when p is not prime.
PRIME_CAPACITOR_API std::uint64_t primitive_root(std::uint64_t p);

// ### Sums Of Squares ###

/// Two squares. Returns x and y with x^2 + y^2 = n and x >= y >= 0, choosing
/// the largest possible x, or no value when n is not a sum of two squares.
/// For example, 25 gives {5, 0} and 65 gives {8, 1}.
///
/// n is a sum of two squares exactly when every prime that leaves a remainder
/// of 3 when divided by 4 divides n an even number of times. For a prime p
/// that leaves a remainder of 1, Cornacchia's algorithm finds the only answer.
/// For other n, the library factors n, finds the answer for each prime, and
/// combines them in every possible way to find the largest x.
///
/// Throws std::bad_alloc when memory runs out, and InternalError only if the
/// library detects a defect in itself.
PRIME_CAPACITOR_API std::optional<std::pair<std::uint64_t, std::uint64_t>> two_squares(std::uint64_t n);

/// Four squares. Returns a, b, c, and d with a^2 + b^2 + c^2 + d^2 = n and
/// a >= b >= c >= d >= 0. Lagrange proved that every n has such an answer.
/// The library returns the one that comes first in descending order: the
/// largest possible a, then the largest b, then the largest c.
///
/// Throws std::bad_alloc when memory runs out, and InternalError only if the
/// library detects a defect in itself.
PRIME_CAPACITOR_API std::array<std::uint64_t, 4> four_squares(std::uint64_t n);

// ### Primes In A Progression ###

/// The least prime p with p = a (mod q). For example, the least prime that
/// leaves a remainder of 1 when divided by 10 is 11.
///
/// a and q must have no common factor, because otherwise the progression holds
/// at most one prime. Lamzouri, Li, and Soundararajan (Corollary 1.2) proved
/// that the answer is at most (phi(q) * ln(q))^2 for every q above 3, where
/// phi(q) counts the numbers from 1 to q with no factor in common with q.
///
/// Returns no value when the least such prime is above 2^64. Throws
/// std::invalid_argument when q is 0 or when a and q have a common factor.
PRIME_CAPACITOR_API std::optional<std::uint64_t> least_prime_in_progression(std::uint64_t a, std::uint64_t q);

/// The smallest prime p greater than n with p = a (mod q). The search is
/// strict, like next_prime. Unlike least_prime_in_progression, it has no
/// proven limit on its length, but in practice primes in a progression are
/// close together and the search ends quickly.
///
/// Returns no value when no such prime fits in 64 bits. Throws
/// std::invalid_argument when q is 0 or when a and q have a common factor.
PRIME_CAPACITOR_API std::optional<std::uint64_t> next_prime_in_progression(std::uint64_t n, std::uint64_t a,
                                                                           std::uint64_t q);

// ### Proven Bounds ###

/// A lower and an upper bound, both included.
struct ProvenBounds {
    std::uint64_t lower;
    std::uint64_t upper;
};

/// Prime count bounds. Returns bounds with lower <= pi(x) <= upper, where
/// pi(x) is the number of primes up to x, in microseconds for any 64-bit x.
///
/// Below built_in_table_limit both bounds are the exact count. Above it they
/// come from Schoenfeld's 1976 limit, |pi(x) - li(x)| < sqrt(x) * ln(x) / (8 *
/// pi) for x of at least 2,657, which became unconditional with the 2026 proof
/// of the Riemann hypothesis. The bounds are widened slightly to cover
/// floating-point rounding. Near 10^18 they are about 3.3 * 10^9 apart, while
/// pi(10^18) is about 2.5 * 10^16. Use count_primes for an exact count up to
/// 10^14. Never throws.
PRIME_CAPACITOR_API ProvenBounds prime_count_bounds(std::uint64_t x) noexcept;

/// The number of primes below 2^64: 425,656,284,035,217,743. The n-th prime
/// fits in 64 bits for every n up to this value.
inline constexpr std::uint64_t primes_below_2_to_64 = PC_PRIMES_BELOW_2_TO_64;

/// N-th prime bounds. Returns bounds with lower <= p_n <= upper, where p_n is
/// the n-th prime, counting 2 as the first. For n up to the number of primes
/// in the built-in table both bounds are exact. Above that they come from
/// the same limit as prime_count_bounds. Use nth_prime for an exact answer up
/// to maximum_nth_prime_index.
///
/// Throws std::invalid_argument when n is 0, and std::length_error when n is
/// above primes_below_2_to_64.
PRIME_CAPACITOR_API ProvenBounds nth_prime_bounds(std::uint64_t n);

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_NUMBER_THEORY_HPP
