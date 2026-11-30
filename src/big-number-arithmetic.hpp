/*
This file is part of Prime Capacitor
big-number-arithmetic.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Arithmetic on non-negative integers of any size held as vectors of
         64-bit words: addition, subtraction, comparison, shifts,
         multiplication by the schoolbook and Karatsuba methods, squares,
         division, greatest common divisors, inverses, integer roots, powers
         modulo a number, and conversions to and from Montgomery form.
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

#ifndef PRIME_CAPACITOR_BIG_NUMBER_ARITHMETIC_HPP
#define PRIME_CAPACITOR_BIG_NUMBER_ARITHMETIC_HPP

#include <cstddef>
#include <optional>
#include <vector>

#include "big-arithmetic.hpp"

namespace prime_capacitor::detail {

// Every function below works on natural numbers held as vectors of words,
// lowest word first. A normalized value has no zero word at the top, so zero
// is the empty vector. Every result is normalized, except the Montgomery
// values, which always have exactly as many words as the modulus. Inputs may
// carry zero words at the top; they are ignored. The functions that build a
// result allocate memory and throw std::bad_alloc when it runs out.

using Words = std::vector<Word>;

// ### Thresholds ###

/// Products whose shorter factor has at least this many words use the
/// Karatsuba method; smaller ones use the schoolbook method.
///
/// Measured on 2026-11-30 on an Intel Xeon processor with BMI2, ADX, and
/// AVX-512 IFMA, built with GCC 13.3 at -O3. Each threshold was timed on
/// balanced products of 15 sizes from 100 to 618 words (median of 21 runs
/// each), and the times were added up, once with the MULX, ADCX, and ADOX
/// loop and once with the portable loop (built with PRIME_CAPACITOR_NO_ADX).
/// Relative to the best threshold:
///
///   threshold:            16    24    28    32    40    48    64    96
///   MULX/ADCX/ADOX loop:  1.29  1.09  1.06  1.04  1.00  1.00  1.03  1.13
///   portable loop:        1.05  1.00  1.00  1.02  1.13  1.17  1.24  1.29
///
/// The schoolbook method alone took 2.40 and 2.04 times as long. The best
/// thresholds differ by loop, which the library picks at run time, so 32
/// keeps both within about 4 percent of their best.
inline constexpr std::size_t karatsuba_threshold_words = 32;

/// Squares of at least this many words use the Karatsuba method. A
/// schoolbook square does about half of the multiplications of a product, so
/// the best threshold is higher. Measured as above, on squares:
///
///   threshold:            32    40    48    56    64    80    96
///   MULX/ADCX/ADOX loop:  1.25  1.10  1.07  1.05  1.03  1.00  1.00
///   portable loop:        1.08  1.00  1.00  1.02  1.05  1.15  1.17
///
/// With 64, both stay within about 5 percent of their best.
inline constexpr std::size_t karatsuba_square_threshold_words = 64;

// ### Comparison, Addition, and Subtraction ###

/// Compares a and b: negative when a < b, 0 when equal, positive when a > b.
int compare(const Words& a, const Words& b) noexcept;

/// a + b.
Words add(const Words& a, const Words& b);

/// a - b. Throws std::domain_error when a < b, since the result would be
/// negative.
Words subtract(const Words& a, const Words& b);

// ### Shifts ###

/// a * 2^bits. Throws std::length_error when the result would need more
/// words than a vector can hold.
Words shift_left(const Words& a, std::size_t bits);

/// floor(a / 2^bits).
Words shift_right(const Words& a, std::size_t bits);

// ### Multiplication ###

/// a * b by the method taught in school. On x86-64 processors with BMI2 and
/// ADX, each row uses the MULX, ADCX, and ADOX loop in big-arithmetic.hpp.
Words multiply_schoolbook(const Words& a, const Words& b);

/// a * b by the Karatsuba method, which splits each factor in half and
/// replaces four half-size products with three. Parts with fewer than
/// threshold words are multiplied by the schoolbook method. When one factor
/// is longer, it is cut into pieces as long as the shorter factor. A
/// threshold below 2 counts as 2. The tests pass small thresholds so that
/// small numbers go through many levels of the method.
Words multiply_karatsuba(const Words& a, const Words& b, std::size_t threshold = karatsuba_threshold_words);

/// a * b, by whichever of the two methods above is faster for the sizes.
/// Passing the same vector for a and b gives its square by square().
Words multiply(const Words& a, const Words& b);

/// a^2 by the Karatsuba method on squares; parts with fewer than threshold
/// words use square_words. A threshold below 2 counts as 2.
Words square_karatsuba(const Words& a, std::size_t threshold = karatsuba_square_threshold_words);

/// a^2, by whichever method is faster for the size.
Words square(const Words& a);

// ### Division ###

struct DivisionResult {
    Words quotient;
    Words remainder;
};

/// The quotient floor(a / b) and the remainder a - quotient * b, which is
/// below b. Uses Knuth's algorithm D (The Art of Computer Programming,
/// volume 2, section 4.3.1), with a 128-by-64-bit division written in
/// portable code. Throws std::domain_error when b is zero.
DivisionResult divide(const Words& a, const Words& b);

/// Divides a by divisor in place, leaving the normalized quotient in a, and
/// returns the remainder. Throws std::domain_error when divisor is zero.
Word divide_by_word(Words& a, Word divisor);

// ### Greatest Common Divisor and Inverses ###

/// The greatest common divisor of a and b, by Lehmer's method: the
/// quotients of many steps of Euclid's algorithm are found from the leading
/// 60 bits of the numbers, then applied to the whole numbers at once.
/// gcd(0, 0) is 0.
Words gcd(const Words& a, const Words& b);

/// The x from 0 to modulus - 1 with a * x = 1 modulo modulus, or no value
/// when gcd(a, modulus) is not 1. The inverse modulo 1 is 0. Throws
/// std::domain_error when modulus is zero.
std::optional<Words> inverse_modulo(const Words& a, const Words& modulus);

// ### Roots ###

/// floor(sqrt(a)).
Words integer_square_root(const Words& a);

/// floor(a^(1/k)), the largest x with x^k <= a. Throws std::domain_error
/// when k is 0.
Words integer_root(const Words& a, unsigned k);

// ### Powers Modulo a Number ###

/// base^exponent modulo modulus, for any modulus of 1 or more. 0^0 is 1, so
/// the result for exponent 0 is 1 modulo modulus. Odd moduli of 3 or more
/// use Montgomery multiplication. Throws std::domain_error when modulus is
/// zero.
Words power_modulo(const Words& base, const Words& exponent, const Words& modulus);

// ### Montgomery Form ###

// For an odd modulus n of k words, R = 2^(64 * k). The Montgomery form of x
// is x * R mod n. These values have exactly k words and are below n.

/// The Montgomery form of value mod n, as k words.
Words to_montgomery(const BigMontgomery& modulus, const Words& value);

/// The normalized value whose Montgomery form is the k words at value.
Words from_montgomery(const BigMontgomery& modulus, const Word* value);

/// result = a + b mod n, for k-word values below n. result may be the same
/// array as a or b. Works the same on plain values and Montgomery forms.
void add_modulo(const BigMontgomery& modulus, const Word* a, const Word* b, Word* result) noexcept;

/// result = a - b mod n, for k-word values below n. result may be the same
/// array as a or b. Works the same on plain values and Montgomery forms.
void subtract_modulo(const BigMontgomery& modulus, const Word* a, const Word* b, Word* result) noexcept;

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIG_NUMBER_ARITHMETIC_HPP
