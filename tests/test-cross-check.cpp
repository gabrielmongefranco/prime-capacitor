/*
This file is part of Prime Capacitor
test-cross-check.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-19
Summary: Compares the independent routes to each answer with one another: the
         fixed-base test, the bounded-base test, the prime table, and a slow
         reference test written for this purpose. Also checks that the two
         searches agree with the primality tests and with each other. The
         quick tier uses fewer inputs; --long checks every integer below
         2,000,000 and more pseudo-random values and searches.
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

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#  include "primality-tests.hpp"
#endif

namespace {

using prime_capacitor::Mode;
using test_support::RandomGenerator;
using test_support::TierValue;
using OptionalNumber = std::optional<std::uint64_t>;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

constexpr std::uint64_t random_seed = 0x43524F5353434845u;

// The limit of the large prime table. The long tier tests every integer below
// it by every route. The quick tier tests every integer below
// every_integer_quick_limit, which covers the limits of the small tables and
// of Bach's bound, and the integers within edge_window of the built-in table
// limit and of this limit.
constexpr std::uint64_t exhaustive_limit = 2000000;
constexpr std::uint64_t every_integer_quick_limit = 300000;
constexpr std::uint64_t edge_window = 50000;

// Pseudo-random inputs: values that use all 64 bits, values with exactly k
// bits for each k from 21 through 64, and every integer in a range that ends
// at 2^64 - 1. The three groups add up to 57,600 inputs in the quick tier and
// 326,800 in the long tier.
constexpr TierValue<int> full_width_value_count{20000, 110000};
constexpr unsigned smallest_bit_length = 21;
constexpr TierValue<int> values_per_bit_length{400, 2200};
constexpr TierValue<std::uint64_t> top_range_length{20000, 120000};
constexpr TierValue<std::uint64_t> minimum_value_count{50000, 200000};

// About one integer in 44 near 2^64 is prime, so the range at the top holds
// about 450 primes in the quick tier and 2,700 in the long tier. The test
// fails when it finds fewer than this many, because the bounded-base test is
// slowest and least exercised on large primes.
constexpr TierValue<std::uint64_t> required_primes_near_two_to_64{300, 2000};

// The number of pseudo-random starting points for the search checks, for each
// bit length from 1 through 64.
constexpr TierValue<int> searches_per_bit_length{16, 60};

const prime_capacitor::PrimeTable& large_table() {
    static const prime_capacitor::PrimeTable table(exhaustive_limit);
    return table;
}

// ### Every Integer Below The Exhaustive Limit ###

void check_small_integers() {
    const std::vector<bool> reference = test_support::sieve_below(exhaustive_limit);
    const prime_capacitor::PrimeTable& table = large_table();

    const auto check_integers = [&](std::uint64_t begin, std::uint64_t end) {
        for (std::uint64_t n = begin; n < end; ++n) {
            const bool expected = reference[static_cast<std::size_t>(n)];
            CHECK_EQUAL_AT(n, prime_capacitor::is_prime_fixed_base(n), expected);
            CHECK_EQUAL_AT(n, prime_capacitor::is_prime_bounded_base(n), expected);
            CHECK_EQUAL_AT(n, table.is_prime(n), expected);
            CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n), expected);
            CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::strict), expected);
        }
    };
    if (test_support::long_tier()) {
        check_integers(0, exhaustive_limit);
        return;
    }
    constexpr std::uint64_t table_limit = prime_capacitor::built_in_table_limit;
    static_assert(every_integer_quick_limit < table_limit - edge_window &&
                      table_limit + edge_window < exhaustive_limit - edge_window,
                  "the quick ranges must not overlap");
    check_integers(0, every_integer_quick_limit);
    check_integers(table_limit - edge_window, table_limit + edge_window);
    check_integers(exhaustive_limit - edge_window, exhaustive_limit);
}

// ### Pseudo-Random 64-Bit Integers ###

/// Checks one input by every primality route and returns true when it is prime.
bool check_one_value(std::uint64_t n) {
    const bool expected = test_support::is_prime_by_reference_test(n);
    const bool fixed_base = prime_capacitor::is_prime_fixed_base(n);
    const bool bounded_base = prime_capacitor::is_prime_bounded_base(n);
    CHECK_EQUAL_AT(n, fixed_base, bounded_base);
    CHECK_EQUAL_AT(n, fixed_base, expected);
    CHECK_EQUAL_AT(n, bounded_base, expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::strict), expected);
    CHECK_EQUAL_AT(n, large_table().is_prime(n), expected);
    return expected;
}

void check_random_values() {
    RandomGenerator random(random_seed);
    std::uint64_t value_count = 0;

    for (int i = 0; i < full_width_value_count.value(); ++i) {
        check_one_value(random.next());
        ++value_count;
    }

    // Half of the values of each size are made odd, because an even value is
    // rejected before any real work happens.
    for (unsigned bits = smallest_bit_length; bits <= 64; ++bits) {
        std::uint64_t primes_found = 0;
        for (int i = 0; i < values_per_bit_length.value(); ++i) {
            const std::uint64_t n = random.next_with_bits(bits) | static_cast<std::uint64_t>(i % 2);
            primes_found += check_one_value(n) ? 1u : 0u;
            ++value_count;
        }
        // About one odd number in every 0.35 * bits is prime, so a size with
        // no prime at all means that the inputs are not what they should be.
        CHECK_AT(bits, primes_found > 0);
    }

    // The loop counts down from 2^64 - 1 so that it cannot wrap.
    std::uint64_t primes_near_two_to_64 = 0;
    std::uint64_t n = UINT64_MAX;
    for (std::uint64_t i = 0; i < top_range_length.value(); ++i) {
        primes_near_two_to_64 += check_one_value(n) ? 1u : 0u;
        ++value_count;
        --n;
    }
    CHECK_AT(primes_near_two_to_64, primes_near_two_to_64 >= required_primes_near_two_to_64.value());
    CHECK_AT(value_count, value_count >= minimum_value_count.value());
}

// ### Searches ###

/// Checks next_prime from n against the primality tests and previous_prime.
void check_next_search(std::uint64_t n, bool use_slow_checks) {
    const OptionalNumber found = prime_capacitor::next_prime(n);
    CHECK_EQUAL_AT(n, large_table().next_prime(n), found);
    if (use_slow_checks) {
        CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n, Mode::strict), found);
    }
    if (n >= prime_capacitor::largest_64_bit_prime) {
        CHECK_EQUAL_AT(n, found, std::nullopt);
        return;
    }
    CHECK_AT(n, found.has_value());
    if (!found) {
        return;
    }

    const std::uint64_t prime = *found;
    CHECK_AT(n, prime > n);
    CHECK_AT(n, prime - n <= prime_capacitor::maximum_prime_gap);
    CHECK_AT(n, prime_capacitor::is_prime(prime));
    CHECK_AT(n, test_support::is_prime_by_reference_test(prime));

    // No integer that the search skipped is prime.
    for (std::uint64_t skipped = n + 1; skipped < prime; ++skipped) {
        CHECK_AT(skipped, !prime_capacitor::is_prime(skipped));
        if (use_slow_checks) {
            CHECK_AT(skipped, !test_support::is_prime_by_reference_test(skipped));
        }
    }

    // Searching back from the prime gives the largest prime that is at most n.
    const OptionalNumber back = prime_capacitor::previous_prime(prime);
    if (n < 2) {
        CHECK_EQUAL_AT(n, back, std::nullopt);
    } else {
        CHECK_AT(n, back.has_value());
        if (back) {
            CHECK_AT(n, *back <= n);
            CHECK_AT(n, prime_capacitor::is_prime(*back));
            CHECK_EQUAL_AT(n, *back == n, prime_capacitor::is_prime(n));
        }
    }
}

/// Checks previous_prime from n against the primality tests and next_prime.
void check_previous_search(std::uint64_t n, bool use_slow_checks) {
    const OptionalNumber found = prime_capacitor::previous_prime(n);
    CHECK_EQUAL_AT(n, large_table().previous_prime(n), found);
    if (use_slow_checks) {
        CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n, Mode::strict), found);
    }
    if (n <= 2) {
        CHECK_EQUAL_AT(n, found, std::nullopt);
        return;
    }
    CHECK_AT(n, found.has_value());
    if (!found) {
        return;
    }

    const std::uint64_t prime = *found;
    CHECK_AT(n, prime < n);
    CHECK_AT(n, n - prime <= prime_capacitor::maximum_prime_gap);
    CHECK_AT(n, prime_capacitor::is_prime(prime));
    CHECK_AT(n, test_support::is_prime_by_reference_test(prime));

    // No integer that the search skipped is prime.
    for (std::uint64_t skipped = prime + 1; skipped < n; ++skipped) {
        CHECK_AT(skipped, !prime_capacitor::is_prime(skipped));
        if (use_slow_checks) {
            CHECK_AT(skipped, !test_support::is_prime_by_reference_test(skipped));
        }
    }

    // Searching forward from the prime gives the smallest prime that is at least n.
    const OptionalNumber forward = prime_capacitor::next_prime(prime);
    if (n > prime_capacitor::largest_64_bit_prime) {
        CHECK_EQUAL_AT(n, forward, std::nullopt);
    } else {
        CHECK_AT(n, forward.has_value());
        if (forward) {
            CHECK_AT(n, *forward >= n);
            CHECK_AT(n, prime_capacitor::is_prime(*forward));
            CHECK_EQUAL_AT(n, *forward == n, prime_capacitor::is_prime(n));
        }
    }
}

void check_searches() {
    RandomGenerator random(random_seed + 1);

    for (unsigned bits = 1; bits <= 64; ++bits) {
        for (int i = 0; i < searches_per_bit_length.value(); ++i) {
            // The slow checks run for one starting point in four.
            const bool use_slow_checks = i % 4 == 0;
            const std::uint64_t n = random.next_with_bits(bits);
            check_next_search(n, use_slow_checks);
            check_previous_search(n, use_slow_checks);
        }
    }
    for (std::uint64_t n = 0; n < 300; ++n) {
        check_next_search(n, true);
        check_previous_search(n, true);
    }
    // Starting points on both sides of the table limits, so that searches
    // leave and enter each table.
    const std::uint64_t limits[] = {prime_capacitor::built_in_table_limit, large_table().limit()};
    for (const std::uint64_t limit : limits) {
        for (std::uint64_t n = limit - 150; n < limit + 150; ++n) {
            check_next_search(n, true);
            check_previous_search(n, true);
        }
    }
    for (std::uint64_t offset = 0; offset < 200; ++offset) {
        check_next_search(UINT64_MAX - offset, true);
        check_previous_search(UINT64_MAX - offset, true);
    }
}

// ### Internal Functions ###

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

namespace detail = prime_capacitor::detail;

void check_bounded_base_limits() {
    // The values that the documentation of the bounded-base test states.
    CHECK_EQUAL(detail::bounded_base_limit(UINT64_MAX), 1967u);
    CHECK_EQUAL(detail::bounded_base_limit(prime_capacitor::largest_64_bit_prime), 1967u);
    CHECK_EQUAL(detail::bounded_base_count(prime_capacitor::largest_64_bit_prime), std::size_t{297});
    // Below 3,000 the test uses Bach's bound: 2 * ln(2)^2 * 12^2 = 138 for 2,999, a 12-bit number.
    CHECK_EQUAL(detail::bounded_base_limit(2999), 138u);
    CHECK_EQUAL(detail::bounded_base_limit(3001), 69u);

    // Small primes use every prime below themselves: 2 for n = 3, and 2 and 3 for n = 5.
    CHECK_EQUAL(detail::bounded_base_count(3), std::size_t{1});
    CHECK_EQUAL(detail::bounded_base_count(5), std::size_t{2});
    CHECK_EQUAL(detail::bounded_base_count(7), std::size_t{3});

    RandomGenerator random(random_seed + 2);
    for (unsigned bits = 2; bits <= 64; ++bits) {
        for (int i = 0; i < 20; ++i) {
            const std::uint64_t n = random.next_with_bits(bits) | 1u;
            const std::uint32_t limit = detail::bounded_base_limit(n);

            // From 3,000 up the theorem of Lamzouri, Li, and Soundararajan
            // needs every prime base up to ln(n)^2; below that Bach's theorem
            // needs every prime base below 2 * ln(n)^2. The limit must not be
            // below that value rounded down.
            const long double factor = n >= 3000 ? 1.0L : 2.0L;
            const long double logarithm = std::log(static_cast<long double>(n));
            const long double needed = std::floor(factor * logarithm * logarithm);
            CHECK_AT(n, static_cast<long double>(limit) >= needed);

            // The limit depends on the bit length alone and stays close to the
            // bound: it is below factor * ln(2 * n)^2 + 1.
            const long double logarithm_of_double = std::log(2.0L * static_cast<long double>(n));
            CHECK_AT(n, static_cast<long double>(limit) < factor * logarithm_of_double * logarithm_of_double + 1.0L);

            std::size_t expected_count = 0;
            for (std::uint64_t base = 2; base <= limit && base < n; ++base) {
                expected_count += test_support::is_prime_by_trial_division(base) ? 1u : 0u;
            }
            CHECK_EQUAL_AT(n, detail::bounded_base_count(n), expected_count);
        }
    }
}

void check_find_first_prime() {
    // Odd candidates of at least 4,096, which is what the function accepts.
    // The composite ones include strong pseudoprimes, which pass some
    // Miller-Rabin bases, and moduli on both sides of 2^63.
    const std::uint64_t primes[] = {4099u, 1000003u, 4294967311u, 9223372036854775783u, 9223372036854775837u, 18446744073709551557u};
    const std::uint64_t composites[] = {4097u,                1000001u,              4294967297u,
                                        3215031751u,          4759123141u,           3825123056546413051u,
                                        9223372036854775807u, 18446744073709551555u, 18446744073709551615u};
    constexpr std::size_t prime_total = sizeof(primes) / sizeof(primes[0]);
    constexpr std::size_t composite_total = sizeof(composites) / sizeof(composites[0]);
    for (const std::uint64_t prime : primes) {
        CHECK_AT(prime, test_support::is_prime_by_reference_test(prime));
    }
    for (const std::uint64_t composite : composites) {
        CHECK_AT(composite, !test_support::is_prime_by_reference_test(composite));
    }

    const Mode modes[] = {Mode::standard, Mode::strict};
    for (const Mode mode : modes) {
        // An empty batch has no prime, with or without an array behind it.
        CHECK_EQUAL(detail::find_first_prime(nullptr, 0, mode), std::size_t{0});
        CHECK_EQUAL(detail::find_first_prime(primes, 0, mode), std::size_t{0});

        // For every batch size and every choice of which places hold a prime,
        // the answer is the first place that does. The rotation changes which
        // primes and composites are used, so that small and large candidates
        // share a batch.
        for (std::size_t count = 0; count <= detail::search_batch_size; ++count) {
            for (unsigned pattern = 0; pattern < (1u << count); ++pattern) {
                for (std::size_t rotation = 0; rotation < prime_total * composite_total; ++rotation) {
                    std::uint64_t batch[detail::search_batch_size];
                    std::size_t expected = count;
                    for (std::size_t place = 0; place < detail::search_batch_size; ++place) {
                        // The places past the batch hold primes, which the
                        // function must ignore.
                        const bool place_is_prime = place >= count || ((pattern >> place) & 1u) != 0;
                        batch[place] = place_is_prime ? primes[(rotation + place) % prime_total]
                                                      : composites[(rotation / prime_total + place * 2) % composite_total];
                        if (place_is_prime && place < expected) {
                            expected = place;
                        }
                    }
                    if (detail::find_first_prime(batch, count, mode) != expected) {
                        test_support::report_failure(
                            __FILE__, __LINE__, "",
                            "find_first_prime gave " + std::to_string(detail::find_first_prime(batch, count, mode)) +
                                ", but the expected value is " + std::to_string(expected) + ", for the first " +
                                std::to_string(count) + " of the candidates " + std::to_string(batch[0]) + ", " +
                                std::to_string(batch[1]) + ", " + std::to_string(batch[2]) + ", and " +
                                std::to_string(batch[3]) + ".");
                    }
                    ++test_support::counters().checks;
                }
            }
        }
    }
}

#endif // PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

// ### Numbers With Many Twos In n - 1 ###

/// Most of the squarings of the bounded-base test move into the shared power
/// when n - 1 has many twos, and the few left run per base, with a repeat for
/// the rare value that cannot be judged. The answers must match the proofs of
/// strict mode, which share none of that machinery. A prime of this shape
/// also drives the repeat: about one base in 256 needs it.
void check_many_twos_in_n_minus_one() {
    using prime_capacitor::BigInteger;
    const test_support::TierValue<std::size_t> largest_twos{96, 160};
    test_support::RandomGenerator random(0x7A1C0FFEEu);
    std::size_t primes_seen = 0;
    std::size_t composites_seen = 0;

    for (std::size_t twos = 1; twos <= largest_twos.value(); twos += 7) {
        // k is too large for the Proth test, so the bounded-base test decides.
        const std::size_t k_bits = 96;
        BigInteger k = BigInteger::power_of_two(k_bits - 1).plus(1);
        for (std::size_t bit = 0; bit + 32 < k_bits; bit += 32) {
            k = k.plus(BigInteger::power_of_two(bit).times(BigInteger(random.next() & 0xFFFFFFFFu)));
        }
        for (int step = 0; step < 60; ++step, k = k.plus(2)) {
            const BigInteger n = k.times(BigInteger::power_of_two(twos)).plus(1);
            const std::string label = std::to_string(twos) + " twos, step " + std::to_string(step);
            const bool standard = prime_capacitor::is_prime(n);
            CHECK_EQUAL_AT(label, standard, prime_capacitor::is_prime(n, prime_capacitor::Mode::strict));
            // Every thread count must give the same answer.
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, prime_capacitor::Mode::standard, 4), standard);
            if (standard) {
                ++primes_seen;
                break;
            }
            ++composites_seen;
        }
    }
    CHECK(primes_seen > 0);
    CHECK(composites_seen > 0);
}

void run_tests() {
    check_small_integers();
    check_random_values();
    check_searches();
    check_many_twos_in_n_minus_one();
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    check_bounded_base_limits();
    check_find_first_prime();
#endif
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-cross-check", argument_count, arguments, run_tests);
}
