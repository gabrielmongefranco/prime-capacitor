/*
This file is part of Prime Capacitor
test-tricky-composites.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-26
Summary: Tests composite numbers that fool weaker primality tests: strong
         pseudoprimes to many bases, Carmichael numbers, squares of primes, and
         products of the forms p(2p - 1) and p(4p - 3). Each one is proven
         composite by multiplying its prime factors back, and every interface
         of the library must call it composite.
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
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#include "big-primality.hpp"
#endif

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::Mode;
using prime_capacitor::maximum_big_integer_bits;
using test_support::ReferenceWords;

// ### Test Configuration ###

// The strong and Fermat tests in this file try prime bases below this number.
constexpr std::uint64_t small_base_limit = 100;

// The number of Chernick numbers above 2^64 that the test finds.
constexpr std::size_t chernick_number_count = 3;

// (6k + 1)(12k + 1)(18k + 1) is a little more than 1296 k^3, which is below
// 2^64 for every k up to 200,000, so the search for values above 2^64 starts there.
constexpr std::uint64_t first_chernick_multiplier = 200000;

// ### Simple Arithmetic Below 2^127 ###

// The functions below are written for clarity and share no code with the
// library. A modular product is built by doubling and adding, so no step
// needs a multiplication wider than the operands.

/// An unsigned number below 2^128, as a high and a low word.
struct Unsigned128 {
    std::uint64_t high = 0;
    std::uint64_t low = 0;
};

bool operator==(const Unsigned128& a, const Unsigned128& b) {
    return a.high == b.high && a.low == b.low;
}

bool is_below(const Unsigned128& a, const Unsigned128& b) {
    return a.high != b.high ? a.high < b.high : a.low < b.low;
}

/// a + b. The sum must be below 2^128.
Unsigned128 add(const Unsigned128& a, const Unsigned128& b) {
    const std::uint64_t low = a.low + b.low;
    const std::uint64_t carry = low < a.low ? 1 : 0;
    return {a.high + b.high + carry, low};
}

/// a - b, for a at least b.
Unsigned128 subtract(const Unsigned128& a, const Unsigned128& b) {
    const std::uint64_t borrow = a.low < b.low ? 1 : 0;
    return {a.high - b.high - borrow, a.low - b.low};
}

bool bit_is_set(const Unsigned128& value, unsigned index) {
    const std::uint64_t word = index < 64 ? value.low : value.high;
    return ((word >> (index % 64)) & 1u) != 0;
}

Unsigned128 shift_right_by_one(const Unsigned128& value) {
    return {value.high >> 1, (value.low >> 1) | (value.high << 63)};
}

/// (a + b) mod modulus, for a and b below modulus. The modulus is below
/// 2^127, so the sum cannot pass 2^128.
Unsigned128 add_modulo(const Unsigned128& a, const Unsigned128& b, const Unsigned128& modulus) {
    const Unsigned128 sum = add(a, b);
    return is_below(sum, modulus) ? sum : subtract(sum, modulus);
}

/// (a * b) mod modulus, by doubling the result and adding a for each bit of
/// b, from the top bit down. a must be below modulus.
Unsigned128 multiply_modulo(const Unsigned128& a, const Unsigned128& b, const Unsigned128& modulus) {
    Unsigned128 result;
    for (unsigned index = 128; index-- > 0;) {
        result = add_modulo(result, result, modulus);
        if (bit_is_set(b, index)) {
            result = add_modulo(result, a, modulus);
        }
    }
    return result;
}

/// (base ^ exponent) mod modulus, for base below modulus and modulus above 1.
Unsigned128 power_modulo(const Unsigned128& base, const Unsigned128& exponent, const Unsigned128& modulus) {
    Unsigned128 result{0, 1};
    for (unsigned index = 128; index-- > 0;) {
        result = multiply_modulo(result, result, modulus);
        if (bit_is_set(exponent, index)) {
            result = multiply_modulo(result, base, modulus);
        }
    }
    return result;
}

/// The value of a BigInteger below 2^127.
Unsigned128 to_unsigned_128(const BigInteger& value) {
    const ReferenceWords& words = value.words();
    CHECK_AT(value, value.bit_length() < 128);
    return {words.size() > 1 ? words[1] : 0, words.empty() ? 0 : words[0]};
}

/// The Fermat test: true when base^(n - 1) mod n is 1. n must be above base.
bool passes_fermat_test(const Unsigned128& n, std::uint64_t base) {
    const Unsigned128 one{0, 1};
    return power_modulo({0, base}, subtract(n, one), n) == one;
}

/// The strong test of Miller and Rabin to one base. n must be odd and above
/// base. With n - 1 = odd_part * 2^twos, n passes when base^odd_part is 1 or
/// n - 1, or when squaring it up to twos - 1 times reaches n - 1.
bool passes_strong_test(const Unsigned128& n, std::uint64_t base) {
    const Unsigned128 one{0, 1};
    const Unsigned128 n_minus_one = subtract(n, one);
    Unsigned128 odd_part = n_minus_one;
    unsigned twos = 0;
    while (!bit_is_set(odd_part, 0)) {
        odd_part = shift_right_by_one(odd_part);
        ++twos;
    }
    Unsigned128 value = power_modulo({0, base}, odd_part, n);
    if (value == one || value == n_minus_one) {
        return true;
    }
    for (unsigned round = 1; round < twos; ++round) {
        value = multiply_modulo(value, value, n);
        if (value == n_minus_one) {
            return true;
        }
    }
    return false;
}

/// The prime bases below small_base_limit, in ascending order.
std::vector<std::uint64_t> small_prime_bases() {
    const std::vector<bool> is_prime = test_support::sieve_below(small_base_limit);
    std::vector<std::uint64_t> bases;
    for (std::uint64_t n = 2; n < small_base_limit; ++n) {
        if (is_prime[static_cast<std::size_t>(n)]) {
            bases.push_back(n);
        }
    }
    return bases;
}

/// The smallest prime base for which n fails the strong test, or 0 when n
/// passes every prime base below small_base_limit.
std::uint64_t first_strong_witness(const Unsigned128& n) {
    for (const std::uint64_t base : small_prime_bases()) {
        if (!passes_strong_test(n, base)) {
            return base;
        }
    }
    return 0;
}

/// The number of consecutive prime bases, starting at 2, for which n passes
/// the strong test.
std::size_t strong_bases_passed(const Unsigned128& n) {
    std::size_t count = 0;
    for (const std::uint64_t base : small_prime_bases()) {
        if (!passes_strong_test(n, base)) {
            break;
        }
        ++count;
    }
    return count;
}

// ### Checks For One Composite ###

/// Proves that the product of the factors is the value, and that each factor
/// is prime. With two or more prime factors, the value is composite without
/// relying on any primality test of the value itself.
void check_factors(const BigInteger& value, const std::vector<BigInteger>& factors) {
    CHECK_AT(value, factors.size() >= 2);
    ReferenceWords product{1};
    for (const BigInteger& factor : factors) {
        CHECK_AT(value, factor > BigInteger(1));
        product = test_support::multiply_words(product, factor.words());
        CHECK_EQUAL_AT(factor, prime_capacitor::is_prime(factor), true);
        CHECK_EQUAL_AT(factor, prime_capacitor::is_prime_bounded_base(factor), true);
        if (const std::optional<std::uint64_t> small = factor.to_uint64()) {
            CHECK_EQUAL_AT(factor, test_support::is_prime_by_reference_test(*small), true);
            CHECK_EQUAL_AT(factor, prime_capacitor::is_prime(*small), true);
        }
    }
    // The decimal text comes from a conversion that shares no code with the library.
    CHECK_EQUAL_AT(value, test_support::reference_decimal_from_words(product), value.to_decimal());
    CHECK_AT(value, product == value.words());
}

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
/// Runs the strong test to base 2 on an odd composite with a divisor sink.
/// The answer must be the one the test gives without a sink, and whatever
/// the sink holds must be a divisor above 1 and below the value whose
/// quotient multiplies back to it. A divisor that was not converted out of
/// Montgomery form, or converted twice, would almost never pass that check.
void check_screen_divisor(const BigInteger& value) {
    if (value.words().empty() || (value.words()[0] & 1u) == 0) {
        return;
    }
    std::vector<std::uint64_t> divisor;
    const bool with_sink = prime_capacitor::detail::passes_strong_test_to_base_2(value.words(), &divisor);
    const bool without_sink = prime_capacitor::detail::passes_strong_test_to_base_2(value.words());
    CHECK_EQUAL_AT(value, with_sink, without_sink);
    if (with_sink) {
        // A number that passes exposes no square root of 1 to work with.
        CHECK_AT(value, divisor.empty());
        return;
    }
    if (divisor.empty()) {
        return;
    }
    const BigInteger found = BigInteger::from_words(divisor);
    CHECK_AT(value, found > BigInteger(1));
    CHECK_AT(value, found < value);
    const BigInteger quotient = value / found;
    CHECK_EQUAL_AT(value, found * quotient, value);
}
#endif

/// Checks that every interface of the library calls the value composite.
void check_composite_everywhere(const BigInteger& value) {
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    check_screen_divisor(value);
#endif
    CHECK_EQUAL_AT(value, prime_capacitor::is_prime(value), false);
    CHECK_EQUAL_AT(value, prime_capacitor::is_prime(value, Mode::standard), false);
    CHECK_EQUAL_AT(value, prime_capacitor::is_prime(value, Mode::strict), false);
    CHECK_EQUAL_AT(value, prime_capacitor::is_prime_bounded_base(value), false);

    if (const std::optional<std::uint64_t> small = value.to_uint64()) {
        const std::uint64_t n = *small;
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n), false);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::strict), false);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime_fixed_base(n), false);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime_bounded_base(n), false);
        CHECK_EQUAL_AT(n, pc_is_prime_u64(n), false);
        CHECK_EQUAL_AT(n, pc_is_prime_strict_u64(n), false);
    }

    const std::string text = value.to_decimal();
    bool result = true;
    CHECK_EQUAL_AT(value, pc_is_prime_decimal(text.c_str(), text.size(), PC_BIG_INTEGER_MAX_BITS, &result), PC_OK);
    CHECK_EQUAL_AT(value, result, false);
}

/// Reads a value from decimal text, checked against the reference conversion.
BigInteger value_from_text(const std::string& text) {
    const BigInteger value = BigInteger::from_decimal(text, maximum_big_integer_bits);
    CHECK_AT(text, value.words() == test_support::reference_words_from_decimal(text));
    return value;
}

/// The product of the factors, built with the reference arithmetic.
BigInteger product_of(const std::vector<BigInteger>& factors) {
    ReferenceWords product{1};
    for (const BigInteger& factor : factors) {
        product = test_support::multiply_words(product, factor.words());
    }
    return BigInteger::from_words(product);
}

std::vector<BigInteger> as_big_integers(const std::vector<std::uint64_t>& values) {
    std::vector<BigInteger> numbers;
    for (const std::uint64_t value : values) {
        numbers.emplace_back(value);
    }
    return numbers;
}

// ### Strong Pseudoprimes To Many Bases ###

/// A strong pseudoprime to every prime base below its first witness.
struct StrongPseudoprime {
    const char* value;
    std::vector<const char*> factors;
    std::uint64_t first_witness;
    std::size_t bases_passed;
};

// These are the smallest strong pseudoprimes to the first 11, 12, and 13
// prime bases. A Miller-Rabin test with only those bases calls them prime.
const std::vector<StrongPseudoprime>& strong_pseudoprimes() {
    static const std::vector<StrongPseudoprime> numbers = {
        {"3825123056546413051", {"149491", "747451", "34233211"}, 37, 11},
        {"318665857834031151167461", {"399165290221", "798330580441"}, 41, 12},
        {"3317044064679887385961981", {"1287836182261", "2575672364521"}, 43, 13},
    };
    return numbers;
}

void test_strong_pseudoprimes() {
    for (const StrongPseudoprime& pseudoprime : strong_pseudoprimes()) {
        const BigInteger value = value_from_text(pseudoprime.value);
        std::vector<BigInteger> factors;
        for (const char* const factor : pseudoprime.factors) {
            factors.push_back(value_from_text(factor));
        }
        check_factors(value, factors);
        check_composite_everywhere(value);

        const Unsigned128 n = to_unsigned_128(value);
        CHECK_EQUAL_AT(value, first_strong_witness(n), pseudoprime.first_witness);
        CHECK_EQUAL_AT(value, strong_bases_passed(n), pseudoprime.bases_passed);
    }
}

/// The primes next to two of the pseudoprimes. The expected values were
/// computed with an independent program.
void test_searches_next_to_pseudoprimes() {
    const BigInteger pseudoprime_12 = value_from_text("318665857834031151167461");
    const BigInteger next = value_from_text("318665857834031151167483");
    const BigInteger pseudoprime_13 = value_from_text("3317044064679887385961981");
    const BigInteger previous = value_from_text("3317044064679887385961813");

    for (const Mode mode : {Mode::standard, Mode::strict}) {
        CHECK_EQUAL_AT(pseudoprime_12, prime_capacitor::next_prime(pseudoprime_12, mode), next);
        CHECK_EQUAL_AT(pseudoprime_13, prime_capacitor::previous_prime(pseudoprime_13, mode), previous);
    }
    CHECK_EQUAL(prime_capacitor::is_prime(next), true);
    CHECK_EQUAL(prime_capacitor::is_prime(previous), true);
    for (BigInteger between = pseudoprime_12.plus(1); between < next; between = between.plus(1)) {
        CHECK_EQUAL_AT(between, prime_capacitor::is_prime(between), false);
    }
    for (BigInteger between = previous.plus(1); between < pseudoprime_13; between = between.plus(1)) {
        CHECK_EQUAL_AT(between, prime_capacitor::is_prime(between), false);
    }

    // The same searches through the C interface.
    char buffer[PC_DECIMAL_BUFFER_SIZE];
    const std::string text_12 = pseudoprime_12.to_decimal();
    CHECK_EQUAL(pc_next_prime_decimal(text_12.c_str(), text_12.size(), PC_BIG_INTEGER_MAX_BITS, buffer, sizeof(buffer)),
                PC_OK);
    CHECK_EQUAL(std::string(buffer), next.to_decimal());
    const std::string text_13 = pseudoprime_13.to_decimal();
    CHECK_EQUAL(pc_prev_prime_decimal(text_13.c_str(), text_13.size(), PC_BIG_INTEGER_MAX_BITS, buffer, sizeof(buffer)),
                PC_OK);
    CHECK_EQUAL(std::string(buffer), previous.to_decimal());
}

// ### Carmichael Numbers ###

/// A Carmichael number passes the Fermat test to every base that shares no
/// factor with it.
void check_carmichael_property(const BigInteger& value) {
    const Unsigned128 n = to_unsigned_128(value);
    for (const std::uint64_t base : small_prime_bases()) {
        // A base that divides n fails the Fermat test, so it is skipped.
        // 1 * n mod base is the remainder of n divided by base.
        const bool base_divides_n = multiply_modulo({0, 1}, n, {0, base}) == Unsigned128{0, 0};
        if (!base_divides_n) {
            CHECK_AT(value.to_decimal() + " to base " + std::to_string(base), passes_fermat_test(n, base));
        }
    }
}

void test_small_carmichael_numbers() {
    const std::vector<std::pair<std::uint64_t, std::vector<std::uint64_t>>> numbers = {
        {561, {3, 11, 17}},
        {41041, {7, 11, 13, 41}},
    };
    for (const auto& [value, factors] : numbers) {
        const BigInteger number(value);
        check_factors(number, as_big_integers(factors));
        check_composite_everywhere(number);
        check_carmichael_property(number);
    }
}

/// Chernick's form (6k + 1)(12k + 1)(18k + 1) is a Carmichael number whenever
/// all three factors are prime. The test finds the first ones above 2^64.
void test_chernick_numbers() {
    std::size_t found = 0;
    for (std::uint64_t k = first_chernick_multiplier; found < chernick_number_count; ++k) {
        const std::uint64_t first = 6 * k + 1;
        const std::uint64_t second = 12 * k + 1;
        const std::uint64_t third = 18 * k + 1;
        if (!prime_capacitor::is_prime(first) || !prime_capacitor::is_prime(second) || !prime_capacitor::is_prime(third)) {
            continue;
        }
        const std::vector<BigInteger> factors = as_big_integers({first, second, third});
        const BigInteger value = product_of(factors);
        if (value.bit_length() <= 64) {
            continue;
        }
        ++found;
        check_factors(value, factors);
        check_composite_everywhere(value);
        const Unsigned128 n = to_unsigned_128(value);
        for (const std::uint64_t base : {2u, 3u, 5u, 7u}) {
            CHECK_AT(value.to_decimal() + " to base " + std::to_string(base), passes_fermat_test(n, base));
        }
        check_carmichael_property(value);
    }
    CHECK_EQUAL(found, chernick_number_count);
}

// ### Squares Of Primes ###

void test_squares_of_primes() {
    // 1093 and 3511 are the only known Wieferich primes: 2^(p - 1) mod p^2 is
    // 1. Their squares are therefore Fermat pseudoprimes to base 2.
    for (const std::uint64_t prime : {1093u, 3511u}) {
        const BigInteger square(prime * prime);
        check_factors(square, as_big_integers({prime, prime}));
        check_composite_everywhere(square);
        CHECK_AT(square, passes_fermat_test(to_unsigned_128(square), 2));
    }

    // The largest prime below 2^32 is 2^32 - 5. Its square is the largest
    // square of a prime below 2^64.
    const std::optional<std::uint64_t> largest_32_bit = prime_capacitor::previous_prime(std::uint64_t{1} << 32);
    CHECK_EQUAL(largest_32_bit, 4294967291u);
    for (std::uint64_t n = 4294967292u; n < (std::uint64_t{1} << 32); ++n) {
        CHECK_AT(n, !test_support::is_prime_by_reference_test(n));
    }
    if (largest_32_bit) {
        const std::uint64_t prime = *largest_32_bit;
        const BigInteger square(prime * prime);
        CHECK_EQUAL(square.to_decimal(), "18446744030759878681");
        check_factors(square, as_big_integers({prime, prime}));
        check_composite_everywhere(square);
    }

    // A 100-bit prime from the library's own search: 2^99 + 255, as an
    // independent program also found.
    const BigInteger prime_100 = prime_capacitor::next_prime(BigInteger::power_of_two(99));
    CHECK_EQUAL(prime_100, BigInteger::power_of_two(99).plus(255));
    CHECK_EQUAL(prime_100.bit_length(), 100u);
    for (BigInteger between = BigInteger::power_of_two(99).plus(1); between < prime_100; between = between.plus(1)) {
        CHECK_EQUAL_AT(between, prime_capacitor::is_prime(between), false);
    }
    const BigInteger square_100 = product_of({prime_100, prime_100});
    CHECK_EQUAL(square_100.bit_length(), 199u);
    check_factors(square_100, {prime_100, prime_100});
    check_composite_everywhere(square_100);
}

// ### Products Of Related Primes ###

/// The first prime p at or above start for which multiplier * p - subtrahend
/// is also prime. For n = p(2p - 1) and n = p(4p - 3), n - 1 is a multiple of
/// p - 1, so every base passes the Fermat test modulo p. Two of the strong
/// pseudoprimes above have the form p(2p - 1).
std::uint64_t first_related_prime(std::uint64_t start, std::uint64_t multiplier, std::uint64_t subtrahend) {
    std::optional<std::uint64_t> p = prime_capacitor::next_prime(start - 1);
    while (p && !prime_capacitor::is_prime(multiplier * *p - subtrahend)) {
        p = prime_capacitor::next_prime(*p);
    }
    CHECK_AT(start, p.has_value());
    return p.value_or(2);
}

void test_products_of_related_primes() {
    struct Form {
        std::uint64_t multiplier;
        std::uint64_t subtrahend;
        std::uint64_t start_below_2_to_64; // The product stays below 2^64.
        std::uint64_t start_above_2_to_64; // The product is above 2^64.
    };
    const Form forms[] = {
        {2, 1, std::uint64_t{1} << 30, std::uint64_t{1} << 40},
        {4, 3, std::uint64_t{1} << 29, std::uint64_t{1} << 40},
    };
    for (const Form& form : forms) {
        for (const std::uint64_t start : {form.start_below_2_to_64, form.start_above_2_to_64}) {
            const std::uint64_t p = first_related_prime(start, form.multiplier, form.subtrahend);
            const std::uint64_t q = form.multiplier * p - form.subtrahend;
            const std::vector<BigInteger> factors = as_big_integers({p, q});
            const BigInteger value = product_of(factors);
            CHECK_EQUAL_AT(value, value.bit_length() <= 64, start == form.start_below_2_to_64);
            check_factors(value, factors);
            check_composite_everywhere(value);
        }
    }
}

void run_tests() {
    test_strong_pseudoprimes();
    test_searches_next_to_pseudoprimes();
    test_small_carmichael_numbers();
    test_chernick_numbers();
    test_squares_of_primes();
    test_products_of_related_primes();
}

} // namespace

int main() {
    return test_support::run("test-tricky-composites", run_tests);
}
