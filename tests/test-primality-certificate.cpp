/*
This file is part of Prime Capacitor
test-primality-certificate.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Tests of the public parts of the certificate checker: its limits,
         and the name and the message of every problem it reports, in C++ and
         through the C interface.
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
#include <cstring>
#include <set>
#include <string>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::CertificateProblem;

// ### Limits ###

void check_limits() {
    CHECK_EQUAL(prime_capacitor::maximum_certificate_bits, std::size_t{16384});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_line_length, std::size_t{5000});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_digits, std::size_t{4933});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_bytes, std::size_t{33554432});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_work, std::uint64_t{1} << 28);

    // The digit limit is the number of digits of the largest number of
    // maximum_certificate_bits bits.
    const BigInteger largest = BigInteger::power_of_two(prime_capacitor::maximum_certificate_bits).minus(1);
    CHECK_EQUAL(static_cast<std::uint64_t>(largest.to_decimal().size()),
                std::uint64_t{prime_capacitor::maximum_certificate_digits});

    // A line of the largest number fits within the line limit with its name.
    CHECK(prime_capacitor::maximum_certificate_digits + 2 <= prime_capacitor::maximum_certificate_line_length);
}

// ### Problem Names And Messages ###

/// True when text holds only lowercase letters, digits and underscores, and
/// starts with a letter.
bool is_lowercase_name(const std::string& text) {
    if (text.empty() || text[0] < 'a' || text[0] > 'z') {
        return false;
    }
    for (const char character : text) {
        const bool allowed = (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') ||
                             character == '_';
        if (!allowed) {
            return false;
        }
    }
    return true;
}

/// True when text is a sentence: several words, ending with a period.
bool is_sentence(const std::string& text) {
    return text.size() > 10 && text.back() == '.' && text.find(' ') != std::string::npos;
}

void check_problem_names_and_messages() {
    CHECK_EQUAL(PC_CERTIFICATE_PROBLEM_COUNT, 28);
    std::set<std::string> names;
    std::set<std::string> messages;
    for (int value = 0; value < PC_CERTIFICATE_PROBLEM_COUNT; ++value) {
        const std::string label = "problem " + std::to_string(value);
        const auto problem = static_cast<CertificateProblem>(value);
        const char* name = prime_capacitor::certificate_problem_name(problem);
        const char* message = prime_capacitor::certificate_problem_message(problem);
        CHECK_AT(label, name != nullptr && message != nullptr);
        if (name == nullptr || message == nullptr) {
            continue;
        }
        CHECK_AT(label, is_lowercase_name(name));
        CHECK_AT(label, std::string(name) != "unknown_problem");
        CHECK_AT(label, is_sentence(message));
        names.insert(name);
        messages.insert(message);

        // The C functions give the same text.
        const auto c_problem = static_cast<pc_certificate_problem>(value);
        CHECK_EQUAL_AT(label, std::string(pc_certificate_problem_name(c_problem)), std::string(name));
        CHECK_EQUAL_AT(label, std::string(pc_certificate_problem_message(c_problem)), std::string(message));
    }
    CHECK_EQUAL(static_cast<int>(names.size()), PC_CERTIFICATE_PROBLEM_COUNT);
    CHECK_EQUAL(static_cast<int>(messages.size()), PC_CERTIFICATE_PROBLEM_COUNT);

    // The names match the C++ values and the C values.
    CHECK_EQUAL(std::string(prime_capacitor::certificate_problem_name(CertificateProblem::none)), std::string("none"));
    CHECK_EQUAL(std::string(prime_capacitor::certificate_problem_name(CertificateProblem::point_not_on_curve)),
                std::string("point_not_on_curve"));
    CHECK_EQUAL(std::string(prime_capacitor::certificate_problem_name(CertificateProblem::point_order_wrong)),
                std::string("point_order_wrong"));
    CHECK_EQUAL(static_cast<int>(CertificateProblem::too_large), static_cast<int>(PC_CERTIFICATE_TOO_LARGE));
    CHECK_EQUAL(static_cast<int>(CertificateProblem::point_arithmetic_failed),
                static_cast<int>(PC_CERTIFICATE_POINT_ARITHMETIC_FAILED));
    CHECK_EQUAL(static_cast<int>(prime_capacitor::ProofResult::composite), static_cast<int>(PC_PROOF_COMPOSITE));
    CHECK_EQUAL(static_cast<int>(prime_capacitor::ProofResult::prime), static_cast<int>(PC_PROOF_PRIME));
    CHECK_EQUAL(static_cast<int>(prime_capacitor::ProofResult::unknown), static_cast<int>(PC_PROOF_UNKNOWN));

    // Values that the library does not use still get a name and a sentence.
    for (const int value : {-1, PC_CERTIFICATE_PROBLEM_COUNT, 1000}) {
        const std::string label = "problem " + std::to_string(value);
        const auto problem = static_cast<CertificateProblem>(value);
        CHECK_EQUAL_AT(label, std::string(prime_capacitor::certificate_problem_name(problem)),
                       std::string("unknown_problem"));
        const std::string message = prime_capacitor::certificate_problem_message(problem);
        CHECK_AT(label, is_sentence(message));
        CHECK_AT(label, messages.count(message) == 0);
    }
}

void run_tests() {
    check_limits();
    check_problem_names_and_messages();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-primality-certificate", argument_count, arguments, run_tests);
}
