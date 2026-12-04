/*
This file is part of Prime Capacitor
cyclotomic-ring.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Internal interface for arithmetic in the ring Z[zeta_{p^k}]/(n),
         the ring of the Jacobi sum tests of APR-CL: products and squares
         with lazy reduction and with plain Montgomery products, the
         automorphisms sigma_x, powers, and the search for a root of unity.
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

#ifndef PRIME_CAPACITOR_CYCLOTOMIC_RING_HPP
#define PRIME_CAPACITOR_CYCLOTOMIC_RING_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "big-arithmetic.hpp"
#include "big-number-arithmetic.hpp"
#include "jacobi-sums.hpp"

namespace prime_capacitor::detail {

/// The Montgomery arithmetic that CyclotomicRing needs for an odd n of k
/// words: a BigMontgomery for n written with k + 1 words, the top one zero,
/// so that R = 2^(64 (k + 1)) is at least 2^64 * n. n must be odd and at least
/// 3. Throws std::invalid_argument otherwise.
BigMontgomery make_ring_modulus(const Words& n);

/// Arithmetic in Z[zeta]/(n) with zeta a primitive p^k-th root of unity,
/// for an odd n. An element has phi(p^k) coefficients, as described in
/// jacobi-sums.hpp, and each coefficient is a residue modulo n in Montgomery
/// form with the k + 1 words of the modulus from make_ring_modulus.
///
/// An element is a vector of phi(p^k) * (k + 1) words, coefficient after
/// coefficient. Every coefficient passed in or returned is below n.
///
/// The object keeps working memory and refers to the modulus, so it must not
/// be used by two threads at once, and the modulus must outlive it.
class CyclotomicRing {
public:
    using Element = std::vector<Word>;

    /// Prepares the ring for p^k, where p is a prime and p^k is from 2 to 64,
    /// on the modulus from make_ring_modulus. Throws std::invalid_argument
    /// otherwise.
    CyclotomicRing(std::uint64_t p, unsigned k, const BigMontgomery& modulus);

    std::uint64_t prime() const noexcept { return prime_; }
    unsigned exponent() const noexcept { return exponent_; }

    /// p^k, the order of zeta.
    std::size_t order() const noexcept { return order_; }

    /// phi(p^k), the number of coefficients of an element.
    std::size_t degree() const noexcept { return degree_; }

    /// The words of one coefficient: the words of n plus one.
    std::size_t coefficient_words() const noexcept { return words_; }

    /// The element 0.
    Element zero() const;

    /// The element 1.
    Element one() const;

    /// The element with these small integer coefficients, reduced modulo n.
    /// coefficients must have degree() entries.
    Element from_integers(const SmallCyclotomic& coefficients) const;

    /// result = a * b. result may be the same vector as a or b.
    ///
    /// Each coefficient of the product is a sum of products a_i * b_j, some
    /// added and some subtracted because of the reduction modulo the
    /// cyclotomic polynomial. The products of each sum are added up in a
    /// total of 2(k + 1) words without any reduction. For c below phi, the
    /// coefficient is total(c) + C - total(phi + (c mod p^(k - 1))), with
    /// C = 4 * phi * n^2, which is 0 modulo n and at least every total, so the
    /// value is never negative and is below 8 * phi * n^2, far below n * R.
    /// One Montgomery reduction (reduce_wide) per coefficient then gives the
    /// result: phi reductions instead of the phi^2 of multiply_reference.
    ///
    /// For an even phi of 4 or more, the totals come from three products of
    /// halves (the method of Karatsuba): with a = a0 + x^h a1 and
    /// b = b0 + x^h b1, h = phi / 2, the product is a0 b0 + x^(2h) a1 b1 +
    /// x^h ((a0 + a1)(b0 + b1) - a0 b0 - a1 b1). The sums a0 + a1 and b0 + b1
    /// are reduced modulo n, so the middle term is right modulo n, and 2h n^2
    /// is added to it so that it stays positive. This takes 3 h^2 products
    /// of coefficients instead of 4 h^2.
    void multiply(const Element& a, const Element& b, Element& result) const;

    /// result = a * a, as multiply does, but with each product a_i * a_j for
    /// i different from j computed once and doubled, and with the three
    /// squares of halves for an even phi of 4 or more. result may be the
    /// same vector as a.
    void square(const Element& a, Element& result) const;

    /// result = a * b with one Montgomery product for each pair of
    /// coefficients and additions and subtractions modulo n. It is slower than
    /// multiply and shares none of its sums, so the check of a composite
    /// answer and the tests use it to confirm multiply and square.
    void multiply_reference(const Element& a, const Element& b, Element& result) const;

    /// sigma_x^(-1)(a), where sigma_x maps zeta to zeta^x and x has no factor
    /// p, as in (6.1) of Cohen and A. K. Lenstra (1987).
    Element inverse_automorphism(const Element& a, std::uint64_t x) const;

    /// base^exponent by the 2^m-ary method of Cohen and A. K. Lenstra (1987),
    /// Remark 3.6, with m = 5: the odd powers base^1, base^3, ..., base^31 are
    /// computed first, and then each group of 5 exponent bits costs 5 squares
    /// and at most one product. With reference true, every product and
    /// square uses multiply_reference.
    Element power(const Element& base, const Words& exponent, bool reference) const;

    /// The h from 0 to p^k - 1 with a = zeta^h, or no value when a is not a
    /// power of zeta. Each power of zeta is a fixed pattern of coefficients
    /// 0, 1 and -1, which is compared with a.
    std::optional<std::uint64_t> root_of_unity_exponent(const Element& a) const;

private:
    /// sum[0 .. 2(k + 1)) += a * b, for coefficients a and b, which have k
    /// significant words.
    void accumulate_product(Word* sum, const Word* a, const Word* b) const noexcept;

    /// sum[0 .. 2(k + 1)) += value[0 .. 2k).
    void accumulate_wide(Word* sum, const Word* value) const noexcept;

    /// sum[0 .. 2(k + 1)) += value[0 .. 2(k + 1)).
    void accumulate_total(Word* sum, const Word* value) const noexcept;

    /// totals[0 .. 2 length - 1), each of 2(k + 1) words, = the totals of
    /// the product of the polynomials a and b of length coefficients each,
    /// without any reduction.
    void linear_product(const Word* a, const Word* b, std::size_t length, Word* totals) const noexcept;

    /// The same for a * a, with each product of two different coefficients
    /// computed once and doubled.
    void linear_square(const Word* a, std::size_t length, Word* totals) const noexcept;

    /// sum[c] = a[c] + a[c + h] mod n for c below h = phi / 2.
    void add_halves(const Word* a, Word* sum) const noexcept;

    /// Fills the totals from the three products of halves of multiply.
    void combine_halves(const Word* low, const Word* high, const Word* middle) const noexcept;

    /// Writes coefficient c of the result from the totals: the total of
    /// position c, plus C, minus the total of position phi + (c mod p^(k - 1)),
    /// reduced modulo n.
    void reduce_totals(Word* result) const noexcept;

    std::uint64_t prime_;
    unsigned exponent_;
    std::size_t order_;
    std::size_t degree_;
    std::size_t step_;  // p^(k - 1).
    std::size_t words_; // k + 1, the words of each coefficient.
    const BigMontgomery& modulus_;
    bool use_row_kernel_;
    bool use_halves_;                // True for an even phi of 4 or more.
    Words offset_;                   // C = 4 * phi * n^2, in 2(k + 1) words.
    Words middle_offset_;            // 2h * n^2 for the middle term of the halves.
    mutable Words parts_;            // The three products of halves, as totals.
    mutable Words sums_;             // The sums of the halves of the factors.
    Words radix_squared_;            // R^2 mod n, for conversions to Montgomery form.
    std::vector<std::int8_t> roots_; // Coefficient c of zeta^h at h * phi + c.
    mutable Words totals_;           // One total of 2(k + 1) words for each power of zeta.
    mutable Words scratch_;          // Working memory for one product or one sum.
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_CYCLOTOMIC_RING_HPP
