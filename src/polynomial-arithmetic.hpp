/*
This file is part of Prime Capacitor
polynomial-arithmetic.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Arithmetic on polynomials whose coefficients are numbers modulo a
         large odd n: products by the schoolbook method or by number-theoretic
         transforms modulo several word-size primes, product trees,
         reciprocals, remainders, and evaluation at many points. The second
         stage of the factor-finding methods uses it to test many pairs of
         values at once.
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

#ifndef PRIME_CAPACITOR_POLYNOMIAL_ARITHMETIC_HPP
#define PRIME_CAPACITOR_POLYNOMIAL_ARITHMETIC_HPP

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "big-number-arithmetic.hpp"
#include "montgomery.hpp"

namespace prime_capacitor::detail {

// The polynomials here have coefficients modulo an odd n of k words. Each
// coefficient is a Montgomery form: exactly k words, below n, the same
// representation that BigMontgomery uses. A polynomial is a vector of
// coefficients, lowest first, so its length is its degree plus 1. A monic
// polynomial stores its leading coefficient, the Montgomery form of 1, like
// any other. Each stored coefficient takes 8 k bytes of data plus the vector
// that holds it, about 8 k + 40 bytes in all.
//
// The methods follow chapter 8 of R. P. Brent, A. Kruppa, and P. Zimmermann,
// "FFT extension for algebraic-group factorization algorithms", in Topics in
// Computational Number Theory Inspired by Peter L. Montgomery (J. W. Bos and
// A. K. Lenstra, eds.), Cambridge University Press, 2017, pages 189-205:
// the product tree of section 8.2.1 (Algorithm 1), and the reciprocals,
// remainders, and evaluation of section 8.2.2 (Algorithm 2, POLYEVAL, and
// equations 8.2 and 8.3). https://maths-people.anu.edu.au/brent/pd/rpb264.pdf
//
// Every function allocates memory and throws std::bad_alloc when it runs
// out, and throws std::invalid_argument when its caller breaks a rule stated
// below. Nothing here keeps state between calls apart from the prime list,
// so several threads may use the functions at once, each with its own
// PolynomialRing and its own BigMontgomery object, which keeps working
// memory of its own.

using Polynomial = std::vector<Words>;

// ### Transform Primes ###

/// The most primes in the list of transform primes.
inline constexpr std::size_t maximum_ntt_primes = 288;

/// The base-2 logarithm of the longest transform: 2^18 points, enough for
/// the product of two polynomials of 2^17 coefficients each.
inline constexpr unsigned maximum_ntt_log_length = 18;

/// Products whose shorter factor has fewer coefficients than this use the
/// schoolbook method; longer ones use the transforms.
///
/// Measured on 2026-11-30 on an Intel Xeon processor with BMI2, ADX, and
/// AVX-512 IFMA, built with GCC 13.3 at -O3. One product of two polynomials
/// of L coefficients each, in microseconds, schoolbook against transforms:
///
///   L:                  16         32          48          64
///   287-bit modulus:    13 / 16    37 / 33     70 / 62     110 / 73
///   1,024-bit modulus:  81 / 136   261 / 293   549 / 500   946 / 622
///
/// The product tree, the evaluation, and the work of one block of the second
/// stage, at dF = 1,920 and 7,680 for both moduli, took the same time within
/// about 2 percent with thresholds of 16, 32, and 64, and 4 to 9 percent
/// longer with 8.
inline constexpr std::size_t ntt_product_threshold = 32;

/// The primes c * 2^32 + 1 below 2^62, for c falling from 2^30 - 1, that the
/// 64-bit is_prime accepts: the first maximum_ntt_primes of them. Each is
/// above 2^61. The list is built on first use, once, in a function-local
/// static object, so every call and every thread sees the same list.
const std::vector<std::uint64_t>& ntt_primes();

/// A root of unity of order exactly 2^32 modulo a prime of ntt_primes(): w =
/// g^((p - 1) / 2^32), where g is the smallest number of at least 3 with
/// g^((p - 1) / 2) not 1 modulo p. Such a g is not a square modulo p, so w
/// has the full order. 2 is never chosen, because p = 1 modulo 8 makes 2 a
/// square. The result is a plain value below p, not a Montgomery form.
std::uint64_t ntt_root_of_unity(std::uint64_t prime) noexcept;

/// The number of transform primes whose product exceeds
/// length * (2^modulus_bits)^2, which bounds every coefficient of the product
/// of two polynomials with at most length coefficients below 2^modulus_bits:
/// ceil((2 * modulus_bits + ceil(log2(length)) + 1) / 61), since every
/// listed prime is above 2^61. A length of 0 counts as 1. The result can be
/// above maximum_ntt_primes; callers check that.
std::size_t ntt_primes_needed(std::size_t modulus_bits, std::size_t length) noexcept;

// ### Products ###

/// Arithmetic on polynomials modulo the odd n of a BigMontgomery object, for
/// factors of at most maximum_length coefficients.
///
/// A product by transforms reduces the coefficients modulo each of s
/// transform primes, multiplies the residues with a number-theoretic
/// transform modulo each prime, and rebuilds each coefficient of the exact
/// integer product from its residues by Garner's mixed-radix method. The sum
/// of the mixed-radix digits times the products of the primes is then
/// reduced modulo n. The coefficients are Montgomery forms a R and b R, so
/// the integer product is a b R^2; the constants of the last step carry the
/// factor R^-1 that turns it into the Montgomery form a b R.
class PolynomialRing {
public:
    /// Prepares the transforms for the modulus of montgomery and factors of up
    /// to maximum_length coefficients. For each prime it needs, it stores the
    /// Montgomery constants, the roots of unity of every transform length up
    /// to the longest, the inverses of the earlier primes, and the constant
    /// (p_0 ... p_(t-1)) R^-1 mod n of the last step. montgomery must outlive
    /// the ring. Throws std::invalid_argument when maximum_length is 0, or
    /// when more than maximum_ntt_primes primes or a transform longer than
    /// 2^maximum_ntt_log_length would be needed.
    PolynomialRing(const BigMontgomery& montgomery, std::size_t maximum_length);

    /// The number of words k of n and of each coefficient.
    std::size_t size() const noexcept { return montgomery_.size(); }

    /// The longest factor that the products accept.
    std::size_t maximum_length() const noexcept { return maximum_length_; }

    /// The Montgomery arithmetic modulo n.
    const BigMontgomery& arithmetic() const noexcept { return montgomery_; }

    /// The number of transform primes the ring prepared.
    std::size_t prime_count() const noexcept { return primes_.size(); }

    /// a * b, by the schoolbook method when the shorter factor has fewer than
    /// ntt_product_threshold coefficients and by transforms otherwise. An
    /// empty factor gives an empty product. Throws std::invalid_argument when
    /// a factor is longer than maximum_length.
    Polynomial multiply(const Polynomial& a, const Polynomial& b) const;

    /// a * b by the schoolbook method, for any lengths. The products of
    /// coefficients are added up exactly and reduced once for each
    /// coefficient of the result.
    Polynomial multiply_schoolbook(const Polynomial& a, const Polynomial& b) const;

    /// a * b by transforms, for any lengths up to maximum_length. Throws
    /// std::invalid_argument when a factor is longer.
    Polynomial multiply_ntt(const Polynomial& a, const Polynomial& b) const;

private:
    /// What a product needs for one transform prime p.
    struct TransformPrime {
        MontgomeryModulus modulus;
        std::uint64_t conversion;                // 2^128 mod p, for conversions to Montgomery form.
        std::vector<std::uint64_t> roots;        // Montgomery forms of the roots of unity; see the .cpp file.
        std::vector<std::uint64_t> inverses;     // Montgomery forms of 1 / p_j mod p for each earlier prime p_j.
        std::vector<std::uint64_t> scales;       // Montgomery forms of 2^256 / L mod p, indexed by log2 L.
    };

    const BigMontgomery& montgomery_;
    Words modulus_;                       // n, as k words.
    std::size_t maximum_length_;
    unsigned maximum_log_length_;         // log2 of the longest transform.
    std::vector<TransformPrime> primes_;
    std::vector<Words> reconstruction_;   // (p_0 ... p_(t-1)) R^-1 mod n, as k words, for each t.
};

// ### Product Trees ###

/// The product tree of the monic polynomials X - r for the given roots,
/// built by recursive halving. A node over m >= 2 consecutive roots has a
/// left child over the first floor(m / 2) roots and a right child over the
/// other ceil(m / 2), so the degrees of two siblings differ by at most 1.
/// The remainder step of evaluate_at_roots needs that: a remainder of degree
/// below a + b is reduced by a child of degree a only when a + b - 1 <= 2 a.
/// A node over one root is the leaf X - r.
///
/// levels[0] holds the root of the tree alone, the product of all the
/// X - r. levels[t + 1] holds, from left to right, the children of the
/// nodes of levels[t] that have two or more roots. The leaves therefore sit
/// on the last two levels, and read from left to right over the whole tree
/// they are in the order of the roots.
struct ProductTree {
    std::vector<std::vector<Polynomial>> levels;
};

/// Builds the product tree of the roots, which are Montgomery forms below n.
/// Equal roots are allowed. Throws std::invalid_argument when roots is empty.
ProductTree product_tree(const PolynomialRing& ring, const std::vector<Words>& roots);

/// The root of the same tree, the product of the X - r, computed depth first.
/// Memory then holds a few coefficients for each root instead of the whole
/// tree, which has about log2(m) coefficients for each of the m roots.
/// Throws std::invalid_argument when roots is empty.
Polynomial polynomial_from_roots(const PolynomialRing& ring, const std::vector<Words>& roots);

// ### Reciprocals, Remainders, and Evaluation ###

/// RECIP(F) = floor(X^(2d) / F) for a monic F of degree d >= 1, which has
/// d + 1 coefficients. The series 1 / rev(F), where rev(F) has the
/// coefficients of F in reverse order and constant term 1, comes from
/// Newton's iteration g <- g + g (1 - rev(F) g) mod X^(2m), starting from
/// g = 1. Carried to d + 1 terms and reversed, it gives RECIP(F). Throws
/// std::invalid_argument when F has degree 0 or is not monic.
Polynomial reciprocal(const PolynomialRing& ring, const Polynomial& monic);

/// H mod G for a monic G of degree d >= 1 and H of at most 2 d + 1
/// coefficients, given monic_reciprocal = RECIP(G). The quotient is
/// Q = floor(floor(H X^-d) RECIP(G) X^-d), equation 8.2 of the chapter, and
/// the remainder is H - G Q, equation 8.3, returned with exactly d
/// coefficients. The quotient is exact for deg H <= 2 d: floor(H / G) =
/// floor(floor(H X^-d) X^d / G), because the dropped low part of H is below
/// X^d, and X^(2d) = RECIP(G) G + S with deg S < d, so the terms left out of
/// the product all have negative powers of X. Throws std::invalid_argument
/// when H is too long, G is not monic, or the reciprocal has the wrong length.
Polynomial remainder(const PolynomialRing& ring, const Polynomial& h, const Polynomial& monic,
                     const Polynomial& monic_reciprocal);

/// RECIP(A) and RECIP(B) for the monic children A, of degree a, and B, of
/// degree b, of G = A B, from parent_reciprocal = RECIP(G):
/// RECIP(A) = floor(floor(RECIP(G) X^-b) B X^-b) and
/// RECIP(B) = floor(floor(RECIP(G) X^-a) A X^-a). This holds for any a and
/// b: X^(2a) / A = (X^(2a+2b) / G) B X^(-2b), and both the remainder of
/// RECIP(G) and the part dropped by the inner floor contribute only negative
/// powers of X. With a = b it is the identity that the chapter's Algorithm 2
/// uses. Throws std::invalid_argument when a child is not monic or has
/// degree 0, or the reciprocal has the wrong length.
std::pair<Polynomial, Polynomial> child_reciprocals(const PolynomialRing& ring, const Polynomial& parent_reciprocal,
                                                    const Polynomial& left, const Polynomial& right);

/// H(r) for every root r of the tree, in the order of the roots, by the
/// chapter's POLYEVAL: H is reduced modulo each node from the top of the
/// tree down, with the reciprocals passed down by child_reciprocals and the
/// remainders taken by remainder(). A leaf X - r leaves the constant H(r).
/// root_reciprocal must be RECIP of the tree's root, and H must have at most
/// as many coefficients as the root's degree. Throws std::invalid_argument
/// when H is too long.
std::vector<Words> evaluate_at_roots(const PolynomialRing& ring, const Polynomial& h, const ProductTree& tree,
                                     const Polynomial& root_reciprocal);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_POLYNOMIAL_ARITHMETIC_HPP
