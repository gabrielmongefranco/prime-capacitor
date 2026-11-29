/*
This file is part of Prime Capacitor
test-vectors.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Tests every operation of the library against the shared test
         vectors, in standard mode and in strict mode, and tests that the
         reader of the dataset files rejects malformed input.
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

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::Mode;
using test_support::ParseOutcome;
using OptionalNumber = std::optional<std::uint64_t>;

// ### Test Configuration ###

const char* const vectors_file_name = "test-vectors.csv";
const char* const vectors_file_header = "value,isprime,previous-prime,next-prime,category";

// The number of rows in each category, as docs/datasets.md states them. A
// file with other counts is damaged or was replaced without updating this test.
const std::map<std::string, std::size_t>& expected_category_counts() {
    static const std::map<std::string, std::size_t> counts = {
        {"edge", 2280},
        {"table-limit", 275},
        {"largest-64-bit-primes", 55},
        {"maximal-gap", 100},
        {"strong-pseudoprime-base-2", 493},
        {"carmichael", 194},
        {"prime-square", 191},
        {"semiprime", 400},
        {"mersenne-and-fermat", 46},
        {"random-prime", 880},
        {"random", 2219},
    };
    return counts;
}
constexpr std::size_t expected_row_count = 7133;

// The number of inputs for which the true next prime does not fit in 64 bits:
// the largest 64-bit prime and the 58 integers above it.
constexpr std::size_t expected_rows_without_next_prime = 59;

// The table limit for the caller-owned table. It lies above the built-in table
// limit, so some vectors are answered from this table and not the built-in one.
constexpr std::uint64_t large_table_limit = 2000000;

struct TestVector {
    std::uint64_t value = 0;
    bool is_prime = false;
    OptionalNumber previous_prime;
    OptionalNumber next_prime;
    std::string category;
};

// ### Load The Test Vectors ###

std::vector<TestVector> load_test_vectors() {
    std::vector<TestVector> vectors;
    test_support::CsvRows rows;
    if (!test_support::load_dataset(vectors_file_name, vectors_file_header, rows)) {
        return vectors;
    }
    CHECK_EQUAL(rows.size(), expected_row_count);

    std::map<std::string, std::size_t> category_counts;
    std::size_t rows_without_next_prime = 0;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const std::vector<std::string>& fields = rows[index];
        const std::size_t row_number = index + 1;
        bool row_is_valid = true;

        const OptionalNumber value = test_support::read_number_field(fields[0], false, vectors_file_name, row_number, row_is_valid);
        const OptionalNumber flag = test_support::read_number_field(fields[1], false, vectors_file_name, row_number, row_is_valid);
        const OptionalNumber previous = test_support::read_number_field(fields[2], true, vectors_file_name, row_number, row_is_valid);

        // The next prime is the true answer, so it can be 2^64 or more. Such a
        // value means that a 64-bit library must report no result.
        OptionalNumber next;
        std::uint64_t parsed_next = 0;
        const ParseOutcome next_outcome = test_support::parse_unsigned_64(fields[3], parsed_next);
        if (next_outcome == ParseOutcome::ok) {
            next = parsed_next;
        } else if (next_outcome == ParseOutcome::too_large) {
            ++rows_without_next_prime;
        } else {
            // Report the field through the shared reader, which names the row.
            test_support::read_number_field(fields[3], false, vectors_file_name, row_number, row_is_valid);
        }
        if (!row_is_valid) {
            continue;
        }

        TestVector vector;
        vector.value = *value;
        CHECK_AT(vector.value, *flag <= 1);
        vector.is_prime = *flag == 1;
        vector.previous_prime = previous;
        vector.next_prime = next;
        vector.category = fields[4];
        ++category_counts[vector.category];

        // The expected results must make sense before the library is held to them.
        if (previous) {
            CHECK_AT(vector.value, *previous < vector.value);
        } else {
            CHECK_AT(vector.value, vector.value <= 2);
        }
        if (next) {
            CHECK_AT(vector.value, *next > vector.value);
        } else {
            CHECK_AT(vector.value, vector.value >= prime_capacitor::largest_64_bit_prime);
        }
        vectors.push_back(vector);
    }

    CHECK_EQUAL(rows_without_next_prime, expected_rows_without_next_prime);
    for (const auto& [category, expected_count] : expected_category_counts()) {
        CHECK_EQUAL_AT(category, category_counts[category], expected_count);
    }
    CHECK_EQUAL(category_counts.size(), expected_category_counts().size());
    return vectors;
}

// ### Check The Library ###

// The C searches must leave the result variable alone when they have no
// result. The variable holds this value before each search.
constexpr std::uint64_t untouched = 0x0123456789ABCDEFu;

/// Checks one search result of the C interface against the expected result.
/// The result variable is passed by reference, so that it is read after the
/// search that is written in the same argument list has stored its result.
void check_c_search(std::uint64_t input, pc_status status, const std::uint64_t& stored, const OptionalNumber& expected) {
    if (expected) {
        CHECK_EQUAL_AT(input, status, PC_OK);
        CHECK_EQUAL_AT(input, stored, *expected);
    } else {
        CHECK_EQUAL_AT(input, status, PC_NO_RESULT);
        CHECK_EQUAL_AT(input, stored, untouched);
    }
}

void check_vectors(const std::vector<TestVector>& vectors) {
    const prime_capacitor::PrimeTable table(large_table_limit);
    pc_table* c_table = nullptr;
    CHECK_EQUAL(pc_table_create(large_table_limit, &c_table), PC_OK);
    CHECK_EQUAL(table.limit(), 2000010u);
    CHECK_EQUAL(pc_table_limit(c_table), 2000010u);

    for (const TestVector& vector : vectors) {
        const std::uint64_t n = vector.value;

        // ### Standard Mode ###
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n), vector.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::standard), vector.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime_fixed_base(n), vector.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n), vector.next_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n, Mode::standard), vector.next_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n), vector.previous_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n, Mode::standard), vector.previous_prime);

        // ### Strict Mode ###
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::strict), vector.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime_bounded_base(n), vector.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n, Mode::strict), vector.next_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n, Mode::strict), vector.previous_prime);

        // ### Caller-Owned Table ###
        CHECK_EQUAL_AT(n, table.is_prime(n), vector.is_prime);
        CHECK_EQUAL_AT(n, table.next_prime(n), vector.next_prime);
        CHECK_EQUAL_AT(n, table.previous_prime(n), vector.previous_prime);

        // ### C Interface ###
        CHECK_EQUAL_AT(n, pc_is_prime_u64(n), vector.is_prime);
        CHECK_EQUAL_AT(n, pc_is_prime_strict_u64(n), vector.is_prime);
        CHECK_EQUAL_AT(n, pc_table_is_prime_u64(c_table, n), vector.is_prime);

        std::uint64_t stored = untouched;
        check_c_search(n, pc_next_prime_u64(n, &stored), stored, vector.next_prime);
        stored = untouched;
        check_c_search(n, pc_prev_prime_u64(n, &stored), stored, vector.previous_prime);
        stored = untouched;
        check_c_search(n, pc_next_prime_strict_u64(n, &stored), stored, vector.next_prime);
        stored = untouched;
        check_c_search(n, pc_prev_prime_strict_u64(n, &stored), stored, vector.previous_prime);
        stored = untouched;
        check_c_search(n, pc_table_next_prime_u64(c_table, n, &stored), stored, vector.next_prime);
        stored = untouched;
        check_c_search(n, pc_table_prev_prime_u64(c_table, n, &stored), stored, vector.previous_prime);
    }
    pc_table_destroy(c_table);
}

// ### Check The Dataset Reader ###

void check_number_parser() {
    std::uint64_t value = 7;
    CHECK_EQUAL(test_support::parse_unsigned_64("0", value), ParseOutcome::ok);
    CHECK_EQUAL(value, 0u);
    CHECK_EQUAL(test_support::parse_unsigned_64("000123", value), ParseOutcome::ok);
    CHECK_EQUAL(value, 123u);
    CHECK_EQUAL(test_support::parse_unsigned_64("18446744073709551615", value), ParseOutcome::ok);
    CHECK_EQUAL(value, UINT64_MAX);
    CHECK_EQUAL(test_support::parse_unsigned_64("18446744073709551610", value), ParseOutcome::ok);
    CHECK_EQUAL(value, UINT64_MAX - 5);

    // A rejected text must leave the value as it was.
    value = 7;
    const char* const too_large_texts[] = {"18446744073709551616", "18446744073709551629", "18446744073709551620",
                                          "99999999999999999999", "184467440737095516150", "1000000000000000000000000000000"};
    for (const char* const text : too_large_texts) {
        CHECK_EQUAL_AT(text, test_support::parse_unsigned_64(text, value), ParseOutcome::too_large);
    }
    const char* const malformed_texts[] = {"-1", "+1", " 1", "1 ", "1,000", "1.0", "1e3", "0x10", "12a", "a", "\xD9\xA1", "1\t"};
    for (const char* const text : malformed_texts) {
        CHECK_EQUAL_AT(text, test_support::parse_unsigned_64(text, value), ParseOutcome::malformed);
    }
    CHECK_EQUAL(test_support::parse_unsigned_64("", value), ParseOutcome::empty);
    CHECK_EQUAL(test_support::parse_unsigned_64(std::string("1\0" "2", 3), value), ParseOutcome::malformed);
    CHECK_EQUAL(value, 7u);
}

/// Reads CSV text with the header of the test vectors. Returns the problem
/// that the reader reports, which is empty when it accepts the text.
std::string read_text(const std::string& text, test_support::CsvRows& rows) {
    std::istringstream input(text);
    return test_support::read_csv(input, vectors_file_header, rows);
}

void check_csv_reader() {
    const std::string header = vectors_file_header;
    test_support::CsvRows rows;

    CHECK(read_text(header + "\n7,1,5,11,edge\n8,0,7,11,edge\n", rows).empty());
    CHECK_EQUAL(rows.size(), 2u);
    rows.clear();
    // A last line without a line ending and Windows line endings are both fine.
    CHECK(read_text(header + "\r\n2,1,,3,edge\r\n3,1,2,5,edge", rows).empty());
    CHECK_EQUAL(rows.size(), 2u);
    if (rows.size() == 2) {
        CHECK_EQUAL(rows[0][2], std::string());
        CHECK_EQUAL(rows[1][4], std::string("edge"));
    }
    rows.clear();
    CHECK(read_text(header + "\n", rows).empty());
    CHECK_EQUAL(rows.size(), 0u);

    // Each of these files is malformed, and the reader must say so.
    const std::string malformed_files[] = {
        "",
        "value,isprime\n7,1\n",
        "Value,isprime,previous-prime,next-prime,category\n",
        header + "\n7,1,5,11\n",
        header + "\n7,1,5,11,edge,extra\n",
        header + "\n7,1,5,11,edge\n\n8,0,7,11,edge\n",
        "7,1,5,11,edge\n",
    };
    for (const std::string& text : malformed_files) {
        rows.clear();
        CHECK_AT(text, !read_text(text, rows).empty());
    }

    // A number field is usable only when it is a whole number below 2^64, or
    // blank where blanks are allowed.
    OptionalNumber number = 5;
    CHECK(!test_support::parse_number_field("12a", false, number));
    CHECK_EQUAL(number, std::nullopt);
    CHECK(!test_support::parse_number_field("12a", true, number));
    CHECK(!test_support::parse_number_field("", false, number));
    CHECK(!test_support::parse_number_field("18446744073709551616", true, number));
    CHECK(!test_support::parse_number_field("-3", true, number));
    CHECK(test_support::parse_number_field("", true, number));
    CHECK_EQUAL(number, std::nullopt);
    CHECK(test_support::parse_number_field("42", false, number));
    CHECK_EQUAL(number, 42u);
}

void run_tests() {
    check_number_parser();
    check_csv_reader();
    check_vectors(load_test_vectors());
}

} // namespace

int main() {
    return test_support::run("test-vectors", run_tests);
}
