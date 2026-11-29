/*
This file is part of Prime Capacitor
small-tables.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-29
Summary: Small lookup tables that the compiler computes while it builds the
         library: the primes below 4,096, the constants for trial division,
         and the layout of the prime table bitmap.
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

#ifndef PRIME_CAPACITOR_SMALL_TABLES_HPP
#define PRIME_CAPACITOR_SMALL_TABLES_HPP

#include <cstddef>
#include <cstdint>

#include "montgomery.hpp"

namespace prime_capacitor::detail {

// Every table in this file is computed from first principles instead of typed
// in, so none of them can contain a mistyped number.

// ### Primes Below 4,096 ###

/// Every integer below this limit has an entry in the small prime tables.
///
/// The limit must be above every base that the bounded-base test uses for a
/// 64-bit input: at most 1,967 for inputs of 3,000 and above, and at most 138
/// below that. The limit must also be above every trial divisor, so that
/// an input of at least this size is never equal to one of them.
inline constexpr std::uint32_t small_prime_limit = 4096;

struct SmallPrimeFlags {
    bool is_prime[small_prime_limit];
    std::size_t count; // The number of primes below small_prime_limit.
};

/// Marks the primes below small_prime_limit with the sieve of Eratosthenes.
constexpr SmallPrimeFlags make_small_prime_flags() noexcept {
    SmallPrimeFlags flags{};
    for (std::uint32_t n = 2; n < small_prime_limit; ++n) {
        flags.is_prime[n] = true;
    }
    for (std::uint32_t n = 2; n * n < small_prime_limit; ++n) {
        if (!flags.is_prime[n]) {
            continue;
        }
        for (std::uint32_t multiple = n * n; multiple < small_prime_limit; multiple += n) {
            flags.is_prime[multiple] = false;
        }
    }
    for (std::uint32_t n = 2; n < small_prime_limit; ++n) {
        if (flags.is_prime[n]) {
            ++flags.count;
        }
    }
    return flags;
}

inline constexpr SmallPrimeFlags small_prime_flags = make_small_prime_flags();
inline constexpr std::size_t small_prime_count = small_prime_flags.count;

struct SmallPrimeList {
    std::uint32_t values[small_prime_count]; // Ascending: 2, 3, 5, ...
};

constexpr SmallPrimeList make_small_prime_list() noexcept {
    SmallPrimeList list{};
    std::size_t next = 0;
    for (std::uint32_t n = 2; n < small_prime_limit; ++n) {
        if (small_prime_flags.is_prime[n]) {
            list.values[next] = n;
            ++next;
        }
    }
    return list;
}

inline constexpr SmallPrimeList small_prime_list = make_small_prime_list();

// There are 564 primes below 4,096 and the largest is 4,093. Comparing the
// computed table with these published values guards against a sieve defect.
static_assert(small_prime_count == 564, "the small prime sieve found the wrong number of primes");
static_assert(small_prime_list.values[small_prime_count - 1] == 4093, "the small prime sieve is wrong");

// ### Trial Division ###

/// One odd prime prepared for a divisibility test that needs no division.
struct TrialDivisor {
    std::uint64_t inverse;          // The inverse of the prime modulo 2^64.
    std::uint64_t largest_quotient; // The largest q for which prime * q fits in 64 bits.
};

/// Returns true when n is divisible by the prime behind the divisor.
///
/// Multiplying by the inverse is a one-to-one mapping of the 64-bit numbers.
/// It maps each multiple prime * q to q, so the multiples are exactly the
/// numbers that land at or below the largest quotient.
constexpr bool is_divisible(std::uint64_t n, const TrialDivisor& divisor) noexcept {
    return n * divisor.inverse <= divisor.largest_quotient;
}

constexpr TrialDivisor make_trial_divisor(std::uint64_t odd_prime) noexcept {
    return TrialDivisor{inverse_modulo_2_to_64(odd_prime), UINT64_MAX / odd_prime};
}

inline constexpr TrialDivisor trial_divisor_3 = make_trial_divisor(3);
inline constexpr TrialDivisor trial_divisor_5 = make_trial_divisor(5);

/// The number of primes, starting at 7, that trial division can try before a
/// Miller-Rabin test. The primes are tried in blocks, so the counts must be
/// multiples of trial_divisor_block.
///
/// Each extra prime costs about one multiplication and saves a Miller-Rabin
/// test for one input in every "prime" inputs. A test costs more for a larger
/// input, so larger inputs try more primes.
inline constexpr std::size_t trial_divisor_count = 96;
inline constexpr std::size_t short_trial_divisor_count = 48;
inline constexpr std::size_t trial_divisor_block = 8;
static_assert(trial_divisor_count % trial_divisor_block == 0, "trial division works in whole blocks");
static_assert(short_trial_divisor_count % trial_divisor_block == 0, "trial division works in whole blocks");

/// Inputs below this value use the short list of trial primes.
inline constexpr std::uint64_t long_trial_division_start = std::uint64_t{1} << 40;

/// The number of trial primes to try for n when a single number is tested.
constexpr std::size_t trial_divisor_count_for(std::uint64_t n) noexcept {
    return n < long_trial_division_start ? short_trial_divisor_count : trial_divisor_count;
}

/// The position of 7 in the list of small primes, after 2, 3, and 5.
inline constexpr std::size_t first_trial_prime_index = 3;
static_assert(first_trial_prime_index + trial_divisor_count <= small_prime_count,
              "trial division needs more primes than the small prime list holds");

struct TrialDivisorTable {
    TrialDivisor divisors[trial_divisor_count]; // For the primes 7, 11, 13, ...
};

constexpr TrialDivisorTable make_trial_divisor_table() noexcept {
    TrialDivisorTable table{};
    for (std::size_t i = 0; i < trial_divisor_count; ++i) {
        table.divisors[i] = make_trial_divisor(small_prime_list.values[first_trial_prime_index + i]);
    }
    return table;
}

inline constexpr TrialDivisorTable trial_divisor_table = make_trial_divisor_table();

/// Returns true when n is divisible by one of the first count trial primes,
/// which start at 7. count must be a multiple of trial_divisor_block and at
/// most trial_divisor_count.
///
/// n must be at least small_prime_limit, so that n is never one of the trial
/// primes itself and a divisor always means that n is composite.
inline bool has_trial_divisor(std::uint64_t n, std::size_t count) noexcept {
    const TrialDivisor* divisors = trial_divisor_table.divisors;
    for (std::size_t block = 0; block < count; block += trial_divisor_block) {
        // The whole block is tested without branching, because one hard-to-predict
        // branch per prime would cost more than the multiplications it saves.
        unsigned found = 0;
        for (std::size_t i = 0; i < trial_divisor_block; ++i) {
            found |= static_cast<unsigned>(is_divisible(n, divisors[block + i]));
        }
        if (found != 0) {
            return true;
        }
    }
    return false;
}

// ### Prime Table Layout ###

// The prime table stores one byte for every 30 integers. Bit i of byte b stands
// for the number 30 * b + wheel.residues[i], where the residues are the 8
// numbers below 30 that are not divisible by 2, 3, or 5.

inline constexpr std::uint32_t wheel_size = 30;

struct WheelTables {
    std::uint8_t residues[8];                // 1, 7, 11, 13, 17, 19, 23, 29
    std::uint8_t bit[wheel_size];            // The bit for a residue, or 0 when it has no bit.
    std::uint8_t bits_above[wheel_size];     // The bits whose residue is greater than the index.
    std::uint8_t bits_below[wheel_size];     // The bits whose residue is less than the index.
    std::uint8_t gap_to_next[wheel_size];    // Distance from a residue up to the next number that has a bit.
    std::uint8_t gap_to_previous[wheel_size]; // Distance from a residue down to the previous number that has a bit.
    std::uint8_t lowest_bit_index[256];      // Index of the lowest set bit of a byte. Unused for 0.
    std::uint8_t highest_bit_index[256];     // Index of the highest set bit of a byte. Unused for 0.
};

constexpr bool has_wheel_bit(std::uint32_t residue) noexcept {
    return residue % 2 != 0 && residue % 3 != 0 && residue % 5 != 0;
}

constexpr WheelTables make_wheel_tables() noexcept {
    WheelTables tables{};

    std::uint32_t next_index = 0;
    for (std::uint32_t residue = 0; residue < wheel_size; ++residue) {
        if (has_wheel_bit(residue)) {
            tables.residues[next_index] = static_cast<std::uint8_t>(residue);
            tables.bit[residue] = static_cast<std::uint8_t>(1u << next_index);
            ++next_index;
        }
    }

    for (std::uint32_t residue = 0; residue < wheel_size; ++residue) {
        std::uint32_t above = 0;
        std::uint32_t below = 0;
        for (std::uint32_t other = 0; other < wheel_size; ++other) {
            if (other > residue) {
                above |= tables.bit[other];
            }
            if (other < residue) {
                below |= tables.bit[other];
            }
        }
        tables.bits_above[residue] = static_cast<std::uint8_t>(above);
        tables.bits_below[residue] = static_cast<std::uint8_t>(below);

        std::uint32_t gap = 1;
        while (!has_wheel_bit((residue + gap) % wheel_size)) {
            ++gap;
        }
        tables.gap_to_next[residue] = static_cast<std::uint8_t>(gap);

        gap = 1;
        while (!has_wheel_bit((residue + wheel_size - gap) % wheel_size)) {
            ++gap;
        }
        tables.gap_to_previous[residue] = static_cast<std::uint8_t>(gap);
    }

    for (std::uint32_t byte = 1; byte < 256; ++byte) {
        std::uint32_t lowest = 0;
        while (((byte >> lowest) & 1u) == 0) {
            ++lowest;
        }
        std::uint32_t highest = 7;
        while (((byte >> highest) & 1u) == 0) {
            --highest;
        }
        tables.lowest_bit_index[byte] = static_cast<std::uint8_t>(lowest);
        tables.highest_bit_index[byte] = static_cast<std::uint8_t>(highest);
    }

    return tables;
}

inline constexpr WheelTables wheel = make_wheel_tables();

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_SMALL_TABLES_HPP
