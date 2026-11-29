/*
This file is part of Prime Capacitor
big-arithmetic.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Arithmetic on numbers stored as arrays of 64-bit words, lowest word
         first: carries, comparison, small remainders, and Montgomery
         multiplication modulo a large odd number.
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

#ifndef PRIME_CAPACITOR_BIG_ARITHMETIC_HPP
#define PRIME_CAPACITOR_BIG_ARITHMETIC_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "bit-operations.hpp"
#include "montgomery.hpp"

namespace prime_capacitor::detail {

using Word = std::uint64_t;

// ### Word Arithmetic ###

/// a + b + carry. carry must be 0 or 1 and receives the carry out, 0 or 1.
inline Word add_with_carry(Word a, Word b, Word& carry) noexcept {
    const Word partial = a + carry;
    const Word carry_in = static_cast<Word>(partial < carry);
    const Word sum = partial + b;
    carry = carry_in + static_cast<Word>(sum < b);
    return sum;
}

/// a - b - borrow. borrow must be 0 or 1 and receives the borrow out, 0 or 1.
inline Word subtract_with_borrow(Word a, Word b, Word& borrow) noexcept {
    const Word difference = a - b;
    const Word borrow_out = static_cast<Word>(a < b);
    const Word result = difference - borrow;
    borrow = borrow_out + static_cast<Word>(difference < borrow);
    return result;
}

/// a * b + c + d, returned as a low word with the high word in high. The sum
/// always fits in 128 bits, because (2^64 - 1)^2 + 2 * (2^64 - 1) = 2^128 - 1.
inline Word multiply_add(Word a, Word b, Word c, Word d, Word& high) noexcept {
#if defined(PRIME_CAPACITOR_MULTIPLY_INT128)
    // With a 128-bit type the compiler can use the carry flag directly.
    const UnsignedInt128 sum = static_cast<UnsignedInt128>(a) * b + c + d;
    high = static_cast<Word>(sum >> 64);
    return static_cast<Word>(sum);
#else
    const Product128 product = multiply_full(a, b);
    Word low = product.low + c;
    Word carry = static_cast<Word>(low < c);
    low += d;
    carry += static_cast<Word>(low < d);
    high = product.high + carry;
    return low;
#endif
}

// ### Arrays of Words ###

/// Compares a and b, which both have count words: negative, 0, or positive.
inline int compare_words(const Word* a, const Word* b, std::size_t count) noexcept {
    for (std::size_t i = count; i-- > 0;) {
        if (a[i] != b[i]) {
            return a[i] < b[i] ? -1 : 1;
        }
    }
    return 0;
}

/// a -= b over count words. Returns the borrow out of the top word.
inline Word subtract_words(Word* a, const Word* b, std::size_t count) noexcept {
    Word borrow = 0;
    for (std::size_t i = 0; i < count; ++i) {
        a[i] = subtract_with_borrow(a[i], b[i], borrow);
    }
    return borrow;
}

/// The number of bits needed to write the value of count words in binary.
inline std::size_t bit_length_of_words(const Word* words, std::size_t count) noexcept {
    for (std::size_t i = count; i-- > 0;) {
        if (words[i] != 0) {
            return i * 64 + bit_length(words[i]);
        }
    }
    return 0;
}

/// The remainder of the value of count words divided by divisor, which must be
/// from 1 to 2^32 - 1.
///
/// The value is read 32 bits at a time, so every intermediate number fits in 64
/// bits. This needs no 128-bit division, which not every compiler offers.
inline std::uint32_t remainder_of_words(const Word* words, std::size_t count, std::uint32_t divisor) noexcept {
    const Word low_mask = 0xFFFFFFFFu;
    Word remainder = 0;
    for (std::size_t i = count; i-- > 0;) {
        remainder = ((remainder << 32) | (words[i] >> 32)) % divisor;
        remainder = ((remainder << 32) | (words[i] & low_mask)) % divisor;
    }
    return static_cast<std::uint32_t>(remainder);
}

// ### Montgomery Arithmetic for Large Moduli ###

/// Arithmetic modulo one large odd modulus n of k words, on values held in
/// Montgomery form. With R = 2^(64 * k), the Montgomery form of x is
/// (x * R) mod n. Every value passed in or returned has k words and is below n.
///
/// An object keeps working memory, so it must not be used by two threads at
/// once. The library creates one for each test and never shares it.
class BigMontgomery {
public:
    /// Prepares the constants for n, given as k words with a nonzero top word.
    /// n must be odd and at least 3.
    BigMontgomery(const Word* modulus, std::size_t word_count)
        : modulus_(modulus, modulus + word_count),
          negative_inverse_(0 - inverse_modulo_2_to_64(modulus[0])),
          scratch_(2 * word_count + 2, 0),
          lane_scratch_(maximum_lanes * (2 * word_count + 1), 0),
          one_(word_count, 0),
          minus_one_(word_count, 0) {
        // R mod n, found by doubling 1 a total of 64 * k times.
        one_[0] = 1;
        for (std::size_t step = 0; step < 64 * word_count; ++step) {
            double_value(one_.data());
        }
        minus_one_ = modulus_;
        subtract_words(minus_one_.data(), one_.data(), word_count);
    }

    std::size_t size() const noexcept { return modulus_.size(); }
    const Word* modulus() const noexcept { return modulus_.data(); }

    /// The Montgomery form of 1.
    const std::vector<Word>& one() const noexcept { return one_; }

    /// The Montgomery form of n - 1, which is -1 modulo n.
    const std::vector<Word>& minus_one() const noexcept { return minus_one_; }

    /// result = a * b / R mod n. result may be the same array as a or b.
    void multiply(const Word* a, const Word* b, Word* result) const noexcept {
        const std::size_t k = size();
        Word* product = scratch_.data();
        for (std::size_t i = 0; i < 2 * k + 1; ++i) {
            product[i] = 0;
        }
        for (std::size_t i = 0; i < k; ++i) {
            Word carry = 0;
            for (std::size_t j = 0; j < k; ++j) {
                product[i + j] = multiply_add(a[i], b[j], product[i + j], carry, carry);
            }
            product[i + k] = carry;
        }
        reduce(result);
    }

    /// result = a * a / R mod n. result may be the same array as a.
    ///
    /// Each product a[i] * a[j] with i different from j appears twice in the
    /// square, so it is computed once and the sum is doubled. This saves
    /// nearly half of the multiplications.
    void square(const Word* a, Word* result) const noexcept {
        const std::size_t k = size();
        Word* product = scratch_.data();
        for (std::size_t i = 0; i < 2 * k + 1; ++i) {
            product[i] = 0;
        }
        for (std::size_t i = 0; i < k; ++i) {
            Word carry = 0;
            for (std::size_t j = i + 1; j < k; ++j) {
                product[i + j] = multiply_add(a[i], a[j], product[i + j], carry, carry);
            }
            product[i + k] = carry;
        }
        // The products above sum to less than a^2 / 2, so doubling them cannot
        // carry past the top word.
        Word top_bit = 0;
        for (std::size_t i = 0; i < 2 * k; ++i) {
            const Word word = product[i];
            product[i] = (word << 1) | top_bit;
            top_bit = word >> 63;
        }
        Word carry = 0;
        for (std::size_t i = 0; i < k; ++i) {
            const Product128 diagonal = multiply_full(a[i], a[i]);
            product[2 * i] = add_with_carry(product[2 * i], diagonal.low, carry);
            product[2 * i + 1] = add_with_carry(product[2 * i + 1], diagonal.high, carry);
        }
        reduce(result);
    }

    /// The largest number of values that square_lanes squares at once.
    static constexpr std::size_t maximum_lanes = 4;

    /// Squares lane_count values side by side: values[l] = values[l]^2 / R
    /// mod n for each l. lane_count must be from 1 to maximum_lanes.
    ///
    /// One square is a chain of multiplications in which each step waits for
    /// the carry of the step before. Squares of different values do not wait
    /// for each other, so running several in the same loop lets the processor
    /// overlap their multiplications. This is about a quarter faster per
    /// square than squaring the values one at a time.
    template <std::size_t lane_count>
    void square_lanes(Word* const* values) const noexcept {
        static_assert(lane_count >= 1 && lane_count <= maximum_lanes, "too many lanes");
        const std::size_t k = size();
        const std::size_t stride = 2 * k + 1;
        Word* products = lane_scratch_.data();
        for (std::size_t i = 0; i < lane_count * stride; ++i) {
            products[i] = 0;
        }
        for (std::size_t i = 0; i < k; ++i) {
            Word carry[lane_count] = {};
            for (std::size_t j = i + 1; j < k; ++j) {
                for (std::size_t lane = 0; lane < lane_count; ++lane) {
                    Word* product = products + lane * stride;
                    product[i + j] = multiply_add(values[lane][i], values[lane][j], product[i + j], carry[lane], carry[lane]);
                }
            }
            for (std::size_t lane = 0; lane < lane_count; ++lane) {
                products[lane * stride + i + k] = carry[lane];
            }
        }
        for (std::size_t lane = 0; lane < lane_count; ++lane) {
            Word* product = products + lane * stride;
            Word top_bit = 0;
            for (std::size_t i = 0; i < 2 * k; ++i) {
                const Word word = product[i];
                product[i] = (word << 1) | top_bit;
                top_bit = word >> 63;
            }
        }
        {
            Word carry[lane_count] = {};
            for (std::size_t i = 0; i < k; ++i) {
                for (std::size_t lane = 0; lane < lane_count; ++lane) {
                    Word* product = products + lane * stride;
                    const Product128 diagonal = multiply_full(values[lane][i], values[lane][i]);
                    product[2 * i] = add_with_carry(product[2 * i], diagonal.low, carry[lane]);
                    product[2 * i + 1] = add_with_carry(product[2 * i + 1], diagonal.high, carry[lane]);
                }
            }
        }
        for (std::size_t i = 0; i < k; ++i) {
            Word m[lane_count];
            Word carry[lane_count] = {};
            for (std::size_t lane = 0; lane < lane_count; ++lane) {
                m[lane] = products[lane * stride + i] * negative_inverse_;
            }
            for (std::size_t j = 0; j < k; ++j) {
                for (std::size_t lane = 0; lane < lane_count; ++lane) {
                    Word* product = products + lane * stride;
                    product[i + j] = multiply_add(m[lane], modulus_[j], product[i + j], carry[lane], carry[lane]);
                }
            }
            for (std::size_t lane = 0; lane < lane_count; ++lane) {
                Word* product = products + lane * stride;
                for (std::size_t index = i + k; carry[lane] != 0; ++index) {
                    const Word word = product[index] + carry[lane];
                    carry[lane] = static_cast<Word>(word < carry[lane]);
                    product[index] = word;
                }
            }
        }
        for (std::size_t lane = 0; lane < lane_count; ++lane) {
            finish(products + lane * stride + k, values[lane]);
        }
    }

    /// value = value * small / 2^64 mod n, for small below 2^63.
    ///
    /// This costs k multiplications instead of the k^2 of a full Montgomery
    /// multiplication. It divides by 2^64 instead of by R, so a caller that
    /// uses it must correct for the extra factor; see the Miller-Rabin code.
    void multiply_small(Word* value, Word small) const noexcept {
        const std::size_t k = size();
        Word* sum = scratch_.data();
        Word carry = 0;
        for (std::size_t j = 0; j < k; ++j) {
            sum[j] = multiply_add(value[j], small, carry, 0, carry);
        }
        sum[k] = carry;
        // Adding m * n with this m clears the lowest word, so the sum divides
        // exactly by 2^64. The quotient is below (small * n + 2^64 * n) / 2^64,
        // which is below 2n.
        const Word m = sum[0] * negative_inverse_;
        carry = 0;
        for (std::size_t j = 0; j < k; ++j) {
            sum[j] = multiply_add(m, modulus_[j], sum[j], carry, carry);
        }
        Word top_carry = 0;
        sum[k] = add_with_carry(sum[k], carry, top_carry);
        sum[k + 1] = top_carry;
        finish(sum + 1, value);
    }

    /// value = 2 * value mod n. Works the same on plain and Montgomery values.
    void double_value(Word* value) const noexcept {
        const std::size_t k = size();
        Word top_bit = 0;
        for (std::size_t i = 0; i < k; ++i) {
            const Word word = value[i];
            value[i] = (word << 1) | top_bit;
            top_bit = word >> 63;
        }
        if (top_bit != 0 || compare_words(value, modulus_.data(), k) >= 0) {
            subtract_words(value, modulus_.data(), k);
        }
    }

private:
    /// Divides the 2k-word number in the scratch memory by R modulo n and
    /// stores the result. The number must be below n * R.
    ///
    /// Each round adds a multiple of n that clears the lowest remaining word,
    /// so after k rounds the low k words are zero and the high words hold a
    /// value below 2n.
    void reduce(Word* result) const noexcept {
        const std::size_t k = size();
        Word* product = scratch_.data();
        product[2 * k] = 0;
        for (std::size_t i = 0; i < k; ++i) {
            const Word m = product[i] * negative_inverse_;
            Word carry = 0;
            for (std::size_t j = 0; j < k; ++j) {
                product[i + j] = multiply_add(m, modulus_[j], product[i + j], carry, carry);
            }
            for (std::size_t index = i + k; carry != 0; ++index) {
                const Word word = product[index] + carry;
                carry = static_cast<Word>(word < carry);
                product[index] = word;
            }
        }
        finish(product + k, result);
    }

    /// Stores value mod n, where value has k + 1 words and is below 2n.
    void finish(const Word* value, Word* result) const noexcept {
        const std::size_t k = size();
        const bool reduce_once = value[k] != 0 || compare_words(value, modulus_.data(), k) >= 0;
        for (std::size_t i = 0; i < k; ++i) {
            result[i] = value[i];
        }
        if (reduce_once) {
            subtract_words(result, modulus_.data(), k);
        }
    }

    std::vector<Word> modulus_;
    Word negative_inverse_;               // -1 / n modulo 2^64.
    mutable std::vector<Word> scratch_;       // Working memory for one operation.
    mutable std::vector<Word> lane_scratch_;  // Working memory for square_lanes.
    std::vector<Word> one_;
    std::vector<Word> minus_one_;
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIG_ARITHMETIC_HPP
