/*
This file is part of Prime Capacitor
test-c-interface.c
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Tests the C interface from a program written in C99, which also
         proves that the public header is valid C: every function, every
         status value, the version text, and the handling of null pointers.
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

#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "prime-capacitor/prime-capacitor.h"

/* ### Checks ### */

static unsigned long check_count = 0;
static unsigned long failure_count = 0;

/* Counts one check and prints where it failed when the condition is false. */
static void check_true(bool condition, const char *expression, const char *file, int line) {
    ++check_count;
    if (!condition) {
        ++failure_count;
        fprintf(stderr, "%s:%d: Check failed: %s is false, but it must be true.\n", file, line, expression);
    }
}

/* Counts one check and prints both numbers when they differ. */
static void check_equal(uint64_t actual, uint64_t expected, const char *expression, const char *file, int line) {
    ++check_count;
    if (actual != expected) {
        ++failure_count;
        fprintf(stderr, "%s:%d: Check failed: %s gave %" PRIu64 ", but the expected value is %" PRIu64 ".\n", file, line,
                expression, actual, expected);
    }
}

#define CHECK(condition) check_true((condition), #condition, __FILE__, __LINE__)
#define CHECK_EQUAL(actual, expected) check_equal((uint64_t)(actual), (uint64_t)(expected), #actual, __FILE__, __LINE__)

/* ### Known Values ### */

/*
 * The C searches must leave the result variable alone when they have no
 * result. The variable holds this value before each search.
 */
#define UNTOUCHED UINT64_C(0x0123456789ABCDEF)

#define SECOND_LARGEST_PRIME UINT64_C(18446744073709551533)
#define PRIME_ABOVE_TWO_TO_32 UINT64_C(4294967311)
#define PRIME_BELOW_TWO_TO_32 UINT64_C(4294967291)

/* A status value that the library does not use. */
#define UNKNOWN_STATUS ((pc_status)7)

typedef pc_status (*search_function)(uint64_t n, uint64_t *result);

/* ### Version And Status Text ### */

static void test_version(void) {
    char expected[64];
    const int length = snprintf(expected, sizeof(expected), "%d.%d.%d", PRIME_CAPACITOR_VERSION_MAJOR,
                                PRIME_CAPACITOR_VERSION_MINOR, PRIME_CAPACITOR_VERSION_PATCH);
    CHECK(length > 0 && (size_t)length < sizeof(expected));
    CHECK(pc_version_string() != NULL);
    if (pc_version_string() != NULL) {
        CHECK(strcmp(pc_version_string(), expected) == 0);
    }
    /* The text is owned by the library, so every call returns the same text. */
    CHECK(pc_version_string() == pc_version_string());
}

static void test_status_values(void) {
    /* Other languages call the library with these numbers, so they must not change. */
    CHECK_EQUAL(PC_OK, 0);
    CHECK_EQUAL(PC_NO_RESULT, 1);
    CHECK_EQUAL(PC_INVALID_ARGUMENT, 2);
    CHECK_EQUAL(PC_LIMIT_TOO_LARGE, 3);
    CHECK_EQUAL(PC_OUT_OF_MEMORY, 4);
    CHECK_EQUAL(PC_INTERNAL_ERROR, 5);

    const pc_status statuses[] = {PC_OK,           PC_NO_RESULT,      PC_INVALID_ARGUMENT, PC_LIMIT_TOO_LARGE,
                                  PC_OUT_OF_MEMORY, PC_INTERNAL_ERROR, UNKNOWN_STATUS};
    const size_t status_count = sizeof(statuses) / sizeof(statuses[0]);
    for (size_t i = 0; i < status_count; ++i) {
        const char *message = pc_status_message(statuses[i]);
        CHECK(message != NULL);
        if (message == NULL) {
            continue;
        }
        /* Each message is a sentence: it has several words and ends with a period. */
        CHECK(strlen(message) > 10);
        CHECK(message[strlen(message) - 1] == '.');
        /* Each status has its own message. */
        for (size_t j = 0; j < i; ++j) {
            const char *other = pc_status_message(statuses[j]);
            CHECK(other != NULL && strcmp(message, other) != 0);
        }
    }
}

/* ### Is Prime ### */

static void test_is_prime(void) {
    static const uint64_t primes[] = {2, 3, 5, 7, 97, 1048589, 1048601, PRIME_BELOW_TWO_TO_32, PRIME_ABOVE_TWO_TO_32,
                                      SECOND_LARGEST_PRIME, PC_LARGEST_PRIME_U64};
    static const uint64_t composites[] = {0, 1, 4, 9, 91, 1048590, UINT64_C(4294967296), UINT64_C(4294967297),
                                          UINT64_C(4759123141), PC_LARGEST_PRIME_U64 - 2, PC_LARGEST_PRIME_U64 + 2,
                                          UINT64_MAX};
    for (size_t i = 0; i < sizeof(primes) / sizeof(primes[0]); ++i) {
        CHECK(pc_is_prime_u64(primes[i]));
        CHECK(pc_is_prime_strict_u64(primes[i]));
        CHECK(pc_table_is_prime_u64(NULL, primes[i]));
    }
    for (size_t i = 0; i < sizeof(composites) / sizeof(composites[0]); ++i) {
        CHECK(!pc_is_prime_u64(composites[i]));
        CHECK(!pc_is_prime_strict_u64(composites[i]));
        CHECK(!pc_table_is_prime_u64(NULL, composites[i]));
    }
}

/* ### Searches ### */

/* A search that has a result must return PC_OK and store the result. */
static void expect_found(search_function search, uint64_t n, uint64_t expected) {
    uint64_t result = UNTOUCHED;
    CHECK_EQUAL(search(n, &result), PC_OK);
    CHECK_EQUAL(result, expected);
}

/* A search that has no result must return PC_NO_RESULT and store nothing. */
static void expect_no_result(search_function search, uint64_t n) {
    uint64_t result = UNTOUCHED;
    CHECK_EQUAL(search(n, &result), PC_NO_RESULT);
    CHECK_EQUAL(result, UNTOUCHED);
}

static void test_next_prime(search_function search) {
    expect_found(search, 0, 2);
    expect_found(search, 1, 2);
    expect_found(search, 2, 3);
    expect_found(search, 3, 5);
    /* The search is strict: the next prime after 7 is 11. */
    expect_found(search, 7, 11);
    expect_found(search, 1048589, 1048601);
    expect_found(search, 1048590, 1048601);
    expect_found(search, PRIME_BELOW_TWO_TO_32, PRIME_ABOVE_TWO_TO_32);
    expect_found(search, SECOND_LARGEST_PRIME, PC_LARGEST_PRIME_U64);
    expect_found(search, PC_LARGEST_PRIME_U64 - 1, PC_LARGEST_PRIME_U64);

    /* The next prime after the largest 64-bit prime does not fit in 64 bits. */
    for (uint64_t n = UINT64_MAX; n >= PC_LARGEST_PRIME_U64; --n) {
        expect_no_result(search, n);
    }

    /* A null result pointer is rejected, whether or not a result exists. */
    CHECK_EQUAL(search(10, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(search(UINT64_MAX, NULL), PC_INVALID_ARGUMENT);
}

static void test_previous_prime(search_function search) {
    /* No prime lies below 2. */
    expect_no_result(search, 0);
    expect_no_result(search, 1);
    expect_no_result(search, 2);

    expect_found(search, 3, 2);
    expect_found(search, 4, 3);
    /* The search is strict: the previous prime before 7 is 5. */
    expect_found(search, 7, 5);
    expect_found(search, 1048601, 1048589);
    expect_found(search, 1048590, 1048589);
    expect_found(search, PRIME_ABOVE_TWO_TO_32, PRIME_BELOW_TWO_TO_32);
    expect_found(search, PC_LARGEST_PRIME_U64, SECOND_LARGEST_PRIME);
    expect_found(search, UINT64_MAX, PC_LARGEST_PRIME_U64);

    /* A null result pointer is rejected, whether or not a result exists. */
    CHECK_EQUAL(search(10, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(search(0, NULL), PC_INVALID_ARGUMENT);
}

/* ### Caller-Owned Table ### */

/*
 * The table that the table searches below use. A null table is valid and
 * means that the searches answer as the functions without a table do.
 */
static const pc_table *table_in_use = NULL;

static pc_status table_next_prime(uint64_t n, uint64_t *result) {
    return pc_table_next_prime_u64(table_in_use, n, result);
}

static pc_status table_previous_prime(uint64_t n, uint64_t *result) {
    return pc_table_prev_prime_u64(table_in_use, n, result);
}

static void test_table(void) {
    pc_table *table = NULL;

    /* A null place for the table is rejected, and destroying no table is safe. */
    CHECK_EQUAL(pc_table_create(1000, NULL), PC_INVALID_ARGUMENT);
    pc_table_destroy(NULL);
    CHECK_EQUAL(pc_table_limit(NULL), 0);

    /* A limit above the maximum is rejected and nothing is stored. */
    CHECK_EQUAL(pc_table_create(PC_TABLE_MAX_LIMIT + 1, &table), PC_LIMIT_TOO_LARGE);
    CHECK(table == NULL);
    CHECK_EQUAL(pc_table_create(UINT64_MAX, &table), PC_LIMIT_TOO_LARGE);
    CHECK(table == NULL);
    CHECK_EQUAL(PC_TABLE_MAX_LIMIT, UINT64_C(1) << 40);

    /* The searches with no table at all. */
    table_in_use = NULL;
    test_next_prime(table_next_prime);
    test_previous_prime(table_previous_prime);

    /* An empty table, a small table, and a table larger than the built-in one. */
    static const uint64_t limits[] = {0, 1, 1000, 3000000};
    static const uint64_t limits_in_use[] = {0, 30, 1020, 3000000};
    for (size_t i = 0; i < sizeof(limits) / sizeof(limits[0]); ++i) {
        table = NULL;
        CHECK_EQUAL(pc_table_create(limits[i], &table), PC_OK);
        CHECK(table != NULL);
        if (table == NULL) {
            continue;
        }
        CHECK_EQUAL(pc_table_limit(table), limits_in_use[i]);

        /* 2,999,999 is prime and 2,999,997 is not; both lie in the largest table only. */
        CHECK(pc_table_is_prime_u64(table, 2));
        CHECK(pc_table_is_prime_u64(table, 997));
        CHECK(!pc_table_is_prime_u64(table, 999));
        CHECK(pc_table_is_prime_u64(table, 2999999));
        CHECK(!pc_table_is_prime_u64(table, 2999997));
        CHECK(pc_table_is_prime_u64(table, PC_LARGEST_PRIME_U64));
        CHECK(!pc_table_is_prime_u64(table, UINT64_MAX));

        table_in_use = table;
        test_next_prime(table_next_prime);
        test_previous_prime(table_previous_prime);
        expect_found(table_next_prime, 2999997, 2999999);
        expect_found(table_previous_prime, 3000000, 2999999);
        table_in_use = NULL;

        pc_table_destroy(table);
    }
}

int main(void) {
    test_version();
    test_status_values();
    test_is_prime();
    test_next_prime(pc_next_prime_u64);
    test_next_prime(pc_next_prime_strict_u64);
    test_previous_prime(pc_prev_prime_u64);
    test_previous_prime(pc_prev_prime_strict_u64);
    test_table();

    if (failure_count != 0) {
        fprintf(stderr, "test-c-interface: %lu of %lu checks failed. Read the messages above to find the first one.\n",
                failure_count, check_count);
        return 1;
    }
    printf("test-c-interface: all %lu checks passed.\n", check_count);
    return 0;
}
