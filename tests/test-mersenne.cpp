/*
This file is part of Prime Capacitor
test-mersenne.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Tests the library on Mersenne numbers, which have the form 2^p - 1, and
         on the primes next to each power of two, for every size that fits in
         64 bits.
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
#include <vector>

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::Mode;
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

void run_tests() {
    test_every_mersenne_number();
    test_searches_at_mersenne_primes();
    test_factored_mersenne_numbers();
    test_primes_next_to_powers_of_two();
}

} // namespace

int main() {
    return test_support::run("test-mersenne", run_tests);
}
