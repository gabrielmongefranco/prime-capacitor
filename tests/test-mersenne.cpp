/*
This file is part of Prime Capacitor
test-mersenne.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Tests the library on Mersenne numbers, which have the form 2^p - 1, and
         on the primes next to each power of two, for every size that fits in
         64 bits. Mersenne numbers of 65 bits and more are tested through the
         BigInteger interface against a Lucas-Lehmer test on several words.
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
#include <vector>

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::Mode;
using test_support::ReferenceWords;
using OptionalNumber = std::optional<std::uint64_t>;

// ### Known Values ###

// The exponents p up to 64 for which 2^p - 1 is prime. These are the first
// nine Mersenne primes. The next one, 2^89 - 1, does not fit in 64 bits.
constexpr unsigned mersenne_prime_exponents[] = {2, 3, 5, 7, 13, 17, 19, 31, 61};

// The largest exponent whose Mersenne number fits in 64 bits.
constexpr unsigned largest_exponent = 64;

/// A composite Mersenne number with its complete factorization into primes.
struct FactoredMersenne {
    unsigned exponent;
    std::vector<std::uint64_t> prime_factors;
};

// The exponents 11, 23, and 29 are prime, which shows that a prime exponent
// does not make the Mersenne number prime.
const std::vector<FactoredMersenne>& factored_mersenne_numbers() {
    static const std::vector<FactoredMersenne> numbers = {
        {9, {7, 73}},
        {11, {23, 89}},
        {15, {7, 31, 151}},
        {23, {47, 178481}},
        {29, {233, 1103, 2089}},
    };
    return numbers;
}

// The primes next to each power of two are checked from this exponent up.
// Below it, every input is answered by the built-in prime table.
constexpr unsigned first_power_of_two = 21;

// Every exponent p up to 607 for which 2^p - 1 is prime: the first 14
// Mersenne primes. The next one, 2^1279 - 1, is beyond the tests.
constexpr unsigned all_mersenne_prime_exponents[] = {2, 3, 5, 7, 13, 17, 19, 31, 61, 89, 107, 127, 521, 607};

// The Lucas-Lehmer test on several words runs for every exponent up to this one.
constexpr unsigned largest_lucas_lehmer_exponent = 607;

// Every Mersenne number with an exponent in this range is tested through the
// BigInteger interface in both modes. Each prime among them takes a few
// milliseconds.
constexpr unsigned first_big_exponent = 65;
constexpr unsigned last_big_exponent = 128;

// Larger Mersenne numbers tested with is_prime only, because the proof that
// a prime of about 600 bits is prime takes a few seconds. 2^257 - 1 is
// composite, and the others are prime.
constexpr unsigned large_exponents[] = {257, 521, 607};

// Frank Nelson Cole's factorization of 2^67 - 1.
constexpr std::uint64_t mersenne_67_factors[] = {193707721, 761838257287};

// ### Helpers ###

/// 2^exponent - 1, for an exponent from 1 through 64.
constexpr std::uint64_t mersenne_number(unsigned exponent) noexcept {
    return exponent == 64 ? UINT64_MAX : (std::uint64_t{1} << exponent) - 1;
}

/// The Lucas-Lehmer test: for an odd prime p, the number 2^p - 1 is prime
/// exactly when the sequence that starts at 4 and maps s to s^2 - 2 reaches 0
/// modulo 2^p - 1 after p - 2 steps. This is a different method from the
/// Miller-Rabin tests in the library, so it checks them independently.
bool passes_lucas_lehmer(unsigned odd_prime_exponent) noexcept {
    const std::uint64_t modulus = mersenne_number(odd_prime_exponent);
    std::uint64_t value = 4 % modulus;
    for (unsigned step = 0; step + 2 < odd_prime_exponent; ++step) {
        const std::uint64_t square = test_support::multiply_modulo(value, value, modulus);
        // Subtracting 2 is the same as adding modulus - 2.
        value = test_support::add_modulo(square, modulus - 2, modulus);
    }
    return value == 0;
}

/// Whether 2^exponent - 1 is prime, decided without the library. A Mersenne
/// number with a composite exponent is always composite, and 2^2 - 1 is 3.
bool is_mersenne_prime_by_reference(unsigned exponent) noexcept {
    if (!test_support::is_prime_by_trial_division(exponent)) {
        return false;
    }
    return exponent == 2 || passes_lucas_lehmer(exponent);
}

/// Checks every way of asking whether n is prime against the expected answer.
void check_is_prime_everywhere(std::uint64_t n, bool expected) {
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::strict), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime_fixed_base(n), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime_bounded_base(n), expected);
    CHECK_EQUAL_AT(n, pc_is_prime_u64(n), expected);
    CHECK_EQUAL_AT(n, pc_is_prime_strict_u64(n), expected);
}

/// Checks that the reference test finds no prime strictly between low and high.
void check_no_prime_between(std::uint64_t low, std::uint64_t high) {
    for (std::uint64_t n = low + 1; n < high; ++n) {
        CHECK_AT(n, !test_support::is_prime_by_reference_test(n));
    }
}

// ### Lucas-Lehmer Test On Several Words ###

// These functions use the reference arithmetic of the tests, which shares no
// code with the library, so the test is independent of it at every size.

/// 2^exponent - 1 as words, lowest word first.
ReferenceWords mersenne_words(unsigned exponent) {
    ReferenceWords words(exponent / 64, UINT64_MAX);
    if (exponent % 64 != 0) {
        words.push_back((std::uint64_t{1} << (exponent % 64)) - 1);
    }
    return words;
}

/// The bits of value from bit first upward, moved down to start at bit 0.
ReferenceWords bits_from(const ReferenceWords& value, unsigned first) {
    const std::size_t word_shift = first / 64;
    const unsigned bit_shift = first % 64;
    ReferenceWords result;
    for (std::size_t index = word_shift; index < value.size(); ++index) {
        std::uint64_t word = value[index] >> bit_shift;
        if (bit_shift != 0 && index + 1 < value.size()) {
            word |= value[index + 1] << (64 - bit_shift);
        }
        result.push_back(word);
    }
    test_support::remove_top_zero_words(result);
    return result;
}

/// The bits of value below bit count.
ReferenceWords bits_below(const ReferenceWords& value, unsigned count) {
    ReferenceWords result;
    for (std::size_t index = 0; index < value.size() && index * 64 < count; ++index) {
        std::uint64_t word = value[index];
        if ((index + 1) * 64 > count) {
            word &= (std::uint64_t{1} << (count % 64)) - 1;
        }
        result.push_back(word);
    }
    test_support::remove_top_zero_words(result);
    return result;
}

/// value mod 2^exponent - 1. Because 2^exponent leaves the remainder 1,
/// high * 2^exponent + low has the same remainder as high + low, so the bits
/// above the exponent are added onto the bits below it until none are left.
ReferenceWords reduce_modulo_mersenne(ReferenceWords value, unsigned exponent) {
    while (test_support::bit_length_of_words(value) > exponent) {
        value = test_support::add_words(bits_below(value, exponent), bits_from(value, exponent));
    }
    if (value == mersenne_words(exponent)) {
        value.clear();
    }
    return value;
}

/// The Lucas-Lehmer test, as in passes_lucas_lehmer, for an odd prime
/// exponent of any size.
bool passes_lucas_lehmer_on_words(unsigned odd_prime_exponent) {
    // The lowest word of 2^p - 1 is at least 7 for p of 3 or more, so
    // subtracting 2 from it never borrows.
    ReferenceWords modulus_minus_two = mersenne_words(odd_prime_exponent);
    modulus_minus_two[0] -= 2;

    ReferenceWords value = reduce_modulo_mersenne({4}, odd_prime_exponent);
    for (unsigned step = 0; step + 2 < odd_prime_exponent; ++step) {
        const ReferenceWords square = reduce_modulo_mersenne(test_support::multiply_words(value, value), odd_prime_exponent);
        // Subtracting 2 is the same as adding modulus - 2.
        value = reduce_modulo_mersenne(test_support::add_words(square, modulus_minus_two), odd_prime_exponent);
    }
    return value.empty();
}

/// Whether 2^exponent - 1 is prime, decided without the library, for an
/// exponent of any size.
bool is_mersenne_prime_by_words(unsigned exponent) {
    if (!test_support::is_prime_by_trial_division(exponent)) {
        return false;
    }
    return exponent == 2 || passes_lucas_lehmer_on_words(exponent);
}

/// The name of a Mersenne number for failure messages, such as "2^89 - 1".
std::string mersenne_name(unsigned exponent) {
    return "2^" + std::to_string(exponent) + " - 1";
}

// ### Tests ###

/// Every Mersenne number that fits in 64 bits, against the Lucas-Lehmer test.
void test_every_mersenne_number() {
    std::vector<unsigned> prime_exponents_found;
    for (unsigned exponent = 2; exponent <= largest_exponent; ++exponent) {
        const std::uint64_t n = mersenne_number(exponent);
        const bool expected = is_mersenne_prime_by_reference(exponent);
        check_is_prime_everywhere(n, expected);
        if (expected) {
            prime_exponents_found.push_back(exponent);
        }
    }

    // The Lucas-Lehmer test must find exactly the published exponents.
    const std::vector<unsigned> published(std::begin(mersenne_prime_exponents), std::end(mersenne_prime_exponents));
    CHECK(prime_exponents_found == published);
}

/// The searches around each Mersenne prime.
void test_searches_at_mersenne_primes() {
    for (const unsigned exponent : mersenne_prime_exponents) {
        const std::uint64_t prime = mersenne_number(exponent);
        for (const Mode mode : {Mode::standard, Mode::strict}) {
            // The number after a Mersenne prime is a power of two, so the
            // prime is the previous prime of that power of two.
            CHECK_EQUAL_AT(prime, prime_capacitor::previous_prime(prime + 1, mode), OptionalNumber(prime));
            CHECK_EQUAL_AT(prime, prime_capacitor::next_prime(prime - 1, mode), OptionalNumber(prime));

            // The searches are strict, so they never return the prime itself.
            const OptionalNumber next = prime_capacitor::next_prime(prime, mode);
            CHECK_AT(prime, next.has_value() && *next > prime);
            if (next) {
                CHECK_AT(prime, test_support::is_prime_by_reference_test(*next));
                check_no_prime_between(prime, *next);
            }
            const OptionalNumber previous = prime_capacitor::previous_prime(prime, mode);
            if (prime == 3) {
                CHECK_EQUAL_AT(prime, previous, OptionalNumber(2));
            } else {
                CHECK_AT(prime, previous.has_value() && *previous < prime);
            }
            if (previous) {
                CHECK_AT(prime, test_support::is_prime_by_reference_test(*previous));
                check_no_prime_between(*previous, prime);
            }
        }
    }
}

/// Composite Mersenne numbers whose factorization is known.
void test_factored_mersenne_numbers() {
    for (const FactoredMersenne& factored : factored_mersenne_numbers()) {
        const std::uint64_t n = mersenne_number(factored.exponent);

        // The factors must multiply back to the number, which proves that it
        // is composite without relying on any primality test.
        std::uint64_t product = 1;
        for (const std::uint64_t factor : factored.prime_factors) {
            product *= factor;
            check_is_prime_everywhere(factor, true);
        }
        CHECK_EQUAL_AT(n, product, n);
        CHECK_AT(n, factored.prime_factors.size() >= 2);
        check_is_prime_everywhere(n, false);
    }
}

/// The nearest primes on both sides of each power of two up to 2^64. The
/// expected values are not typed in. Each result must pass the reference
/// test, and the reference test must find no prime that the search skipped.
void test_primes_next_to_powers_of_two() {
    for (unsigned exponent = first_power_of_two; exponent <= 64; ++exponent) {
        // 2^64 does not fit, so the last round searches down from 2^64 - 1,
        // which is not prime.
        const bool fits = exponent < 64;
        const std::uint64_t power = fits ? std::uint64_t{1} << exponent : UINT64_MAX;

        const OptionalNumber below = prime_capacitor::previous_prime(power);
        CHECK_AT(power, below.has_value());
        if (below) {
            CHECK_AT(power, *below < power);
            check_is_prime_everywhere(*below, true);
            CHECK_AT(*below, test_support::is_prime_by_reference_test(*below));
            check_no_prime_between(*below, power);
            CHECK_EQUAL_AT(power, prime_capacitor::previous_prime(power, Mode::strict), below);
        }

        const OptionalNumber above = prime_capacitor::next_prime(power);
        if (!fits) {
            // No prime above 2^64 - 1 fits in 64 bits.
            CHECK_EQUAL_AT(power, above, OptionalNumber());
            continue;
        }
        CHECK_AT(power, above.has_value());
        if (above) {
            CHECK_AT(power, *above > power);
            check_is_prime_everywhere(*above, true);
            CHECK_AT(*above, test_support::is_prime_by_reference_test(*above));
            check_no_prime_between(power, *above);
            CHECK_EQUAL_AT(power, prime_capacitor::next_prime(power, Mode::strict), above);
        }
    }
}

// ### Tests Above 64 Bits ###

/// The Lucas-Lehmer test on several words must find exactly the published
/// exponents up to 607, and agree with the 64-bit version where both apply.
void test_lucas_lehmer_on_words() {
    std::vector<unsigned> prime_exponents_found;
    for (unsigned exponent = 2; exponent <= largest_lucas_lehmer_exponent; ++exponent) {
        const bool prime = is_mersenne_prime_by_words(exponent);
        if (prime) {
            prime_exponents_found.push_back(exponent);
        }
        if (exponent <= largest_exponent) {
            CHECK_EQUAL_AT(exponent, prime, is_mersenne_prime_by_reference(exponent));
        }
    }
    const std::vector<unsigned> published(std::begin(all_mersenne_prime_exponents), std::end(all_mersenne_prime_exponents));
    CHECK(prime_exponents_found == published);
}

/// Mersenne numbers above 64 bits through the BigInteger interface, against
/// the Lucas-Lehmer test on several words.
void test_big_mersenne_numbers() {
    for (unsigned exponent = first_big_exponent; exponent <= last_big_exponent; ++exponent) {
        const std::string name = mersenne_name(exponent);
        const BigInteger n = BigInteger::power_of_two(exponent).minus(1);
        CHECK_AT(name, n.words() == mersenne_words(exponent));

        const bool expected = is_mersenne_prime_by_words(exponent);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime(n), expected);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime(n, Mode::strict), expected);
        CHECK_EQUAL_AT(name, prime_capacitor::is_prime_bounded_base(n), expected);

        const std::string text = n.to_decimal();
        bool c_result = !expected;
        CHECK_EQUAL_AT(name, pc_is_prime_decimal(text.c_str(), text.size(), PC_BIG_INTEGER_MAX_BITS, &c_result), PC_OK);
        CHECK_EQUAL_AT(name, c_result, expected);
    }

    for (const unsigned exponent : large_exponents) {
        const BigInteger n = BigInteger::power_of_two(exponent).minus(1);
        CHECK_EQUAL_AT(mersenne_name(exponent), prime_capacitor::is_prime(n), is_mersenne_prime_by_words(exponent));
    }
}

/// The primes next to 2^127 - 1. The expected values are not typed in. Every
/// number that a search skips must be composite and each result prime, by
/// the library's own test.
void test_searches_at_mersenne_127() {
    const BigInteger prime = BigInteger::power_of_two(127).minus(1);
    for (const Mode mode : {Mode::standard, Mode::strict}) {
        const BigInteger next = prime_capacitor::next_prime(prime, mode);
        CHECK_AT(next, next > prime);
        CHECK_EQUAL_AT(next, prime_capacitor::is_prime(next), true);
        for (BigInteger between = prime.plus(1); between < next; between = between.plus(1)) {
            CHECK_EQUAL_AT(between, prime_capacitor::is_prime(between), false);
        }

        const std::optional<BigInteger> previous = prime_capacitor::previous_prime(prime, mode);
        CHECK(previous.has_value());
        if (previous) {
            CHECK_AT(*previous, *previous < prime);
            CHECK_EQUAL_AT(*previous, prime_capacitor::is_prime(*previous), true);
            for (BigInteger between = previous->plus(1); between < prime; between = between.plus(1)) {
                CHECK_EQUAL_AT(between, prime_capacitor::is_prime(between), false);
            }
        }

        // The number after a Mersenne prime is a power of two.
        CHECK_EQUAL(prime_capacitor::previous_prime(BigInteger::power_of_two(127), mode), prime);
        CHECK_EQUAL(prime_capacitor::next_prime(prime.minus(1), mode), prime);
    }
}

/// 2^67 - 1, which Frank Nelson Cole factored by hand in 1903.
void test_cole_factorization() {
    const BigInteger n = BigInteger::power_of_two(67).minus(1);
    ReferenceWords product{1};
    for (const std::uint64_t factor : mersenne_67_factors) {
        product = test_support::multiply_words(product, {factor});
        check_is_prime_everywhere(factor, true);
        CHECK_AT(factor, test_support::is_prime_by_reference_test(factor));
    }
    // Multiplying the factors back proves that 2^67 - 1 is composite.
    CHECK(product == n.words());
    CHECK_EQUAL(test_support::reference_decimal_from_words(product), "147573952589676412927");
    CHECK_EQUAL(prime_capacitor::is_prime(n), false);
    CHECK_EQUAL(prime_capacitor::is_prime(n, Mode::strict), false);
    CHECK_EQUAL(prime_capacitor::is_prime_bounded_base(n), false);
}

void run_tests() {
    test_every_mersenne_number();
    test_searches_at_mersenne_primes();
    test_factored_mersenne_numbers();
    test_primes_next_to_powers_of_two();
    test_lucas_lehmer_on_words();
    test_big_mersenne_numbers();
    test_searches_at_mersenne_127();
    test_cole_factorization();
}

} // namespace

int main() {
    return test_support::run("test-mersenne", run_tests);
}
