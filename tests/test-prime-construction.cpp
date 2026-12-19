/*
This file is part of Prime Capacitor
test-prime-construction.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-19
Last Modified: 2026-12-19
Summary: Checks construct_prime: the size and primality of what it builds,
         that its certificate passes the library's checker, that the same
         seed always gives the same prime, and that the sizes and arguments
         outside its range are refused.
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
#include <stdexcept>
#include <string>
#include <vector>
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::CertificateCheck;
using prime_capacitor::CertificateProblem;
using prime_capacitor::ConstructedPrime;
using prime_capacitor::Mode;
using test_support::TierValue;

/// The sizes built in each tier. The cost grows quickly with the size, so the
/// quick tier stops where the long tier takes over.
const TierValue<std::vector<std::size_t>> built_sizes{{2, 3, 5, 17, 63, 64, 65, 66, 127, 128, 129, 256, 512},
                                                      {2, 3, 5, 17, 63, 64, 65, 66, 127, 128, 129, 256, 512, 1024,
                                                       2048, 3072}};

/// Every constructed prime must have the requested size, be prime by a test
/// that shares none of the construction's reasoning, and carry a certificate
/// that the library's checker accepts for that number.
void check_built_primes() {
    for (const std::size_t bits : built_sizes.value()) {
        const std::string label = std::to_string(bits) + " bits";
        const ConstructedPrime made = prime_capacitor::construct_prime(bits, 0x9E3779B9u);
        CHECK_EQUAL_AT(label, made.prime.bit_length(), bits);
        CHECK_AT(label, prime_capacitor::is_prime(made.prime));
        CHECK_AT(label, prime_capacitor::is_prime(made.prime, Mode::strict));

        const CertificateCheck check = prime_capacitor::check_primality_certificate(made.certificate, made.prime);
        CHECK_AT(label, check.valid);
        CHECK_EQUAL_AT(label, static_cast<int>(check.problem), static_cast<int>(CertificateProblem::none));

        // The certificate proves this number and no other.
        const CertificateCheck other =
            prime_capacitor::check_primality_certificate(made.certificate, made.prime.plus(2));
        CHECK_AT(label, !other.valid);
        CHECK_EQUAL_AT(label, static_cast<int>(other.problem), static_cast<int>(CertificateProblem::wrong_number));
    }
}

/// The result depends only on the size and the seed.
void check_repeatability() {
    for (const std::size_t bits : {65u, 128u, 256u}) {
        const std::string label = std::to_string(bits) + " bits";
        const ConstructedPrime first = prime_capacitor::construct_prime(bits, 7);
        const ConstructedPrime again = prime_capacitor::construct_prime(bits, 7);
        CHECK_EQUAL_AT(label, first.prime.to_decimal(), again.prime.to_decimal());
        CHECK_EQUAL_AT(label, first.certificate, again.certificate);

        const ConstructedPrime other = prime_capacitor::construct_prime(bits, 8);
        CHECK_AT(label, other.prime != first.prime);
        CHECK_EQUAL_AT(label, other.prime.bit_length(), bits);
    }
}

/// A chain is a list of Pocklington steps that ends in one small step, so the
/// number of steps grows with the logarithm of the size, and the certificate
/// stays small enough to check quickly.
void check_certificate_shape() {
    const ConstructedPrime made = prime_capacitor::construct_prime(512, 11);
    std::size_t pocklington_steps = 0;
    std::size_t small_steps = 0;
    std::size_t position = 0;
    while ((position = made.certificate.find("step ", position)) != std::string::npos) {
        if (made.certificate.compare(position, 16, "step pocklington") == 0) {
            ++pocklington_steps;
        } else if (made.certificate.compare(position, 10, "step small") == 0) {
            ++small_steps;
        }
        position += 5;
    }
    CHECK_EQUAL(small_steps, std::size_t{1});
    CHECK(pocklington_steps >= 3 && pocklington_steps <= 5);
    CHECK(made.certificate.size() < 1200);
}

/// Sizes outside the range are refused, and nothing else throws.
void check_refused_sizes() {
    for (const std::size_t bits : {std::size_t{0}, std::size_t{1},
                                   prime_capacitor::maximum_certificate_bits + 1}) {
        bool threw = false;
        try {
            const ConstructedPrime made = prime_capacitor::construct_prime(bits, 1);
            (void)made;
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK_AT(std::to_string(bits) + " bits", threw);
    }
    CHECK_EQUAL(prime_capacitor::minimum_constructed_prime_bits, std::size_t{2});
}

void run_tests() {
    check_built_primes();
    check_repeatability();
    check_certificate_shape();
    check_refused_sizes();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-prime-construction", argument_count, arguments, run_tests);
}
