// This file is part of Prime Capacitor
// smoke-test.cpp
// Author(s): Gabriel Mongefranco
// Created: 2026-12-06
// Last Modified: 2026-12-06
// Summary: Checks that an installed copy of the library answers correctly
//          through its C++ interface, for small and for large numbers.
// Notes: See README file for documentation and full license information.
//
// Copyright © 2026 Gabriel Mongefranco
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program. If not, see <https://www.gnu.org/licenses/>.

#include <prime-capacitor/prime-capacitor.hpp>

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* description)
{
    std::printf("%s %s\n", condition ? "ok  " : "FAIL", description);
    if (!condition) {
        ++failures;
    }
}

} // namespace

// ### Run The Checks ###
int main()
{
    std::printf("Prime Capacitor %s\n", pc_version_string());
    check(std::string(pc_version_string()) == std::string(PRIME_CAPACITOR_EXPECTED_VERSION),
        "the library reports the version of the package it came from");

    check(prime_capacitor::is_prime(97), "97 is prime");
    check(!prime_capacitor::is_prime(91), "91 is not prime, because it is 7 times 13");
    check(prime_capacitor::next_prime(7) == 11, "the next prime after 7 is 11");
    check(prime_capacitor::previous_prime(7) == 5, "the previous prime before 7 is 5");
    check(prime_capacitor::count_primes(100) == 25, "there are 25 primes up to 100");
    check(prime_capacitor::nth_prime(1000) == 7919, "the 1,000th prime is 7,919");

    // 2^128 is far above the 64-bit path, so this exercises the large-number
    // arithmetic and the proof that the answer is prime.
    const auto two_to_the_128 = prime_capacitor::BigInteger::from_decimal(
        "340282366920938463463374607431768211456");
    const auto next = prime_capacitor::next_prime(two_to_the_128);
    check(next.to_decimal() == "340282366920938463463374607431768211507",
        "the next prime after 2^128 is 2^128 + 51");

    const auto factors = prime_capacitor::factor(600851475143ULL);
    check(factors.size() == 4 && factors.back().prime == 6857,
        "600851475143 is 71 times 839 times 1471 times 6857");

    std::printf("%s\n", failures == 0 ? "All checks passed." : "Some checks failed.");
    return failures == 0 ? 0 : 1;
}
