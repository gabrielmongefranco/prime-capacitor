/*
This file is part of Prime Capacitor
storage.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Measures ways to store every prime below a limit: decimal text, a
         bitmap, gaps between primes, the Elias-Fano code, and coin-flip
         estimates. It can also write the bitmap and the gaps to files, so
         that tools/measure-storage.py can compress them.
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
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "prime-table.hpp"
#include "small-tables.hpp"

namespace {

using prime_capacitor::detail::sieve_prime_table;
using prime_capacitor::detail::wheel;
using prime_capacitor::detail::wheel_size;

// ### Configuration ###

// The largest limit this tool accepts: 10^11, whose bitmap takes 3.3 GB.
constexpr std::uint64_t maximum_limit = 100000000000u;

// The primes that the second coin-flip estimate also removes, after 2, 3, and 5.
constexpr std::uint32_t extra_wheel_primes[] = {7, 11, 13, 17, 19};

void print_usage() {
    std::cout << "Usage: prime-capacitor-storage --limit N [--output-folder PATH]\n"
                 "\n"
                 "Measures ways to store every prime below N, for N from 30 to 100,000,000,000.\n"
                 "With --output-folder, it also writes bitmap.bin (one bit for each number that\n"
                 "is not divisible by 2, 3, or 5) and half-gaps.bin (half of each gap between\n"
                 "consecutive primes from 7 up, one byte each) to that folder.\n"
                 "The results are printed as name=value lines, with sizes in bytes.\n";
}

/// The binary entropy of a share p, in bits: the fewest bits per symbol that
/// can store independent coin flips that come up 1 with probability p.
double binary_entropy(double p) {
    if (p <= 0.0 || p >= 1.0) {
        return 0.0;
    }
    return -p * std::log2(p) - (1.0 - p) * std::log2(1.0 - p);
}

unsigned decimal_digits(std::uint64_t value) {
    unsigned digits = 1;
    while (value >= 10) {
        value /= 10;
        ++digits;
    }
    return digits;
}

bool write_file(const std::string& path, const void* data, std::size_t size) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return static_cast<bool>(file);
}

} // namespace

int main(int argc, char** argv) {
    // ### Read The Command Line ###
    std::uint64_t limit = 0;
    std::string output_folder;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--help") {
            print_usage();
            return 0;
        }
        if ((argument == "--limit" || argument == "--output-folder") && index + 1 < argc) {
            const std::string value = argv[++index];
            if (argument == "--output-folder") {
                output_folder = value;
                continue;
            }
            if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos || value.size() > 12) {
                std::cerr << "The limit must be a whole number from 30 to 100,000,000,000.\n";
                return 2;
            }
            limit = std::strtoull(value.c_str(), nullptr, 10);
            continue;
        }
        std::cerr << "The option " << argument << " is not known or has no value. Run with --help to see the options.\n";
        return 2;
    }
    if (limit < 30 || limit > maximum_limit) {
        std::cerr << "Give a limit from 30 to 100,000,000,000 with --limit. Run with --help to see the options.\n";
        return 2;
    }

    // ### Build The Bitmap ###
    // The bitmap covers the numbers below byte_count * 30. Bits for numbers at
    // or above the limit are cleared, so the bitmap holds exactly the primes
    // below the limit.
    const std::size_t byte_count = static_cast<std::size_t>((limit + wheel_size - 1) / wheel_size);
    std::unique_ptr<std::uint8_t[]> bitmap;
    try {
        bitmap.reset(new std::uint8_t[byte_count]);
    } catch (const std::bad_alloc&) {
        std::cerr << "There is not enough memory for the bitmap. Use a smaller limit.\n";
        return 1;
    }
    sieve_prime_table(bitmap.get(), byte_count);
    for (unsigned bit = 0; bit < 8; ++bit) {
        const std::uint64_t value = std::uint64_t{byte_count - 1} * wheel_size + wheel.residues[bit];
        if (value >= limit) {
            bitmap[byte_count - 1] = static_cast<std::uint8_t>(bitmap[byte_count - 1] & ~(1u << bit));
        }
    }

    // ### Measure Each Format ###
    std::uint64_t prime_count = 3; // 2, 3, and 5 have no bit.
    std::uint64_t decimal_text_bytes = 3 * 2; // "2\n3\n5\n"
    std::uint64_t positions_without_extra = 0; // Numbers not divisible by 2 to 19.
    std::uint64_t primes_without_extra = 0;    // Primes above 19.
    std::vector<std::uint8_t> half_gaps;
    std::uint64_t previous_prime = 5;
    std::uint64_t largest_gap = 0;
    for (std::size_t index = 0; index < byte_count; ++index) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            const std::uint64_t value = std::uint64_t{index} * wheel_size + wheel.residues[bit];
            if (value >= limit) {
                continue;
            }
            bool divisible = false;
            for (const std::uint32_t prime : extra_wheel_primes) {
                divisible = divisible || (value % prime == 0 && value != prime);
            }
            const bool is_prime = ((bitmap[index] >> bit) & 1u) != 0;
            if (!divisible && value > 19) {
                ++positions_without_extra;
                primes_without_extra += is_prime ? 1 : 0;
            }
            if (!is_prime) {
                continue;
            }
            ++prime_count;
            decimal_text_bytes += decimal_digits(value) + 1;
            const std::uint64_t gap = value - previous_prime;
            largest_gap = gap > largest_gap ? gap : largest_gap;
            if (gap / 2 > 255) {
                std::cerr << "A gap between primes is too large to store in one byte. Use a smaller limit.\n";
                return 1;
            }
            half_gaps.push_back(static_cast<std::uint8_t>(gap / 2));
            previous_prime = value;
        }
    }

    std::uint64_t bitmap_ones = 0;
    for (std::size_t index = 0; index < byte_count; ++index) {
        for (std::uint8_t byte = bitmap[index]; byte != 0; byte = static_cast<std::uint8_t>(byte & (byte - 1))) {
            ++bitmap_ones;
        }
    }
    const double bitmap_bits = 8.0 * static_cast<double>(byte_count);
    const double coin_flip_bytes =
        bitmap_bits * binary_entropy(static_cast<double>(bitmap_ones) / bitmap_bits) / 8.0;
    const double coin_flip_extra_bytes =
        static_cast<double>(positions_without_extra) *
        binary_entropy(static_cast<double>(primes_without_extra) / static_cast<double>(positions_without_extra)) / 8.0;
    // Elias-Fano stores n values below u in n * (2 + ceil(log2(u / n))) bits.
    const double low_bits = std::ceil(std::log2(static_cast<double>(limit) / static_cast<double>(prime_count)));
    const double elias_fano_bytes = static_cast<double>(prime_count) * (2.0 + low_bits) / 8.0;

    // ### Report ###
    std::cout << "limit=" << limit << "\n"
              << "prime_count=" << prime_count << "\n"
              << "largest_gap=" << largest_gap << "\n"
              << "decimal_text=" << decimal_text_bytes << "\n"
              << "elias_fano_formula=" << static_cast<std::uint64_t>(std::ceil(elias_fano_bytes)) << "\n"
              << "bitmap=" << byte_count << "\n"
              << "half_gaps=" << half_gaps.size() << "\n"
              << "coin_flip_bitmap=" << static_cast<std::uint64_t>(std::ceil(coin_flip_bytes)) << "\n"
              << "coin_flip_without_7_to_19=" << static_cast<std::uint64_t>(std::ceil(coin_flip_extra_bytes)) << "\n";

    if (!output_folder.empty()) {
        if (!write_file(output_folder + "/bitmap.bin", bitmap.get(), byte_count) ||
            !write_file(output_folder + "/half-gaps.bin", half_gaps.data(), half_gaps.size())) {
            std::cerr << "Could not write the files to " << output_folder
                      << ". Check that the folder exists and can be written.\n";
            return 1;
        }
    }
    return 0;
}
