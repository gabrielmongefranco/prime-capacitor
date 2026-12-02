/*
This file is part of Prime Capacitor
test-apr-cl.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Tests of prove_prime_apr_cl, the APR-CL proof for large numbers:
         its size limit and its answers for numbers below 2^64 and for even
         numbers, which do not reach the Jacobi sum test.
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
#include <exception>
#include <stdexcept>
#include <string>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::ProofResult;

/// The name of the exception that operation throws, or "no exception".
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::length_error&) {
        return "std::length_error";
    } catch (const std::invalid_argument&) {
        return "std::invalid_argument";
    } catch (const prime_capacitor::InternalError& error) {
        return std::string("InternalError: ") + error.what();
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

// ### Limits ###

void check_limits() {
    CHECK_EQUAL(prime_capacitor::maximum_apr_cl_bits, std::size_t{4096});
    CHECK_EQUAL(prime_capacitor::maximum_apr_cl_bits, std::size_t{PC_APR_CL_MAX_BITS});

    // 2^4096 has 4,097 bits, one more than the proof accepts.
    const BigInteger too_large = BigInteger::power_of_two(4096);
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::prove_prime_apr_cl(too_large); }),
                std::string("std::length_error"));
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::prove_prime_apr_cl(too_large, 2); }),
                std::string("std::length_error"));
}

// ### Answers That Need No Jacobi Sums ###

void check_small_and_even_numbers() {
    const std::uint64_t largest_prime = prime_capacitor::largest_64_bit_prime;
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(BigInteger(largest_prime)), ProofResult::prime);
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(BigInteger(largest_prime), prime_capacitor::all_processors),
                ProofResult::prime);
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(BigInteger(UINT64_MAX)), ProofResult::composite);
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(BigInteger(0)), ProofResult::composite);
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(BigInteger(1)), ProofResult::composite);
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(BigInteger(2)), ProofResult::prime);
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(BigInteger::power_of_two(64)), ProofResult::composite);
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(BigInteger::power_of_two(4095)), ProofResult::composite);
}

void run_tests() {
    check_limits();
    check_small_and_even_numbers();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-apr-cl", argument_count, arguments, run_tests);
}
