/*
This file is part of Prime Capacitor
test-edge-values.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Tests the inputs where the library changes method or reaches a limit:
         the smallest integers, the values next to powers of 2, the built-in
         table limit, the largest 64-bit prime, and the largest gap between
         64-bit primes.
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

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::Mode;
using OptionalNumber = std::optional<std::uint64_t>;

// ### Known Values ###

// Every prime below is also a row of data/test-vectors.csv, which the
// reference implementation produced.
constexpr std::uint64_t two_to_32 = std::uint64_t{1} << 32;
constexpr std::uint64_t two_to_40 = std::uint64_t{1} << 40;
constexpr std::uint64_t two_to_53 = std::uint64_t{1} << 53;
constexpr std::uint64_t two_to_63 = std::uint64_t{1} << 63;

constexpr std::uint64_t prime_below_two_to_32 = 4294967291u;
constexpr std::uint64_t prime_above_two_to_32 = 4294967311u;
constexpr std::uint64_t prime_below_two_to_53 = 9007199254740881u;
constexpr std::uint64_t prime_above_two_to_53 = 9007199254740997u;
constexpr std::uint64_t prime_below_two_to_63 = 9223372036854775783u;
constexpr std::uint64_t prime_above_two_to_63 = 9223372036854775837u;
constexpr std::uint64_t largest_prime = 18446744073709551557u;
constexpr std::uint64_t second_largest_prime = 18446744073709551533u;

// The largest gap between consecutive 64-bit primes starts at this prime.
constexpr std::uint64_t gap_start = 18361375334787046697u;
constexpr std::uint64_t gap_length = 1550;
constexpr std::uint64_t gap_end = gap_start + gap_length;

// The smallest composite number that passes Miller-Rabin tests with the bases
// 2, 7, and 61. The fixed-base test changes its bases at this value.
constexpr std::uint64_t three_base_limit = 4759123141u;

// Below this value the fixed-base test answers from a list of small primes.
constexpr std::uint64_t small_prime_limit = 4096;

// The C searches must leave the result variable alone when they have no
// result. The variable holds this value before each search.
constexpr std::uint64_t untouched = 0x0123456789ABCDEFu;

// ### Checks That Use Every Route ###

void expect_is_prime(std::uint64_t n, bool expected) {
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::standard), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::strict), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime_fixed_base(n), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::is_prime_bounded_base(n), expected);
    CHECK_EQUAL_AT(n, pc_is_prime_u64(n), expected);
    CHECK_EQUAL_AT(n, pc_is_prime_strict_u64(n), expected);
    CHECK_EQUAL_AT(n, pc_table_is_prime_u64(nullptr, n), expected);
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

/// The next prime after n must be expected, or must not exist when expected
/// holds no value.
void expect_next(std::uint64_t n, const OptionalNumber& expected) {
    CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n, Mode::standard), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n, Mode::strict), expected);
    std::uint64_t stored = untouched;
    expect_c_search(n, pc_next_prime_u64(n, &stored), stored, expected);
    stored = untouched;
    expect_c_search(n, pc_next_prime_strict_u64(n, &stored), stored, expected);
    stored = untouched;
    expect_c_search(n, pc_table_next_prime_u64(nullptr, n, &stored), stored, expected);
}

/// The previous prime before n must be expected, or must not exist when
/// expected holds no value.
void expect_previous(std::uint64_t n, const OptionalNumber& expected) {
    CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n, Mode::standard), expected);
    CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n, Mode::strict), expected);
    std::uint64_t stored = untouched;
    expect_c_search(n, pc_prev_prime_u64(n, &stored), stored, expected);
    stored = untouched;
    expect_c_search(n, pc_prev_prime_strict_u64(n, &stored), stored, expected);
    stored = untouched;
    expect_c_search(n, pc_table_prev_prime_u64(nullptr, n, &stored), stored, expected);
}

/// Two primes with no prime between them: checks both primes, both searches
/// from each end, and both searches from the integers just inside.
void expect_consecutive_primes(std::uint64_t lower, std::uint64_t upper) {
    expect_is_prime(lower, true);
    expect_is_prime(upper, true);
    expect_next(lower, upper);
    expect_previous(upper, lower);
    if (upper - lower > 1) {
        expect_is_prime(lower + 1, false);
        expect_is_prime(upper - 1, false);
        expect_next(lower + 1, upper);
        expect_next(upper - 1, upper);
        expect_previous(lower + 1, lower);
        expect_previous(upper - 1, lower);
    }
    // The searches are strict, so a search that starts just outside the pair
    // stops at the nearer prime.
    expect_next(lower - 1, lower);
    expect_previous(upper + 1, upper);
}

// ### Smallest Integers ###

void test_smallest_integers() {
    expect_is_prime(0, false);
    expect_is_prime(1, false);
    expect_is_prime(2, true);
    expect_is_prime(3, true);
    expect_is_prime(4, false);
    expect_is_prime(5, true);

    // No prime lies below 2.
    expect_previous(0, std::nullopt);
    expect_previous(1, std::nullopt);
    expect_previous(2, std::nullopt);
    expect_previous(3, 2);
    expect_previous(4, 3);
    expect_previous(5, 3);
    expect_previous(6, 5);
    expect_previous(7, 5);
    expect_previous(8, 7);
    expect_previous(9, 7);

    expect_next(0, 2);
    expect_next(1, 2);
    expect_next(2, 3);
    expect_next(3, 5);
    expect_next(4, 5);
    expect_next(5, 7);
    expect_next(6, 7);
    expect_next(7, 11);
    expect_next(8, 11);

    // The searches never return their input, also when the input is prime.
    expect_next(7, 11);
    expect_previous(7, 5);
    expect_next(29, 31);
    expect_previous(31, 29);
    expect_next(30, 31);
    expect_previous(30, 29);
}

// ### Values Where The Method Changes ###

/// Checks every integer within radius of center against trial division. The
/// time grows with the square root of center, so center must be below about 2^41.
void check_window(std::uint64_t center, std::uint64_t radius) {
    // The window is widened on both sides, so that the expected neighbors of
    // its outermost integers are known. The margin is larger than any gap
    // between primes below 2^41.
    constexpr std::uint64_t margin = 600;
    const std::uint64_t first = center - radius - margin;
    const std::uint64_t count = 2 * (radius + margin) + 1;

    std::vector<bool> is_prime(static_cast<std::size_t>(count));
    for (std::uint64_t offset = 0; offset < count; ++offset) {
        is_prime[static_cast<std::size_t>(offset)] = test_support::is_prime_by_trial_division(first + offset);
    }

    for (std::uint64_t offset = margin; offset < count - margin; ++offset) {
        const std::uint64_t n = first + offset;
        expect_is_prime(n, is_prime[static_cast<std::size_t>(offset)]);

        std::uint64_t next_offset = offset + 1;
        while (next_offset < count && !is_prime[static_cast<std::size_t>(next_offset)]) {
            ++next_offset;
        }
        std::uint64_t previous_offset = offset;
        bool found_previous = false;
        while (previous_offset > 0 && !found_previous) {
            --previous_offset;
            found_previous = is_prime[static_cast<std::size_t>(previous_offset)];
        }
        CHECK_AT(n, next_offset < count);
        CHECK_AT(n, found_previous);
        if (next_offset < count && found_previous) {
            expect_next(n, first + next_offset);
            expect_previous(n, first + previous_offset);
        }
    }
}

void test_method_changes() {
    CHECK_EQUAL(prime_capacitor::built_in_table_limit, 1048590u);

    // The fixed-base test answers from a list below 4,096 and computes above it.
    check_window(small_prime_limit, 200);

    // The built-in table ends at 1,048,590. The primes on each side of the
    // limit are 1,048,589 and 1,048,601, so searches that start next to the
    // limit cross it in both directions.
    check_window(prime_capacitor::built_in_table_limit, 400);
    expect_consecutive_primes(1048589, 1048601);
    expect_is_prime(prime_capacitor::built_in_table_limit - 1, true);
    expect_is_prime(prime_capacitor::built_in_table_limit, false);
    expect_is_prime(prime_capacitor::built_in_table_limit + 1, false);
    expect_next(prime_capacitor::built_in_table_limit - 1, 1048601);
    expect_next(prime_capacitor::built_in_table_limit, 1048601);
    expect_previous(prime_capacitor::built_in_table_limit, 1048589);
    expect_previous(prime_capacitor::built_in_table_limit + 1, 1048589);
    expect_previous(1048601, 1048589);
    expect_previous(1048602, 1048601);

    // The fixed-base test changes its bases at 4,759,123,141, which is itself
    // composite although it passes the bases used below it.
    check_window(three_base_limit, 200);
    expect_is_prime(three_base_limit, false);

    // Trial division tries more primes from 2^40 up.
    check_window(two_to_40, 100);
}

// ### Values Next To Powers Of 2 ###

void test_powers_of_two() {
    check_window(two_to_32, 200);
    expect_consecutive_primes(prime_below_two_to_32, prime_above_two_to_32);
    expect_is_prime(two_to_32 - 1, false);
    expect_is_prime(two_to_32, false);
    expect_is_prime(two_to_32 + 1, false);
    expect_next(two_to_32, prime_above_two_to_32);
    expect_previous(two_to_32, prime_below_two_to_32);

    // 2^53 is the first integer that a 64-bit floating-point number cannot
    // tell from its neighbor.
    expect_consecutive_primes(prime_below_two_to_53, prime_above_two_to_53);
    expect_is_prime(two_to_53 - 1, false);
    expect_is_prime(two_to_53, false);
    expect_is_prime(two_to_53 + 1, false);
    expect_next(two_to_53 - 1, prime_above_two_to_53);
    expect_next(two_to_53, prime_above_two_to_53);
    expect_next(two_to_53 + 1, prime_above_two_to_53);
    expect_previous(two_to_53 - 1, prime_below_two_to_53);
    expect_previous(two_to_53, prime_below_two_to_53);
    expect_previous(two_to_53 + 1, prime_below_two_to_53);

    // The library uses different arithmetic for inputs below and above 2^63.
    expect_consecutive_primes(prime_below_two_to_63, prime_above_two_to_63);
    expect_is_prime(two_to_63 - 1, false);
    expect_is_prime(two_to_63, false);
    expect_is_prime(two_to_63 + 1, false);
    expect_next(two_to_63 - 1, prime_above_two_to_63);
    expect_next(two_to_63, prime_above_two_to_63);
    expect_next(two_to_63 + 1, prime_above_two_to_63);
    expect_previous(two_to_63 - 1, prime_below_two_to_63);
    expect_previous(two_to_63, prime_below_two_to_63);
    expect_previous(two_to_63 + 1, prime_below_two_to_63);
    for (std::uint64_t n = prime_below_two_to_63 + 1; n < prime_above_two_to_63; ++n) {
        expect_is_prime(n, false);
    }
}

// ### Largest 64-Bit Prime ###

void test_largest_prime() {
    CHECK_EQUAL(prime_capacitor::largest_64_bit_prime, largest_prime);
    CHECK_EQUAL(prime_capacitor::largest_64_bit_prime, UINT64_MAX - 58);
    CHECK_EQUAL(PC_LARGEST_PRIME_U64, largest_prime);
    CHECK_EQUAL(prime_capacitor::maximum_table_limit, std::uint64_t{1} << 40);
    CHECK_EQUAL(PC_TABLE_MAX_LIMIT, std::uint64_t{1} << 40);

    expect_is_prime(largest_prime, true);
    expect_is_prime(second_largest_prime, true);
    expect_next(second_largest_prime, largest_prime);
    expect_previous(largest_prime, second_largest_prime);
    expect_next(largest_prime - 1, largest_prime);
    expect_next(second_largest_prime + 1, largest_prime);
    expect_previous(largest_prime - 1, second_largest_prime);
    for (std::uint64_t n = second_largest_prime + 1; n < largest_prime; ++n) {
        expect_is_prime(n, false);
    }

    // The next prime after the largest 64-bit prime is 2^64 + 13, which does
    // not fit in 64 bits. The loop counts down so that it cannot wrap.
    expect_next(largest_prime, std::nullopt);
    for (std::uint64_t n = UINT64_MAX; n > largest_prime; --n) {
        expect_is_prime(n, false);
        expect_next(n, std::nullopt);
        expect_previous(n, largest_prime);
    }
}

// ### Largest Gap Between 64-Bit Primes ###

void test_largest_gap() {
    CHECK_EQUAL(prime_capacitor::maximum_prime_gap, gap_length);

    expect_consecutive_primes(gap_start, gap_end);

    // From the middle of the gap and from both of its inner ends.
    const std::uint64_t inside[] = {gap_start + 1, gap_start + 2, gap_start + 30, gap_start + gap_length / 2,
                                    gap_end - 30,  gap_end - 2,   gap_end - 1};
    for (const std::uint64_t n : inside) {
        expect_next(n, gap_end);
        expect_previous(n, gap_start);
    }

    // No integer inside the gap is prime, and every search from inside the
    // gap finds its two ends.
    for (std::uint64_t n = gap_start + 1; n < gap_end; ++n) {
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n), false);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::strict), false);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime_fixed_base(n), false);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime_bounded_base(n), false);
        CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n), gap_end);
        CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n), gap_start);
    }
}

void run_tests() {
    test_smallest_integers();
    test_method_changes();
    test_powers_of_two();
    test_largest_prime();
    test_largest_gap();
}

} // namespace

int main() {
    return test_support::run("test-edge-values", run_tests);
}
