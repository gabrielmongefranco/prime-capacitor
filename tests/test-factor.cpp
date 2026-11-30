/*
This file is part of Prime Capacitor
test-factor.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Tests of 64-bit factoring: factor, factor_range, and prime_power,
         against a smallest-factor sieve written for the tests, published
         factorizations, and products built in the tests.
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
#include <stdexcept>
#include <string>
#include <vector>

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
#  include <thread>
#endif

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#  include "factor.hpp"
#endif

namespace {

using prime_capacitor::factor;
using prime_capacitor::factor_range;
using prime_capacitor::prime_power;
using prime_capacitor::PrimeFactor;
using test_support::TierValue;
using Factors = std::vector<PrimeFactor>;

// ### Test Sizes ###

/// Every n up to this limit is compared with the reference sieve.
const TierValue<std::uint32_t> sieve_check_limit{1000000, 10000000};

/// The numbers in each range that factor_range is compared on.
const TierValue<std::uint64_t> range_check_length{3000, 200000};

/// Random 64-bit numbers whose factors are checked by multiplication.
const TierValue<unsigned> random_number_count{20000, 1000000};

/// Products of two random primes near 2^32, the slowest case for Pollard's
/// rho method at about half a millisecond each.
const TierValue<unsigned> hard_product_count{20, 400};

// ### Reference Arithmetic ###

/// Text for a factorization in a failure message, such as "2^3 * 5".
std::string factors_text(const Factors& factors) {
    if (factors.empty()) {
        return "the empty product";
    }
    std::string text;
    for (const PrimeFactor& found : factors) {
        if (!text.empty()) {
            text += " * ";
        }
        text += std::to_string(found.prime);
        if (found.exponent != 1) {
            text += "^" + std::to_string(found.exponent);
        }
    }
    return text;
}

/// Checks that two factorizations are the same and names both if not.
void check_same_factors(std::uint64_t n, const Factors& actual, const Factors& expected, const char* where) {
    CHECK_AT(std::string(where) + " at " + std::to_string(n) + ": got " + factors_text(actual) + ", expected " +
                 factors_text(expected),
             actual == expected);
}

/// The smallest prime factor of every n up to limit, by the sieve of
/// Eratosthenes. Entry 0 and entry 1 are 0.
std::vector<std::uint32_t> smallest_factor_sieve(std::uint32_t limit) {
    std::vector<std::uint32_t> smallest(std::size_t{limit} + 1, 0);
    for (std::uint32_t n = 2; n <= limit; ++n) {
        if (smallest[n] != 0) {
            continue;
        }
        for (std::uint64_t multiple = n; multiple <= limit; multiple += n) {
            if (smallest[static_cast<std::size_t>(multiple)] == 0) {
                smallest[static_cast<std::size_t>(multiple)] = n;
            }
        }
    }
    return smallest;
}

/// The factorization of n from the smallest-factor sieve.
Factors factors_from_sieve(std::uint32_t n, const std::vector<std::uint32_t>& smallest) {
    Factors factors;
    while (n > 1) {
        const std::uint32_t prime = smallest[n];
        unsigned exponent = 0;
        while (n % prime == 0) {
            n /= prime;
            ++exponent;
        }
        factors.push_back(PrimeFactor{prime, exponent});
    }
    return factors;
}

/// True when the primes ascend, every prime passes is_prime, every exponent
/// is at least 1, and the powers multiply to exactly n, with no overflow.
bool is_valid_factorization(std::uint64_t n, const Factors& factors) {
    std::uint64_t product = 1;
    std::uint64_t previous = 1;
    for (const PrimeFactor& found : factors) {
        if (found.prime <= previous || found.exponent == 0 || !prime_capacitor::is_prime(found.prime)) {
            return false;
        }
        previous = found.prime;
        for (unsigned step = 0; step < found.exponent; ++step) {
            if (product > UINT64_MAX / found.prime) {
                return false;
            }
            product *= found.prime;
        }
    }
    return product == n;
}

/// Runs an operation and names the exception it throws, or "no exception".
/// Every message of the library must be a sentence ending with a period.
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    std::string kind;
    std::string message;
    try {
        operation();
        return "no exception";
    } catch (const std::invalid_argument& error) {
        kind = "std::invalid_argument";
        message = error.what();
    } catch (const std::exception& error) {
        kind = std::string("another exception: ") + error.what();
        message = error.what();
    }
    CHECK_AT(kind, !message.empty() && message.back() == '.');
    return kind;
}

// ### Published Factorizations ###

/// A number and its factorization as published or built by hand.
struct KnownFactorization {
    std::uint64_t n;
    Factors factors;
};

/// The checked values are products, so each can be confirmed by multiplying.
const std::vector<KnownFactorization>& known_factorizations() {
    static const std::vector<KnownFactorization> values = {
        {1, {}},
        {2, {{2, 1}}},
        {360, {{2, 3}, {3, 2}, {5, 1}}},
        // 2^64 - 1 = 3 * 5 * 17 * 257 * 641 * 65537 * 6700417.
        {UINT64_MAX, {{3, 1}, {5, 1}, {17, 1}, {257, 1}, {641, 1}, {65537, 1}, {6700417, 1}}},
        // The largest 64-bit prime, 2^64 - 59.
        {prime_capacitor::largest_64_bit_prime, {{prime_capacitor::largest_64_bit_prime, 1}}},
        {std::uint64_t{1} << 63, {{2, 63}}},
        // The square and a product of the two largest primes below 2^32.
        {std::uint64_t{4294967291} * 4294967291u, {{4294967291u, 2}}},
        {std::uint64_t{4294967279} * 4294967291u, {{4294967279u, 1}, {4294967291u, 1}}},
        // The product of the first 15 primes, the most distinct primes below 2^64.
        {614889782588491410u,
         {{2, 1}, {3, 1}, {5, 1}, {7, 1}, {11, 1}, {13, 1}, {17, 1}, {19, 1}, {23, 1}, {29, 1}, {31, 1}, {37, 1},
          {41, 1}, {43, 1}, {47, 1}}},
        // Fermat number F5 = 2^32 + 1, which Euler factored.
        {4294967297u, {{641, 1}, {6700417, 1}}},
        // Mersenne numbers with a prime exponent that are not prime.
        {(std::uint64_t{1} << 59) - 1, {{179951, 1}, {3203431780337u, 1}}},
        {(std::uint64_t{1} << 62) - 1, {{3, 1}, {715827883, 1}, {2147483647, 1}}},
        // Carmichael numbers and strong pseudoprimes to several bases.
        {561, {{3, 1}, {11, 1}, {17, 1}}},
        {3215031751u, {{151, 1}, {751, 1}, {28351, 1}}},
        {3825123056546413051u, {{149491, 1}, {747451, 1}, {34233211, 1}}},
        // A cube near 2^63, and a fourth power just below 2^64.
        {std::uint64_t{2097143} * 2097143u * 2097143u, {{2097143, 3}}},
        {std::uint64_t{65521} * 65521u * 65521u * 65521u, {{65521, 4}}},
    };
    return values;
}

void check_known_factorizations() {
    for (const KnownFactorization& known : known_factorizations()) {
        CHECK_AT(known.n, is_valid_factorization(known.n, known.factors));
        check_same_factors(known.n, factor(known.n), known.factors, "factor");
    }
}

// ### Every Small Number ###

void check_against_sieve(const std::vector<std::uint32_t>& smallest) {
    const std::uint32_t limit = sieve_check_limit.value();
    for (std::uint32_t n = 1; n <= limit; ++n) {
        const Factors expected = factors_from_sieve(n, smallest);
        const Factors actual = factor(n);
        if (actual != expected) {
            check_same_factors(n, actual, expected, "factor");
        }
    }

    // The same numbers through factor_range in one call.
    std::uint32_t next_expected = 1;
    factor_range(1, limit, [&](std::uint64_t n, const Factors& actual) {
        CHECK_EQUAL_AT(n, n, std::uint64_t{next_expected});
        const Factors expected = factors_from_sieve(static_cast<std::uint32_t>(n), smallest);
        if (actual != expected) {
            check_same_factors(n, actual, expected, "factor_range");
        }
        ++next_expected;
        return true;
    });
    CHECK_EQUAL(next_expected, limit + 1);
}

// ### Ranges ###

/// Compares factor_range with factor on every number from first to last.
void check_range_against_factor(std::uint64_t first, std::uint64_t last) {
    std::uint64_t expected_next = first;
    std::uint64_t visited = 0;
    factor_range(first, last, [&](std::uint64_t n, const Factors& actual) {
        if (n != expected_next) {
            CHECK_EQUAL_AT(first, n, expected_next);
        }
        const Factors expected = factor(n);
        if (actual != expected) {
            check_same_factors(n, actual, expected, "factor_range");
        }
        ++visited;
        ++expected_next;
        return true;
    });
    CHECK_EQUAL_AT(first, visited, last - first + 1);
}

void check_ranges() {
    const std::uint64_t length = range_check_length.value();
    const std::uint64_t table_limit = prime_capacitor::built_in_table_limit;
    const std::uint64_t ten_to_12 = 1000000000000u;
    const std::uint64_t two_to_63 = std::uint64_t{1} << 63;

    // Across the built-in table limit, near 10^12 where the sieve finishes
    // every number, and near 2^63 and 2^64 where Pollard's rho method
    // finishes what the sieve leaves.
    check_range_against_factor(table_limit - length / 2, table_limit + length / 2);
    check_range_against_factor(ten_to_12 - length / 2, ten_to_12 + length / 2);
    check_range_against_factor(two_to_63 - 100, two_to_63 + 100);
    check_range_against_factor(UINT64_MAX - 200, UINT64_MAX);
    // Ranges of one number, and a range longer than one block of the sieve.
    check_range_against_factor(1, 1);
    check_range_against_factor(UINT64_MAX, UINT64_MAX);
    check_range_against_factor(ten_to_12, ten_to_12 + 70000);

    // Stopping early: the visitor sees exactly three numbers.
    std::uint64_t seen = 0;
    factor_range(100, 200, [&](std::uint64_t, const Factors&) { return ++seen < 3; });
    CHECK_EQUAL(seen, std::uint64_t{3});

    // An exception from the visitor reaches the caller unchanged.
    bool caught = false;
    try {
        factor_range(1, 10, [](std::uint64_t n, const Factors&) -> bool {
            if (n == 5) {
                throw std::runtime_error("stop");
            }
            return true;
        });
    } catch (const std::runtime_error&) {
        caught = true;
    }
    CHECK(caught);
}

// ### Random And Hard Inputs ###

void check_random_numbers() {
    test_support::RandomGenerator random(20261130);
    const unsigned count = random_number_count.value();
    for (unsigned index = 0; index < count; ++index) {
        // Draw sizes evenly from 1 to 64 bits, so that small inputs appear too.
        const unsigned bits = 1 + static_cast<unsigned>(random.next_below(64));
        const std::uint64_t n = random.next_with_bits(bits);
        CHECK_AT(n, is_valid_factorization(n, factor(n)));
    }
}

void check_hard_products() {
    test_support::RandomGenerator random(4294967291u);
    const unsigned count = hard_product_count.value();
    for (unsigned index = 0; index < count; ++index) {
        // previous_prime keeps each prime below 2^32, so the product fits.
        const std::uint64_t p = *prime_capacitor::previous_prime(random.next_with_bits(32));
        const std::uint64_t q = *prime_capacitor::previous_prime(random.next_with_bits(32));
        const Factors expected = p == q ? Factors{{p, 2}}
                                        : (p < q ? Factors{{p, 1}, {q, 1}} : Factors{{q, 1}, {p, 1}});
        check_same_factors(p * q, factor(p * q), expected, "factor");
    }
    // Three primes near 2^21, so that each split leaves a product to split again.
    const std::uint64_t a = *prime_capacitor::next_prime(std::uint64_t{1} << 21);
    const std::uint64_t b = *prime_capacitor::next_prime(a);
    const std::uint64_t c = *prime_capacitor::next_prime(b);
    check_same_factors(a * b * c, factor(a * b * c), Factors{{a, 1}, {b, 1}, {c, 1}}, "factor");
    check_same_factors(a * a * b, factor(a * a * b), Factors{{a, 2}, {b, 1}}, "factor");
}

// ### Prime Powers ###

void check_prime_powers() {
    const std::uint64_t primes[] = {2, 3, 5, 1031, 65521, 2097143, 4294967291u, prime_capacitor::largest_64_bit_prime};
    for (const std::uint64_t prime : primes) {
        CHECK_AT(prime, !prime_power(prime).has_value());
        std::uint64_t power = prime;
        for (unsigned exponent = 2; power <= UINT64_MAX / prime; ++exponent) {
            power *= prime;
            const std::optional<PrimeFactor> found = prime_power(power);
            CHECK_AT(power, found.has_value() && found->prime == prime && found->exponent == exponent);
            check_same_factors(power, factor(power), Factors{{prime, exponent}}, "factor");
            // Multiplying by another prime makes it no longer a prime power.
            const std::uint64_t other = prime == 3 ? 5 : 3;
            if (power <= UINT64_MAX / other) {
                CHECK_AT(power * other, !prime_power(power * other).has_value());
            }
        }
    }
    for (const std::uint64_t n : {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{6}, std::uint64_t{36},
                                  std::uint64_t{100}, UINT64_MAX}) {
        CHECK_AT(n, !prime_power(n).has_value());
    }
    // Every prime power below 10^6 against a scan of the sieve.
    const std::vector<std::uint32_t> smallest = smallest_factor_sieve(1000000);
    for (std::uint32_t n = 2; n <= 1000000; ++n) {
        const Factors factors = factors_from_sieve(n, smallest);
        const bool expected = factors.size() == 1 && factors[0].exponent >= 2;
        CHECK_EQUAL_AT(n, prime_power(n).has_value(), expected);
    }
}

// ### Errors ###

void check_errors() {
    CHECK_EQUAL(exception_thrown_by([] { factor(0); }), std::string("std::invalid_argument"));
    const auto keep_going = [](std::uint64_t, const Factors&) { return true; };
    CHECK_EQUAL(exception_thrown_by([&] { factor_range(0, 10, keep_going); }), std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([&] { factor_range(11, 10, keep_going); }), std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { factor_range(1, 10, prime_capacitor::FactorVisitor()); }),
                std::string("std::invalid_argument"));
}

// ### Several Threads ###

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED

/// Runs factoring, ranges, and the helpers on four threads at once, starting
/// before any of them has run on this thread, and compares every answer with
/// the same work done on one thread. ThreadSanitizer builds check the same
/// calls for data races.
void check_several_threads() {
    constexpr unsigned thread_count = 4;
    constexpr std::uint64_t numbers_per_thread = 2000;
    const std::uint64_t start = (std::uint64_t{1} << 61) + 12345;
    std::vector<std::vector<Factors>> results(thread_count);
    std::vector<std::uint64_t> bounds(thread_count);
    std::vector<std::thread> threads;
    for (unsigned index = 0; index < thread_count; ++index) {
        threads.emplace_back([&, index] {
            const std::uint64_t first = start + index * numbers_per_thread;
            factor_range(first, first + numbers_per_thread - 1, [&](std::uint64_t n, const Factors& found) {
                results[index].push_back(found);
                results[index].push_back(factor(n));
                return true;
            });
            bounds[index] = prime_capacitor::prime_count_bounds(first).upper +
                            prime_capacitor::primitive_root(*prime_capacitor::next_prime(first));
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    for (unsigned index = 0; index < thread_count; ++index) {
        const std::uint64_t first = start + index * numbers_per_thread;
        CHECK_EQUAL_AT(first, results[index].size(), std::size_t{2 * numbers_per_thread});
        for (std::uint64_t offset = 0; offset < numbers_per_thread && 2 * offset + 1 < results[index].size();
             ++offset) {
            const Factors expected = factor(first + offset);
            check_same_factors(first + offset, results[index][2 * offset], expected, "factor_range on a thread");
            check_same_factors(first + offset, results[index][2 * offset + 1], expected, "factor on a thread");
        }
        CHECK_EQUAL_AT(first, bounds[index],
                       prime_capacitor::prime_count_bounds(first).upper +
                           prime_capacitor::primitive_root(*prime_capacitor::next_prime(first)));
    }
}

#endif

// ### Internal Parts ###

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

/// The fallback by trial division must give the same answers when Pollard's
/// rho method is turned off.
void check_fallback() {
    namespace detail = prime_capacitor::detail;
    const std::uint64_t p = *prime_capacitor::next_prime(std::uint64_t{1} << 22);
    const std::uint64_t q = *prime_capacitor::next_prime(std::uint64_t{1} << 40);
    CHECK_EQUAL(detail::smallest_factor_by_trial_division(p * q), p);
    CHECK_EQUAL(detail::smallest_factor_by_trial_division(q), q);
    CHECK(detail::find_factor_with_rho(p * q).has_value());

    const bool previous = detail::disable_rho_for_tests(true);
    CHECK(!detail::find_factor_with_rho(p * q).has_value());
    check_same_factors(p * q, factor(p * q), Factors{{p, 1}, {q, 1}}, "factor without rho");
    test_support::RandomGenerator random(7);
    for (int index = 0; index < 200; ++index) {
        const std::uint64_t n = random.next_with_bits(40);
        CHECK_AT(n, is_valid_factorization(n, factor(n)));
    }
    detail::disable_rho_for_tests(previous);
}

#endif

void run_tests() {
#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
    // First, so that the threads are the first callers of the library's
    // one-time setup, such as the built-in prime table.
    check_several_threads();
#endif
    const std::vector<std::uint32_t> smallest = smallest_factor_sieve(sieve_check_limit.value());
    check_known_factorizations();
    check_against_sieve(smallest);
    check_ranges();
    check_random_numbers();
    check_hard_products();
    check_prime_powers();
    check_errors();
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    check_fallback();
#endif
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-factor", argument_count, arguments, run_tests);
}
