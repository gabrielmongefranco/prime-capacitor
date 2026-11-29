/*
This file is part of Prime Capacitor
test-prime-table.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-29
Summary: Tests the caller-owned prime table in C++ and in C: its limit and
         size, every entry against a simple sieve, searches that run through
         the end of the table, prime counts, moving a table, and the errors
         for a limit that is too large. Also tests the internal generator that
         lists the odd primes of a range in chunks. The quick tier checks
         every entry of the tables of up to 3,000,000; --long adds the table
         of 10,000,019.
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
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#  include "prime-table.hpp"
#endif

namespace {

using prime_capacitor::PrimeTable;
using OptionalNumber = std::optional<std::uint64_t>;

// ### Test Configuration ###

// The table limits under test: the smallest limits, the limits next to a
// multiple of 30, the limits next to the built-in table limit of 1,048,590,
// and two limits above it. Checking every entry of the largest table takes
// about half a second in an optimized build and 5 seconds with sanitizers,
// so only the long tier does it. The prime counts below read a table of that
// size in both tiers.
constexpr std::uint64_t tested_limits[] = {0, 1, 2, 29, 30, 31, 1000, 1048576, 1048590, 1048591, 3000000, 10000019};
constexpr std::uint64_t largest_tested_limit = 10000019;

// Each table is also checked this far past its limit, where it must answer as
// the functions without a table do.
constexpr std::uint64_t checked_past_limit = 2000;

// The simple sieve covers every integer that a check looks at, plus room for
// the next prime after the last one.
constexpr std::uint64_t reference_limit = largest_tested_limit + 30 + 2 * checked_past_limit;

// Published counts of the primes below 10^6 and below 10^7.
constexpr std::uint64_t one_million = 1000000;
constexpr std::uint64_t ten_million = 10000000;
constexpr std::uint64_t primes_below_one_million = 78498;
constexpr std::uint64_t primes_below_ten_million = 664579;

// The C searches must leave the result variable alone when they have no
// result. The variable holds this value before each search.
constexpr std::uint64_t untouched = 0x0123456789ABCDEFu;

constexpr std::uint64_t round_up_to_30(std::uint64_t limit) noexcept {
    return (limit + 29) / 30 * 30;
}

/// The result variable is passed by reference, so that it is read after the
/// search that is written in the same argument list has stored its result.
void expect_c_search(std::uint64_t n, pc_status status, const std::uint64_t& stored, const OptionalNumber& expected) {
    if (expected) {
        CHECK_EQUAL_AT(n, status, PC_OK);
        CHECK_EQUAL_AT(n, stored, *expected);
    } else {
        CHECK_EQUAL_AT(n, status, PC_NO_RESULT);
        CHECK_EQUAL_AT(n, stored, untouched);
    }
}

// ### One Table Against The Simple Sieve ###

void check_table(std::uint64_t requested_limit, const std::vector<bool>& reference) {
    const PrimeTable table(requested_limit);
    pc_table* c_table = nullptr;
    CHECK_EQUAL_AT(requested_limit, pc_table_create(requested_limit, &c_table), PC_OK);
    CHECK_AT(requested_limit, c_table != nullptr);

    // The limit in use is the requested limit rounded up to a multiple of 30,
    // and the table uses one byte for every 30 integers.
    const std::uint64_t limit = round_up_to_30(requested_limit);
    CHECK_EQUAL_AT(requested_limit, table.limit(), limit);
    CHECK_EQUAL_AT(requested_limit, table.size_in_bytes(), static_cast<std::size_t>(limit / 30));
    CHECK_EQUAL_AT(requested_limit, pc_table_limit(c_table), limit);

    const std::uint64_t checked_end = limit + checked_past_limit;
    const auto is_reference_prime = [&](std::uint64_t n) { return reference[static_cast<std::size_t>(n)]; };

    // Is prime, for every integer below the limit and some way past it.
    for (std::uint64_t n = 0; n < checked_end; ++n) {
        CHECK_EQUAL_AT(n, table.is_prime(n), is_reference_prime(n));
    }

    // Previous prime: walk up and remember the last prime that was passed.
    OptionalNumber previous;
    for (std::uint64_t n = 0; n < checked_end; ++n) {
        CHECK_EQUAL_AT(n, table.previous_prime(n), previous);
        if (is_reference_prime(n)) {
            previous = n;
        }
    }

    // Next prime: walk down and remember the last prime that was passed.
    std::uint64_t next = checked_end;
    while (!is_reference_prime(next)) {
        ++next;
    }
    for (std::uint64_t n = checked_end; n-- > 0;) {
        CHECK_EQUAL_AT(n, table.next_prime(n), next);
        if (is_reference_prime(n)) {
            next = n;
        }
    }

    // The C interface, for the smallest integers and for the integers on both
    // sides of the table limit.
    const auto check_c_table = [&](std::uint64_t begin, std::uint64_t end) {
        for (std::uint64_t n = begin; n < end; ++n) {
            CHECK_EQUAL_AT(n, pc_table_is_prime_u64(c_table, n), is_reference_prime(n));
            std::uint64_t stored = untouched;
            expect_c_search(n, pc_table_next_prime_u64(c_table, n, &stored), stored, table.next_prime(n));
            stored = untouched;
            expect_c_search(n, pc_table_prev_prime_u64(c_table, n, &stored), stored, table.previous_prime(n));
        }
    };
    check_c_table(0, 100);
    check_c_table(limit > checked_past_limit ? limit - checked_past_limit : 0, checked_end);

    // Far above the limit, a table gives the answers of the plain functions.
    const std::uint64_t far_values[] = {
        4294967291u,           4294967296u,          4759123141u,           9223372036854775783u, 9223372036854775808u,
        18361375334787046697u, 18361375334787047000u, 18446744073709551556u, 18446744073709551557u, UINT64_MAX,
    };
    for (const std::uint64_t n : far_values) {
        CHECK_EQUAL_AT(n, table.is_prime(n), prime_capacitor::is_prime(n));
        CHECK_EQUAL_AT(n, table.next_prime(n), prime_capacitor::next_prime(n));
        CHECK_EQUAL_AT(n, table.previous_prime(n), prime_capacitor::previous_prime(n));
        CHECK_EQUAL_AT(n, pc_table_is_prime_u64(c_table, n), prime_capacitor::is_prime(n));
        std::uint64_t stored = untouched;
        expect_c_search(n, pc_table_next_prime_u64(c_table, n, &stored), stored, prime_capacitor::next_prime(n));
        stored = untouched;
        expect_c_search(n, pc_table_prev_prime_u64(c_table, n, &stored), stored, prime_capacitor::previous_prime(n));
    }
    CHECK_EQUAL_AT(requested_limit, table.next_prime(prime_capacitor::largest_64_bit_prime), std::nullopt);
    CHECK_EQUAL_AT(requested_limit, table.next_prime(UINT64_MAX), std::nullopt);
    CHECK_EQUAL_AT(requested_limit, table.previous_prime(2), std::nullopt);

    pc_table_destroy(c_table);
}

// ### Prime Counts ###

void check_prime_counts() {
    const PrimeTable table(largest_tested_limit);

    std::uint64_t count = 0;
    std::uint64_t count_below_one_million = 0;
    for (std::uint64_t n = 0; n < ten_million; ++n) {
        if (n == one_million) {
            count_below_one_million = count;
        }
        count += table.is_prime(n) ? 1u : 0u;
    }
    CHECK_EQUAL(count_below_one_million, primes_below_one_million);
    CHECK_EQUAL(count, primes_below_ten_million);

    // Stepping from prime to prime must visit the same number of primes.
    std::uint64_t steps_up = 0;
    for (OptionalNumber prime = table.next_prime(0); prime && *prime < ten_million; prime = table.next_prime(*prime)) {
        ++steps_up;
    }
    CHECK_EQUAL(steps_up, primes_below_ten_million);

    std::uint64_t steps_down = 0;
    for (OptionalNumber prime = table.previous_prime(ten_million); prime; prime = table.previous_prime(*prime)) {
        ++steps_down;
    }
    CHECK_EQUAL(steps_down, primes_below_ten_million);
}

// ### Moving A Table ###

void check_moves() {
    constexpr std::uint64_t large_limit = 3000000;
    constexpr std::uint64_t prime_in_large_table = 2999999;
    constexpr std::uint64_t composite_in_large_table = 2999997;

    PrimeTable source(large_limit);
    CHECK_EQUAL(source.limit(), large_limit);
    CHECK(source.is_prime(prime_in_large_table));

    // Move construction: the new table takes over the data, and the old one
    // becomes an empty table that still gives correct answers.
    PrimeTable constructed(std::move(source));
    CHECK_EQUAL(constructed.limit(), large_limit);
    CHECK_EQUAL(constructed.size_in_bytes(), static_cast<std::size_t>(large_limit / 30));
    CHECK(constructed.is_prime(prime_in_large_table));
    CHECK(!constructed.is_prime(composite_in_large_table));
    CHECK_EQUAL(constructed.next_prime(composite_in_large_table), prime_in_large_table);
    CHECK_EQUAL(source.limit(), 0u);
    CHECK_EQUAL(source.size_in_bytes(), std::size_t{0});
    CHECK(source.is_prime(prime_in_large_table));
    CHECK(!source.is_prime(composite_in_large_table));
    CHECK_EQUAL(source.next_prime(composite_in_large_table), prime_in_large_table);
    CHECK_EQUAL(source.previous_prime(large_limit), prime_in_large_table);

    // Move assignment: the target drops its own data and takes over the other table's.
    PrimeTable assigned(1000);
    CHECK_EQUAL(assigned.limit(), 1020u);
    assigned = std::move(constructed);
    CHECK_EQUAL(assigned.limit(), large_limit);
    CHECK_EQUAL(assigned.size_in_bytes(), static_cast<std::size_t>(large_limit / 30));
    CHECK(assigned.is_prime(prime_in_large_table));
    CHECK_EQUAL(assigned.previous_prime(large_limit), prime_in_large_table);
    CHECK_EQUAL(constructed.limit(), 0u);
    CHECK(constructed.is_prime(prime_in_large_table));

    // Assigning an empty table leaves an empty table that still answers.
    assigned = PrimeTable(0);
    CHECK_EQUAL(assigned.limit(), 0u);
    CHECK_EQUAL(assigned.size_in_bytes(), std::size_t{0});
    CHECK(assigned.is_prime(prime_in_large_table));
    CHECK_EQUAL(assigned.next_prime(0), 2u);
}

// ### Limits That Are Too Large ###

/// Returns true when building a table with this limit throws std::length_error.
bool construction_throws_length_error(std::uint64_t limit) {
    try {
        const PrimeTable table(limit);
        static_cast<void>(table);
    } catch (const std::length_error& error) {
        // The message is shown to people, so it must not be empty.
        return error.what()[0] != '\0';
    } catch (...) {
        return false;
    }
    return false;
}

void check_limits_too_large() {
    const std::uint64_t too_large[] = {
        prime_capacitor::maximum_table_limit + 1,
        prime_capacitor::maximum_table_limit + 30,
        std::uint64_t{1} << 41,
        std::uint64_t{1} << 63,
        UINT64_MAX - 29,
        UINT64_MAX,
    };
    for (const std::uint64_t limit : too_large) {
        CHECK_AT(limit, construction_throws_length_error(limit));

        // The C function reports the same error as a status and stores nothing.
        pc_table* c_table = nullptr;
        CHECK_EQUAL_AT(limit, pc_table_create(limit, &c_table), PC_LIMIT_TOO_LARGE);
        CHECK_AT(limit, c_table == nullptr);
        // A null pointer is checked before the limit.
        CHECK_EQUAL_AT(limit, pc_table_create(limit, nullptr), PC_INVALID_ARGUMENT);
    }
}

// ### C Interface Without A Table ###

void check_c_null_handling() {
    CHECK_EQUAL(pc_table_create(1000, nullptr), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_table_create(0, nullptr), PC_INVALID_ARGUMENT);
    pc_table_destroy(nullptr);
    CHECK_EQUAL(pc_table_limit(nullptr), 0u);

    // A null table means "no larger table": the answers are those of the
    // functions without a table.
    const std::uint64_t values[] = {0, 1, 2, 3, 7, 30, 1000, 1048589, 1048590, 1048601, 4294967311u, 18446744073709551557u, UINT64_MAX};
    for (const std::uint64_t n : values) {
        CHECK_EQUAL_AT(n, pc_table_is_prime_u64(nullptr, n), pc_is_prime_u64(n));

        std::uint64_t with_null_table = untouched;
        std::uint64_t without_table = untouched;
        CHECK_EQUAL_AT(n, pc_table_next_prime_u64(nullptr, n, &with_null_table), pc_next_prime_u64(n, &without_table));
        CHECK_EQUAL_AT(n, with_null_table, without_table);

        with_null_table = untouched;
        without_table = untouched;
        CHECK_EQUAL_AT(n, pc_table_prev_prime_u64(nullptr, n, &with_null_table), pc_prev_prime_u64(n, &without_table));
        CHECK_EQUAL_AT(n, with_null_table, without_table);

        CHECK_EQUAL_AT(n, pc_table_next_prime_u64(nullptr, n, nullptr), PC_INVALID_ARGUMENT);
        CHECK_EQUAL_AT(n, pc_table_prev_prime_u64(nullptr, n, nullptr), PC_INVALID_ARGUMENT);
    }

    // A null result pointer is rejected with a real table too.
    pc_table* c_table = nullptr;
    CHECK_EQUAL(pc_table_create(1000, &c_table), PC_OK);
    CHECK_EQUAL(pc_table_next_prime_u64(c_table, 10, nullptr), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_table_prev_prime_u64(c_table, 10, nullptr), PC_INVALID_ARGUMENT);
    pc_table_destroy(c_table);
}

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

// ### Odd Prime Generator ###

using prime_capacitor::detail::OddPrimeGenerator;

// The last values that the generator is checked up to, from the smallest
// ranges to ranges that span several sieve segments of 2^20 odd numbers.
constexpr std::uint64_t generator_last_values[] = {0, 1, 2, 3, 4, 5, 6, 7, 100, 1000003, 5000000};

// The chunk sizes under test. A size of 1 makes every prime its own chunk,
// and the others split the list at many different places.
constexpr std::size_t generator_chunk_sizes[] = {1, 7, 4096, std::size_t{1} << 16};

// A window just above 2^32, where 32-bit values would wrap around.
constexpr std::uint64_t two_to_32 = std::uint64_t{1} << 32;
constexpr std::uint64_t window_first = two_to_32 - 1000;
constexpr std::uint64_t window_last = two_to_32 + 100000;

/// Lists every prime from first to last with the generator, in chunks of at
/// most max_count, and checks that every chunk but the last is full.
std::vector<std::uint64_t> generate_all(std::uint64_t first, std::uint64_t last, std::size_t max_count) {
    OddPrimeGenerator generator(first, last);
    std::vector<std::uint64_t> all;
    std::vector<std::uint64_t> chunk;
    bool previous_chunk_was_short = false;
    while (generator.next(chunk, max_count)) {
        CHECK_AT(last, chunk.size() <= max_count);
        // Only the final chunk may be short, so a short chunk must be the last one.
        CHECK_AT(last, !previous_chunk_was_short);
        previous_chunk_was_short = chunk.size() < max_count;
        all.insert(all.end(), chunk.begin(), chunk.end());
    }
    CHECK_AT(last, chunk.empty());
    // Once the generator is finished, it stays finished.
    CHECK_AT(last, !generator.next(chunk, max_count));
    return all;
}

/// Compares two lists of primes and names the range when they differ.
void expect_same_primes(std::uint64_t first, std::uint64_t last, const std::vector<std::uint64_t>& actual,
                        const std::vector<std::uint64_t>& expected) {
    CHECK_EQUAL_AT(last, actual.size(), expected.size());
    const auto difference = std::mismatch(actual.begin(), actual.end(), expected.begin(), expected.end());
    if (difference.first != actual.end() && difference.second != expected.end()) {
        CHECK_EQUAL_AT(first, *difference.first, *difference.second);
    }
}

/// The odd primes from first to last, from the simple sieve.
std::vector<std::uint64_t> odd_primes_from_reference(std::uint64_t first, std::uint64_t last,
                                                     const std::vector<bool>& reference) {
    std::vector<std::uint64_t> primes;
    for (std::uint64_t n = std::max<std::uint64_t>(first, 3); n <= last; ++n) {
        if (n % 2 == 1 && reference[static_cast<std::size_t>(n)]) {
            primes.push_back(n);
        }
    }
    return primes;
}

/// The odd primes from first to last, from the 64-bit is_prime.
std::vector<std::uint64_t> odd_primes_from_is_prime(std::uint64_t first, std::uint64_t last) {
    std::vector<std::uint64_t> primes;
    for (std::uint64_t n = std::max<std::uint64_t>(first, 3) | 1u; n <= last; n += 2) {
        if (prime_capacitor::is_prime(n)) {
            primes.push_back(n);
        }
    }
    return primes;
}

/// Returns true when building a generator with this last value throws
/// std::invalid_argument with a message.
bool generator_rejects(std::uint64_t last) {
    try {
        const OddPrimeGenerator generator(3, last);
        static_cast<void>(generator);
    } catch (const std::invalid_argument& error) {
        return error.what()[0] != '\0';
    } catch (...) {
        return false;
    }
    return false;
}

void check_odd_prime_generator(const std::vector<bool>& reference) {
    // Every odd prime from 3 to each last value, in every chunk size.
    for (const std::uint64_t last : generator_last_values) {
        const std::vector<std::uint64_t> expected = odd_primes_from_reference(0, last, reference);
        for (const std::size_t chunk_size : generator_chunk_sizes) {
            expect_same_primes(0, last, generate_all(0, last, chunk_size), expected);
        }
    }

    // Ranges that start above 3, at even and odd values and at primes, and a
    // range with its first value above its last.
    const std::uint64_t ranges[][2] = {
        {4, 4}, {9, 9}, {11, 11}, {1000000, 3000000}, {2097151, 2097153}, {2999999, 5000000}, {101, 100},
    };
    for (const auto& range : ranges) {
        const std::vector<std::uint64_t> expected = odd_primes_from_reference(range[0], range[1], reference);
        expect_same_primes(range[0], range[1], generate_all(range[0], range[1], 4096), expected);
    }

    // A window just above 2^32, against the 64-bit is_prime.
    expect_same_primes(window_first, window_last, generate_all(window_first, window_last, 4096),
                       odd_primes_from_is_prime(window_first, window_last));

    // The top of the accepted range, where the sieving primes reach the end
    // of the built-in table.
    const std::uint64_t top_last = prime_capacitor::detail::odd_prime_generator_limit - 1;
    const std::uint64_t top_first = top_last - 2000;
    expect_same_primes(top_first, top_last, generate_all(top_first, top_last, 7),
                       odd_primes_from_is_prime(top_first, top_last));

    // A last value at or above the limit is rejected.
    CHECK(generator_rejects(prime_capacitor::detail::odd_prime_generator_limit));
    CHECK(generator_rejects(UINT64_MAX));
}

#endif

void run_tests() {
    const std::vector<bool> reference = test_support::sieve_below(reference_limit);
    for (const std::uint64_t limit : tested_limits) {
        if (limit == largest_tested_limit && !test_support::long_tier()) {
            continue;
        }
        check_table(limit, reference);
    }
    check_prime_counts();
    check_moves();
    check_limits_too_large();
    check_c_null_handling();
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    check_odd_prime_generator(reference);
#endif
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-prime-table", argument_count, arguments, run_tests);
}
