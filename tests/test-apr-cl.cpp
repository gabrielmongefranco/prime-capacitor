/*
This file is part of Prime Capacitor
test-apr-cl.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Tests of the APR-CL proof: the choice of t and s, the Jacobi sums,
         the arithmetic in the cyclotomic rings, sweeps of small numbers with
         a forced small t against a sieve, the branches of condition L_p and
         of the final trial division, agreement with the bounded-base test,
         the test vectors and special forms, hard composite numbers, the
         worked example of Cohen and A. K. Lenstra, injected faults, threads,
         and the size limits.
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

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <iterator>
#include <numeric>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#  include <sys/resource.h>
#  define PRIME_CAPACITOR_TEST_HAS_GETRUSAGE 1
#endif

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#include "apr-cl-parameters.hpp"
#include "apr-cl.hpp"
#include "big-number-arithmetic.hpp"
#include "big-primality.hpp"
#include "cyclotomic-ring.hpp"
#include "jacobi-sums.hpp"

namespace {

namespace detail = prime_capacitor::detail;

using detail::Words;
using prime_capacitor::BigInteger;
using prime_capacitor::ProofResult;
using test_support::TierValue;

// ### Settings ###

// The odd n of the sweep with t = 12 run from 15 to below this limit.
constexpr TierValue<std::uint64_t> t12_sweep_limit{200000, 1000000};

// The sweeps with t = 60 and t = 180 cover this many numbers above the
// largest prime of t * e(t), half of them odd.
constexpr TierValue<std::uint64_t> small_t_window{40000, 400000};

// Random primes and random numbers are compared with the bounded-base test
// from 65 bits up to this many bits. The quick tier stops at 320 bits so that
// this test stays within its 4 s budget in a build without IFMA, where the
// bounded-base test is about 5 times slower; the long tier covers the sizes
// above 320 bits.
constexpr TierValue<std::size_t> bounded_base_bits{320, 1024};

// The Jacobi sums of every t up to this one are checked; the long tier
// checks every listed t.
constexpr TierValue<std::uint64_t> largest_t_for_sums{166320, 21621600};

// ### Helpers ###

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
    } catch (const prime_capacitor::InternalError&) {
        return "InternalError";
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

BigInteger mersenne_number(std::size_t p) {
    return BigInteger::power_of_two(p).minus(1);
}

BigInteger proth_number(std::size_t m) {
    return BigInteger::power_of_two(m).times(3).plus(1);
}

BigInteger from_words(const Words& words) {
    return BigInteger::from_words(words);
}

/// A random odd number with exactly this many bits.
BigInteger random_odd_number(test_support::RandomGenerator& random, std::size_t bits) {
    std::vector<std::uint64_t> words((bits + 63) / 64);
    for (std::uint64_t& word : words) {
        word = random.next();
    }
    const std::size_t top_bits = bits - 64 * (words.size() - 1);
    words.back() &= top_bits == 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << top_bits) - 1;
    words.back() |= std::uint64_t{1} << (top_bits - 1);
    words[0] |= 1u;
    return BigInteger::from_words(words);
}

/// True when the odd n of 5 or more fails the strong test to base, written for
/// these tests with the public arithmetic of BigInteger.
bool fails_strong_test(const BigInteger& n, std::uint64_t base) {
    const BigInteger n_minus_one = n.minus(1);
    std::size_t twos = 0;
    while (n_minus_one.shifted_right(twos).is_even()) {
        ++twos;
    }
    BigInteger value = prime_capacitor::power_modulo(BigInteger(base), n_minus_one.shifted_right(twos), n);
    if (value.compare(BigInteger(1)) == 0 || value.compare(n_minus_one) == 0) {
        return false;
    }
    for (std::size_t round = 1; round < twos; ++round) {
        value = value.times(value).modulo(n);
        if (value.compare(n_minus_one) == 0) {
            return false;
        }
    }
    return true;
}

/// True when n is shown composite by a factor below 10,000 or by a failed
/// strong test to one of the 30 odd prime bases from 3 to 127. Every composite number of
/// these tests is caught this way; a prime never is.
bool shown_composite(const BigInteger& n) {
    for (std::uint64_t divisor = 2; divisor < 10000; ++divisor) {
        if (n.compare(BigInteger(divisor)) > 0 && n.modulo(BigInteger(divisor)).is_zero()) {
            return true;
        }
    }
    if (n.compare(BigInteger(10000)) < 0) {
        return false;
    }
    constexpr std::uint64_t bases[] = {3,  5,  7,  11, 13, 17, 19, 23, 29,  31,  37,  41,  43,  47,  53,
                                       59, 61, 67, 71, 73, 79, 83, 89, 97, 101, 103, 107, 109, 113, 127};
    for (const std::uint64_t base : bases) {
        if (fails_strong_test(n, base)) {
            return true;
        }
    }
    return false;
}

/// Checks the public proof of n against the expected answer. A composite
/// answer for a number that passes the strong test to base 2 is confirmed
/// with a factor or another failed base, as Cohen and A. K. Lenstra (1987),
/// Remark 3.5, advise.
void check_proof(const std::string& label, const BigInteger& n, bool expected_prime, unsigned threads = 1) {
    const ProofResult result = prime_capacitor::prove_prime_apr_cl(n, threads);
    CHECK_EQUAL_AT(label, result, expected_prime ? ProofResult::prime : ProofResult::composite);
    if (result == ProofResult::composite && n.bit_length() > 64 && !n.is_even() &&
        detail::passes_strong_test_to_base_2(n.words())) {
        CHECK_AT(label + " (Remark 3.5 confirmation)", shown_composite(n));
    }
}

/// A shared set of hooks whose counts gather the branches of many runs.
detail::AprClTestHooks& counting_hooks() {
    static detail::AprClTestHooks hooks;
    return hooks;
}

/// The proof of n through the internal entry with hooks.
ProofResult prove_with(const BigInteger& n, const detail::AprClTestHooks& hooks, unsigned threads = 1) {
    return detail::prove_apr_cl(n.words(), threads, &hooks);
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
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::prove_prime_apr_cl(BigInteger(97), 65); }),
                std::string("std::invalid_argument"));
    // 2^4096 - 1 has 4,096 bits and is accepted; it fails the Fermat test to base 2.
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(mersenne_number(4096)), ProofResult::composite);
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

// ### The Choice Of t And s ###

/// The prime factors of value with their exponents, by trial division.
std::vector<std::pair<std::uint64_t, unsigned>> factor_by_trial_division(std::uint64_t value) {
    std::vector<std::pair<std::uint64_t, unsigned>> factors;
    for (std::uint64_t divisor = 2; divisor <= value / divisor; ++divisor) {
        unsigned exponent = 0;
        while (value % divisor == 0) {
            value /= divisor;
            ++exponent;
        }
        if (exponent > 0) {
            factors.emplace_back(divisor, exponent);
        }
    }
    if (value > 1) {
        factors.emplace_back(value, 1u);
    }
    return factors;
}

/// e(t) and its primes q, computed again from the definition with trial
/// division only: 2 * product of q^(v_q(t) + 1) over the primes q with
/// q - 1 | t.
struct EOfT {
    BigInteger value{1};
    std::vector<std::uint64_t> odd_primes;
};

EOfT e_of_t_by_definition(std::uint64_t t) {
    std::vector<std::uint64_t> divisors{1};
    for (const auto& [prime, exponent] : factor_by_trial_division(t)) {
        const std::size_t previous = divisors.size();
        std::uint64_t power = 1;
        for (unsigned count = 0; count < exponent; ++count) {
            power *= prime;
            for (std::size_t index = 0; index < previous; ++index) {
                divisors.push_back(divisors[index] * power);
            }
        }
    }
    EOfT result;
    result.value = BigInteger(2);
    std::set<std::uint64_t> primes;
    for (const std::uint64_t divisor : divisors) {
        if (test_support::is_prime_by_trial_division(divisor + 1)) {
            primes.insert(divisor + 1);
        }
    }
    for (const std::uint64_t q : primes) {
        std::uint64_t exponent = 1;
        for (std::uint64_t rest = t; rest % q == 0; rest /= q) {
            ++exponent;
        }
        for (std::uint64_t count = 0; count < exponent; ++count) {
            result.value = result.value.times(q);
        }
        if (q != 2) {
            result.odd_primes.push_back(q);
        }
    }
    return result;
}

/// The expected properties of each listed t: the largest bit count b such
/// that every n below 2^b has e(t)^2 > n, the number of odd primes q, and the
/// largest q.
struct ListedT {
    std::uint64_t t;
    std::size_t covered_bits;
    std::size_t odd_prime_count;
    std::uint64_t largest_q;
};

constexpr ListedT listed_t_properties[] = {
    {60, 65, 7, 61},
    {180, 102, 10, 181},
    {360, 127, 12, 181},
    {420, 136, 12, 421},
    {840, 165, 14, 421},
    {1260, 206, 17, 631},
    {1680, 222, 18, 421},
    {2520, 270, 21, 2521},
    {5040, 346, 26, 2521},
    {10080, 426, 30, 3361},
    {15120, 527, 35, 15121},
    {25200, 595, 38, 12601},
    {55440, 708, 44, 55441},
    {110880, 912, 53, 110881},
    {166320, 1042, 59, 55441},
    {332640, 1375, 72, 332641},
    {720720, 1577, 80, 180181},
    {1081080, 1747, 85, 540541},
    {1441440, 2001, 97, 180181},
    {2162160, 2321, 108, 540541},
    {3603600, 2636, 119, 1201201},
    {4324320, 3028, 133, 4324321},
    {7207200, 3283, 142, 2402401},
    {8648640, 3514, 150, 4324321},
    {10810800, 3725, 157, 2702701},
    {21621600, 4761, 191, 4324321},
};

void check_listed_t_values() {
    CHECK_EQUAL(std::size(listed_t_properties), detail::apr_cl_t_count);
    BigInteger previous_e(0);
    std::set<std::uint64_t> primes_of_t;
    for (std::size_t index = 0; index < detail::apr_cl_t_count; ++index) {
        const ListedT& expected = listed_t_properties[index];
        const std::uint64_t t = detail::apr_cl_t_value(index);
        CHECK_EQUAL_AT(index, t, expected.t);
        const EOfT e = e_of_t_by_definition(t);

        // The library's factors of e(t) are exactly those of the definition.
        const std::vector<detail::PrimePower> factors = detail::factor_e_of_t(t);
        CHECK_EQUAL_AT(t, from_words(detail::product_of_prime_powers(factors)).compare(e.value), 0);
        std::vector<std::uint64_t> odd_primes;
        for (const detail::PrimePower& factor : factors) {
            if (factor.prime != 2) {
                odd_primes.push_back(factor.prime);
                CHECK_AT(t, (t % (factor.prime - 1)) == 0);
                CHECK_AT(t, test_support::is_prime_by_trial_division(factor.prime));
            }
        }
        CHECK_AT(t, odd_primes == e.odd_primes);
        CHECK_EQUAL_AT(t, e.odd_primes.size(), expected.odd_prime_count);
        CHECK_EQUAL_AT(t, e.odd_primes.back(), expected.largest_q);
        CHECK_AT(t, e.odd_primes.back() <= detail::apr_cl_largest_q_prime);

        // floor(log2(e(t)^2)) is the covered bit count.
        CHECK_EQUAL_AT(t, e.value.times(e.value).bit_length() - 1, expected.covered_bits);
        CHECK_AT(t, e.value.compare(previous_e) > 0);
        previous_e = e.value;
        for (const auto& [prime, exponent] : factor_by_trial_division(t)) {
            static_cast<void>(exponent);
            primes_of_t.insert(prime);
        }
    }
    // The last e(t) covers every number of up to 4,096 bits.
    CHECK(previous_e.times(previous_e).compare(BigInteger::power_of_two(4096)) > 0);

    // The theorem with a = b = 1 needs 2^p not 2 modulo p^2 for every prime p
    // dividing t ([CL84] (8.6), (8.9)(c), (12.2)(a)).
    CHECK(*primes_of_t.rbegin() <= 13u);
    for (const std::uint64_t p : primes_of_t) {
        CHECK_AT(p, test_support::power_modulo(2, p, p * p) != 2);
    }
}

void check_helpers_of_parameters() {
    // scaled_log2 against the exact powers of 2 and a floating-point value.
    for (unsigned bits = 0; bits < 64; ++bits) {
        CHECK_EQUAL_AT(bits, detail::scaled_log2(std::uint64_t{1} << bits), std::uint64_t{bits} << 16);
    }
    test_support::RandomGenerator random(0x5ca1ed);
    for (int count = 0; count < 1000; ++count) {
        const std::uint64_t value = random.next_with_bits(1 + static_cast<unsigned>(random.next_below(50)));
        const double expected = std::log2(static_cast<double>(value)) * 65536.0;
        const double actual = static_cast<double>(detail::scaled_log2(value));
        CHECK_AT(value, actual <= expected + 1.0 && actual >= expected - 2.0);
    }

    // unit_group_exponent against the orders of all units for small s.
    const std::vector<std::vector<detail::PrimePower>> small_s = {
        {{2, 1}}, {{2, 2}}, {{2, 3}}, {{2, 5}, {3, 2}}, {{2, 4}, {3, 2}, {5, 1}, {7, 1}}, {{3, 3}, {5, 2}},
        {{2, 2}, {7, 2}, {13, 1}}};
    for (const std::vector<detail::PrimePower>& factors : small_s) {
        const std::uint64_t s = from_words(detail::product_of_prime_powers(factors)).to_uint64().value();
        std::uint64_t exponent = 1;
        for (std::uint64_t a = 1; a < s; ++a) {
            if (std::gcd(a, s) != 1) {
                continue;
            }
            std::uint64_t order = 1;
            for (std::uint64_t value = a % s; value != 1 % s; value = value * a % s) {
                ++order;
            }
            exponent = exponent / std::gcd(exponent, order) * order;
        }
        CHECK_EQUAL_AT(s, detail::unit_group_exponent(factors), exponent);
    }

    // w(q) = sum of phi(p^k)^2: 61 - 1 = 2^2 * 3 * 5 gives 4 + 4 + 16.
    CHECK_EQUAL(detail::jacobi_sum_cost(61), std::uint64_t{24});
    CHECK_EQUAL(detail::jacobi_sum_cost(3), std::uint64_t{1});
}

/// Checks the parameters that the test chooses for n.
void check_parameters_for(const BigInteger& n) {
    const std::string label = "parameters for a number of " + std::to_string(n.bit_length()) + " bits";
    const std::uint64_t listed_t = detail::select_listed_t(n.words());
    CHECK_AT(label, listed_t != 0);
    if (listed_t == 0) {
        return;
    }
    // The chosen t is the first listed t with e(t)^2 > n.
    for (std::size_t index = 0; index < detail::apr_cl_t_count; ++index) {
        const std::uint64_t t = detail::apr_cl_t_value(index);
        const BigInteger e = e_of_t_by_definition(t).value;
        const bool covers = e.times(e).compare(n) > 0;
        if (t < listed_t) {
            CHECK_AT(label, !covers);
        } else if (t == listed_t) {
            CHECK_AT(label, covers);
        }
    }

    const detail::AprClParameters parameters = detail::choose_parameters(n.words(), listed_t, false);
    const BigInteger s = from_words(parameters.s);
    CHECK_AT(label, s.times(s).compare(n) > 0);
    CHECK_AT(label, from_words(detail::product_of_prime_powers(parameters.s_factors)).compare(s) == 0);
    CHECK_AT(label, listed_t % parameters.t == 0);
    CHECK_EQUAL_AT(label, parameters.t, detail::unit_group_exponent(parameters.s_factors));
    CHECK_AT(label, !parameters.s_factors.empty() && parameters.s_factors[0].prime == 2);

    // s divides e(listed t) and e(t'), so a^t' = 1 modulo s for every unit a.
    const BigInteger e = e_of_t_by_definition(listed_t).value;
    CHECK_AT(label, e.modulo(s).is_zero());
    const BigInteger e_new = e_of_t_by_definition(parameters.t).value;
    CHECK_AT(label, e_new.modulo(s).is_zero());
    for (const std::uint64_t a : {3u, 7u, 1000003u}) {
        bool coprime = true;
        for (const detail::PrimePower& factor : parameters.s_factors) {
            coprime = coprime && a % factor.prime != 0;
        }
        if (coprime) {
            CHECK_AT(label, prime_capacitor::power_modulo(BigInteger(a), BigInteger(parameters.t), s)
                                    .compare(BigInteger(1)) == 0);
        }
    }

    // No odd prime power left in s can be dropped.
    for (const detail::PrimePower& factor : parameters.s_factors) {
        if (factor.prime == 2) {
            continue;
        }
        BigInteger smaller = s;
        for (unsigned count = 0; count < factor.exponent; ++count) {
            smaller = smaller.divided_by(BigInteger(factor.prime));
        }
        CHECK_AT(label, smaller.times(smaller).compare(n) <= 0);
    }
}

void check_parameter_choice() {
    for (const std::size_t bits : {65u, 66u, 100u, 128u, 200u, 256u, 300u, 512u, 600u, 1024u, 1043u, 1500u, 2048u,
                                   3000u, 3515u, 4095u, 4096u}) {
        check_parameters_for(BigInteger::power_of_two(bits - 1).plus(1)); // The smallest odd number of that size.
        check_parameters_for(BigInteger::power_of_two(bits).minus(1));    // The largest.
    }
}

// ### Jacobi Sums ###

/// The sum of zeta^(a log(y) + b log(1 - y)) over y from 2 to q - 1, reduced
/// modulo the cyclotomic polynomial, written for these tests with its own
/// primitive root and logarithms. It is the same Jacobi sum j(chi^a, chi^b) as
/// the library's, taken over y instead of over the exponent x.
std::vector<std::int64_t> direct_jacobi_sum(std::uint64_t q, std::uint64_t p, unsigned k, std::uint64_t a,
                                            std::uint64_t b) {
    std::uint64_t order = 1;
    for (unsigned count = 0; count < k; ++count) {
        order *= p;
    }
    const std::uint64_t step = order / p;
    const std::uint64_t degree = order - step;
    // The least g whose powers reach every unit.
    std::uint64_t g = 2;
    for (;; ++g) {
        std::uint64_t value = 1;
        std::uint64_t steps = 0;
        do {
            value = value * g % q;
            ++steps;
        } while (value != 1);
        if (steps == q - 1) {
            break;
        }
    }
    // The tests call this for q below 1,000 only, so every index fits in size_t.
    const auto index = [](std::uint64_t value) { return static_cast<std::size_t>(value); };
    std::vector<std::uint64_t> logarithm(index(q), 0);
    std::uint64_t value = 1;
    for (std::uint64_t x = 0; x + 1 < q; ++x) {
        logarithm[index(value)] = x;
        value = value * g % q;
    }
    std::vector<std::int64_t> totals(index(order), 0);
    for (std::uint64_t y = 2; y < q; ++y) {
        const std::uint64_t exponent = (a * logarithm[index(y)] + b * logarithm[index(q + 1 - y)]) % order;
        totals[index(exponent)] += 1;
    }
    std::vector<std::int64_t> reduced(index(degree));
    for (std::uint64_t c = 0; c < degree; ++c) {
        reduced[index(c)] = totals[index(c)] - totals[index(degree + c % step)];
    }
    return reduced;
}

/// The Jacobi sum requests of the test for one q: J for each p^k exactly
/// dividing q - 1 with p^k above 2, and J^(3) and J^(*) for p = 2 and k >= 3.
std::vector<detail::JacobiSumRequest> requests_of_test(std::uint64_t q) {
    std::vector<detail::JacobiSumRequest> requests;
    for (const auto& [p, k] : factor_by_trial_division(q - 1)) {
        std::uint64_t order = 1;
        for (unsigned count = 0; count < k; ++count) {
            order *= p;
        }
        if (order == 2) {
            continue;
        }
        requests.push_back({p, k, 1, 1});
        if (p == 2 && k >= 3) {
            requests.push_back({p, k, 2, 1});
            requests.push_back({p, k, 3 * (order / 8), order / 8});
        }
    }
    return requests;
}

void check_jacobi_sums() {
    // ### The Norm Of Every Sum Of The Listed t ###
    std::set<std::uint64_t> primes;
    for (std::size_t index = 0; index < detail::apr_cl_t_count; ++index) {
        const std::uint64_t t = detail::apr_cl_t_value(index);
        if (t > largest_t_for_sums.value()) {
            break;
        }
        for (const detail::PrimePower& factor : detail::factor_e_of_t(t)) {
            if (factor.prime != 2) {
                primes.insert(factor.prime);
            }
        }
    }
    std::size_t sum_count = 0;
    for (const std::uint64_t q : primes) {
        const std::vector<detail::JacobiSumRequest> requests = requests_of_test(q);
        if (requests.empty()) {
            continue;
        }
        const std::vector<detail::SmallCyclotomic> sums = detail::compute_jacobi_sums(q, requests);
        for (std::size_t index = 0; index < sums.size(); ++index) {
            const detail::JacobiSumRequest& request = requests[index];
            CHECK_AT(q, detail::has_norm(request.p, request.k, sums[index], q));
            if (q < 1000) {
                CHECK_AT(q, sums[index] == direct_jacobi_sum(q, request.p, request.k, request.a, request.b));
            }
            ++sum_count;
        }
    }
    CHECK(sum_count > 100);

    // ### Sums For A p^k Below The Full Power Of p In q - 1 ###
    // 17 - 1 = 2^4, 73 - 1 = 2^3 * 3^2, 101 - 1 = 2^2 * 5^2, 433 - 1 = 2^4 * 3^3.
    const std::vector<std::pair<std::uint64_t, detail::JacobiSumRequest>> partial = {
        {17, {2, 2, 1, 1}}, {17, {2, 3, 1, 1}}, {17, {2, 3, 2, 1}}, {17, {2, 3, 3, 1}}, {73, {3, 1, 1, 1}},
        {73, {2, 2, 1, 1}}, {101, {5, 1, 1, 1}}, {433, {3, 2, 1, 1}}, {433, {2, 3, 2, 1}}};
    for (const auto& [q, request] : partial) {
        const std::vector<detail::SmallCyclotomic> sums = detail::compute_jacobi_sums(q, {request});
        CHECK_AT(q, detail::has_norm(request.p, request.k, sums[0], q));
        CHECK_AT(q, sums[0] == direct_jacobi_sum(q, request.p, request.k, request.a, request.b));
    }

    // ### The Norm Check Rejects A Changed Sum ###
    std::vector<detail::SmallCyclotomic> sums = detail::compute_jacobi_sums(61, {{5, 1, 1, 1}});
    CHECK(detail::has_norm(5, 1, sums[0], 61));
    sums[0][1] += 1;
    CHECK(!detail::has_norm(5, 1, sums[0], 61));
    CHECK(!detail::has_norm(5, 1, detail::SmallCyclotomic{1000, 0, 0, 0}, 61));

    // ### Invalid Requests ###
    CHECK_EQUAL(exception_thrown_by([] { detail::compute_jacobi_sums(61, {{7, 1, 1, 1}}); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { detail::compute_jacobi_sums(91, {{3, 1, 1, 1}}); }),
                std::string("std::invalid_argument"));
}

// ### Ring Arithmetic ###

/// The plain value of each coefficient of a ring element.
std::vector<BigInteger> plain_coefficients(const detail::CyclotomicRing& ring, const detail::BigMontgomery& modulus,
                                           const detail::CyclotomicRing::Element& element) {
    std::vector<BigInteger> values;
    for (std::size_t c = 0; c < ring.degree(); ++c) {
        values.push_back(from_words(detail::from_montgomery(modulus, element.data() + c * ring.coefficient_words())));
    }
    return values;
}

/// Builds the element whose plain coefficients are values, each below n.
detail::CyclotomicRing::Element element_from(const detail::CyclotomicRing& ring, const detail::BigMontgomery& modulus,
                                             const std::vector<BigInteger>& values) {
    detail::CyclotomicRing::Element element = ring.zero();
    for (std::size_t c = 0; c < ring.degree(); ++c) {
        const Words montgomery = detail::to_montgomery(modulus, values[c].words());
        for (std::size_t w = 0; w < ring.coefficient_words(); ++w) {
            element[c * ring.coefficient_words() + w] = montgomery[w];
        }
    }
    return element;
}

/// a * b reduced modulo the p^k-th cyclotomic polynomial and modulo n, with
/// the public arithmetic of BigInteger.
std::vector<BigInteger> naive_product(const std::vector<BigInteger>& a, const std::vector<BigInteger>& b,
                                      std::size_t order, std::size_t step, const BigInteger& n) {
    const std::size_t degree = a.size();
    std::vector<BigInteger> totals(order, BigInteger(0));
    for (std::size_t i = 0; i < degree; ++i) {
        for (std::size_t j = 0; j < degree; ++j) {
            totals[(i + j) % order] = totals[(i + j) % order].plus(a[i].times(b[j]));
        }
    }
    std::vector<BigInteger> result;
    for (std::size_t c = 0; c < degree; ++c) {
        result.push_back(totals[c].modulo(n).plus(n).minus(totals[degree + c % step].modulo(n)).modulo(n));
    }
    return result;
}

/// sigma_x(b): coefficient i of b moves to the power x * i, then reduced.
std::vector<BigInteger> naive_automorphism(const std::vector<BigInteger>& b, std::uint64_t x, std::size_t order,
                                           std::size_t step, const BigInteger& n) {
    const std::size_t degree = b.size();
    std::vector<BigInteger> totals(order, BigInteger(0));
    for (std::size_t i = 0; i < degree; ++i) {
        const std::size_t position = static_cast<std::size_t>(x * i % order);
        totals[position] = totals[position].plus(b[i]);
    }
    std::vector<BigInteger> result;
    for (std::size_t c = 0; c < degree; ++c) {
        result.push_back(totals[c].modulo(n).plus(n).minus(totals[degree + c % step].modulo(n)).modulo(n));
    }
    return result;
}

/// Checks the ring for p^k on one modulus.
void check_ring_on(std::uint64_t p, unsigned k, const BigInteger& n, test_support::RandomGenerator& random) {
    const std::string label = "p = " + std::to_string(p) + ", k = " + std::to_string(k) + ", n of " +
                              std::to_string(n.words().size()) + " words";
    const detail::BigMontgomery modulus = detail::make_ring_modulus(n.words());
    const detail::CyclotomicRing ring(p, k, modulus);
    const std::size_t order = ring.order();
    const std::size_t degree = ring.degree();
    const std::size_t step = order / static_cast<std::size_t>(p);
    const BigInteger n_minus_one = n.minus(1);

    // ### Products And Squares ###
    for (int trial = 0; trial < 2; ++trial) {
        std::vector<BigInteger> a_values;
        std::vector<BigInteger> b_values;
        for (std::size_t c = 0; c < degree; ++c) {
            // Trial 0 uses the extreme values 0, 1 and n - 1; the others are random.
            const std::uint64_t pick = random.next_below(3);
            if (trial == 0) {
                a_values.push_back(pick == 0 ? BigInteger(0) : (pick == 1 ? BigInteger(1) : n_minus_one));
                b_values.push_back(n_minus_one);
            } else {
                a_values.push_back(random_odd_number(random, n.bit_length() + 8).modulo(n));
                b_values.push_back(random_odd_number(random, n.bit_length() + 8).modulo(n));
            }
        }
        const detail::CyclotomicRing::Element a = element_from(ring, modulus, a_values);
        const detail::CyclotomicRing::Element b = element_from(ring, modulus, b_values);
        detail::CyclotomicRing::Element lazy;
        detail::CyclotomicRing::Element reference;
        detail::CyclotomicRing::Element squared;
        ring.multiply(a, b, lazy);
        ring.multiply_reference(a, b, reference);
        ring.square(a, squared);
        const std::vector<BigInteger> expected = naive_product(a_values, b_values, order, step, n);
        const std::vector<BigInteger> expected_square = naive_product(a_values, a_values, order, step, n);
        const std::vector<BigInteger> lazy_values = plain_coefficients(ring, modulus, lazy);
        const std::vector<BigInteger> reference_values = plain_coefficients(ring, modulus, reference);
        const std::vector<BigInteger> square_values = plain_coefficients(ring, modulus, squared);
        for (std::size_t c = 0; c < degree; ++c) {
            CHECK_EQUAL_AT(label, lazy_values[c].compare(expected[c]), 0);
            CHECK_EQUAL_AT(label, reference_values[c].compare(expected[c]), 0);
            CHECK_EQUAL_AT(label, square_values[c].compare(expected_square[c]), 0);
        }
        // The product may be written over one of its factors.
        detail::CyclotomicRing::Element in_place = a;
        ring.multiply(in_place, b, in_place);
        CHECK_AT(label, in_place == lazy);
        in_place = a;
        ring.square(in_place, in_place);
        CHECK_AT(label, in_place == squared);

        if (trial != 1) {
            continue;
        }

        // ### sigma_x^(-1) Against Its Definition ###
        for (std::uint64_t x = 1; x < order; ++x) {
            if (x % p == 0) {
                continue;
            }
            const std::vector<BigInteger> image = plain_coefficients(ring, modulus, ring.inverse_automorphism(a, x));
            const std::vector<BigInteger> back = naive_automorphism(image, x, order, step, n);
            for (std::size_t c = 0; c < degree; ++c) {
                CHECK_EQUAL_AT(label, back[c].compare(a_values[c]), 0);
            }
        }

        // ### Powers ###
        // The exponents cover a short top group, groups with trailing zero
        // bits, an all-zero group, and the largest odd power that is kept.
        const std::set<std::uint64_t> exponents = {0, 1, 2, 3, 5, 6, 16, 31, 32, 33, 40, 64};
        detail::CyclotomicRing::Element repeated = ring.one();
        for (std::uint64_t exponent = 0; exponent <= *exponents.rbegin(); ++exponent) {
            if (exponents.count(exponent) != 0) {
                CHECK_AT(label, ring.power(a, Words{exponent}, false) == repeated);
            }
            ring.multiply(repeated, a, repeated);
        }
        const Words long_exponent = random_odd_number(random, 200).words();
        CHECK_AT(label, ring.power(a, long_exponent, false) == ring.power(a, long_exponent, true));
    }

    // ### Powers Of zeta ###
    detail::SmallCyclotomic zeta_coefficients(degree, 0);
    if (degree >= 2) {
        zeta_coefficients[1] = 1;
    } else {
        zeta_coefficients[0] = -1; // zeta = -1 when p^k = 2.
    }
    const detail::CyclotomicRing::Element zeta = ring.from_integers(zeta_coefficients);
    detail::CyclotomicRing::Element power = ring.one();
    for (std::size_t h = 0; h < order; ++h) {
        CHECK_EQUAL_AT(label, ring.root_of_unity_exponent(power), std::optional<std::uint64_t>(h));
        ring.multiply(power, zeta, power);
    }
    CHECK_AT(label, power == ring.one());
    detail::SmallCyclotomic two(degree, 0);
    two[0] = 2;
    CHECK_AT(label, !ring.root_of_unity_exponent(ring.from_integers(two)).has_value());
    CHECK_AT(label, !ring.root_of_unity_exponent(ring.zero()).has_value());
}

void check_ring_arithmetic() {
    test_support::RandomGenerator random(0xc1c10);
    const std::vector<std::pair<std::uint64_t, unsigned>> prime_powers = {
        {2, 1}, {3, 1}, {2, 2}, {5, 1}, {7, 1}, {2, 3}, {3, 2}, {11, 1}, {13, 1}, {2, 4}, {5, 2}, {3, 3}, {2, 5}};
    for (std::size_t words = 1; words <= 8; ++words) {
        // A random odd modulus, and one with an all-ones top word.
        BigInteger random_modulus = random_odd_number(random, 64 * words);
        std::vector<std::uint64_t> ones_words = random_odd_number(random, 64 * words).words();
        ones_words.back() = ~std::uint64_t{0};
        const BigInteger ones_modulus = BigInteger::from_words(ones_words);
        for (const BigInteger& n : {random_modulus, ones_modulus}) {
            for (const auto& [p, k] : prime_powers) {
                check_ring_on(p, k, n, random);
            }
        }
    }
    CHECK_EQUAL(exception_thrown_by([] { detail::make_ring_modulus(Words{10}); }), std::string("std::invalid_argument"));
    const detail::BigMontgomery modulus = detail::make_ring_modulus(Words{101});
    CHECK_EQUAL(exception_thrown_by([&] { detail::CyclotomicRing(3, 4, modulus); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([&] { detail::CyclotomicRing(6, 1, modulus); }),
                std::string("std::invalid_argument"));
}

// ### Sweeps With A Forced Small t ###

/// Proves every odd n from first to below last with t forced, and compares
/// with is_prime_of. The counts go to the shared hooks.
template <typename Expected>
void sweep_forced_t(std::uint64_t t, std::uint64_t first, std::uint64_t last, Expected&& is_prime_of) {
    detail::AprClTestHooks& hooks = counting_hooks();
    hooks.forced_t = t;
    std::uint64_t primes = 0;
    for (std::uint64_t n = first | 1u; n < last; n += 2) {
        const bool expected = is_prime_of(n);
        const ProofResult result = detail::prove_apr_cl(Words{n}, 1, &hooks);
        CHECK_EQUAL_AT("t = " + std::to_string(t) + ", n = " + std::to_string(n), result,
                       expected ? ProofResult::prime : ProofResult::composite);
        primes += expected ? 1 : 0;
    }
    hooks.forced_t = 0;
    CHECK_AT(t, primes > 0);
}

void check_forced_small_t() {
    // ### t = 12: Every Odd n From 15, Against A Sieve ###
    // e(12) = 2^4 * 3^2 * 5 * 7 * 13 = 65,520, so n must stay below 65,520^2.
    const std::uint64_t limit = t12_sweep_limit.value();
    const std::vector<bool> sieve = test_support::sieve_below(limit);
    sweep_forced_t(12, 15, limit, [&sieve](std::uint64_t n) { return static_cast<bool>(sieve[static_cast<std::size_t>(n)]); });
    // 37, 53 and 67 are candidates of the search for an extra prime at t = 12,
    // and the sweep above has proven them prime; the skip must have happened.
    CHECK(counting_hooks().counts.extra_search_skipped_n > 0);

    // ### Composite Numbers Of Proth Form That Pass The Fermat Test To Base 2 ###
    detail::AprClTestHooks forced;
    forced.forced_t = 12;
    for (const std::uint64_t n : {1729u, 4033u, 8321u, 12801u, 65281u, 130561u, 348161u}) {
        CHECK_EQUAL_AT(n, detail::prove_apr_cl(Words{n}, 1, &forced), ProofResult::composite);
    }

    // ### t = 60 And t = 180, Just Above The Largest Prime Of t * e(t) ###
    for (const std::uint64_t t : {60u, 180u}) {
        const std::uint64_t first = t + 3; // The largest prime of e(t) is t + 1 for both.
        sweep_forced_t(t, first, first + small_t_window.value(),
                       [](std::uint64_t n) { return prime_capacitor::is_prime(n); });
    }
}

// ### Branches ###

void check_branches() {
    // ### Branches Of Larger Numbers ###
    // A t divisible by 8, which the numbers above 127 bits get, reaches the
    // test values for p = 2 and k >= 3.
    test_support::RandomGenerator random(0xb1a5);
    detail::AprClTestHooks& hooks = counting_hooks();
    for (const std::size_t bits : {130u, 200u, 260u, 330u}) {
        BigInteger candidate = random_odd_number(random, bits);
        while (!detail::passes_strong_test_to_base_2(candidate.words())) {
            candidate = candidate.plus(2);
        }
        CHECK_EQUAL_AT(candidate, prove_with(candidate, hooks), ProofResult::prime);
    }

    const detail::AprClBranchCounts& counts = hooks.counts;
    CHECK(counts.odd_prime_test_values > 0);
    CHECK(counts.order_2_test_values > 0);
    CHECK(counts.order_4_test_values_v1 > 0);
    CHECK(counts.order_4_test_values_v3 > 0);
    CHECK(counts.power_of_2_test_values > 0);
    CHECK(counts.condition_met_at_start > 0);
    CHECK(counts.condition_met_by_pair > 0);
    CHECK(counts.condition_met_by_extra_check > 0);
    CHECK(counts.extra_search_odd_p > 0);
    CHECK(counts.extra_search_2_n_1_mod_4 > 0);
    CHECK(counts.extra_search_2_n_3_mod_8 > 0);
    CHECK(counts.extra_search_2_n_7_mod_8 > 0);
    CHECK(counts.composite_by_pair > 0);
    CHECK(counts.composite_by_extra_pair > 0);
    CHECK(counts.prime_by_final_division > 0);
    CHECK_EQUAL(counts.extra_search_exhausted, std::uint64_t{0});

    // ### A Candidate Extra Prime That Divides n ###
    // These strong pseudoprimes to base 2 pass every Jacobi sum test of the
    // forced t. Condition L_2 is still open, and the search for an extra
    // prime meets a candidate q that divides n: 37 for 4,033, 29,341 and
    // 5,310,721, and 61 for 314,821.
    struct ForcedComposite {
        std::uint64_t n;
        std::uint64_t t;
    };
    for (const ForcedComposite& row : {ForcedComposite{4033, 48}, ForcedComposite{29341, 24},
                                       ForcedComposite{314821, 48}, ForcedComposite{5310721, 60}}) {
        detail::AprClTestHooks divisor;
        divisor.forced_t = row.t;
        const std::string label = "n = " + std::to_string(row.n) + ", t = " + std::to_string(row.t);
        CHECK_EQUAL_AT(label, detail::prove_apr_cl(Words{row.n}, 1, &divisor), ProofResult::composite);
        CHECK_EQUAL_AT(label, divisor.counts.composite_by_extra_divisor, std::uint64_t{1});
        CHECK_EQUAL_AT(label, divisor.counts.composite_by_pair, std::uint64_t{0});
    }

    // ### A Failed Check Of (h3) ###
    // At t = 12 the primes 1,019 (3 modulo 8) and 1,031 (7 modulo 8) settle
    // condition L_2 by (h3). With the base of that check squared, it fails as
    // it would for a composite number, and the answer must be composite.
    for (const std::uint64_t n : {1019u, 1031u}) {
        detail::AprClTestHooks plain;
        plain.forced_t = 12;
        CHECK_EQUAL_AT(n, detail::prove_apr_cl(Words{n}, 1, &plain), ProofResult::prime);
        CHECK_EQUAL_AT(n, plain.counts.condition_met_by_extra_check, std::uint64_t{1});
        detail::AprClTestHooks failed_check = plain;
        failed_check.counts = detail::AprClBranchCounts{};
        failed_check.square_extra_check_base = true;
        CHECK_EQUAL_AT(n, detail::prove_apr_cl(Words{n}, 1, &failed_check), ProofResult::composite);
        CHECK_EQUAL_AT(n, failed_check.counts.composite_by_extra_check, std::uint64_t{1});
        CHECK_EQUAL_AT(n, failed_check.counts.condition_met_by_extra_check, std::uint64_t{0});
    }

    // ### Unknown When The Search For An Extra Prime Runs Out ###
    // Find a prime whose condition L_p needs an extra prime, then force the
    // search to find none.
    bool found = false;
    for (std::uint64_t n = 1001; n < 20000 && !found; n += 2) {
        if (!prime_capacitor::is_prime(n)) {
            continue;
        }
        detail::AprClTestHooks probe;
        probe.forced_t = 12;
        CHECK_EQUAL_AT(n, detail::prove_apr_cl(Words{n}, 1, &probe), ProofResult::prime);
        if (probe.counts.extra_search_odd_p + probe.counts.extra_search_2_n_1_mod_4 +
                probe.counts.extra_search_2_n_3_mod_8 + probe.counts.extra_search_2_n_7_mod_8 >
            0) {
            detail::AprClTestHooks exhausted;
            exhausted.forced_t = 12;
            exhausted.exhaust_extra_search = true;
            CHECK_EQUAL_AT(n, detail::prove_apr_cl(Words{n}, 1, &exhausted), ProofResult::unknown);
            CHECK_EQUAL_AT(n, exhausted.counts.extra_search_exhausted, std::uint64_t{1});
            found = true;
        }
    }
    CHECK(found);

    // ### A Composite Number Found By The Final Trial Division ###
    // n = r * r' with r' = 1 modulo e(12) prime and a small prime r. Then
    // n = r modulo s for every s dividing e(12), so r_1 = r divides n.
    for (const std::uint64_t r : {17u, 19u, 23u, 29u}) {
        std::uint64_t other = 65520 * 2 + 1;
        while (!prime_capacitor::is_prime(other)) {
            other += 65520;
        }
        detail::AprClTestHooks final_only;
        final_only.forced_t = 12;
        final_only.skip_to_final_division = true;
        const std::uint64_t n = r * other;
        CHECK_EQUAL_AT(n, detail::prove_apr_cl(Words{n}, 1, &final_only), ProofResult::composite);
        CHECK_EQUAL_AT(n, final_only.counts.composite_by_final_division, std::uint64_t{1});
        // A prime goes through the same path to a prime answer.
        detail::AprClTestHooks prime_path = final_only;
        prime_path.counts = detail::AprClBranchCounts{};
        CHECK_EQUAL_AT(other, detail::prove_apr_cl(Words{other}, 1, &prime_path), ProofResult::prime);
        CHECK_EQUAL_AT(other, prime_path.counts.prime_by_final_division, std::uint64_t{1});
    }

    // ### A Common Factor With s ###
    const BigInteger large_prime = prime_capacitor::next_prime(BigInteger::power_of_two(100));
    const BigInteger with_factor = large_prime.times(13);
    detail::AprClTestHooks common;
    common.skip_to_final_division = true;
    const detail::AprClParameters parameters = detail::choose_parameters(
        with_factor.words(), detail::select_listed_t(with_factor.words()), false);
    bool thirteen_in_s = false;
    for (const detail::PrimePower& factor : parameters.s_factors) {
        thirteen_in_s = thirteen_in_s || factor.prime == 13;
    }
    CHECK(thirteen_in_s);
    CHECK_EQUAL(prove_with(with_factor, common), ProofResult::composite);
    CHECK_EQUAL(common.counts.composite_by_common_factor, std::uint64_t{1});
}

// ### Agreement With The Bounded-Base Test ###

void check_against_bounded_base() {
    test_support::RandomGenerator random(0xa9c1);
    const std::size_t largest_bits = bounded_base_bits.value();
    for (std::size_t index = 0; index < 12; ++index) {
        const std::size_t bits = 65 + index * (largest_bits - 65) / 11;
        // ### A Random Prime ###
        BigInteger candidate = random_odd_number(random, bits);
        while (!detail::passes_strong_test_to_base_2(candidate.words())) {
            candidate = candidate.plus(2);
        }
        const bool bounded = prime_capacitor::is_prime_bounded_base(candidate);
        CHECK_AT(candidate, bounded);
        check_proof("random prime of " + std::to_string(bits) + " bits", candidate, bounded);

        // ### A Random Odd Number ###
        const BigInteger odd = random_odd_number(random, bits);
        check_proof("random odd number of " + std::to_string(bits) + " bits", odd,
                    prime_capacitor::is_prime_bounded_base(odd));
    }

    // ### Composite Numbers That Pass The Strong Test To Base 2 ###
    // A composite 2^p - 1 with p prime passes it: 2^p = 1 modulo the number,
    // and p divides the odd part 2^(p - 1) - 1 of n - 1. So does a composite
    // Fermat number 2^(2^m) + 1.
    for (const std::size_t p : {67u, 71u, 73u, 79u, 83u, 97u, 101u, 131u, 197u, 251u, 307u, 509u}) {
        const BigInteger n = mersenne_number(p);
        CHECK_AT(n, detail::passes_strong_test_to_base_2(n.words()));
        CHECK_AT(n, !prime_capacitor::is_prime_bounded_base(n));
        check_proof("2^" + std::to_string(p) + " - 1", n, false);
    }
    for (const std::size_t m : {7u, 8u}) {
        const BigInteger n = BigInteger::power_of_two(std::size_t{1} << m).plus(1);
        CHECK_AT(n, detail::passes_strong_test_to_base_2(n.words()));
        check_proof("F" + std::to_string(m), n, false);
    }

    // ### Rows Of The Large Test Vectors Up To 320 Bits ###
    test_support::CsvRows rows;
    if (!test_support::load_dataset("test-vectors-big.csv", "value,isprime,previous-prime,next-prime,category", rows)) {
        return;
    }
    std::size_t checked = 0;
    for (const std::vector<std::string>& row : rows) {
        const BigInteger n = BigInteger::from_decimal(row[0]);
        if (n.bit_length() <= 64 || n.bit_length() > 320) {
            continue;
        }
        check_proof(row[0], n, row[1] == "1");
        ++checked;
    }
    CHECK(checked > 300);
}

// ### Special Forms, Called Directly ###

void check_special_forms() {
    for (const std::size_t p : {89u, 107u, 127u, 521u, 607u}) {
        check_proof("2^" + std::to_string(p) + " - 1", mersenne_number(p), true);
    }
    for (const std::size_t p : {67u, 257u}) {
        check_proof("2^" + std::to_string(p) + " - 1", mersenne_number(p), false);
    }
    // Every m up to 534 with 3 * 2^m + 1 prime and above 2^64 (OEIS A002253),
    // and five m that give composite numbers.
    for (const std::size_t m : {66u, 189u, 201u, 209u, 276u, 353u, 408u, 438u, 534u}) {
        check_proof("3 * 2^" + std::to_string(m) + " + 1", proth_number(m), true);
    }
    for (const std::size_t m : {65u, 67u, 190u, 300u, 533u}) {
        check_proof("3 * 2^" + std::to_string(m) + " + 1", proth_number(m), false);
    }
}

// ### Hard Composite Numbers ###

void check_hard_composites() {
    // ### Carmichael Numbers And Strong Pseudoprimes Of The Test Vectors ###
    test_support::CsvRows rows;
    if (test_support::load_dataset("test-vectors-big.csv", "value,isprime,previous-prime,next-prime,category", rows)) {
        std::size_t checked = 0;
        for (const std::vector<std::string>& row : rows) {
            if (row[4] == "carmichael" || row[4] == "strong-pseudoprime") {
                check_proof(row[4] + " " + row[0], BigInteger::from_decimal(row[0]), false);
                ++checked;
            }
        }
        CHECK(checked >= 20);
    }

    // ### Chernick Numbers (6m + 1)(12m + 1)(18m + 1) Above 2^64 ###
    std::size_t chernick_count = 0;
    for (std::uint64_t m = 250000; chernick_count < 3; ++m) {
        if (prime_capacitor::is_prime(6 * m + 1) && prime_capacitor::is_prime(12 * m + 1) &&
            prime_capacitor::is_prime(18 * m + 1)) {
            const BigInteger n = BigInteger(6 * m + 1).times(12 * m + 1).times(18 * m + 1);
            if (n.bit_length() > 64) {
                check_proof("Chernick number for m = " + std::to_string(m), n, false);
                ++chernick_count;
            }
        }
    }

    // ### Products p (2p - 1) With Both Factors Prime ###
    std::size_t product_count = 0;
    for (std::uint64_t p = (std::uint64_t{1} << 33) + 1; product_count < 3; p += 2) {
        if (prime_capacitor::is_prime(p) && prime_capacitor::is_prime(2 * p - 1)) {
            check_proof("p (2p - 1) for p = " + std::to_string(p), BigInteger(p).times(2 * p - 1), false);
            ++product_count;
        }
    }

    // ### Squares And Cubes Of Primes ###
    const BigInteger prime_40 = prime_capacitor::next_prime(BigInteger::power_of_two(40));
    const BigInteger prime_100 = prime_capacitor::next_prime(BigInteger::power_of_two(100));
    check_proof("square of a 41-bit prime", prime_40.times(prime_40), false);
    check_proof("cube of a 41-bit prime", prime_40.times(prime_40).times(prime_40), false);
    check_proof("square of a 101-bit prime", prime_100.times(prime_100), false);

    // ### A Prime Of s Times A Large Prime ###
    for (const std::uint64_t q : {7u, 13u, 61u}) {
        check_proof(std::to_string(q) + " times a 101-bit prime", prime_100.times(q), false);
    }
}

// ### The Worked Example Of Cohen And A. K. Lenstra ###

// The 247-digit prime factor of 2^892 + 1 of [CL87] section 7.
const char* const cl87_example =
    "38765043353179975014693910353191097086635896251806"
    "23029822890926723711514115245155566479256098717968"
    "31049683605391251330391031054184702591128155858755"
    "97000563569377039492262413967236168374702472481350"
    "48208451745439902122005282381436679587515252273";

void check_worked_example() {
    const BigInteger n = BigInteger::from_decimal(cl87_example);
    CHECK(BigInteger::power_of_two(892).plus(1).modulo(n).is_zero());
    check_proof("the 247-digit factor of 2^892 + 1", n, true);

    // [CL87] Table 3 lists the h of some pairs for this n, with g the least
    // primitive root modulo q. The table gives 0 for p^k = 9 and q = 1009,
    // where this code finds 6; both are multiples of 3, so the pair passes
    // either way, and that row is left out here.
    struct TableRow {
        std::uint64_t p;
        unsigned k;
        std::uint64_t q;
        std::uint64_t h;
    };
    constexpr TableRow table[] = {{3, 1, 13, 1}, {2, 2, 13, 1}, {2, 1, 23, 0}, {11, 1, 23, 8},
                                  {5, 1, 41, 3}, {2, 3, 41, 4}, {7, 1, 1009, 5}, {2, 4, 1009, 11}};
    for (const TableRow& row : table) {
        const std::string label = "p^k = " + std::to_string(row.p) + "^" + std::to_string(row.k) +
                                  ", q = " + std::to_string(row.q);
        CHECK_EQUAL_AT(label, detail::apr_cl_pair_exponent(n.words(), row.p, row.k, row.q, false),
                       std::optional<std::uint64_t>(row.h));
        CHECK_EQUAL_AT(label, detail::apr_cl_pair_exponent(n.words(), row.p, row.k, row.q, true),
                       std::optional<std::uint64_t>(row.h));
    }
}

// ### Injected Faults ###

void check_faults() {
    const BigInteger prime = mersenne_number(127);

    detail::AprClTestHooks corrupt;
    corrupt.corrupt_jacobi_sum = true;
    CHECK_EQUAL(exception_thrown_by([&] { prove_with(prime, corrupt); }), std::string("InternalError"));

    detail::AprClTestHooks unchecked = corrupt;
    unchecked.skip_norm_check = true;
    CHECK(prove_with(prime, unchecked) != ProofResult::prime);

    detail::AprClTestHooks over_shrunk;
    over_shrunk.over_shrink_s = true;
    CHECK_EQUAL(exception_thrown_by([&] { prove_with(prime, over_shrunk); }), std::string("InternalError"));

    // A forced t whose e(t) has a prime that is not below n breaks the
    // precondition of the hooks.
    detail::AprClTestHooks forced;
    forced.forced_t = 60;
    CHECK_EQUAL(exception_thrown_by([&] { detail::prove_apr_cl(Words{61}, 1, &forced); }),
                std::string("InternalError"));
    // So does a forced t with a prime power above 64, the largest ring order:
    // 128 = 2^7, and 134 = 2 * 67.
    for (const std::uint64_t t : {128u, 134u}) {
        detail::AprClTestHooks large_power;
        large_power.forced_t = t;
        CHECK_EQUAL_AT(t, exception_thrown_by([&] { detail::prove_apr_cl(Words{1000003}, 1, &large_power); }),
                       std::string("InternalError"));
    }
    // Without hooks the number must be at least 2^64.
    CHECK_EQUAL(exception_thrown_by([] { detail::prove_apr_cl(Words{1000003}, 1, nullptr); }),
                std::string("InternalError"));
    CHECK_EQUAL(exception_thrown_by([&] { detail::prove_apr_cl(prime.words(), 0, nullptr); }),
                std::string("InternalError"));
}

// ### Threads ###

void check_threads() {
    test_support::RandomGenerator random(0x7417);
    std::vector<BigInteger> numbers = {mersenne_number(251), mersenne_number(127), proth_number(201)};
    for (const std::size_t bits : {200u, 400u}) {
        BigInteger candidate = random_odd_number(random, bits);
        while (!detail::passes_strong_test_to_base_2(candidate.words())) {
            candidate = candidate.plus(2);
        }
        numbers.push_back(candidate);
    }
    for (const BigInteger& n : numbers) {
        const ProofResult one_thread = prime_capacitor::prove_prime_apr_cl(n, 1);
        for (const unsigned threads : {2u, 4u, 8u}) {
            CHECK_EQUAL_AT(n, prime_capacitor::prove_prime_apr_cl(n, threads), one_thread);
        }
    }
    // The final trial division of a prime with the other steps skipped, split
    // among threads.
    detail::AprClTestHooks final_only;
    final_only.skip_to_final_division = true;
    for (const unsigned threads : {1u, 3u, 8u}) {
        CHECK_EQUAL_AT(threads, prove_with(numbers[4], final_only, threads), ProofResult::prime);
    }
}

// ### Long And Extended Tiers ###

/// A prime N = 2 k M + 1 with M = 2^m - 1 a Mersenne prime above sqrt(N),
/// proven by Pocklington's theorem with base 2: 2^(N - 1) = 1 modulo N and
/// gcd(2^((N - 1) / M) - 1, N) = 1. k is floor(2^(bits - 1) / (2M)) + 1 +
/// offset; the offsets below were found by a search for such N.
BigInteger pocklington_prime(std::size_t m, std::size_t bits, std::uint64_t offset) {
    const BigInteger big_m = mersenne_number(m);
    const BigInteger k = BigInteger::power_of_two(bits - 1).divided_by(big_m.times(2)).plus(1 + offset);
    const BigInteger n = k.times(big_m).times(2).plus(1);
    const std::string label = "2 k (2^" + std::to_string(m) + " - 1) + 1 of " + std::to_string(bits) + " bits";
    CHECK_EQUAL_AT(label, n.bit_length(), bits);
    CHECK_AT(label, prime_capacitor::is_prime(big_m)); // Proven by the Lucas-Lehmer test.
    CHECK_AT(label, 2 * big_m.bit_length() > bits);
    CHECK_AT(label, prime_capacitor::power_modulo(BigInteger(2), n.minus(1), n).compare(BigInteger(1)) == 0);
    const BigInteger witness = prime_capacitor::power_modulo(BigInteger(2), n.minus(1).divided_by(big_m), n);
    CHECK_AT(label, prime_capacitor::gcd(witness.minus(1), n).compare(BigInteger(1)) == 0);
    return n;
}

/// Seconds since start.
double seconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

/// Proves n with one thread, checks that it is prime, and prints the time.
void timed_prime_proof(const std::string& label, const BigInteger& n) {
    const auto start = std::chrono::steady_clock::now();
    check_proof(label, n, true);
    std::cout << "  " << label << " (" << n.bit_length() << " bits): " << seconds_since(start) << " s\n";
}

void check_long_tier() {
    // Mersenne 2^1279 - 1 and the 180-digit prime of [CL87] Table 4.
    timed_prime_proof("2^1279 - 1", mersenne_number(1279));
    const BigInteger table_4_prime = BigInteger::from_decimal(
        "33954972493534960748198631920405504974392404498599"
        "70217757256140913782004041861855452464309315250380"
        "59779334403309483454226092284418382591337309620364"
        "938100840903721641622176153759");
    CHECK(prime_capacitor::is_prime_bounded_base(table_4_prime));
    timed_prime_proof("the 180-digit prime of [CL87] Table 4", table_4_prime);
    // Two primes of 2,048 bits, each proven by Pocklington's theorem above.
    timed_prime_proof("2,048-bit Pocklington prime", pocklington_prime(1279, 2048, 3041));
    timed_prime_proof("2,048-bit Pocklington prime", pocklington_prime(1279, 2048, 3164));
}

/// The peak memory of the process in kilobytes, where the system reports it.
long peak_memory_kilobytes() {
#if defined(PRIME_CAPACITOR_TEST_HAS_GETRUSAGE)
    struct rusage usage {};
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
#  if defined(__APPLE__)
        return static_cast<long>(usage.ru_maxrss / 1024); // macOS reports bytes.
#  else
        return static_cast<long>(usage.ru_maxrss);
#  endif
    }
#endif
    return -1;
}

void check_extended_tier() {
    for (const std::size_t p : {2203u, 2281u, 3217u}) {
        timed_prime_proof("2^" + std::to_string(p) + " - 1", mersenne_number(p));
    }
    for (const std::size_t m : {2208u, 2816u, 3168u, 3189u}) {
        timed_prime_proof("3 * 2^" + std::to_string(m) + " + 1", proth_number(m));
    }
    timed_prime_proof("3,072-bit Pocklington prime", pocklington_prime(2203, 3072, 525));
    timed_prime_proof("4,096-bit Pocklington prime", pocklington_prime(2281, 4096, 201));
    std::cout << "  peak memory: " << peak_memory_kilobytes() << " KB\n";
}

void run_tests() {
    check_limits();
    check_small_and_even_numbers();
    check_listed_t_values();
    check_helpers_of_parameters();
    check_parameter_choice();
    check_jacobi_sums();
    check_ring_arithmetic();
    check_forced_small_t();
    check_branches();
    check_against_bounded_base();
    check_special_forms();
    check_hard_composites();
    check_worked_example();
    check_faults();
    check_threads();
    if (test_support::long_tier()) {
        check_long_tier();
    }
    if (test_support::extended_tier()) {
        check_extended_tier();
    }
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-apr-cl", argument_count, arguments, run_tests);
}
