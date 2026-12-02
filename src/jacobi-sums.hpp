/*
This file is part of Prime Capacitor
jacobi-sums.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Internal interface for the Jacobi sums of the APR-CL test: sums of
         roots of unity with small integer coefficients, their reduction
         modulo a cyclotomic polynomial, and the check of their norm.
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

#ifndef PRIME_CAPACITOR_JACOBI_SUMS_HPP
#define PRIME_CAPACITOR_JACOBI_SUMS_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace prime_capacitor::detail {

// An element of the ring Z[zeta] with zeta a primitive p^k-th root of unity is
// held as its phi(p^k) = (p - 1) * p^(k - 1) integer coefficients of
// zeta^0, zeta^1, ..., zeta^(phi - 1), lowest power first. The p^k-th
// cyclotomic polynomial, the sum of x^(i * p^(k - 1)) for i from 0 to p - 1,
// is zero at zeta, so a higher power zeta^(phi + r), with r below
// p^(k - 1), equals minus the sum of zeta^(j * p^(k - 1) + r) for j from 0 to
// p - 2. For p = 2 this is zeta^(phi + r) = -zeta^r.

/// The coefficients of an element of Z[zeta_{p^k}], with small values.
using SmallCyclotomic = std::vector<std::int64_t>;

/// phi(p^k) = (p - 1) * p^(k - 1), the number of coefficients of an element
/// of Z[zeta_{p^k}]. p must be prime and p^k at most 2^32.
std::size_t cyclotomic_degree(std::uint64_t p, unsigned k) noexcept;

/// p^k, the order of zeta. p must be prime and p^k at most 2^32.
std::uint64_t cyclotomic_order(std::uint64_t p, unsigned k) noexcept;

/// The element sum of values[i] * zeta^i over i from 0 to p^k - 1, written
/// with phi(p^k) coefficients: values[c] - values[phi + (c mod p^(k - 1))]
/// for each c below phi. values must have p^k entries.
SmallCyclotomic reduce_cyclotomic(std::uint64_t p, unsigned k, const std::vector<std::int64_t>& values);

/// The product a * b in Z[zeta_{p^k}]. Throws std::overflow_error when a
/// coefficient of the product would not fit in 64 bits; the callers pass
/// values whose products stay far below that.
SmallCyclotomic multiply_cyclotomic(std::uint64_t p, unsigned k, const SmallCyclotomic& a, const SmallCyclotomic& b);

/// sigma_x^(-1)(a) in Z[zeta_{p^k}], where sigma_x is the automorphism with
/// sigma_x(zeta) = zeta^x and x has no factor p. Coefficient i of the result,
/// before the reduction, is coefficient (x * i) mod p^k of a, as in Cohen and
/// A. K. Lenstra, "Implementation of a new primality test", Mathematics of
/// Computation 48 (1987), pages 103-121, (6.1).
SmallCyclotomic inverse_automorphism(std::uint64_t p, unsigned k, const SmallCyclotomic& a, std::uint64_t x);

/// True when a * conj(a) = q in Z[zeta_{p^k}], where conj is the
/// automorphism zeta -> zeta^(-1). Every Jacobi sum j(chi^a, chi^b) of two
/// nontrivial characters modulo q whose product is nontrivial has this
/// property, because its absolute value is the square root of q. A
/// coefficient larger than q in absolute value gives false at once, since no
/// such sum has one, which also keeps the products small.
bool has_norm(std::uint64_t p, unsigned k, const SmallCyclotomic& a, std::uint64_t q);

/// One Jacobi sum to compute: the sum of zeta^(a * x + b * f(x)) over x from
/// 1 to q - 2 in Z[zeta_{p^k}], where g is the least primitive root modulo q
/// and 1 - g^x = g^f(x) (mod q). This is j(chi^a, chi^b) for the character
/// chi of order p^k with chi(g) = zeta. p^k must divide q - 1.
struct JacobiSumRequest {
    std::uint64_t p = 0;
    unsigned k = 0;
    std::uint64_t a = 1;
    std::uint64_t b = 1;
};

/// Computes the requested Jacobi sums for the prime q, in the order of the
/// requests, as in step (b) of section 1.1 of the 1987 paper: a table of
/// discrete logarithms modulo q, with q entries of 32 bits, and one pass over
/// x from 1 to q - 2 for all the requests together. The table is freed
/// before the function returns. Each sum is counted as p^k totals, one for
/// each power of zeta, and reduced at the end.
///
/// q must be an odd prime from 3 to 2^32 - 1, and each p^k must divide q - 1.
/// Throws std::invalid_argument when they do not, and std::bad_alloc when
/// memory runs out.
std::vector<SmallCyclotomic> compute_jacobi_sums(std::uint64_t q, const std::vector<JacobiSumRequest>& requests);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_JACOBI_SUMS_HPP
