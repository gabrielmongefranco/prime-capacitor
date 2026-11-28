/*
This file is part of Prime Capacitor
search.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: The three operations: is prime, next prime, and previous prime. Each
         one uses a prime table below the table limit and a primality test above it.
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

#include "prime-capacitor/prime-capacitor.hpp"

#include "primality-tests.hpp"
#include "prime-table.hpp"
#include "small-tables.hpp"

namespace prime_capacitor {
namespace detail {
namespace {

// The number of trial primes that the searches try for each candidate. The
// searches test candidates in batches, which makes a Miller-Rabin test cheaper
// for them than for a single input, so they gain less from trial division.
constexpr std::size_t search_trial_divisor_count = short_trial_divisor_count;

[[noreturn]] void report_search_defect() {
    throw InternalError("Prime Capacitor searched past the largest gap between 64-bit primes without finding a prime. "
                        "This is a defect in the library. Please report it.");
}

} // namespace

std::optional<std::uint64_t> table_next_prime(const TableView& table, std::uint64_t n) noexcept {
    std::uint64_t byte_index = n / wheel_size;
    std::uint8_t bits = table.bytes[byte_index] & wheel.bits_above[n % wheel_size];
    while (bits == 0) {
        ++byte_index;
        if (byte_index == table.byte_count) {
            return std::nullopt;
        }
        bits = table.bytes[byte_index];
    }
    return byte_index * wheel_size + wheel.residues[wheel.lowest_bit_index[bits]];
}

std::uint64_t table_previous_prime(const TableView& table, std::uint64_t n) noexcept {
    std::uint64_t byte_index = n / wheel_size;
    // When n is the table limit, its byte lies just past the end of the table.
    std::uint8_t bits = 0;
    if (byte_index < table.byte_count) {
        bits = table.bytes[byte_index] & wheel.bits_below[n % wheel_size];
    }
    // The scan always ends, because byte 0 holds the prime 7 and n is at least 8.
    while (bits == 0) {
        --byte_index;
        bits = table.bytes[byte_index];
    }
    return byte_index * wheel_size + wheel.residues[wheel.highest_bit_index[bits]];
}

bool is_prime_with_table(const TableView& table, std::uint64_t n, Mode mode) noexcept {
    if (n < table.limit()) {
        return table_contains(table, n);
    }
    if ((n & 1u) == 0) {
        return false;
    }
    return is_large_odd_prime(n, mode);
}

// Both searches need a table whose limit is at least small_prime_limit, so that
// every candidate they test is large enough for is_large_odd_prime. The
// built-in table and every table larger than it meet this.

std::optional<std::uint64_t> search_next_prime(const TableView& table, std::uint64_t n, Mode mode) {
    if (n >= largest_64_bit_prime) {
        return std::nullopt;
    }
    // 2, 3, and 5 have no bit in the table.
    if (n < 5) {
        return n < 2 ? 2 : (n == 2 ? 3 : 5);
    }

    std::uint64_t start = n;
    if (n < table.limit()) {
        if (const std::optional<std::uint64_t> found = table_next_prime(table, n)) {
            return found;
        }
        // The table holds no prime above n, so continue just below its limit.
        start = table.limit() - 1;
    }

    // Step through the numbers not divisible by 2, 3, or 5. Collect the ones
    // that pass trial division into a batch and test each batch together.
    // A prime exists above n because n is below the largest 64-bit prime, so a
    // correct search returns before it reaches either end of the range below.
    std::uint64_t candidate = start + wheel.gap_to_next[start % wheel_size];
    for (;;) {
        std::uint64_t batch[search_batch_size];
        std::size_t count = 0;
        while (count < search_batch_size) {
            if (candidate > largest_64_bit_prime || candidate - n > maximum_prime_gap) {
                break;
            }
            if (!has_trial_divisor(candidate, search_trial_divisor_count)) {
                batch[count] = candidate;
                ++count;
            }
            candidate += wheel.gap_to_next[candidate % wheel_size];
        }

        const std::size_t first_prime = find_first_prime(batch, count, mode);
        if (first_prime < count) {
            return batch[first_prime];
        }
        if (count < search_batch_size) {
            // The whole range that can hold the next prime has been searched.
            report_search_defect();
        }
    }
}

std::optional<std::uint64_t> search_previous_prime(const TableView& table, std::uint64_t n, Mode mode) {
    if (n <= 2) {
        return std::nullopt;
    }
    // 2, 3, and 5 have no bit in the table.
    if (n < 8) {
        return n == 3 ? 2 : (n <= 5 ? 3 : 5);
    }
    if (n <= table.limit()) {
        return table_previous_prime(table, n);
    }

    // Step down through the numbers not divisible by 2, 3, or 5, in batches as
    // in the search for the next prime, until the search reaches the table.
    std::uint64_t candidate = n - wheel.gap_to_previous[n % wheel_size];
    for (;;) {
        std::uint64_t batch[search_batch_size];
        std::size_t count = 0;
        bool reached_table = false;
        while (count < search_batch_size) {
            if (candidate < table.limit()) {
                reached_table = true;
                break;
            }
            if (n - candidate > maximum_prime_gap) {
                break;
            }
            if (!has_trial_divisor(candidate, search_trial_divisor_count)) {
                batch[count] = candidate;
                ++count;
            }
            candidate -= wheel.gap_to_previous[candidate % wheel_size];
        }

        const std::size_t first_prime = find_first_prime(batch, count, mode);
        if (first_prime < count) {
            return batch[first_prime];
        }
        if (reached_table) {
            // No prime lies between the table and n, so the answer is the
            // largest prime in the table.
            return table_previous_prime(table, table.limit());
        }
        if (count < search_batch_size) {
            // The whole range that can hold the previous prime has been searched.
            report_search_defect();
        }
    }
}

} // namespace detail

bool is_prime(std::uint64_t n, Mode mode) noexcept {
    if (n < built_in_table_limit) {
        return detail::table_contains(detail::built_in_table(), n);
    }
    if ((n & 1u) == 0) {
        return false;
    }
    return detail::is_large_odd_prime(n, mode);
}

std::optional<std::uint64_t> next_prime(std::uint64_t n, Mode mode) {
    return detail::search_next_prime(detail::built_in_table(), n, mode);
}

std::optional<std::uint64_t> previous_prime(std::uint64_t n, Mode mode) {
    return detail::search_previous_prime(detail::built_in_table(), n, mode);
}

} // namespace prime_capacitor
