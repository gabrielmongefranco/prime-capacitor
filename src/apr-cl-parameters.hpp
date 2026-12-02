/*
This file is part of Prime Capacitor
apr-cl-parameters.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Internal interface for the choice of the numbers t and s of the
         APR-CL test: the list of t values, e(t) and its prime factors, and
         the shrinking of s and t for one number.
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

#ifndef PRIME_CAPACITOR_APR_CL_PARAMETERS_HPP
#define PRIME_CAPACITOR_APR_CL_PARAMETERS_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "big-number-arithmetic.hpp"

namespace prime_capacitor::detail {

// The APR-CL test of H. Cohen and H. W. Lenstra, Jr., "Primality testing and
// Jacobi sums", Mathematics of Computation 42 (1984), pages 297-330, works
// with two numbers t and s. Section 4 of that paper defines
//
//   e(t) = 2 * product of q^(v_q(t) + 1) over the primes q with q - 1 | t,
//
// where v_q(t) counts the factors q in t. Its Proposition 4.1 says that
// a^t = 1 (mod s) for every a with no factor in common with s exactly when s
// divides e(t). The test needs s^2 > n, so it picks a t whose e(t) is large
// enough and then keeps only the part s of e(t) that it needs.

/// A prime raised to a power, such as a factor q^m of e(t) or of s.
struct PrimePower {
    std::uint64_t prime = 0;
    unsigned exponent = 0;
};

/// The number of values of t that the test chooses from.
inline constexpr std::size_t apr_cl_t_count = 26;

/// The listed value of t at index, from 60 at index 0 to 21,621,600 at index
/// apr_cl_t_count - 1, in increasing order. Each e(t) is larger than the one
/// before it, and the last one covers every number of up to 4,761 bits.
/// Throws std::out_of_range for an index of apr_cl_t_count or more.
std::uint64_t apr_cl_t_value(std::size_t index);

/// The largest prime that divides e(t) for a listed t: 4,324,321. The table
/// of discrete logarithms for it takes 17.3 MB, which sets the memory limit of
/// the test.
inline constexpr std::uint64_t apr_cl_largest_q_prime = 4324321;

/// The prime factors of e(t), in increasing order, each with its exponent: 2
/// with v_2(t) + 2, and each odd prime q with q - 1 | t with v_q(t) + 1. t must
/// be even and below 2^32. The primes q are found as d + 1 for the divisors d
/// of t, with the 64-bit is_prime. Throws std::invalid_argument when t is odd,
/// zero, or 2^32 or more.
std::vector<PrimePower> factor_e_of_t(std::uint64_t t);

/// The product of the prime powers.
Words product_of_prime_powers(const std::vector<PrimePower>& factors);

/// The exponent of the group of units modulo s, for s given by its prime
/// powers: the least common multiple of (q - 1) * q^(m - 1) for each odd q^m,
/// and 1, 2, or 2^(m - 2) for 2^m with m = 1, m = 2, or m >= 3. This is the
/// smallest t with s | e(t) (section 12.1, step (e), of the paper). Throws
/// std::overflow_error when the exponent does not fit in 64 bits, which does
/// not happen for any divisor of a listed e(t).
std::uint64_t unit_group_exponent(const std::vector<PrimePower>& factors);

/// The estimated cost of the Jacobi sum tests for the prime q: the sum of
/// phi(p^k)^2 over the primes p dividing q - 1, with k = v_p(q - 1). This is
/// the cost w(q) of section 4 of the paper, because one product in the ring
/// Z[zeta_{p^k}] takes about phi(p^k)^2 products of numbers of the size of n.
/// q must be an odd prime below 2^32.
std::uint64_t jacobi_sum_cost(std::uint64_t q);

/// floor(2^16 * log2(value)) for a value of 1 or more, in integer arithmetic,
/// so that every platform makes the same choices with it.
std::uint64_t scaled_log2(std::uint64_t value) noexcept;

/// The values of t and s that the test uses for one number n.
struct AprClParameters {
    /// The listed t, or the t that the test hooks force.
    std::uint64_t listed_t = 0;
    /// The exponent of the units modulo s, which divides listed_t.
    std::uint64_t t = 0;
    /// The prime powers of s, in increasing order of the prime. The power of
    /// 2 from e(t) is always kept.
    std::vector<PrimePower> s_factors;
    /// s itself, with s^2 > n.
    Words s;
};

/// The smallest listed t with e(t)^2 > n, or 0 when no listed t is large
/// enough, which happens only for n of more than 4,761 bits. Each e(t) is
/// computed on the first call and kept for later calls.
std::uint64_t select_listed_t(const Words& n);

/// Chooses s and the new t for n from e(listed_t), as section 4 of the paper
/// describes: starting from s = e(listed_t), it drops odd prime powers q^m in
/// order of their estimated cost per bit, jacobi_sum_cost(q) divided by
/// log2(q^m), highest first, as long as s^2 > n still holds after the drop.
/// Then t becomes the exponent of the units modulo s. Ties are broken by the
/// larger q.
///
/// drop_one_more removes one more odd prime power after the shrinking, which
/// breaks s^2 > n; only the tests use it, to reach the check that follows.
/// The caller checks s^2 > n. Throws std::invalid_argument when listed_t is
/// not a valid t (see factor_e_of_t).
AprClParameters choose_parameters(const Words& n, std::uint64_t listed_t, bool drop_one_more);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_APR_CL_PARAMETERS_HPP
