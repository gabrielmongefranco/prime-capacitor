/*
This file is part of Prime Capacitor
test-prime-count.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Tests the prime counts and the n-th prime: published values of
         pi(10^k) and of the 10^k-th prime, counts against a simple sieve and
         against a prime table, range counts against is_prime near 2^32,
         2^53, 2^63, and 2^64, positions next to the end of the built-in
         table, and the errors for inputs that are out of range.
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
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::count_primes;
using prime_capacitor::count_primes_between;
using prime_capacitor::nth_prime;
using NumberRange = std::pair<std::uint64_t, std::uint64_t>;

// ### Known Values ###

constexpr std::uint64_t two_to_32 = std::uint64_t{1} << 32;
constexpr std::uint64_t two_to_53 = std::uint64_t{1} << 53;
constexpr std::uint64_t two_to_63 = std::uint64_t{1} << 63;
constexpr std::uint64_t largest_value = UINT64_MAX;

/// An input and the published answer for it.
struct PublishedValue {
    std::uint64_t input;
    std::uint64_t answer;
};

// pi(10^k), the number of primes up to 10^k, for k = 0 to 13 (OEIS A006880).
// pi(10^14) takes about 20 seconds, so the verification tool checks it instead.
constexpr PublishedValue published_prime_counts[] = {
    {1u, 0u},
    {10u, 4u},
    {100u, 25u},
    {1000u, 168u},
    {10000u, 1229u},
    {100000u, 9592u},
    {1000000u, 78498u},
    {10000000u, 664579u},
    {100000000u, 5761455u},
    {1000000000u, 50847534u},
    {10000000000u, 455052511u},
    {100000000000u, 4118054813u},
    {1000000000000u, 37607912018u},
    {10000000000000u, 346065536839u},
    {two_to_32, 203280221u},
};

// The 10^k-th prime for k = 0 to 11 (OEIS A006988).
constexpr PublishedValue published_nth_primes[] = {
    {1u, 2u},
    {10u, 29u},
    {100u, 541u},
    {1000u, 7919u},
    {10000u, 104729u},
    {100000u, 1299709u},
    {1000000u, 15485863u},
    {10000000u, 179424673u},
    {100000000u, 2038074743u},
    {1000000000u, 22801763489u},
    {10000000000u, 252097800623u},
    {100000000000u, 2760727302517u},
};

// The built-in table covers the integers below 1,048,590. It holds 82,027
// primes, the largest of which is 1,048,589; the next prime is 1,048,601.
// (82,025 is the number of primes below 2^20 = 1,048,576.)
constexpr std::uint64_t table_limit = prime_capacitor::built_in_table_limit;
constexpr std::uint64_t primes_in_built_in_table = 82027;
constexpr std::uint64_t largest_prime_in_table = 1048589;
constexpr std::uint64_t first_prime_above_table = 1048601;

constexpr std::uint64_t largest_prime = 18446744073709551557u;

// ### Test Configuration ###

// The simple sieve in this test covers every integer up to this value.
constexpr std::uint64_t reference_limit = 3000000;

// Every x up to this value is compared with the sieve. Each call costs time in
// proportion to x, about 30 to 90 microseconds near the table limit, so the
// rest of the sieve's range is covered by windows and pseudo-random samples.
constexpr std::uint64_t every_small_x_limit = 20000;
constexpr std::uint64_t table_window = 2000;
constexpr std::size_t random_small_x_count = 4000;

// count_primes is compared with a PrimeTable of this limit at this many
// pseudo-random inputs. One in four is spread evenly below the limit. The
// others have a pseudo-random number of bits from 1 to 30, so that inputs of
// every size are covered, and the test stays fast: a count near 10^9 takes
// about 3 milliseconds.
constexpr std::uint64_t random_count_bound = 1000000000;
constexpr std::size_t random_count_samples = 2000;
constexpr unsigned random_count_largest_bit_length = 30;

// count_primes_between is compared with the sieve on ranges around the table
// limit and on pseudo-random ranges below reference_limit.
constexpr std::uint64_t range_window = 15;
constexpr std::size_t random_range_count = 1000;

// The number of integers on each side of 2^32, 2^53, and 2^63 that are counted
// one by one with is_prime, and the number counted at the top of the 64-bit
// range. A range near 2^63 or 2^64 first collects the primes up to its square
// root, which takes several seconds, so each of those regions gets one call.
constexpr std::uint64_t half_width_near_powers = 100000;
constexpr std::uint64_t width_at_top = 200000;

// nth_prime is checked at this many pseudo-random positions up to this bound.
constexpr std::uint64_t random_position_bound = 50000000;
constexpr std::size_t random_position_count = 50;

// The positions next to the end of the built-in table that are compared with
// the sieve, on each side.
constexpr std::uint64_t position_window = 100;

constexpr std::uint64_t random_seed = 0x5EED00C0FFEE2026u;

// ### Helpers ###

/// pi(x) for every x up to reference_limit, from test_support::sieve_below.
/// Each entry fits in 32 bits, since pi(3,000,000) is 216,816.
std::vector<std::uint32_t> reference_prime_counts(const std::vector<bool>& is_prime) {
    std::vector<std::uint32_t> counts(is_prime.size());
    std::uint32_t running = 0;
    for (std::size_t n = 0; n < is_prime.size(); ++n) {
        running += is_prime[n] ? 1u : 0u;
        counts[n] = running;
    }
    return counts;
}

/// The number of primes from low to high, both included, by the sieve's counts.
std::uint64_t reference_count_between(const std::vector<std::uint32_t>& counts, std::uint64_t low, std::uint64_t high) {
    const std::uint64_t below_low = low == 0 ? 0 : counts[static_cast<std::size_t>(low - 1)];
    return counts[static_cast<std::size_t>(high)] - below_low;
}

/// The number of primes from low to high, both included, found by calling
/// is_prime on every integer. The loop stops at high, so high may be 2^64 - 1.
std::uint64_t count_by_is_prime(std::uint64_t low, std::uint64_t high) {
    std::uint64_t count = 0;
    for (std::uint64_t n = low;; ++n) {
        count += prime_capacitor::is_prime(n) ? 1u : 0u;
        if (n == high) {
            return count;
        }
    }
}

/// Text that names a range in a failure message, such as "[10, 20]".
std::string range_text(std::uint64_t low, std::uint64_t high) {
    return "[" + std::to_string(low) + ", " + std::to_string(high) + "]";
}

/// Runs an operation and names the exception it throws, or "no exception".
/// Every message of the library must be a sentence, so it must not be empty
/// and must end with a period.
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
    } catch (const std::length_error& error) {
        kind = "std::length_error";
        message = error.what();
    } catch (const std::exception& error) {
        kind = std::string("another exception: ") + error.what();
        message = error.what();
    } catch (...) {
        return "an exception of an unknown type";
    }
    CHECK_AT(kind, !message.empty() && message.back() == '.');
    return kind;
}

// ### Published Values ###

void check_published_values() {
    for (const PublishedValue& known : published_prime_counts) {
        CHECK_EQUAL_AT(known.input, count_primes(known.input), known.answer);
    }
    for (const PublishedValue& known : published_nth_primes) {
        CHECK_EQUAL_AT(known.input, nth_prime(known.input), known.answer);
    }

    // The limits of the C++ interface are the limits of the C interface.
    CHECK_EQUAL(prime_capacitor::maximum_count_limit, std::uint64_t{100000000000000u});
    CHECK_EQUAL(prime_capacitor::maximum_nth_prime_index, std::uint64_t{3204941750802u});
    CHECK_EQUAL(prime_capacitor::maximum_count_limit, PC_COUNT_MAX_LIMIT);
    CHECK_EQUAL(prime_capacitor::maximum_nth_prime_index, PC_NTH_PRIME_MAX_INDEX);
}

// ### Counts Against The Simple Sieve ###

void check_counts_against_sieve(const std::vector<std::uint32_t>& counts) {
    const auto check_x = [&](std::uint64_t x) {
        CHECK_EQUAL_AT(x, count_primes(x), std::uint64_t{counts[static_cast<std::size_t>(x)]});
    };

    for (std::uint64_t x = 0; x <= every_small_x_limit; ++x) {
        check_x(x);
    }
    // Both sides of the built-in table limit, where the method changes.
    for (std::uint64_t x = table_limit - table_window; x <= table_limit + table_window; ++x) {
        check_x(x);
    }
    for (std::uint64_t x = reference_limit - table_window; x <= reference_limit; ++x) {
        check_x(x);
    }
    test_support::RandomGenerator generator(random_seed);
    for (std::size_t sample = 0; sample < random_small_x_count; ++sample) {
        check_x(generator.next_below(reference_limit + 1));
    }
}

// ### Counts Against A Prime Table ###

/// Compares count_primes with a count of the entries of a PrimeTable at
/// pseudo-random inputs below random_count_bound. The inputs are sorted, so
/// the table is read once from start to end. Only integers that are not
/// divisible by 2, 3, or 5 are looked up; the primes 2, 3, and 5 are added
/// separately.
void check_counts_against_table() {
    test_support::RandomGenerator generator(random_seed ^ 1u);
    std::vector<std::uint64_t> inputs;
    for (std::size_t sample = 0; sample < random_count_samples; ++sample) {
        if (sample % 4 == 0) {
            inputs.push_back(generator.next_below(random_count_bound));
        } else {
            const unsigned bits = 1 + static_cast<unsigned>(generator.next_below(random_count_largest_bit_length));
            inputs.push_back(generator.next_with_bits(bits) % random_count_bound);
        }
    }
    inputs.push_back(random_count_bound - 1);
    inputs.push_back(table_limit);
    inputs.push_back(table_limit - 1);
    std::sort(inputs.begin(), inputs.end());

    const prime_capacitor::PrimeTable table(random_count_bound);
    constexpr std::uint64_t residues[] = {1, 7, 11, 13, 17, 19, 23, 29};
    const auto primes_in_block_up_to = [&table, &residues](std::uint64_t block, std::uint64_t last_residue) {
        std::uint64_t count = 0;
        for (const std::uint64_t residue : residues) {
            if (residue <= last_residue) {
                count += table.is_prime(block * 30 + residue) ? 1u : 0u;
            }
        }
        return count;
    };

    std::uint64_t primes_in_full_blocks = 0; // Primes in the blocks of 30 before next_block, not counting 2, 3, 5.
    std::uint64_t next_block = 0;
    for (const std::uint64_t x : inputs) {
        const std::uint64_t block = x / 30;
        for (; next_block < block; ++next_block) {
            primes_in_full_blocks += primes_in_block_up_to(next_block, 29);
        }
        const std::uint64_t small_primes = (x >= 2 ? 1u : 0u) + (x >= 3 ? 1u : 0u) + (x >= 5 ? 1u : 0u);
        const std::uint64_t expected = small_primes + primes_in_full_blocks + primes_in_block_up_to(block, x % 30);
        CHECK_EQUAL_AT(x, count_primes(x), expected);
    }
}

// ### Range Counts ###

void check_ranges_against_sieve(const std::vector<std::uint32_t>& counts) {
    const auto check_range = [&](std::uint64_t low, std::uint64_t high) {
        CHECK_EQUAL_AT(range_text(low, high), count_primes_between(low, high), reference_count_between(counts, low, high));
    };

    // Ranges at the start, single numbers, ranges that hold no prime, and
    // ranges that end at, start at, or cross the table limit.
    const NumberRange fixed_ranges[] = {
        {0, 0},
        {0, 1},
        {0, 2},
        {1, 1},
        {1, 2},
        {2, 2},
        {2, 3},
        {3, 3},
        {4, 4},
        {0, 100},
        {1, 100},
        {2, 100},
        {3, 100},
        {24, 28},
        {90, 96},
        {1048590, 1048600},
        {largest_prime_in_table, largest_prime_in_table},
        {first_prime_above_table, first_prime_above_table},
        {table_limit - 1, table_limit - 1},
        {table_limit, table_limit},
        {table_limit - 1, table_limit},
        {0, table_limit - 1},
        {0, table_limit},
        {1, table_limit},
        {2, table_limit + 1},
        {table_limit, reference_limit},
        {0, reference_limit},
        {1, reference_limit},
        {2, reference_limit},
        {reference_limit - 1, reference_limit},
        {2999999, 2999999},
    };
    for (const NumberRange& range : fixed_ranges) {
        check_range(range.first, range.second);
    }

    // Every short range that starts within range_window of the table limit.
    for (std::uint64_t low = table_limit - range_window; low <= table_limit + range_window; ++low) {
        for (std::uint64_t high = low; high <= low + range_window; ++high) {
            check_range(low, high);
        }
    }

    // Pseudo-random ranges: half are short, half can reach across the whole sieve.
    test_support::RandomGenerator generator(random_seed ^ 2u);
    for (std::size_t sample = 0; sample < random_range_count; ++sample) {
        const std::uint64_t low = generator.next_below(reference_limit + 1);
        const std::uint64_t longest = sample % 2 == 0 ? 1000 : reference_limit - low;
        const std::uint64_t high = std::min(reference_limit, low + generator.next_below(longest + 1));
        check_range(low, high);
    }
}

/// Compares count_primes_between with differences of count_primes on ranges
/// of 1, 1,000, and 1,000,000 integers on both sides of several points.
void check_ranges_against_counts() {
    const std::uint64_t points[] = {10000000u, 123456789u, 1000000000u, two_to_32, 10000000000u};
    const std::uint64_t lengths[] = {1u, 1000u, 1000000u};
    for (const std::uint64_t point : points) {
        const std::uint64_t at_point = count_primes(point);
        const std::uint64_t below_point = count_primes(point - 1);
        for (const std::uint64_t length : lengths) {
            // The range that ends at point, and the range that starts there.
            const std::uint64_t low = point - length + 1;
            const std::uint64_t high = point + length - 1;
            CHECK_EQUAL_AT(range_text(low, point), count_primes_between(low, point), at_point - count_primes(low - 1));
            CHECK_EQUAL_AT(range_text(point, high), count_primes_between(point, high), count_primes(high) - below_point);
        }
    }

    // Ranges that start at 0, 1, 2, and 3 and end above the built-in table.
    const std::uint64_t ten_million = 10000000u;
    const std::uint64_t primes_up_to_ten_million = 664579u;
    CHECK_EQUAL(count_primes_between(0, ten_million), primes_up_to_ten_million);
    CHECK_EQUAL(count_primes_between(1, ten_million), primes_up_to_ten_million);
    CHECK_EQUAL(count_primes_between(2, ten_million), primes_up_to_ten_million);
    CHECK_EQUAL(count_primes_between(3, ten_million), primes_up_to_ten_million - 1);
    CHECK_EQUAL(count_primes_between(0, 100000000u), std::uint64_t{5761455u});
}

/// Compares count_primes_between with is_prime on every integer of a region,
/// and on sub-ranges of it when calls are cheap there.
void check_region_against_is_prime(std::uint64_t low, std::uint64_t high, std::size_t sub_range_count) {
    // The running count of primes before each integer of the region.
    std::vector<std::uint32_t> primes_before(static_cast<std::size_t>(high - low) + 2, 0);
    for (std::uint64_t offset = 0; offset <= high - low; ++offset) {
        primes_before[static_cast<std::size_t>(offset + 1)] =
            primes_before[static_cast<std::size_t>(offset)] + (prime_capacitor::is_prime(low + offset) ? 1u : 0u);
    }
    CHECK_EQUAL_AT(range_text(low, high), count_primes_between(low, high), std::uint64_t{primes_before.back()});
    test_support::RandomGenerator generator(random_seed ^ low);
    for (std::size_t sample = 0; sample < sub_range_count; ++sample) {
        std::uint64_t first = generator.next_below(high - low + 1);
        std::uint64_t last = generator.next_below(high - low + 1);
        if (first > last) {
            std::swap(first, last);
        }
        const std::uint64_t expected = primes_before[static_cast<std::size_t>(last + 1)] -
                                       primes_before[static_cast<std::size_t>(first)];
        CHECK_EQUAL_AT(range_text(low + first, low + last), count_primes_between(low + first, low + last), expected);
    }
}

void check_ranges_against_is_prime() {
    check_region_against_is_prime(two_to_32 - half_width_near_powers, two_to_32 + half_width_near_powers, 200);
    // Near 2^53 each call first collects the primes up to about 95 million,
    // which takes about a tenth of a second, so few sub-ranges are checked.
    check_region_against_is_prime(two_to_53 - half_width_near_powers, two_to_53 + half_width_near_powers, 2);
    check_region_against_is_prime(two_to_63 - half_width_near_powers, two_to_63 + half_width_near_powers, 0);
    // The last width_at_top integers below 2^64. The largest prime among them
    // is 18,446,744,073,709,551,557.
    check_region_against_is_prime(largest_value - width_at_top + 1, largest_value, 0);
    CHECK(prime_capacitor::is_prime(largest_prime));
    CHECK_EQUAL(count_by_is_prime(largest_prime + 1, largest_value), std::uint64_t{0});
}

// ### The N-th Prime ###

void check_nth_prime(const std::vector<bool>& is_prime) {
    // The primes up to reference_limit, in order, for positions that the sieve covers.
    std::vector<std::uint64_t> primes;
    for (std::size_t n = 0; n < is_prime.size(); ++n) {
        if (is_prime[n]) {
            primes.push_back(n);
        }
    }
    const auto check_position = [&](std::uint64_t n) {
        CHECK_EQUAL_AT(n, nth_prime(n), primes[static_cast<std::size_t>(n - 1)]);
    };

    CHECK_EQUAL(nth_prime(1), std::uint64_t{2});
    CHECK_EQUAL(nth_prime(2), std::uint64_t{3});
    CHECK_EQUAL(nth_prime(3), std::uint64_t{5});
    CHECK_EQUAL(nth_prime(25), std::uint64_t{97});

    // The end of the built-in table: the last prime in it and the two after it.
    CHECK_EQUAL(count_primes(table_limit - 1), primes_in_built_in_table);
    CHECK_EQUAL(primes[static_cast<std::size_t>(primes_in_built_in_table - 1)], largest_prime_in_table);
    CHECK_EQUAL(nth_prime(primes_in_built_in_table), largest_prime_in_table);
    CHECK_EQUAL(nth_prime(primes_in_built_in_table + 1), first_prime_above_table);
    CHECK_EQUAL(nth_prime(primes_in_built_in_table + 2), *prime_capacitor::next_prime(first_prime_above_table));

    for (std::uint64_t n = 1; n <= 2000; ++n) {
        check_position(n);
    }
    for (std::uint64_t n = primes_in_built_in_table - position_window; n <= primes_in_built_in_table + position_window;
         ++n) {
        check_position(n);
    }
    check_position(primes.size());

    // Pseudo-random positions up to random_position_bound. The result must be
    // prime, with exactly n primes up to it and n - 1 primes below it.
    test_support::RandomGenerator generator(random_seed ^ 3u);
    for (std::size_t sample = 0; sample < random_position_count; ++sample) {
        const std::uint64_t n = 1 + generator.next_below(random_position_bound);
        const std::uint64_t p = nth_prime(n);
        CHECK_AT(n, prime_capacitor::is_prime(p));
        CHECK_EQUAL_AT(n, count_primes(p), n);
        CHECK_EQUAL_AT(n, count_primes(p - 1), n - 1);
        if (n <= primes.size()) {
            check_position(n);
        }
    }
}

// ### Inputs Out Of Range ###

void check_errors() {
    const std::string invalid = "std::invalid_argument";
    const std::string too_large = "std::length_error";
    const std::uint64_t maximum_x = prime_capacitor::maximum_count_limit;
    const std::uint64_t maximum_n = prime_capacitor::maximum_nth_prime_index;

    CHECK_EQUAL(exception_thrown_by([&] { count_primes(maximum_x + 1); }), too_large);
    CHECK_EQUAL(exception_thrown_by([&] { count_primes(largest_value); }), too_large);

    CHECK_EQUAL(exception_thrown_by([] { nth_prime(0); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { nth_prime(maximum_n + 1); }), too_large);
    CHECK_EQUAL(exception_thrown_by([&] { nth_prime(largest_value); }), too_large);

    const NumberRange reversed[] = {{1, 0}, {3000001, 3000000}, {largest_value, 0}, {largest_value, largest_value - 1}};
    for (const NumberRange& range : reversed) {
        CHECK_EQUAL_AT(range_text(range.first, range.second),
                       exception_thrown_by([&] { count_primes_between(range.first, range.second); }), invalid);
    }

    // A range of one number is valid, whether or not the number is prime.
    CHECK_EQUAL(count_primes_between(97, 97), std::uint64_t{1});
    CHECK_EQUAL(count_primes_between(98, 98), std::uint64_t{0});
    CHECK_EQUAL(count_primes_between(4294967311u, 4294967311u), std::uint64_t{1});
    CHECK_EQUAL(count_primes_between(4294967297u, 4294967297u), std::uint64_t{0});
}

void run_tests() {
    const std::vector<bool> is_prime = test_support::sieve_below(reference_limit + 1);
    const std::vector<std::uint32_t> counts = reference_prime_counts(is_prime);

    check_published_values();
    check_counts_against_sieve(counts);
    check_counts_against_table();
    check_ranges_against_sieve(counts);
    check_ranges_against_counts();
    check_ranges_against_is_prime();
    check_nth_prime(is_prime);
    check_errors();
}

} // namespace

int main() {
    return test_support::run("test-prime-count", run_tests);
}
