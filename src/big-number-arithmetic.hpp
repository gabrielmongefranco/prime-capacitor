/*
This file is part of Prime Capacitor
big-number-arithmetic.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-19
Summary: Arithmetic on non-negative integers of any size held as vectors of
         64-bit words: addition, subtraction, comparison, shifts,
         multiplication by the schoolbook and Karatsuba methods, squares,
         division, greatest common divisors, inverses, integer roots, powers
         modulo a number, conversions to and from Montgomery form, and
         Montgomery arithmetic for large moduli.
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

/// The size from which a repeated square of the same number, such as the one
/// in the Lucas-Lehmer recurrence, is faster with the Karatsuba method than
/// with the schoolbook square. This is a separate decision from the
/// threshold above, which says where the recursion stops once the method is
/// in use.
///
/// Measured on 2026-12-19 on an Intel Xeon processor with BMI2, ADX, and
/// AVX-512 IFMA, built with GCC 13.3 at -O2, as the best of three passes over
/// sizes from 48 to 512 words. Karatsuba divided by schoolbook:
///
///   words:            48    56    64    72    80    96   128   256   512
///   MULX/ADCX/ADOX:  0.98  0.99  0.91  0.94  0.97  1.04  1.09  1.31  1.70
///   portable loop:   1.00  1.00  1.23  1.24  1.23  1.12  1.34  1.54  2.00
///
/// The two loops cross over at different sizes, and the library picks the
/// loop at run time, so each gets its own threshold and no exponent is made
/// slower.
inline constexpr std::size_t repeated_square_karatsuba_threshold_rows = 96;
inline constexpr std::size_t repeated_square_karatsuba_threshold_portable = 64;

/// Divisions whose divisor and quotient both have at least this many words
/// use divide_recursive; smaller ones use Knuth's algorithm D alone.
///
/// Measured on 2026-11-30 on an Intel Xeon processor with BMI2, ADX, and
/// AVX-512 IFMA, built with GCC 13.3 at -O3. Each threshold was timed on
/// divisions of 2n by n words and of 3n by n words for 20 sizes n from 50
/// to 32,768 words (median of 5 runs each), once with the MULX, ADCX, and
/// ADOX loop and once with the portable loop. Each time was divided by the
/// best time for its division, and the ratios were averaged:
///
///   threshold:            32     48     64     96     128    192
///   MULX/ADCX/ADOX loop:  1.009  1.002  1.010  1.021  1.054  1.094
///   portable loop:        1.020  1.015  1.022  1.014  1.029  1.064
///
/// With 48, both stay within 2 percent of their best. With the MULX loop,
/// the division of 2n by n words took 0.6 of the time of Knuth's
/// algorithm D alone at 200 words, 0.45 at 400 words, and 0.18 at 3,200
/// words.
inline constexpr std::size_t recursive_division_threshold_words = 48;

/// Odd moduli of at least this many words use LargeMontgomery in
/// power_modulo; smaller ones use BigMontgomery from big-arithmetic.hpp.
///
/// Measured on 2026-11-30 on an Intel Xeon processor with BMI2, ADX, and
/// AVX-512 IFMA, built with GCC 13.3 at -O3. For a random odd modulus of
/// each size, one product and one square in Montgomery form were timed
/// (median of 5 runs) with each class, once with the MULX, ADCX, and ADOX
/// loop and once with the portable loop. The time with LargeMontgomery
/// divided by the time with BigMontgomery:
///
///   words:                128   160   192   256   384   512
///   MULX/ADCX/ADOX loop:  1.24  1.07  0.99  0.93  0.77  0.70
///   portable loop:        1.00  0.94  0.90  0.82  0.71  0.65
///
/// From 192 words on, LargeMontgomery is at least as fast with both loops.
inline constexpr std::size_t large_montgomery_threshold_words = 192;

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

/// The words of working memory that square_into needs to square a number of
/// count words at this threshold.
std::size_t square_scratch_words(std::size_t count, std::size_t threshold) noexcept;

/// product[0 .. 2 * count) = a^2, for a of count words with no leading zero
/// words required. scratch must have square_scratch_words(count, threshold)
/// words, and use_row_kernel selects the multiplication loop, as
/// row_kernel_available() reports it. Squares of fewer than threshold words
/// use the schoolbook method. This allocates nothing, so a caller that
/// squares the same size over and over can keep one buffer.
void square_into(const Word* a, std::size_t count, Word* product, Word* scratch, std::size_t threshold,
                 bool use_row_kernel) noexcept;

/// a^2, by whichever method is faster for the size.
Words square(const Words& a);

// ### Arithmetic Modulo a Power of 2 ###

/// a mod 2^bits: the low bits of a, normalized.
Words truncate_to_bits(const Words& a, std::size_t bits);

/// a * b mod 2^bits, from a product of a and b cut to their low bits.
Words multiply_modulo_power_of_two(const Words& a, const Words& b, std::size_t bits);

/// (a - b) mod 2^bits, from 0 to 2^bits - 1.
Words subtract_modulo_power_of_two(const Words& a, const Words& b, std::size_t bits);

/// The q from 0 to 2^bits - 1 with q * odd_divisor = value (mod 2^bits),
/// found one word at a time from the bottom with the inverse of the divisor
/// modulo 2^64. Throws std::domain_error when odd_divisor is even.
Words divide_exactly_modulo_power_of_two(const Words& value, Word odd_divisor, std::size_t bits);

// ### Division ###

struct DivisionResult {
    Words quotient;
    Words remainder;
};

/// The quotient floor(a / b) and the remainder a - quotient * b, which is
/// below b. Throws std::domain_error when b is zero.
///
/// A one-word b uses divide_by_word. When b and the quotient (the words of
/// a minus the words of b, plus 1) both have at least
/// recursive_division_threshold_words words, the division runs in
/// divide_recursive. Every other division uses Knuth's algorithm D (The Art
/// of Computer Programming, volume 2, section 4.3.1), with a 128-by-64-bit
/// division written in portable code, so the many divisions with short
/// quotients, such as the steps of Euclid's algorithm, need no extra copies.
DivisionResult divide(const Words& a, const Words& b);

/// The same quotient and remainder as divide, by divide-and-conquer
/// division: Algorithm 1.8 (RecursiveDivRem) of R. P. Brent and
/// P. Zimmermann, "Modern Computer Arithmetic", Cambridge University Press,
/// 2010, version 0.5.9 of 7 October 2010, section 1.4.3,
/// https://members.loria.fr/PZimmermann/mca/mca-cup-0.5.9.pdf
///
/// Both numbers are first shifted left until the top bit of b is set, as
/// Algorithm 1.8 needs, and the remainder is shifted back at the end. When
/// the quotient is longer than b, the quotient is found one block of the
/// size of b at a time, from the top, as in Algorithm 1.9
/// (UnbalancedDivision) of the same section. Algorithm 1.8 finds the top
/// half of each quotient from the top half of the divisor, corrects it with
/// one product, then does the same for the bottom half. When the quotient
/// is shorter than the divisor by more than one word, the quotient comes
/// from the top words of both numbers alone and is corrected with one
/// product, so the time does not grow with the size of the divisor times
/// the size of the quotient. Any division whose quotient has fewer than
/// threshold words uses Knuth's algorithm D. With Karatsuba products, a
/// division of 2n words by n words costs about two products of n words
/// (Theorem 1.4 of the same section).
///
/// A threshold below 2 counts as 2. The tests pass small thresholds so that
/// small numbers go through many levels of the method. Throws
/// std::domain_error when b is zero.
DivisionResult divide_recursive(const Words& a, const Words& b,
                                std::size_t threshold = recursive_division_threshold_words);

/// Divides a by divisor in place, leaving the normalized quotient in a, and
/// returns the remainder. Throws std::domain_error when divisor is zero.
Word divide_by_word(Words& a, Word divisor);

// ### Greatest Common Divisor and Inverses ###

// TODO: Add a subquadratic greatest common divisor and inverse, such as the
// half-gcd method of Modern Computer Arithmetic, section 1.6.3. The time of
// Lehmer's method grows with the square of the size of the numbers.

/// The greatest common divisor of a and b, by Lehmer's method: the
/// quotients of many steps of Euclid's algorithm are found from the leading
/// 60 bits of the numbers and gathered into a 2-by-2 matrix of one-word
/// numbers. Each matrix is then applied to both whole numbers in one pass
/// that writes the new numbers over the old ones, with no new memory.
/// gcd(0, 0) is 0.
Words gcd(const Words& a, const Words& b);

/// The x from 0 to modulus - 1 with a * x = 1 modulo modulus, or no value
/// when gcd(a, modulus) is not 1. The inverse modulo 1 is 0. Throws
/// std::domain_error when modulus is zero.
///
/// a is reduced modulo modulus first. An odd modulus uses Lehmer's method,
/// as gcd does, and keeps the cofactors. A modulus 2^s uses
/// inverse_modulo_power_of_two. A modulus 2^s * m with m odd and above 1
/// combines the inverse modulo m from Lehmer's method with the inverse
/// modulo 2^s, as power_modulo combines its two parts. Every inverse is
/// checked by one product and one division before it is returned; a failed
/// check throws InternalError.
std::optional<Words> inverse_modulo(const Words& a, const Words& modulus);

/// The inverse of odd_value modulo 2^bits, from 0 to 2^bits - 1, by
/// Newton's iteration x <- x + x * (1 - odd_value * x), which doubles the
/// number of correct low bits each time (Modern Computer Arithmetic,
/// section 2.5, equation (2.3)). It starts from the inverse modulo 2^64.
/// The time is a small multiple of one product of numbers of the given
/// size. bits = 0 gives 0, since every number is 0 modulo 1. Throws
/// std::domain_error when odd_value is even.
Words inverse_modulo_power_of_two(const Words& odd_value, std::size_t bits);

// ### Roots ###

/// floor(sqrt(a)).
Words integer_square_root(const Words& a);

/// floor(a^(1/k)), the largest x with x^k <= a. Throws std::domain_error
/// when k is 0.
///
/// Uses Newton's method from a start above the root, found from the root
/// of the top bits of a, so only the last few steps run at full size. Each
/// step costs one division, which divide makes fast for large numbers.
/// Newton's method stops at a value x with x^k <= a, because its last step
/// gives floor(a / x^(k - 1)) >= x. For a above 64 bits and k below the bit
/// length of a, the result is then checked by a < (x + 1)^k, which fails
/// only if the start was below the root; a failed check throws
/// InternalError. Smaller cases use the one-word integer_root, or return 1
/// when k is at least the bit length of a, without this check.
Words integer_root(const Words& a, unsigned k);

// ### Powers Modulo a Number ###

/// base^exponent modulo modulus, for any modulus of 1 or more. 0^0 is 1, so
/// the result for exponent 0 is 1 modulo modulus. Throws std::domain_error
/// when modulus is zero.
///
/// An odd modulus of 3 or more uses Montgomery multiplication with a fixed
/// window of exponent bits: BigMontgomery below
/// large_montgomery_threshold_words words and LargeMontgomery from there
/// on. An even modulus 2^s * m with m odd is split into two parts:
/// x1 = base^exponent mod m by the odd path above and
/// x2 = base^exponent mod 2^s by power_modulo_power_of_two. They are joined
/// by the Chinese remainder theorem as
/// x = x1 + m * (((x2 - x1) * m^-1) mod 2^s), with m^-1 modulo 2^s from
/// inverse_modulo_power_of_two. Then x < 2^s * m, x = x1 (mod m), and
/// x = x2 (mod 2^s). The result is checked against both parts; a failed
/// check throws InternalError.
Words power_modulo(const Words& base, const Words& exponent, const Words& modulus);

/// base^exponent modulo 2^bits, from 0 to 2^bits - 1, by squaring and
/// multiplying with every product cut to its low bits. An exponent of 0
/// gives 1 modulo 2^bits. bits = 0 gives 0, since every number is 0 modulo
/// 1.
Words power_modulo_power_of_two(const Words& base, const Words& exponent, std::size_t bits);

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

// ### Montgomery Arithmetic for Large Moduli ###

/// Montgomery arithmetic for an odd modulus n of k words, with
/// R = 2^(64 * k), on normalized values below n. The Montgomery form of x
/// is x * R mod n.
///
/// Each product uses multiply() or square(), which use the Karatsuba method
/// for large numbers, and each reduction is Algorithm 2.7 (FastREDC) of
/// Modern Computer Arithmetic, section 2.4.2, with the giant base R: for a
/// product C, Q = mu * C mod R with mu = -1/n mod R, and T = (C + Q * n) / R,
/// which is exact. Algorithm 2.7 only promises T < 2R. Here both factors are
/// below n, so C < n^2 and T < (n^2 + R * n) / R < 2n, and one subtraction
/// of n when T is n or more gives the reduced value. Each product with its
/// reduction is three products of k words, which is faster than the
/// schoolbook product and reduction of BigMontgomery for large moduli (see
/// large_montgomery_threshold_words).
class LargeMontgomery {
public:
    /// Prepares the constants for odd_modulus: mu from
    /// inverse_modulo_power_of_two and R mod n from one division. Throws
    /// std::domain_error when the modulus is even or below 3.
    explicit LargeMontgomery(const Words& odd_modulus);

    /// The number of words k of the modulus.
    std::size_t size() const noexcept { return modulus_.size(); }

    /// The modulus n, normalized.
    const Words& modulus() const noexcept { return modulus_; }

    /// The Montgomery form of 1, which is R mod n.
    const Words& one() const noexcept { return one_; }

    /// The Montgomery form of value mod n, for any value.
    Words to_montgomery(const Words& value) const;

    /// The value whose Montgomery form is value, which must be below n.
    Words from_montgomery(const Words& value) const;

    /// a * b / R mod n, for a and b below n.
    Words multiply(const Words& a, const Words& b) const;

    /// a * a / R mod n, for a below n.
    Words square(const Words& a) const;

private:
    /// T = (product + (mu * product mod R) * n) / R, reduced below n, for a
    /// product below n^2.
    Words reduce(const Words& product) const;

    Words modulus_;
    Words negative_inverse_; // mu = -1/n mod R.
    Words one_;              // R mod n.
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIG_NUMBER_ARITHMETIC_HPP
