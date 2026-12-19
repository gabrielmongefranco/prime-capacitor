/*
This file is part of Prime Capacitor
big-number-arithmetic.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-19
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

#include "big-number-arithmetic.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <utility>

#include "prime-capacitor/prime-capacitor.hpp"

#include "modular-arithmetic.hpp"

namespace prime_capacitor::detail {
namespace {

// ### Small Helpers ###

/// The number of words of a without the zero words at its top.
std::size_t significant_length(const Word* words, std::size_t count) noexcept {
    while (count > 0 && words[count - 1] == 0) {
        --count;
    }
    return count;
}

std::size_t significant_length(const Words& words) noexcept {
    return significant_length(words.data(), words.size());
}

/// Removes zero words from the top, so that every value has one form.
void normalize(Words& words) noexcept {
    words.resize(significant_length(words));
}

/// A normalized copy of a.
Words normalized_copy(const Words& a) {
    return Words(a.begin(), a.begin() + static_cast<std::ptrdiff_t>(significant_length(a)));
}

/// Compares x and y, which may have different numbers of words, as if the
/// shorter one had zero words at its top.
int compare_padded(const Word* x, std::size_t x_count, const Word* y, std::size_t y_count) noexcept {
    for (std::size_t i = std::max(x_count, y_count); i-- > 0;) {
        const Word x_word = i < x_count ? x[i] : 0;
        const Word y_word = i < y_count ? y[i] : 0;
        if (x_word != y_word) {
            return x_word < y_word ? -1 : 1;
        }
    }
    return 0;
}

/// target[0 .. target_count) += addend[0 .. addend_count), carrying upward.
/// A carry out of the top word is dropped, so callers use this only where
/// the true sum fits in target_count words.
void add_into(Word* target, std::size_t target_count, const Word* addend, std::size_t addend_count) noexcept {
    const std::size_t count = std::min(target_count, addend_count);
    Word carry = 0;
    for (std::size_t i = 0; i < count; ++i) {
        target[i] = add_with_carry(target[i], addend[i], carry);
    }
    for (std::size_t i = count; carry != 0 && i < target_count; ++i) {
        target[i] += carry;
        carry = static_cast<Word>(target[i] == 0);
    }
}

/// target[0 .. target_count) -= subtrahend[0 .. subtrahend_count), borrowing
/// upward. Returns the borrow out of the top word.
Word subtract_into(Word* target, std::size_t target_count, const Word* subtrahend, std::size_t subtrahend_count) noexcept {
    const std::size_t count = std::min(target_count, subtrahend_count);
    Word borrow = 0;
    for (std::size_t i = 0; i < count; ++i) {
        target[i] = subtract_with_borrow(target[i], subtrahend[i], borrow);
    }
    for (std::size_t i = count; borrow != 0 && i < target_count; ++i) {
        borrow = static_cast<Word>(target[i] == 0);
        target[i] -= 1;
    }
    return borrow;
}

/// a * factor for one word factor.
Words multiply_by_word(const Words& a, Word factor) {
    const std::size_t count = significant_length(a);
    if (count == 0 || factor == 0) {
        return Words();
    }
    Words product(count + 1, 0);
    Word carry = 0;
    for (std::size_t i = 0; i < count; ++i) {
        product[i] = multiply_add(a[i], factor, carry, 0, carry);
    }
    product[count] = carry;
    normalize(product);
    return product;
}

/// The bit of value at this position, counting from 0 at the lowest bit.
bool bit_at(const Words& value, std::size_t position) noexcept {
    const std::size_t index = position / 64;
    return index < value.size() && ((value[index] >> (position % 64)) & 1u) != 0;
}

/// The count bits of value from this position upward, as a number. count
/// must be from 1 to 63.
Word bits_at(const Words& value, std::size_t position, unsigned count) noexcept {
    const std::size_t index = position / 64;
    const unsigned offset = static_cast<unsigned>(position % 64);
    Word bits = index < value.size() ? value[index] >> offset : 0;
    if (offset != 0 && index + 1 < value.size()) {
        bits |= value[index + 1] << (64 - offset);
    }
    return bits & ((Word{1} << count) - 1);
}

/// The number of bits needed to write a in binary.
std::size_t bit_length_of(const Words& a) noexcept {
    return bit_length_of_words(a.data(), a.size());
}

/// The number of zero bits below the lowest set bit of a nonzero a.
std::size_t trailing_zero_bits(const Words& a) noexcept {
    std::size_t index = 0;
    while (a[index] == 0) {
        ++index;
    }
    std::size_t bits = 64 * index;
    for (Word word = a[index]; (word & 1u) == 0; word >>= 1) {
        ++bits;
    }
    return bits;
}

bool is_one(const Words& a) noexcept {
    return significant_length(a) == 1 && a[0] == 1;
}

/// floor(a / 2^(64 * count)): a without its lowest count words, normalized.
Words high_words(const Words& a, std::size_t count) {
    const std::size_t length = significant_length(a);
    if (count >= length) {
        return Words();
    }
    return Words(a.begin() + static_cast<std::ptrdiff_t>(count), a.begin() + static_cast<std::ptrdiff_t>(length));
}

/// a mod 2^(64 * count): the lowest count words of a, normalized.
Words low_words(const Words& a, std::size_t count) {
    Words result(a.begin(), a.begin() + static_cast<std::ptrdiff_t>(std::min(count, a.size())));
    normalize(result);
    return result;
}

/// floor(a / 2^(64 * start)) mod 2^(64 * count): count words of a from word
/// start up, normalized. Copies only those words, so slicing a long number
/// costs time in proportion to count, not to the length of a.
Words word_range(const Words& a, std::size_t start, std::size_t count) {
    if (start >= a.size()) {
        return Words();
    }
    const std::size_t end = start + std::min(count, a.size() - start);
    Words result(a.begin() + static_cast<std::ptrdiff_t>(start), a.begin() + static_cast<std::ptrdiff_t>(end));
    normalize(result);
    return result;
}

/// a * 2^(64 * count), for a normalized a.
Words shift_words_left(const Words& a, std::size_t count) {
    if (a.empty()) {
        return Words();
    }
    Words result(count + a.size(), 0);
    std::copy(a.begin(), a.end(), result.begin() + static_cast<std::ptrdiff_t>(count));
    return result;
}

/// Cuts value to its low bits in place: value = value mod 2^bits, normalized.
void truncate_in_place(Words& value, std::size_t bits) noexcept {
    const std::size_t word_count = (bits + 63) / 64;
    if (value.size() > word_count) {
        value.resize(word_count);
    }
    const unsigned top_bits = static_cast<unsigned>(bits % 64);
    if (top_bits != 0 && value.size() == word_count) {
        value.back() &= (Word{1} << top_bits) - 1;
    }
    normalize(value);
}

/// (2^bits - value) mod 2^bits, for a value below 2^bits, in place.
void negate_modulo_power_of_two(Words& value, std::size_t bits) {
    normalize(value);
    if (value.empty()) {
        return;
    }
    // Two's complement over the words that hold bits bits: invert, add 1,
    // then cut to bits bits. value is not zero, so adding 1 never carries
    // out of the top word.
    value.resize((bits + 63) / 64, 0);
    Word carry = 1;
    for (Word& word : value) {
        word = add_with_carry(~word, 0, carry);
    }
    truncate_in_place(value, bits);
}

[[noreturn]] void report_failed_self_check() {
    throw InternalError("Prime Capacitor computed a result that failed its own check. This is a defect in the "
                        "library. Please report it.");
}

// ### Division of Two Words by One ###

/// The quotient of (high * 2^64 + low) / divisor, with the remainder in
/// remainder. divisor must have its top bit set and high must be below
/// divisor, so the quotient fits in one word.
///
/// This is the method of divlu in Warren's Hacker's Delight (second edition,
/// section 9-4): two steps that each divide by the top 32 bits of the
/// divisor and correct the estimate. Every intermediate value fits in 64
/// bits, so it needs no 128-bit type, which the Microsoft compiler lacks.
Word divide_two_words(Word high, Word low, Word divisor, Word& remainder) noexcept {
    constexpr Word half_base = Word{1} << 32;
    constexpr Word half_mask = half_base - 1;
    const Word divisor_high = divisor >> 32;
    const Word divisor_low = divisor & half_mask;
    const Word low_high = low >> 32;
    const Word low_low = low & half_mask;

    Word quotient_high = high / divisor_high;
    Word partial = high - quotient_high * divisor_high;
    // The || keeps quotient_high * divisor_low from running while
    // quotient_high may be 2^32 or more, where the product could overflow.
    while (quotient_high >= half_base || quotient_high * divisor_low > ((partial << 32) | low_high)) {
        --quotient_high;
        partial += divisor_high;
        if (partial >= half_base) {
            break;
        }
    }
    // The true value of this difference is below divisor, so the arithmetic
    // modulo 2^64 gives it exactly.
    const Word middle = ((high << 32) | low_high) - quotient_high * divisor;

    Word quotient_low = middle / divisor_high;
    partial = middle - quotient_low * divisor_high;
    while (quotient_low >= half_base || quotient_low * divisor_low > ((partial << 32) | low_low)) {
        --quotient_low;
        partial += divisor_high;
        if (partial >= half_base) {
            break;
        }
    }
    remainder = ((middle << 32) | low_low) - quotient_low * divisor;
    return (quotient_high << 32) | quotient_low;
}

// ### Schoolbook Multiplication ###

/// product[0 .. a_count + b_count) = a * b. product must not overlap a or b.
/// use_row_kernel selects add_row_adx and must be true only when
/// row_kernel_available() is.
void multiply_schoolbook_into(const Word* a, std::size_t a_count, const Word* b, std::size_t b_count, Word* product,
                              bool use_row_kernel) noexcept {
    std::fill(product, product + a_count + b_count, Word{0});
    if (a_count == 0 || b_count == 0) {
        return;
    }
    // Each row runs over the longer factor, so the loop that carries the most
    // work is the long inner one.
    if (a_count < b_count) {
        std::swap(a, b);
        std::swap(a_count, b_count);
    }
#if defined(PRIME_CAPACITOR_ADX_KERNEL)
    if (use_row_kernel) {
        for (std::size_t i = 0; i < b_count; ++i) {
            product[i + a_count] = add_row_adx(product + i, a, a_count, b[i]);
        }
        return;
    }
#else
    static_cast<void>(use_row_kernel); // Without the kernel every row uses the portable loop.
#endif
    for (std::size_t i = 0; i < b_count; ++i) {
        Word carry = 0;
        const Word multiplier = b[i];
        Word* row = product + i;
        for (std::size_t j = 0; j < a_count; ++j) {
            row[j] = multiply_add(a[j], multiplier, row[j], carry, carry);
        }
        product[i + a_count] = carry;
    }
}

// ### Karatsuba Multiplication ###

/// Stores |x - y| in difference, which has x_count words, and returns true
/// when x < y. x has x_count words and y has y_count words, at most x_count.
bool absolute_difference(const Word* x, std::size_t x_count, const Word* y, std::size_t y_count,
                         Word* difference) noexcept {
    const bool x_smaller = compare_padded(x, x_count, y, y_count) < 0;
    const Word* larger = x_smaller ? y : x;
    const std::size_t larger_count = x_smaller ? y_count : x_count;
    const Word* smaller = x_smaller ? x : y;
    const std::size_t smaller_count = x_smaller ? x_count : y_count;
    std::copy(larger, larger + larger_count, difference);
    std::fill(difference + larger_count, difference + x_count, Word{0});
    subtract_into(difference, x_count, smaller, smaller_count);
    return x_smaller;
}

/// The words of working memory that karatsuba_multiply_into and
/// karatsuba_square_into need for factors of count words.
std::size_t karatsuba_scratch_words(std::size_t count, std::size_t threshold) noexcept {
    std::size_t total = 0;
    while (count >= threshold) {
        const std::size_t low_count = count - count / 2;
        total += 4 * low_count + 1;
        count = low_count;
    }
    return total;
}

/// Adds the middle term of a Karatsuba product into product, which has
/// 2 * count words and already holds z0 = a0 * b0 in its low 2 * low_count
/// words and z2 = a1 * b1 above them. The middle term is
/// a0 * b1 + a1 * b0 = z0 + z2 - (a0 - a1) * (b0 - b1), where middle holds
/// the absolute value of that last product and middle_negative its sign.
/// sum is working memory of 2 * low_count + 1 words.
void add_karatsuba_middle(Word* product, std::size_t count, std::size_t low_count, const Word* middle,
                          bool middle_negative, Word* sum) noexcept {
    const std::size_t high_count = count - low_count;
    const std::size_t sum_count = 2 * low_count + 1;
    std::copy(product, product + 2 * low_count, sum);
    sum[2 * low_count] = 0;
    add_into(sum, sum_count, product + 2 * low_count, 2 * high_count);
    if (middle_negative) {
        add_into(sum, sum_count, middle, 2 * low_count);
    } else {
        // The middle term a0 * b1 + a1 * b0 is never negative, so this never
        // borrows out of the top word.
        subtract_into(sum, sum_count, middle, 2 * low_count);
    }
    // The middle term times 2^(64 * low_count) is at most a * b, which fits in
    // 2 * count words, so any word of sum past them is zero.
    add_into(product + low_count, 2 * count - low_count, sum, sum_count);
}

/// product[0 .. 2 * count) = a * b, where a and b have count words, by the
/// Karatsuba method. product must not overlap a, b, or scratch, which has
/// karatsuba_scratch_words(count, threshold) words.
///
/// The factors are split into a low part of low_count = ceil(count / 2)
/// words and a high part of the rest: a = a1 * B + a0 and b = b1 * B + b0,
/// with B = 2^(64 * low_count). Then a * b = z2 * B^2 + middle * B + z0,
/// and the middle term needs only one more product, of the differences
/// a0 - a1 and b0 - b1. Differences, rather than the sums a0 + a1 and
/// b0 + b1, always fit in low_count words, so every product has equal
/// halves and no extra carry word.
void karatsuba_multiply_into(const Word* a, const Word* b, std::size_t count, Word* product, Word* scratch,
                             std::size_t threshold, bool use_row_kernel) noexcept {
    if (count < threshold) {
        multiply_schoolbook_into(a, count, b, count, product, use_row_kernel);
        return;
    }
    const std::size_t low_count = count - count / 2;
    const std::size_t high_count = count / 2;
    // Layout of scratch: the two differences, then the sum of the middle
    // term over the same words once the differences are used, then the
    // product of the differences, then the memory for deeper levels.
    Word* difference_a = scratch;
    Word* difference_b = scratch + low_count;
    Word* sum = scratch;
    Word* middle = scratch + 2 * low_count + 1;
    Word* deeper = scratch + 4 * low_count + 1;

    const bool a_negative = absolute_difference(a, low_count, a + low_count, high_count, difference_a);
    const bool b_negative = absolute_difference(b, low_count, b + low_count, high_count, difference_b);
    karatsuba_multiply_into(difference_a, difference_b, low_count, middle, deeper, threshold, use_row_kernel);
    karatsuba_multiply_into(a, b, low_count, product, deeper, threshold, use_row_kernel);
    karatsuba_multiply_into(a + low_count, b + low_count, high_count, product + 2 * low_count, deeper, threshold,
                            use_row_kernel);
    // (a0 - a1) * (b0 - b1) is negative when exactly one difference is.
    add_karatsuba_middle(product, count, low_count, middle, a_negative != b_negative, sum);
}

/// product[0 .. 2 * count) = a^2, where a has count words, by the Karatsuba
/// method, as karatsuba_multiply_into does for a * b. The middle term is
/// z0 + z2 - (a0 - a1)^2, so only one difference is needed.
void karatsuba_square_into(const Word* a, std::size_t count, Word* product, Word* scratch, std::size_t threshold,
                           bool use_row_kernel) noexcept {
    if (count < threshold) {
        square_words(a, count, product, use_row_kernel);
        return;
    }
    const std::size_t low_count = count - count / 2;
    const std::size_t high_count = count / 2;
    Word* difference = scratch;
    Word* sum = scratch;
    Word* middle = scratch + 2 * low_count + 1;
    Word* deeper = scratch + 4 * low_count + 1;

    absolute_difference(a, low_count, a + low_count, high_count, difference);
    karatsuba_square_into(difference, low_count, middle, deeper, threshold, use_row_kernel);
    karatsuba_square_into(a, low_count, product, deeper, threshold, use_row_kernel);
    karatsuba_square_into(a + low_count, high_count, product + 2 * low_count, deeper, threshold, use_row_kernel);
    add_karatsuba_middle(product, count, low_count, middle, false, sum);
}

/// product[0 .. a_count + b_count) = a * b for factors of any sizes, by the
/// Karatsuba method where both have at least threshold words. product must
/// not overlap a or b.
///
/// When one factor is longer, it is cut into pieces as long as the shorter
/// factor. Each piece times the shorter factor is a balanced product, and
/// the pieces are added into place. A last, shorter piece is multiplied by
/// a call to this function with the factors in the other order.
void multiply_any_into(const Word* a, std::size_t a_count, const Word* b, std::size_t b_count, Word* product,
                       std::size_t threshold, bool use_row_kernel) {
    if (a_count < b_count) {
        std::swap(a, b);
        std::swap(a_count, b_count);
    }
    if (b_count < threshold) {
        multiply_schoolbook_into(a, a_count, b, b_count, product, use_row_kernel);
        return;
    }
    Words scratch(karatsuba_scratch_words(b_count, threshold));
    if (a_count == b_count) {
        karatsuba_multiply_into(a, b, b_count, product, scratch.data(), threshold, use_row_kernel);
        return;
    }
    std::fill(product, product + a_count + b_count, Word{0});
    Words piece_product(2 * b_count);
    for (std::size_t offset = 0; offset < a_count; offset += b_count) {
        const std::size_t piece_count = std::min(b_count, a_count - offset);
        if (piece_count == b_count) {
            karatsuba_multiply_into(a + offset, b, b_count, piece_product.data(), scratch.data(), threshold,
                                    use_row_kernel);
        } else {
            multiply_any_into(b, b_count, a + offset, piece_count, piece_product.data(), threshold, use_row_kernel);
        }
        add_into(product + offset, a_count + b_count - offset, piece_product.data(), piece_count + b_count);
    }
}

// ### Euclid's Algorithm ###

/// The number of leading bits of each number that Lehmer's method uses.
/// With 60 bits, and the limits below, every sum and product in the method
/// stays below 2^62 in magnitude and fits in a signed 64-bit integer.
constexpr unsigned lehmer_leading_bits = 60;

/// Limits on the magnitudes in Lehmer's method. The method checks them
/// before each step and stops gathering steps if one would be passed, which
/// is always safe: the steps gathered so far are still exact, and stopping
/// early only means that more rounds run.
constexpr std::uint64_t lehmer_cofactor_limit = std::uint64_t{1} << 60;
constexpr std::uint64_t lehmer_leading_limit = std::uint64_t{1} << 61;

/// The magnitude of a signed cofactor, as a word.
Word magnitude(std::int64_t value) noexcept {
    return value < 0 ? Word{0} - static_cast<Word>(value) : static_cast<Word>(value);
}

[[noreturn]] void report_negative_lehmer_value() {
    throw InternalError("Prime Capacitor computed a negative remainder in Lehmer's greatest common divisor method. "
                        "This is a defect in the library. Please report it.");
}

/// One row (first, second) of a Lehmer matrix, set up for the pass that
/// computes first * x + second * y. A row never has two negative entries,
/// so the result is either |first| x + |second| y or the difference of the
/// two terms, larger minus smaller.
struct LehmerRow {
    Word x_multiplier;
    Word y_multiplier;
    bool subtracts;      // True when the entries have opposite signs.
    bool y_term_is_kept; // True when the y term is the one kept, so x is subtracted.
};

LehmerRow lehmer_row(std::int64_t first, std::int64_t second) {
    if (first < 0 && second < 0) {
        report_negative_lehmer_value();
    }
    return LehmerRow{magnitude(first), magnitude(second), first < 0 || second < 0, first < 0};
}

/// One word of a row's result: x_term and y_term are the words of
/// |first| x and |second| y, and chain carries the carry or borrow.
template <bool subtracts>
Word combine_row_word(Word x_term, Word y_term, bool y_term_is_kept, Word& chain) noexcept {
    if constexpr (subtracts) {
        const Word kept = y_term_is_kept ? y_term : x_term;
        const Word taken = y_term_is_kept ? x_term : y_term;
        return subtract_with_borrow(kept, taken, chain);
    } else {
        static_cast<void>(y_term_is_kept);
        return add_with_carry(x_term, y_term, chain);
    }
}

/// True when the words above a row's result cancel: the multiplier carries
/// left over and the final carry or borrow add up to zero, so the true result
/// fits in the words written and is not negative.
template <bool subtracts>
bool row_top_cancels(Word x_carry, Word y_carry, bool y_term_is_kept, Word chain) noexcept {
    if constexpr (subtracts) {
        const Word kept = y_term_is_kept ? y_carry : x_carry;
        const Word taken = y_term_is_kept ? x_carry : y_carry;
        // The multiplier carries are below 2^61, so taken + chain cannot wrap.
        return kept == taken + chain;
    } else {
        static_cast<void>(y_term_is_kept);
        return x_carry == 0 && y_carry == 0 && chain == 0;
    }
}

/// Replaces x and y, both of count words, with row_one(x, y) and
/// row_two(x, y) in one pass. Word i of both old numbers is read before word
/// i of the new numbers is written, so no other memory is needed. Throws
/// InternalError when a result would be negative or would not fit in count
/// words, which would mean a defect in the caller.
template <bool first_subtracts, bool second_subtracts>
void apply_lehmer_rows(Word* x, Word* y, std::size_t count, const LehmerRow& row_one, const LehmerRow& row_two) {
    Word carry_one_x = 0;
    Word carry_one_y = 0;
    Word carry_two_x = 0;
    Word carry_two_y = 0;
    Word chain_one = 0;
    Word chain_two = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const Word x_word = x[i];
        const Word y_word = y[i];
        const Word one_x = multiply_add(x_word, row_one.x_multiplier, carry_one_x, 0, carry_one_x);
        const Word one_y = multiply_add(y_word, row_one.y_multiplier, carry_one_y, 0, carry_one_y);
        const Word two_x = multiply_add(x_word, row_two.x_multiplier, carry_two_x, 0, carry_two_x);
        const Word two_y = multiply_add(y_word, row_two.y_multiplier, carry_two_y, 0, carry_two_y);
        x[i] = combine_row_word<first_subtracts>(one_x, one_y, row_one.y_term_is_kept, chain_one);
        y[i] = combine_row_word<second_subtracts>(two_x, two_y, row_two.y_term_is_kept, chain_two);
    }
    if (!row_top_cancels<first_subtracts>(carry_one_x, carry_one_y, row_one.y_term_is_kept, chain_one) ||
        !row_top_cancels<second_subtracts>(carry_two_x, carry_two_y, row_two.y_term_is_kept, chain_two)) {
        report_negative_lehmer_value();
    }
}

/// Replaces x and y, both normalized with y at most x, with
/// first * x + second * y and third * x + fourth * y, in place.
void apply_lehmer_matrix(Words& x, Words& y, std::int64_t first, std::int64_t second, std::int64_t third,
                         std::int64_t fourth) {
    const LehmerRow row_one = lehmer_row(first, second);
    const LehmerRow row_two = lehmer_row(third, fourth);
    const std::size_t count = x.size();
    y.resize(count, 0);
    if (row_one.subtracts) {
        if (row_two.subtracts) {
            apply_lehmer_rows<true, true>(x.data(), y.data(), count, row_one, row_two);
        } else {
            apply_lehmer_rows<true, false>(x.data(), y.data(), count, row_one, row_two);
        }
    } else if (row_two.subtracts) {
        apply_lehmer_rows<false, true>(x.data(), y.data(), count, row_one, row_two);
    } else {
        apply_lehmer_rows<false, false>(x.data(), y.data(), count, row_one, row_two);
    }
    normalize(x);
    normalize(y);
}

/// Replaces s and t with first * s + second * t and third * s + fourth * t,
/// in place, for one-word multipliers. The vectors grow by one word for the
/// carries and are then normalized.
void apply_cofactor_matrix(Words& s, Words& t, Word first, Word second, Word third, Word fourth) {
    const std::size_t count = std::max(s.size(), t.size()) + 1;
    s.resize(count, 0);
    t.resize(count, 0);
    const LehmerRow row_one{first, second, false, false};
    const LehmerRow row_two{third, fourth, false, false};
    apply_lehmer_rows<false, false>(s.data(), t.data(), count, row_one, row_two);
    normalize(s);
    normalize(t);
}

/// The state of Euclid's algorithm on two numbers. When the algorithm starts
/// from a modulus m and a number a below it, each remainder r[i] equals
/// s[i] * a modulo m, for a cofactor s[i]. The cofactors alternate in sign:
/// s[0] = 0 and s[1] = 1, and s[i] is positive for odd i and negative for
/// even i above 0. So only their magnitudes are kept, with the parity of the
/// index of the first remainder. The greatest common divisor alone does not
/// need the cofactors and leaves track_cofactors false.
struct EuclidState {
    Words first;                     // r[i]
    Words second;                    // r[i + 1], below first.
    Words first_cofactor;            // |s[i]|
    Words second_cofactor;           // |s[i + 1]|
    bool first_index_is_odd = false; // True when i is odd, so s[i] is not negative.
    bool track_cofactors = false;
};

/// One step of Euclid's algorithm by a full division.
void euclid_division_step(EuclidState& state) {
    DivisionResult division = divide(state.first, state.second);
    state.first = std::move(state.second);
    state.second = std::move(division.remainder);
    if (state.track_cofactors) {
        Words next = add(state.first_cofactor, multiply(division.quotient, state.second_cofactor));
        state.first_cofactor = std::move(state.second_cofactor);
        state.second_cofactor = std::move(next);
    }
    state.first_index_is_odd = !state.first_index_is_odd;
}

/// Runs Euclid's algorithm until the second remainder is zero, so that the
/// first is the greatest common divisor.
///
/// This is Lehmer's method as given by Knuth (The Art of Computer
/// Programming, volume 2, section 4.5.2, algorithm L). The leading 60 bits
/// of both numbers, taken at the same position, give lower and upper bounds
/// for each quotient. While both bounds agree, the quotient is certain, and
/// the steps are gathered into a 2-by-2 matrix of single-word cofactors.
/// The matrix is then applied to the whole numbers at once, which replaces
/// many full divisions by a few multiplications by one word. When the first
/// quotient is already uncertain, one full division runs instead.
void run_euclid(EuclidState& state) {
    // Every number and cofactor stays within one word of the first number's
    // size, so reserving that once keeps the passes from allocating.
    const std::size_t capacity = state.first.size() + 1;
    state.second.reserve(capacity);
    if (state.track_cofactors) {
        state.first_cofactor.reserve(capacity);
        state.second_cofactor.reserve(capacity);
    }
    while (!state.second.empty()) {
        if (state.first.size() <= 1) {
            euclid_division_step(state);
            continue;
        }
        const std::size_t shift = bit_length_of(state.first) - lehmer_leading_bits;
        std::int64_t x = static_cast<std::int64_t>(bits_at(state.first, shift, lehmer_leading_bits));
        std::int64_t y = static_cast<std::int64_t>(bits_at(state.second, shift, lehmer_leading_bits));
        std::int64_t a = 1;
        std::int64_t b = 0;
        std::int64_t c = 0;
        std::int64_t d = 1;
        bool odd_step_count = false;
        for (;;) {
            // The bounds are y + c and y + d below and x + a and x + b above;
            // a bound that is not positive means the quotient is uncertain.
            if (y + c <= 0 || y + d <= 0 || x + a < 0 || x + b < 0) {
                break;
            }
            const std::int64_t quotient = (x + a) / (y + c);
            if (quotient != (x + b) / (y + d)) {
                break;
            }
            // Stop before a value passes its limit, so nothing overflows: each
            // new value is at most the old one plus quotient times another.
            const Word unsigned_quotient = static_cast<Word>(quotient);
            const auto passes_limit = [unsigned_quotient](Word added, Word multiplied, Word limit) {
                return added > limit || (multiplied != 0 && unsigned_quotient > (limit - added) / multiplied);
            };
            if (passes_limit(magnitude(a), magnitude(c), lehmer_cofactor_limit) ||
                passes_limit(magnitude(b), magnitude(d), lehmer_cofactor_limit) ||
                passes_limit(magnitude(x), magnitude(y), lehmer_leading_limit)) {
                break;
            }
            const std::int64_t next_c = a - quotient * c;
            a = c;
            c = next_c;
            const std::int64_t next_d = b - quotient * d;
            b = d;
            d = next_d;
            const std::int64_t next_y = x - quotient * y;
            x = y;
            y = next_y;
            odd_step_count = !odd_step_count;
        }
        if (b == 0) {
            euclid_division_step(state);
            continue;
        }
        apply_lehmer_matrix(state.first, state.second, a, b, c, d);
        if (state.track_cofactors) {
            // The terms of each new cofactor have the same sign, so their
            // magnitudes add.
            apply_cofactor_matrix(state.first_cofactor, state.second_cofactor, magnitude(a), magnitude(b),
                                  magnitude(c), magnitude(d));
        }
        if (odd_step_count) {
            state.first_index_is_odd = !state.first_index_is_odd;
        }
    }
}

/// The inverse of a modulo an odd or even modulus above 1, for a below the
/// modulus, by Euclid's algorithm with Lehmer's method and the cofactors,
/// or no value when gcd(a, modulus) is not 1.
std::optional<Words> inverse_by_lehmer(const Words& a, const Words& modulus) {
    EuclidState state;
    state.first = normalized_copy(modulus);
    state.second = normalized_copy(a);
    state.first_cofactor = Words();
    state.second_cofactor = Words{1};
    state.first_index_is_odd = false;
    state.track_cofactors = true;
    run_euclid(state);
    if (!is_one(state.first)) {
        return std::nullopt;
    }
    // The cofactor is below the modulus in magnitude, so one correction
    // brings a negative cofactor into the range from 0 to modulus - 1.
    Words cofactor = divide(state.first_cofactor, modulus).remainder;
    if (state.first_index_is_odd || cofactor.empty()) {
        return cofactor;
    }
    return subtract(modulus, cofactor);
}

// ### Roots ###

/// base^exponent for a small exponent, by repeated squaring.
Words power_small(const Words& base, unsigned exponent) {
    Words result{1};
    Words power = base;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result = multiply(result, power);
        }
        exponent >>= 1;
        if (exponent != 0) {
            power = square(power);
        }
    }
    return result;
}

/// floor(a^(1/k)) for normalized a and k of at least 2.
///
/// The root s of floor(a / 2^(k * m)), with m about half the bits of the
/// root, gives a start whose top half of bits is nearly right: since
/// a < (s + 1)^k * 2^(k * m), the start (s + 1) * 2^m is above the root.
/// Each step of Newton's method about doubles the number of correct bits, so
/// only a few steps run at full size.
Words root_of_normalized(const Words& a, unsigned k) {
    const std::size_t bits = bit_length_of(a);
    if (bits <= 64) {
        const Word root = integer_root(a.empty() ? Word{0} : a[0], k);
        return root == 0 ? Words() : Words{root};
    }
    if (k >= bits) {
        return Words{1}; // 2^bits is above a, so the root is below 2.
    }
    const std::size_t shift_unit = bits / (2 * std::size_t{k});
    Words estimate;
    if (shift_unit == 0) {
        // The root is below 4, and 2^ceil(bits / k) is above it.
        estimate = shift_left(Words{1}, (bits + k - 1) / k);
    } else {
        const Words smaller_root = root_of_normalized(shift_right(a, std::size_t{k} * shift_unit), k);
        estimate = shift_left(add(smaller_root, Words{1}), shift_unit);
    }
    // Newton's method from any start at or above the root: each step gives a
    // smaller value that is still at or above the root, until a step fails to
    // go lower, which happens exactly at the root.
    for (;;) {
        const Words power = power_small(estimate, k - 1);
        Words next = add(multiply_by_word(estimate, k - 1), divide(a, power).quotient);
        divide_by_word(next, k);
        if (compare(next, estimate) >= 0) {
            break;
        }
        estimate = std::move(next);
    }
    // The last step gives floor(a / estimate^(k - 1)) >= estimate, so
    // estimate^k <= a. A start below the root is the only way the loop could
    // stop too low, and this check catches it.
    if (compare(power_small(add(estimate, Words{1}), k), a) <= 0) {
        report_failed_self_check();
    }
    return estimate;
}

// ### Powers Modulo a Number ###

/// The number of exponent bits that each table lookup covers. Larger
/// windows save multiplications but cost a table of 2^window values.
unsigned window_bits_for(std::size_t exponent_bits) noexcept {
    if (exponent_bits <= 16) {
        return 1;
    }
    if (exponent_bits <= 128) {
        return 3;
    }
    if (exponent_bits <= 1024) {
        return 4;
    }
    return 5;
}

/// base_form^exponent in the Montgomery arithmetic that the two functions
/// give, for an exponent of 1 or more, with a fixed window of exponent bits.
/// multiply_in_place(value, factor) sets value to value * factor and
/// square_in_place(value) sets value to value^2, both in Montgomery form.
template <typename MultiplyInPlace, typename SquareInPlace>
Words power_by_window(const Words& base_form, const Words& one, const Words& exponent,
                      MultiplyInPlace multiply_in_place, SquareInPlace square_in_place) {
    const std::size_t exponent_bits = bit_length_of(exponent);
    const unsigned window = window_bits_for(exponent_bits);

    std::vector<Words> table(std::size_t{1} << window);
    table[0] = one;
    table[1] = base_form;
    for (std::size_t i = 2; i < table.size(); ++i) {
        table[i] = table[i - 1];
        multiply_in_place(table[i], table[1]);
    }

    Words result = one;
    bool started = false;
    std::size_t position = exponent_bits;
    while (position > 0) {
        const unsigned count = static_cast<unsigned>(std::min<std::size_t>(window, position));
        position -= count;
        const Word bits = bits_at(exponent, position, count);
        if (started) {
            for (unsigned step = 0; step < count; ++step) {
                square_in_place(result);
            }
        }
        if (bits != 0) {
            if (started) {
                multiply_in_place(result, table[static_cast<std::size_t>(bits)]);
            } else {
                result = table[static_cast<std::size_t>(bits)];
                started = true;
            }
        }
    }
    return result;
}

/// base^exponent modulo an odd modulus of 3 or more, for base below the
/// modulus and exponent of 1 or more, with Montgomery multiplication:
/// BigMontgomery for moduli below large_montgomery_threshold_words words and
/// LargeMontgomery for larger ones.
Words power_modulo_odd(const Words& base, const Words& exponent, const Words& modulus) {
    const std::size_t k = modulus.size();
    if (k >= large_montgomery_threshold_words) {
        const LargeMontgomery arithmetic(modulus);
        const Words result = power_by_window(
            arithmetic.to_montgomery(base), arithmetic.one(), exponent,
            [&arithmetic](Words& value, const Words& factor) { value = arithmetic.multiply(value, factor); },
            [&arithmetic](Words& value) { value = arithmetic.square(value); });
        return arithmetic.from_montgomery(result);
    }
    // R mod n with one division, which costs far less than the doubling the
    // two-argument constructor does when the exponent is short.
    Words radix_remainder = divide(shift_left(Words{1}, 64 * k), modulus).remainder;
    radix_remainder.resize(k, 0);
    const BigMontgomery arithmetic(modulus.data(), k, radix_remainder.data());
    const Words result = power_by_window(
        to_montgomery(arithmetic, base), arithmetic.one(), exponent,
        [&arithmetic](Words& value, const Words& factor) {
            arithmetic.multiply(value.data(), factor.data(), value.data());
        },
        [&arithmetic](Words& value) { arithmetic.square(value.data(), value.data()); });
    return from_montgomery(arithmetic, result.data());
}

/// The x below 2^bits * odd_modulus with x = x1 (mod odd_modulus) and
/// x = x2 (mod 2^bits), for x1 below odd_modulus, x2 below 2^bits, and an
/// odd modulus of 3 or more: x = x1 + m * (((x2 - x1) * m^-1) mod 2^bits)
/// with m = odd_modulus. This is the Chinese remainder theorem for the two
/// moduli, which have no common factor.
Words join_odd_and_power_of_two_parts(const Words& x1, const Words& x2, const Words& odd_modulus,
                                      std::size_t bits) {
    Words x1_low = x1;
    truncate_in_place(x1_low, bits);
    const Words difference = subtract_modulo_power_of_two(x2, x1_low, bits);
    const Words odd_inverse = inverse_modulo_power_of_two(odd_modulus, bits);
    const Words step = multiply_modulo_power_of_two(difference, odd_inverse, bits);
    return add(x1, multiply(odd_modulus, step));
}

/// base^exponent modulo 2^bits for bits from 1 to 64, in one word.
Word power_modulo_word_power_of_two(Word base, const Words& exponent, std::size_t bits) noexcept {
    const Word mask = bits == 64 ? ~Word{0} : (Word{1} << bits) - 1;
    Word result = 1;
    for (std::size_t position = bit_length_of(exponent); position-- > 0;) {
        result *= result;
        if (bit_at(exponent, position)) {
            result *= base;
        }
    }
    return result & mask;
}

} // namespace

// ### Comparison, Addition, and Subtraction ###

int compare(const Words& a, const Words& b) noexcept {
    return compare_padded(a.data(), significant_length(a), b.data(), significant_length(b));
}

Words add(const Words& a, const Words& b) {
    const std::size_t a_count = significant_length(a);
    const std::size_t b_count = significant_length(b);
    const Words& longer = a_count >= b_count ? a : b;
    const std::size_t longer_count = std::max(a_count, b_count);
    Words sum(longer_count + 1, 0);
    std::copy(longer.begin(), longer.begin() + static_cast<std::ptrdiff_t>(longer_count), sum.begin());
    const Words& shorter = a_count >= b_count ? b : a;
    add_into(sum.data(), sum.size(), shorter.data(), std::min(a_count, b_count));
    normalize(sum);
    return sum;
}

Words subtract(const Words& a, const Words& b) {
    const std::size_t a_count = significant_length(a);
    const std::size_t b_count = significant_length(b);
    if (compare_padded(a.data(), a_count, b.data(), b_count) < 0) {
        throw std::domain_error("The result of the subtraction would be negative. Subtract a smaller value.");
    }
    Words difference = normalized_copy(a);
    subtract_into(difference.data(), difference.size(), b.data(), b_count);
    normalize(difference);
    return difference;
}

// ### Shifts ###

Words shift_left(const Words& a, std::size_t bits) {
    const std::size_t count = significant_length(a);
    if (count == 0) {
        return Words();
    }
    const std::size_t word_shift = bits / 64;
    const unsigned bit_shift = static_cast<unsigned>(bits % 64);
    if (word_shift > Words().max_size() - count - 1) {
        throw std::length_error("The shifted number would have more words than memory can hold. Use a smaller shift.");
    }
    Words result(count + word_shift + 1, 0);
    if (bit_shift == 0) {
        std::copy(a.begin(), a.begin() + static_cast<std::ptrdiff_t>(count),
                  result.begin() + static_cast<std::ptrdiff_t>(word_shift));
    } else {
        Word carry = 0;
        for (std::size_t i = 0; i < count; ++i) {
            result[i + word_shift] = (a[i] << bit_shift) | carry;
            carry = a[i] >> (64 - bit_shift);
        }
        result[count + word_shift] = carry;
    }
    normalize(result);
    return result;
}

Words shift_right(const Words& a, std::size_t bits) {
    const std::size_t count = significant_length(a);
    const std::size_t word_shift = bits / 64;
    if (word_shift >= count) {
        return Words();
    }
    const unsigned bit_shift = static_cast<unsigned>(bits % 64);
    Words result(count - word_shift, 0);
    for (std::size_t i = 0; i < result.size(); ++i) {
        const Word low = a[i + word_shift];
        const Word high = i + word_shift + 1 < count ? a[i + word_shift + 1] : 0;
        result[i] = bit_shift == 0 ? low : (low >> bit_shift) | (high << (64 - bit_shift));
    }
    normalize(result);
    return result;
}

// ### Multiplication ###

Words multiply_schoolbook(const Words& a, const Words& b) {
    const std::size_t a_count = significant_length(a);
    const std::size_t b_count = significant_length(b);
    if (a_count == 0 || b_count == 0) {
        return Words();
    }
    Words product(a_count + b_count);
    multiply_schoolbook_into(a.data(), a_count, b.data(), b_count, product.data(), row_kernel_available());
    normalize(product);
    return product;
}

Words multiply_karatsuba(const Words& a, const Words& b, std::size_t threshold) {
    const std::size_t a_count = significant_length(a);
    const std::size_t b_count = significant_length(b);
    if (a_count == 0 || b_count == 0) {
        return Words();
    }
    Words product(a_count + b_count);
    multiply_any_into(a.data(), a_count, b.data(), b_count, product.data(), std::max<std::size_t>(threshold, 2),
                      row_kernel_available());
    normalize(product);
    return product;
}

Words multiply(const Words& a, const Words& b) {
    if (&a == &b) {
        return square(a);
    }
    return multiply_karatsuba(a, b, karatsuba_threshold_words);
}

Words square_karatsuba(const Words& a, std::size_t threshold) {
    const std::size_t count = significant_length(a);
    if (count == 0) {
        return Words();
    }
    threshold = std::max<std::size_t>(threshold, 2);
    Words product(2 * count);
    Words scratch(karatsuba_scratch_words(count, threshold));
    karatsuba_square_into(a.data(), count, product.data(), scratch.data(), threshold, row_kernel_available());
    normalize(product);
    return product;
}

Words square(const Words& a) {
    return square_karatsuba(a, karatsuba_square_threshold_words);
}

std::size_t square_scratch_words(std::size_t count, std::size_t threshold) noexcept {
    return karatsuba_scratch_words(count, std::max<std::size_t>(threshold, 2));
}

void square_into(const Word* a, std::size_t count, Word* product, Word* scratch, std::size_t threshold,
                 bool use_row_kernel) noexcept {
    karatsuba_square_into(a, count, product, scratch, std::max<std::size_t>(threshold, 2), use_row_kernel);
}

// ### Division ###

Word divide_by_word(Words& a, Word divisor) {
    if (divisor == 0) {
        throw std::domain_error("The divisor is zero. Divide by a number other than zero.");
    }
    const std::size_t count = significant_length(a);
    a.resize(count);
    if (count == 0) {
        return 0;
    }
    // Dividing a * 2^shift by divisor * 2^shift gives the same quotient, and
    // the shifted divisor has its top bit set, as divide_two_words needs.
    const unsigned shift = 64 - bit_length(divisor);
    const Word normalized_divisor = divisor << shift;
    Word remainder = shift == 0 ? 0 : a[count - 1] >> (64 - shift);
    for (std::size_t i = count; i-- > 0;) {
        Word low = a[i] << shift;
        if (shift != 0 && i > 0) {
            low |= a[i - 1] >> (64 - shift);
        }
        a[i] = divide_two_words(remainder, low, normalized_divisor, remainder);
    }
    normalize(a);
    return remainder >> shift;
}

namespace {

/// divide by Knuth's algorithm D, or by divide_by_word for a one-word b.
DivisionResult divide_knuth(const Words& a, const Words& b) {
    const std::size_t a_count = significant_length(a);
    const std::size_t b_count = significant_length(b);
    if (b_count == 0) {
        throw std::domain_error("The divisor is zero. Divide by a number other than zero.");
    }
    if (compare_padded(a.data(), a_count, b.data(), b_count) < 0) {
        return DivisionResult{Words(), normalized_copy(a)};
    }
    if (b_count == 1) {
        DivisionResult result{normalized_copy(a), Words()};
        const Word remainder = divide_by_word(result.quotient, b[0]);
        if (remainder != 0) {
            result.remainder.push_back(remainder);
        }
        return result;
    }

    // Knuth's algorithm D. Shifting both numbers left until the divisor's top
    // bit is set makes each estimated quotient word at most 2 too large.
    const unsigned shift = 64 - bit_length(b[b_count - 1]);
    Words divisor(b_count);
    Words numerator(a_count + 1, 0);
    for (std::size_t i = 0; i < b_count; ++i) {
        divisor[i] = shift == 0 ? b[i] : (b[i] << shift) | (i > 0 ? b[i - 1] >> (64 - shift) : 0);
    }
    for (std::size_t i = 0; i < a_count; ++i) {
        numerator[i] = shift == 0 ? a[i] : (a[i] << shift) | (i > 0 ? a[i - 1] >> (64 - shift) : 0);
    }
    numerator[a_count] = shift == 0 ? 0 : a[a_count - 1] >> (64 - shift);

    const Word divisor_top = divisor[b_count - 1];
    const Word divisor_next = divisor[b_count - 2];
    Words quotient(a_count - b_count + 1, 0);
    for (std::size_t j = a_count - b_count + 1; j-- > 0;) {
        Word* window = numerator.data() + j; // b_count + 1 words, below divisor * 2^64.
        Word estimate;
        Word remainder;
        bool remainder_overflow = false;
        if (window[b_count] >= divisor_top) {
            // The top words are equal, and the quotient word is at most 2^64 - 1.
            estimate = ~Word{0};
            remainder = window[b_count - 1] + divisor_top;
            remainder_overflow = remainder < divisor_top;
        } else {
            estimate = divide_two_words(window[b_count], window[b_count - 1], divisor_top, remainder);
        }
        // Lower the estimate while the next divisor word shows it too large.
        // This leaves it at most 1 too large.
        while (!remainder_overflow) {
            const Product128 check = multiply_full(estimate, divisor_next);
            if (check.high < remainder || (check.high == remainder && check.low <= window[b_count - 2])) {
                break;
            }
            --estimate;
            remainder += divisor_top;
            remainder_overflow = remainder < divisor_top;
        }
        // Subtract estimate * divisor from the window.
        Word carry = 0;
        Word borrow = 0;
        for (std::size_t i = 0; i < b_count; ++i) {
            const Word product_word = multiply_add(estimate, divisor[i], carry, 0, carry);
            window[i] = subtract_with_borrow(window[i], product_word, borrow);
        }
        window[b_count] = subtract_with_borrow(window[b_count], carry, borrow);
        if (borrow != 0) {
            // The estimate was 1 too large, so add one divisor back. The carry
            // out of the top word cancels the borrow above.
            --estimate;
            Word add_carry = 0;
            for (std::size_t i = 0; i < b_count; ++i) {
                window[i] = add_with_carry(window[i], divisor[i], add_carry);
            }
            window[b_count] += add_carry;
        }
        quotient[j] = estimate;
    }

    Words remainder(b_count);
    for (std::size_t i = 0; i < b_count; ++i) {
        remainder[i] = shift == 0 ? numerator[i] : (numerator[i] >> shift) | (numerator[i + 1] << (64 - shift));
    }
    normalize(quotient);
    normalize(remainder);
    return DivisionResult{std::move(quotient), std::move(remainder)};
}

// ### Divide-and-Conquer Division ###

/// Sets partial to partial - subtrahend * 2^(64 * offset) and keeps
/// quotient in step with it. While partial is smaller, which means the
/// quotient guessed from the top words was too large, quotient drops by 1
/// and partial gains divisor * 2^(64 * offset), as in the while-loops of
/// Algorithm 1.8. For a normalized divisor this runs at most four times
/// (Theorem 1.4 of Modern Computer Arithmetic); more would mean a defect.
void subtract_with_correction(Words& partial, const Words& subtrahend, std::size_t offset, Words& quotient,
                              const Words& divisor) {
    const Words shifted_subtrahend = shift_words_left(subtrahend, offset);
    if (compare(partial, shifted_subtrahend) < 0) {
        const Words shifted_divisor = shift_words_left(divisor, offset);
        unsigned corrections = 0;
        do {
            if (++corrections > 4) {
                report_failed_self_check();
            }
            quotient = subtract(quotient, Words{1});
            partial = add(partial, shifted_divisor);
        } while (compare(partial, shifted_subtrahend) < 0);
    }
    partial = subtract(partial, shifted_subtrahend);
}

DivisionResult divide_top_bit_set(const Words& a, const Words& b, std::size_t threshold);

/// floor(a / b) and the remainder for a normalized a of n + m words and a
/// normalized b of n words whose top bit is set, with n > m + 1, so the
/// quotient is much shorter than b.
///
/// Algorithm 1.8 alone would split only the quotient here, and its smallest
/// divisions would still have divisors of nearly n words, so the time would
/// grow with n * m. Instead, the quotient q' of the top words, A' = a div
/// beta^s by B' = b div beta^s with beta = 2^64 and s = n - m - 1, comes from
/// a division of 2m + 1 by m + 1 words. B' keeps the top word of b, so
/// B' >= beta^(m + 1) / 2, and A' < beta^(2m + 1), so A' / B' < 2 beta^m.
/// The real ratio a / b then satisfies a / b < (A' + 1) / B' <= q' + 1, and
/// a / b >= A' / (B' + 1) > A' / B' - 4 / beta >= q' - 4 / beta. Taking the
/// floor, the true quotient q = floor(a / b) satisfies q' - 1 <= q <= q'.
/// One product q' * b and at most one correction down give the exact result.
/// The correction up never runs while this bound holds; it stays as a check.
DivisionResult divide_with_short_quotient(const Words& a, const Words& b, std::size_t m, std::size_t threshold) {
    const std::size_t dropped = b.size() - m - 1;
    DivisionResult estimate = divide_top_bit_set(high_words(a, dropped), high_words(b, dropped), threshold);
    Words quotient = std::move(estimate.quotient);
    Words product = multiply(quotient, b);
    if (compare(product, a) > 0) {
        quotient = subtract(quotient, Words{1});
        product = subtract(product, b);
        if (compare(product, a) > 0) {
            report_failed_self_check();
        }
    }
    Words remainder = subtract(a, product);
    if (compare(remainder, b) >= 0) {
        quotient = add(quotient, Words{1});
        remainder = subtract(remainder, b);
        if (compare(remainder, b) >= 0) {
            report_failed_self_check();
        }
    }
    return DivisionResult{std::move(quotient), std::move(remainder)};
}

/// Algorithm 1.8 (RecursiveDivRem) of Modern Computer Arithmetic, section
/// 1.4.3, for a normalized dividend a of n + m words and a normalized
/// divisor b of n words whose top bit is set, with n >= m. A quotient of
/// fewer than threshold words uses Knuth's algorithm D, and a quotient much
/// shorter than the divisor uses divide_with_short_quotient.
DivisionResult divide_top_bit_set(const Words& a, const Words& b, std::size_t threshold) {
    const std::size_t n = b.size();
    if (a.size() <= n) {
        if (compare(a, b) < 0) {
            return DivisionResult{Words(), a};
        }
        return divide_knuth(a, b);
    }
    const std::size_t m = a.size() - n;
    if (m < threshold) {
        return divide_knuth(a, b);
    }
    if (n > m + 1) {
        return divide_with_short_quotient(a, b, m, threshold);
    }
    // B = B1 * beta^k + B0 with beta = 2^64. B1 has the same top word as B,
    // so it is normalized too.
    const std::size_t k = m / 2;
    const Words divisor_high = high_words(b, k);
    const Words divisor_low = low_words(b, k);

    // ### Top Half of the Quotient ###
    // (Q1, R1) from A div beta^(2k) and B1, then
    // A' = R1 * beta^(2k) + (A mod beta^(2k)) - Q1 * B0 * beta^k.
    DivisionResult top = divide_top_bit_set(high_words(a, 2 * k), divisor_high, threshold);
    Words partial = add(shift_words_left(top.remainder, 2 * k), low_words(a, 2 * k));
    subtract_with_correction(partial, multiply(top.quotient, divisor_low), k, top.quotient, b);

    // ### Bottom Half of the Quotient ###
    // (Q0, R0) from A' div beta^k and B1, then
    // A'' = R0 * beta^k + (A' mod beta^k) - Q0 * B0.
    DivisionResult bottom = divide_top_bit_set(high_words(partial, k), divisor_high, threshold);
    Words remainder = add(shift_words_left(bottom.remainder, k), low_words(partial, k));
    subtract_with_correction(remainder, multiply(bottom.quotient, divisor_low), 0, bottom.quotient, b);

    return DivisionResult{add(shift_words_left(top.quotient, k), bottom.quotient), std::move(remainder)};
}

} // namespace

DivisionResult divide(const Words& a, const Words& b) {
    const std::size_t a_count = significant_length(a);
    const std::size_t b_count = significant_length(b);
    if (b_count >= recursive_division_threshold_words && a_count >= b_count &&
        a_count - b_count + 1 >= recursive_division_threshold_words) {
        return divide_recursive(a, b, recursive_division_threshold_words);
    }
    return divide_knuth(a, b);
}

DivisionResult divide_recursive(const Words& a, const Words& b, std::size_t threshold) {
    threshold = std::max<std::size_t>(threshold, 2);
    const std::size_t a_count = significant_length(a);
    const std::size_t b_count = significant_length(b);
    if (b_count == 0) {
        throw std::domain_error("The divisor is zero. Divide by a number other than zero.");
    }
    if (b_count == 1 || compare_padded(a.data(), a_count, b.data(), b_count) < 0) {
        return divide_knuth(a, b);
    }
    // Shifting both numbers left until the divisor's top bit is set leaves
    // the quotient as it is and multiplies the remainder by 2^shift.
    const unsigned shift = 64 - bit_length(b[b_count - 1]);
    const Words divisor = shift_left(b, shift);
    const Words dividend = shift_left(a, shift);
    const std::size_t n = divisor.size();

    DivisionResult result;
    if (dividend.size() <= 2 * n) {
        result = divide_top_bit_set(dividend, divisor, threshold);
    } else {
        // ### Unbalanced Division ###
        // Algorithm 1.9: the quotient is found one block of n words at a
        // time from the top. Each block divides at most 2n words, the last
        // remainder followed by the next n words of the dividend, by the
        // divisor. Only the first block's quotient can need n + 1 words.
        Words quotient(dividend.size() - n + 1, 0);
        std::size_t position = dividend.size() - 2 * n;
        DivisionResult block = divide_top_bit_set(high_words(dividend, position), divisor, threshold);
        add_into(quotient.data() + position, quotient.size() - position, block.quotient.data(), block.quotient.size());
        while (position > 0) {
            const std::size_t step = std::min(n, position);
            position -= step;
            // Only the step words of this block are copied from the dividend,
            // so the whole loop copies each dividend word once.
            const Words piece = add(shift_words_left(block.remainder, step), word_range(dividend, position, step));
            block = divide_top_bit_set(piece, divisor, threshold);
            add_into(quotient.data() + position, quotient.size() - position, block.quotient.data(),
                     block.quotient.size());
        }
        normalize(quotient);
        result = DivisionResult{std::move(quotient), std::move(block.remainder)};
    }
    result.remainder = shift_right(result.remainder, shift);
    return result;
}

// ### Greatest Common Divisor and Inverses ###

Words gcd(const Words& a, const Words& b) {
    EuclidState state;
    state.first = normalized_copy(a);
    state.second = normalized_copy(b);
    if (compare(state.first, state.second) < 0) {
        std::swap(state.first, state.second);
    }
    run_euclid(state);
    return std::move(state.first);
}

std::optional<Words> inverse_modulo(const Words& a, const Words& modulus) {
    const Words reduced_modulus = normalized_copy(modulus);
    if (reduced_modulus.empty()) {
        throw std::domain_error("The modulus is zero. Use a modulus of 1 or more.");
    }
    if (is_one(reduced_modulus)) {
        return Words(); // Every number is 0 modulo 1, and 0 is its own inverse there.
    }
    const Words reduced = divide(a, reduced_modulus).remainder;
    if (reduced.empty()) {
        return std::nullopt;
    }

    std::optional<Words> inverse;
    const std::size_t twos = trailing_zero_bits(reduced_modulus);
    if (twos == 0) {
        inverse = inverse_by_lehmer(reduced, reduced_modulus);
    } else if ((reduced[0] & 1u) == 0) {
        return std::nullopt; // a and the modulus are both even.
    } else {
        // ### Even Modulus ###
        // modulus = 2^twos * m with m odd: the inverse modulo m and the
        // inverse modulo 2^twos, joined as in power_modulo.
        const Words odd_part = shift_right(reduced_modulus, twos);
        const Words inverse_modulo_two_power = inverse_modulo_power_of_two(reduced, twos);
        if (is_one(odd_part)) {
            inverse = inverse_modulo_two_power;
        } else {
            const std::optional<Words> odd_inverse =
                inverse_by_lehmer(divide(reduced, odd_part).remainder, odd_part);
            if (!odd_inverse) {
                return std::nullopt;
            }
            inverse = join_odd_and_power_of_two_parts(*odd_inverse, inverse_modulo_two_power, odd_part, twos);
        }
    }
    if (!inverse) {
        return std::nullopt;
    }
    // ### Check the Inverse ###
    if (compare(*inverse, reduced_modulus) >= 0 ||
        !is_one(divide(multiply(reduced, *inverse), reduced_modulus).remainder)) {
        report_failed_self_check();
    }
    return inverse;
}

Words inverse_modulo_power_of_two(const Words& odd_value, std::size_t bits) {
    if (significant_length(odd_value) == 0 || (odd_value[0] & 1u) == 0) {
        throw std::domain_error("The number is even, so it has no inverse modulo a power of 2. Use an odd number.");
    }
    if (bits == 0) {
        return Words();
    }
    // The precisions from bits down to at most 64, each about half the one
    // before, so each step of Newton's iteration below doubles the precision.
    std::vector<std::size_t> precisions;
    for (std::size_t precision = bits; precision > 64; precision = (precision + 1) / 2) {
        precisions.push_back(precision);
    }
    Words inverse{inverse_modulo_2_to_64(odd_value[0])};
    std::size_t precision = 64;
    for (std::size_t index = precisions.size(); index-- > 0;) {
        const std::size_t target = precisions[index];
        // odd_value * inverse = 1 + 2^precision * h (mod 2^target). Then
        // inverse * (2 - odd_value * inverse) = inverse - 2^precision *
        // (inverse * h), so the new bits are -(inverse * h) mod
        // 2^(target - precision), placed above the old ones.
        const Words product = multiply_modulo_power_of_two(odd_value, inverse, target);
        if (!is_one(truncate_to_bits(product, precision))) {
            report_failed_self_check();
        }
        const std::size_t new_bits = target - precision;
        Words correction = multiply_modulo_power_of_two(inverse, shift_right(product, precision), new_bits);
        negate_modulo_power_of_two(correction, new_bits);
        inverse = add(inverse, shift_left(correction, precision));
        precision = target;
    }
    truncate_in_place(inverse, bits);
    return inverse;
}

// ### Roots ###

Words integer_square_root(const Words& a) {
    return root_of_normalized(normalized_copy(a), 2);
}

Words integer_root(const Words& a, unsigned k) {
    if (k == 0) {
        throw std::domain_error("The root index is 0. Use a root index of 1 or more.");
    }
    if (k == 1) {
        return normalized_copy(a);
    }
    return root_of_normalized(normalized_copy(a), k);
}

// ### Powers Modulo a Number ###

Words power_modulo(const Words& base, const Words& exponent, const Words& modulus) {
    const Words reduced_modulus = normalized_copy(modulus);
    if (reduced_modulus.empty()) {
        throw std::domain_error("The modulus is zero. Use a modulus of 1 or more.");
    }
    if (is_one(reduced_modulus)) {
        return Words();
    }
    if (significant_length(exponent) == 0) {
        return Words{1};
    }
    const Words reduced_base = divide(base, reduced_modulus).remainder;
    if (reduced_base.empty()) {
        return Words();
    }
    if ((reduced_modulus[0] & 1u) != 0) {
        return power_modulo_odd(reduced_base, exponent, reduced_modulus);
    }

    // ### Even Modulus ###
    // modulus = 2^twos * m with m odd: the power modulo m and the power
    // modulo 2^twos, joined by the Chinese remainder theorem.
    const std::size_t twos = trailing_zero_bits(reduced_modulus);
    const Words odd_part = shift_right(reduced_modulus, twos);
    const Words two_power_part = power_modulo_power_of_two(reduced_base, exponent, twos);
    if (is_one(odd_part)) {
        return two_power_part;
    }
    const Words base_modulo_odd_part = divide(reduced_base, odd_part).remainder;
    const Words odd_part_result =
        base_modulo_odd_part.empty() ? Words() : power_modulo_odd(base_modulo_odd_part, exponent, odd_part);
    Words result = join_odd_and_power_of_two_parts(odd_part_result, two_power_part, odd_part, twos);
    Words result_low = result;
    truncate_in_place(result_low, twos);
    if (compare(result, reduced_modulus) >= 0 || result_low != two_power_part) {
        report_failed_self_check();
    }
    return result;
}

Words power_modulo_power_of_two(const Words& base, const Words& exponent, std::size_t bits) {
    if (bits == 0) {
        return Words();
    }
    if (significant_length(exponent) == 0) {
        return Words{1};
    }
    Words reduced_base = normalized_copy(base);
    truncate_in_place(reduced_base, bits);
    if (reduced_base.empty()) {
        return Words();
    }
    if (bits <= 64) {
        const Word result = power_modulo_word_power_of_two(reduced_base[0], exponent, bits);
        return result == 0 ? Words() : Words{result};
    }
    Words result = reduced_base;
    for (std::size_t position = bit_length_of(exponent) - 1; position-- > 0 && !result.empty();) {
        result = square(result);
        truncate_in_place(result, bits);
        if (bit_at(exponent, position)) {
            result = multiply_modulo_power_of_two(result, reduced_base, bits);
        }
    }
    return result;
}

Words truncate_to_bits(const Words& a, std::size_t bits) {
    Words result = low_words(a, (bits + 63) / 64);
    truncate_in_place(result, bits);
    return result;
}

Words multiply_modulo_power_of_two(const Words& a, const Words& b, std::size_t bits) {
    Words product = multiply(truncate_to_bits(a, bits), truncate_to_bits(b, bits));
    truncate_in_place(product, bits);
    return product;
}

Words subtract_modulo_power_of_two(const Words& a, const Words& b, std::size_t bits) {
    const Words low_a = truncate_to_bits(a, bits);
    const Words low_b = truncate_to_bits(b, bits);
    if (compare(low_a, low_b) >= 0) {
        return subtract(low_a, low_b);
    }
    Words difference = subtract(low_b, low_a);
    negate_modulo_power_of_two(difference, bits);
    return difference;
}

Words divide_exactly_modulo_power_of_two(const Words& value, Word odd_divisor, std::size_t bits) {
    if ((odd_divisor & 1u) == 0) {
        throw std::domain_error("The divisor is even, so it has no inverse modulo a power of 2. Use an odd divisor.");
    }
    Words quotient = truncate_to_bits(value, bits);
    quotient.resize((bits + 63) / 64, 0);
    const Word divisor_inverse = inverse_modulo_2_to_64(odd_divisor);
    // Word i of the quotient makes word i of what is left zero; the high
    // word of its product with the divisor, and any borrow, is taken from
    // the next word.
    Word carry = 0;
    for (Word& word : quotient) {
        Word borrow = 0;
        const Word left = subtract_with_borrow(word, carry, borrow);
        word = left * divisor_inverse;
        carry = multiply_full(word, odd_divisor).high + borrow;
    }
    truncate_in_place(quotient, bits);
    return quotient;
}

// ### Montgomery Form ###

Words to_montgomery(const BigMontgomery& modulus, const Words& value) {
    const std::size_t k = modulus.size();
    const Words modulus_words(modulus.modulus(), modulus.modulus() + k);
    const Words reduced = divide(value, modulus_words).remainder;
    Words result = divide(shift_left(reduced, 64 * k), modulus_words).remainder;
    result.resize(k, 0);
    return result;
}

Words from_montgomery(const BigMontgomery& modulus, const Word* value) {
    const std::size_t k = modulus.size();
    Words plain_one(k, 0);
    plain_one[0] = 1;
    Words result(k);
    modulus.multiply(value, plain_one.data(), result.data());
    normalize(result);
    return result;
}

void add_modulo(const BigMontgomery& modulus, const Word* a, const Word* b, Word* result) noexcept {
    const std::size_t k = modulus.size();
    Word carry = 0;
    for (std::size_t i = 0; i < k; ++i) {
        result[i] = add_with_carry(a[i], b[i], carry);
    }
    if (carry != 0 || compare_words(result, modulus.modulus(), k) >= 0) {
        subtract_words(result, modulus.modulus(), k);
    }
}

void subtract_modulo(const BigMontgomery& modulus, const Word* a, const Word* b, Word* result) noexcept {
    const std::size_t k = modulus.size();
    Word borrow = 0;
    for (std::size_t i = 0; i < k; ++i) {
        result[i] = subtract_with_borrow(a[i], b[i], borrow);
    }
    if (borrow != 0) {
        const Word* n = modulus.modulus();
        Word carry = 0;
        for (std::size_t i = 0; i < k; ++i) {
            result[i] = add_with_carry(result[i], n[i], carry);
        }
    }
}


// ### Montgomery Arithmetic for Large Moduli ###

LargeMontgomery::LargeMontgomery(const Words& odd_modulus) : modulus_(normalized_copy(odd_modulus)) {
    if (modulus_.empty() || (modulus_[0] & 1u) == 0 || compare(modulus_, Words{3}) < 0) {
        throw std::domain_error("The modulus is even or below 3. Use an odd modulus of 3 or more.");
    }
    const std::size_t radix_bits = 64 * size();
    negative_inverse_ = inverse_modulo_power_of_two(modulus_, radix_bits);
    negate_modulo_power_of_two(negative_inverse_, radix_bits);
    one_ = divide(shift_left(Words{1}, radix_bits), modulus_).remainder;
}

Words LargeMontgomery::to_montgomery(const Words& value) const {
    const Words reduced = divide(value, modulus_).remainder;
    return divide(shift_left(reduced, 64 * size()), modulus_).remainder;
}

Words LargeMontgomery::from_montgomery(const Words& value) const {
    return reduce(value);
}

Words LargeMontgomery::multiply(const Words& a, const Words& b) const {
    return reduce(::prime_capacitor::detail::multiply(a, b));
}

Words LargeMontgomery::square(const Words& a) const {
    return reduce(::prime_capacitor::detail::square(a));
}

Words LargeMontgomery::reduce(const Words& product) const {
    const std::size_t k = size();
    // Q = mu * C mod R, so C + Q * n is a multiple of R.
    Words multiple = ::prime_capacitor::detail::multiply(low_words(product, k), negative_inverse_);
    multiple.resize(std::min(multiple.size(), k));
    normalize(multiple);
    Words sum = add(product, ::prime_capacitor::detail::multiply(multiple, modulus_));
    if (significant_length(sum.data(), std::min(sum.size(), k)) != 0) {
        report_failed_self_check();
    }
    Words result = high_words(sum, k);
    if (compare(result, modulus_) >= 0) {
        result = subtract(result, modulus_);
    }
    return result;
}

} // namespace prime_capacitor::detail
