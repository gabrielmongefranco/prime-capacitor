/*
This file is part of Prime Capacitor
test-datasets.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Tests every operation of the library against the two small datasets,
         which hold the expected results for every integer from 0 through
         100,000.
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
#include <optional>
#include <string>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::Mode;
using OptionalNumber = std::optional<std::uint64_t>;

// ### Test Configuration ###

const char* const tests_file_name = "prime-tests-small.csv";
const char* const tests_file_header = "value,isprime,previous-prime-distance,next-prime-distance";
const char* const primes_file_name = "primes-small.csv";
const char* const primes_file_header = "prime";

// The sizes that docs/datasets.md states. A file of another size is damaged
// or was replaced without updating this test.
constexpr std::size_t expected_test_row_count = 100001;
constexpr std::size_t expected_prime_count = 9592;

// The datasets store each distance as the gap multiplied by this number.
constexpr std::uint64_t prime_year = 31557600;

// This table limit lies inside the dataset, so searches run past the end of
// the table that the caller asked for.
constexpr std::uint64_t small_table_limit = 50000;

/// One row of prime-tests-small.csv, with the distances turned into primes.
struct ExpectedRow {
    std::uint64_t value = 0;
    bool is_prime = false;
    OptionalNumber previous_prime;
    OptionalNumber next_prime;
};

/// A table made through the C interface, destroyed when the test ends.
struct CTable {
    pc_table* handle = nullptr;

    explicit CTable(std::uint64_t limit) { CHECK_EQUAL(pc_table_create(limit, &handle), PC_OK); }
    ~CTable() { pc_table_destroy(handle); }
    CTable(const CTable&) = delete;
    CTable& operator=(const CTable&) = delete;
};

// ### Load The Datasets ###

/// Turns a distance field into a gap. A blank field gives no value.
OptionalNumber read_gap(const std::string& text, std::size_t row_number, bool& row_is_valid) {
    const OptionalNumber distance = test_support::read_number_field(text, true, tests_file_name, row_number, row_is_valid);
    if (!distance) {
        return std::nullopt;
    }
    if (*distance == 0 || *distance % prime_year != 0) {
        row_is_valid = false;
        test_support::report_failure(tests_file_name, 0, "",
                                     "Data row " + std::to_string(row_number) + " holds the distance " + text +
                                         ", which is not a positive multiple of 31,557,600. Restore the file from the repository.");
        return std::nullopt;
    }
    return *distance / prime_year;
}

std::vector<ExpectedRow> load_expected_rows() {
    std::vector<ExpectedRow> expected_rows;
    test_support::CsvRows rows;
    if (!test_support::load_dataset(tests_file_name, tests_file_header, rows)) {
        return expected_rows;
    }
    CHECK_EQUAL(rows.size(), expected_test_row_count);

    for (std::size_t index = 0; index < rows.size(); ++index) {
        const std::vector<std::string>& fields = rows[index];
        const std::size_t row_number = index + 1;
        bool row_is_valid = true;

        ExpectedRow row;
        const OptionalNumber value = test_support::read_number_field(fields[0], false, tests_file_name, row_number, row_is_valid);
        const OptionalNumber flag = test_support::read_number_field(fields[1], false, tests_file_name, row_number, row_is_valid);
        const OptionalNumber previous_gap = read_gap(fields[2], row_number, row_is_valid);
        const OptionalNumber next_gap = read_gap(fields[3], row_number, row_is_valid);
        if (!row_is_valid) {
            continue;
        }

        row.value = *value;
        // The file has one row for each integer, in order, starting at 0.
        CHECK_EQUAL_AT(row_number, row.value, index);
        CHECK_AT(row.value, *flag <= 1);
        row.is_prime = *flag == 1;
        if (previous_gap) {
            CHECK_AT(row.value, *previous_gap <= row.value);
            row.previous_prime = row.value - *previous_gap;
        }
        if (next_gap) {
            row.next_prime = row.value + *next_gap;
        }
        expected_rows.push_back(row);
    }
    return expected_rows;
}

std::vector<std::uint64_t> load_prime_list() {
    std::vector<std::uint64_t> primes;
    test_support::CsvRows rows;
    if (!test_support::load_dataset(primes_file_name, primes_file_header, rows)) {
        return primes;
    }
    CHECK_EQUAL(rows.size(), expected_prime_count);

    for (std::size_t index = 0; index < rows.size(); ++index) {
        bool row_is_valid = true;
        const OptionalNumber prime = test_support::read_number_field(rows[index][0], false, primes_file_name, index + 1, row_is_valid);
        if (row_is_valid) {
            primes.push_back(*prime);
        }
    }
    return primes;
}

// ### Check The Library ###

/// Checks one search result of the C interface against the expected result.
/// The result variable is passed by reference, so that it is read after the
/// search that is written in the same argument list has stored its result.
void check_c_search(std::uint64_t input, pc_status status, const std::uint64_t& stored, const OptionalNumber& expected) {
    if (expected) {
        CHECK_EQUAL_AT(input, status, PC_OK);
        CHECK_EQUAL_AT(input, stored, *expected);
    } else {
        CHECK_EQUAL_AT(input, status, PC_NO_RESULT);
    }
}

void check_rows(const std::vector<ExpectedRow>& rows) {
    const prime_capacitor::PrimeTable small_table(small_table_limit);
    const prime_capacitor::PrimeTable empty_table(0);
    const CTable c_small_table(small_table_limit);
    const CTable c_empty_table(0);
    CHECK_EQUAL(small_table.limit(), 50010u);
    CHECK_EQUAL(empty_table.limit(), 0u);
    CHECK_EQUAL(pc_table_limit(c_small_table.handle), 50010u);
    CHECK_EQUAL(pc_table_limit(c_empty_table.handle), 0u);

    for (const ExpectedRow& row : rows) {
        const std::uint64_t n = row.value;

        // Is prime, by every route the library offers.
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n), row.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::standard), row.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime(n, Mode::strict), row.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime_fixed_base(n), row.is_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::is_prime_bounded_base(n), row.is_prime);
        CHECK_EQUAL_AT(n, small_table.is_prime(n), row.is_prime);
        CHECK_EQUAL_AT(n, empty_table.is_prime(n), row.is_prime);
        CHECK_EQUAL_AT(n, pc_is_prime_u64(n), row.is_prime);
        CHECK_EQUAL_AT(n, pc_is_prime_strict_u64(n), row.is_prime);
        CHECK_EQUAL_AT(n, pc_table_is_prime_u64(c_small_table.handle, n), row.is_prime);
        CHECK_EQUAL_AT(n, pc_table_is_prime_u64(c_empty_table.handle, n), row.is_prime);
        CHECK_EQUAL_AT(n, pc_table_is_prime_u64(nullptr, n), row.is_prime);

        // Next prime and previous prime in C++.
        CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n), row.next_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::next_prime(n, Mode::strict), row.next_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n), row.previous_prime);
        CHECK_EQUAL_AT(n, prime_capacitor::previous_prime(n, Mode::strict), row.previous_prime);
        CHECK_EQUAL_AT(n, small_table.next_prime(n), row.next_prime);
        CHECK_EQUAL_AT(n, small_table.previous_prime(n), row.previous_prime);
        CHECK_EQUAL_AT(n, empty_table.next_prime(n), row.next_prime);
        CHECK_EQUAL_AT(n, empty_table.previous_prime(n), row.previous_prime);

        // The same searches through the C interface.
        std::uint64_t stored = 0;
        check_c_search(n, pc_next_prime_u64(n, &stored), stored, row.next_prime);
        check_c_search(n, pc_prev_prime_u64(n, &stored), stored, row.previous_prime);
        check_c_search(n, pc_next_prime_strict_u64(n, &stored), stored, row.next_prime);
        check_c_search(n, pc_prev_prime_strict_u64(n, &stored), stored, row.previous_prime);
        check_c_search(n, pc_table_next_prime_u64(c_small_table.handle, n, &stored), stored, row.next_prime);
        check_c_search(n, pc_table_prev_prime_u64(c_small_table.handle, n, &stored), stored, row.previous_prime);
        check_c_search(n, pc_table_next_prime_u64(c_empty_table.handle, n, &stored), stored, row.next_prime);
        check_c_search(n, pc_table_prev_prime_u64(c_empty_table.handle, n, &stored), stored, row.previous_prime);
    }
}

/// The prime list and the per-integer file must describe the same primes, and
/// the library must walk the list one prime at a time in both directions.
void check_prime_list(const std::vector<std::uint64_t>& primes, const std::vector<ExpectedRow>& rows) {
    std::size_t primes_in_rows = 0;
    for (const ExpectedRow& row : rows) {
        primes_in_rows += row.is_prime ? 1u : 0u;
    }
    CHECK_EQUAL(primes.size(), primes_in_rows);

    for (std::size_t index = 0; index < primes.size(); ++index) {
        const std::uint64_t prime = primes[index];
        CHECK_AT(prime, prime_capacitor::is_prime(prime));
        CHECK_AT(prime, prime_capacitor::is_prime_fixed_base(prime));
        CHECK_AT(prime, prime_capacitor::is_prime_bounded_base(prime));
        if (prime < rows.size()) {
            CHECK_AT(prime, rows[static_cast<std::size_t>(prime)].is_prime);
        }
        if (index + 1 < primes.size()) {
            CHECK_AT(prime, prime < primes[index + 1]);
            CHECK_EQUAL_AT(prime, prime_capacitor::next_prime(prime), primes[index + 1]);
            CHECK_EQUAL_AT(primes[index + 1], prime_capacitor::previous_prime(primes[index + 1]), prime);
        }
    }
    if (!primes.empty()) {
        CHECK_EQUAL(primes.front(), 2u);
        CHECK_EQUAL(prime_capacitor::previous_prime(primes.front()), std::nullopt);
    }
}

void run_tests() {
    const std::vector<ExpectedRow> rows = load_expected_rows();
    const std::vector<std::uint64_t> primes = load_prime_list();
    check_rows(rows);
    check_prime_list(primes, rows);
}

} // namespace

int main() {
    return test_support::run("test-datasets", run_tests);
}
