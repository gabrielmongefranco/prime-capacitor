/*
This file is part of Prime Capacitor
test-ecpp.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Tests of prove_prime_ecpp, elliptic curve primality proving: its size
         limit and its composite answers that need no curve.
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
using prime_capacitor::EcppProof;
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
    CHECK_EQUAL(prime_capacitor::maximum_certificate_bits, std::size_t{16384});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_bits, std::size_t{PC_CERTIFICATE_MAX_BITS});

    // 2^16384 has 16,385 bits, one more than the proof accepts.
    const BigInteger too_large = BigInteger::power_of_two(16384);
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::prove_prime_ecpp(too_large); }),
                std::string("std::length_error"));
    prime_capacitor::EcppOptions options;
    options.thread_count = 2;
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::prove_prime_ecpp(too_large, options); }),
                std::string("std::length_error"));
}

// ### Composite Answers That Need No Curve ###

/// Fails unless the proof answers composite with no certificate.
void check_composite(const BigInteger& n) {
    const EcppProof proof = prime_capacitor::prove_prime_ecpp(n);
    CHECK_EQUAL_AT(n.to_decimal(), proof.result, ProofResult::composite);
    CHECK_AT(n.to_decimal(), proof.certificate.empty());
}

void check_composite_numbers() {
    check_composite(BigInteger(0));
    check_composite(BigInteger(1));
    check_composite(BigInteger(UINT64_MAX));
    check_composite(BigInteger::power_of_two(64));
    check_composite(BigInteger::power_of_two(16383));

    // The square of 2^64 - 59 fails the strong test to base 2.
    const BigInteger prime(prime_capacitor::largest_64_bit_prime);
    check_composite(prime.times(prime));
}

void run_tests() {
    check_limits();
    check_composite_numbers();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-ecpp", argument_count, arguments, run_tests);
}
