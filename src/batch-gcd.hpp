/*
This file is part of Prime Capacitor
batch-gcd.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-06
Summary: Internal batch greatest common divisors for the public key audit: a
         product tree of many numbers, a remainder tree that reduces the
         product modulo the square of each number, and the reciprocal and
         Barrett remainder that the remainder tree uses for large divisors.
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

#ifndef PRIME_CAPACITOR_BATCH_GCD_HPP
#define PRIME_CAPACITOR_BATCH_GCD_HPP

#include <cstddef>
#include <vector>

#include "big-number-arithmetic.hpp"

namespace prime_capacitor::detail {

// Every function below works on natural numbers held as detail::Words, lowest
// word first, and returns normalized values. Words have no capacity limit, so
// the product of a whole list of moduli fits even when it is far larger than
// a BigInteger. The functions allocate memory and throw std::bad_alloc when
// it runs out.

// ### Thresholds ###

/// Divisors of fewer words than this use detail::divide for both the
/// reciprocal and the remainder; larger ones use Newton's method and
/// Barrett's method. The time of detail::divide grows with the length of the
/// divisor times the length of the quotient, while the time of the other two
/// grows with the time of a Karatsuba product.
///
/// Measured on 2026-11-30 on one core of an Intel Xeon processor with BMI2,
/// ADX, and AVX-512 IFMA, built with GCC 13.3 at -O3: the time of
/// reciprocal_of followed by remainder_by_reciprocal, median of 7 runs, for
/// random d and an x of 2 * size - 1 words (one Barrett step), in
/// microseconds, by threshold:
///
///   d words:          96    128    192    256    512   1024   2048   4096
///   threshold 64:     24     41     72    124    379   1160   3539  10660
///   threshold 128:    23     38     67    119    378   1275   3503  11080
///   threshold 256:    23     41     88    115    369   1206   3512  10470
///   detail::divide:   23     41     88    154    572   2280   8944  35530
///
/// An x of 2 * size + size / 4 words, which takes the reduction from the
/// top, gave the same picture. Below 128 words the methods take about the
/// same time, and from 128 words on Newton's and Barrett's methods are
/// faster, by 4 times at 4,096 words. 128 is within about 10 percent of the
/// best threshold at every size measured.
inline constexpr std::size_t reciprocal_threshold_words = 128;

// ### Reciprocals and Remainders ###

/// floor(2^(2k) / d), where k is the bit length of d, and d is not zero. The
/// result has k + 1 bits at most, and exactly k + 1 bits when d is a power of
/// two.
///
/// Divisors of fewer than threshold words use detail::divide. Larger ones use
/// Newton's method with doubling precision: the reciprocal of the top
/// ceil(k / 2) + 32 bits of d, found by the same function, gives an estimate
/// that one Newton step makes good to about k bits, and the estimate is then
/// corrected one unit at a time until d * R <= 2^(2k) < d * (R + 1). Throws
/// std::domain_error when d is zero, and InternalError if more than 8
/// corrections are needed, which would mean a defect in the library. The
/// tests pass small thresholds to reach the Newton steps with small numbers.
Words reciprocal_of(const Words& d, std::size_t threshold = reciprocal_threshold_words);

/// x mod d, given reciprocal = reciprocal_of(d), for d not zero.
///
/// Divisors of fewer than threshold words use detail::divide. For larger
/// ones, an x below 2^(2k), where k is the bit length of d, takes one step of
/// Barrett's method with base 2 (Menezes, van Oorschot, and Vanstone,
/// Handbook of Applied Cryptography, CRC Press, 1996, section 14.3.3,
/// Algorithm 14.42, https://cacr.uwaterloo.ca/hac/about/chap14.pdf): by Fact
/// 14.43 the quotient estimate floor(floor(x / 2^(k - 1)) * R / 2^(k + 1)) is
/// never above the true quotient and at most 2 below it, so at most two
/// subtractions of d finish the remainder. The remainder is formed as
/// x minus the estimate times d in full, so the condition b > 3 that Note
/// 14.44 (ii) needs for the shortcut of step 2 does not apply. A
/// larger x is reduced from the top, k bits at a time, with one Barrett step
/// on each piece, so every value that a step sees is below 2^(2k). Throws
/// std::domain_error when d is zero, and InternalError if a step would need a
/// third subtraction or the reciprocal does not match d, which would mean a
/// defect in the library.
Words remainder_by_reciprocal(const Words& x, const Words& d, const Words& reciprocal,
                              std::size_t threshold = reciprocal_threshold_words);

// ### Batch Greatest Common Divisors ###

/// For each values[i], the greatest common divisor of values[i] and the
/// product of all the other values, by Algorithm 1 of Heninger, Durumeric,
/// Wustrow, and Halderman, "Mining Your Ps and Qs: Detection of Widespread
/// Weak Keys in Network Devices", USENIX Security 2012, section 3.3
/// (extended version, https://factorable.net/weakkeys12.extended.pdf): the
/// product P of all values by a product tree, z_i = P mod values[i]^2 by a
/// remainder tree, and the answer gcd(values[i], z_i / values[i]). The
/// method is due to Bernstein, as that paper notes.
///
/// The values are sorted by bit length before the tree is built, so that the
/// two children of each node have similar sizes. A node without a partner on
/// its level is copied to the level above unchanged and keeps its parent's
/// remainder. Every level of the product tree is kept until the remainder
/// tree reaches it, and each level of remainders is freed once the level
/// below is done. A node whose parent's remainder is already below the
/// square of the node, as for the larger child of the root, skips its
/// reciprocal.
///
/// Every value must be at least 1 (std::invalid_argument for 0). The answers
/// are in the order of the values. One value gives 1, and an empty list
/// gives an empty list. Two equal values give each other themselves, and a
/// value that shares each of its primes with a different value gives the
/// value itself, as that paper notes. Throws InternalError if a remainder at
/// a leaf is not a multiple of its value, which would mean a defect in the
/// library.
std::vector<Words> batch_gcd_words(const std::vector<Words>& values);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BATCH_GCD_HPP
