/* This file is part of Prime Capacitor
 * smoke-test-c-interface.c
 * Author(s): Gabriel Mongefranco
 * Created: 2026-12-06
 * Last Modified: 2026-12-06
 * Summary: Checks that a C program can link an installed copy of the library
 *          and get correct answers through the C interface.
 * Notes: See README file for documentation and full license information.
 *
 * Copyright © 2026 Gabriel Mongefranco
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include <prime-capacitor/prime-capacitor.h>

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(int condition, const char *description)
{
    printf("%s %s\n", condition ? "ok  " : "FAIL", description);
    if (!condition) {
        ++failures;
    }
}

/*** Run The Checks ***/
int main(void)
{
    uint64_t result = 0;
    pc_prime_factor factors[PC_MAX_PRIME_FACTORS_U64];
    size_t count = 0;

    printf("Prime Capacitor %s\n", pc_version_string());
    check(strcmp(pc_version_string(), PRIME_CAPACITOR_EXPECTED_VERSION) == 0,
        "the library reports the version of the package it came from");

    check(pc_is_prime_u64(97), "97 is prime");
    check(!pc_is_prime_u64(91), "91 is not prime, because it is 7 times 13");
    check(pc_next_prime_u64(7, &result) == PC_OK && result == 11, "the next prime after 7 is 11");
    check(pc_count_primes_u64(100, &result) == PC_OK && result == 25, "there are 25 primes up to 100");

    check(pc_factor_u64(360, factors, PC_MAX_PRIME_FACTORS_U64, &count) == PC_OK && count == 3
            && factors[0].prime == 2 && factors[0].exponent == 3
            && factors[1].prime == 3 && factors[1].exponent == 2
            && factors[2].prime == 5 && factors[2].exponent == 1,
        "360 is 2^3 times 3^2 times 5");

    printf("%s\n", failures == 0 ? "All checks passed." : "Some checks failed.");
    return failures == 0 ? 0 : 1;
}
