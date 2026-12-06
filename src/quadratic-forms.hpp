/*
This file is part of Prime Capacitor
quadratic-forms.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: The number theory of imaginary quadratic discriminants that elliptic
         curve primality proving needs: Kronecker and Jacobi symbols for large
         numbers, the prime discriminants of a fundamental discriminant,
         square roots of a discriminant modulo n built from cached roots of
         its prime discriminants, the modified Cornacchia method for
         4n = u^2 + |D| v^2, and the reduced forms of a discriminant.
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

#ifndef PRIME_CAPACITOR_QUADRATIC_FORMS_HPP
#define PRIME_CAPACITOR_QUADRATIC_FORMS_HPP

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "big-number-arithmetic.hpp"

namespace prime_capacitor::detail {

// ### Symbols ###

/// The Jacobi symbol (a / m) for an odd m of at least 1: 1, -1, or 0 when a
/// and m share a factor.
int jacobi_symbol_small(std::uint64_t a, std::uint64_t m) noexcept;

/// The Jacobi symbol (a / m) for an odd m of at least 3, given as words. Any
/// a is accepted and reduced modulo m first. When m is prime this is the
/// Legendre symbol, so -1 proves that a is not a square modulo m.
int jacobi_symbol_of_words(const Words& a, const Words& m);

/// Non-squares modulo a large n are searched for among the numbers from 2 up
/// to this limit, by the Jacobi symbol. For a prime n the search fails only
/// when each of the 9,592 primes below the limit is a square modulo n. The
/// simple way to build such a prime, k * 8 * (product of the odd primes below
/// the limit) + 1, gives numbers of about 143,800 bits, far above the
/// 16,384 bits of the largest proof. When the search fails, the caller fails
/// the step or the root, which is never a claim about n. The search costs one
/// Jacobi symbol for each number tried, and for most n it stops below 10.
inline constexpr std::uint64_t maximum_non_square_search = 100000;

/// The Kronecker symbol (d / m) for a signed d with |d| below 2^32 and an
/// odd m of at least 3, given as words. For odd m it equals the Jacobi
/// symbol of d modulo m, computed by quadratic reciprocity from m mod |d|.
int kronecker_symbol(std::int64_t d, const Words& m);

// ### Discriminants ###

/// The prime discriminants whose product is the fundamental discriminant
/// -discriminant: q* = (-1)^((q - 1) / 2) q for each odd prime q that divides
/// it, and -4, 8, or -8 for the power of 2. Listed with the odd primes in
/// ascending order and the power of 2 last. discriminant must be the absolute
/// value of a fundamental discriminant below 2^32.
std::vector<std::int64_t> prime_discriminants(std::uint64_t discriminant);

/// Square roots modulo n of fundamental discriminants, each built as the
/// product of square roots of its prime discriminants. The root of each prime
/// discriminant is computed once and kept, as F. Morain describes
/// ("Implementing the asymptotically fast version of the elliptic curve
/// primality proving algorithm", Math. Comp. 76 (2007), section 4.1, after
/// section 8.4.3 of A. O. L. Atkin and F. Morain, "Elliptic curves and
/// primality proving").
///
/// Each root costs one modular exponentiation: value^((n + 1) / 4) when
/// n = 3 (mod 4), and otherwise the method of Tonelli and Shanks with a
/// non-square found once for n by the Jacobi symbol. n must be odd and at
/// least 5. It is expected to be prime, but nothing here assumes it: every
/// root is checked by squaring it before it is kept.
class DiscriminantRoots {
public:
    explicit DiscriminantRoots(Words n);

    /// What root_of reports.
    enum class Outcome {
        /// root holds r with r^2 = -discriminant (mod n).
        found,
        /// No root was found for a prime discriminant. For a prime n this
        /// cannot happen once kronecker_symbol gave 1 for it, unless the
        /// search for a non-square ran past its limit. So it suggests that n
        /// is composite, but it is not a proof; the caller has to find a
        /// witness that it can verify.
        failed
    };

    struct Result {
        Outcome outcome = Outcome::failed;
        Words root;
    };

    /// A square root of -discriminant modulo n, for the absolute value of a
    /// fundamental discriminant. Throws InternalError if the product of the
    /// roots does not square to the discriminant, which would be a defect.
    Result root_of(std::uint64_t discriminant);

    /// The number of prime discriminant roots computed so far, for the work
    /// budget of the prover.
    std::size_t roots_computed() const noexcept { return roots_computed_; }

private:
    /// Finds the constants of the method of Tonelli and Shanks once. Returns
    /// false when no non-square was found.
    bool prepare();

    /// A square root of value by the method of Tonelli and Shanks, or no
    /// value when the method breaks down.
    std::optional<Words> tonelli_shanks(const Words& value);

    /// The checked square root of q* modulo n, computed on first use.
    const std::optional<Words>& prime_root(std::int64_t prime_discriminant);

    Words n_;
    std::map<std::int64_t, std::optional<Words>> cache_;
    std::size_t roots_computed_ = 0;
    bool prepared_ = false;
    bool ready_ = false;
    std::size_t twos_ = 0;
    Words odd_part_;
    Words non_square_power_;
};

// ### Cornacchia's Method ###

/// The u > 0 and v > 0 with u^2 + |D| v^2 = 4n, found from a square root of D
/// modulo n by the modified method of Cornacchia, or no value when the
/// method finds none.
///
/// The root r is replaced by n - r when its parity differs from that of D, so
/// that r^2 = D (mod 4n). Euclid's algorithm then runs on 2n and r until the
/// remainder b satisfies b^2 <= 4n; when (4n - b^2) / |D| is a perfect square
/// v^2, the answer is u = b and v. This is the continued fraction method of
/// A. O. L. Atkin and F. Morain, "Elliptic curves and primality proving",
/// section 8.4.2, written for the form 4n = u^2 + |D| v^2. For a prime n with
/// |D| < 4n the method finds a solution whenever one exists; the tests compare
/// it with a search over every u and v. For a composite n, an answer is still
/// correct, because it is checked.
///
/// n must be odd and at least 3, discriminant (|D|) at least 3 with D = 0 or
/// 1 (mod 4), and root below n. Throws InternalError if a returned pair
/// fails the check u^2 + |D| v^2 = 4n, which would be a defect.
std::optional<std::pair<Words, Words>> modified_cornacchia(const Words& n, std::uint64_t discriminant,
                                                           const Words& root);

// ### Reduced Forms ###

/// A binary quadratic form a x^2 + b x y + c y^2.
struct QuadraticForm {
    std::int64_t a = 0;
    std::int64_t b = 0;
    std::int64_t c = 0;
};

/// The primitive reduced forms of discriminant -discriminant: |b| <= a <= c,
/// with b >= 0 when |b| = a or a = c, and gcd(a, b, c) = 1. Their number is
/// the class number h(D). Ordered by a, then |b|, then b. discriminant must
/// be from 3 to 2^40 with -discriminant = 0 or 1 (mod 4).
std::vector<QuadraticForm> reduced_forms(std::uint64_t discriminant);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_QUADRATIC_FORMS_HPP
