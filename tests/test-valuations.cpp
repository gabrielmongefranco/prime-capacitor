/*
This file is part of Prime Capacitor
test-valuations.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Tests of the prime exponents in n!, C(n, k), q-factorials, and
         q-binomial coefficients, and of the multiplicative order modulo a
         prime. Small inputs are compared with brute force and with the
         numbers built in full as BigInteger values; large inputs are
         compared with values from tools/check-valuation-values.py and with
         the figures of GitHub issue #8.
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
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/valuations.hpp"

#include "test-support.hpp"

// Where expected values come from:
// - "issue #8" means GitHub issue #8 of this project, comment 7250565839.
//   Its section 1 gives the (2, 64, 32) example, and its section 2 gives the
//   trillion-term table and the counts of 6,897 and 117,249 direct checks:
//   https://github.com/gabrielmongefranco/prime-capacitor/issues/8#issuecomment-7250565839
// - "check script" means tools/check-valuation-values.py. It uses only
//   Python's own integers and finds each value in at least two separate ways.
//   q-factorial and q-binomial values come from the formulas of issue #8,
//   from counting the j <= n for which p^i divides R_j(q), and, for numbers
//   small enough to build, from dividing the full number by p. Exponents in
//   n! and C(n, k) come from Legendre's formula, from division when the
//   number is small enough to build, and, for C(n, k), from the carries of
//   k + (n - k) in base p. Multiplicative orders come from repeated
//   multiplication and from a check that no smaller divisor of the order
//   also works. The bit length of [1092]_2! comes from the built number and
//   from exact bounds that do not build it. Run
//   python3 tools/check-valuation-values.py; it exits with 1 and prints the
//   case when any way gives a value other than the one in this file, or when
//   a case has fewer than two ways.
// - "brute force" and "built in full" mean values computed by this file.

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::binomial_exponent;
using prime_capacitor::factorial_exponent;
using prime_capacitor::largest_64_bit_prime;
using prime_capacitor::multiplicative_order_modulo_prime;
using prime_capacitor::PrimeFactor;
using prime_capacitor::q_binomial_exponent;
using prime_capacitor::q_factorial_exponent;
using test_support::RandomGenerator;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// factorial_exponent is compared with a running sum of exponents for every
/// n below this limit.
constexpr TierValue<std::uint64_t> factorial_brute_force_limit{3001, 20001};

/// binomial_exponent is compared with a count of carries for every n up to
/// this value and every k up to n.
constexpr TierValue<std::uint64_t> binomial_carry_limit{300, 600};

/// binomial_exponent is compared with C(n, k) built in full for every n up to
/// this value.
constexpr TierValue<std::uint64_t> binomial_built_limit{200, 400};

/// multiplicative_order_modulo_prime is compared with brute force for every
/// prime below this limit and every a.
constexpr TierValue<std::uint64_t> order_brute_force_limit{2000, 5000};

/// The number of random 64-bit primes for the order checks.
constexpr TierValue<int> random_order_count{60, 2000};

/// The q-factorials and q-binomials are built in full for every q from 2 to
/// 20, every n up to this value, every k, and every prime up to the prime
/// limit below.
constexpr TierValue<std::size_t> q_built_n_limit{32, 64};
constexpr TierValue<std::uint64_t> q_built_prime_limit{31, 101};

/// The number of random cases that compare q_binomial_exponent with three
/// calls of q_factorial_exponent.
constexpr TierValue<int> random_consistency_count{20000, 1000000};

/// The number of random 64-bit n and k for the binomial carry check.
constexpr TierValue<int> random_binomial_count{20000, 1000000};

constexpr std::uint64_t all_ones = UINT64_MAX;

/// 2^61 - 1, a Mersenne prime.
constexpr std::uint64_t mersenne_61 = (std::uint64_t{1} << 61) - 1;

// ### Helpers ###

/// Runs an operation and names the exception it throws, or "no exception".
/// Every message must be a sentence.
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::invalid_argument";
    } catch (const std::overflow_error& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::overflow_error";
    } catch (const std::length_error& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::length_error";
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

/// The exponent of p in a positive x, by dividing until the remainder is not 0.
std::uint64_t exponent_by_division(BigInteger x, std::uint64_t p) {
    const BigInteger divisor(p);
    std::uint64_t exponent = 0;
    for (;;) {
        BigInteger::DivisionResult division = x.divide(divisor);
        if (!division.remainder.is_zero()) {
            return exponent;
        }
        x = division.quotient;
        ++exponent;
    }
}

/// The exponent of p in a positive 64-bit x.
std::uint64_t exponent_in_word(std::uint64_t x, std::uint64_t p) {
    std::uint64_t exponent = 0;
    while (x % p == 0) {
        x /= p;
        ++exponent;
    }
    return exponent;
}

/// The primes from 2 through limit.
std::vector<std::uint64_t> primes_through(std::uint64_t limit) {
    std::vector<std::uint64_t> primes;
    const std::vector<bool> is_prime = test_support::sieve_below(limit + 1);
    for (std::size_t n = 0; n < is_prime.size(); ++n) {
        if (is_prime[n]) {
            primes.push_back(n);
        }
    }
    return primes;
}

/// The number of carries when a and b are added in base p, from the lists of
/// their digits. It shares no code with the library.
std::uint64_t carries_by_digits(std::uint64_t a, std::uint64_t b, std::uint64_t p) {
    std::vector<std::uint64_t> digits_a;
    std::vector<std::uint64_t> digits_b;
    for (; a != 0; a /= p) {
        digits_a.push_back(a % p);
    }
    for (; b != 0; b /= p) {
        digits_b.push_back(b % p);
    }
    digits_a.resize(std::max(digits_a.size(), digits_b.size()) + 1, 0);
    digits_b.resize(digits_a.size(), 0);
    std::uint64_t carries = 0;
    bool carry = false;
    for (std::size_t index = 0; index < digits_a.size(); ++index) {
        // digits_a + digits_b + carry >= p, written so that nothing overflows.
        const std::uint64_t room = p - digits_b[index];
        carry = digits_a[index] + (carry ? 1u : 0u) >= room;
        carries += carry ? 1u : 0u;
    }
    return carries;
}

/// [n]_q! for n = 0 through n_limit, built in full as products of
/// R_j(q) = 1 + q + ... + q^(j - 1).
std::vector<BigInteger> q_factorials(std::uint64_t q, std::size_t n_limit) {
    std::vector<BigInteger> factorials{BigInteger(1)};
    BigInteger repunit(1);
    for (std::size_t n = 1; n <= n_limit; ++n) {
        factorials.push_back(factorials.back().times(repunit));
        repunit = repunit.times(q).plus(1);
    }
    return factorials;
}

// ### Factorial Exponents ###

void check_factorial_exponent() {
    const std::uint64_t limit = factorial_brute_force_limit.value();
    for (const std::uint64_t p : primes_through(61)) {
        std::uint64_t running_sum = 0;
        for (std::uint64_t n = 0; n < limit; ++n) {
            if (n >= 1) {
                running_sum += exponent_in_word(n, p);
            }
            CHECK_EQUAL_AT(n, factorial_exponent(n, p), running_sum);
        }
    }
    // Check script.
    CHECK_EQUAL(factorial_exponent(100, 5), 24u);
    CHECK_EQUAL(factorial_exponent(1000, 3), 498u);
    // n minus its number of one bits, and (n minus its base-3 digit sum) / 2.
    CHECK_EQUAL(factorial_exponent(all_ones, 2), 18446744073709551551u);
    CHECK_EQUAL(factorial_exponent(all_ones, 3), 9223372036854775784u);
    CHECK_EQUAL(factorial_exponent(std::uint64_t{1} << 32, 2), (std::uint64_t{1} << 32) - 1);
    CHECK_EQUAL(factorial_exponent(std::uint64_t{1} << 63, 2), (std::uint64_t{1} << 63) - 1);
    CHECK_EQUAL(factorial_exponent(all_ones, largest_64_bit_prime), 1u);
    CHECK_EQUAL(factorial_exponent(largest_64_bit_prime - 1, largest_64_bit_prime), 0u);
    for (const std::uint64_t p : {std::uint64_t{2}, std::uint64_t{3}, std::uint64_t{1093}, largest_64_bit_prime}) {
        CHECK_EQUAL_AT(p, factorial_exponent(0, p), 0u);
        CHECK_EQUAL_AT(p, factorial_exponent(1, p), 0u);
    }
}

// ### Binomial Exponents ###

void check_binomial_exponent() {
    const std::vector<std::uint64_t> primes = primes_through(31);
    const std::uint64_t carry_limit = binomial_carry_limit.value();
    for (std::uint64_t n = 0; n <= carry_limit; ++n) {
        for (std::uint64_t k = 0; k <= n; ++k) {
            for (const std::uint64_t p : primes) {
                CHECK_EQUAL_AT(n * 1000 + k, binomial_exponent(n, k, p), carries_by_digits(k, n - k, p));
            }
        }
    }

    // C(n, k) built in full, row by row, with C(n, k) = C(n, k - 1) (n - k + 1) / k.
    const std::uint64_t built_limit = binomial_built_limit.value();
    for (std::uint64_t n = 0; n <= built_limit; ++n) {
        BigInteger coefficient(1);
        for (std::uint64_t k = 0; k <= n; ++k) {
            if (k > 0) {
                coefficient = coefficient.times(n - k + 1).divided_by(BigInteger(k));
            }
            for (const std::uint64_t p : primes) {
                CHECK_EQUAL_AT(n * 1000 + k, binomial_exponent(n, k, p), exponent_by_division(coefficient, p));
            }
        }
    }

    // Check script.
    CHECK_EQUAL(binomial_exponent(10, 5, 2), 2u);
    CHECK_EQUAL(binomial_exponent(100, 50, 2), 3u);
    CHECK_EQUAL(binomial_exponent(100, 50, 3), 4u);
    CHECK_EQUAL(binomial_exponent(1000, 500, 7), 0u);
    CHECK_EQUAL(binomial_exponent(all_ones, 0, 2), 0u);
    CHECK_EQUAL(binomial_exponent(all_ones, all_ones, 2), 0u);

    const std::vector<std::uint64_t> random_primes{2, 3, 5, 7, 1093, 1000003, 4294967291u, mersenne_61,
                                                   largest_64_bit_prime};
    RandomGenerator random(0x76616c756174696fu);
    const int count = random_binomial_count.value();
    for (int index = 0; index < count; ++index) {
        const std::uint64_t n = random.next();
        const std::uint64_t k = n == all_ones ? random.next() : random.next_below(n + 1);
        const std::uint64_t p = random_primes[static_cast<std::size_t>(random.next_below(random_primes.size()))];
        CHECK_EQUAL_AT(n, binomial_exponent(n, k, p), carries_by_digits(k, n - k, p));
    }
}

// ### Multiplicative Order ###

void check_order_brute_force() {
    const std::uint64_t limit = order_brute_force_limit.value();
    for (const std::uint64_t p : primes_through(limit - 1)) {
        for (std::uint64_t a = 1; a < p; ++a) {
            std::uint64_t order = 1;
            std::uint64_t power = a;
            while (power != 1) {
                power = power * a % p;
                ++order;
            }
            CHECK_EQUAL_AT(p * 10000 + a, multiplicative_order_modulo_prime(a, p), order);
            // The same residue given as a larger number.
            CHECK_EQUAL_AT(p * 10000 + a, multiplicative_order_modulo_prime(a + p * 1000003, p), order);
            CHECK_EQUAL_AT(p * 10000 + a, multiplicative_order_modulo_prime(all_ones - (all_ones % p) + a - p, p),
                           order);
        }
    }
}

void check_order_examples() {
    // Check script. 1093 and 3511 are the two known Wieferich primes.
    CHECK_EQUAL(multiplicative_order_modulo_prime(2, 1093), 364u);
    CHECK_EQUAL(multiplicative_order_modulo_prime(2, 3511), 1755u);
    CHECK_EQUAL(multiplicative_order_modulo_prime(2, mersenne_61), 61u);
    CHECK_EQUAL(multiplicative_order_modulo_prime(2, 7), 3u);
    for (const std::uint64_t p : {std::uint64_t{2}, std::uint64_t{3}, std::uint64_t{1093}, largest_64_bit_prime}) {
        CHECK_EQUAL_AT(p, multiplicative_order_modulo_prime(1, p), 1u);
        CHECK_EQUAL_AT(p, multiplicative_order_modulo_prime(p + 1, p), 1u);
    }
    CHECK_EQUAL(multiplicative_order_modulo_prime(all_ones, 2), 1u);
    CHECK_EQUAL(multiplicative_order_modulo_prime(3, 2), 1u);
    // p - 1 has order 2 for every odd prime.
    CHECK_EQUAL(multiplicative_order_modulo_prime(largest_64_bit_prime - 1, largest_64_bit_prime), 2u);

    // Random 64-bit primes: a^r = 1 and a^(r / f) != 1 for each prime f of r.
    RandomGenerator random(0x6f72646572u);
    const int count = random_order_count.value();
    for (int index = 0; index < count; ++index) {
        const std::optional<std::uint64_t> p = prime_capacitor::next_prime(random.next() | (std::uint64_t{1} << 63));
        if (!p) {
            continue;
        }
        const std::uint64_t a = random.next();
        if (a % *p == 0) {
            continue;
        }
        const std::uint64_t order = multiplicative_order_modulo_prime(a, *p);
        const std::uint64_t residue = a % *p;
        CHECK_EQUAL_AT(*p, (*p - 1) % order, 0u);
        CHECK_EQUAL_AT(*p, test_support::power_modulo(residue, order, *p), 1u);
        for (const PrimeFactor& found : prime_capacitor::factor(order)) {
            CHECK_AT(*p, test_support::power_modulo(residue, order / found.prime, *p) != 1);
        }
    }
}

void check_order_errors() {
    CHECK_EQUAL(exception_thrown_by([] { multiplicative_order_modulo_prime(0, 7); }), "std::invalid_argument");
    CHECK_EQUAL(exception_thrown_by([] { multiplicative_order_modulo_prime(7, 7); }), "std::invalid_argument");
    CHECK_EQUAL(exception_thrown_by([] { multiplicative_order_modulo_prime(14, 7); }), "std::invalid_argument");
    CHECK_EQUAL(exception_thrown_by([] { multiplicative_order_modulo_prime(0, 2); }), "std::invalid_argument");
    CHECK_EQUAL(exception_thrown_by([] { multiplicative_order_modulo_prime(largest_64_bit_prime,
                                                                            largest_64_bit_prime); }),
                "std::invalid_argument");
    for (const std::uint64_t p : {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{4}, all_ones}) {
        CHECK_EQUAL_AT(p, exception_thrown_by([p] { multiplicative_order_modulo_prime(3, p); }),
                       "std::invalid_argument");
    }
}

// ### q-Factorials And q-Binomials Built In Full ###

/// The check of issue #8: every q from 2 to 20, every n, every k, and every
/// prime, compared with the numbers built in full. With n up to 32 and the
/// primes up to 31 it makes the 6,897 and 117,249 checks that issue #8 reports.
void check_q_exponents_built_in_full() {
    const std::size_t n_limit = q_built_n_limit.value();
    const std::vector<std::uint64_t> primes = primes_through(q_built_prime_limit.value());
    std::uint64_t factorial_cases = 0;
    std::uint64_t binomial_cases = 0;
    for (std::uint64_t q = 2; q <= 20; ++q) {
        const std::vector<BigInteger> factorials = q_factorials(q, n_limit);
        for (std::size_t n = 0; n <= n_limit; ++n) {
            const std::uint64_t input = q * 1000 + n;
            for (const std::uint64_t p : primes) {
                CHECK_EQUAL_AT(input, q_factorial_exponent(q, n, p), exponent_by_division(factorials[n], p));
                ++factorial_cases;
            }
            for (std::size_t k = 0; k <= n; ++k) {
                const BigInteger denominator = factorials[k].times(factorials[n - k]);
                const BigInteger::DivisionResult division = factorials[n].divide(denominator);
                CHECK_AT(input * 1000 + k, division.remainder.is_zero());
                for (const std::uint64_t p : primes) {
                    CHECK_EQUAL_AT(input * 1000 + k, q_binomial_exponent(q, n, k, p),
                                   exponent_by_division(division.quotient, p));
                    ++binomial_cases;
                }
            }
        }
    }
    if (!test_support::long_tier()) {
        CHECK_EQUAL(factorial_cases, 6897u);
        CHECK_EQUAL(binomial_cases, 117249u);
    }
}

/// 1093 is a Wieferich prime: 2^364 - 1 is divisible by 1093^2, so each block
/// of the q-factorial adds 2 instead of 1. With r = 364 and m = 3 the
/// exponent in [1092]_2! is 3 * 2 + v(3!) = 6 (check script). The long tier
/// builds the 596,777-bit number (check script) and divides.
void check_wieferich() {
    CHECK_EQUAL(q_factorial_exponent(2, 1092, 1093), 6u);
    CHECK_EQUAL(q_factorial_exponent(2, 363, 1093), 0u);
    CHECK_EQUAL(q_factorial_exponent(2, 364, 1093), 2u);
    CHECK_EQUAL(q_factorial_exponent(2, 1755, 3511), 2u);
    CHECK_EQUAL(q_binomial_exponent(2, 364, 1, 1093), 2u);
    if (!test_support::long_tier()) {
        return;
    }
    BigInteger product(1);
    for (std::uint64_t j = 1; j <= 1092; ++j) {
        product = product.times(BigInteger::power_of_two(static_cast<std::size_t>(j)).minus(1));
    }
    CHECK_EQUAL(product.bit_length(), std::size_t{596777});
    CHECK_EQUAL(exponent_by_division(product, 1093), 6u);
}

// ### Large Inputs ###

void check_issue_8_table() {
    // Issue #8, also confirmed by the check script.
    const std::uint64_t trillion = 1000000000000u;
    CHECK_EQUAL(q_factorial_exponent(3, trillion, 2), 1499999999987u);
    CHECK_EQUAL(q_factorial_exponent(3, trillion, 5), 312499999997u);
    CHECK_EQUAL(q_binomial_exponent(3, trillion, trillion / 2, 2), 13u);
    CHECK_EQUAL(q_binomial_exponent(3, trillion, trillion / 2, 5), 1u);
    CHECK_EQUAL(q_factorial_exponent(20, trillion, 3), 749999999986u);
    CHECK_EQUAL(q_factorial_exponent(20, trillion, 7), 583333333326u);
}

/// The q-binomial coefficient with q = 2, n = 64, and k = 32 from issue #8: a
/// 1,026-bit number with 3 and 7 twice each and 2^61 - 1 once.
void check_gaussian_example() {
    CHECK_EQUAL(q_binomial_exponent(2, 64, 32, 3), 2u);
    CHECK_EQUAL(q_binomial_exponent(2, 64, 32, 7), 2u);
    CHECK_EQUAL(q_binomial_exponent(2, 64, 32, mersenne_61), 1u);
    const std::vector<BigInteger> factorials = q_factorials(2, 64);
    const BigInteger::DivisionResult division = factorials[64].divide(factorials[32].times(factorials[32]));
    CHECK(division.remainder.is_zero());
    CHECK_EQUAL(division.quotient.bit_length(), std::size_t{1026});
    CHECK_EQUAL(exponent_by_division(division.quotient, 3), 2u);
    CHECK_EQUAL(exponent_by_division(division.quotient, 7), 2u);
    CHECK_EQUAL(exponent_by_division(division.quotient, mersenne_61), 1u);
}

/// Values at the ends of the 64-bit range. The check script confirms every
/// value here except the zeros whose reason is stated next to them.
void check_large_values() {
    // The order of 2 modulo 2^61 - 1 is 61, and m = floor((2^64 - 1) / 61) is
    // below 2^61 - 1, so the answer is m.
    CHECK_EQUAL(q_factorial_exponent(2, all_ones, mersenne_61), 302405640552615600u);
    CHECK_EQUAL(q_binomial_exponent(2, all_ones, std::uint64_t{1} << 63, mersenne_61), 0u);
    CHECK_EQUAL(q_binomial_exponent(2, all_ones, 60, mersenne_61), 1u);
    CHECK_EQUAL(q_binomial_exponent(3, std::uint64_t{1} << 63, std::uint64_t{1} << 62, 2), 1u);
    // q = 2^64 - 2 has order 2 modulo 3, and q^2 - 1 has one factor 3.
    CHECK_EQUAL(q_factorial_exponent(all_ones - 1, 1000, 3), 747u);
    // v_2(6) = 1, so the extra term of the 2-adic formula is 0.
    CHECK_EQUAL(q_factorial_exponent(5, all_ones, 2), 18446744073709551551u);
    // v_2(q + 1) = 64 for q = 2^64 - 1: v_2(1000!) + 500 * 63 = 994 + 31,500.
    CHECK_EQUAL(q_factorial_exponent(all_ones, 1000, 2), 32494u);
    // [n choose 1]_q = R_n(q), which is odd for odd n and has exponent
    // v_2(q + 1) + v_2(1000) - 1 = 66 at 2 for n = 1000 (check script).
    CHECK_EQUAL(q_binomial_exponent(all_ones, 1001, 1, 2), 0u);
    CHECK_EQUAL(q_binomial_exponent(all_ones, 1000, 1, 2), 66u);
    // 2^64 - 1 is divisible by 3 and 5.
    CHECK_EQUAL(q_factorial_exponent(all_ones, 1000, 5), 0u);
    CHECK_EQUAL(q_binomial_exponent(all_ones, 1000, 500, 3), 0u);
    // n = 0 and 1, and k = 0 and n.
    for (const std::uint64_t p : {std::uint64_t{2}, std::uint64_t{3}, std::uint64_t{7}, largest_64_bit_prime}) {
        CHECK_EQUAL_AT(p, q_factorial_exponent(3, 0, p), 0u);
        CHECK_EQUAL_AT(p, q_factorial_exponent(3, 1, p), 0u);
        CHECK_EQUAL_AT(p, q_binomial_exponent(3, 0, 0, p), 0u);
        CHECK_EQUAL_AT(p, q_binomial_exponent(3, all_ones, 0, p), 0u);
        CHECK_EQUAL_AT(p, q_binomial_exponent(3, all_ones, all_ones, p), 0u);
    }
    // p divides q.
    CHECK_EQUAL(q_factorial_exponent(6, 1000, 3), 0u);
    CHECK_EQUAL(q_factorial_exponent(6, 1000, 2), 0u);
    CHECK_EQUAL(q_binomial_exponent(6, 1000, 500, 2), 0u);
    CHECK_EQUAL(q_factorial_exponent(largest_64_bit_prime, all_ones, largest_64_bit_prime), 0u);
}

void check_q_errors() {
    // 27,670,116,110,564,327,358 (check script) does not fit in 64 bits.
    CHECK_EQUAL(exception_thrown_by([] { q_factorial_exponent(3, all_ones, 2); }), "std::overflow_error");
    CHECK_EQUAL(exception_thrown_by([] { q_factorial_exponent(all_ones, all_ones, 2); }), "std::overflow_error");
    CHECK_EQUAL(exception_thrown_by([] { q_factorial_exponent(5, all_ones, 2); }), "no exception");
    for (const std::uint64_t q : {std::uint64_t{0}, std::uint64_t{1}}) {
        CHECK_EQUAL_AT(q, exception_thrown_by([q] { q_factorial_exponent(q, 10, 2); }), "std::invalid_argument");
        CHECK_EQUAL_AT(q, exception_thrown_by([q] { q_binomial_exponent(q, 10, 5, 2); }), "std::invalid_argument");
    }
    for (const std::uint64_t p : {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{4}, all_ones}) {
        CHECK_EQUAL_AT(p, exception_thrown_by([p] { factorial_exponent(10, p); }), "std::invalid_argument");
        CHECK_EQUAL_AT(p, exception_thrown_by([p] { binomial_exponent(10, 5, p); }), "std::invalid_argument");
        CHECK_EQUAL_AT(p, exception_thrown_by([p] { q_factorial_exponent(3, 10, p); }), "std::invalid_argument");
        CHECK_EQUAL_AT(p, exception_thrown_by([p] { q_binomial_exponent(3, 10, 5, p); }), "std::invalid_argument");
    }
    CHECK_EQUAL(exception_thrown_by([] { binomial_exponent(5, 6, 2); }), "std::invalid_argument");
    CHECK_EQUAL(exception_thrown_by([] { binomial_exponent(0, all_ones, 2); }), "std::invalid_argument");
    CHECK_EQUAL(exception_thrown_by([] { q_binomial_exponent(3, 5, 6, 2); }), "std::invalid_argument");
    CHECK_EQUAL(exception_thrown_by([] { q_binomial_exponent(3, 0, 1, 2); }), "std::invalid_argument");
}

// ### Consistency ###

/// q_binomial_exponent must equal the exponent in [n]_q! minus those in
/// [k]_q! and [n - k]_q!, and must not change when k is replaced by n - k.
void check_consistency() {
    const std::vector<std::uint64_t> primes{2,   3,    5,    7,       11,          13,          101,
                                            1093, 3511, 65537, 1000003, 4294967291u, mersenne_61, largest_64_bit_prime};
    RandomGenerator random(0x636f6e73697374u);
    const int count = random_consistency_count.value();
    int compared = 0;
    for (int index = 0; index < count; ++index) {
        const std::uint64_t q = (index & 1) == 0 ? 2 + random.next_below(100) : std::max<std::uint64_t>(2, random.next());
        const std::uint64_t n = random.next_below((std::uint64_t{1} << 40) + 1);
        const std::uint64_t k = random.next_below(n + 1);
        const std::uint64_t p = primes[static_cast<std::size_t>(random.next_below(primes.size()))];
        const std::uint64_t binomial = q_binomial_exponent(q, n, k, p);
        CHECK_EQUAL_AT(n, q_binomial_exponent(q, n, n - k, p), binomial);
        try {
            const std::uint64_t in_n = q_factorial_exponent(q, n, p);
            const std::uint64_t in_k = q_factorial_exponent(q, k, p);
            const std::uint64_t in_rest = q_factorial_exponent(q, n - k, p);
            CHECK_AT(n, in_k <= in_n && in_rest <= in_n - in_k);
            CHECK_EQUAL_AT(n, in_n - in_k - in_rest, binomial);
            ++compared;
        } catch (const std::overflow_error&) {
            // An exponent that does not fit cannot be compared.
        }
    }
    // With n below 2^40 no exponent comes near 2^64, so every case is compared.
    CHECK_EQUAL(compared, count);
}

void run_tests() {
    check_factorial_exponent();
    check_binomial_exponent();
    check_order_brute_force();
    check_order_examples();
    check_order_errors();
    check_q_exponents_built_in_full();
    check_wieferich();
    check_issue_8_table();
    check_gaussian_example();
    check_large_values();
    check_q_errors();
    check_consistency();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-valuations", argument_count, arguments, run_tests);
}
