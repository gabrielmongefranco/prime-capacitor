/*
This file is part of Prime Capacitor
ecm-shared-setup.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-28
Last Modified: 2026-12-28
Summary: Measures the part of an elliptic curve that every curve rebuilds
         from nothing: the prime-power schedule of the first stage and the
         transform tables of the polynomial second stage. The fraction of a
         whole curve that those two take decides whether issue 90 is worth
         building.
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

/*
 * This program reads the library's internal headers, so it is built against
 * a build tree rather than against an installed package:
 *
 *   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
 *   cmake --build build --parallel
 *   g++ -std=c++17 -O2 -I include -I src \
 *       -o build/ecm-shared-setup \
 *       docs/research-notes/factor-evidence/ecm-shared-setup.cpp \
 *       build/libprime-capacitor.a -lpthread
 *   build/ecm-shared-setup
 *
 * It takes a few minutes, almost all of it in the whole-curve rows.
 */

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

#include "factor-finding.hpp"
#include "modular-context.hpp"
#include "polynomial-arithmetic.hpp"
#include "prime-table.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::detail::ModularContext;
using prime_capacitor::detail::OddPrimeGenerator;
using prime_capacitor::detail::PolynomialRing;
using prime_capacitor::detail::StageTwoKind;
using prime_capacitor::detail::Words;

double seconds_since(const std::chrono::steady_clock::time_point& start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

/// The schedule of the first stage: the primes up to b1 and the word-sized
/// products of their largest powers. run_stage_one walks exactly this, and
/// walks it again for every curve, every p - 1 run and every p + 1 run.
double schedule_seconds(std::uint64_t b1, std::uint64_t& multipliers) {
    const auto start = std::chrono::steady_clock::now();
    OddPrimeGenerator generator(3, b1);
    std::vector<std::uint64_t> primes;
    std::uint64_t count = 0;
    bool first_chunk = true;
    while (true) {
        generator.next(primes, 1024);
        if (first_chunk) {
            primes.insert(primes.begin(), 2);
            first_chunk = false;
        }
        if (primes.empty()) {
            break;
        }
        std::uint64_t product = 1;
        for (const std::uint64_t prime : primes) {
            std::uint64_t power = prime;
            while (power <= b1 / prime) {
                power *= prime;
            }
            if (product > ~std::uint64_t{0} / power) {
                ++count;
                product = 1;
            }
            product *= power;
        }
        if (product > 1) {
            ++count;
        }
    }
    multipliers = count;
    return seconds_since(start);
}

/// A prime of the given size, so that a curve always runs to the end and the
/// timing is of a whole curve rather than of a lucky one.
BigInteger prime_of(std::size_t bits) {
    return *prime_capacitor::previous_prime(BigInteger::power_of_two(bits) - BigInteger(1));
}

} // namespace

int main() {
    std::printf("Schedule of the first stage, rebuilt once per curve\n");
    std::printf("  %12s  %10s  %12s\n", "B1", "time (ms)", "multipliers");
    for (const std::uint64_t b1 : {std::uint64_t{11000}, std::uint64_t{250000}, std::uint64_t{3000000},
                                   std::uint64_t{11000000}, std::uint64_t{43000000}}) {
        std::uint64_t multipliers = 0;
        double best = 1e9;
        for (int round = 0; round < 3; ++round) {
            best = std::min(best, schedule_seconds(b1, multipliers));
        }
        std::printf("  %12llu  %10.3f  %12llu\n", static_cast<unsigned long long>(b1), best * 1000.0,
                    static_cast<unsigned long long>(multipliers));
    }

    std::printf("\nTransform tables of the polynomial second stage, rebuilt once per curve\n");
    std::printf("  %6s  %8s  %7s  %12s\n", "bits", "block", "primes", "time (ms)");
    for (const std::size_t bits : {std::size_t{256}, std::size_t{512}, std::size_t{1024}}) {
        const BigInteger n = prime_of(bits);
        const Words modulus(n.words().begin(), n.words().end());
        const ModularContext context(modulus);
        const auto plan = prime_capacitor::detail::polynomial_stage_two_plan(250000, 130000000, modulus.size());
        if (!plan) {
            continue;
        }
        std::size_t primes = 0;
        double best = 1e9;
        for (int round = 0; round < 3; ++round) {
            const auto start = std::chrono::steady_clock::now();
            const PolynomialRing ring(context.arithmetic(), plan->block_size + 1);
            best = std::min(best, seconds_since(start));
            primes = ring.prime_count();
        }
        std::printf("  %6zu  %8llu  %7zu  %12.3f\n", bits,
                    static_cast<unsigned long long>(plan->block_size), primes, best * 1000.0);
    }

    std::printf("\nOne whole curve, which is what the two above are a part of\n");
    std::printf("  %6s  %10s  %14s\n", "bits", "B1", "time (ms)");
    for (const std::size_t bits : {std::size_t{128}, std::size_t{256}, std::size_t{512}}) {
        const BigInteger n = prime_of(bits);
        const Words modulus(n.words().begin(), n.words().end());
        for (const std::pair<std::uint64_t, std::uint64_t>& row :
             {std::pair<std::uint64_t, std::uint64_t>{11000, 1900000},
              std::pair<std::uint64_t, std::uint64_t>{250000, 130000000}}) {
            const auto start = std::chrono::steady_clock::now();
            prime_capacitor::detail::ecm(modulus, row.first, row.second, 1, 6, StageTwoKind::automatic);
            std::printf("  %6zu  %10llu  %14.3f\n", bits, static_cast<unsigned long long>(row.first),
                        seconds_since(start) * 1000.0);
        }
    }
    return 0;
}
