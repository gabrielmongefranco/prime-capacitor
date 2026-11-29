/*
This file is part of Prime Capacitor
prime-table.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-29
Summary: Internal interface of the prime table: the bitmap layout, lookups and
         scans in a table, the built-in table, the sieve that fills a table,
         and the generator that lists the odd primes of a range in chunks.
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

#ifndef PRIME_CAPACITOR_PRIME_TABLE_HPP
#define PRIME_CAPACITOR_PRIME_TABLE_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "small-tables.hpp"

namespace prime_capacitor::detail {

/// A read-only prime table: one byte for every 30 integers, covering the
/// integers below 30 * byte_count. A view does not own the bytes. A view with
/// no bytes is valid and covers nothing.
struct TableView {
    const std::uint8_t* bytes = nullptr;
    std::size_t byte_count = 0;

    /// The table limit: every integer below it has an entry.
    std::uint64_t limit() const noexcept { return std::uint64_t{byte_count} * wheel_size; }
};

/// The number of bytes of the built-in table: enough for a table limit of 2^20.
inline constexpr std::size_t built_in_table_byte_count = ((std::size_t{1} << 20) + wheel_size - 1) / wheel_size;

/// Returns the built-in table. The first call builds it in memory, and the
/// language guarantees that concurrent first calls build it only once. Building
/// allocates no memory, so the call cannot fail.
TableView built_in_table() noexcept;

/// Fills bytes[0 .. byte_count) with the prime table for the integers below
/// 30 * byte_count. Throws std::bad_alloc when its working memory cannot be
/// allocated.
void sieve_prime_table(std::uint8_t* bytes, std::size_t byte_count);

/// Looks up n in a table. n must be below table.limit().
inline bool table_contains(const TableView& table, std::uint64_t n) noexcept {
    // 2, 3, and 5 have no bit in the table, so the smallest numbers use the
    // small prime flags instead.
    if (n < wheel_size) {
        return small_prime_flags.is_prime[n];
    }
    const std::uint64_t byte_index = n / wheel_size;
    const std::uint64_t residue = n % wheel_size;
    return (table.bytes[byte_index] & wheel.bit[residue]) != 0;
}

/// The smallest prime in the table that is greater than n, or no value when the
/// table holds none. n must be at least 5 and below table.limit().
std::optional<std::uint64_t> table_next_prime(const TableView& table, std::uint64_t n) noexcept;

/// The largest prime in the table that is less than n. n must be at least 8 and
/// at most table.limit(), so the table always holds the prime 7 below n.
std::uint64_t table_previous_prime(const TableView& table, std::uint64_t n) noexcept;

/// The searches behind the public functions. They scan the table while the
/// search stays below its limit and test candidates one by one above it.
std::optional<std::uint64_t> search_next_prime(const TableView& table, std::uint64_t n, Mode mode);
std::optional<std::uint64_t> search_previous_prime(const TableView& table, std::uint64_t n, Mode mode);

/// Is prime with a given table: a lookup below the table limit and a test above it.
bool is_prime_with_table(const TableView& table, std::uint64_t n, Mode mode) noexcept;

/// Marks the odd multiples of an odd prime p that are at least p^2 in one
/// segment of odd numbers, where composite[i] stands for segment_low + 2i for
/// every i below length. segment_low must be odd, length at least 1, and p^2
/// at most segment_low + 2 * (length - 1). The arithmetic never overflows,
/// even for a segment that ends just below 2^64.
inline void mark_odd_multiples(std::uint8_t* composite, std::uint64_t segment_low, std::uint64_t length,
                               std::uint64_t p) noexcept {
    const std::uint64_t segment_high = segment_low + 2 * (length - 1);
    const std::uint64_t p_squared = p * p;
    // The first odd multiple of p that is at least segment_low and p^2.
    std::uint64_t multiple;
    if (p_squared >= segment_low) {
        multiple = p_squared;
    } else {
        multiple = segment_low / p * p;
        if (multiple < segment_low) {
            if (multiple > segment_high - p) {
                return; // No multiple of p lies in this segment.
            }
            multiple += p;
        }
        if ((multiple & 1u) == 0) {
            if (multiple > segment_high - p) {
                return;
            }
            multiple += p;
        }
    }
    for (std::uint64_t index = (multiple - segment_low) / 2; index < length; index += p) {
        composite[static_cast<std::size_t>(index)] = 1;
    }
}

/// OddPrimeGenerator accepts a last value below this: the square of the
/// built-in table limit, about 1.1 * 10^12. Its sieving primes come from the
/// built-in table, which holds every prime below that square's root.
inline constexpr std::uint64_t odd_prime_generator_limit = built_in_table_limit * built_in_table_limit;

/// Lists every odd prime from first to last, both included, in ascending
/// order, a chunk at a time.
///
/// It sieves one segment of at most segment_odd_numbers odd numbers at a
/// time, with one byte for each odd number, so its memory stays near 1 MB
/// however long the range is. Every value is a 64-bit integer, so the
/// generator gives the same primes on 32-bit and 64-bit systems.
class OddPrimeGenerator {
public:
    /// The most odd numbers that one segment of the sieve holds.
    static constexpr std::size_t segment_odd_numbers = std::size_t{1} << 20;

    /// Prepares to list the odd primes from first to last. 2 is never listed,
    /// and a range with first above last lists nothing. Throws
    /// std::invalid_argument when last is odd_prime_generator_limit or more,
    /// and std::bad_alloc when the working memory cannot be allocated.
    OddPrimeGenerator(std::uint64_t first, std::uint64_t last);

    /// Replaces the contents of chunk with the next primes of the range, at
    /// most max_count of them, which must be at least 1. Returns false, with
    /// chunk empty, once every prime of the range has been listed. Throws
    /// std::bad_alloc when chunk cannot grow.
    bool next(std::vector<std::uint64_t>& chunk, std::size_t max_count);

private:
    /// Sieves the next segment of the range. Returns false when none is left.
    bool sieve_next_segment();

    std::vector<std::uint32_t> sieving_primes_; // The odd primes whose square is at most last_.
    std::vector<std::uint8_t> composite_;       // composite_[i] is 1 when segment_low_ + 2i is composite.
    std::uint64_t last_;
    std::uint64_t next_segment_low_; // The first odd number of the next segment.
    std::uint64_t segment_low_ = 0;
    std::size_t segment_length_ = 0;
    std::size_t scan_index_ = 0; // The next entry of the segment to read.
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_PRIME_TABLE_HPP
