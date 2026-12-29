/*
This file is part of Prime Capacitor
structured-numbers.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-29
Summary: C++17 interface for recognizing central binomial coefficients,
         Catalan numbers, and ternary Fuss-Catalan numbers from their value,
         for factoring any number with the bound that is enough for every
         member of those families, and for splitting numbers of the form
         4y^4 + 1, and the two Aurifeuillean families, into their two
         algebraic parts.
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

#ifndef PRIME_CAPACITOR_STRUCTURED_NUMBERS_HPP
#define PRIME_CAPACITOR_STRUCTURED_NUMBERS_HPP

#include <cstdint>
#include <optional>
#include <vector>

#include "big-integer.hpp"
#include "number-theory.hpp"
#include "prime-capacitor.h"

namespace prime_capacitor {

// ### Combinatorial Families ###
//
// The three families below are counted by index n, starting at 1. Each value
// is a product of primes up to 2n or 3n, and the exponent of each prime comes
// from Legendre's formula for the exponent of a prime in a factorial, so the
// library can factor a member completely without searching.
//
// Every member above 1 has all of its prime factors at most twice its bit
// length. That bound is what factor_combinatorial_number uses when it does
// not recognize the value. Its proof is in docs/derivations.md, which also
// shows why the arity is fixed at 3.
//
// In each family the values grow with n, and each step at least doubles the
// value, so a family has at most one member of each bit length. Among the
// indices up to 400, checked with Python, the only values that belong to two
// families are 1 (Catalan and ternary Fuss-Catalan at index 1) and 2 (central
// binomial at index 1 and Catalan at index 2). recognize_combinatorial_number
// tests every family, so it would return any other such value with all of
// its matches.

/// One of the families of numbers that recognize_combinatorial_number knows.
enum class CombinatorialFamily {
    /// The central binomial coefficients C(2n, n) = (2n)! / (n!)^2:
    /// 2, 6, 20, 70, 252, ... for n = 1, 2, 3, ...
    central_binomial,
    /// The Catalan numbers C(2n, n) / (n + 1) = (2n)! / (n! (n + 1)!):
    /// 1, 2, 5, 14, 42, ... for n = 1, 2, 3, ...
    catalan,
    /// The ternary Fuss-Catalan numbers C(3n, n) / (2n + 1) =
    /// (3n)! / (n! (2n + 1)!): 1, 3, 12, 55, 273, 1428, 7752, ... for
    /// n = 1, 2, 3, ...
    ternary_fuss_catalan
};

/// The name of a family as plain text: "central_binomial", "catalan", or
/// "ternary_fuss_catalan", or "unknown" for a value that is not one of the
/// three. The text is a constant that the caller must not free. Never throws.
/// Safe to use from several threads at once.
PRIME_CAPACITOR_API const char* combinatorial_family_name(CombinatorialFamily family) noexcept;

/// One member of a family that equals a given number.
struct CombinatorialMatch {
    /// The family of the member.
    CombinatorialFamily family = CombinatorialFamily::central_binomial;
    /// The index n of the member, at least 1.
    std::uint64_t index = 0;
    /// The complete factorization of the member, primes in ascending order,
    /// from Legendre's formula. Empty for the value 1.
    std::vector<PrimeFactor> factors;
};

/// The largest index n of a family whose value has at most
/// big_integer_capacity_bits (2,097,152) bits, so that it fits in a
/// BigInteger:
///
///   family                 largest index   bits there   bits at the next index
///   central_binomial           1,048,581    2,097,152                2,097,154
///   catalan                    1,048,591    2,097,152                2,097,154
///   ternary_fuss_catalan         761,259    2,097,152                2,097,155
///
/// Returns 0 for a value that is not one of the three families. Never
/// throws. Safe to use from several threads at once.
PRIME_CAPACITOR_API std::uint64_t maximum_combinatorial_index(CombinatorialFamily family) noexcept;

/// The factorization of the member of family with this index, found with
/// Legendre's formula without building the value: primes in ascending order,
/// each with its exponent. For example, the ternary Fuss-Catalan number with
/// index 5, 273, gives {3, 1}, {7, 1}, {13, 1}. The value 1 gives an empty
/// list.
///
/// The primes up to 2n or 3n are listed with a segmented sieve. On one core
/// of a 2026 Intel Xeon processor (GCC 13.3, Release build), the largest
/// index of each family, with about 106,000 primes, took 5 to 6
/// milliseconds.
///
/// Throws std::invalid_argument when index is 0 or family is not one of the
/// three, std::length_error when index is above
/// maximum_combinatorial_index(family), std::bad_alloc when memory runs out,
/// and InternalError only if the library detects a defect in itself. Safe to
/// use from several threads at once. It does not run in constant time, so do
/// not use it on values that must stay secret.
PRIME_CAPACITOR_API std::vector<PrimeFactor> combinatorial_factors(CombinatorialFamily family, std::uint64_t index);

/// The member of family with this index, built as the product of the prime
/// powers that combinatorial_factors gives, multiplied in a balanced tree.
///
/// On one core of a 2026 Intel Xeon processor (GCC 13.3, Release build), the
/// largest index of each family, a value of 2,097,152 bits, took about 50
/// milliseconds.
///
/// Throws as combinatorial_factors does: std::invalid_argument when index is
/// 0 or family is not one of the three, std::length_error when index is
/// above maximum_combinatorial_index(family), std::bad_alloc when memory runs
/// out, and InternalError only if the library detects a defect in itself.
/// Safe to use from several threads at once. It does not run in constant
/// time.
PRIME_CAPACITOR_API BigInteger combinatorial_value(CombinatorialFamily family, std::uint64_t index);

/// Recognize a combinatorial number. Returns every family member, with index
/// n of at least 1, that equals value, ordered by family in the order of
/// CombinatorialFamily and then by index. There is at most one match in each
/// family. The value 1 gives {catalan, 1} and {ternary_fuss_catalan, 1}, and
/// the value 2 gives {central_binomial, 1} and {catalan, 2}; among the
/// indices up to 400 these are the only values with two matches. Each match
/// carries the complete factorization.
///
/// For each family, the index is estimated from the bit length of value with
/// Stirling's series for the logarithm of a factorial, and the estimate and
/// its two neighbors are tried. Each one is screened by comparing the
/// predicted exponents of 2, 3, 5, 7, 11, and 13 with the exponents in value,
/// which rejects nearly every number that is not a member at the cost of a
/// few remainders. A candidate that passes is built from its prime powers
/// and compared with value, and only an exact match is returned. So a wrong
/// match is not possible. A defect in the estimate could only miss a member,
/// and factor_combinatorial_number would still factor that member
/// completely.
///
/// Each candidate that passes the screen costs one sieve and one product,
/// so the time grows a little faster than the length of value. The search
/// stops in a family when it finds a match, but it still screens the other
/// families. Candidates in different families, or neighbors in one family,
/// can share the exponents of all six screen primes, so up to three
/// candidates can be built for one value, whether it is a member or not.
/// The worst case is then about three times the cost of one candidate.
/// Most members need one candidate. A number that is not a member is nearly
/// always rejected by the screen, usually by its power of 2 alone, and then
/// costs only microseconds. Medians on one core of a 2026 Intel Xeon
/// processor (GCC 13.3, Release build):
///
///   value                                                bits      time
///   ternary Fuss-Catalan, index 4,096                  11,264   0.07 ms
///   ternary Fuss-Catalan, index 65,536                180,519    1.8 ms
///   ternary Fuss-Catalan, index 400,000             1,101,926     20 ms
///   central binomial, index 524,288                 1,048,566     18 ms
///   any family at its largest index                 2,097,152     53 ms
///   ternary index 400,000 plus 30,030^21 (passes
///   the screen, not a member)                       1,101,926     20 ms
///   central binomial, index 950,913 (a Catalan
///   candidate also passes the screen)               1,901,816     83 ms
///   central binomial, index 950,914 (two other
///   candidates also pass the screen)                1,901,818    125 ms
///   not a member, built to have the screen
///   exponents of three candidates                   1,901,816    124 ms
///   random number, not a member                     1,000,000  0.003 ms
///
/// Throws std::invalid_argument when value is 0, std::bad_alloc when memory
/// runs out, and InternalError only if the library detects a defect in
/// itself. It never throws std::length_error, for any value up to the
/// capacity of a BigInteger. Safe to use from several threads at once. It
/// does not run in constant time, so do not use it on values that must stay
/// secret.
PRIME_CAPACITOR_API std::vector<CombinatorialMatch> recognize_combinatorial_number(const BigInteger& value);

/// The prime bound that is enough to factor every member of the three
/// families completely: twice the bit length of value, so 2 for the value 1.
/// The result is from 2 to 2^22, so it is always a bound that
/// factor_with_bound accepts.
///
/// Throws std::invalid_argument when value is 0. Safe to use from several
/// threads at once.
PRIME_CAPACITOR_API std::uint64_t combinatorial_factor_bound(const BigInteger& value);

/// The result of factor_combinatorial_number.
struct CombinatorialFactorization {
    /// The members that equal the value, as recognize_combinatorial_number
    /// returns them.
    std::vector<CombinatorialMatch> matches;
    /// The factorization of the value. See factor_combinatorial_number.
    BoundedFactorization factorization;
};

/// Factor a number that may be a combinatorial number. matches is
/// recognize_combinatorial_number(value). When it holds a match, the
/// factorization is the factors of the first match, with cofactor 1 and
/// CofactorKind::one. Otherwise the factorization is
/// factor_with_bound(value, combinatorial_factor_bound(value)).
///
/// A member of the three families always ends with cofactor 1 by either
/// path, because all of its prime factors are at most twice its bit length.
/// So when the factorization has a prime above combinatorial_factor_bound(
/// value), or a cofactor above 1, value is proven not to be a member. The
/// converse does not hold: a complete factorization into small primes, such
/// as 10 = 2 * 5, says nothing about membership.
///
/// factor_with_bound factors any value below 2^64 completely, whatever the
/// bound. So 10,403 = 101 * 103, which has 14 bits and the bound 28, gives
/// the factors {101, 1} and {103, 1} with cofactor 1, and 101 being above 28
/// proves that 10,403 is not a member.
///
/// On one core of a 2026 Intel Xeon processor (GCC 13.3, Release build), a
/// random number of 1,000,000 bits that is not a member took about 1.8
/// seconds and about 10 MB of memory beyond the number itself, almost all of
/// it in factor_with_bound with the bound 2,000,000.
///
/// Throws std::invalid_argument when value is 0, std::bad_alloc when memory
/// runs out, and InternalError only if the library detects a defect in
/// itself. Safe to use from several threads at once. It does not run in
/// constant time, so do not use it on values that must stay secret.
PRIME_CAPACITOR_API CombinatorialFactorization factor_combinatorial_number(const BigInteger& value);

// ### Numbers Of The Form 4y^4 + 1 ###

/// The two parts of a number 4y^4 + 1.
///
/// 4y^4 + 1 = (2y^2 + 1)^2 - (2y)^2 = (2y^2 - 2y + 1)(2y^2 + 2y + 1). This is
/// known as Sophie Germain's identity.
///
/// The parts are cofactors, not factors proven prime: either part can be
/// prime or composite. Pass a part to is_prime or factor to learn more.
struct SophieGermainSplit {
    /// y, at least 2.
    BigInteger y;
    /// 2y^2 - 2y + 1, with exponent 1.
    FactorPart smaller;
    /// 2y^2 + 2y + 1, with exponent 1.
    FactorPart larger;
};

/// Split a number of the form 4y^4 + 1. When value is 4y^4 + 1 with y of at
/// least 2, returns y and the two parts, which multiply to value and share no
/// factor: both are odd and differ by 4y, so a common factor divides y, and
/// the smaller part leaves the remainder 1 when divided by y. Returns no
/// value for every other number, including 5 (y = 1, whose smaller part is
/// 1), 0, and 1.
///
/// The status of each part is never more than what was proven:
///
/// - A part below 2^64 is PartStatus::prime or PartStatus::composite, from
///   the exact 64-bit is_prime.
/// - A part of 2^64 or more and of at most maximum_tested_cofactor_bits
///   (8,192) bits is PartStatus::composite when it fails the strong
///   probable-prime test to base 2, and PartStatus::unknown when it passes.
/// - A larger part is PartStatus::unknown.
///
/// The fourth root is taken only for a value that leaves the remainder 1
/// when divided by 4 and whose (value - 1) / 4 is a fourth power modulo 16,
/// 5, and 13, which about 1.5 percent of such numbers are. The root is most
/// of the time for a large value. Medians on one core of a 2026 Intel Xeon
/// processor (GCC 13.3, Release build):
///
///   value                                                  bits     time
///   y = 2^1024 + 1, both parts tested                     4,099     3 ms
///   y = 2^524,287 + 3, parts not tested               2,097,151   0.7 s
///   random, not of the form, root taken               2,000,000   0.6 s
///   random, not of the form, rejected by remainders   2,000,000   0.1 ms
///
/// Before returning, the library checks that the parts multiply back to
/// value. Throws std::bad_alloc when memory runs out and InternalError only if
/// the library detects a defect in itself; it throws nothing else for any
/// BigInteger. Safe to use from several threads at once. It does not run in
/// constant time, so do not use it on values that must stay secret.
PRIME_CAPACITOR_API std::optional<SophieGermainSplit> split_sophie_germain(const BigInteger& value);

/// Which Aurifeuillean family a value belongs to.
enum class AurifeuilleanFamily {
    /// x^4 + x^3 + x^2 + x + 1 with x = 5u^2, the fifth cyclotomic
    /// polynomial at five times a square. When u is itself a power of five,
    /// u = 5^j, the value is (5^(5(2j+1)) - 1) / (5^(2j+1) - 1), which is
    /// where the family meets the 5^n - 1 column of the Cunningham tables.
    /// Most members have no such form, since u is any whole number.
    fifth_at_five,
    /// y^2 - y + 1 with y = 3u^2, the sixth cyclotomic polynomial at three
    /// times a square. When u is itself a power of three, u = 3^j, the value
    /// is (3^(3(2j+1)) + 1) / (3^(2j+1) + 1), which is where the family meets
    /// the 3^n + 1 column of the same tables. As with the fifth family, most
    /// members have no such form.
    sixth_at_three,
};

/// The two parts of an Aurifeuillean number, and the u they come from.
///
/// These numbers factor for an algebraic reason, with no search: the
/// cyclotomic polynomial itself is a difference of two squares at these
/// arguments.
///
/// For the fifth family, with x = 5u^2:
///
///   x^4 + x^3 + x^2 + x + 1 = (x^2 + 3x + 1)^2 - (5u(x + 1))^2
///
/// For the sixth family, with y = 3u^2:
///
///   y^2 - y + 1 = (3u^2 - 3u + 1)(3u^2 + 3u + 1)
///
/// The parts are cofactors, not factors proven prime: either part can be
/// prime or composite. Pass a part to is_prime or factor to learn more.
struct AurifeuilleanSplit {
    /// Which identity matched.
    AurifeuilleanFamily family;
    /// u, at least 1 for the fifth family and at least 2 for the sixth.
    BigInteger u;
    /// The smaller part, with exponent 1.
    FactorPart smaller;
    /// The larger part, with exponent 1.
    FactorPart larger;
};

/// Split an Aurifeuillean number. When value belongs to one of the families
/// of AurifeuilleanFamily, returns u and the two parts, which multiply to
/// value and share no factor. Returns no value for every other number.
///
/// The rest of the library has little to bring to these numbers. Every prime
/// factor of such a number has order 5 or 6 for the base, so a certified
/// order is far too small for the square and cube bounds to fire, and the
/// two parts are a balanced pair, which is the case the elliptic curve
/// search is worst at. How much that costs a caller depends on the number
/// rather than on its width: the parts of a large member can still have
/// small prime divisors that the search finds at once. The usage page
/// records what factor did on two particular inputs.
///
/// The status of each part is never more than what was proven, on the same
/// rules as split_sophie_germain.
///
/// A part of a large member can be wider than is_prime accepts. Check
/// bit_length against maximum_big_integer_bits before passing a part to
/// is_prime, which throws std::length_error above that width. factor takes
/// a part of any width, though it may leave it unresolved.
///
/// A root is taken only for a value that passes a remainder test: one
/// division by 720,720 and then six comparisons. About one odd number in
/// 890 reaches the fourth root of the fifth family, and one in 250 the
/// square root of the sixth.
///
/// Before returning, the library checks that the parts multiply back to
/// value. Throws std::bad_alloc when memory runs out and InternalError only
/// if the library detects a defect in itself; it throws nothing else for any
/// BigInteger. Safe to use from several threads at once. It does not run in
/// constant time, so do not use it on values that must stay secret.
PRIME_CAPACITOR_API std::optional<AurifeuilleanSplit> split_aurifeuillean(const BigInteger& value);

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_STRUCTURED_NUMBERS_HPP
