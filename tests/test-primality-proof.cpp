/*
This file is part of Prime Capacitor
test-primality-proof.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Tests of the public primality proofs for large numbers that do not
         depend on one method: the thread counts they accept and refuse.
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

#include <exception>
#include <stdexcept>
#include <string>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::ProofResult;

/// The message of the std::invalid_argument that operation throws, or a text
/// that says what happened instead.
template <typename Operation>
std::string invalid_argument_message(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::invalid_argument& error) {
        return error.what();
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

// ### Thread Counts ###

void check_thread_counts() {
    const BigInteger prime(prime_capacitor::largest_64_bit_prime);
    const unsigned too_many = prime_capacitor::maximum_thread_count + 1;

    // The proofs refuse a thread count above the maximum with the message
    // that is_prime gives.
    const std::string expected_message = invalid_argument_message(
        [&] { prime_capacitor::is_prime(prime, prime_capacitor::Mode::standard, too_many); });
    CHECK(expected_message != "no exception");
    CHECK(expected_message.rfind("another exception", 0) != 0);
    CHECK_EQUAL(invalid_argument_message([&] { prime_capacitor::prove_prime_apr_cl(prime, too_many); }),
                expected_message);
    prime_capacitor::EcppOptions options;
    options.thread_count = too_many;
    CHECK_EQUAL(invalid_argument_message([&] { prime_capacitor::prove_prime_ecpp(prime, options); }),
                expected_message);

    // The thread count is checked before the size of the number.
    const BigInteger too_large = BigInteger::power_of_two(20000);
    CHECK_EQUAL(invalid_argument_message([&] { prime_capacitor::prove_prime_apr_cl(too_large, too_many); }),
                expected_message);
    CHECK_EQUAL(invalid_argument_message([&] { prime_capacitor::prove_prime_ecpp(too_large, options); }),
                expected_message);

    // Every count from all_processors (0) to the maximum is accepted.
    for (unsigned count = 0; count <= prime_capacitor::maximum_thread_count; ++count) {
        CHECK_EQUAL_AT("thread count " + std::to_string(count), prime_capacitor::prove_prime_apr_cl(prime, count),
                       ProofResult::prime);
    }
}

void run_tests() {
    check_thread_counts();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-primality-proof", argument_count, arguments, run_tests);
}
