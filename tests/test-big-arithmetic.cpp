/*
This file is part of Prime Capacitor
test-big-arithmetic.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-19
Summary: Tests of the arithmetic on natural numbers held as vectors of
         words: addition, subtraction, shifts, the schoolbook and Karatsuba
         products and squares, division, greatest common divisors, inverses,
         integer roots, powers modulo a number, and the Montgomery helpers,
         including the reduction of a sum of many products at once.
         Each result is checked against slow arithmetic written for the
         tests, or by the identity that defines it.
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

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "big-number-arithmetic.hpp"
#include "test-support.hpp"

namespace {

namespace detail = prime_capacitor::detail;
using detail::Word;
using detail::Words;
using test_support::RandomGenerator;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// The largest number of words in the products compared with the schoolbook
/// product at every size, and the sizes of the large products after them.
constexpr TierValue<std::size_t> largest_swept_product_words{80, 160};
constexpr TierValue<std::size_t> large_product_words{300, 2500};

/// The number of random pairs for each check of division, greatest common
/// divisors, and roots, and the largest size in words of those numbers.
constexpr TierValue<int> random_pair_count{150, 3000};
constexpr TierValue<std::size_t> largest_random_words{12, 48};

/// The bits of the large numbers given to division, roots, and greatest
/// common divisors, to reach Lehmer's method and the root recursion deeply.
constexpr TierValue<std::size_t> large_number_bits{20000, 200000};

/// The largest modulus, in words, for the powers compared with the slow
/// reference powers.
constexpr TierValue<std::size_t> largest_power_modulus_words{2, 5};

constexpr Word all_ones = ~Word{0};
constexpr Word top_bit = Word{1} << 63;

// ### Checks on Numbers ###

/// The words of a number in hexadecimal, top word first, for failure
/// messages. Long numbers show their top and bottom words only.
std::string hex_text(const Words& words) {
    if (words.empty()) {
        return "0";
    }
    constexpr std::size_t shown_at_each_end = 4;
    std::string text = "0x";
    char buffer[20];
    for (std::size_t index = words.size(); index-- > 0;) {
        if (words.size() > 2 * shown_at_each_end && index == words.size() - shown_at_each_end - 1) {
            text += "_(" + std::to_string(words.size() - 2 * shown_at_each_end) + " words left out)";
            index = shown_at_each_end;
        }
        std::snprintf(buffer, sizeof buffer, "_%016llx", static_cast<unsigned long long>(words[index]));
        text += buffer;
    }
    return text;
}

/// Fails when actual differs from expected, and prints both numbers. The
/// text is built only for a failure, so large numbers cost nothing extra.
void check_words(const Words& actual, const Words& expected, const char* expression, const std::string& input,
                 const char* file, int line) {
    ++test_support::counters().checks;
    if (actual != expected) {
        test_support::report_failure(file, line, input,
                                     std::string(expression) + " gave " + hex_text(actual) +
                                         ", but the expected value is " + hex_text(expected) + ".");
    }
}

#define CHECK_WORDS(input, actual, expected) check_words((actual), (expected), #actual, (input), __FILE__, __LINE__)

/// The name of the exception that operation throws, or "no exception".
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::domain_error& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::domain_error";
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

// ### Reference Arithmetic ###

// The functions below are written for clarity and share no code with the
// library. Products come from test_support::multiply_words, which builds each
// product of two words from 32-bit halves. Division works one bit at a time.

using test_support::ReferenceWords;
using test_support::remove_top_zero_words;

/// Compares a and b, which must be normalized: -1, 0, or 1.
int reference_compare(const ReferenceWords& a, const ReferenceWords& b) noexcept {
    if (a.size() != b.size()) {
        return a.size() < b.size() ? -1 : 1;
    }
    for (std::size_t index = a.size(); index-- > 0;) {
        if (a[index] != b[index]) {
            return a[index] < b[index] ? -1 : 1;
        }
    }
    return 0;
}

/// a -= b, for normalized a >= b.
void reference_subtract_in_place(ReferenceWords& a, const ReferenceWords& b) noexcept {
    bool borrow = false;
    for (std::size_t index = 0; index < a.size(); ++index) {
        const Word subtrahend = index < b.size() ? b[index] : 0;
        const Word before = a[index];
        a[index] = before - subtrahend - (borrow ? 1 : 0);
        borrow = before < subtrahend || (before == subtrahend && borrow);
    }
    remove_top_zero_words(a);
}

/// a = 2a + bit.
void reference_double_and_add(ReferenceWords& a, bool bit) {
    Word carry = bit ? 1 : 0;
    for (Word& word : a) {
        const Word next_carry = word >> 63;
        word = (word << 1) | carry;
        carry = next_carry;
    }
    if (carry != 0) {
        a.push_back(carry);
    }
}

/// a = floor(a / 2).
void reference_halve(ReferenceWords& a) noexcept {
    for (std::size_t index = 0; index < a.size(); ++index) {
        const Word high = index + 1 < a.size() ? a[index + 1] : 0;
        a[index] = (a[index] >> 1) | (high << 63);
    }
    remove_top_zero_words(a);
}

bool reference_bit(const ReferenceWords& a, std::size_t position) noexcept {
    return position / 64 < a.size() && ((a[position / 64] >> (position % 64)) & 1u) != 0;
}

/// The quotient and remainder of a / b, for b other than zero, by long
/// division one bit at a time.
std::pair<ReferenceWords, ReferenceWords> reference_divide(const ReferenceWords& a, const ReferenceWords& b) {
    ReferenceWords quotient(a.size(), 0);
    ReferenceWords remainder;
    for (std::size_t position = test_support::bit_length_of_words(a); position-- > 0;) {
        reference_double_and_add(remainder, reference_bit(a, position));
        if (reference_compare(remainder, b) >= 0) {
            reference_subtract_in_place(remainder, b);
            quotient[position / 64] |= Word{1} << (position % 64);
        }
    }
    remove_top_zero_words(quotient);
    return {quotient, remainder};
}

/// The greatest common divisor by the binary method of Stein.
ReferenceWords reference_gcd(ReferenceWords a, ReferenceWords b) {
    if (a.empty()) {
        return b;
    }
    if (b.empty()) {
        return a;
    }
    std::size_t shared_twos = 0;
    while (!reference_bit(a, 0) && !reference_bit(b, 0)) {
        reference_halve(a);
        reference_halve(b);
        ++shared_twos;
    }
    while (!reference_bit(a, 0)) {
        reference_halve(a);
    }
    while (!b.empty()) {
        while (!reference_bit(b, 0)) {
            reference_halve(b);
        }
        if (reference_compare(a, b) > 0) {
            std::swap(a, b);
        }
        reference_subtract_in_place(b, a);
    }
    for (std::size_t step = 0; step < shared_twos; ++step) {
        reference_double_and_add(a, false);
    }
    return a;
}

/// base^exponent mod modulus, by products and divisions written for the tests.
ReferenceWords reference_power_modulo(const ReferenceWords& base, const ReferenceWords& exponent,
                                      const ReferenceWords& modulus) {
    ReferenceWords result = reference_divide(ReferenceWords{1}, modulus).second;
    const ReferenceWords reduced_base = reference_divide(base, modulus).second;
    for (std::size_t position = test_support::bit_length_of_words(exponent); position-- > 0;) {
        result = reference_divide(test_support::multiply_words(result, result), modulus).second;
        if (reference_bit(exponent, position)) {
            result = reference_divide(test_support::multiply_words(result, reduced_base), modulus).second;
        }
    }
    return result;
}

/// 2^exponent.
ReferenceWords reference_power_of_two(std::size_t exponent) {
    ReferenceWords value(exponent / 64 + 1, 0);
    value[exponent / 64] = Word{1} << (exponent % 64);
    return value;
}

/// x^k by repeated products.
ReferenceWords reference_power(const ReferenceWords& x, unsigned k) {
    ReferenceWords result{1};
    for (unsigned step = 0; step < k; ++step) {
        result = test_support::multiply_words(result, x);
    }
    return result;
}

// ### Test Numbers ###

/// A number of exactly count words, with a nonzero top word.
Words random_words(RandomGenerator& random, std::size_t count) {
    Words words(count);
    for (Word& word : words) {
        word = random.next();
    }
    if (count > 0 && words.back() == 0) {
        words.back() = 1;
    }
    return words;
}

/// A number of exactly count words in one of several shapes that stress the
/// carries: random words, all bits set, a power of two, a power of two minus
/// one, sparse words, and words of mostly zeros and ones.
Words shaped_words(RandomGenerator& random, std::size_t count, unsigned shape) {
    if (count == 0) {
        return Words();
    }
    Words words(count, 0);
    switch (shape % 6) {
    case 0:
        return random_words(random, count);
    case 1:
        words.assign(count, all_ones);
        return words;
    case 2:
        words.back() = Word{1} << random.next_below(64);
        return words;
    case 3:
        words.assign(count, all_ones);
        words.back() = all_ones >> random.next_below(64);
        return words;
    case 4:
        for (std::size_t index = 0; index < count; index += 1 + static_cast<std::size_t>(random.next_below(5))) {
            words[index] = random.next();
        }
        words.back() |= top_bit;
        return words;
    default:
        for (Word& word : words) {
            const Word choice = random.next_below(4);
            word = choice == 0 ? 0 : choice == 1 ? all_ones : choice == 2 ? top_bit : 1;
        }
        words.back() |= 1;
        return words;
    }
}

/// A random number of exactly bits bits, for bits of 1 or more.
Words random_number_with_bits(RandomGenerator& random, std::size_t bits) {
    Words words = random_words(random, (bits + 63) / 64);
    const unsigned top_bits = static_cast<unsigned>((bits - 1) % 64 + 1);
    words.back() = (words.back() & (all_ones >> (64 - top_bits))) | (Word{1} << (top_bits - 1));
    return words;
}

/// A random number of 1 to bits bits, with the number of bits chosen at random.
Words random_number_up_to_bits(RandomGenerator& random, std::size_t bits) {
    return random_number_with_bits(random, 1 + static_cast<std::size_t>(random.next_below(bits)));
}

std::string size_label(std::size_t a_count, std::size_t b_count) {
    return std::to_string(a_count) + " by " + std::to_string(b_count) + " words";
}

// ### Comparison, Addition, Subtraction, and Shifts ###

void check_addition_and_subtraction() {
    RandomGenerator random(0x5A17C0DE00000001u);
    for (std::size_t a_count = 0; a_count <= 9; ++a_count) {
        for (std::size_t b_count = 0; b_count <= 9; ++b_count) {
            for (unsigned shape = 0; shape < 12; ++shape) {
                const Words a = shaped_words(random, a_count, shape);
                const Words b = shaped_words(random, b_count, shape / 2 + 1);
                const std::string label = size_label(a_count, b_count) + ", shape " + std::to_string(shape);
                const Words sum = detail::add(a, b);
                CHECK_WORDS(label, sum, test_support::add_words(a, b));
                CHECK_WORDS(label, detail::subtract(sum, b), a);
                CHECK_WORDS(label, detail::subtract(sum, a), b);
                CHECK_EQUAL_AT(label, detail::compare(a, b), reference_compare(a, b));
                CHECK_EQUAL_AT(label, detail::compare(sum, a) >= 0, true);
                if (reference_compare(a, b) >= 0) {
                    ReferenceWords difference = a;
                    reference_subtract_in_place(difference, b);
                    CHECK_WORDS(label, detail::subtract(a, b), difference);
                } else {
                    CHECK_EQUAL_AT(label, exception_thrown_by([&] { detail::subtract(a, b); }),
                                   std::string("std::domain_error"));
                }
            }
        }
    }

    // Zero words at the top of an input are ignored, and results are
    // normalized.
    const Words padded{5, 0, 0};
    CHECK_EQUAL(detail::compare(padded, Words{5}), 0);
    CHECK_WORDS("padded", detail::add(padded, Words{}), Words{5});
    CHECK_WORDS("padded", detail::subtract(padded, Words{5, 0}), Words{});
    CHECK_WORDS("carry", detail::add(Words{all_ones, all_ones}, Words{1}), (Words{0, 0, 1}));
    CHECK_WORDS("borrow", detail::subtract(Words{0, 0, 1}, Words{1}), (Words{all_ones, all_ones}));
}

void check_shifts() {
    RandomGenerator random(0x5A17C0DE00000002u);
    for (std::size_t count = 0; count <= 6; ++count) {
        for (unsigned shape = 0; shape < 6; ++shape) {
            const Words a = shaped_words(random, count, shape);
            for (const std::size_t bits : {std::size_t{0}, std::size_t{1}, std::size_t{17}, std::size_t{63},
                                           std::size_t{64}, std::size_t{65}, std::size_t{128}, std::size_t{200}}) {
                const std::string label = std::to_string(count) + " words, shift " + std::to_string(bits);
                const Words shifted = detail::shift_left(a, bits);
                CHECK_WORDS(label, shifted, test_support::multiply_words(a, reference_power_of_two(bits)));
                CHECK_WORDS(label, detail::shift_right(shifted, bits), a);
                CHECK_WORDS(label, detail::shift_right(a, bits), reference_divide(a, reference_power_of_two(bits)).first);
            }
        }
    }
    CHECK_WORDS("past the top", detail::shift_right(Words{all_ones, all_ones}, 128), Words{});
    CHECK_WORDS("zero", detail::shift_left(Words{}, 1000), Words{});
}

// ### Products and Squares ###

/// Compares the Karatsuba product, with several thresholds, and the chosen
/// product with the schoolbook product, and that with the reference product
/// for the smaller sizes.
void check_one_product(const Words& a, const Words& b, const std::string& label, bool with_reference) {
    const Words expected = detail::multiply_schoolbook(a, b);
    if (with_reference) {
        CHECK_WORDS(label, expected, test_support::multiply_words(a, b));
    }
    for (const std::size_t threshold : {std::size_t{0}, std::size_t{2}, std::size_t{3}, std::size_t{5},
                                        detail::karatsuba_threshold_words}) {
        CHECK_WORDS(label + ", threshold " + std::to_string(threshold), detail::multiply_karatsuba(a, b, threshold),
                    expected);
    }
    CHECK_WORDS(label, detail::multiply(a, b), expected);
    CHECK_WORDS(label, detail::multiply(b, a), expected);
}

void check_one_square(const Words& a, const std::string& label) {
    const Words expected = detail::multiply_schoolbook(a, a);
    for (const std::size_t threshold : {std::size_t{0}, std::size_t{2}, std::size_t{3}, std::size_t{5},
                                        detail::karatsuba_square_threshold_words}) {
        CHECK_WORDS(label + ", threshold " + std::to_string(threshold), detail::square_karatsuba(a, threshold),
                    expected);
    }
    CHECK_WORDS(label, detail::square(a), expected);
    CHECK_WORDS(label, detail::multiply(a, a), expected); // The same vector twice takes the path of square.

    // square_into writes into buffers the caller owns, which is how the
    // Lucas-Lehmer recurrence squares the same size every round. It must
    // agree with the schoolbook square at every threshold and on both
    // multiplication loops.
    if (!a.empty()) {
        const std::size_t count = a.size();
        for (const std::size_t threshold : {std::size_t{2}, detail::karatsuba_square_threshold_words,
                                            detail::repeated_square_karatsuba_threshold_rows,
                                            detail::repeated_square_karatsuba_threshold_portable}) {
            for (const bool rows : {false, detail::row_kernel_available()}) {
                Words product(2 * count, 0);
                Words scratch(detail::square_scratch_words(count, threshold), 0);
                detail::square_into(a.data(), count, product.data(), scratch.data(), threshold, rows);
                while (!product.empty() && product.back() == 0) {
                    product.pop_back();
                }
                CHECK_WORDS(label + ", square_into threshold " + std::to_string(threshold) + (rows ? ", rows" : ""),
                            product, expected);
            }
        }
    }
}

void check_products() {
    RandomGenerator random(0x5A17C0DE00000003u);
    const std::size_t largest = largest_swept_product_words.value();

    // Balanced products and squares of every size, in every shape.
    for (std::size_t count = 0; count <= largest; ++count) {
        for (unsigned shape = 0; shape < 6; ++shape) {
            const Words a = shaped_words(random, count, shape);
            const Words b = shaped_words(random, count, shape + 3);
            const std::string label = size_label(count, count) + ", shape " + std::to_string(shape);
            check_one_product(a, b, label, count <= 24);
            check_one_square(a, label);
        }
    }

    // Unbalanced products, including a long factor that is not a whole
    // number of pieces of the short one, and sizes just past the threshold.
    const std::size_t threshold = detail::karatsuba_threshold_words;
    const std::pair<std::size_t, std::size_t> unbalanced_sizes[] = {
        {1, 50},
        {2, 77},
        {5, 41},
        {threshold - 1, 3 * threshold},
        {threshold, 3 * threshold},
        {threshold, 3 * threshold + 1},
        {threshold + 1, 2 * threshold + 3},
        {threshold + 7, 5 * threshold + 11},
        {2 * threshold, 2 * threshold + 1},
        {3 * threshold + 2, 7 * threshold + 5},
    };
    for (const auto& [short_count, long_count] : unbalanced_sizes) {
        for (unsigned shape = 0; shape < 6; ++shape) {
            const Words a = shaped_words(random, short_count, shape);
            const Words b = shaped_words(random, long_count, shape + 1);
            check_one_product(a, b, size_label(short_count, long_count) + ", shape " + std::to_string(shape),
                              long_count <= 100);
        }
    }

    // Large products through several levels of the Karatsuba method at the
    // real thresholds.
    const std::size_t large = large_product_words.value();
    for (unsigned shape = 0; shape < 6; ++shape) {
        const Words a = shaped_words(random, large, shape);
        const Words b = shaped_words(random, large - 13, shape + 2);
        const std::string label = size_label(large, large - 13) + ", shape " + std::to_string(shape);
        CHECK_WORDS(label, detail::multiply(a, b), detail::multiply_schoolbook(a, b));
        CHECK_WORDS(label, detail::square(a), detail::multiply_schoolbook(a, a));
    }

    // Zero times anything is zero, and inputs with zero words at the top give
    // normalized results.
    CHECK_WORDS("zero", detail::multiply(Words{}, Words{1, 2, 3}), Words{});
    CHECK_WORDS("zero", detail::square(Words{0, 0}), Words{});
    CHECK_WORDS("padded", detail::multiply(Words{3, 0}, Words{5, 0, 0}), Words{15});
}

// ### Division ###

/// Checks one division against the reference, or by its identity alone when
/// the numbers are too large for the reference to be quick.
void check_one_division(const Words& a, const Words& b, const std::string& label, bool with_reference) {
    const detail::DivisionResult result = detail::divide(a, b);
    if (with_reference) {
        const auto [quotient, remainder] = reference_divide(a, b);
        CHECK_WORDS(label, result.quotient, quotient);
        CHECK_WORDS(label, result.remainder, remainder);
    }
    CHECK_AT(label, detail::compare(result.remainder, b) < 0);
    CHECK_WORDS(label, detail::add(detail::multiply(result.quotient, b), result.remainder), a);
}

void check_division() {
    RandomGenerator random(0x5A17C0DE00000004u);

    // Every pair of numbers of up to four words built from the words that
    // reach the rare branches of algorithm D: a top word equal to the
    // divisor's top word, and an estimate 2 too large that needs a divisor
    // added back.
    const Word edge_words[] = {0, 1, top_bit - 1, top_bit, all_ones - 1, all_ones};
    const std::size_t edge_count = sizeof edge_words / sizeof edge_words[0];
    for (std::size_t divisor_count = 2; divisor_count <= 3; ++divisor_count) {
        std::size_t divisor_combinations = 1;
        for (std::size_t i = 0; i < divisor_count; ++i) {
            divisor_combinations *= edge_count;
        }
        for (std::size_t divisor_index = 0; divisor_index < divisor_combinations; ++divisor_index) {
            Words divisor(divisor_count);
            std::size_t digits = divisor_index;
            for (Word& word : divisor) {
                word = edge_words[digits % edge_count];
                digits /= edge_count;
            }
            if (divisor.back() == 0) {
                continue;
            }
            for (std::size_t numerator_index = 0; numerator_index < edge_count * edge_count * edge_count * edge_count;
                 numerator_index += 1 + static_cast<std::size_t>(random.next_below(3))) {
                Words numerator(4);
                digits = numerator_index;
                for (Word& word : numerator) {
                    word = edge_words[digits % edge_count];
                    digits /= edge_count;
                }
                remove_top_zero_words(numerator);
                check_one_division(numerator, divisor, "edge words " + hex_text(numerator) + " / " + hex_text(divisor),
                                   true);
            }
        }
    }

    // The pattern from the test of divmnu in Warren's Hacker's Delight that
    // makes the estimate too large, written with 64-bit words.
    check_one_division(Words{0, 0, top_bit, top_bit - 1}, Words{1, 0, top_bit}, "add-back pattern", true);
    check_one_division(Words{0, 0xFFFE, 0, top_bit}, Words{0xFFFF, top_bit}, "add-back pattern", true);

    // Random sizes and shapes, compared with long division.
    const std::size_t largest = largest_random_words.value();
    for (int pair = 0; pair < random_pair_count.value(); ++pair) {
        const std::size_t a_count = 1 + static_cast<std::size_t>(random.next_below(largest));
        const std::size_t b_count = 1 + static_cast<std::size_t>(random.next_below(a_count + 1));
        const Words a = shaped_words(random, a_count, static_cast<unsigned>(random.next_below(6)));
        const Words b = shaped_words(random, b_count, static_cast<unsigned>(random.next_below(6)));
        check_one_division(a, b, size_label(a_count, b_count), true);
        check_one_division(b, a, size_label(b_count, a_count), true);
    }

    // Large divisions, by their identity.
    const std::size_t large_words = large_number_bits.value() / 64;
    for (const std::size_t divisor_words : {std::size_t{2}, std::size_t{17}, large_words / 3, large_words - 1}) {
        const Words a = random_words(random, large_words);
        const Words b = random_words(random, divisor_words);
        check_one_division(a, b, size_label(large_words, divisor_words), false);
    }

    // Division by one word.
    for (const Word divisor : {Word{1}, Word{2}, Word{3}, Word{10}, top_bit, top_bit + 1, all_ones, Word{0x12345}}) {
        for (std::size_t count = 0; count <= 5; ++count) {
            const Words a = shaped_words(random, count, static_cast<unsigned>(count));
            Words quotient = a;
            const Word remainder = detail::divide_by_word(quotient, divisor);
            const auto [expected_quotient, expected_remainder] = reference_divide(a, Words{divisor});
            const std::string label = hex_text(a) + " / " + hex_text(Words{divisor});
            CHECK_WORDS(label, quotient, expected_quotient);
            CHECK_WORDS(label, remainder == 0 ? Words() : Words{remainder}, expected_remainder);
        }
    }

    CHECK_EQUAL(exception_thrown_by([] { detail::divide(Words{1}, Words{}); }), std::string("std::domain_error"));
    CHECK_EQUAL(exception_thrown_by([] { detail::divide(Words{1}, Words{0, 0}); }), std::string("std::domain_error"));
    CHECK_EQUAL(exception_thrown_by([] {
                    Words value{1};
                    detail::divide_by_word(value, 0);
                }),
                std::string("std::domain_error"));
    CHECK_WORDS("zero", detail::divide(Words{}, Words{7}).quotient, Words{});
    CHECK_WORDS("smaller", detail::divide(Words{7}, Words{1, 1}).remainder, Words{7});
}

// ### Greatest Common Divisor and Inverses ###

/// Checks gcd(a, b) by its definition: it divides both numbers, and the
/// quotients share no factor. With the reference, also checks the value.
void check_one_gcd(const Words& a, const Words& b, const std::string& label, bool with_reference) {
    const Words divisor = detail::gcd(a, b);
    CHECK_WORDS(label, detail::gcd(b, a), divisor);
    if (with_reference) {
        CHECK_WORDS(label, divisor, reference_gcd(a, b));
    }
    if (divisor.empty()) {
        CHECK_AT(label, a.empty() && b.empty());
        return;
    }
    const detail::DivisionResult a_part = detail::divide(a, divisor);
    const detail::DivisionResult b_part = detail::divide(b, divisor);
    CHECK_AT(label, a_part.remainder.empty() && b_part.remainder.empty());
    const Words rest = detail::gcd(a_part.quotient, b_part.quotient);
    CHECK_AT(label, rest == Words{1} || (a_part.quotient.empty() && b_part.quotient == Words{1}) ||
                        (b_part.quotient.empty() && a_part.quotient == Words{1}));
}

/// Checks the inverse of a modulo m by its definition, or checks that a and
/// m share a factor when there is no inverse.
void check_one_inverse(const Words& a, const Words& m, const std::string& label) {
    const std::optional<Words> inverse = detail::inverse_modulo(a, m);
    const bool coprime = detail::gcd(a, m) == Words{1} || m == Words{1};
    CHECK_EQUAL_AT(label, inverse.has_value(), coprime);
    if (!inverse) {
        return;
    }
    CHECK_AT(label, detail::compare(*inverse, m) < 0);
    const Words product_remainder = detail::divide(detail::multiply(a, *inverse), m).remainder;
    CHECK_WORDS(label, product_remainder, m == Words{1} ? Words() : Words{1});
}

void check_gcd_and_inverses() {
    RandomGenerator random(0x5A17C0DE00000005u);

    CHECK_WORDS("zero", detail::gcd(Words{}, Words{}), Words{});
    CHECK_WORDS("zero", detail::gcd(Words{12}, Words{}), Words{12});
    CHECK_WORDS("zero", detail::gcd(Words{}, Words{0, 1}), (Words{0, 1}));

    // Consecutive Fibonacci numbers are the slowest case of Euclid's
    // algorithm, with every quotient 1, and they share no factor.
    Words previous{1};
    Words current{1};
    for (int index = 0; index < 3000; ++index) {
        Words next = detail::add(previous, current);
        previous = std::move(current);
        current = std::move(next);
        if (index % 97 == 0) {
            CHECK_WORDS("Fibonacci " + std::to_string(index), detail::gcd(previous, current), Words{1});
            check_one_inverse(previous, current, "Fibonacci " + std::to_string(index));
        }
    }

    // Random pairs with a random shared factor, compared with Stein's method.
    const std::size_t largest = largest_random_words.value();
    for (int pair = 0; pair < random_pair_count.value(); ++pair) {
        // Each random choice is its own statement, because the order in
        // which a compiler evaluates function arguments is not fixed, and the
        // same seed must give the same numbers with every compiler.
        const std::size_t shared_count = static_cast<std::size_t>(random.next_below(largest / 2 + 1));
        const unsigned shared_shape = static_cast<unsigned>(random.next_below(6));
        const Words shared = shaped_words(random, shared_count, shared_shape);
        const std::size_t a_count = 1 + static_cast<std::size_t>(random.next_below(largest));
        const unsigned a_shape = static_cast<unsigned>(random.next_below(6));
        const Words a = detail::multiply(shared, shaped_words(random, a_count, a_shape));
        const std::size_t b_count = static_cast<std::size_t>(random.next_below(largest));
        const unsigned b_shape = static_cast<unsigned>(random.next_below(6));
        const Words b = detail::multiply(shared, shaped_words(random, b_count, b_shape));
        const std::string label = size_label(a.size(), b.size()) + ", pair " + std::to_string(pair);
        check_one_gcd(a, b, label, true);
        if (!b.empty()) {
            check_one_inverse(a, b, label);
            check_one_inverse(detail::add(a, Words{1}), b, label);
        }
    }

    // Large numbers with a large shared factor, through many rounds of
    // Lehmer's method.
    const std::size_t large_words = large_number_bits.value() / 64 / 8;
    const Words shared = random_words(random, large_words / 3);
    const Words a = detail::multiply(shared, random_words(random, large_words));
    const Words b = detail::multiply(shared, random_words(random, large_words - 5));
    check_one_gcd(a, b, "large", false);
    CHECK_AT("large", detail::divide(detail::gcd(a, b), shared).remainder.empty());
    check_one_inverse(detail::add(a, Words{1}), b, "large");

    // Inverses modulo small and special moduli.
    check_one_inverse(Words{5}, Words{1}, "modulus 1");
    check_one_inverse(Words{}, Words{1}, "modulus 1");
    check_one_inverse(Words{}, Words{7}, "zero");
    check_one_inverse(Words{3}, Words{0, 1}, "modulus 2^64");
    check_one_inverse(Words{4}, Words{0, 1}, "modulus 2^64");
    check_one_inverse(Words{all_ones, all_ones, 5}, Words{all_ones, all_ones}, "larger than the modulus");
    CHECK_EQUAL(exception_thrown_by([] { detail::inverse_modulo(Words{3}, Words{}); }), std::string("std::domain_error"));
}

// ### Roots ###

/// Checks floor(a^(1/k)) by its definition: root^k <= a < (root + 1)^k.
void check_one_root(const Words& a, unsigned k, const std::string& label) {
    const Words root = k == 2 ? detail::integer_square_root(a) : detail::integer_root(a, k);
    const Words a_normalized = [&] {
        Words copy = a;
        remove_top_zero_words(copy);
        return copy;
    }();
    CHECK_AT(label, reference_compare(reference_power(root, k), a_normalized) <= 0);
    CHECK_AT(label, reference_compare(reference_power(test_support::add_words(root, Words{1}), k), a_normalized) > 0);
}

void check_roots() {
    RandomGenerator random(0x5A17C0DE00000006u);
    const std::size_t largest_bits = largest_random_words.value() * 64;
    for (int pair = 0; pair < random_pair_count.value(); ++pair) {
        const Words a = random_number_up_to_bits(random, largest_bits);
        const std::string label = std::to_string(test_support::bit_length_of_words(a)) + " bits";
        for (const unsigned k : {2u, 3u, 4u, 5u, 7u, 13u}) {
            check_one_root(a, k, label + ", root " + std::to_string(k));
        }
        // Exact powers, and one less than them.
        const Words base = random_number_up_to_bits(random, largest_bits / 4);
        for (const unsigned k : {2u, 3u, 5u}) {
            const Words power = reference_power(base, k);
            const std::string power_label = label + ", power " + std::to_string(k);
            CHECK_WORDS(power_label, detail::integer_root(power, k), base);
            CHECK_WORDS(power_label, detail::integer_root(detail::subtract(power, Words{1}), k),
                        detail::subtract(base, Words{1}));
        }
    }
    for (std::size_t bits = 0; bits <= 200; ++bits) {
        const Words power = reference_power_of_two(bits);
        check_one_root(power, 2, "2^" + std::to_string(bits));
        check_one_root(detail::subtract(power, Words{1}), 2, "2^" + std::to_string(bits) + " - 1");
        check_one_root(power, 3, "2^" + std::to_string(bits));
    }
    // Roots with an index as large as the number of bits, or larger.
    const Words three_words = random_words(random, 3);
    for (const unsigned k : {64u, 100u, 191u, 192u, 193u, 1000u}) {
        check_one_root(three_words, k, "3 words, root " + std::to_string(k));
    }
    CHECK_WORDS("zero", detail::integer_square_root(Words{}), Words{});
    CHECK_WORDS("zero", detail::integer_root(Words{}, 5), Words{});
    CHECK_WORDS("one", detail::integer_root(Words{1}, 5), Words{1});
    CHECK_WORDS("first root", detail::integer_root(Words{7, 9, 0}, 1), (Words{7, 9}));
    CHECK_EQUAL(exception_thrown_by([] { detail::integer_root(Words{8}, 0); }), std::string("std::domain_error"));

    // A large square root and cube root, by their definitions.
    const Words large = random_words(random, large_number_bits.value() / 64);
    for (const unsigned k : {2u, 3u}) {
        const Words root = detail::integer_root(large, k);
        Words power = Words{1};
        Words next_power = Words{1};
        const Words next = detail::add(root, Words{1});
        for (unsigned step = 0; step < k; ++step) {
            power = detail::multiply(power, root);
            next_power = detail::multiply(next_power, next);
        }
        CHECK_AT("large, root " + std::to_string(k),
                 detail::compare(power, large) <= 0 && detail::compare(next_power, large) > 0);
    }
}

// ### Powers Modulo a Number and Montgomery Form ###

void check_powers_modulo() {
    RandomGenerator random(0x5A17C0DE00000007u);

    // One-word moduli, against the 64-bit reference in test-support.hpp.
    for (int pair = 0; pair < random_pair_count.value(); ++pair) {
        const Word modulus = 1 + random.next_below(all_ones);
        const Word base = random.next();
        const Word exponent = random.next_below(1000000);
        const Word expected =
            modulus == 1 ? 0 : test_support::power_modulo(base % modulus, exponent, modulus);
        CHECK_WORDS("modulus " + std::to_string(modulus),
                    detail::power_modulo(Words{base}, exponent == 0 ? Words() : Words{exponent}, Words{modulus}),
                    expected == 0 ? Words() : Words{expected});
    }

    // Larger odd and even moduli, against the reference, with exponents
    // whose sizes cross each change of window size.
    const std::size_t exponent_bits[] = {1, 2, 16, 17, 128, 129, 1024, 1025};
    for (std::size_t modulus_count = 1; modulus_count <= largest_power_modulus_words.value(); ++modulus_count) {
        for (const bool odd : {true, false}) {
            Words modulus = random_words(random, modulus_count);
            modulus[0] = odd ? modulus[0] | 1 : modulus[0] & ~Word{1};
            if (modulus == Words{1}) {
                modulus[0] = 3;
            }
            for (const std::size_t bits : exponent_bits) {
                const Words exponent = random_number_with_bits(random, bits);
                const Words base = random_words(random, modulus_count + 1);
                const std::string label = std::to_string(modulus_count) + (odd ? " odd" : " even") + " words, " +
                                          std::to_string(test_support::bit_length_of_words(exponent)) +
                                          " exponent bits";
                CHECK_WORDS(label, detail::power_modulo(base, exponent, modulus),
                            reference_power_modulo(base, exponent, modulus));
            }
        }
    }

    // Fermat's little theorem for the Mersenne prime 2^521 - 1.
    Words mersenne(9, all_ones);
    mersenne.back() = (Word{1} << 9) - 1;
    const Words mersenne_minus_one = detail::subtract(mersenne, Words{1});
    for (const Word base : {Word{2}, Word{3}, Word{0x123456789}}) {
        CHECK_WORDS("2^521 - 1", detail::power_modulo(Words{base}, mersenne_minus_one, mersenne), Words{1});
    }

    CHECK_WORDS("exponent 0", detail::power_modulo(Words{5}, Words{}, Words{7}), Words{1});
    CHECK_WORDS("exponent 0", detail::power_modulo(Words{}, Words{}, Words{7}), Words{1});
    CHECK_WORDS("base 0", detail::power_modulo(Words{}, Words{3}, Words{7}), Words{});
    CHECK_WORDS("modulus 1", detail::power_modulo(Words{5}, Words{}, Words{1}), Words{});
    CHECK_WORDS("modulus 2", detail::power_modulo(Words{5}, Words{3}, Words{2}), Words{1});
    CHECK_EQUAL(exception_thrown_by([] { detail::power_modulo(Words{2}, Words{3}, Words{}); }),
                std::string("std::domain_error"));
}

void check_montgomery_helpers() {
    RandomGenerator random(0x5A17C0DE00000008u);
    for (std::size_t count = 1; count <= 6; ++count) {
        for (unsigned shape = 0; shape < 6; ++shape) {
            Words modulus = shaped_words(random, count, shape);
            modulus[0] |= 1;
            if (modulus == Words{1}) {
                modulus[0] = 3;
            }
            const detail::BigMontgomery arithmetic(modulus.data(), count);
            const std::string label = std::to_string(count) + " words, shape " + std::to_string(shape);

            // Given R mod n, the constructor keeps it and finds the same
            // constants as the constructor that doubles 1.
            Words radix_remainder = reference_divide(reference_power_of_two(64 * count), modulus).second;
            radix_remainder.resize(count, 0);
            CHECK_WORDS(label, arithmetic.one(), radix_remainder);
            const detail::BigMontgomery given_remainder(modulus.data(), count, radix_remainder.data());
            CHECK_WORDS(label, given_remainder.one(), arithmetic.one());
            CHECK_WORDS(label, given_remainder.minus_one(), arithmetic.minus_one());
            for (int trial = 0; trial < 8; ++trial) {
                const Words x = random_words(random, count + 1);
                const Words y = random_words(random, count);
                const Words x_reduced = reference_divide(x, modulus).second;
                const Words y_reduced = reference_divide(y, modulus).second;

                // The Montgomery form is x * 2^(64 * count) mod n, with count words.
                const Words x_form = detail::to_montgomery(arithmetic, x);
                CHECK_EQUAL_AT(label, x_form.size(), count);
                Words x_form_normalized = x_form;
                remove_top_zero_words(x_form_normalized);
                CHECK_WORDS(label, x_form_normalized,
                            reference_divide(test_support::multiply_words(x, reference_power_of_two(64 * count)),
                                             modulus)
                                .second);
                CHECK_WORDS(label, detail::from_montgomery(arithmetic, x_form.data()), x_reduced);

                // Sums and differences modulo n, with the result in a separate
                // array and in place of the first value.
                Words x_padded = x_reduced;
                Words y_padded = y_reduced;
                x_padded.resize(count, 0);
                y_padded.resize(count, 0);
                Words sum(count);
                detail::add_modulo(arithmetic, x_padded.data(), y_padded.data(), sum.data());
                remove_top_zero_words(sum);
                CHECK_WORDS(label, sum, reference_divide(test_support::add_words(x_reduced, y_reduced), modulus).second);

                Words difference = x_padded;
                detail::subtract_modulo(arithmetic, difference.data(), y_padded.data(), difference.data());
                remove_top_zero_words(difference);
                const Words expected_difference =
                    reference_divide(detail::subtract(test_support::add_words(x_reduced, modulus), y_reduced), modulus)
                        .second;
                CHECK_WORDS(label, difference, expected_difference);
            }
        }
    }
}

/// A random value below modulus, padded with zero words to count words.
/// About one value in four is modulus - 1, the largest value allowed.
Words random_value_below(RandomGenerator& random, const Words& modulus, std::size_t count) {
    Words value = random.next_below(4) == 0 ? detail::subtract(modulus, Words{1})
                                            : reference_divide(random_words(random, modulus.size() + 1), modulus).second;
    value.resize(count, 0);
    return value;
}

/// Fails unless result is below modulus and result * radix = value modulo
/// modulus, which is what result = value / radix mod modulus means.
void check_divided_by_radix(const Words& result, const ReferenceWords& value, const Words& modulus,
                            std::size_t radix_bits, const std::string& label) {
    Words normalized = result;
    remove_top_zero_words(normalized);
    CHECK_AT(label, reference_compare(normalized, modulus) < 0);
    CHECK_WORDS(label,
                reference_divide(test_support::multiply_words(normalized, reference_power_of_two(radix_bits)), modulus)
                    .second,
                reference_divide(value, modulus).second);
}

// A modulus with one extra zero word on top leaves room to add many products
// before one reduction. Each modulus shape is checked for products and for
// the reduction of P + C - Q, where P and Q are sums of 64 products and
// C = 64 * n^2 keeps the value from going below zero.
void check_wide_reduction() {
    RandomGenerator random(0x5A17C0DE00000009u);
    constexpr unsigned products_in_each_sum = 64;
    for (std::size_t count = 1; count <= 6; ++count) {
        for (unsigned shape = 0; shape < 6; ++shape) {
            Words modulus = shaped_words(random, count, shape);
            modulus[0] |= 1;
            if (modulus == Words{1}) {
                modulus[0] = 3;
            }
            const std::size_t wide_count = count + 1;
            Words wide_modulus = modulus;
            wide_modulus.push_back(0);
            const detail::BigMontgomery arithmetic(wide_modulus.data(), wide_count);
            const std::size_t radix_bits = 64 * wide_count;
            const std::string label = std::to_string(count) + " words and a zero word, shape " + std::to_string(shape);

            for (int trial = 0; trial < 4; ++trial) {
                const Words a = random_value_below(random, modulus, wide_count);
                const Words b = random_value_below(random, modulus, wide_count);
                Words product(wide_count);
                arithmetic.multiply(a.data(), b.data(), product.data());
                check_divided_by_radix(product, test_support::multiply_words(a, b), modulus, radix_bits,
                                       label + ", multiply");
            }

            for (int trial = 0; trial < 3; ++trial) {
                ReferenceWords positive_sum;
                ReferenceWords negative_sum;
                for (unsigned index = 0; index < products_in_each_sum; ++index) {
                    Words a = random_value_below(random, modulus, wide_count);
                    Words b = random_value_below(random, modulus, wide_count);
                    Words c = random_value_below(random, modulus, wide_count);
                    Words d = random_value_below(random, modulus, wide_count);
                    ReferenceWords ab = test_support::multiply_words(a, b);
                    ReferenceWords cd = test_support::multiply_words(c, d);
                    remove_top_zero_words(ab);
                    remove_top_zero_words(cd);
                    positive_sum = test_support::add_words(positive_sum, ab);
                    negative_sum = test_support::add_words(negative_sum, cd);
                    remove_top_zero_words(positive_sum);
                    remove_top_zero_words(negative_sum);
                }
                ReferenceWords offset =
                    test_support::multiply_words(test_support::multiply_words(modulus, modulus),
                                                 ReferenceWords{products_in_each_sum});
                remove_top_zero_words(offset);
                ReferenceWords value = test_support::add_words(positive_sum, offset);
                remove_top_zero_words(value);
                reference_subtract_in_place(value, negative_sum);
                CHECK_AT(label, value.size() <= 2 * wide_count);

                Words padded = value;
                padded.resize(2 * wide_count, 0);
                Words result(wide_count);
                arithmetic.reduce_wide(padded.data(), result.data());
                check_divided_by_radix(result, value, modulus, radix_bits, label + ", reduce_wide");

                // The result may also be written over the first words of the value.
                arithmetic.reduce_wide(padded.data(), padded.data());
                padded.resize(wide_count);
                CHECK_WORDS(label + ", reduce_wide in place", padded, result);
            }
        }
    }
}

void run_tests() {
    check_addition_and_subtraction();
    check_shifts();
    check_products();
    check_division();
    check_gcd_and_inverses();
    check_roots();
    check_powers_modulo();
    check_montgomery_helpers();
    check_wide_reduction();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-big-arithmetic", argument_count, arguments, run_tests);
}
