/*
This file is part of Prime Capacitor
prime-table.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Internal interface of the prime table: the bitmap layout, lookups and
         scans in a table, the built-in table, and the sieve that fills a table.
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

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_PRIME_TABLE_HPP
