/*
This file is part of Prime Capacitor
test-big-vectors.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Tests is prime, next prime, and previous prime for large numbers
         against the big-integer test vectors, through the BigInteger
         interface, the 64-bit functions where the value fits, and the C
         functions for decimal numbers.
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
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::Mode;
using prime_capacitor::maximum_big_integer_bits;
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
// power of its bit length: about 0.2 seconds at 320 bits, 1.2 seconds at 512
// bits, and 2.5 seconds at 607 bits in an optimized build. Each search proves one prime,
// and so does each is_prime call on a prime row. Running every check on every
// row would take about 40 seconds, so the checks are chosen this way:
//
// - Rows of up to full_check_maximum_bits bits get every check: is_prime in
//   both modes, is_prime_bounded_base, and both searches in standard mode.
// - Larger rows all get is_prime in standard mode. Above 2^64 both modes run
//   the same bounded-base test, so strict mode and is_prime_bounded_base run
//   only on the larger composite rows, which they reject quickly.
// - Of the larger rows, the first one in each category that has at most
//   large_search_maximum_bits bits also gets both searches in standard mode.
//
// This keeps the test to about 35 seconds in an optimized build.
constexpr std::size_t full_check_maximum_bits = 320;
constexpr std::size_t large_search_maximum_bits = 512;

// Strict mode differs from standard mode only below 2^64. The strict searches
// run for every row of up to 65 bits, whose results can lie below 2^64, and
// for every strict_sample_interval-th other row that gets every check.
constexpr std::size_t strict_all_maximum_bits = 65;
constexpr std::size_t strict_sample_interval = 16;

// The C functions run for every c_sample_interval-th row that gets every check.
constexpr std::size_t c_sample_interval = 16;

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
    bool all_checks = false;
    bool large_searches = false;
    bool strict_searches = false;
    bool c_functions = false;
};

// ### Load The Test Vectors ###

/// Reads one number field with the library's reader. A field that is not a
/// decimal integer of up to 4,096 bits records a failed check that names the
/// row, and gives no value.
std::optional<BigInteger> read_big_number(const std::string& text, std::size_t row_number) {
    try {
        return BigInteger::from_decimal(text, maximum_big_integer_bits);
    } catch (const std::exception&) {
        test_support::report_failure(vectors_file_name, 0, "",
                                     "Data row " + std::to_string(row_number) + " holds \"" + text +
                                         "\" where a whole number of up to 4,096 bits is needed. "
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
        if (bits > full_check_maximum_bits) {
            plan.large_searches =
                bits <= large_search_maximum_bits && categories_with_large_row.insert(vector.category).second;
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
    for (std::size_t index = 0; index < vectors.size(); ++index) {
        check_vector(vectors[index], plans[index]);
        rows_with_every_check += plans[index].all_checks ? 1 : 0;
        rows_with_large_searches += plans[index].large_searches ? 1 : 0;
        rows_with_strict_searches += plans[index].strict_searches ? 1 : 0;
        rows_with_c_functions += plans[index].c_functions ? 1 : 0;
    }
    // A choice of checks that leaves out a whole kind of check proves less
    // than it seems to, so each kind must run on some rows.
    CHECK_AT(rows_with_every_check, rows_with_every_check >= minimum_row_count);
    CHECK_AT(rows_with_large_searches, rows_with_large_searches >= 1);
    CHECK_AT(rows_with_strict_searches, rows_with_strict_searches >= 1);
    CHECK_AT(rows_with_c_functions, rows_with_c_functions >= 1);
}

void run_tests() {
    check_vectors(load_test_vectors());
}

} // namespace

int main() {
    return test_support::run("test-big-vectors", run_tests);
}
