/*
This file is part of Prime Capacitor
special-forms.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-19
Summary: Internal interface of the exact tests for large numbers of two
         special forms: Mersenne numbers 2^p - 1 (the Lucas-Lehmer test) and
         Proth numbers k * 2^m + 1 (Proth's theorem, which includes Pepin's
         test of Fermat numbers), and of the arithmetic modulo a Mersenne
         number.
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

#ifndef PRIME_CAPACITOR_SPECIAL_FORMS_HPP
#define PRIME_CAPACITOR_SPECIAL_FORMS_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "big-arithmetic.hpp"

namespace prime_capacitor::detail {

/// The operations modulo one Mersenne number M = 2^p - 1, on values of
/// ceil(p / 64) words from 0 to M - 1. p must be at least 65. The
/// Lucas-Lehmer test uses them.
class MersenneModulus {
public:
    explicit MersenneModulus(std::size_t exponent);

    /// The number of words in each value: ceil(p / 64).
    std::size_t size() const noexcept { return count_; }

    /// value = product mod M, where product has 2 * size() words and is below
    /// 2^(2p). The result is from 0 to M - 1. product and value must not
    /// overlap.
    void reduce(const Word* product, Word* value) const noexcept;

    /// value = value - 2 mod M, for value from 0 to M - 1.
    void subtract_two(Word* value) const noexcept;

private:
    /// True when value equals M.
    bool is_modulus(const Word* value) const noexcept;

    std::size_t exponent_;
    std::size_t count_;
    Word top_mask_; // The bits of the top word that lie below bit p.
};

// Each function below answers only when it can prove the answer, and returns
// no value otherwise. Each one checks the form of the number itself, so a
// number of any other form gets no value and never a wrong answer. None of the
// proofs needs the Riemann hypothesis. The functions are safe to call from
// several threads at once.

/// Decides a Mersenne number n = 2^p - 1 of at least 2^64, given as count
/// words with a nonzero top word. Returns no value when n is below 2^64 or
/// has a bit that is not set.
///
/// When p is composite, n is composite. When p is prime, the Lucas-Lehmer test
/// decides n: it costs p - 2 squarings of a p-bit number, so the time grows
/// with p^3 below about 6,100 bits and with p^2.6 above it, where the
/// Karatsuba square takes over. 2^44497 - 1 takes about 2.4 seconds on one
/// core.
std::optional<bool> decide_mersenne_number(const Word* words, std::size_t count);

/// Decides a number n = k * 2^m + 1 of at least 2^64, with k odd and
/// k < 2^(2m), given as count words with a nonzero top word. A k below 2^m
/// makes n a Proth number, which Proth's theorem settles outright; between
/// 2^m and 2^(2m) the same power leaves exactly one factorization to rule
/// out, and a check on k mod 2^m and k div 2^m does that. Returns no value
/// when n is below 2^64 or not of that form, and also in the rare case that
/// no base a with Jacobi symbol (a/n) = -1 is found below the search limit;
/// the caller then uses another test.
///
/// The test costs one modular exponentiation, about as much as one base of
/// the bounded-base test. Fermat numbers 2^(2^j) + 1 are Proth numbers with
/// k = 1, and for them this is Pepin's test.
std::optional<bool> decide_proth_number(const Word* words, std::size_t count);

/// The size from which the Proth power uses the large-modulus arithmetic
/// rather than the schoolbook Montgomery arithmetic.
///
/// The two were timed on this project's reference machine, an Intel Xeon with
/// BMI2, ADX and AVX-512 IFMA, built with GCC 13.3, by squaring in a loop as
/// the Proth power does. The schoolbook class squares in place, while the
/// large-modulus class returns a new value each time, and that allocation is
/// what moves the crossover above the one that power_modulo uses. Time with
/// the schoolbook class divided by time with the large-modulus class:
///
///   words:   256   288   320   352   384   448   512
///   ratio:  0.96  1.01  1.09  1.13  1.19  1.28  1.24
///
/// From 320 words, which is 20,480 bits, the large-modulus arithmetic is
/// clearly ahead, so that is where the Proth power changes over.
inline constexpr std::size_t proth_large_modulus_threshold_words = 320;

/// base^((n - 1) / 2) = -1 modulo n, for a Proth-shaped n given as count
/// words with n - 1 = k * 2^m and k of k_bits bits.
///
/// use_large_modulus picks the arithmetic instead of the size doing it, which
/// only the tests use, so that the two can be compared on numbers small
/// enough to run quickly. Both compute the same value.
bool power_is_minus_one(const Word* words, std::size_t count, const std::vector<Word>& n_minus_one, std::size_t m,
                        std::size_t k_bits, std::uint32_t base, bool use_large_modulus);

/// Tries decide_mersenne_number and then decide_proth_number. Returns the
/// first answer, or no value when neither form applies.
std::optional<bool> decide_special_form(const std::vector<Word>& n);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_SPECIAL_FORMS_HPP
