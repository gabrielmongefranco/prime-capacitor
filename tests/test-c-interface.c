/*
This file is part of Prime Capacitor
test-c-interface.c
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-27
Summary: Tests the C interface from a program written in C99, which also
         proves that the public header is valid C: every function, every
         status value, the version text, the handling of null pointers, the
         prime counts and the n-th prime, the functions for large numbers
         written in decimal, with one thread and with several, the factoring
         of large numbers with certified orders, and the primality proofs,
         their certificates and strict mode for large numbers.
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
#include <stdlib.h>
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

/*
 * Counts one check and prints the input and both numbers when they differ.
 * A long input is shortened in the message.
 */
static void check_equal_for(const char *input, uint64_t actual, uint64_t expected, const char *expression,
                            const char *file, int line) {
    ++check_count;
    if (actual != expected) {
        ++failure_count;
        fprintf(stderr, "%s:%d: Check failed for input \"%.60s%s\": %s gave %" PRIu64 ", but the expected value is %" PRIu64 ".\n",
                file, line, input, strlen(input) > 60 ? "..." : "", expression, actual, expected);
    }
}

/* Counts one check and prints both texts when they differ. */
static void check_text(const char *actual, const char *expected, const char *expression, const char *file, int line) {
    ++check_count;
    if (strcmp(actual, expected) != 0) {
        ++failure_count;
        fprintf(stderr, "%s:%d: Check failed: %s gave \"%.80s\", but the expected text is \"%.80s\".\n", file, line,
                expression, actual, expected);
    }
}

#define CHECK(condition) check_true((condition), #condition, __FILE__, __LINE__)
#define CHECK_EQUAL(actual, expected) check_equal((uint64_t)(actual), (uint64_t)(expected), #actual, __FILE__, __LINE__)
#define CHECK_EQUAL_FOR(input, actual, expected) \
    check_equal_for((input), (uint64_t)(actual), (uint64_t)(expected), #actual, __FILE__, __LINE__)
#define CHECK_TEXT(actual, expected) check_text((actual), (expected), #actual, __FILE__, __LINE__)

/* ### Known Values ### */

/*
 * The C searches must leave the result variable alone when they have no
 * result. The variable holds this value before each search.
 */
#define UNTOUCHED UINT64_C(0x0123456789ABCDEF)

#define SECOND_LARGEST_PRIME UINT64_C(18446744073709551533)
#define PRIME_ABOVE_TWO_TO_32 UINT64_C(4294967311)
#define PRIME_BELOW_TWO_TO_32 UINT64_C(4294967291)

/*
 * A status value that the library does not use. The largest status, 8, needs
 * 4 bits, so the type can hold every value up to 15, and passing 15 is well
 * defined in C++ as well as in C.
 */
#define UNKNOWN_STATUS ((pc_status)15)

/* Decimal values next to 2^64, 2^127 - 1, and 2^128, for the functions for large numbers. */
#define LARGEST_PRIME_U64_TEXT "18446744073709551557"
#define LARGEST_U64_TEXT "18446744073709551615"
#define TWO_TO_64_TEXT "18446744073709551616"
#define PRIME_ABOVE_TWO_TO_64_TEXT "18446744073709551629"
#define MERSENNE_127_TEXT "170141183460469231731687303715884105727"
#define PRIME_BELOW_MERSENNE_127_TEXT "170141183460469231731687303715884105703"
#define PRIME_ABOVE_MERSENNE_127_TEXT "170141183460469231731687303715884105757"
#define PRIME_BELOW_TWO_TO_128_TEXT "340282366920938463463374607431768211297"
#define TWO_TO_128_TEXT "340282366920938463463374607431768211456"
#define PRIME_ABOVE_TWO_TO_128_TEXT "340282366920938463463374607431768211507"

/*
 * The output buffers are filled with this character before each call, so a
 * check can tell whether the call wrote to them.
 */
#define BUFFER_MARKER '#'

/* The number of decimal digits of 2^131072 and of 2^131072 - 1. */
#define DIGITS_OF_LARGEST_POWER (PC_DECIMAL_BUFFER_SIZE - 1)

typedef pc_status (*decimal_search_function)(const char *text, size_t text_length, size_t maximum_bits, char *buffer,
                                             size_t buffer_size);

typedef pc_status (*search_function)(uint64_t n, uint64_t *result);

/* ### Version And Status Text ### */

static void test_version(void) {
    /* The build system passes the same version to the library and to this test. */
    CHECK(pc_version_string() != NULL);
    if (pc_version_string() != NULL) {
        CHECK(strcmp(pc_version_string(), PRIME_CAPACITOR_TEST_EXPECTED_VERSION) == 0);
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
    CHECK_EQUAL(PC_INVALID_NUMBER, 6);
    CHECK_EQUAL(PC_NUMBER_TOO_LARGE, 7);
    CHECK_EQUAL(PC_BUFFER_TOO_SMALL, 8);
    CHECK_EQUAL(PC_NO_PROOF, 9);

    const pc_status statuses[] = {PC_OK,             PC_NO_RESULT,        PC_INVALID_ARGUMENT, PC_LIMIT_TOO_LARGE,
                                  PC_OUT_OF_MEMORY,  PC_INTERNAL_ERROR,   PC_INVALID_NUMBER,   PC_NUMBER_TOO_LARGE,
                                  PC_BUFFER_TOO_SMALL, PC_NO_PROOF,       UNKNOWN_STATUS};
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

/* ### Prime Counts And The N-th Prime ### */

/* The count must return PC_OK and store the expected count. */
static void expect_count(uint64_t x, uint64_t expected) {
    uint64_t result = UNTOUCHED;
    CHECK_EQUAL(pc_count_primes_u64(x, &result), PC_OK);
    CHECK_EQUAL(result, expected);
}

static void expect_count_between(uint64_t low, uint64_t high, uint64_t expected) {
    uint64_t result = UNTOUCHED;
    CHECK_EQUAL(pc_count_primes_between_u64(low, high, &result), PC_OK);
    CHECK_EQUAL(result, expected);
}

static void expect_nth_prime(uint64_t n, uint64_t expected) {
    uint64_t result = UNTOUCHED;
    CHECK_EQUAL(pc_nth_prime_u64(n, &result), PC_OK);
    CHECK_EQUAL(result, expected);
}

static void test_prime_counts(void) {
    uint64_t result = UNTOUCHED;

    /* The limits. */
    CHECK_EQUAL(PC_COUNT_MAX_LIMIT, UINT64_C(100000000000000));
    CHECK_EQUAL(PC_NTH_PRIME_MAX_INDEX, UINT64_C(3204941750802));

    /* Counts in the built-in table, on both sides of its limit, and above it. */
    expect_count(0, 0);
    expect_count(1, 0);
    expect_count(2, 1);
    expect_count(100, 25);
    expect_count(1048589, 82027);
    expect_count(1048590, 82027);
    expect_count(1048601, 82028);
    expect_count(UINT64_C(1000000000), UINT64_C(50847534));
    expect_count(UINT64_C(4294967296), UINT64_C(203280221));

    /* Ranges, including single numbers and a range with no prime. */
    expect_count_between(0, 100, 25);
    expect_count_between(2, 2, 1);
    expect_count_between(4, 4, 0);
    expect_count_between(24, 28, 0);
    expect_count_between(1048589, 1048601, 2);
    expect_count_between(PRIME_BELOW_TWO_TO_32, PRIME_ABOVE_TWO_TO_32, 2);
    expect_count_between(PRIME_ABOVE_TWO_TO_32, PRIME_ABOVE_TWO_TO_32, 1);

    /* The n-th prime, on both sides of the end of the built-in table. */
    expect_nth_prime(1, 2);
    expect_nth_prime(2, 3);
    expect_nth_prime(25, 97);
    expect_nth_prime(82027, 1048589);
    expect_nth_prime(82028, 1048601);
    expect_nth_prime(1000000, 15485863);

    /* A null result is rejected, whether or not the other arguments are valid. */
    CHECK_EQUAL(pc_count_primes_u64(100, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_count_primes_u64(PC_COUNT_MAX_LIMIT + 1, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_count_primes_between_u64(0, 100, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_count_primes_between_u64(100, 0, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_nth_prime_u64(25, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_nth_prime_u64(0, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_nth_prime_u64(PC_NTH_PRIME_MAX_INDEX + 1, NULL), PC_INVALID_ARGUMENT);

    /* A range whose start is above its end, and position 0, store nothing. */
    CHECK_EQUAL(pc_count_primes_between_u64(101, 100, &result), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(result, UNTOUCHED);
    CHECK_EQUAL(pc_count_primes_between_u64(UINT64_MAX, 0, &result), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(result, UNTOUCHED);
    CHECK_EQUAL(pc_nth_prime_u64(0, &result), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(result, UNTOUCHED);

    /* Inputs above the limits store nothing. */
    CHECK_EQUAL(pc_count_primes_u64(PC_COUNT_MAX_LIMIT + 1, &result), PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(result, UNTOUCHED);
    CHECK_EQUAL(pc_count_primes_u64(UINT64_MAX, &result), PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(result, UNTOUCHED);
    CHECK_EQUAL(pc_nth_prime_u64(PC_NTH_PRIME_MAX_INDEX + 1, &result), PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(result, UNTOUCHED);
    CHECK_EQUAL(pc_nth_prime_u64(UINT64_MAX, &result), PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(result, UNTOUCHED);
}

/* ### Large Numbers In Decimal ### */

static void fill_buffer(char *buffer, size_t size) {
    memset(buffer, BUFFER_MARKER, size);
}

/* True when no character of the buffer was changed since fill_buffer. */
static bool buffer_is_untouched(const char *buffer, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        if (buffer[i] != BUFFER_MARKER) {
            return false;
        }
    }
    return true;
}

/*
 * Writes 2^exponent in decimal into text, which holds capacity characters,
 * and returns the number of digits, or 0 when they do not fit. The value is
 * built in pieces of 9 decimal digits, lowest piece first, by multiplying 1
 * by 2^29 or a smaller power of two until the exponent is used up. A piece
 * times 2^29 plus a carry stays below 2^64.
 */
static size_t write_power_of_two(unsigned exponent, char *text, size_t capacity) {
    static uint32_t pieces[PC_DECIMAL_BUFFER_SIZE / 9 + 2];
    const size_t maximum_pieces = sizeof(pieces) / sizeof(pieces[0]);
    size_t piece_count = 1;
    pieces[0] = 1;
    for (unsigned remaining = exponent; remaining > 0;) {
        const unsigned shift = remaining < 29 ? remaining : 29;
        uint64_t carry = 0;
        for (size_t i = 0; i < piece_count; ++i) {
            const uint64_t product = ((uint64_t)pieces[i] << shift) + carry;
            pieces[i] = (uint32_t)(product % 1000000000u);
            carry = product / 1000000000u;
        }
        while (carry != 0) {
            if (piece_count == maximum_pieces) {
                return 0;
            }
            pieces[piece_count++] = (uint32_t)(carry % 1000000000u);
            carry /= 1000000000u;
        }
        remaining -= shift;
    }

    /* The top piece has no leading zeros, and every other piece has 9 digits. */
    char top[16];
    const int top_length = snprintf(top, sizeof(top), "%" PRIu32, pieces[piece_count - 1]);
    const size_t length = (size_t)top_length + 9 * (piece_count - 1);
    if (top_length <= 0 || length + 1 > capacity) {
        return 0;
    }
    memcpy(text, top, (size_t)top_length);
    for (size_t piece = piece_count - 1; piece-- > 0;) {
        snprintf(text + top_length + 9 * (piece_count - 2 - piece), 10, "%09" PRIu32, pieces[piece]);
    }
    text[length] = '\0';
    return length;
}

/* pc_is_prime_decimal must return PC_OK and the expected answer. */
static void expect_decimal_is_prime(const char *text, size_t text_length, bool expected) {
    bool result = !expected;
    CHECK_EQUAL_FOR(text, pc_is_prime_decimal(text, text_length, PC_BIG_INTEGER_MAX_BITS, &result), PC_OK);
    CHECK_EQUAL_FOR(text, result, expected);
}

/* pc_is_prime_decimal must return the expected status and leave the result alone. */
static void expect_is_prime_status(const char *text, size_t text_length, size_t maximum_bits, pc_status expected) {
    const char *label = text != NULL ? text : "(null)";
    bool result = true;
    CHECK_EQUAL_FOR(label, pc_is_prime_decimal(text, text_length, maximum_bits, &result), expected);
    CHECK_EQUAL_FOR(label, result, true);
    result = false;
    CHECK_EQUAL_FOR(label, pc_is_prime_decimal(text, text_length, maximum_bits, &result), expected);
    CHECK_EQUAL_FOR(label, result, false);
}

/*
 * A search that has a result must return PC_OK and write exactly the expected
 * text. The buffer is given with exactly the room the result needs, and the
 * characters after it must stay unchanged.
 */
static void expect_decimal_found(decimal_search_function search, const char *text, size_t text_length,
                                 const char *expected) {
    char buffer[PC_DECIMAL_BUFFER_SIZE + 8];
    const size_t needed = strlen(expected) + 1;
    fill_buffer(buffer, sizeof(buffer));
    CHECK_EQUAL_FOR(text, search(text, text_length, PC_BIG_INTEGER_MAX_BITS, buffer, needed), PC_OK);
    buffer[sizeof(buffer) - 1] = '\0';
    CHECK_TEXT(buffer, expected);
    CHECK(buffer_is_untouched(buffer + needed, sizeof(buffer) - 1 - needed));
}

/* A search that fails must return the expected status and leave the whole buffer unchanged. */
static void expect_decimal_status(decimal_search_function search, const char *text, size_t text_length,
                                  size_t maximum_bits, size_t buffer_size, pc_status expected) {
    const char *label = text != NULL ? text : "(null)";
    char buffer[PC_DECIMAL_BUFFER_SIZE];
    fill_buffer(buffer, sizeof(buffer));
    CHECK_EQUAL_FOR(label, search(text, text_length, maximum_bits, buffer, buffer_size), expected);
    CHECK(buffer_is_untouched(buffer, sizeof(buffer)));
}

static void test_decimal_is_prime(void) {
    static const char *const primes[] = {"2", "3", "97", "0000097", LARGEST_PRIME_U64_TEXT, PRIME_ABOVE_TWO_TO_64_TEXT,
                                         MERSENNE_127_TEXT, PRIME_BELOW_TWO_TO_128_TEXT, PRIME_ABOVE_TWO_TO_128_TEXT};
    /* The last one is a strong pseudoprime to every prime base up to 41. */
    static const char *const composites[] = {"0", "1", "4", "91", "000", LARGEST_U64_TEXT, TWO_TO_64_TEXT,
                                             TWO_TO_128_TEXT, "3317044064679887385961981"};
    for (size_t i = 0; i < sizeof(primes) / sizeof(primes[0]); ++i) {
        expect_decimal_is_prime(primes[i], strlen(primes[i]), true);
    }
    for (size_t i = 0; i < sizeof(composites) / sizeof(composites[0]); ++i) {
        expect_decimal_is_prime(composites[i], strlen(composites[i]), false);
    }

    /* Only text_length characters are read, and no closing null character is needed. */
    expect_decimal_is_prime("1009abc", 4, true);
    expect_decimal_is_prime("1009", 3, false);
    static const char digits_without_null[3] = {'1', '0', '1'};
    bool result = false;
    CHECK_EQUAL(pc_is_prime_decimal(digits_without_null, sizeof(digits_without_null), PC_BIG_INTEGER_MAX_BITS, &result),
                PC_OK);
    CHECK(result);
}

static void test_decimal_searches(void) {
    expect_decimal_found(pc_next_prime_decimal, "0", 1, "2");
    expect_decimal_found(pc_next_prime_decimal, "1", 1, "2");
    expect_decimal_found(pc_next_prime_decimal, "2", 1, "3");
    /* The searches are strict: the next prime after 7 is 11. */
    expect_decimal_found(pc_next_prime_decimal, "7", 1, "11");
    expect_decimal_found(pc_next_prime_decimal, "0007", 4, "11");
    /* The next prime after the largest 64-bit prime is above 2^64. */
    expect_decimal_found(pc_next_prime_decimal, LARGEST_PRIME_U64_TEXT, strlen(LARGEST_PRIME_U64_TEXT),
                         PRIME_ABOVE_TWO_TO_64_TEXT);
    expect_decimal_found(pc_next_prime_decimal, LARGEST_U64_TEXT, strlen(LARGEST_U64_TEXT), PRIME_ABOVE_TWO_TO_64_TEXT);
    expect_decimal_found(pc_next_prime_decimal, TWO_TO_64_TEXT, strlen(TWO_TO_64_TEXT), PRIME_ABOVE_TWO_TO_64_TEXT);
    expect_decimal_found(pc_next_prime_decimal, MERSENNE_127_TEXT, strlen(MERSENNE_127_TEXT),
                         PRIME_ABOVE_MERSENNE_127_TEXT);
    /* This search passes 2^128, where the number gains a word. */
    expect_decimal_found(pc_next_prime_decimal, PRIME_BELOW_TWO_TO_128_TEXT, strlen(PRIME_BELOW_TWO_TO_128_TEXT),
                         PRIME_ABOVE_TWO_TO_128_TEXT);
    /* The maximum applies to the input only, so the result may be larger. */
    char buffer[PC_DECIMAL_BUFFER_SIZE];
    CHECK_EQUAL(pc_next_prime_decimal("255", 3, 8, buffer, sizeof(buffer)), PC_OK);
    CHECK_TEXT(buffer, "257");

    expect_decimal_found(pc_prev_prime_decimal, "3", 1, "2");
    expect_decimal_found(pc_prev_prime_decimal, "7", 1, "5");
    expect_decimal_found(pc_prev_prime_decimal, PRIME_ABOVE_TWO_TO_64_TEXT, strlen(PRIME_ABOVE_TWO_TO_64_TEXT),
                         LARGEST_PRIME_U64_TEXT);
    expect_decimal_found(pc_prev_prime_decimal, TWO_TO_64_TEXT, strlen(TWO_TO_64_TEXT), LARGEST_PRIME_U64_TEXT);
    expect_decimal_found(pc_prev_prime_decimal, MERSENNE_127_TEXT, strlen(MERSENNE_127_TEXT),
                         PRIME_BELOW_MERSENNE_127_TEXT);
    expect_decimal_found(pc_prev_prime_decimal, PRIME_ABOVE_TWO_TO_128_TEXT, strlen(PRIME_ABOVE_TWO_TO_128_TEXT),
                         PRIME_BELOW_TWO_TO_128_TEXT);
    expect_decimal_found(pc_prev_prime_decimal, TWO_TO_128_TEXT, strlen(TWO_TO_128_TEXT), PRIME_BELOW_TWO_TO_128_TEXT);

    /* Only text_length characters are read. */
    expect_decimal_found(pc_next_prime_decimal, "79999", 2, "83");
    expect_decimal_found(pc_prev_prime_decimal, "79999", 2, "73");

    /* No prime lies below 2. */
    expect_decimal_status(pc_prev_prime_decimal, "2", 1, PC_BIG_INTEGER_MAX_BITS, PC_DECIMAL_BUFFER_SIZE, PC_NO_RESULT);
    expect_decimal_status(pc_prev_prime_decimal, "1", 1, PC_BIG_INTEGER_MAX_BITS, PC_DECIMAL_BUFFER_SIZE, PC_NO_RESULT);
    expect_decimal_status(pc_prev_prime_decimal, "0", 1, PC_BIG_INTEGER_MAX_BITS, PC_DECIMAL_BUFFER_SIZE, PC_NO_RESULT);
    expect_decimal_status(pc_prev_prime_decimal, "00002", 5, PC_BIG_INTEGER_MAX_BITS, PC_DECIMAL_BUFFER_SIZE,
                          PC_NO_RESULT);
}

static void test_decimal_errors(void) {
    /* Not static: with a shared library on Windows, the address of an imported
     * function is known only when the program runs, so it cannot fill a static
     * array. */
    const decimal_search_function searches[] = {pc_next_prime_decimal, pc_prev_prime_decimal};
    const size_t search_count = sizeof(searches) / sizeof(searches[0]);
    static const size_t invalid_maximums[] = {0, PC_BIG_INTEGER_MAX_BITS + 1, SIZE_MAX};
    const size_t maximum_count = sizeof(invalid_maximums) / sizeof(invalid_maximums[0]);
    static const char *const malformed[] = {"12a", "-5", "+5", " 5", "5 ", "1,000", "0x10", "\xEF\xBC\x95"};
    const size_t malformed_count = sizeof(malformed) / sizeof(malformed[0]);
    char buffer[PC_DECIMAL_BUFFER_SIZE];

    /* ### Null Pointers And Maximums Outside 1 To 131,072 ### */
    expect_is_prime_status(NULL, 1, PC_BIG_INTEGER_MAX_BITS, PC_INVALID_ARGUMENT);
    expect_is_prime_status(NULL, 0, PC_BIG_INTEGER_MAX_BITS, PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_is_prime_decimal("5", 1, PC_BIG_INTEGER_MAX_BITS, NULL), PC_INVALID_ARGUMENT);
    for (size_t m = 0; m < maximum_count; ++m) {
        expect_is_prime_status("5", 1, invalid_maximums[m], PC_INVALID_ARGUMENT);
    }
    for (size_t s = 0; s < search_count; ++s) {
        expect_decimal_status(searches[s], NULL, 1, PC_BIG_INTEGER_MAX_BITS, PC_DECIMAL_BUFFER_SIZE, PC_INVALID_ARGUMENT);
        CHECK_EQUAL(searches[s]("5", 1, PC_BIG_INTEGER_MAX_BITS, NULL, PC_DECIMAL_BUFFER_SIZE), PC_INVALID_ARGUMENT);
        CHECK_EQUAL(searches[s]("5", 1, PC_BIG_INTEGER_MAX_BITS, NULL, 0), PC_INVALID_ARGUMENT);
        for (size_t m = 0; m < maximum_count; ++m) {
            expect_decimal_status(searches[s], "5", 1, invalid_maximums[m], PC_DECIMAL_BUFFER_SIZE, PC_INVALID_ARGUMENT);
        }
    }

    /* ### Text That Is Not A Decimal Integer ### */
    expect_is_prime_status("", 0, PC_BIG_INTEGER_MAX_BITS, PC_INVALID_NUMBER);
    expect_is_prime_status("12\0" "3", 4, PC_BIG_INTEGER_MAX_BITS, PC_INVALID_NUMBER);
    for (size_t i = 0; i < malformed_count; ++i) {
        expect_is_prime_status(malformed[i], strlen(malformed[i]), PC_BIG_INTEGER_MAX_BITS, PC_INVALID_NUMBER);
        for (size_t s = 0; s < search_count; ++s) {
            expect_decimal_status(searches[s], malformed[i], strlen(malformed[i]), PC_BIG_INTEGER_MAX_BITS,
                                  PC_DECIMAL_BUFFER_SIZE, PC_INVALID_NUMBER);
        }
    }

    /* ### Numbers Above The Caller's Maximum ### */
    bool result = false;
    CHECK_EQUAL(pc_is_prime_decimal("255", 3, 8, &result), PC_OK);
    CHECK(!result);
    expect_is_prime_status("256", 3, 8, PC_NUMBER_TOO_LARGE);
    expect_is_prime_status(TWO_TO_64_TEXT, strlen(TWO_TO_64_TEXT), 64, PC_NUMBER_TOO_LARGE);
    result = true;
    CHECK_EQUAL(pc_is_prime_decimal(TWO_TO_64_TEXT, strlen(TWO_TO_64_TEXT), 65, &result), PC_OK);
    CHECK(!result);
    for (size_t s = 0; s < search_count; ++s) {
        expect_decimal_status(searches[s], "256", 3, 8, PC_DECIMAL_BUFFER_SIZE, PC_NUMBER_TOO_LARGE);
        expect_decimal_status(searches[s], TWO_TO_64_TEXT, strlen(TWO_TO_64_TEXT), 64, PC_DECIMAL_BUFFER_SIZE,
                              PC_NUMBER_TOO_LARGE);
    }

    /* ### Buffers Without Room For The Result ### */
    /* The result needs one character more than its digits, for the closing null character. */
    expect_decimal_status(pc_next_prime_decimal, "7", 1, PC_BIG_INTEGER_MAX_BITS, 2, PC_BUFFER_TOO_SMALL);
    expect_decimal_status(pc_next_prime_decimal, "7", 1, PC_BIG_INTEGER_MAX_BITS, 0, PC_BUFFER_TOO_SMALL);
    expect_decimal_status(pc_prev_prime_decimal, "7", 1, PC_BIG_INTEGER_MAX_BITS, 1, PC_BUFFER_TOO_SMALL);
    expect_decimal_status(pc_next_prime_decimal, TWO_TO_64_TEXT, strlen(TWO_TO_64_TEXT), PC_BIG_INTEGER_MAX_BITS,
                          strlen(PRIME_ABOVE_TWO_TO_64_TEXT), PC_BUFFER_TOO_SMALL);
    expect_decimal_status(pc_prev_prime_decimal, TWO_TO_64_TEXT, strlen(TWO_TO_64_TEXT), PC_BIG_INTEGER_MAX_BITS,
                          strlen(LARGEST_PRIME_U64_TEXT), PC_BUFFER_TOO_SMALL);
    /* With exactly enough room the same calls succeed. */
    CHECK_EQUAL(pc_next_prime_decimal("7", 1, PC_BIG_INTEGER_MAX_BITS, buffer, 3), PC_OK);
    CHECK_TEXT(buffer, "11");
    CHECK_EQUAL(pc_prev_prime_decimal("7", 1, PC_BIG_INTEGER_MAX_BITS, buffer, 2), PC_OK);
    CHECK_TEXT(buffer, "5");
}

static void test_decimal_largest_numbers(void) {
    char largest[PC_DECIMAL_BUFFER_SIZE + 1];
    char power[PC_DECIMAL_BUFFER_SIZE + 1];
    const size_t length = write_power_of_two(PC_BIG_INTEGER_MAX_BITS, power, sizeof(power));
    CHECK_EQUAL(length, DIGITS_OF_LARGEST_POWER);
    if (length != DIGITS_OF_LARGEST_POWER) {
        return;
    }
    /* 2^131072 ends in the digit 6, so 2^131072 - 1 ends in 5 and 2^131072 - 3 in 3. */
    CHECK(power[length - 1] == '6');
    memcpy(largest, power, sizeof(power));
    largest[length - 1] = '5';

    /* 2^131072 - 1 is divisible by 3, so it is composite and the test is quick. */
    expect_decimal_is_prime(largest, length, false);
    expect_is_prime_status(largest, length, PC_BIG_INTEGER_MAX_BITS - 1, PC_NUMBER_TOO_LARGE);
    expect_is_prime_status(power, length, PC_BIG_INTEGER_MAX_BITS, PC_NUMBER_TOO_LARGE);

    /* Leading zeros do not count toward the size, so the text may be longer than a result buffer. */
    char padded[PC_DECIMAL_BUFFER_SIZE + 101];
    memset(padded, '0', 100);
    memcpy(padded + 100, largest, length + 1);
    expect_decimal_is_prime(padded, length + 100, false);

    /* Every prime above these two numbers has more than 131,072 bits. */
    expect_decimal_status(pc_next_prime_decimal, largest, length, PC_BIG_INTEGER_MAX_BITS, PC_DECIMAL_BUFFER_SIZE,
                          PC_NUMBER_TOO_LARGE);
    largest[length - 1] = '3';
    expect_decimal_status(pc_next_prime_decimal, largest, length, PC_BIG_INTEGER_MAX_BITS, PC_DECIMAL_BUFFER_SIZE,
                          PC_NUMBER_TOO_LARGE);
}

static void test_decimal_constants(void) {
    CHECK_EQUAL(PC_BIG_INTEGER_MAX_BITS, 131072);
    CHECK_EQUAL(PC_DECIMAL_BUFFER_SIZE, 39458);
    CHECK_EQUAL(PC_MAX_THREAD_COUNT, 64);
    CHECK_EQUAL(PC_ALL_PROCESSORS, 0);
}

/* ### Large Numbers With A Thread Count ### */

/* pc_is_prime_decimal_threads must return PC_OK and the expected answer. */
static void expect_threads_is_prime(const char *text, unsigned thread_count, bool expected) {
    bool result = !expected;
    CHECK_EQUAL_FOR(text, pc_is_prime_decimal_threads(text, strlen(text), PC_BIG_INTEGER_MAX_BITS, thread_count, &result),
                    PC_OK);
    CHECK_EQUAL_FOR(text, result, expected);
}

static void test_decimal_threads(void) {
    /* The build system tells this test whether the library has thread support. */
    CHECK_EQUAL(pc_threads_supported(), PRIME_CAPACITOR_TEST_THREADS_SUPPORTED != 0);

    /* Every count gives the same answers, including 0 for one thread for each processor. */
    static const unsigned counts[] = {PC_ALL_PROCESSORS, 1, 2, 3, 4, PC_MAX_THREAD_COUNT};
    const size_t count_total = sizeof(counts) / sizeof(counts[0]);
    char buffer[PC_DECIMAL_BUFFER_SIZE];
    for (size_t c = 0; c < count_total; ++c) {
        const unsigned count = counts[c];
        expect_threads_is_prime("97", count, true);
        expect_threads_is_prime(PRIME_ABOVE_TWO_TO_64_TEXT, count, true);
        expect_threads_is_prime(MERSENNE_127_TEXT, count, true);
        expect_threads_is_prime(PRIME_ABOVE_TWO_TO_128_TEXT, count, true);
        expect_threads_is_prime(TWO_TO_128_TEXT, count, false);
        expect_threads_is_prime(LARGEST_U64_TEXT, count, false);

        fill_buffer(buffer, sizeof(buffer));
        CHECK_EQUAL_FOR(TWO_TO_128_TEXT,
                        pc_next_prime_decimal_threads(TWO_TO_128_TEXT, strlen(TWO_TO_128_TEXT), PC_BIG_INTEGER_MAX_BITS,
                                                      count, buffer, sizeof(buffer)),
                        PC_OK);
        CHECK_TEXT(buffer, PRIME_ABOVE_TWO_TO_128_TEXT);
        fill_buffer(buffer, sizeof(buffer));
        CHECK_EQUAL_FOR(MERSENNE_127_TEXT,
                        pc_prev_prime_decimal_threads(MERSENNE_127_TEXT, strlen(MERSENNE_127_TEXT),
                                                      PC_BIG_INTEGER_MAX_BITS, count, buffer, sizeof(buffer)),
                        PC_OK);
        CHECK_TEXT(buffer, PRIME_BELOW_MERSENNE_127_TEXT);
        fill_buffer(buffer, sizeof(buffer));
        CHECK_EQUAL_FOR("2", pc_prev_prime_decimal_threads("2", 1, PC_BIG_INTEGER_MAX_BITS, count, buffer, sizeof(buffer)),
                        PC_NO_RESULT);
        CHECK(buffer_is_untouched(buffer, sizeof(buffer)));
    }

    /* A count above the maximum is rejected before the input is read, and the output is left alone. */
    static const unsigned invalid_counts[] = {PC_MAX_THREAD_COUNT + 1, 1000, UINT32_MAX};
    const size_t invalid_total = sizeof(invalid_counts) / sizeof(invalid_counts[0]);
    for (size_t c = 0; c < invalid_total; ++c) {
        const unsigned count = invalid_counts[c];
        bool result = true;
        CHECK_EQUAL(pc_is_prime_decimal_threads("97", 2, PC_BIG_INTEGER_MAX_BITS, count, &result), PC_INVALID_ARGUMENT);
        CHECK(result);
        CHECK_EQUAL(pc_is_prime_decimal_threads("abc", 3, PC_BIG_INTEGER_MAX_BITS, count, &result), PC_INVALID_ARGUMENT);
        CHECK(result);
        fill_buffer(buffer, sizeof(buffer));
        CHECK_EQUAL(pc_next_prime_decimal_threads("97", 2, PC_BIG_INTEGER_MAX_BITS, count, buffer, sizeof(buffer)),
                    PC_INVALID_ARGUMENT);
        CHECK_EQUAL(pc_prev_prime_decimal_threads("97", 2, PC_BIG_INTEGER_MAX_BITS, count, buffer, sizeof(buffer)),
                    PC_INVALID_ARGUMENT);
        CHECK(buffer_is_untouched(buffer, sizeof(buffer)));
    }

    /* The other arguments are checked as by the functions without a thread count. */
    CHECK_EQUAL(pc_is_prime_decimal_threads("97", 2, PC_BIG_INTEGER_MAX_BITS, 2, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_next_prime_decimal_threads("97", 2, PC_BIG_INTEGER_MAX_BITS, 2, NULL, PC_DECIMAL_BUFFER_SIZE),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prev_prime_decimal_threads("97", 2, 0, 2, buffer, sizeof(buffer)), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_next_prime_decimal_threads("9a", 2, PC_BIG_INTEGER_MAX_BITS, 2, buffer, sizeof(buffer)),
                PC_INVALID_NUMBER);
    CHECK_EQUAL(pc_next_prime_decimal_threads("256", 3, 8, 2, buffer, sizeof(buffer)), PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(pc_next_prime_decimal_threads("7", 1, PC_BIG_INTEGER_MAX_BITS, 2, buffer, 2), PC_BUFFER_TOO_SMALL);
}

/* Counts the numbers a range visits, and stops after stop_after of them when it is not 0. */
struct range_visit_state {
    uint64_t visited;
    uint64_t stop_after;
    uint64_t last_n;
    uint64_t exponent_total;
};

static int count_range_visits(uint64_t n, const pc_prime_factor *factors, size_t count, void *user_data) {
    struct range_visit_state *state = (struct range_visit_state *)user_data;
    size_t index;
    ++state->visited;
    state->last_n = n;
    for (index = 0; index < count; ++index) {
        state->exponent_total += factors[index].exponent;
    }
    return state->stop_after != 0 && state->visited >= state->stop_after;
}

/*
 * Collects the parts of a large factorization as text such as
 * "3^5 193707721^1", with c after a composite part and u after an unknown one.
 */
struct part_visit_state {
    char text[512];
    size_t parts;
    size_t stop_after;
    bool lengths_match;
    bool statuses_prime;
};

static int collect_parts(const char *digits, size_t digit_count, uint32_t exponent, pc_part_status status,
                         void *user_data) {
    struct part_visit_state *state = (struct part_visit_state *)user_data;
    size_t used = strlen(state->text);
    ++state->parts;
    state->lengths_match = state->lengths_match && strlen(digits) == digit_count;
    state->statuses_prime = state->statuses_prime && status == PC_PART_PRIME;
    snprintf(state->text + used, sizeof state->text - used, "%s%s^%" PRIu32 "%s", used == 0 ? "" : " ", digits,
             exponent, status == PC_PART_COMPOSITE ? "c" : (status == PC_PART_UNKNOWN ? "u" : ""));
    return state->stop_after != 0 && state->parts >= state->stop_after;
}

static void reset_parts(struct part_visit_state *state, size_t stop_after) {
    memset(state, 0, sizeof *state);
    state->stop_after = stop_after;
    state->lengths_match = true;
    state->statuses_prime = true;
}

static void test_large_factoring(void) {
    /* 3^5 * (2^67 - 1) */
    static const char input[] = "35860470479291368341261";
    struct part_visit_state state;
    pc_factor_options options;

    pc_factor_options_default(NULL);
    pc_factor_options_default(&options);
    CHECK_EQUAL(options.struct_size, sizeof options);
    CHECK(options.certified_orders == NULL);
    CHECK_EQUAL(options.trial_division_bound, PC_DEFAULT_TRIAL_DIVISION_BOUND);
    CHECK_EQUAL(options.search_digits, PC_DEFAULT_SEARCH_DIGITS);
    CHECK_EQUAL(options.maximum_proof_bits, PC_DEFAULT_MAXIMUM_PROOF_BITS);
    CHECK_EQUAL(options.thread_count, 1);

    reset_parts(&state, 0);
    CHECK_EQUAL(pc_factor_decimal(input, strlen(input), 128, NULL, collect_parts, &state), PC_OK);
    CHECK_TEXT(state.text, "3^5 193707721^1 761838257287^1");
    CHECK(state.lengths_match);
    CHECK(state.statuses_prime);

    reset_parts(&state, 1);
    CHECK_EQUAL(pc_factor_decimal(input, strlen(input), 128, &options, collect_parts, &state), PC_OK);
    CHECK_TEXT(state.text, "3^5");

    /* With the search off, 2^67 - 1 stays whole and is reported composite. */
    options.search_digits = 0;
    reset_parts(&state, 0);
    CHECK_EQUAL(pc_factor_decimal(input, strlen(input), 128, &options, collect_parts, &state), PC_OK);
    CHECK_TEXT(state.text, "3^5 147573952589676412927^1c");
    CHECK(!state.statuses_prime);

    /* 2^127 - 1 is prime, but above a proof size of 64 bits it is unknown. */
    pc_factor_options_default(&options);
    options.maximum_proof_bits = 64;
    reset_parts(&state, 0);
    CHECK_EQUAL(pc_factor_decimal("170141183460469231731687303715884105727", 39, 128, &options, collect_parts, &state),
                PC_OK);
    CHECK_TEXT(state.text, "170141183460469231731687303715884105727^1u");

    reset_parts(&state, 0);
    CHECK_EQUAL(pc_factor_decimal("1", 1, 8, NULL, collect_parts, &state), PC_OK);
    CHECK_EQUAL(state.parts, 0);
    CHECK_EQUAL(pc_factor_decimal("0", 1, 8, NULL, collect_parts, &state), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_factor_decimal(input, strlen(input), 128, NULL, NULL, &state), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_factor_decimal(NULL, 0, 128, NULL, collect_parts, &state), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_factor_decimal("12x", 3, 128, NULL, collect_parts, &state), PC_INVALID_NUMBER);
    CHECK_EQUAL(pc_factor_decimal(input, strlen(input), 64, NULL, collect_parts, &state), PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(pc_factor_decimal(input, strlen(input), PC_BIG_INTEGER_CAPACITY_BITS + 1, NULL, collect_parts,
                                  &state),
                PC_INVALID_ARGUMENT);
    pc_factor_options_default(&options);
    options.trial_division_bound = PC_MAXIMUM_TRIAL_DIVISION_BOUND + 1;
    CHECK_EQUAL(pc_factor_decimal(input, strlen(input), 128, &options, collect_parts, &state), PC_INVALID_ARGUMENT);
    pc_factor_options_default(&options);
    options.search_digits = PC_MAXIMUM_SEARCH_DIGITS + 1;
    CHECK_EQUAL(pc_factor_decimal(input, strlen(input), 128, &options, collect_parts, &state), PC_INVALID_ARGUMENT);
}

/*
 * The status and digit count of one part, for a part whose text is far too
 * long to hold in part_visit_state.
 */
struct large_part_state {
    size_t parts;
    size_t last_digits;
    pc_part_status last_status;
};

static int collect_large_parts(const char *digits, size_t digit_count, uint32_t exponent, pc_part_status status,
                               void *user_data) {
    struct large_part_state *state = (struct large_part_state *)user_data;
    (void)digits;
    (void)exponent;
    ++state->parts;
    state->last_digits = digit_count;
    state->last_status = status;
    return 0;
}

/*
 * Writes the decimal digits of multiplier * (2^exponent - 1) into text, which
 * must hold capacity bytes including the terminating zero. Returns the number
 * of digits written, or 0 when the buffer is too small. The digits are built
 * by doubling a decimal value in place, so the test needs no large-number
 * arithmetic of its own.
 */
static size_t write_scaled_mersenne(unsigned multiplier, size_t exponent, char *text, size_t capacity) {
    /* Decimal digits, least significant first. The value starts at 1. */
    unsigned char *digits = (unsigned char *)calloc(capacity, 1);
    size_t count = 1;
    size_t step;
    size_t index;
    if (digits == NULL) {
        return 0;
    }
    digits[0] = 1;
    for (step = 0; step < exponent; ++step) {
        unsigned carry = 0;
        for (index = 0; index < count; ++index) {
            const unsigned doubled = (unsigned)digits[index] * 2u + carry;
            digits[index] = (unsigned char)(doubled % 10u);
            carry = doubled / 10u;
        }
        while (carry != 0) {
            if (count + 1 >= capacity) {
                free(digits);
                return 0;
            }
            digits[count] = (unsigned char)(carry % 10u);
            carry /= 10u;
            ++count;
        }
    }
    /* The last digit of a power of two is 2, 4, 8 or 6, never 0, so taking
       one away from it needs no borrow. */
    digits[0] = (unsigned char)(digits[0] - 1);
    /* Multiply by the multiplier, which is 1 when the plain number is wanted. */
    {
        unsigned carry = 0;
        for (index = 0; index < count; ++index) {
            const unsigned scaled = (unsigned)digits[index] * multiplier + carry;
            digits[index] = (unsigned char)(scaled % 10u);
            carry = scaled / 10u;
        }
        while (carry != 0) {
            if (count + 1 >= capacity) {
                free(digits);
                return 0;
            }
            digits[count] = (unsigned char)(carry % 10u);
            carry /= 10u;
            ++count;
        }
    }
    while (count > 1 && digits[count - 1] == 0) {
        --count;
    }
    if (count + 1 > capacity) {
        free(digits);
        return 0;
    }
    for (index = 0; index < count; ++index) {
        text[index] = (char)('0' + digits[count - 1 - index]);
    }
    text[count] = '\0';
    free(digits);
    return count;
}

/*
 * A part above the 8,192-bit screening limit with a shape of its own is
 * proven when maximum_proof_bits allows it, through the C interface as
 * through the C++ one. 2^9689 - 1 is prime and has 2,917 decimal digits.
 */
static void test_special_form_parts(void) {
    char text[4096];
    const size_t length = write_scaled_mersenne(3, 9689, text, sizeof text);
    struct large_part_state state;
    pc_factor_options options;

    CHECK_EQUAL(length, 2918);
    if (length == 0) {
        return;
    }

    pc_factor_options_default(&options);
    options.maximum_proof_bits = 9689;
    memset(&state, 0, sizeof state);
    CHECK_EQUAL(pc_factor_decimal(text, length, 9696, &options, collect_large_parts, &state), PC_OK);
    CHECK_EQUAL(state.parts, 2);
    CHECK_EQUAL(state.last_digits, 2917);
    CHECK_EQUAL(state.last_status, PC_PART_PRIME);

    /* One bit below the size of the part, the budget forbids the proof. */
    options.maximum_proof_bits = 9688;
    memset(&state, 0, sizeof state);
    CHECK_EQUAL(pc_factor_decimal(text, length, 9696, &options, collect_large_parts, &state), PC_OK);
    CHECK_EQUAL(state.parts, 2);
    CHECK_EQUAL(state.last_status, PC_PART_UNKNOWN);
}

/*
 * Certified orders through the C interface. A C caller builds the list with
 * pc_certified_orders_add, names it in pc_factor_options, and gets the same
 * answers a C++ caller gets, because the library proves every claim again
 * against each part with the same code.
 */
static void test_certified_orders(void) {
    /* 2^1001 - 1. Every prime factor left once the smaller numbers 2^d - 1
       are divided out has order 1,001 for base 2, and 1,001 is 7 * 11 * 13. */
    char text[1024];
    const size_t length = write_scaled_mersenne(1, 1001, text, sizeof text);
    const char *order_primes[3];
    const size_t order_prime_lengths[3] = {1, 2, 2};
    struct large_part_state state;
    pc_factor_options options;
    pc_certified_orders *orders = NULL;
    size_t index;

    order_primes[0] = "7";
    order_primes[1] = "11";
    order_primes[2] = "13";

    CHECK_EQUAL(length, 302);
    if (length == 0) {
        return;
    }

    /* An empty list, and what the functions answer for a null list. */
    CHECK_EQUAL(pc_certified_orders_count(NULL), 0);
    pc_certified_orders_destroy(NULL);
    CHECK_EQUAL(pc_certified_orders_create(NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_certified_orders_create(&orders), PC_OK);
    CHECK(orders != NULL);
    if (orders == NULL) {
        return;
    }
    CHECK_EQUAL(pc_certified_orders_count(orders), 0);

    /* Every way an addition can be refused leaves the list as it was. */
    CHECK_EQUAL(pc_certified_orders_add(NULL, "2", 1, "1001", 4, order_primes, NULL, 3), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_certified_orders_add(orders, NULL, 0, "1001", 4, order_primes, NULL, 3), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, NULL, 0, order_primes, NULL, 3), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, "1001", 4, NULL, NULL, 3), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, "1001", 4, order_primes, NULL, 0), PC_INVALID_ARGUMENT);
    /* No number has more distinct prime divisors than it has bits, so a
       longer list is refused before the array is walked. */
    CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, "1001", 4, order_primes, NULL,
                                        (size_t)PC_BIG_INTEGER_MAX_BITS + 1),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_certified_orders_add(orders, "2x", 2, "1001", 4, order_primes, NULL, 3), PC_INVALID_NUMBER);
    CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, "100x", 4, order_primes, NULL, 3), PC_INVALID_NUMBER);
    {
        const char *with_a_null_entry[3];
        with_a_null_entry[0] = "7";
        with_a_null_entry[1] = NULL;
        with_a_null_entry[2] = "13";
        CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, "1001", 4, with_a_null_entry, NULL, 3),
                    PC_INVALID_ARGUMENT);
    }
    {
        /* 40,000 nines need about 132,900 bits, more than the library holds. */
        static char too_long[40001];
        memset(too_long, '9', sizeof too_long - 1);
        too_long[sizeof too_long - 1] = '\0';
        CHECK_EQUAL(pc_certified_orders_add(orders, too_long, sizeof too_long - 1, "1001", 4, order_primes, NULL, 3),
                    PC_NUMBER_TOO_LARGE);
    }
    CHECK_EQUAL(pc_certified_orders_count(orders), 0);

    /* The lengths may be given, as here, or left out for text that ends with
       a null character, as everywhere else in this test. */
    CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, "1001", 4, order_primes, order_prime_lengths, 3), PC_OK);
    CHECK_EQUAL(pc_certified_orders_count(orders), 1);

    /* With no search and no proofs, nothing but the claim can split the
       280-digit part that the small divisors leave behind. */
    pc_factor_options_default(&options);
    CHECK_EQUAL(options.struct_size, sizeof options);
    CHECK(options.certified_orders == NULL);
    options.search_digits = 0;
    options.maximum_proof_bits = 0;

    memset(&state, 0, sizeof state);
    CHECK_EQUAL(pc_factor_decimal(text, length, 1024, &options, collect_large_parts, &state), PC_OK);
    CHECK_EQUAL(state.parts, 8);
    CHECK_EQUAL(state.last_digits, 280);

    options.certified_orders = orders;
    memset(&state, 0, sizeof state);
    CHECK_EQUAL(pc_factor_decimal(text, length, 1024, &options, collect_large_parts, &state), PC_OK);
    CHECK_EQUAL(state.parts, 12);
    CHECK_EQUAL(state.last_digits, 214);

    /* The list holds at most PC_MAX_CERTIFIED_ORDERS claims. */
    for (index = 1; index < PC_MAX_CERTIFIED_ORDERS; ++index) {
        CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, "1001", 4, order_primes, NULL, 3), PC_OK);
    }
    CHECK_EQUAL(pc_certified_orders_count(orders), PC_MAX_CERTIFIED_ORDERS);
    CHECK_EQUAL(pc_certified_orders_add(orders, "2", 1, "1001", 4, order_primes, NULL, 3), PC_INVALID_ARGUMENT);
    pc_certified_orders_destroy(orders);

    /*
     * p = q^2 + q + 1, with q and p both prime. The base has order q modulo
     * p, and p is below (q + 1)^2, so there is no room in p for two primes
     * that are 1 modulo q. With no search and no proof allowed, the claim is
     * the only thing that can prove p prime.
     */
    {
        static const char p[] = "1208925823378257479512657";
        static const char base[] = "514519148785336698796061";
        static const char q[] = "1099511629487";
        const char *q_primes[1];
        pc_certified_orders *one_claim = NULL;
        q_primes[0] = q;

        pc_factor_options_default(&options);
        options.search_digits = 0;
        options.maximum_proof_bits = 0;
        memset(&state, 0, sizeof state);
        CHECK_EQUAL(pc_factor_decimal(p, strlen(p), 128, &options, collect_large_parts, &state), PC_OK);
        CHECK_EQUAL(state.parts, 1);
        CHECK_EQUAL(state.last_status, PC_PART_UNKNOWN);

        CHECK_EQUAL(pc_certified_orders_create(&one_claim), PC_OK);
        CHECK_EQUAL(pc_certified_orders_add(one_claim, base, strlen(base), q, strlen(q), q_primes, NULL, 1), PC_OK);
        options.certified_orders = one_claim;
        memset(&state, 0, sizeof state);
        CHECK_EQUAL(pc_factor_decimal(p, strlen(p), 128, &options, collect_large_parts, &state), PC_OK);
        CHECK_EQUAL(state.parts, 1);
        CHECK_EQUAL(state.last_status, PC_PART_PRIME);
        pc_certified_orders_destroy(one_claim);
    }

    /*
     * A claim the library refuses. The list of prime divisors is the one
     * input that could lead to a wrong answer, so an incomplete list and a
     * divisor that is not prime are both reported by the call that factors.
     */
    {
        pc_certified_orders *incomplete = NULL;
        pc_certified_orders *not_prime = NULL;
        const char *two_primes[2];
        const char *one_composite[2];
        two_primes[0] = "7";
        two_primes[1] = "11";
        one_composite[0] = "7";
        one_composite[1] = "143";

        CHECK_EQUAL(pc_certified_orders_create(&incomplete), PC_OK);
        CHECK_EQUAL(pc_certified_orders_add(incomplete, "2", 1, "1001", 4, two_primes, NULL, 2), PC_OK);
        pc_factor_options_default(&options);
        options.certified_orders = incomplete;
        memset(&state, 0, sizeof state);
        CHECK_EQUAL(pc_factor_decimal("91", 2, 64, &options, collect_large_parts, &state), PC_INVALID_ARGUMENT);
        CHECK_EQUAL(state.parts, 0);
        pc_certified_orders_destroy(incomplete);

        CHECK_EQUAL(pc_certified_orders_create(&not_prime), PC_OK);
        CHECK_EQUAL(pc_certified_orders_add(not_prime, "2", 1, "1001", 4, one_composite, NULL, 2), PC_OK);
        pc_factor_options_default(&options);
        options.certified_orders = not_prime;
        CHECK_EQUAL(pc_factor_decimal("91", 2, 64, &options, collect_large_parts, &state), PC_INVALID_ARGUMENT);
        pc_certified_orders_destroy(not_prime);
    }

    /* A struct whose size the library does not know is refused, not read. */
    pc_factor_options_default(&options);
    options.struct_size = sizeof options - 1;
    memset(&state, 0, sizeof state);
    CHECK_EQUAL(pc_factor_decimal("91", 2, 64, &options, collect_large_parts, &state), PC_INVALID_ARGUMENT);
    options.struct_size = sizeof options + 1;
    CHECK_EQUAL(pc_factor_decimal("91", 2, 64, &options, collect_large_parts, &state), PC_INVALID_ARGUMENT);
    options.struct_size = 0;
    CHECK_EQUAL(pc_factor_decimal("91", 2, 64, &options, collect_large_parts, &state), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(state.parts, 0);
}

static void test_factoring(void) {
    pc_prime_factor factors[PC_MAX_PRIME_FACTORS_U64];
    size_t count = 99;
    struct range_visit_state state;
    uint64_t prime = UNTOUCHED;
    uint32_t exponent = 0;

    CHECK_EQUAL(pc_factor_u64(360, factors, PC_MAX_PRIME_FACTORS_U64, &count), PC_OK);
    CHECK_EQUAL(count, 3);
    CHECK_EQUAL(factors[0].prime, 2);
    CHECK_EQUAL(factors[0].exponent, 3);
    CHECK_EQUAL(factors[1].prime, 3);
    CHECK_EQUAL(factors[1].exponent, 2);
    CHECK_EQUAL(factors[2].prime, 5);
    CHECK_EQUAL(factors[2].exponent, 1);

    /* 2^64 - 1 has seven prime factors. */
    CHECK_EQUAL(pc_factor_u64(UINT64_MAX, factors, PC_MAX_PRIME_FACTORS_U64, &count), PC_OK);
    CHECK_EQUAL(count, 7);
    CHECK_EQUAL(factors[6].prime, 6700417);
    CHECK_EQUAL(pc_factor_u64(UINT64_MAX, factors, 3, &count), PC_BUFFER_TOO_SMALL);
    CHECK_EQUAL(count, 7);
    CHECK_EQUAL(pc_factor_u64(1, NULL, 0, &count), PC_OK);
    CHECK_EQUAL(count, 0);
    CHECK_EQUAL(pc_factor_u64(0, factors, PC_MAX_PRIME_FACTORS_U64, &count), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_factor_u64(10, factors, PC_MAX_PRIME_FACTORS_U64, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_factor_u64(10, NULL, 2, &count), PC_INVALID_ARGUMENT);

    /* Every n from 1 to 1,000 is visited once; together they hold 2,877 prime factors with multiplicity. */
    memset(&state, 0, sizeof(state));
    CHECK_EQUAL(pc_factor_range_u64(1, 1000, count_range_visits, &state), PC_OK);
    CHECK_EQUAL(state.visited, 1000);
    CHECK_EQUAL(state.last_n, 1000);
    CHECK_EQUAL(state.exponent_total, 2877);
    memset(&state, 0, sizeof(state));
    state.stop_after = 5;
    CHECK_EQUAL(pc_factor_range_u64(UINT64_MAX - 9, UINT64_MAX, count_range_visits, &state), PC_OK);
    CHECK_EQUAL(state.visited, 5);
    CHECK_EQUAL(state.last_n, UINT64_MAX - 5);
    CHECK_EQUAL(pc_factor_range_u64(0, 10, count_range_visits, &state), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_factor_range_u64(11, 10, count_range_visits, &state), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_factor_range_u64(1, 10, NULL, &state), PC_INVALID_ARGUMENT);

    CHECK_EQUAL(pc_prime_power_u64(64, &prime, &exponent), PC_OK);
    CHECK_EQUAL(prime, 2);
    CHECK_EQUAL(exponent, 6);
    prime = UNTOUCHED;
    CHECK_EQUAL(pc_prime_power_u64(36, &prime, &exponent), PC_NO_RESULT);
    CHECK_EQUAL(prime, UNTOUCHED);
    CHECK_EQUAL(pc_prime_power_u64(7, &prime, &exponent), PC_NO_RESULT);
    CHECK_EQUAL(pc_prime_power_u64(64, NULL, &exponent), PC_INVALID_ARGUMENT);
}

static void test_modular_helpers(void) {
    uint64_t result = UNTOUCHED;
    uint64_t x = 0;
    uint64_t y = 0;
    uint64_t squares[4] = {0, 0, 0, 0};
    uint64_t lower = 0;
    uint64_t upper = 0;

    CHECK_EQUAL(pc_smallest_nonresidue_u64(71, &result), PC_OK);
    CHECK_EQUAL(result, 7);
    CHECK_EQUAL(pc_smallest_nonresidue_u64(2, &result), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_smallest_nonresidue_u64(91, &result), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_smallest_nonresidue_u64(71, NULL), PC_INVALID_ARGUMENT);

    CHECK_EQUAL(pc_sqrt_mod_prime_u64(2, 7, &result), PC_OK);
    CHECK_EQUAL(result, 3);
    result = UNTOUCHED;
    CHECK_EQUAL(pc_sqrt_mod_prime_u64(3, 7, &result), PC_NO_RESULT);
    CHECK_EQUAL(result, UNTOUCHED);
    CHECK_EQUAL(pc_sqrt_mod_prime_u64(2, 9, &result), PC_INVALID_ARGUMENT);

    /* 2^3 = 8 = 1 (mod 7), so 1 has the cube roots 1, 2, and 4. */
    CHECK_EQUAL(pc_kth_root_mod_prime_u64(1, 3, 7, &result), PC_OK);
    CHECK(result == 1 || result == 2 || result == 4);
    CHECK_EQUAL(pc_kth_root_mod_prime_u64(3, 3, 7, &result), PC_NO_RESULT);
    CHECK_EQUAL(pc_kth_root_mod_prime_u64(3, 0, 7, &result), PC_INVALID_ARGUMENT);

    CHECK_EQUAL(pc_primitive_root_u64(41, &result), PC_OK);
    CHECK_EQUAL(result, 6);
    CHECK_EQUAL(pc_primitive_root_u64(42, &result), PC_INVALID_ARGUMENT);

    CHECK_EQUAL(pc_two_squares_u64(65, &x, &y), PC_OK);
    CHECK_EQUAL(x, 8);
    CHECK_EQUAL(y, 1);
    CHECK_EQUAL(pc_two_squares_u64(21, &x, &y), PC_NO_RESULT);
    CHECK_EQUAL(pc_two_squares_u64(65, NULL, &y), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_four_squares_u64(7, squares), PC_OK);
    CHECK_EQUAL(squares[0], 2);
    CHECK_EQUAL(squares[1], 1);
    CHECK_EQUAL(squares[2], 1);
    CHECK_EQUAL(squares[3], 1);
    CHECK_EQUAL(pc_four_squares_u64(7, NULL), PC_INVALID_ARGUMENT);

    CHECK_EQUAL(pc_least_prime_in_progression_u64(1, 10, &result), PC_OK);
    CHECK_EQUAL(result, 11);
    CHECK_EQUAL(pc_next_prime_in_progression_u64(100, 1, 4, &result), PC_OK);
    CHECK_EQUAL(result, 101);
    CHECK_EQUAL(pc_next_prime_in_progression_u64(UINT64_MAX, 1, 4, &result), PC_NO_RESULT);
    CHECK_EQUAL(pc_least_prime_in_progression_u64(2, 4, &result), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_least_prime_in_progression_u64(1, 0, &result), PC_INVALID_ARGUMENT);

    CHECK_EQUAL(pc_prime_count_bounds_u64(100, &lower, &upper), PC_OK);
    CHECK_EQUAL(lower, 25);
    CHECK_EQUAL(upper, 25);
    CHECK_EQUAL(pc_prime_count_bounds_u64(UINT64_MAX, &lower, &upper), PC_OK);
    CHECK(lower <= PC_PRIMES_BELOW_2_TO_64 && PC_PRIMES_BELOW_2_TO_64 <= upper);
    CHECK_EQUAL(pc_prime_count_bounds_u64(100, NULL, &upper), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_nth_prime_bounds_u64(25, &lower, &upper), PC_OK);
    CHECK_EQUAL(lower, 97);
    CHECK_EQUAL(upper, 97);
    CHECK_EQUAL(pc_nth_prime_bounds_u64(0, &lower, &upper), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_nth_prime_bounds_u64(PC_PRIMES_BELOW_2_TO_64 + 1, &lower, &upper), PC_NUMBER_TOO_LARGE);
}

/* ### Primality Proofs And Certificates ### */

#define MERSENNE_89_TEXT "618970019642690137449562111"
/* The product of the smallest primes above 2^100 and above 2^99: 200 bits. */
#define COMPOSITE_200_BIT_TEXT "803469022129495137770981046669401812450909766380349129036779"
/* A strong pseudoprime to every prime base up to 41, so only a proof rejects it. */
#define STRONG_PSEUDOPRIME_TEXT "3317044064679887385961981"

/* The synthetic example of data/certificates/example.txt, without its license lines. */
static const char example_certificate[] = "Prime Capacitor primality certificate\n"
                                          "version 1\n"
                                          "n 77482862946038708833\n"
                                          "# Synthetic example: one elliptic curve step, then one small step.\n"
                                          "step ecpp\n"
                                          "n 77482862946038708833\n"
                                          "a 68229687828960331792\n"
                                          "b 0\n"
                                          "m 77482862942051566610\n"
                                          "q 45847847894705069\n"
                                          "x 47796118116459351577\n"
                                          "y 63916104924829601451\n"
                                          "step small\n"
                                          "n 45847847894705069\n"
                                          "end\n";
#define EXAMPLE_NUMBER_TEXT "77482862946038708833"

/* Holds a copy of the certificate that pc_prove_prime_ecpp_decimal passes to its visitor. */
struct certificate_copy {
    char text[16384];
    size_t length;
    int calls;
};

static void copy_certificate(const char *text, size_t text_length, void *user_data) {
    struct certificate_copy *copy = (struct certificate_copy *)user_data;
    ++copy->calls;
    copy->length = 0;
    if (text_length < sizeof(copy->text)) {
        memcpy(copy->text, text, text_length);
        copy->length = text_length;
    }
}

static void expect_apr_cl(const char *text, pc_proof_result expected) {
    pc_proof_result result = PC_PROOF_UNKNOWN;
    CHECK_EQUAL_FOR(text, pc_prove_prime_apr_cl_decimal(text, strlen(text), PC_APR_CL_MAX_BITS, 1, &result), PC_OK);
    CHECK_EQUAL_FOR(text, result, expected);
}

static void test_proof_values(void) {
    /* Other languages call the library with these numbers, so they must not change. */
    CHECK_EQUAL(PC_PROOF_COMPOSITE, 0);
    CHECK_EQUAL(PC_PROOF_PRIME, 1);
    CHECK_EQUAL(PC_PROOF_UNKNOWN, 2);
    CHECK_EQUAL(PC_CERTIFICATE_VALID, 0);
    CHECK_EQUAL(PC_CERTIFICATE_POINT_ORDER_WRONG, 27);
    CHECK_EQUAL(PC_CERTIFICATE_PROBLEM_COUNT, 28);
    CHECK_EQUAL(PC_APR_CL_MAX_BITS, 4096);
    CHECK_EQUAL(PC_CERTIFICATE_MAX_BITS, 16384);
    CHECK_EQUAL(PC_CERTIFICATE_MAX_BYTES, 33554432);

    /* Every problem, and a value that is not one, has a name and a sentence. */
    for (int value = 0; value <= PC_CERTIFICATE_PROBLEM_COUNT; ++value) {
        const char *name = pc_certificate_problem_name((pc_certificate_problem)value);
        const char *message = pc_certificate_problem_message((pc_certificate_problem)value);
        CHECK(name != NULL && strlen(name) > 0);
        CHECK(message != NULL && strlen(message) > 10 && message[strlen(message) - 1] == '.');
    }
    CHECK_TEXT(pc_certificate_problem_name(PC_CERTIFICATE_POINT_NOT_ON_CURVE), "point_not_on_curve");
    CHECK_TEXT(pc_certificate_problem_name((pc_certificate_problem)PC_CERTIFICATE_PROBLEM_COUNT), "unknown_problem");
}

static void test_apr_cl(void) {
    expect_apr_cl("2", PC_PROOF_PRIME);
    expect_apr_cl("1", PC_PROOF_COMPOSITE);
    expect_apr_cl(MERSENNE_127_TEXT, PC_PROOF_PRIME);
    expect_apr_cl(PRIME_ABOVE_TWO_TO_128_TEXT, PC_PROOF_PRIME);
    expect_apr_cl(STRONG_PSEUDOPRIME_TEXT, PC_PROOF_COMPOSITE);
    expect_apr_cl(COMPOSITE_200_BIT_TEXT, PC_PROOF_COMPOSITE);

    /* Each error leaves the result unchanged. */
    pc_proof_result result = PC_PROOF_UNKNOWN;
    const char *text = MERSENNE_127_TEXT;
    CHECK_EQUAL(pc_prove_prime_apr_cl_decimal(text, strlen(text), PC_APR_CL_MAX_BITS, 1, NULL), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prove_prime_apr_cl_decimal(NULL, 3, PC_APR_CL_MAX_BITS, 1, &result), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prove_prime_apr_cl_decimal(text, strlen(text), PC_APR_CL_MAX_BITS, PC_MAX_THREAD_COUNT + 1, &result),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prove_prime_apr_cl_decimal(text, strlen(text), 0, 1, &result), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prove_prime_apr_cl_decimal(text, strlen(text), PC_APR_CL_MAX_BITS + 1, 1, &result),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prove_prime_apr_cl_decimal("12a", 3, PC_APR_CL_MAX_BITS, 1, &result), PC_INVALID_NUMBER);
    CHECK_EQUAL(pc_prove_prime_apr_cl_decimal(text, strlen(text), 126, 1, &result), PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(result, PC_PROOF_UNKNOWN);
    CHECK_EQUAL(pc_prove_prime_apr_cl_decimal(text, strlen(text), 127, PC_ALL_PROCESSORS, &result), PC_OK);
    CHECK_EQUAL(result, PC_PROOF_PRIME);
}

static void test_ecpp_and_certificates(void) {
    /* The certificate of a prime reaches the visitor once and passes the checker. */
    static struct certificate_copy copy;
    copy.calls = 0;
    pc_proof_result result = PC_PROOF_UNKNOWN;
    const char *text = PRIME_ABOVE_TWO_TO_128_TEXT;
    CHECK_EQUAL(pc_prove_prime_ecpp_decimal(text, strlen(text), PC_CERTIFICATE_MAX_BITS, 2, 1, copy_certificate, &copy,
                                            &result),
                PC_OK);
    CHECK_EQUAL(result, PC_PROOF_PRIME);
    CHECK_EQUAL(copy.calls, 1);
    CHECK(copy.length > 0);
    bool valid = false;
    pc_certificate_problem problem = PC_CERTIFICATE_TOO_LARGE;
    uint64_t line = 99;
    CHECK_EQUAL(pc_check_certificate(copy.text, copy.length, text, strlen(text), PC_CERTIFICATE_MAX_BITS, &valid,
                                     &problem, &line),
                PC_OK);
    CHECK(valid);
    CHECK_EQUAL(problem, PC_CERTIFICATE_VALID);
    CHECK_EQUAL(line, 0);

    /* A composite number gets no certificate, and the visitor may be null. */
    copy.calls = 0;
    CHECK_EQUAL(pc_prove_prime_ecpp_decimal(STRONG_PSEUDOPRIME_TEXT, strlen(STRONG_PSEUDOPRIME_TEXT),
                                            PC_CERTIFICATE_MAX_BITS, 1, 1, copy_certificate, &copy, &result),
                PC_OK);
    CHECK(result != PC_PROOF_PRIME);
    CHECK_EQUAL(copy.calls, 0);
    CHECK_EQUAL(pc_prove_prime_ecpp_decimal(text, strlen(text), PC_CERTIFICATE_MAX_BITS, 1, 7, NULL, NULL, &result),
                PC_OK);
    CHECK_EQUAL(result, PC_PROOF_PRIME);

    /* Errors of the prover leave the result unchanged. */
    result = PC_PROOF_UNKNOWN;
    CHECK_EQUAL(pc_prove_prime_ecpp_decimal(text, strlen(text), PC_CERTIFICATE_MAX_BITS, 1, 1, NULL, NULL, NULL),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prove_prime_ecpp_decimal(text, strlen(text), PC_CERTIFICATE_MAX_BITS + 1, 1, 1, NULL, NULL,
                                            &result),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prove_prime_ecpp_decimal(text, strlen(text), PC_CERTIFICATE_MAX_BITS, PC_MAX_THREAD_COUNT + 1, 1,
                                            NULL, NULL, &result),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prove_prime_ecpp_decimal("-5", 2, PC_CERTIFICATE_MAX_BITS, 1, 1, NULL, NULL, &result),
                PC_INVALID_NUMBER);
    CHECK_EQUAL(pc_prove_prime_ecpp_decimal(text, strlen(text), 64, 1, 1, NULL, NULL, &result), PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(result, PC_PROOF_UNKNOWN);

    /* The example certificate, for its own number and for another one. */
    const size_t example_length = sizeof(example_certificate) - 1;
    CHECK_EQUAL(pc_check_certificate(example_certificate, example_length, EXAMPLE_NUMBER_TEXT,
                                     strlen(EXAMPLE_NUMBER_TEXT), PC_CERTIFICATE_MAX_BITS, &valid, &problem, &line),
                PC_OK);
    CHECK(valid);
    CHECK_EQUAL(problem, PC_CERTIFICATE_VALID);
    CHECK_EQUAL(pc_check_certificate(example_certificate, example_length, "77482862946038708835", 20,
                                     PC_CERTIFICATE_MAX_BITS, &valid, &problem, &line),
                PC_OK);
    CHECK(!valid);
    CHECK_EQUAL(problem, PC_CERTIFICATE_WRONG_NUMBER);
    CHECK_EQUAL(line, 3);

    /* A certificate above the size limit is a verdict, not a status, and no byte of it is read. */
    char *oversized = malloc((size_t)PC_CERTIFICATE_MAX_BYTES + 1);
    CHECK(oversized != NULL);
    if (oversized != NULL) {
        memset(oversized, 'x', (size_t)PC_CERTIFICATE_MAX_BYTES + 1);
        valid = true;
        CHECK_EQUAL(pc_check_certificate(oversized, (size_t)PC_CERTIFICATE_MAX_BYTES + 1, EXAMPLE_NUMBER_TEXT,
                                         strlen(EXAMPLE_NUMBER_TEXT), PC_CERTIFICATE_MAX_BITS, &valid, &problem,
                                         &line),
                    PC_OK);
        CHECK(!valid);
        CHECK_EQUAL(problem, PC_CERTIFICATE_TOO_LARGE);
        CHECK_EQUAL(line, 0);
        free(oversized);
    }

    /* Errors of the checker leave the verdict unchanged. */
    valid = true;
    problem = PC_CERTIFICATE_BAD_NUMBER;
    line = 42;
    CHECK_EQUAL(pc_check_certificate(NULL, 5, EXAMPLE_NUMBER_TEXT, strlen(EXAMPLE_NUMBER_TEXT),
                                     PC_CERTIFICATE_MAX_BITS, &valid, &problem, &line),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_check_certificate(example_certificate, example_length, EXAMPLE_NUMBER_TEXT,
                                     strlen(EXAMPLE_NUMBER_TEXT), PC_CERTIFICATE_MAX_BITS, NULL, &problem, &line),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_check_certificate(example_certificate, example_length, EXAMPLE_NUMBER_TEXT,
                                     strlen(EXAMPLE_NUMBER_TEXT), 0, &valid, &problem, &line),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_check_certificate(example_certificate, example_length, "7748x", 5, PC_CERTIFICATE_MAX_BITS, &valid,
                                     &problem, &line),
                PC_INVALID_NUMBER);
    CHECK_EQUAL(pc_check_certificate(example_certificate, example_length, EXAMPLE_NUMBER_TEXT,
                                     strlen(EXAMPLE_NUMBER_TEXT), 64, &valid, &problem, &line),
                PC_NUMBER_TOO_LARGE);
    CHECK(valid);
    CHECK_EQUAL(problem, PC_CERTIFICATE_BAD_NUMBER);
    CHECK_EQUAL(line, 42);
}

/*
 * Writes the Wagstaff number (2^exponent + 1) / 3 in decimal into text and
 * returns the number of digits, or 0 when they do not fit. For a prime
 * exponent above 3 it passes the strong test to base 2 whether or not it is
 * prime, and it is neither a Mersenne nor a Proth number, so strict mode
 * needs a proof for it.
 */
static size_t write_wagstaff_number(unsigned exponent, char *text, size_t capacity) {
    size_t length = write_power_of_two(exponent, text, capacity);
    if (length == 0) {
        return 0;
    }
    /* 2^exponent ends in 2, 4, 6 or 8, so adding 1 carries nothing. */
    text[length - 1] = (char)(text[length - 1] + 1);
    /* Long division by 3, from the most significant digit. */
    unsigned remainder = 0;
    size_t written = 0;
    for (size_t i = 0; i < length; ++i) {
        const unsigned value = remainder * 10 + (unsigned)(text[i] - '0');
        const char digit = (char)('0' + value / 3);
        remainder = value % 3;
        if (written > 0 || digit != '0') {
            text[written++] = digit;
        }
    }
    text[written] = '\0';
    return remainder == 0 ? written : 0;
}

/* Adds delta, -1 or 1, to the decimal number in text, which must not end up with fewer digits. */
static void add_one_or_minus_one(char *text, size_t length, int delta) {
    for (size_t i = length; i-- > 0;) {
        if (delta > 0) {
            if (text[i] != '9') {
                ++text[i];
                return;
            }
            text[i] = '0';
        } else {
            if (text[i] != '0') {
                --text[i];
                return;
            }
            text[i] = '9';
        }
    }
}

/* ### Constructed Primes ### */

static void test_construct_prime(void) {
    static const size_t sizes[] = {65, 128, 256};
    const size_t size_count = sizeof(sizes) / sizeof(sizes[0]);
    char buffer[PC_DECIMAL_BUFFER_SIZE];
    char again[PC_DECIMAL_BUFFER_SIZE];
    struct certificate_copy copy;
    size_t index;

    CHECK_EQUAL(PC_CONSTRUCTED_PRIME_MIN_BITS, 2);

    for (index = 0; index < size_count; ++index) {
        const size_t bits = sizes[index];
        bool valid = false;
        pc_certificate_problem problem = PC_CERTIFICATE_VALID;
        uint64_t line = 0;

        copy.calls = 0;
        copy.length = 0;
        fill_buffer(buffer, sizeof(buffer));
        CHECK_EQUAL(pc_construct_prime_decimal(bits, 4242, copy_certificate, &copy, buffer, sizeof(buffer)), PC_OK);
        CHECK_EQUAL(copy.calls, 1);

        /* The certificate the visitor received proves the number in the buffer. */
        CHECK_EQUAL(pc_check_certificate(copy.text, copy.length, buffer, strlen(buffer), PC_CERTIFICATE_MAX_BITS,
                                         &valid, &problem, &line),
                    PC_OK);
        CHECK(valid);
        CHECK_EQUAL(problem, PC_CERTIFICATE_VALID);

        /* The same size and seed give the same prime. */
        fill_buffer(again, sizeof(again));
        CHECK_EQUAL(pc_construct_prime_decimal(bits, 4242, NULL, NULL, again, sizeof(again)), PC_OK);
        CHECK_TEXT(again, buffer);
    }

    /* A size outside the range, and a null buffer, are refused. */
    CHECK_EQUAL(pc_construct_prime_decimal(1, 1, NULL, NULL, buffer, sizeof(buffer)), PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_construct_prime_decimal(PC_CERTIFICATE_MAX_BITS + 1, 1, NULL, NULL, buffer, sizeof(buffer)),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_construct_prime_decimal(65, 1, NULL, NULL, NULL, sizeof(buffer)), PC_INVALID_ARGUMENT);

    /* A buffer too small for the digits leaves it untouched and calls nothing. */
    copy.calls = 0;
    fill_buffer(buffer, sizeof(buffer));
    CHECK_EQUAL(pc_construct_prime_decimal(256, 1, copy_certificate, &copy, buffer, 4), PC_BUFFER_TOO_SMALL);
    CHECK_EQUAL(copy.calls, 0);
}

static void test_strict_decimal(void) {
    /* Strict answers for large numbers come from proofs. */
    bool result = false;
    CHECK_EQUAL(pc_is_prime_strict_decimal(MERSENNE_89_TEXT, strlen(MERSENNE_89_TEXT), PC_BIG_INTEGER_MAX_BITS, 1,
                                           &result),
                PC_OK);
    CHECK(result);
    const char *const composites[] = {COMPOSITE_200_BIT_TEXT, STRONG_PSEUDOPRIME_TEXT, TWO_TO_128_TEXT};
    for (size_t i = 0; i < sizeof(composites) / sizeof(composites[0]); ++i) {
        result = true;
        CHECK_EQUAL_FOR(composites[i],
                        pc_is_prime_strict_decimal(composites[i], strlen(composites[i]), PC_BIG_INTEGER_MAX_BITS,
                                                   PC_ALL_PROCESSORS, &result),
                        PC_OK);
        CHECK_EQUAL_FOR(composites[i], result, false);
    }
    result = false;
    CHECK_EQUAL(pc_is_prime_strict_decimal(PRIME_ABOVE_TWO_TO_128_TEXT, strlen(PRIME_ABOVE_TWO_TO_128_TEXT),
                                           PC_BIG_INTEGER_MAX_BITS, 2, &result),
                PC_OK);
    CHECK(result);

    char buffer[PC_DECIMAL_BUFFER_SIZE];
    CHECK_EQUAL(pc_next_prime_strict_decimal(MERSENNE_127_TEXT, strlen(MERSENNE_127_TEXT), PC_BIG_INTEGER_MAX_BITS, 1,
                                             buffer, sizeof(buffer)),
                PC_OK);
    CHECK_TEXT(buffer, PRIME_ABOVE_MERSENNE_127_TEXT);
    CHECK_EQUAL(pc_prev_prime_strict_decimal(MERSENNE_127_TEXT, strlen(MERSENNE_127_TEXT), PC_BIG_INTEGER_MAX_BITS, 1,
                                             buffer, sizeof(buffer)),
                PC_OK);
    CHECK_TEXT(buffer, PRIME_BELOW_MERSENNE_127_TEXT);
    CHECK_EQUAL(pc_prev_prime_strict_decimal("3", 1, PC_BIG_INTEGER_MAX_BITS, 1, buffer, sizeof(buffer)), PC_OK);
    CHECK_TEXT(buffer, "2");
    CHECK_EQUAL(pc_prev_prime_strict_decimal("2", 1, PC_BIG_INTEGER_MAX_BITS, 1, buffer, sizeof(buffer)),
                PC_NO_RESULT);

    /* The usual errors. */
    CHECK_EQUAL(pc_is_prime_strict_decimal(MERSENNE_89_TEXT, strlen(MERSENNE_89_TEXT), PC_BIG_INTEGER_MAX_BITS, 1, NULL),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_is_prime_strict_decimal(MERSENNE_89_TEXT, strlen(MERSENNE_89_TEXT), PC_BIG_INTEGER_MAX_BITS,
                                           PC_MAX_THREAD_COUNT + 1, &result),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_next_prime_strict_decimal(MERSENNE_89_TEXT, strlen(MERSENNE_89_TEXT), PC_BIG_INTEGER_MAX_BITS,
                                             PC_MAX_THREAD_COUNT + 1, buffer, sizeof(buffer)),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_prev_prime_strict_decimal(MERSENNE_89_TEXT, strlen(MERSENNE_89_TEXT), PC_BIG_INTEGER_MAX_BITS,
                                             PC_MAX_THREAD_COUNT + 1, buffer, sizeof(buffer)),
                PC_INVALID_ARGUMENT);
    CHECK_EQUAL(pc_is_prime_strict_decimal("x", 1, PC_BIG_INTEGER_MAX_BITS, 1, &result), PC_INVALID_NUMBER);
    CHECK_EQUAL(pc_next_prime_strict_decimal(MERSENNE_89_TEXT, strlen(MERSENNE_89_TEXT), 88, 1, buffer, sizeof(buffer)),
                PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(pc_next_prime_strict_decimal(MERSENNE_89_TEXT, strlen(MERSENNE_89_TEXT), PC_BIG_INTEGER_MAX_BITS, 1,
                                             buffer, 5),
                PC_BUFFER_TOO_SMALL);

    /*
     * (2^16411 + 1) / 3 has 16,410 bits, more than ECPP accepts, so strict
     * mode has no proof for it and says so after the strong test to base 2.
     * The searches start at it, so they stop there too.
     */
    static char wagstaff[PC_DECIMAL_BUFFER_SIZE];
    const size_t length = write_wagstaff_number(16411, wagstaff, sizeof(wagstaff));
    CHECK(length > 4900);
    if (length == 0) {
        return;
    }
    result = true;
    CHECK_EQUAL(pc_is_prime_strict_decimal(wagstaff, length, PC_BIG_INTEGER_MAX_BITS, 1, &result), PC_NO_PROOF);
    CHECK(result);
    add_one_or_minus_one(wagstaff, length, -1);
    fill_buffer(buffer, sizeof(buffer));
    CHECK_EQUAL(pc_next_prime_strict_decimal(wagstaff, length, PC_BIG_INTEGER_MAX_BITS, 1, buffer, sizeof(buffer)),
                PC_NO_PROOF);
    CHECK(buffer_is_untouched(buffer, sizeof(buffer)));
    add_one_or_minus_one(wagstaff, length, 1);
    add_one_or_minus_one(wagstaff, length, 1);
    fill_buffer(buffer, sizeof(buffer));
    CHECK_EQUAL(pc_prev_prime_strict_decimal(wagstaff, length, PC_BIG_INTEGER_MAX_BITS, 1, buffer, sizeof(buffer)),
                PC_NO_PROOF);
    CHECK(buffer_is_untouched(buffer, sizeof(buffer)));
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
    test_prime_counts();
    test_decimal_constants();
    test_decimal_is_prime();
    test_decimal_searches();
    test_decimal_errors();
    test_decimal_largest_numbers();
    test_decimal_threads();
    test_factoring();
    test_large_factoring();
    test_special_form_parts();
    test_certified_orders();
    test_modular_helpers();
    test_proof_values();
    test_apr_cl();
    test_ecpp_and_certificates();
    test_construct_prime();
    test_strict_decimal();

    if (failure_count != 0) {
        fprintf(stderr, "test-c-interface: %lu of %lu checks failed. Read the messages above to find the first one.\n",
                failure_count, check_count);
        return 1;
    }
    printf("test-c-interface: all %lu checks passed.\n", check_count);
    return 0;
}
