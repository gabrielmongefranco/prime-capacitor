/*
This file is part of Prime Capacitor
test-big-vectors.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-02
Summary: Tests is prime, next prime, and previous prime for large numbers
         against the big-integer test vectors, through the BigInteger
         interface, the 64-bit functions where the value fits, and the C
         functions for decimal numbers, with one thread and with several.
         Also tests the checks of the thread count. The quick tier runs
         every check on the rows of up to 160 bits; --long runs them up to 320
         bits and adds the searches and primes of up to 512 bits.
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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::Mode;
using prime_capacitor::all_processors;
using prime_capacitor::maximum_big_integer_bits;
using prime_capacitor::maximum_thread_count;
using test_support::TierValue;
using OptionalNumber = std::optional<std::uint64_t>;

// ### Test Configuration ###

const char* const vectors_file_name = "test-vectors-big.csv";
const char* const vectors_file_header = "value,isprime,previous-prime,next-prime,category";

// The categories that tools/generate-big-test-vectors.py writes. Each must
// have at least one row, and a row in any other category is reported, so a
// new category needs a matching change here.
const std::vector<std::string>& expected_categories() {
    static const std::vector<std::string> categories = {
        "boundary-64-bit", "powers-of-two", "mersenne", "constructed-prime", "semiprime",
        "carmichael", "strong-pseudoprime", "random", "random-prime",
    };
    return categories;
}

// The file must have at least this many rows. The exact count is not fixed,
// so the file can grow without a change to this test.
constexpr std::size_t minimum_row_count = 100;

// Proving that a number is prime takes time that grows with about the fourth
// power of its bit length. Without the IFMA kernels it takes about 0.08
// seconds at 320 bits and 0.5 seconds at 512 bits in an optimized build, and
// with them about a fifth of that. Each search proves one prime, and so does
// each is_prime call on a prime row. Running every check on every row would
// take about 40 seconds without the IFMA kernels, so the checks are chosen
// this way. Each TierValue holds the setting for the quick tier, then for the
// long tier.
//
// - Rows of up to full_check_maximum_bits bits get every check: is_prime in
//   both modes, is_prime_bounded_base, and both searches in standard mode.
// - Larger rows all get is_prime in standard mode, except that the quick
//   tier leaves out the primes above largest_prime_bits bits. Above 2^64
//   strict mode proves primes with APR-CL, which test-primality-proof checks
//   on these rows, so strict mode and is_prime_bounded_base run only on the
//   larger composite rows, which they reject quickly.
// - Of the larger rows, the first one in each category that has at most
//   large_search_maximum_bits bits also gets both searches in standard mode.
//
// The quick tier takes about 1 second with the IFMA kernels and 4 seconds
// without them, and the long tier about 3 and 14 seconds.
constexpr TierValue<std::size_t> full_check_maximum_bits{160, 320};
constexpr TierValue<std::size_t> large_search_maximum_bits{256, 512};

// The Lucas-Lehmer test proves the Mersenne primes in under a millisecond, so
// the quick tier keeps them at every size.
constexpr TierValue<std::size_t> largest_prime_bits{400, maximum_big_integer_bits};

// The strict searches run for every row of up to 65 bits, whose results can
// lie below 2^64, and for every strict_sample_interval-th other row that gets
// every check. test-primality-proof runs them on more rows.
constexpr std::size_t strict_all_maximum_bits = 65;
constexpr std::size_t strict_sample_interval = 16;

// The C functions run for every c_sample_interval-th row that gets every check.
constexpr std::size_t c_sample_interval = 16;

// The thread counts used for the checks with several threads. An odd count
// leaves the groups of bases unevenly shared, and all_processors uses
// whatever the computer reports. Every composite row and every row with every
// check runs is_prime with threads_for_checks; the rows with every check also
// run is_prime_bounded_base with all_processors.
constexpr unsigned threads_for_checks = 3;

/// One row of the file. The text fields are kept as they are written, so the
/// C functions can be compared with them character for character.
struct BigTestVector {
    std::string value_text;
    BigInteger value;
    bool is_prime = false;
    std::string previous_text;
    BigInteger previous_prime;
    std::string next_text;
    BigInteger next_prime;
    std::string category;
};

/// The checks that one row gets, as chosen by the configuration above.
struct CheckPlan {
    bool left_for_long_tier = false;
    bool all_checks = false;
    bool large_searches = false;
    bool strict_searches = false;
    bool c_functions = false;
};

// ### Load The Test Vectors ###

/// Reads one number field with the library's reader. A field that is not a
/// decimal integer of up to 131,072 bits records a failed check that names the
/// row, and gives no value.
std::optional<BigInteger> read_big_number(const std::string& text, std::size_t row_number) {
    try {
        return BigInteger::from_decimal(text, maximum_big_integer_bits);
    } catch (const std::exception&) {
        test_support::report_failure(vectors_file_name, 0, "",
                                     "Data row " + std::to_string(row_number) + " holds \"" + text +
                                         "\" where a whole number of up to 131,072 bits is needed. "
                                         "Restore the file from the repository.");
        return std::nullopt;
    }
}

std::vector<BigTestVector> load_test_vectors() {
    std::vector<BigTestVector> vectors;
    test_support::CsvRows rows;
    if (!test_support::load_dataset(vectors_file_name, vectors_file_header, rows)) {
        return vectors;
    }
    CHECK_AT(rows.size(), rows.size() >= minimum_row_count);

    std::map<std::string, std::size_t> category_counts;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const std::vector<std::string>& fields = rows[index];
        const std::size_t row_number = index + 1;

        const std::optional<BigInteger> value = read_big_number(fields[0], row_number);
        const std::optional<BigInteger> previous = read_big_number(fields[2], row_number);
        const std::optional<BigInteger> next = read_big_number(fields[3], row_number);
        const bool flag_is_valid = fields[1] == "0" || fields[1] == "1";
        if (!flag_is_valid) {
            test_support::report_failure(vectors_file_name, 0, "",
                                         "Data row " + std::to_string(row_number) + " holds \"" + fields[1] +
                                             "\" where 0 or 1 is needed. Restore the file from the repository.");
        }
        if (!value || !previous || !next || !flag_is_valid) {
            continue;
        }

        BigTestVector vector;
        vector.value_text = fields[0];
        vector.value = *value;
        vector.is_prime = fields[1] == "1";
        vector.previous_text = fields[2];
        vector.previous_prime = *previous;
        vector.next_text = fields[3];
        vector.next_prime = *next;
        vector.category = fields[4];
        ++category_counts[vector.category];

        // The expected results must make sense before the library is held to
        // them. The file writes every number without leading zeros, which
        // the comparisons with the C functions rely on.
        const std::string& label = vector.value_text;
        CHECK_AT(label, vector.previous_prime < vector.value);
        CHECK_AT(label, vector.next_prime > vector.value);
        CHECK_EQUAL_AT(label, vector.value.to_decimal(), vector.value_text);
        CHECK_EQUAL_AT(label, vector.previous_prime.to_decimal(), vector.previous_text);
        CHECK_EQUAL_AT(label, vector.next_prime.to_decimal(), vector.next_text);
        vectors.push_back(std::move(vector));
    }

    for (const std::string& category : expected_categories()) {
        CHECK_AT(category, category_counts[category] >= 1);
    }
    for (const auto& [category, count] : category_counts) {
        CHECK_AT(category, std::find(expected_categories().begin(), expected_categories().end(), category) !=
                               expected_categories().end());
    }
    return vectors;
}

/// Chooses the checks for each row, in file order.
std::vector<CheckPlan> plan_checks(const std::vector<BigTestVector>& vectors) {
    std::vector<CheckPlan> plans(vectors.size());
    std::set<std::string> categories_with_large_row;
    std::size_t full_rows = 0;
    for (std::size_t index = 0; index < vectors.size(); ++index) {
        const BigTestVector& vector = vectors[index];
        const std::size_t bits = vector.value.bit_length();
        CheckPlan& plan = plans[index];
        if (vector.is_prime && bits > largest_prime_bits.value() && vector.category != "mersenne") {
            plan.left_for_long_tier = true;
            continue;
        }
        if (bits > full_check_maximum_bits.value()) {
            plan.large_searches =
                bits <= large_search_maximum_bits.value() && categories_with_large_row.insert(vector.category).second;
            continue;
        }
        plan.all_checks = true;
        plan.strict_searches = bits <= strict_all_maximum_bits || full_rows % strict_sample_interval == 0;
        plan.c_functions = full_rows % c_sample_interval == 0;
        ++full_rows;
    }
    return plans;
}

// ### Check The Library ###

/// Checks the C functions for decimal numbers on one row.
void check_c_functions(const BigTestVector& vector) {
    const std::string& label = vector.value_text;
    const std::string& text = vector.value_text;

    bool c_is_prime = !vector.is_prime;
    CHECK_EQUAL_AT(label, pc_is_prime_decimal(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, &c_is_prime), PC_OK);
    CHECK_EQUAL_AT(label, c_is_prime, vector.is_prime);

    char buffer[PC_DECIMAL_BUFFER_SIZE];
    buffer[0] = '\0';
    CHECK_EQUAL_AT(label, pc_next_prime_decimal(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, buffer, sizeof(buffer)),
                   PC_OK);
    CHECK_EQUAL_AT(label, std::string(buffer), vector.next_text);
    buffer[0] = '\0';
    CHECK_EQUAL_AT(label, pc_prev_prime_decimal(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, buffer, sizeof(buffer)),
                   PC_OK);
    CHECK_EQUAL_AT(label, std::string(buffer), vector.previous_text);

    // The same three operations with several threads.
    c_is_prime = !vector.is_prime;
    CHECK_EQUAL_AT(label,
                   pc_is_prime_decimal_threads(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, threads_for_checks,
                                               &c_is_prime),
                   PC_OK);
    CHECK_EQUAL_AT(label, c_is_prime, vector.is_prime);
    buffer[0] = '\0';
    CHECK_EQUAL_AT(label,
                   pc_next_prime_decimal_threads(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, PC_ALL_PROCESSORS,
                                                 buffer, sizeof(buffer)),
                   PC_OK);
    CHECK_EQUAL_AT(label, std::string(buffer), vector.next_text);
    buffer[0] = '\0';
    CHECK_EQUAL_AT(label,
                   pc_prev_prime_decimal_threads(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, threads_for_checks,
                                                 buffer, sizeof(buffer)),
                   PC_OK);
    CHECK_EQUAL_AT(label, std::string(buffer), vector.previous_text);
}

/// Checks the 64-bit functions on a row whose value fits in 64 bits.
void check_64_bit_functions(const BigTestVector& vector, std::uint64_t n) {
    const std::string& label = vector.value_text;
    CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n), vector.is_prime);
    CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::strict), vector.is_prime);
    CHECK_EQUAL_AT(label, pc_is_prime_u64(n), vector.is_prime);

    // The previous prime is below the value, so it fits as well. The next
    // prime may be 2^64 or more, and then the 64-bit search has no result.
    const OptionalNumber expected_previous = vector.previous_prime.to_uint64();
    const OptionalNumber expected_next = vector.next_prime.to_uint64();
    CHECK_AT(label, expected_previous.has_value());
    for (const Mode mode : {Mode::standard, Mode::strict}) {
        CHECK_EQUAL_AT(label, prime_capacitor::previous_prime(n, mode), expected_previous);
        CHECK_EQUAL_AT(label, prime_capacitor::next_prime(n, mode), expected_next);
    }
}

void check_vector(const BigTestVector& vector, const CheckPlan& plan) {
    const BigInteger& n = vector.value;
    const std::string& label = vector.value_text;

    // ### Every Row ###
    CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n), vector.is_prime);
    if (!vector.is_prime || plan.all_checks) {
        CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::standard, threads_for_checks), vector.is_prime);
    }
    if (const OptionalNumber small = n.to_uint64()) {
        check_64_bit_functions(vector, *small);
    }
    if (plan.large_searches) {
        CHECK_EQUAL_AT(label, prime_capacitor::next_prime(n), vector.next_prime);
        CHECK_EQUAL_AT(label, prime_capacitor::previous_prime(n), vector.previous_prime);
    }
    if (!plan.all_checks) {
        if (!vector.is_prime) {
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::strict), false);
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime_bounded_base(n), false);
        }
        return;
    }

    // ### Rows With Every Check ###
    CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::strict), vector.is_prime);
    CHECK_EQUAL_AT(label, prime_capacitor::is_prime_bounded_base(n), vector.is_prime);
    CHECK_EQUAL_AT(label, prime_capacitor::is_prime_bounded_base(n, all_processors), vector.is_prime);
    CHECK_EQUAL_AT(label, prime_capacitor::next_prime(n), vector.next_prime);
    CHECK_EQUAL_AT(label, prime_capacitor::previous_prime(n), vector.previous_prime);

    if (plan.strict_searches) {
        CHECK_EQUAL_AT(label, prime_capacitor::next_prime(n, Mode::strict), vector.next_prime);
        CHECK_EQUAL_AT(label, prime_capacitor::previous_prime(n, Mode::strict), vector.previous_prime);
    }
    if (plan.c_functions) {
        check_c_functions(vector);
    }
}

void check_vectors(const std::vector<BigTestVector>& vectors) {
    const std::vector<CheckPlan> plans = plan_checks(vectors);
    std::size_t rows_with_every_check = 0;
    std::size_t rows_with_large_searches = 0;
    std::size_t rows_with_strict_searches = 0;
    std::size_t rows_with_c_functions = 0;
    std::size_t rows_left_for_long_tier = 0;
    for (std::size_t index = 0; index < vectors.size(); ++index) {
        if (plans[index].left_for_long_tier) {
            ++rows_left_for_long_tier;
            continue;
        }
        check_vector(vectors[index], plans[index]);
        rows_with_every_check += plans[index].all_checks ? 1u : 0u;
        rows_with_large_searches += plans[index].large_searches ? 1u : 0u;
        rows_with_strict_searches += plans[index].strict_searches ? 1u : 0u;
        rows_with_c_functions += plans[index].c_functions ? 1u : 0u;
    }
    // A choice of checks that leaves out a whole kind of check proves less
    // than it seems to, so each kind must run on some rows.
    CHECK_AT(rows_with_every_check, rows_with_every_check >= minimum_row_count);
    CHECK_AT(rows_with_large_searches, rows_with_large_searches >= 1);
    CHECK_AT(rows_with_strict_searches, rows_with_strict_searches >= 1);
    CHECK_AT(rows_with_c_functions, rows_with_c_functions >= 1);
    CHECK_AT(rows_left_for_long_tier, test_support::long_tier() ? rows_left_for_long_tier == 0
                                                                : rows_left_for_long_tier <= 10);
}

// ### Thread Counts ###

/// Returns true when operation throws std::invalid_argument.
template <typename Operation>
bool throws_invalid_argument(Operation&& operation) {
    try {
        operation();
    } catch (const std::invalid_argument&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

/// Checks the limits of the thread count, and that every count from 1 to the
/// maximum gives the same answers on inputs that are quick to test.
void check_thread_counts() {
    CHECK_EQUAL(maximum_thread_count, 64u);
    CHECK_EQUAL(all_processors, 0u);
    CHECK_EQUAL(PC_MAX_THREAD_COUNT, 64);
    CHECK_EQUAL(PC_ALL_PROCESSORS, 0);
    CHECK_EQUAL(pc_threads_supported(), PRIME_CAPACITOR_TEST_THREADS_SUPPORTED != 0);

    // 2^64 + 13 is the smallest prime above 2^64, and 2^89 - 1 is a Mersenne
    // prime. 2^64 + 1 = 274177 * 67280421310721 is composite with no factor
    // below 1,024, so it reaches the Miller-Rabin tests.
    const BigInteger small_prime = BigInteger::power_of_two(64).plus(13);
    const BigInteger mersenne_89 = BigInteger::power_of_two(89).minus(1);
    const BigInteger composite = BigInteger::power_of_two(64).plus(1);
    const BigInteger below_two_to_64(1000003);

    // ### Counts Above The Maximum ###
    // The count is checked before anything else, for small inputs as well.
    for (const unsigned count : {maximum_thread_count + 1, 1000u, std::numeric_limits<unsigned>::max()}) {
        for (const BigInteger* input : {&below_two_to_64, &small_prime, &composite}) {
            const BigInteger& n = *input;
            const std::string label = n.to_decimal() + " with " + std::to_string(count) + " threads";
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::is_prime(n, Mode::standard, count); }));
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::is_prime(n, Mode::strict, count); }));
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::is_prime_bounded_base(n, count); }));
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::next_prime(n, Mode::standard, count); }));
            CHECK_AT(label,
                     throws_invalid_argument([&] { prime_capacitor::previous_prime(n, Mode::standard, count); }));
        }
        const std::string text = small_prime.to_decimal();
        bool c_result = false;
        char buffer[PC_DECIMAL_BUFFER_SIZE];
        buffer[0] = '#';
        CHECK_EQUAL_AT(count, pc_is_prime_decimal_threads(text.data(), text.size(), 128, count, &c_result),
                       PC_INVALID_ARGUMENT);
        CHECK_EQUAL_AT(count, c_result, false);
        CHECK_EQUAL_AT(count, pc_next_prime_decimal_threads(text.data(), text.size(), 128, count, buffer, sizeof(buffer)),
                       PC_INVALID_ARGUMENT);
        CHECK_EQUAL_AT(count, pc_prev_prime_decimal_threads(text.data(), text.size(), 128, count, buffer, sizeof(buffer)),
                       PC_INVALID_ARGUMENT);
        CHECK_EQUAL_AT(count, buffer[0], '#');
    }

    // ### Every Count Up To The Maximum ###
    // Each count gives the same answer. None of these inputs leaves fewer
    // groups of bases than threads; test-threads checks that case.
    for (unsigned count = 0; count <= maximum_thread_count; ++count) {
        CHECK_EQUAL_AT(count, prime_capacitor::is_prime(small_prime, Mode::standard, count), true);
        CHECK_EQUAL_AT(count, prime_capacitor::is_prime(mersenne_89, Mode::strict, count), true);
        CHECK_EQUAL_AT(count, prime_capacitor::is_prime_bounded_base(composite, count), false);
        CHECK_EQUAL_AT(count, prime_capacitor::is_prime(below_two_to_64, Mode::standard, count), true);
        CHECK_EQUAL_AT(count, prime_capacitor::next_prime(BigInteger::power_of_two(64), Mode::standard, count),
                       small_prime);
        CHECK_EQUAL_AT(count, prime_capacitor::previous_prime(small_prime, Mode::standard, count),
                       std::optional<BigInteger>(BigInteger(PC_LARGEST_PRIME_U64)));
    }
}

void run_tests() {
    check_thread_counts();
    check_vectors(load_test_vectors());
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-big-vectors", argument_count, arguments, run_tests);
}
