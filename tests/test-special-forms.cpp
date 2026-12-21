/*
This file is part of Prime Capacitor
test-special-forms.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-21
Summary: Tests the exact tests for Mersenne numbers and Proth numbers against
         the published lists of primes of those forms, an independent
         Lucas-Lehmer test written with slow reference arithmetic, and the
         bounded-base test, including Fermat numbers, perfect squares and
         base-2 Fermat pseudoprimes of Proth form, and numbers of neither
         form. Also tests the arithmetic modulo a Mersenne number where it
         wraps around. The quick tier sweeps smaller exponents; --long sweeps
         every Mersenne exponent up to 4,423 and checks F14.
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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#  include "special-forms.hpp"
#endif

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::Mode;
using test_support::ReferenceWords;
using test_support::TierValue;

// ### Known Values ###

// Every exponent p from 65 to 4,423 for which 2^p - 1 is prime, from the
// published list of Mersenne prime exponents (OEIS A000043).
constexpr std::size_t mersenne_prime_exponents[] = {89, 107, 127, 521, 607, 1279, 2203, 2281, 3217, 4253, 4423};

// Mersenne primes large enough that the recurrence uses the Karatsuba square.
// 9,689 bits is 152 words, above both thresholds for that choice.
const TierValue<std::vector<std::size_t>> large_mersenne_prime_exponents{{9689}, {9689, 9941, 11213}};
constexpr std::size_t first_mersenne_exponent = 65;

// Each TierValue below holds the setting for the quick tier, then for the long
// tier. The quick tier checks every listed prime of each form, and sweeps
// every exponent up to a smaller limit.

// Every 2^p - 1 from first_mersenne_exponent to this value is checked. The
// time grows with about the cube of the exponent, and the long tier, which
// goes to the last listed exponent, takes about 0.75 seconds.
constexpr TierValue<std::size_t> last_swept_mersenne_exponent{2300, 4423};

// Every m up to 3,189 for which 3 * 2^m + 1 is prime (OEIS A002253, which
// also lists m = 1, where 7 is below the tests).
constexpr std::size_t proth_prime_exponents[] = {2,   5,   6,   8,   12,  18,  30,  36,   41,   66,   189,
                                                 201, 209, 276, 353, 408, 438, 534, 2208, 2816, 3168, 3189};

// Every m from 2 to this value is checked for 3 * 2^m + 1.
constexpr TierValue<std::size_t> last_checked_proth_exponent{450, 700};

// Values of up to this many bits are also checked with the bounded-base test,
// which takes about half a second for a prime of 500 bits without the IFMA
// kernels.
constexpr TierValue<std::size_t> bounded_base_cross_check_bits{256, 500};

// Every 2^p - 1 with a prime p up to this value is also checked with the
// Lucas-Lehmer test written in this file. Its reference arithmetic is much
// slower than the library's, so it stops at this exponent. The check count is
// the number of primes from 67 to that exponent: 107 up to 700 and 193 up to
// 1,300.
constexpr TierValue<std::size_t> last_reference_lucas_lehmer_exponent{700, 1300};
constexpr TierValue<std::size_t> reference_lucas_lehmer_test_count{107, 193};

// The Fermat numbers 2^(2^j) + 1 from F1 to F4 are prime, and those from F5
// to F14 are composite. F13 has 8,193 bits and takes about 0.1 second for
// each of the four calls of a full check; F14 has 16,385 bits and takes about
// 0.7 second, so it is checked with is_prime only, in the long tier.
constexpr std::size_t first_composite_fermat_index = 5;
constexpr TierValue<std::size_t> last_fully_checked_fermat_index{12, 13};
constexpr std::size_t largest_fermat_index = 14;

// Composite numbers k * 2^m + 1 with k odd and k < 2^m that pass the Fermat
// test with base 2, which means 2^(n - 1) = 1 modulo n. Each is below 2^64,
// so the 64-bit code answers for them.
constexpr std::uint64_t base_2_fermat_pseudoprimes_of_proth_form[] = {1729,  4033,   8321,  12801,
                                                                       65281, 130561, 348161};

// A composite number of Proth form above 2^64 that passes the Fermat test
// with base 2: (3 * 2^41 + 1) * (21 * 2^41 + 1) = (63 * 2^38 + 3) * 2^44 + 1.
// Both factors are prime and above the trial division limit, so the Proth
// test decides it.
constexpr std::uint64_t large_proth_pseudoprime_factors[] = {6597069766657u, 46179488366593u};

// ### Helpers ###

/// 2^p - 1.
BigInteger mersenne_number(std::size_t exponent) {
    return BigInteger::power_of_two(exponent).minus(1);
}

/// k * 2^m + 1, for k below 2^32.
BigInteger proth_number(std::uint32_t k, std::size_t m) {
    ReferenceWords words(m / 64 + 2, 0);
    const unsigned shift = static_cast<unsigned>(m % 64);
    words[m / 64] = std::uint64_t{k} << shift;
    if (shift != 0) {
        words[m / 64 + 1] = std::uint64_t{k} >> (64 - shift);
    }
    words[0] |= 1;
    return BigInteger::from_words(words);
}

std::string proth_name(std::uint32_t k, std::size_t m) {
    return std::to_string(k) + " * 2^" + std::to_string(m) + " + 1";
}

template <typename List>
bool contains(const List& list, std::size_t value) {
    return std::find(std::begin(list), std::end(list), value) != std::end(list);
}

// ### Reference Lucas-Lehmer Test ###

// The functions below share no code with the library. They use the slow
// reference arithmetic of the test support code and plain shifts and
// additions on ReferenceWords, which hold no zero word at the top.

/// The lowest bit_count bits of value.
ReferenceWords low_bits(const ReferenceWords& value, std::size_t bit_count) {
    ReferenceWords low(value.begin(), value.begin() + static_cast<std::ptrdiff_t>(
                                                         std::min(value.size(), (bit_count + 63) / 64)));
    if (bit_count % 64 != 0 && low.size() == (bit_count + 63) / 64) {
        low.back() &= (std::uint64_t{1} << (bit_count % 64)) - 1;
    }
    test_support::remove_top_zero_words(low);
    return low;
}

/// value shifted right by shift bits.
ReferenceWords shift_right(const ReferenceWords& value, std::size_t shift) {
    const std::size_t word_shift = shift / 64;
    const unsigned bit_shift = static_cast<unsigned>(shift % 64);
    if (word_shift >= value.size()) {
        return {};
    }
    ReferenceWords shifted(value.size() - word_shift, 0);
    for (std::size_t i = 0; i < shifted.size(); ++i) {
        shifted[i] = value[i + word_shift] >> bit_shift;
        if (bit_shift != 0 && i + word_shift + 1 < value.size()) {
            shifted[i] |= value[i + word_shift + 1] << (64 - bit_shift);
        }
    }
    test_support::remove_top_zero_words(shifted);
    return shifted;
}

/// a - b, for a of at least b.
ReferenceWords subtract(const ReferenceWords& a, const ReferenceWords& b) {
    ReferenceWords difference = a;
    std::uint64_t borrow = 0;
    for (std::size_t i = 0; i < difference.size(); ++i) {
        const std::uint64_t subtrahend = i < b.size() ? b[i] : 0;
        const std::uint64_t before = difference[i];
        difference[i] = before - subtrahend - borrow;
        borrow = (before < subtrahend || (before == subtrahend && borrow != 0)) ? 1 : 0;
    }
    test_support::remove_top_zero_words(difference);
    return difference;
}

/// The Lucas-Lehmer test of 2^p - 1 for an odd prime p: s starts at 4 and
/// becomes s^2 - 2 modulo 2^p - 1, p - 2 times. 2^p - 1 is prime exactly
/// when the last s is 0.
///
/// Each reduction adds the bits at p and above to the bits below p, because
/// 2^p is 1 modulo 2^p - 1, until the value has at most p bits.
bool passes_reference_lucas_lehmer_test(std::size_t exponent) {
    const ReferenceWords modulus = mersenne_number(exponent).words();
    const ReferenceWords two = {2};
    ReferenceWords value = {4};
    for (std::size_t round = 2; round < exponent; ++round) {
        value = test_support::multiply_words(value, value);
        while (test_support::bit_length_of_words(value) > exponent) {
            value = test_support::add_words(low_bits(value, exponent), shift_right(value, exponent));
        }
        if (value == modulus) {
            value.clear();
        }
        // value - 2 modulo 2^p - 1, adding the modulus first when value is 0 or 1.
        if (value.empty() || (value.size() == 1 && value[0] < 2)) {
            value = test_support::add_words(value, modulus);
        }
        value = subtract(value, two);
    }
    return value.empty();
}

/// is_prime with both modes, and the C interface, must all give expected.
void check_is_prime(const std::string& name, const BigInteger& n, bool expected) {
    CHECK_EQUAL_AT(name, prime_capacitor::is_prime(n), expected);
    CHECK_EQUAL_AT(name, prime_capacitor::is_prime(n, Mode::strict), expected);
    CHECK_EQUAL_AT(name, prime_capacitor::is_prime(n, Mode::standard, 2), expected);
    const std::string text = n.to_decimal();
    bool c_result = !expected;
    CHECK_EQUAL_AT(name, pc_is_prime_decimal(text.c_str(), text.size(), PC_BIG_INTEGER_MAX_BITS, &c_result), PC_OK);
    CHECK_EQUAL_AT(name, c_result, expected);
}

// ### Mersenne Numbers ###

/// Every 2^p - 1 from p = 65 to the last swept exponent against the published
/// list. Composite exponents are answered at once, and prime ones by the
/// Lucas-Lehmer test. Prime exponents up to the reference limit are also
/// checked with the reference Lucas-Lehmer test, and small values with the
/// bounded-base test.
void test_mersenne_numbers() {
    std::size_t reference_test_count = 0;
    const std::size_t last_exponent = last_swept_mersenne_exponent.value();
    for (std::size_t exponent = first_mersenne_exponent; exponent <= last_exponent; ++exponent) {
        const std::string name = "2^" + std::to_string(exponent) + " - 1";
        const BigInteger n = mersenne_number(exponent);
        const bool expected = contains(mersenne_prime_exponents, exponent);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime(n), expected);
        const bool prime_exponent = prime_capacitor::is_prime(static_cast<std::uint64_t>(exponent));
        if (prime_exponent && exponent <= last_reference_lucas_lehmer_exponent.value()) {
            CHECK_EQUAL_AT(name, passes_reference_lucas_lehmer_test(exponent), expected);
            ++reference_test_count;
        }
        if (exponent <= bounded_base_cross_check_bits.value()) {
            CHECK_EQUAL_AT(name, prime_capacitor::is_prime_bounded_base(n), expected);
        }
    }
    CHECK_EQUAL(reference_test_count, reference_lucas_lehmer_test_count.value());

    // The reference test also gives the known answers for small exponents.
    for (const std::size_t exponent : {3u, 5u, 7u, 13u, 17u, 19u, 31u, 61u}) {
        CHECK_AT(exponent, passes_reference_lucas_lehmer_test(exponent));
    }
    for (const std::size_t exponent : {11u, 23u, 29u, 37u, 41u, 43u, 47u, 53u, 59u}) {
        CHECK_AT(exponent, !passes_reference_lucas_lehmer_test(exponent));
    }
    for (const std::size_t exponent : mersenne_prime_exponents) {
        check_is_prime("2^" + std::to_string(exponent) + " - 1", mersenne_number(exponent), true);
    }

    // Above about 6,100 bits the recurrence squares with the Karatsuba
    // method, so at least one exponent on that side runs in every tier.
    for (const std::size_t exponent : large_mersenne_prime_exponents.value()) {
        check_is_prime("2^" + std::to_string(exponent) + " - 1", mersenne_number(exponent), true);
    }
    // A composite exponent of the same size keeps the other answer covered.
    CHECK_AT("2^9690 - 1", !prime_capacitor::is_prime(mersenne_number(9690)));
    // 2^p - 1 for a prime p whose Mersenne number is composite, with no
    // factor below the trial division limit: 2^101 - 1 = 7,432,339,208,719 *
    // 341,117,531,003,194,129.
    check_is_prime("2^101 - 1", mersenne_number(101), false);
}

// ### Proth Numbers ###

/// 3 * 2^m + 1 for every m from 2 to the last checked exponent, and the
/// listed primes above it.
void test_proth_numbers_with_k_3() {
    const std::size_t last_exponent = last_checked_proth_exponent.value();
    for (std::size_t m = 2; m <= last_exponent; ++m) {
        const BigInteger n = proth_number(3, m);
        const bool expected = contains(proth_prime_exponents, m);
        CHECK_EQUAL_AT(proth_name(3, m), prime_capacitor::is_prime(n), expected);
        if (n.bit_length() <= bounded_base_cross_check_bits.value()) {
            CHECK_EQUAL_AT(proth_name(3, m), prime_capacitor::is_prime_bounded_base(n), expected);
        }
    }
    for (const std::size_t m : proth_prime_exponents) {
        if (m > last_exponent) {
            check_is_prime(proth_name(3, m), proth_number(3, m), true);
        }
    }
}

/// Proth numbers with other values of k, against the bounded-base test.
void test_other_proth_numbers() {
    const std::uint32_t multipliers[] = {1, 5, 7, 9, 13, 1023, 65535, 4294967295u};
    for (const std::uint32_t k : multipliers) {
        for (std::size_t m = 64; m <= bounded_base_cross_check_bits.value() - 32; m += 7) {
            const BigInteger n = proth_number(k, m);
            CHECK_EQUAL_AT(proth_name(k, m), prime_capacitor::is_prime(n), prime_capacitor::is_prime_bounded_base(n));
        }
    }
}

/// The Fermat numbers F1 to F4 are prime, and F5 to F14 are composite. F1
/// to F5 are below 2^64 and go to the 64-bit code. From F6 up, none has a
/// prime factor below 1,024, so the Proth test decides each one. Every
/// composite Fermat number passes the Fermat test with base 2, because
/// 2^(2^(j + 1)) = 1 modulo Fj.
void test_fermat_numbers() {
    for (std::size_t index = 1; index < first_composite_fermat_index; ++index) {
        const std::string name = "F" + std::to_string(index);
        const BigInteger n = proth_number(1, std::size_t{1} << index);
        check_is_prime(name, n, true);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime_bounded_base(n), true);
    }
    for (std::size_t index = first_composite_fermat_index; index <= last_fully_checked_fermat_index.value();
         ++index) {
        check_is_prime("F" + std::to_string(index), proth_number(1, std::size_t{1} << index), false);
    }
    // The Proth test proves F14 composite without finding a factor.
    if (test_support::long_tier()) {
        CHECK_EQUAL_AT("F14", prime_capacitor::is_prime(proth_number(1, std::size_t{1} << largest_fermat_index)),
                       false);
    }
}

/// Composite numbers of Proth form that pass the Fermat test with base 2.
/// Proth's theorem needs a base whose Jacobi symbol is -1, and 2 never is one
/// for these numbers, because each is 1 modulo 8. The numbers below 2^64
/// check the 64-bit code, and the numbers above it check the Proth test.
void test_fermat_pseudoprimes_of_proth_form() {
    for (const std::uint64_t n : base_2_fermat_pseudoprimes_of_proth_form) {
        // The listed number has the form and property it is listed for.
        std::uint64_t k = n - 1;
        std::size_t m = 0;
        while (k % 2 == 0) {
            k /= 2;
            ++m;
        }
        CHECK_AT(n, m < 64 && k < (std::uint64_t{1} << m));
        CHECK_EQUAL_AT(n, n % 8, std::uint64_t{1});
        CHECK_EQUAL_AT(n, test_support::power_modulo(2, n - 1, n), std::uint64_t{1});
        CHECK_AT(n, !test_support::is_prime_by_trial_division(n));

        const std::string name = std::to_string(n);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime(n), false);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime(n, Mode::strict), false);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime_bounded_base(n), false);
        check_is_prime(name, BigInteger(n), false);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime_bounded_base(BigInteger(n)), false);
    }

    // ### Above 2^64 ###
    const BigInteger large = BigInteger::from_words(test_support::multiply_words(
        {large_proth_pseudoprime_factors[0]}, {large_proth_pseudoprime_factors[1]}));
    const std::string large_name = "(3 * 2^41 + 1) * (21 * 2^41 + 1)";
    // n - 1 = k * 2^44 with k odd and k < 2^44.
    const std::uint64_t large_k = (std::uint64_t{63} << 38) + 3;
    CHECK(large_k < (std::uint64_t{1} << 44));
    CHECK_EQUAL_AT(large_name, large, BigInteger::from_words({large_k << 44, large_k >> 20}).plus(1));
    // 2^(n - 1) = 1 modulo n exactly when it is 1 modulo each prime factor p.
    // By Fermat's little theorem the exponent can be taken modulo p - 1, and
    // n - 1 = (p - 1) * q + (q - 1) for the other factor q.
    for (std::size_t i = 0; i < 2; ++i) {
        const std::uint64_t factor = large_proth_pseudoprime_factors[i];
        const std::uint64_t other = large_proth_pseudoprime_factors[1 - i];
        CHECK_AT(factor, test_support::is_prime_by_reference_test(factor));
        CHECK_EQUAL_AT(factor, test_support::power_modulo(2, (other - 1) % (factor - 1), factor), std::uint64_t{1});
    }
    check_is_prime(large_name, large, false);
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    // The Proth test is called on its own as well, so the answer cannot come
    // from any other test. The composite Fermat numbers from F6 up also pass
    // the Fermat test with base 2 and have no factor below 1,024.
    CHECK_EQUAL_AT(large_name, prime_capacitor::detail::decide_proth_number(large.words().data(), large.words().size()),
                   std::optional<bool>(false));
    for (std::size_t index = 6; index <= last_fully_checked_fermat_index.value(); ++index) {
        const BigInteger fermat = proth_number(1, std::size_t{1} << index);
        CHECK_EQUAL_AT("F" + std::to_string(index),
                       prime_capacitor::detail::decide_proth_number(fermat.words().data(), fermat.words().size()),
                       std::optional<bool>(false));
    }
#endif
}

/// Squares of Proth form. (2^(m - 1) + 1)^2 = (2^(m - 2) + 1) * 2^m + 1 and
/// (2^(m - 1) - 1)^2 = (2^(m - 2) - 1) * 2^m + 1.
void test_squares_of_proth_form() {
    const std::size_t plus_exponents[] = {39, 64, 99, 128, 299};
    const std::size_t minus_exponents[] = {61, 89, 127};
    std::vector<std::pair<std::string, BigInteger>> squares;
    for (const std::size_t exponent : plus_exponents) {
        const BigInteger root = BigInteger::power_of_two(exponent).plus(1);
        squares.emplace_back("(2^" + std::to_string(exponent) + " + 1)^2",
                             BigInteger::from_words(test_support::multiply_words(root.words(), root.words())));
    }
    for (const std::size_t exponent : minus_exponents) {
        const BigInteger root = mersenne_number(exponent);
        squares.emplace_back("(2^" + std::to_string(exponent) + " - 1)^2",
                             BigInteger::from_words(test_support::multiply_words(root.words(), root.words())));
    }
    for (const auto& [name, square] : squares) {
        check_is_prime(name, square, false);
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
        // Trial division rejects some of these before the Proth test, so the
        // Proth test is also called on its own.
        const std::optional<bool> answer =
            prime_capacitor::detail::decide_proth_number(square.words().data(), square.words().size());
        CHECK_EQUAL_AT(name, answer, std::optional<bool>(false));
#endif
    }
}

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

/// Numbers of neither form get no answer from the special-form tests, and
/// numbers of each form get one only from their own test.
void test_form_detection() {
    using prime_capacitor::detail::decide_mersenne_number;
    using prime_capacitor::detail::decide_proth_number;
    using prime_capacitor::detail::decide_special_form;

    // (2^65 + 1) * 2^10 + 1 has k with more bits than m, so it is not a Proth number.
    const BigInteger large_k = BigInteger::from_words({1025, std::uint64_t{1} << 11});
    const BigInteger neither[] = {
        mersenne_number(127).minus(2), // One bit of 2^127 - 1 cleared.
        proth_number(3, 100).plus(2),  // n - 1 is divisible by 2 only once.
        large_k,
    };
    for (const BigInteger& n : neither) {
        CHECK_AT(n, !decide_special_form(n.words()).has_value());
    }

    // 2^64 + 1 is the Fermat number F6, a Proth number, and composite.
    const BigInteger f6 = BigInteger::power_of_two(64).plus(1);
    CHECK_EQUAL(decide_proth_number(f6.words().data(), f6.words().size()), std::optional<bool>(false));
    CHECK(!decide_mersenne_number(f6.words().data(), f6.words().size()).has_value());

    // 2^65 + 1 is a Proth number that is not a square, and 3 divides it,
    // because 2^65 = 2 modulo 3. The search for a base meets the Jacobi
    // symbol 0 at base 3, which proves it composite. Trial division would
    // find 3 first, so only a direct call reaches this case.
    const BigInteger two_to_65_plus_1 = BigInteger::power_of_two(65).plus(1);
    CHECK_EQUAL(decide_proth_number(two_to_65_plus_1.words().data(), two_to_65_plus_1.words().size()),
                std::optional<bool>(false));

    // Below 2^64 neither test answers, because the 64-bit code handles those.
    const BigInteger small_mersenne = mersenne_number(61);
    CHECK(!decide_mersenne_number(small_mersenne.words().data(), small_mersenne.words().size()).has_value());
    const BigInteger small_proth = proth_number(3, 30);
    CHECK(!decide_proth_number(small_proth.words().data(), small_proth.words().size()).has_value());

    // 2^p - 1 is never a Proth number, and k * 2^m + 1 never has every bit set.
    const BigInteger m521 = mersenne_number(521);
    CHECK(!decide_proth_number(m521.words().data(), m521.words().size()).has_value());
    CHECK_EQUAL(decide_mersenne_number(m521.words().data(), m521.words().size()), std::optional<bool>(true));
    const BigInteger p534 = proth_number(3, 534);
    CHECK(!decide_mersenne_number(p534.words().data(), p534.words().size()).has_value());
    CHECK_EQUAL(decide_proth_number(p534.words().data(), p534.words().size()), std::optional<bool>(true));

    // A composite exponent proves the Mersenne number composite at once,
    // even when it has no small factor that trial division would find.
    const BigInteger m4096 = mersenne_number(4096);
    CHECK_EQUAL(decide_mersenne_number(m4096.words().data(), m4096.words().size()), std::optional<bool>(false));
}

/// The words of value with zero words added at the top, up to count words.
ReferenceWords padded_words(const BigInteger& value, std::size_t count) {
    ReferenceWords words = value.words();
    words.resize(count, 0);
    return words;
}

/// The arithmetic modulo M = 2^p - 1 that the Lucas-Lehmer test uses, at the
/// values where it wraps around: a product equal to M, and 0 - 2 and 1 - 2.
/// p = 128 fills its top word, so the reduction takes its other path.
/// The Proth power runs with two kinds of Montgomery arithmetic: the
/// schoolbook one, which squares in place, and the large-modulus one, which
/// reduces a whole product and returns a new value. Only the size decides
/// which runs, and the crossover is far above what a test can afford, so this
/// compares them directly on small Proth numbers, where both are quick. They
/// must agree on every number, prime or composite.
void test_proth_power_arithmetics_agree() {
    using prime_capacitor::detail::power_is_minus_one;

    const test_support::TierValue<std::size_t> largest_m{120, 300};
    test_support::RandomGenerator random(0x2C0FFEE17u);
    std::size_t agreed = 0;
    std::size_t minus_one_seen = 0;
    std::size_t other_seen = 0;

    for (std::size_t m = 2; m <= largest_m.value(); m += 3) {
        for (std::uint32_t k = 1; k < 40; k += 2) {
            const BigInteger n = proth_number(k, m);
            if (n.bit_length() <= 64) {
                continue;
            }
            const std::vector<std::uint64_t>& words = n.words();
            std::vector<std::uint64_t> n_minus_one = words;
            n_minus_one[0] -= 1;
            const std::size_t k_bits = n.bit_length() - m;
            if (k_bits > m) {
                continue;
            }
            // Any odd base will do here; the two arithmetics must give the
            // same value whatever it is.
            const std::uint32_t base = static_cast<std::uint32_t>(3 + 2 * (random.next() % 20));
            const bool schoolbook =
                power_is_minus_one(words.data(), words.size(), n_minus_one, m, k_bits, base, false);
            const bool large = power_is_minus_one(words.data(), words.size(), n_minus_one, m, k_bits, base, true);
            CHECK_EQUAL_AT("k=" + std::to_string(k) + ", m=" + std::to_string(m), schoolbook, large);
            ++agreed;
            if (schoolbook) {
                ++minus_one_seen;
            } else {
                ++other_seen;
            }
        }
    }
    // The widened rule accepts a k of up to 2m bits, which the loop above
    // never reaches because its k is small. Those numbers run the same power,
    // so the two arithmetics must agree there as well.
    std::size_t wide_agreed = 0;
    for (std::size_t m = 22; m <= largest_m.value(); m += 7) {
        for (int trial = 0; trial < 4; ++trial) {
            const std::size_t k_bits = m + 1 + static_cast<std::size_t>(random.next_below(m));
            BigInteger k = BigInteger::power_of_two(k_bits - 1).plus(1);
            for (std::size_t bit = 0; bit + 1 < k_bits; bit += 32) {
                if ((random.next() & 1u) != 0) {
                    k = k.plus(BigInteger::power_of_two(bit).times(2));
                }
            }
            const BigInteger n = k.times(BigInteger::power_of_two(m)).plus(1);
            if (n.bit_length() < 65 || n.bit_length() - m > 2 * m) {
                continue;
            }
            const std::vector<std::uint64_t>& words = n.words();
            std::vector<std::uint64_t> n_minus_one = words;
            n_minus_one[0] -= 1;
            const std::uint32_t base = static_cast<std::uint32_t>(3 + 2 * (random.next() % 20));
            const std::string label = "wide k, m=" + std::to_string(m);
            CHECK_EQUAL_AT(label,
                           power_is_minus_one(words.data(), words.size(), n_minus_one, m, n.bit_length() - m, base,
                                              false),
                           power_is_minus_one(words.data(), words.size(), n_minus_one, m, n.bit_length() - m, base,
                                              true));
            ++wide_agreed;
        }
    }

    CHECK(agreed > 200);
    CHECK(wide_agreed > 20);
    CHECK(minus_one_seen > 0);
    CHECK(other_seen > 0);
}

void test_mersenne_modulus() {
    for (const std::size_t exponent : {89u, 127u, 128u}) {
        const std::string name = "modulo 2^" + std::to_string(exponent) + " - 1";
        const prime_capacitor::detail::MersenneModulus modulus(exponent);
        const std::size_t count = modulus.size();
        CHECK_EQUAL_AT(name, count, (exponent + 63) / 64);
        const BigInteger m = mersenne_number(exponent);
        ReferenceWords value(count, 0);

        // ### Reduction ###
        // M reduces to 0, 2^p to 1, and (M - 1)^2 = M^2 - 2M + 1 to 1.
        const BigInteger m_minus_1 = m.minus(1);
        const std::pair<std::string, BigInteger> products[] = {
            {"M", m},
            {"2^p", BigInteger::power_of_two(exponent)},
            {"(M - 1)^2", BigInteger::from_words(test_support::multiply_words(m_minus_1.words(), m_minus_1.words()))},
        };
        const BigInteger expected_remainders[] = {BigInteger(0), BigInteger(1), BigInteger(1)};
        for (std::size_t i = 0; i < 3; ++i) {
            const ReferenceWords product = padded_words(products[i].second, 2 * count);
            modulus.reduce(product.data(), value.data());
            CHECK_EQUAL_AT(name + ": " + products[i].first, BigInteger::from_words(value), expected_remainders[i]);
        }

        // ### Subtracting Two ###
        // 0 and 1 wrap around to M - 2 and M - 1; 2 and M - 1 do not wrap.
        const std::pair<BigInteger, BigInteger> subtractions[] = {
            {BigInteger(0), m.minus(2)},
            {BigInteger(1), m.minus(1)},
            {BigInteger(2), BigInteger(0)},
            {m.minus(1), m.minus(3)},
        };
        for (const auto& [start, expected] : subtractions) {
            value = padded_words(start, count);
            modulus.subtract_two(value.data());
            CHECK_EQUAL_AT(name + ": " + start.to_decimal() + " - 2", BigInteger::from_words(value), expected);
        }
    }
}

#endif // PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

/// The Proth proof reaches numbers whose k has up to 2m bits, where one power
/// shows that every prime factor is 1 modulo 2^m and a check on the pair
/// (k mod 2^m, k div 2^m) settles what is left. These composites pass that
/// power for the base the library picks, so only the pair check rejects them.
/// Each is (1 + u * 2^m)(1 + 2u * 2^m) for two primes.
void test_proth_numbers_above_the_old_cutoff() {
    static const char* const fooling_composites[] = {
        "2377351727150467645441",
        "4416352744454743634686771201",
        "6955911573863795864245370881",
        "27285244164548005429468200961",
        "232969328675659942364493863976961",
        "4211640528236711555264393143910401",
        "18341129134028649402304818598379521",
    };
    for (const char* const text : fooling_composites) {
        const BigInteger n = BigInteger::from_decimal(text);
        CHECK_AT(text, !is_prime(n));
        CHECK_AT(text, !is_prime(n, Mode::strict));
    }

    // Numbers of the widened form must get the same answer as the bounded-base
    // test, which uses none of this reasoning.
    const test_support::TierValue<std::size_t> largest_m{40, 64};
    test_support::RandomGenerator random(0x9B07CA51u);
    std::size_t agreed = 0;
    std::size_t primes_found = 0;
    for (std::size_t m = 22; m <= largest_m.value(); ++m) {
        for (int trial = 0; trial < 12; ++trial) {
            const std::size_t k_bits = m + 1 + static_cast<std::size_t>(random.next_below(m));
            BigInteger k = BigInteger::power_of_two(k_bits - 1).plus(1);
            for (std::size_t bit = 0; bit + 1 < k_bits; bit += 32) {
                if ((random.next() & 1u) != 0) {
                    k = k.plus(BigInteger::power_of_two(bit).times(2));
                }
            }
            const BigInteger n = k.times(BigInteger::power_of_two(m)).plus(1);
            if (n.bit_length() < 65) {
                continue;
            }
            const std::string label = "k*2^" + std::to_string(m) + "+1 of " + std::to_string(n.bit_length()) + " bits";
            const bool exact = is_prime_bounded_base(n);
            CHECK_EQUAL_AT(label, is_prime(n), exact);
            CHECK_EQUAL_AT(label, is_prime(n, Mode::strict), exact);
            ++agreed;
            if (exact) {
                ++primes_found;
            }
        }
    }
    CHECK(agreed > 100);
    CHECK(primes_found > 0);

    // A perfect square of the widened form is composite, and the test must say
    // so without looking for a base.
    for (const std::size_t m : {24u, 32u}) {
        const BigInteger root = BigInteger::power_of_two(m).plus(1);
        const BigInteger square = root.times(root);
        if (square.minus(1).bit_length() != 0) {
            CHECK_AT("square of Proth form", !is_prime(square));
        }
    }
}

/// The next and previous prime searches answer with the special-form tests, so
/// a search that lands on a Mersenne or Proth prime proves it with one
/// exponentiation instead of every base of the bounded-base test. Without that
/// step these sizes take from minutes to hours.
void test_searches_use_special_forms() {
    std::vector<std::pair<std::string, BigInteger>> primes = {
        {"2^521 - 1", mersenne_number(521)},
        {"3 * 2^189 + 1", proth_number(3, 189)},
    };
    if (test_support::long_tier()) {
        primes.emplace_back("2^1279 - 1", mersenne_number(1279));
        primes.emplace_back("2^4423 - 1", mersenne_number(4423));
        primes.emplace_back("3 * 2^534 + 1", proth_number(3, 534));
    }
    for (const std::pair<std::string, BigInteger>& entry : primes) {
        const std::string& name = entry.first;
        const BigInteger& prime = entry.second;
        CHECK_AT(name, is_prime(prime));
        CHECK_EQUAL_AT(name, next_prime(prime.minus(1)).to_decimal(), prime.to_decimal());
        const std::optional<BigInteger> previous = previous_prime(prime.plus(1));
        CHECK_AT(name, previous.has_value());
        if (previous) {
            CHECK_EQUAL_AT(name, previous->to_decimal(), prime.to_decimal());
        }
        // The answer does not depend on the thread count.
        CHECK_EQUAL_AT(name, next_prime(prime.minus(1), Mode::standard, 4).to_decimal(), prime.to_decimal());
        // Strict mode already used these tests and must still agree.
        CHECK_EQUAL_AT(name, next_prime(prime.minus(1), Mode::strict, 1).to_decimal(), prime.to_decimal());
    }

    // A number of the same shape that is composite must not stop a search.
    // 2^67 - 1 is 193707721 * 761838257287, so the next prime lies above it.
    const BigInteger composite = mersenne_number(67);
    CHECK_AT("2^67 - 1", !is_prime(composite));
    const BigInteger above = next_prime(composite.minus(1));
    CHECK_AT("2^67 - 1", above.compare(composite) > 0);
    CHECK_AT("2^67 - 1", is_prime(above));
}

void run_tests() {
    test_mersenne_numbers();
    test_proth_numbers_with_k_3();
    test_other_proth_numbers();
    test_fermat_numbers();
    test_fermat_pseudoprimes_of_proth_form();
    test_squares_of_proth_form();
    test_proth_numbers_above_the_old_cutoff();
    test_searches_use_special_forms();
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    test_form_detection();
    test_proth_power_arithmetics_agree();
    test_mersenne_modulus();
#endif
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-special-forms", argument_count, arguments, run_tests);
}
