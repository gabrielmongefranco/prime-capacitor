/*
This file is part of Prime Capacitor
test-large-numbers.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-01
Summary: Tests of the fast paths for numbers up to the full capacity of
         2,097,152 bits: divide-and-conquer division, Montgomery arithmetic
         for large moduli, powers modulo odd and even moduli, inverses
         modulo powers of 2 and even moduli, greatest common divisors,
         2-adic roots, exact roots, perfect powers, and the perfect-power
         step of the factor driver. Results are compared with slow arithmetic
         written for the tests and with values checked by exact integer
         arithmetic in Python.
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

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"

#include "big-modular.hpp"
#include "big-number-arithmetic.hpp"
#include "test-support.hpp"

namespace {

namespace detail = prime_capacitor::detail;
using detail::Word;
using detail::Words;
using prime_capacitor::BigInteger;
using prime_capacitor::FactorPart;
using prime_capacitor::PartStatus;
using test_support::RandomGenerator;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// The number of random divisions, and the largest dividend in words.
constexpr TierValue<int> random_division_count{120, 1500};
constexpr std::size_t largest_random_division_words = 600;

/// The divisor sizes in bits of the divisions of 2B by B and 3B by B bits
/// that are compared with Knuth's algorithm D.
const TierValue<std::vector<std::size_t>> structured_division_bits{{8192, 40000},
                                                                   {8192, 40000, 131072, 524288, 1048576}};

/// The number of random powers modulo a number, and of random inverses.
constexpr TierValue<int> random_power_count{60, 600};
constexpr TierValue<int> random_inverse_count{150, 1500};

/// The number of random 2-adic roots and exact roots, and the largest
/// number of bits of the powers built for the exact roots.
constexpr TierValue<int> random_root_count{150, 1500};
constexpr TierValue<std::size_t> largest_power_bits{60000, 1000000};

/// The index of the Fibonacci number whose greatest common divisor with the
/// one before it is computed. Consecutive Fibonacci numbers make every
/// quotient of Euclid's algorithm 1, the largest number of steps.
constexpr TierValue<unsigned> fibonacci_pair_index{100001, 600001};

constexpr Word all_ones = ~Word{0};
constexpr Word top_bit = Word{1} << 63;

/// 2^64 - 59, an odd exponent of 64 bits.
constexpr Word large_odd_exponent = 0xFFFFFFFFFFFFFFC5u;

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
/// Every message must end with a period.
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::domain_error& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::domain_error";
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::invalid_argument";
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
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

/// A random number of exactly bits bits, for bits of 1 or more.
Words random_number_with_bits(RandomGenerator& random, std::size_t bits) {
    Words words = random_words(random, (bits + 63) / 64);
    const unsigned top_bits = static_cast<unsigned>((bits - 1) % 64 + 1);
    words.back() = (words.back() & (all_ones >> (64 - top_bits))) | (Word{1} << (top_bits - 1));
    return words;
}

/// value without zero words at the top.
Words normalized(const Words& value) {
    return detail::add(value, Words());
}

/// 2^bits.
Words power_of_two(std::size_t bits) {
    return detail::shift_left(Words{1}, bits);
}

/// 2^bits - 1.
Words all_ones_number(std::size_t bits) {
    return detail::subtract(power_of_two(bits), Words{1});
}

std::size_t bit_length(const Words& value) {
    return detail::bit_length_of_words(value.data(), value.size());
}

std::string bits_label(const std::string& name, std::size_t bits) {
    return name + " of " + std::to_string(bits) + " bits";
}

// ### Reference Arithmetic ###

// The functions below use only the plain products, Knuth's division with a
// threshold above every size, and additions, so they share none of the fast
// paths under test.

/// The quotient and remainder by Knuth's algorithm D alone.
detail::DivisionResult knuth_divide(const Words& a, const Words& b) {
    return detail::divide_recursive(a, b, ~std::size_t{0});
}

Words knuth_remainder(const Words& a, const Words& b) {
    return knuth_divide(a, b).remainder;
}

/// base^exponent modulo modulus by squaring and multiplying, one bit at a
/// time from the top, with a remainder after each product.
Words reference_power_modulo(const Words& base, const Words& exponent, const Words& modulus) {
    Words result = knuth_remainder(Words{1}, modulus);
    const Words reduced_base = knuth_remainder(base, modulus);
    for (std::size_t position = bit_length(exponent); position-- > 0;) {
        result = knuth_remainder(detail::multiply_schoolbook(result, result), modulus);
        if (((exponent[position / 64] >> (position % 64)) & 1u) != 0) {
            result = knuth_remainder(detail::multiply_schoolbook(result, reduced_base), modulus);
        }
    }
    return result;
}

/// The greatest common divisor by Euclid's algorithm with full divisions.
Words reference_gcd(Words a, Words b) {
    while (!b.empty()) {
        Words remainder = knuth_remainder(a, b);
        a = std::move(b);
        b = std::move(remainder);
    }
    return a;
}

/// A signed number for the extended Euclid's algorithm below.
struct SignedWords {
    Words magnitude;
    bool negative = false;
};

/// a - b for signed numbers.
SignedWords signed_subtract(const SignedWords& a, const SignedWords& b) {
    if (a.negative != b.negative) {
        return SignedWords{detail::add(a.magnitude, b.magnitude), a.negative};
    }
    if (detail::compare(a.magnitude, b.magnitude) >= 0) {
        Words difference = detail::subtract(a.magnitude, b.magnitude);
        const bool negative = a.negative && !difference.empty();
        return SignedWords{std::move(difference), negative};
    }
    return SignedWords{detail::subtract(b.magnitude, a.magnitude), !a.negative};
}

/// The inverse of a modulo m by the extended Euclid's algorithm with signed
/// cofactors, or no value when gcd(a, m) is not 1. m must be 2 or more.
std::optional<Words> reference_inverse(const Words& a, const Words& m) {
    Words r0 = m;
    Words r1 = knuth_remainder(a, m);
    SignedWords t0{Words(), false};
    SignedWords t1{Words{1}, false};
    while (!r1.empty()) {
        const detail::DivisionResult division = knuth_divide(r0, r1);
        const SignedWords product{detail::multiply_schoolbook(division.quotient, t1.magnitude), t1.negative};
        SignedWords next = signed_subtract(t0, product);
        t0 = std::move(t1);
        t1 = std::move(next);
        r0 = std::move(r1);
        r1 = division.remainder;
    }
    if (r0 != Words{1}) {
        return std::nullopt;
    }
    if (t0.negative) {
        return detail::subtract(m, knuth_remainder(t0.magnitude, m));
    }
    return knuth_remainder(t0.magnitude, m);
}

/// value^exponent by repeated products.
Words reference_power(const Words& value, unsigned exponent) {
    Words result{1};
    for (unsigned step = 0; step < exponent; ++step) {
        result = detail::multiply(result, value);
    }
    return result;
}

// ### Division ###

/// Compares divide and divide_recursive at several thresholds with Knuth's
/// algorithm D, and checks a = q * b + r with r < b.
void check_one_division(const Words& a, const Words& b, const std::string& label) {
    const detail::DivisionResult expected = knuth_divide(a, b);
    CHECK_WORDS(label, detail::add(detail::multiply(expected.quotient, b), expected.remainder), a);
    CHECK_AT(label, detail::compare(expected.remainder, b) < 0);
    const detail::DivisionResult result = detail::divide(a, b);
    CHECK_WORDS(label, result.quotient, expected.quotient);
    CHECK_WORDS(label, result.remainder, expected.remainder);
    for (const std::size_t threshold : {std::size_t{2}, std::size_t{3}, std::size_t{4}, std::size_t{8},
                                        detail::recursive_division_threshold_words}) {
        const detail::DivisionResult recursive = detail::divide_recursive(a, b, threshold);
        const std::string threshold_label = label + ", threshold " + std::to_string(threshold);
        CHECK_WORDS(threshold_label, recursive.quotient, expected.quotient);
        CHECK_WORDS(threshold_label, recursive.remainder, expected.remainder);
    }
}

void check_division() {
    RandomGenerator random(0x5EC0D1F1DE000001u);

    // ### Random Sizes ###
    for (int index = 0; index < random_division_count.value(); ++index) {
        const std::size_t a_words = 1 + static_cast<std::size_t>(random.next_below(largest_random_division_words));
        const std::size_t b_words = 1 + static_cast<std::size_t>(random.next_below(a_words + 2));
        Words a = random_words(random, a_words);
        Words b = random_words(random, b_words);
        // Vary the top word so that every normalization shift occurs.
        b.back() >>= random.next_below(64);
        if (b.back() == 0) {
            b.back() = 1;
        }
        check_one_division(a, b, std::to_string(a_words) + " by " + std::to_string(b_words) + " words");
    }

    // ### Divisor Top Words ###
    // A top word of all ones needs no shift; a top word of 1 needs the
    // largest shift, 63 bits.
    for (const std::size_t b_words : {std::size_t{2}, std::size_t{17}, std::size_t{70}, std::size_t{200}}) {
        Words b = random_words(random, b_words);
        b.back() = all_ones;
        check_one_division(random_words(random, 2 * b_words + 3), b, "divisor top word all ones");
        b.back() = 1;
        check_one_division(random_words(random, 2 * b_words + 3), b, "divisor top word 1");

        // a = b * (2^(64m) - 1) + (b - 1): every quotient word is all ones.
        for (const std::size_t m : {std::size_t{1}, b_words / 2 + 1, b_words, 3 * b_words}) {
            Words b_full = random_words(random, b_words);
            const Words a = detail::add(detail::multiply(b_full, all_ones_number(64 * m)),
                                        detail::subtract(b_full, Words{1}));
            check_one_division(a, b_full, "quotient of all ones, " + std::to_string(m) + " words");
            CHECK_WORDS("quotient of all ones", detail::divide(a, b_full).quotient, all_ones_number(64 * m));
        }
    }

    // ### Small Cases ###
    const Words b = random_words(random, 90);
    check_one_division(random_words(random, 80), b, "a below b");
    check_one_division(b, b, "a equal to b");
    check_one_division(random_words(random, 300), Words{12345}, "one-word divisor");
    check_one_division(Words(), b, "zero dividend");
    // The quotient is about 8 times longer than the divisor, which needs
    // Algorithm 1.9.
    check_one_division(random_words(random, 600), random_words(random, 70), "quotient longer than divisor");
    // Algorithm 1.9 with a divisor at the threshold and dividends that end on
    // a whole block, one word past it, and one word short of it, so the last
    // block holds n words, 1 word, and n - 1 words.
    const std::size_t block_words = detail::recursive_division_threshold_words;
    const Words block_divisor = random_words(random, block_words);
    for (const std::size_t a_words : {3 * block_words, 3 * block_words + 1, 4 * block_words - 1,
                                      10 * block_words, 10 * block_words + 7}) {
        check_one_division(random_words(random, a_words), block_divisor,
                           std::to_string(a_words) + " by " + std::to_string(block_words) + " words, Algorithm 1.9");
    }
    // Zero words at the top of the inputs are ignored.
    Words padded_a = random_words(random, 200);
    Words padded_b = random_words(random, 100);
    const detail::DivisionResult plain = knuth_divide(padded_a, padded_b);
    padded_a.resize(260, 0);
    padded_b.resize(180, 0);
    const detail::DivisionResult padded = detail::divide_recursive(padded_a, padded_b, 4);
    CHECK_WORDS("inputs with zero top words", padded.quotient, plain.quotient);
    CHECK_WORDS("inputs with zero top words", padded.remainder, plain.remainder);
    CHECK_EQUAL(exception_thrown_by([] { detail::divide_recursive(Words{5}, Words(), 4); }),
                std::string("std::domain_error"));
    CHECK_EQUAL(exception_thrown_by([] { detail::divide_recursive(Words{5}, Words{0, 0}, 4); }),
                std::string("std::domain_error"));

    // ### Large Divisions ###
    // 2B by B and 3B by B bits, compared with Knuth's algorithm D.
    for (const std::size_t bits : structured_division_bits.value()) {
        const Words divisor = random_number_with_bits(random, bits);
        for (const std::size_t multiple : {std::size_t{2}, std::size_t{3}}) {
            const Words dividend = random_number_with_bits(random, multiple * bits);
            const detail::DivisionResult expected = knuth_divide(dividend, divisor);
            const detail::DivisionResult result = detail::divide(dividend, divisor);
            const std::string label = std::to_string(multiple) + "B by B bits, B = " + std::to_string(bits);
            CHECK_WORDS(label, result.quotient, expected.quotient);
            CHECK_WORDS(label, result.remainder, expected.remainder);
            CHECK_WORDS(label, detail::add(detail::multiply(result.quotient, divisor), result.remainder), dividend);
        }
    }
}

// ### Montgomery Arithmetic for Large Moduli ###

/// A random value below modulus.
Words random_below(RandomGenerator& random, const Words& modulus) {
    return knuth_remainder(random_words(random, modulus.size() + 1), modulus);
}

/// Compares LargeMontgomery with BigMontgomery on values a and b below the
/// modulus: the Montgomery forms, products, squares, and plain values.
void check_one_montgomery(const Words& modulus, const Words& a, const Words& b, const std::string& label) {
    const std::size_t k = modulus.size();
    const detail::LargeMontgomery large(modulus);
    const detail::BigMontgomery small(modulus.data(), k);
    CHECK_EQUAL_AT(label, large.size(), k);
    CHECK_WORDS(label, large.modulus(), modulus);

    const Words small_a = detail::to_montgomery(small, a);
    const Words small_b = detail::to_montgomery(small, b);
    const Words large_a = large.to_montgomery(a);
    const Words large_b = large.to_montgomery(b);
    CHECK_WORDS(label, large_a, normalized(small_a));
    CHECK_WORDS(label, large.from_montgomery(large_a), a);
    CHECK_WORDS(label, large.from_montgomery(large_b), b);

    Words small_product(k);
    small.multiply(small_a.data(), small_b.data(), small_product.data());
    CHECK_WORDS(label, large.multiply(large_a, large_b), normalized(small_product));
    Words small_square(k);
    small.square(small_a.data(), small_square.data());
    CHECK_WORDS(label, large.square(large_a), normalized(small_square));
    CHECK_WORDS(label, large.from_montgomery(large.multiply(large_a, large_b)),
                knuth_remainder(detail::multiply(a, b), modulus));
    CHECK_WORDS(label, large.one(), normalized(small.one()));
}

void check_large_montgomery() {
    RandomGenerator random(0x5EC0D1F1DE000002u);
    std::vector<std::size_t> sizes;
    for (std::size_t k = 1; k <= 40; ++k) {
        sizes.push_back(k);
    }
    sizes.push_back(300);
    for (const std::size_t k : sizes) {
        Words modulus = random_words(random, k);
        modulus[0] |= 1;
        if (k == 1 && modulus[0] < 3) {
            modulus[0] = 3;
        }
        const std::string label = bits_label("random odd modulus", 64 * k);
        check_one_montgomery(modulus, random_below(random, modulus), random_below(random, modulus), label);
        // Edge values: 0, 1, and n - 1.
        const Words minus_one = detail::subtract(modulus, Words{1});
        check_one_montgomery(modulus, Words(), minus_one, label + ", values 0 and n - 1");
        check_one_montgomery(modulus, Words{1}, minus_one, label + ", values 1 and n - 1");
        check_one_montgomery(modulus, minus_one, minus_one, label + ", values n - 1 and n - 1");
    }
    // A modulus just above R/2 and one just below R give the largest and the
    // smallest value before the final subtraction.
    for (const std::size_t k : {std::size_t{1}, std::size_t{5}, std::size_t{33}, std::size_t{300}}) {
        Words just_above_half(k, 0);
        just_above_half[0] = 1;
        just_above_half.back() |= top_bit;
        const Words just_below_radix = all_ones_number(64 * k);
        for (const Words& modulus : {just_above_half, just_below_radix}) {
            const Words minus_one = detail::subtract(modulus, Words{1});
            check_one_montgomery(modulus, minus_one, minus_one, "modulus near R, " + std::to_string(k) + " words");
            check_one_montgomery(modulus, random_below(random, modulus), random_below(random, modulus),
                                 "modulus near R, " + std::to_string(k) + " words");
        }
    }
    for (const Words& modulus : {Words{10}, Words{1}, Words()}) {
        CHECK_EQUAL_AT(hex_text(modulus), exception_thrown_by([&modulus] {
                           const detail::LargeMontgomery arithmetic(modulus);
                           static_cast<void>(arithmetic);
                       }),
                       std::string("std::domain_error"));
    }

    // ### Inverses Modulo a Power of 2 ###
    for (const std::size_t bits : {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{63}, std::size_t{64},
                                   std::size_t{65}, std::size_t{1000}, std::size_t{131072}}) {
        for (int trial = 0; trial < 3; ++trial) {
            Words value = random_words(random, 1 + bits / 64 + static_cast<std::size_t>(trial));
            value[0] |= 1;
            const Words inverse = detail::inverse_modulo_power_of_two(value, bits);
            const std::string label = bits_label("inverse modulo 2^bits", bits);
            CHECK_AT(label, bit_length(inverse) <= bits);
            CHECK_WORDS(label, detail::multiply_modulo_power_of_two(value, inverse, bits),
                        bits == 0 ? Words() : Words{1});
        }
    }
    CHECK_EQUAL(exception_thrown_by([] { detail::inverse_modulo_power_of_two(Words{6}, 10); }),
                std::string("std::domain_error"));
    CHECK_EQUAL(exception_thrown_by([] { detail::inverse_modulo_power_of_two(Words(), 10); }),
                std::string("std::domain_error"));
}

// ### Powers Modulo a Number ###

void check_one_power(const Words& base, const Words& exponent, const Words& modulus, const std::string& label) {
    CHECK_WORDS(label, detail::power_modulo(base, exponent, modulus), reference_power_modulo(base, exponent, modulus));
}

/// m = 2 * (2^t + 1) and N = m^2 have m + 1 and m - 1 to the power e
/// modulo N equal to 1 + e m and e m - 1 by the binomial theorem, since m^2
/// divides every later term. N has two factors of 2.
void check_binomial_powers(std::size_t t) {
    const Words m = detail::shift_left(detail::add(power_of_two(t), Words{1}), 1);
    const Words modulus = detail::square(m);
    const Words exponent{large_odd_exponent};
    const Words e_times_m = detail::multiply(exponent, m);
    const std::string label = bits_label("binomial power modulo N", bit_length(modulus));
    CHECK_AT(label, detail::bit_length_of_words(modulus.data(), modulus.size()) == 2 * t + 3);
    CHECK_WORDS(label, detail::power_modulo(detail::add(m, Words{1}), exponent, modulus),
                detail::add(e_times_m, Words{1}));
    CHECK_WORDS(label, detail::power_modulo(detail::subtract(m, Words{1}), exponent, modulus),
                detail::subtract(e_times_m, Words{1}));
}

void check_powers_modulo() {
    RandomGenerator random(0x5EC0D1F1DE000003u);

    // ### Random Moduli ###
    for (int index = 0; index < random_power_count.value(); ++index) {
        const Words exponent = random_number_with_bits(random, 1 + static_cast<std::size_t>(random.next_below(200)));
        // An odd modulus of 1 to 20 words.
        Words odd_modulus = random_words(random, 1 + static_cast<std::size_t>(random.next_below(20)));
        odd_modulus[0] |= 1;
        check_one_power(random_words(random, odd_modulus.size() + 1), exponent, odd_modulus, "odd modulus");
        // 2^s * m with s from 1 to 70 and m from 1 to 30 words, so m is
        // sometimes below 2^s and sometimes above.
        const std::size_t twos = 1 + static_cast<std::size_t>(random.next_below(70));
        Words odd_part = random_words(random, 1 + static_cast<std::size_t>(random.next_below(30)));
        odd_part[0] |= 1;
        if (random.next_below(4) == 0) {
            odd_part = Words{1 + 2 * random.next_below(8)};
        }
        const Words even_modulus = detail::shift_left(odd_part, twos);
        check_one_power(random_words(random, even_modulus.size()), exponent, even_modulus,
                        "even modulus, 2^" + std::to_string(twos) + " times " + hex_text(odd_part));
        // Even bases, whose powers modulo 2^s reach zero.
        const std::size_t base_twos = 1 + static_cast<std::size_t>(random.next_below(5));
        check_one_power(detail::shift_left(random_words(random, 2), base_twos), exponent, even_modulus,
                        "even base, even modulus");
        // A pure power of two.
        check_one_power(random_words(random, 3), exponent, power_of_two(twos), "modulus 2^" + std::to_string(twos));
    }

    // ### Moduli Near and Above the Large Montgomery Threshold ###
    const std::size_t threshold = detail::large_montgomery_threshold_words;
    for (const std::size_t k : {threshold - 1, threshold, std::size_t{300}}) {
        Words odd_modulus = random_words(random, k);
        odd_modulus[0] |= 1;
        const Words exponent = random_number_with_bits(random, 150);
        check_one_power(random_words(random, k), exponent, odd_modulus, bits_label("odd modulus", 64 * k));
        const Words even_modulus = detail::shift_left(odd_modulus, 37);
        check_one_power(random_words(random, k + 1), exponent, even_modulus, bits_label("even modulus", 64 * k));
    }

    // ### Structured Powers ###
    // Every expected value below was also checked with Python's pow on
    // exact integers.
    check_binomial_powers(999);
    const Words exponent{large_odd_exponent};
    CHECK_WORDS("(1 + 2^600)^e mod 2^1100", detail::power_modulo(detail::add(power_of_two(600), Words{1}), exponent,
                                                                  power_of_two(1100)),
                detail::add(detail::multiply(exponent, power_of_two(600)), Words{1}));
    // 17 squarings of 2,097,151 bits by the power-of-two path.
    const Words large_base = detail::add(power_of_two(1048576), Words{1});
    CHECK_WORDS("(1 + 2^1048576)^65537 mod 2^2097151",
                detail::power_modulo(large_base, Words{65537}, power_of_two(2097151)),
                detail::add(detail::multiply(Words{65537}, power_of_two(1048576)), Words{1}));
    if (test_support::long_tier()) {
        check_binomial_powers(1047999);
        CHECK_WORDS("(1 + 2^1048576)^e mod 2^2097151",
                    detail::power_modulo(large_base, exponent, power_of_two(2097151)),
                    detail::add(detail::multiply(exponent, power_of_two(1048576)), Words{1}));
    }

    // ### Edge Cases ###
    CHECK_EQUAL(exception_thrown_by([] { detail::power_modulo(Words{2}, Words{3}, Words()); }),
                std::string("std::domain_error"));
    CHECK_WORDS("0^0 mod 5", detail::power_modulo(Words(), Words(), Words{5}), Words{1});
    CHECK_WORDS("0^0 mod 2^100", detail::power_modulo(Words(), Words(), power_of_two(100)), Words{1});
    CHECK_WORDS("7^9 mod 1", detail::power_modulo(Words{7}, Words{9}, Words{1}), Words());
    CHECK_WORDS("base multiple of the modulus", detail::power_modulo(Words{0, 6}, Words{9}, Words{0, 3}), Words());
    CHECK_WORDS("2^5 mod 2^3", detail::power_modulo(Words{2}, Words{5}, Words{8}), Words());
    CHECK_WORDS("2^200 mod 2^200", detail::power_modulo(Words{2}, Words{200}, power_of_two(200)), Words());
    CHECK_WORDS("2^199 mod 2^200", detail::power_modulo(Words{2}, Words{199}, power_of_two(200)), power_of_two(199));
    CHECK_WORDS("6^3 mod 2^10", detail::power_modulo(Words{6}, Words{3}, Words{1024}), Words{216});
    CHECK_WORDS("power modulo 2^0", detail::power_modulo_power_of_two(Words{3}, Words{5}, 0), Words());
    CHECK_WORDS("power 0 modulo 2^70", detail::power_modulo_power_of_two(Words{3}, Words(), 70), Words{1});
    CHECK_WORDS("3^5 modulo 2^70", detail::power_modulo_power_of_two(Words{3}, Words{5}, 70), Words{243});
    CHECK_WORDS("3^5 modulo 2^7", detail::power_modulo_power_of_two(Words{3}, Words{5}, 7), Words{243 - 128});
}

// ### Inverses ###

void check_one_inverse(const Words& a, const Words& modulus, const std::string& label) {
    const std::optional<Words> inverse = detail::inverse_modulo(a, modulus);
    const std::optional<Words> expected = reference_inverse(a, modulus);
    CHECK_EQUAL_AT(label, inverse.has_value(), expected.has_value());
    CHECK_EQUAL_AT(label, inverse.has_value(), reference_gcd(knuth_remainder(a, modulus), modulus) == Words{1});
    if (inverse && expected) {
        CHECK_WORDS(label, *inverse, *expected);
        CHECK_AT(label, detail::compare(*inverse, modulus) < 0);
        CHECK_WORDS(label, knuth_remainder(detail::multiply(a, *inverse), modulus), Words{1});
    }
}

void check_inverses() {
    RandomGenerator random(0x5EC0D1F1DE000004u);
    for (int index = 0; index < random_inverse_count.value(); ++index) {
        const std::size_t words = 1 + static_cast<std::size_t>(random.next_below(200));
        Words modulus = random_words(random, words);
        switch (index % 4) {
        case 0:
            modulus[0] |= 1;
            break;
        case 1:
            // An even modulus 2^s * m, with m odd and s up to 200.
            modulus[0] |= 1;
            modulus = detail::shift_left(modulus, 1 + static_cast<std::size_t>(random.next_below(200)));
            break;
        case 2:
            modulus = power_of_two(1 + static_cast<std::size_t>(random.next_below(64 * words)));
            break;
        default:
            break;
        }
        if (modulus == Words{1}) {
            modulus = Words{2};
        }
        check_one_inverse(random_words(random, 1 + static_cast<std::size_t>(random.next_below(words + 2))), modulus,
                          bits_label("random modulus", bit_length(modulus)));
        // A common factor above 1, so there is no inverse.
        const Words factor = random_words(random, 1);
        check_one_inverse(detail::multiply(factor, random_words(random, 3)),
                          detail::multiply(factor, random_words(random, words)), "common factor");
    }

    // ### Edge Cases ###
    CHECK_EQUAL(exception_thrown_by([] { detail::inverse_modulo(Words{3}, Words()); }),
                std::string("std::domain_error"));
    CHECK_EQUAL(detail::inverse_modulo(Words{3}, Words{1}), std::optional<Words>(Words()));
    CHECK_EQUAL(detail::inverse_modulo(Words(), Words{7}), std::optional<Words>());
    CHECK_EQUAL(detail::inverse_modulo(Words{6}, Words{9}), std::optional<Words>());
    CHECK_EQUAL(detail::inverse_modulo(Words{4}, Words{0, 1}), std::optional<Words>());
    CHECK_EQUAL(detail::inverse_modulo(Words{10}, Words{7}), std::optional<Words>(Words{5}));
    CHECK_EQUAL(detail::inverse_modulo(Words{3}, Words{8}), std::optional<Words>(Words{3}));
    CHECK_EQUAL(detail::inverse_modulo(Words{7}, Words{12}), std::optional<Words>(Words{7}));

    // ### Full Size ###
    // Each value was also checked with Python's pow(a, -1, m).
    const Words two_to_2097151_plus_one_over_3 =
        detail::divide(detail::add(power_of_two(2097151), Words{1}), Words{3}).quotient;
    CHECK_EQUAL(detail::inverse_modulo(Words{3}, power_of_two(2097151)),
                std::optional<Words>(two_to_2097151_plus_one_over_3));
    CHECK_EQUAL(detail::inverse_modulo(Words{3}, power_of_two(2097150)),
                std::optional<Words>(two_to_2097151_plus_one_over_3));
    if (test_support::long_tier()) {
        const Words mersenne = all_ones_number(2097151);
        CHECK_EQUAL(detail::inverse_modulo(Words{3}, mersenne),
                    std::optional<Words>(detail::divide(all_ones_number(2097152), Words{3}).quotient));
        CHECK_EQUAL(detail::inverse_modulo(Words{2}, mersenne), std::optional<Words>(power_of_two(2097150)));
    }
}

// ### Greatest Common Divisors ###

/// The Fibonacci numbers F(index - 1) and F(index), by additions.
std::pair<Words, Words> fibonacci_pair(unsigned index) {
    Words previous;  // F(0)
    Words current{1}; // F(1)
    for (unsigned step = 1; step < index; ++step) {
        Words next = detail::add(previous, current);
        previous = std::move(current);
        current = std::move(next);
    }
    return {std::move(previous), std::move(current)};
}

void check_gcd() {
    RandomGenerator random(0x5EC0D1F1DE000005u);
    for (int index = 0; index < random_inverse_count.value(); ++index) {
        const Words common = random_words(random, 1 + static_cast<std::size_t>(random.next_below(4)));
        const std::size_t a_words = 1 + static_cast<std::size_t>(random.next_below(150));
        const std::size_t b_words = 1 + static_cast<std::size_t>(random.next_below(150));
        const Words a = detail::multiply(common, random_words(random, a_words));
        const Words b = detail::multiply(common, random_words(random, b_words));
        CHECK_WORDS("random pair", detail::gcd(a, b), reference_gcd(a, b));
        CHECK_WORDS("random pair", detail::gcd(b, a), reference_gcd(a, b));
        CHECK_WORDS("equal pair", detail::gcd(a, a), a);
        CHECK_WORDS("pair with zero", detail::gcd(a, Words()), a);
        CHECK_WORDS("pair with zero", detail::gcd(Words(), b), b);
    }
    CHECK_WORDS("gcd(0, 0)", detail::gcd(Words(), Words()), Words());

    // gcd(F(m), F(n)) = F(gcd(m, n)).
    const std::pair<Words, Words> f2000 = fibonacci_pair(2000);
    const std::pair<Words, Words> f3000 = fibonacci_pair(3000);
    const std::pair<Words, Words> f1000 = fibonacci_pair(1000);
    CHECK_WORDS("gcd(F(3000), F(2000))", detail::gcd(f3000.second, f2000.second), f1000.second);
    const unsigned index = fibonacci_pair_index.value();
    const std::pair<Words, Words> pair = fibonacci_pair(index);
    CHECK_WORDS("gcd of consecutive Fibonacci numbers " + std::to_string(index),
                detail::gcd(pair.second, pair.first), Words{1});
}

// ### Roots ###

void check_two_adic_roots() {
    RandomGenerator random(0x5EC0D1F1DE000006u);
    const unsigned exponents[] = {1, 3, 5, 7, 101, 1009};
    for (int index = 0; index < random_root_count.value(); ++index) {
        Words n = random_number_with_bits(random, 1 + static_cast<std::size_t>(random.next_below(2500)));
        n[0] |= 1;
        const unsigned k = exponents[random.next_below(6)];
        const std::size_t bits = 1 + static_cast<std::size_t>(random.next_below(2000));
        const Words root = detail::two_adic_root(n, k, bits);
        const std::string label = bits_label("2-adic root, k = " + std::to_string(k), bits);
        CHECK_AT(label, bit_length(root) <= bits);
        CHECK_AT(label, !root.empty() && (root[0] & 1u) != 0);
        CHECK_WORDS(label, detail::power_modulo_power_of_two(root, Words{k}, bits), detail::truncate_to_bits(n, bits));
    }
    CHECK_WORDS("2-adic root to 0 bits", detail::two_adic_root(Words{7}, 3, 0), Words());
    CHECK_WORDS("cube root of 27 to 64 bits", detail::two_adic_root(Words{27}, 3, 64), Words{3});
    CHECK_WORDS("cube root of 27 to 200 bits", detail::two_adic_root(Words{27}, 3, 200), Words{3});
    CHECK_EQUAL(exception_thrown_by([] { detail::two_adic_root(Words{8}, 3, 10); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { detail::two_adic_root(Words{9}, 2, 10); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { detail::two_adic_root(Words(), 3, 10); }),
                std::string("std::invalid_argument"));
}

void check_exact_roots() {
    RandomGenerator random(0x5EC0D1F1DE000007u);
    const unsigned exponents[] = {2, 3, 5, 7, 11, 13, 101, 1009};
    for (int index = 0; index < random_root_count.value(); ++index) {
        const unsigned k = exponents[random.next_below(8)];
        const std::size_t largest_root_bits = std::min<std::size_t>(5000, largest_power_bits.value() / k);
        const std::size_t root_bits = 2 + static_cast<std::size_t>(random.next_below(largest_root_bits - 1));
        Words root = random_number_with_bits(random, root_bits);
        if (index % 2 == 0) {
            root[0] |= 1;
        } else {
            // The top bit stays set, so the root is still at least 2.
            root[0] &= ~Word{1};
        }
        const Words power = reference_power(root, k);
        const std::string label = bits_label("root, k = " + std::to_string(k), root_bits);
        CHECK_EQUAL_AT(label, detail::exact_root(power, k), std::optional<Words>(root));
        CHECK_EQUAL_AT(label, detail::exact_root(detail::add(power, Words{1}), k), std::optional<Words>());
        CHECK_EQUAL_AT(label, detail::exact_root(detail::subtract(power, Words{1}), k), std::optional<Words>());
    }
    // Powers of 2: 2^t is a k-th power exactly when k divides t.
    for (const std::size_t t :
         {std::size_t{6}, std::size_t{30}, std::size_t{64}, std::size_t{1001}, std::size_t{4004}}) {
        for (const unsigned k : {2u, 3u, 5u, 7u, 11u, 13u}) {
            const std::optional<Words> expected =
                t % k == 0 ? std::optional<Words>(power_of_two(t / k)) : std::optional<Words>();
            CHECK_EQUAL_AT(bits_label("2^t", t), detail::exact_root(power_of_two(t), k), expected);
        }
    }
    // 2^t times an odd k-th power, with t a multiple of k and not.
    const Words odd_cube = reference_power(Words{0x123456789ABCDEFu}, 3);
    CHECK_EQUAL(detail::exact_root(detail::shift_left(odd_cube, 300), 3),
                std::optional<Words>(detail::shift_left(Words{0x123456789ABCDEFu}, 100)));
    CHECK_EQUAL(detail::exact_root(detail::shift_left(odd_cube, 301), 3), std::optional<Words>());
    // k at least the bit length of n.
    CHECK_EQUAL(detail::exact_root(Words{1000}, 10), std::optional<Words>());
    CHECK_EQUAL(detail::exact_root(Words{1024}, 10), std::optional<Words>(Words{2}));
    CHECK_EQUAL(detail::exact_root(Words{1000}, 1000), std::optional<Words>());
    CHECK_EQUAL(detail::exact_root(Words{2}, 3), std::optional<Words>());
    // 0, 1, k = 1, and k = 0.
    CHECK_EQUAL(detail::exact_root(Words(), 5), std::optional<Words>(Words()));
    CHECK_EQUAL(detail::exact_root(Words{1}, 5), std::optional<Words>(Words{1}));
    CHECK_EQUAL(detail::exact_root(Words{12345}, 1), std::optional<Words>(Words{12345}));
    CHECK_EQUAL(exception_thrown_by([] { detail::exact_root(Words{8}, 0); }), std::string("std::domain_error"));
    // Zero words at the top are ignored, and the root has none.
    Words padded_cube = odd_cube;
    padded_cube.resize(padded_cube.size() + 2, 0);
    CHECK_EQUAL(detail::exact_root(padded_cube, 3), std::optional<Words>(Words{0x123456789ABCDEFu}));
    CHECK_EQUAL(detail::exact_root(Words{1024, 0, 0}, 10), std::optional<Words>(Words{2}));
    CHECK_EQUAL(detail::exact_root(Words{1, 0}, 5), std::optional<Words>(Words{1}));
    CHECK_EQUAL(detail::exact_root(Words{0, 0}, 5), std::optional<Words>(Words()));
    // Odd exponents on both sides of the screen threshold.
    for (const unsigned k : {detail::two_adic_screen_exponent - 2, detail::two_adic_screen_exponent,
                             detail::two_adic_screen_exponent + 2}) {
        const Words base = random_number_with_bits(random, 300);
        const Words power = reference_power(base, k);
        CHECK_EQUAL_AT(k, detail::exact_root(power, k), std::optional<Words>(base));
        CHECK_EQUAL_AT(k, detail::exact_root(detail::add(power, power_of_two(5)), k), std::optional<Words>());
    }
    // Odd exponents of two_adic_screen_exponent and above, with powers on
    // both sides of two_adic_screen_bits: 27 * 131 = 3,537 bits is below it
    // and 28 * 131 = 3,668 bits is above it.
    for (const std::size_t base_bits : {std::size_t{27}, std::size_t{28}}) {
        for (const unsigned k : {detail::two_adic_screen_exponent, detail::two_adic_screen_exponent + 4}) {
            Words base = random_number_with_bits(random, base_bits);
            base[0] |= 1;
            const Words power = reference_power(base, k);
            const std::string label = bits_label("k = " + std::to_string(k) + ", n", bit_length(power));
            CHECK_EQUAL_AT(label, detail::exact_root(power, k), std::optional<Words>(base));
            CHECK_EQUAL_AT(label, detail::exact_root(detail::add(power, Words{2}), k), std::optional<Words>());
        }
    }
    for (const std::size_t bits : {detail::two_adic_screen_bits - 1, detail::two_adic_screen_bits,
                                   detail::two_adic_screen_bits + 1}) {
        const Words n = random_number_with_bits(random, bits);
        for (const unsigned k : {3u, detail::two_adic_screen_exponent, 1021u}) {
            CHECK_EQUAL_AT(bits_label("random n, k = " + std::to_string(k), bits), detail::exact_root(n, k),
                           std::optional<Words>());
        }
    }
}

void check_perfect_power(const Words& n, const Words& expected_root, unsigned expected_exponent,
                         const std::string& label) {
    const auto start = std::chrono::steady_clock::now();
    const detail::PerfectPower power = detail::perfect_power(n);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << "perfect_power of " << label << ": " << seconds << " seconds.\n";
    CHECK_WORDS(label, power.root, expected_root);
    CHECK_EQUAL_AT(label, power.exponent, expected_exponent);
}

void check_perfect_powers() {
    RandomGenerator random(0x5EC0D1F1DE000008u);
    // 2097150 = 2 * 3 * 5^2 * 11 * 31 * 41.
    check_perfect_power(power_of_two(2097150), Words{2}, 2097150, "2^2097150");
    // Composite exponents: r^12, r^15, and r^14 for r that are not powers.
    for (const unsigned k : {12u, 15u, 14u}) {
        for (const std::size_t bits : {std::size_t{70}, std::size_t{1000}}) {
            Words root = random_number_with_bits(random, bits);
            if (detail::perfect_power(root).exponent != 1) {
                root = detail::add(root, Words{2});
            }
            CHECK_EQUAL(detail::perfect_power(root).exponent, 1u);
            check_perfect_power(reference_power(root, k), root, k,
                                bits_label("r^" + std::to_string(k) + " with r", bits));
        }
    }
    // A cube of an odd root times 2^99 is a cube of 2^33 * root.
    const Words odd_root = random_number_with_bits(random, 5000);
    Words odd = odd_root;
    odd[0] |= 1;
    if (detail::perfect_power(odd).exponent == 1) {
        check_perfect_power(detail::shift_left(reference_power(odd, 3), 99), detail::shift_left(odd, 33), 3,
                            "2^99 times a cube");
    }
    if (test_support::long_tier()) {
        // 1323000 = 2^3 * 3^3 * 5^3 * 7^2.
        check_perfect_power(reference_power(Words{3}, 1323000), Words{3}, 1323000, "3^1323000");
        const Words mersenne = all_ones_number(1048573);
        check_perfect_power(detail::square(mersenne), mersenne, 2, "(2^1048573 - 1)^2");
        const Words full = all_ones_number(2097151);
        check_perfect_power(full, full, 1, "2^2097151 - 1");
    }
}

// ### Factor Driver ###

void check_factor_part(const BigInteger& n, const BigInteger& root, unsigned exponent, PartStatus status,
                       const std::string& label) {
    const std::vector<FactorPart> parts = prime_capacitor::factor(n);
    CHECK_EQUAL_AT(label, parts.size(), std::size_t{1});
    if (parts.size() == 1) {
        CHECK_AT(label, parts[0].value == root);
        CHECK_EQUAL_AT(label, parts[0].exponent, exponent);
        CHECK_EQUAL_AT(label, parts[0].status, status);
    }
}

void check_factor_driver() {
    const BigInteger m127 = (BigInteger(1) << 127) - BigInteger(1);
    BigInteger power = BigInteger(1);
    for (int step = 0; step < 1033; ++step) {
        power = power * m127;
    }
    // 1033 is prime, and (2^127 - 1)^1033 has 131,191 bits.
    CHECK_EQUAL(power.bit_length(), std::size_t{131191});
    check_factor_part(power, m127, 1033, PartStatus::prime, "(2^127 - 1)^1033");

    const BigInteger m521 = (BigInteger(1) << 521) - BigInteger(1);
    power = BigInteger(1);
    for (int step = 0; step < 252; ++step) {
        power = power * m521;
    }
    CHECK_EQUAL(power.bit_length(), std::size_t{131292});
    check_factor_part(power, m521, 252, PartStatus::prime, "(2^521 - 1)^252");

    if (test_support::long_tier()) {
        // 1048573 is prime, so every prime factor of 2^1048573 - 1 is
        // 2 * j * 1048573 + 1, above the default trial division bound of 2^20.
        const BigInteger mersenne = (BigInteger(1) << 1048573) - BigInteger(1);
        check_factor_part(mersenne * mersenne, mersenne, 2, PartStatus::unknown, "(2^1048573 - 1)^2");
    }
}

void run_tests() {
    check_division();
    check_large_montgomery();
    check_powers_modulo();
    check_inverses();
    check_gcd();
    check_two_adic_roots();
    check_exact_roots();
    check_perfect_powers();
    check_factor_driver();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-large-numbers", argument_count, arguments, run_tests);
}
