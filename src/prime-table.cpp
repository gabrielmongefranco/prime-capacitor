/*
This file is part of Prime Capacitor
prime-table.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-29
Summary: The prime table: the sieve that fills its bitmap, the built-in table,
         the PrimeTable class for a larger table that the caller owns, and
         the generator that lists the odd primes of a range in chunks.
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

#include "prime-table.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>
#include <vector>

namespace prime_capacitor {
namespace detail {
namespace {

// ### Sieve Configuration ###

// The sieve works through the bitmap in segments of this many bytes, so that
// the part being written stays in the processor cache.
constexpr std::size_t sieve_segment_bytes = std::size_t{1} << 17;

// The multiples of these primes are copied in from a repeating pattern instead
// of being cleared one bit at a time. In the bitmap, the multiples of a prime p
// repeat every p bytes, so the combined pattern repeats every 7 * 11 * 13 * 17
// bytes.
constexpr std::uint32_t pattern_primes[] = {7, 11, 13, 17};
constexpr std::size_t pattern_period = std::size_t{7} * 11 * 13 * 17;

// The position of 19 in the list of small primes: the first prime that is
// cleared bit by bit.
constexpr std::size_t first_sieving_prime_index = 7;
static_assert(small_prime_list.values[first_sieving_prime_index] == 19, "the pattern primes must end just before 19");

// ### Sieve ###

/// One prime and its position in the sieve.
///
/// The multiples of a prime p that have a bit are p * k for k not divisible by
/// 2, 3, or 5. Those k fall into 8 series, one for each wheel residue, and
/// within a series k grows by 30. The multiple then grows by 30 * p, which is
/// exactly p bytes, and it keeps the same bit. Each series is therefore one
/// loop that clears the same bit in every p-th byte.
struct SievingPrime {
    std::uint64_t next_byte[8]; // For each series, the index of the next byte to clear.
    std::uint8_t clear_mask[8]; // For each series, the mask that clears its bit.
    std::uint32_t prime;
};

/// Sets each series of a prime to its first multiple of at least prime^2.
/// Smaller multiples have a smaller prime factor, so an earlier prime or the
/// pattern clears them.
void start_at_square(SievingPrime& sieving_prime) noexcept {
    const std::uint64_t prime = sieving_prime.prime;
    for (std::size_t series = 0; series < 8; ++series) {
        // The smallest cofactor of at least prime that has this series' residue.
        const std::uint64_t cofactor = prime + (wheel.residues[series] + wheel_size - prime % wheel_size) % wheel_size;
        const std::uint64_t multiple = prime * cofactor;
        sieving_prime.next_byte[series] = multiple / wheel_size;
        sieving_prime.clear_mask[series] = static_cast<std::uint8_t>(~wheel.bit[multiple % wheel_size]);
    }
}

struct PresievePattern {
    std::uint8_t bytes[pattern_period];
};

/// Builds one period of the bitmap with every multiple of the pattern primes
/// cleared, including the pattern primes themselves.
PresievePattern make_presieve_pattern() noexcept {
    PresievePattern pattern;
    std::memset(pattern.bytes, 0xFF, sizeof(pattern.bytes));
    for (const std::uint32_t prime : pattern_primes) {
        for (std::size_t series = 0; series < 8; ++series) {
            const std::uint32_t multiple = prime * wheel.residues[series];
            const std::uint8_t clear_mask = static_cast<std::uint8_t>(~wheel.bit[multiple % wheel_size]);
            for (std::size_t index = multiple / wheel_size; index < pattern_period; index += prime) {
                pattern.bytes[index] &= clear_mask;
            }
        }
    }
    return pattern;
}

const PresievePattern& presieve_pattern() noexcept {
    static const PresievePattern pattern = make_presieve_pattern();
    return pattern;
}

/// Fills bytes[0 .. byte_count) with the prime table.
///
/// sieving_primes must hold, in ascending order, every prime from 19 up whose
/// square is below 30 * byte_count. Only the prime field needs to be set.
void run_sieve(std::uint8_t* bytes, std::size_t byte_count, SievingPrime* sieving_primes,
               std::size_t sieving_prime_count) noexcept {
    if (byte_count == 0) {
        return;
    }
    const PresievePattern& pattern = presieve_pattern();
    std::size_t started_count = 0;

    for (std::size_t segment_begin = 0; segment_begin < byte_count;) {
        const std::size_t segment_end = segment_begin + std::min(sieve_segment_bytes, byte_count - segment_begin);

        // Copy the pattern in, starting at the phase that this segment has.
        std::size_t pattern_offset = segment_begin % pattern_period;
        for (std::size_t position = segment_begin; position < segment_end;) {
            const std::size_t chunk = std::min(pattern_period - pattern_offset, segment_end - position);
            std::memcpy(bytes + position, pattern.bytes + pattern_offset, chunk);
            position += chunk;
            pattern_offset = 0;
        }

        // A prime joins the sieve in the segment that holds its square.
        const std::uint64_t segment_limit = std::uint64_t{segment_end} * wheel_size;
        while (started_count < sieving_prime_count) {
            const std::uint64_t prime = sieving_primes[started_count].prime;
            if (prime * prime >= segment_limit) {
                break;
            }
            start_at_square(sieving_primes[started_count]);
            ++started_count;
        }

        for (std::size_t i = 0; i < started_count; ++i) {
            SievingPrime& sieving_prime = sieving_primes[i];
            const std::uint64_t stride = sieving_prime.prime;
            for (std::size_t series = 0; series < 8; ++series) {
                const std::uint8_t clear_mask = sieving_prime.clear_mask[series];
                std::uint64_t index = sieving_prime.next_byte[series];
                for (; index < segment_end; index += stride) {
                    bytes[index] &= clear_mask;
                }
                sieving_prime.next_byte[series] = index;
            }
        }

        segment_begin = segment_end;
    }

    // The pattern cleared 7, 11, 13, and 17 as multiples of themselves, so put
    // them back. Byte 0 also holds the bit for 1, which is not prime.
    for (const std::uint32_t prime : pattern_primes) {
        bytes[0] |= wheel.bit[prime];
    }
    bytes[0] &= static_cast<std::uint8_t>(~wheel.bit[1]);
}

/// The number of primes from 19 up, taken from the small prime list, whose
/// square is below limit.
constexpr std::size_t count_small_sieving_primes(std::uint64_t limit) noexcept {
    std::size_t count = 0;
    for (std::size_t index = first_sieving_prime_index; index < small_prime_count; ++index) {
        const std::uint64_t prime = small_prime_list.values[index];
        if (prime * prime >= limit) {
            break;
        }
        ++count;
    }
    return count;
}

// ### Built-In Table ###

constexpr std::uint64_t built_in_limit = std::uint64_t{built_in_table_byte_count} * wheel_size;
static_assert(built_in_limit == built_in_table_limit, "the public limit must match the built-in table size");

constexpr std::size_t built_in_sieving_prime_count = count_small_sieving_primes(built_in_limit);

// The small prime list must reach the square root of the built-in limit.
static_assert(std::uint64_t{small_prime_limit} * small_prime_limit >= built_in_limit,
              "the small prime list is too short to sieve the built-in table");

/// The built-in table, held in static storage so that building it allocates nothing.
struct BuiltInTable {
    std::uint8_t bytes[built_in_table_byte_count];

    BuiltInTable() noexcept {
        SievingPrime sieving_primes[built_in_sieving_prime_count];
        for (std::size_t i = 0; i < built_in_sieving_prime_count; ++i) {
            sieving_primes[i].prime = small_prime_list.values[first_sieving_prime_index + i];
        }
        run_sieve(bytes, built_in_table_byte_count, sieving_primes, built_in_sieving_prime_count);
    }
};

} // namespace

TableView built_in_table() noexcept {
    static const BuiltInTable table;
    return TableView{table.bytes, built_in_table_byte_count};
}

void sieve_prime_table(std::uint8_t* bytes, std::size_t byte_count) {
    const std::uint64_t limit = std::uint64_t{byte_count} * wheel_size;

    // Collect the primes from 19 up whose square is below the limit. They come
    // from the built-in table, which holds every prime that a table up to the
    // maximum limit needs.
    const TableView source = built_in_table();
    std::vector<SievingPrime> sieving_primes;
    std::uint64_t prime = small_prime_list.values[first_sieving_prime_index];
    while (prime * prime < limit) {
        SievingPrime sieving_prime{};
        sieving_prime.prime = static_cast<std::uint32_t>(prime);
        sieving_primes.push_back(sieving_prime);

        const std::optional<std::uint64_t> next = table_next_prime(source, prime);
        if (!next) {
            // Reached only for a limit above the square of the built-in table
            // limit, which is larger than the maximum table limit.
            throw InternalError("Prime Capacitor ran out of primes while building a prime table. "
                                "This is a defect in the library. Please report it.");
        }
        prime = *next;
    }

    run_sieve(bytes, byte_count, sieving_primes.data(), sieving_primes.size());
}

// ### Odd Prime Generator ###

OddPrimeGenerator::OddPrimeGenerator(std::uint64_t first, std::uint64_t last) : last_(last) {
    if (last >= odd_prime_generator_limit) {
        throw std::invalid_argument("The odd prime generator accepts a last value below 1,099,540,988,100 only. "
                                    "Use a smaller last value.");
    }
    // The smallest odd prime is 3, and every number that is listed is odd.
    const std::uint64_t first_odd = std::max<std::uint64_t>(first, 3) | 1u;
    next_segment_low_ = first_odd;
    if (first_odd > last) {
        return; // The range holds no odd number, so sieve_next_segment finds no segment.
    }

    // Every odd prime whose square is at most last is below the built-in table
    // limit, because last is below the square of that limit.
    const TableView table = built_in_table();
    for (std::uint64_t candidate = 3; candidate * candidate <= last; candidate += 2) {
        if (table_contains(table, candidate)) {
            sieving_primes_.push_back(static_cast<std::uint32_t>(candidate));
        }
    }
    const std::uint64_t odd_count = (last - first_odd) / 2 + 1;
    composite_.resize(static_cast<std::size_t>(std::min<std::uint64_t>(odd_count, segment_odd_numbers)));
}

bool OddPrimeGenerator::sieve_next_segment() {
    if (next_segment_low_ > last_) {
        return false;
    }
    segment_low_ = next_segment_low_;
    const std::uint64_t remaining = (last_ - segment_low_) / 2 + 1;
    segment_length_ = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, composite_.size()));
    const std::uint64_t segment_high = segment_low_ + 2 * (std::uint64_t{segment_length_} - 1);

    std::fill(composite_.begin(), composite_.begin() + static_cast<std::ptrdiff_t>(segment_length_), std::uint8_t{0});
    for (const std::uint32_t prime : sieving_primes_) {
        if (std::uint64_t{prime} * prime > segment_high) {
            break;
        }
        mark_odd_multiples(composite_.data(), segment_low_, segment_length_, prime);
    }

    next_segment_low_ = segment_high + 2;
    scan_index_ = 0;
    return true;
}

bool OddPrimeGenerator::next(std::vector<std::uint64_t>& chunk, std::size_t max_count) {
    chunk.clear();
    while (chunk.size() < max_count) {
        if (scan_index_ == segment_length_ && !sieve_next_segment()) {
            break;
        }
        for (; scan_index_ < segment_length_ && chunk.size() < max_count; ++scan_index_) {
            if (composite_[scan_index_] == 0) {
                chunk.push_back(segment_low_ + 2 * std::uint64_t{scan_index_});
            }
        }
    }
    return !chunk.empty();
}

} // namespace detail

// ### PrimeTable Class ###

namespace {

/// Returns the caller's table when it is larger than the built-in table, and
/// the built-in table otherwise. The larger one answers more inputs by lookup.
detail::TableView larger_table(const std::uint8_t* bytes, std::size_t byte_count) noexcept {
    if (byte_count > detail::built_in_table_byte_count) {
        return detail::TableView{bytes, byte_count};
    }
    return detail::built_in_table();
}

} // namespace

PrimeTable::PrimeTable(std::uint64_t limit) {
    if (limit > maximum_table_limit) {
        throw std::length_error("The table limit is above the maximum of 1,099,511,627,776 (2^40). Use a smaller limit.");
    }
    const std::uint64_t byte_count = limit / detail::wheel_size + (limit % detail::wheel_size != 0 ? 1 : 0);
    if (byte_count > std::numeric_limits<std::size_t>::max()) {
        throw std::length_error("The table limit is too large for this computer's address space. Use a smaller limit.");
    }
    if (byte_count != 0) {
        bytes_.reset(new std::uint8_t[static_cast<std::size_t>(byte_count)]);
        detail::sieve_prime_table(bytes_.get(), static_cast<std::size_t>(byte_count));
    }
    byte_count_ = static_cast<std::size_t>(byte_count);
}

PrimeTable::~PrimeTable() = default;

PrimeTable::PrimeTable(PrimeTable&& other) noexcept
    : bytes_(std::move(other.bytes_)), byte_count_(std::exchange(other.byte_count_, 0)) {}

PrimeTable& PrimeTable::operator=(PrimeTable&& other) noexcept {
    if (this != &other) {
        bytes_ = std::move(other.bytes_);
        byte_count_ = std::exchange(other.byte_count_, 0);
    }
    return *this;
}

std::uint64_t PrimeTable::limit() const noexcept {
    return std::uint64_t{byte_count_} * detail::wheel_size;
}

std::size_t PrimeTable::size_in_bytes() const noexcept {
    return byte_count_;
}

bool PrimeTable::is_prime(std::uint64_t n) const noexcept {
    return detail::is_prime_with_table(larger_table(bytes_.get(), byte_count_), n, Mode::standard);
}

std::optional<std::uint64_t> PrimeTable::next_prime(std::uint64_t n) const {
    return detail::search_next_prime(larger_table(bytes_.get(), byte_count_), n, Mode::standard);
}

std::optional<std::uint64_t> PrimeTable::previous_prime(std::uint64_t n) const {
    return detail::search_previous_prime(larger_table(bytes_.get(), byte_count_), n, Mode::standard);
}

} // namespace prime_capacitor
