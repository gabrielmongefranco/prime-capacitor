/* This file is part of Prime Capacitor
 * smoke-test-c-interface.c
 * Author(s): Gabriel Mongefranco
 * Created: 2026-12-06
 * Last Modified: 2026-12-27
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

/* What one part of a factorization was, for the certified-order check. */
struct part_note {
    size_t parts;
    pc_part_status status;
};

static int note_part(const char *digits, size_t digit_count, uint32_t exponent, pc_part_status status,
    void *user_data)
{
    struct part_note *note = (struct part_note *)user_data;
    (void)digits;
    (void)digit_count;
    (void)exponent;
    ++note->parts;
    note->status = status;
    return 0;
}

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

    /*
     * A certified order, which a C caller builds through its own type. The
     * base has order q modulo p = q * q + q + 1, and p is below (q + 1)^2, so
     * p has no room for two primes that are 1 more than a multiple of q. With
     * the search off and no proof allowed, nothing else here can prove p
     * prime.
     */
    {
        static const char p[] = "1208925823378257479512657";
        static const char base[] = "514519148785336698796061";
        static const char q[] = "1099511629487";
        const char *q_primes[1];
        pc_certified_orders *orders = NULL;
        pc_factor_options options;
        struct part_note note;

        q_primes[0] = q;
        note.parts = 0;
        note.status = PC_PART_UNKNOWN;
        pc_factor_options_default(&options);
        options.search_digits = 0;
        options.maximum_proof_bits = 0;
        check(pc_certified_orders_create(&orders) == PC_OK
                && pc_certified_orders_add(orders, base, strlen(base), q, strlen(q), q_primes, NULL, 1) == PC_OK
                && pc_certified_orders_count(orders) == 1,
            "a C program can build a list of certified orders");
        options.certified_orders = orders;
        check(pc_factor_decimal(p, strlen(p), 128, &options, note_part, &note) == PC_OK
                && note.parts == 1 && note.status == PC_PART_PRIME,
            "the certified order proves the part prime");
        pc_certified_orders_destroy(orders);
    }

    printf("%s\n", failures == 0 ? "All checks passed." : "Some checks failed.");
    return failures == 0 ? 0 : 1;
}
