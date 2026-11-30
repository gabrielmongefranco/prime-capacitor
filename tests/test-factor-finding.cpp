/*
This file is part of Prime Capacitor
test-factor-finding.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Tests of the p - 1 method, the p + 1 method, and the elliptic curve
         method. For primes below 2^34, the test works out with its own slow
         arithmetic whether each method must find the prime, and checks the
         answer both ways. Larger primes are built so that p - 1 or p + 1 has
         only small prime factors, and the elliptic curve cases use curves
         whose point orders were found with separate exact arithmetic. Every
         factor returned is checked by division.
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
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
#  include <thread>
#endif

#include "prime-capacitor/big-integer.hpp"
#include "factor-finding.hpp"
#include "prime-table.hpp"
#include "test-support.hpp"

namespace {

namespace detail = prime_capacitor::detail;
using detail::Word;
using detail::Words;
using test_support::RandomGenerator;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// The number of random primes below 2^34 in each sweep that predicts the
/// answer exactly.
constexpr TierValue<int> exact_sweep_count{150, 4000};

/// The number of primes of about 40 bits that the elliptic curve method must
/// find, and the most curves it may use for each.
constexpr TierValue<int> curve_sweep_count{6, 100};
constexpr unsigned curve_sweep_curves = 400;

/// The number of large primes built with p - 1 or p + 1 made of small primes.
constexpr TierValue<int> built_prime_count{3, 20};

/// The bounds of the exact sweeps. With primes of 26 to 34 bits they give a
/// mix of found and missed primes in both stages.
constexpr std::uint64_t sweep_b1 = 1000;
constexpr std::uint64_t sweep_b2 = 60000;

/// A prime of 160 bits whose neighbors have prime factors too large for any
/// bound used here: q - 1 is a multiple of 2^61 - 1 and q + 1 is a multiple of
/// 2^31 - 1. The test checks both facts and that q is prime. It is the large
/// cofactor of most inputs, which none of the methods can find with these
/// bounds, so that the factor found is always the small prime.
const Words large_prime = {0x7fffffc400000095u, 0x000000037fffffedu, 0x80000000u};
constexpr Word large_prime_minus_1_factor = (Word{1} << 61) - 1;
constexpr Word large_prime_plus_1_factor = (Word{1} << 31) - 1;

// ### Reference Arithmetic ###

// These functions share no code with the library. They use the slow 64-bit
// arithmetic of test-support.hpp and the reference products of words.

/// value mod divisor, for a divisor of 1 or more, reading the words from the
/// top: remainder = remainder * 2^64 + word, modulo divisor.
Word reference_remainder(const Words& value, Word divisor) {
    const Word two_to_64 = (~Word{0} % divisor + 1) % divisor;
    Word remainder = 0;
    for (std::size_t index = value.size(); index-- > 0;) {
        remainder = test_support::add_modulo(test_support::multiply_modulo(remainder, two_to_64, divisor),
                                             value[index] % divisor, divisor);
    }
    return remainder;
}

/// a * b by the reference product.
Words reference_product(const Words& a, const Words& b) {
    return test_support::multiply_words(a, b);
}

/// The decimal text of a number, or "no factor", for failure messages.
std::string decimal(const std::optional<Words>& value) {
    if (!value) {
        return "no factor";
    }
    return value->empty() ? std::string("0") : test_support::reference_decimal_from_words(*value);
}

/// A prime and its exponent in a factorization.
struct PrimePower {
    Word prime;
    unsigned exponent;
};

/// The factorization of n by trial division, for n below about 2^40.
std::vector<PrimePower> factor_by_trial_division(Word n) {
    std::vector<PrimePower> factors;
    for (Word divisor = 2; divisor <= n / divisor; divisor += divisor == 2 ? 1 : 2) {
        if (n % divisor != 0) {
            continue;
        }
        PrimePower power{divisor, 0};
        while (n % divisor == 0) {
            n /= divisor;
            ++power.exponent;
        }
        factors.push_back(power);
    }
    if (n > 1) {
        factors.push_back({n, 1});
    }
    return factors;
}

/// The Lucas value V_k(p) modulo the prime m, with V_0 = 2, V_1 = p, and
/// V_(i+1) = p V_i - V_(i-1), by the doubling formulas
/// V_(2i) = V_i^2 - 2 and V_(2i+1) = V_i V_(i+1) - p.
Word reference_lucas(Word p, Word k, Word m) {
    Word low = 2 % m;
    Word high = p;
    const Word two = 2 % m;
    for (int bit = 63; bit >= 0; --bit) {
        const Word cross = test_support::add_modulo(test_support::multiply_modulo(low, high, m), m - p, m);
        if (((k >> bit) & 1u) != 0) {
            low = cross;
            high = test_support::add_modulo(test_support::multiply_modulo(high, high, m), m - two, m);
        } else {
            high = cross;
            low = test_support::add_modulo(test_support::multiply_modulo(low, low, m), m - two, m);
        }
    }
    return low;
}

/// The order of an element in a group of order group_size, given a test of
/// whether the element raised to k is the identity: start from the group
/// order and remove each prime while the smaller power is still the identity.
Word element_order(Word group_size, const std::function<bool(Word)>& is_identity) {
    Word order = group_size;
    for (const PrimePower& power : factor_by_trial_division(group_size)) {
        for (unsigned step = 0; step < power.exponent && is_identity(order / power.prime); ++step) {
            order /= power.prime;
        }
    }
    return order;
}

/// What is left of an element's order after the first stage with bound b1,
/// which removes from each prime r up to b1 the largest power r^e that is
/// at most b1.
Word order_left_after_stage_one(Word order, std::uint64_t b1) {
    Word left = 1;
    for (const PrimePower& power : factor_by_trial_division(order)) {
        unsigned removed = 0;
        if (power.prime <= b1) {
            for (Word reached = power.prime; reached <= b1; reached *= power.prime) {
                ++removed;
                if (reached > b1 / power.prime) {
                    break;
                }
            }
        }
        for (unsigned step = removed; step < power.exponent; ++step) {
            left *= power.prime;
        }
    }
    return left;
}

/// The primes up to the largest second-stage bound of the test.
const std::vector<Word>& primes_for_stage_two() {
    static const std::vector<Word> primes = [] {
        const std::vector<bool> is_prime = test_support::sieve_below(2 * sweep_b2 + 2);
        std::vector<Word> list;
        for (std::size_t n = 0; n < is_prime.size(); ++n) {
            if (is_prime[n]) {
                list.push_back(n);
            }
        }
        return list;
    }();
    return primes;
}

/// True when a method with bounds b1 and b2 must find an element whose order
/// is left after the first stage. The second stage pairs each prime q with
/// q = m D +- j and catches an order that divides m D - j or m D + j, where D
/// is the step that stage_two_step gives; the header of the library documents
/// that pairing.
bool stages_catch(Word left, std::uint64_t b1, std::uint64_t b2) {
    if (left == 1) {
        return true;
    }
    if (b2 <= b1) {
        return false;
    }
    const Word step = detail::stage_two_step(b1, b2);
    if (left > b2 + step) {
        return false;
    }
    for (const Word q : primes_for_stage_two()) {
        if (q <= b1) {
            continue;
        }
        if (q > b2) {
            break;
        }
        const Word m = (q + step / 2) / step;
        const Word j = q > m * step ? q - m * step : m * step - q;
        if ((m * step - j) % left == 0 || (m * step + j) % left == 0) {
            return true;
        }
    }
    return false;
}

/// True when the p - 1 method with these bounds must find the prime p.
bool predict_p_minus_1(Word p, std::uint64_t b1, std::uint64_t b2) {
    const Word order = element_order(p - 1, [&](Word k) { return test_support::power_modulo(3, k, p) == 1; });
    return stages_catch(order_left_after_stage_one(order, b1), b1, b2);
}

/// The starting values of the p + 1 method, as the library lists them.
constexpr Word seed_fractions[][2] = {{2, 7}, {6, 5}, {3, 1}, {4, 1}, {5, 1}, {6, 1}, {8, 1}, {9, 1}, {10, 1}, {11, 1}};

/// The starting value number seed modulo the prime p.
Word seed_modulo(unsigned seed, Word p) {
    const Word numerator = seed_fractions[seed][0] % p;
    const Word denominator_inverse = test_support::power_modulo(seed_fractions[seed][1] % p, p - 2, p);
    return test_support::multiply_modulo(numerator, denominator_inverse, p);
}

/// For the p + 1 method: no value when some starting value P has P^2 - 4 = 0
/// modulo p, since the method then behaves in a special way; otherwise true
/// when one of the first seeds starting values must find p.
std::optional<bool> predict_p_plus_1(Word p, std::uint64_t b1, std::uint64_t b2, unsigned seeds) {
    bool found = false;
    for (unsigned seed = 0; seed < seeds; ++seed) {
        const Word start = seed_modulo(seed, p);
        const Word discriminant =
            test_support::add_modulo(test_support::multiply_modulo(start, start, p), p - 4, p);
        if (discriminant == 0) {
            return std::nullopt;
        }
        // Euler's criterion: the discriminant is a square exactly when this is 1.
        const bool is_square = test_support::power_modulo(discriminant, (p - 1) / 2, p) == 1;
        const Word group_size = is_square ? p - 1 : p + 1;
        const Word order = element_order(group_size, [&](Word k) { return reference_lucas(start, k, p) == 2; });
        found = found || stages_catch(order_left_after_stage_one(order, b1), b1, b2);
    }
    return found;
}

/// A random prime of 26 to 34 bits, with each size equally likely.
Word random_sweep_prime(RandomGenerator& random) {
    const unsigned bits = 26 + static_cast<unsigned>(random.next_below(9));
    while (true) {
        const Word candidate = random.next_with_bits(bits) | 1u;
        if (test_support::is_prime_by_reference_test(candidate)) {
            return candidate;
        }
    }
}

/// Checks that a method's answer is the expected prime, or no factor when
/// none is expected. A factor is also checked by division: it must lie
/// strictly between 1 and n and divide n exactly.
void check_answer(const std::string& label, const Words& n, const std::optional<Words>& answer,
                  const std::optional<Words>& expected) {
    CHECK_EQUAL_AT(label, decimal(answer), decimal(expected));
    if (!answer) {
        return;
    }
    const Words& factor = *answer;
    const bool proper = !factor.empty() && !(factor.size() == 1 && factor[0] == 1) && detail::compare(factor, n) < 0;
    CHECK_AT(label, proper);
    if (proper) {
        const detail::DivisionResult division = detail::divide(n, factor);
        CHECK_AT(label, division.remainder.empty());
        CHECK_AT(label, reference_product(factor, division.quotient) == n);
    }
}

/// The text of an exception's type, or "none" when the call throws nothing.
std::string exception_thrown_by(const std::function<void()>& call) {
    try {
        call();
    } catch (const std::invalid_argument&) {
        return "std::invalid_argument";
    } catch (const std::exception&) {
        return "another exception";
    }
    return "none";
}

// ### Inputs ###

/// Checks the facts about large_prime that the tests rely on.
void check_large_prime() {
    CHECK(prime_capacitor::is_prime(prime_capacitor::BigInteger::from_words(large_prime)));
    CHECK_EQUAL(reference_remainder(large_prime, large_prime_minus_1_factor), Word{1});
    CHECK_EQUAL(reference_remainder(large_prime, large_prime_plus_1_factor), large_prime_plus_1_factor - 1);
    // The order of 3 modulo large_prime keeps the factor 2^61 - 1, so the
    // p - 1 method cannot reach it.
    const Words q_minus_1 = detail::subtract(large_prime, {1});
    const Words exponent = detail::divide(q_minus_1, {large_prime_minus_1_factor}).quotient;
    CHECK(!(detail::power_modulo({3}, exponent, large_prime) == Words{1}));
}

/// large_prime^13, a cofactor of 2,080 bits, so that the methods also run on
/// numbers of 33 words.
Words large_cofactor() {
    Words power = large_prime;
    for (int step = 1; step < 13; ++step) {
        power = reference_product(power, large_prime);
    }
    return power;
}

/// Checks that each function rejects the arguments that the header rules out.
void check_argument_rules() {
    const Words n = reference_product({1000003}, large_prime);
    const std::string invalid = "std::invalid_argument";
    for (const Words& bad : {Words{}, Words{0}, Words{1}, Words{2}, Words{100}, Words{0, 1}}) {
        CHECK_EQUAL(exception_thrown_by([&] { detail::pollard_p_minus_1(bad, 10, 10); }), invalid);
        CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(bad, 10, 10, 1); }), invalid);
        CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(bad, 10, 10, 1, 6); }), invalid);
    }
    const std::uint64_t limit = detail::odd_prime_generator_limit;
    for (const std::pair<std::uint64_t, std::uint64_t>& bounds :
         {std::pair<std::uint64_t, std::uint64_t>{0, 10}, {1, 10}, {limit, 10}, {10, limit}}) {
        CHECK_EQUAL(exception_thrown_by([&] { detail::pollard_p_minus_1(n, bounds.first, bounds.second); }), invalid);
        CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(n, bounds.first, bounds.second, 1); }),
                    invalid);
        CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, bounds.first, bounds.second, 1, 6); }), invalid);
    }
    CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(n, 10, 10, 0); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(n, 10, 10, detail::maximum_p_plus_1_seeds + 1); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 10, 10, 1, 5); }), invalid);
    const std::uint64_t sigma_limit = std::uint64_t{1} << 63;
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 10, 10, 1, sigma_limit - 1); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 10, 10, 0, sigma_limit - 1); }), std::string("none"));

    // The largest accepted bounds and the smallest odd input are accepted.
    CHECK_EQUAL(exception_thrown_by([&] { detail::pollard_p_minus_1({3}, 2, 2); }), std::string("none"));
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 2, limit - 1, 0, 6); }), std::string("none"));
}

/// Checks the step of the second stage against the rule in the header.
void check_stage_two_step() {
    CHECK_EQUAL(detail::stage_two_step(1000, 1000), std::uint64_t{2});
    CHECK_EQUAL(detail::stage_two_step(1000, 10), std::uint64_t{2});
    CHECK_EQUAL(detail::stage_two_step(2, 1000000), std::uint64_t{2});
    CHECK_EQUAL(detail::stage_two_step(5, 1000000), std::uint64_t{2});
    CHECK_EQUAL(detail::stage_two_step(6, 1000000), std::uint64_t{6});
    CHECK_EQUAL(detail::stage_two_step(1000, 1003), std::uint64_t{2});
    CHECK_EQUAL(detail::stage_two_step(1000, 1004), std::uint64_t{6});
    CHECK_EQUAL(detail::stage_two_step(1000, 60000), std::uint64_t{210});
    CHECK_EQUAL(detail::stage_two_step(1000, 100000), std::uint64_t{210});
    CHECK_EQUAL(detail::stage_two_step(10000, 1000000), std::uint64_t{2310});
    CHECK_EQUAL(detail::stage_two_step(1000000, 1000000000), std::uint64_t{30030});
    CHECK_EQUAL(detail::stage_two_step(30029, 1000000000), std::uint64_t{2310});
    // 2310^2 = 5,336,100 is at most 10 (b2 - b1) from b2 - b1 = 533,610 on.
    CHECK_EQUAL(detail::stage_two_step(10000, 10000 + 533609), std::uint64_t{210});
    CHECK_EQUAL(detail::stage_two_step(10000, 10000 + 533610), std::uint64_t{2310});
}

/// Checks that the table copied from GMP-ECM keeps its shape: one row for
/// each 5 digits from 20 to 65, with every column growing.
void check_schedule() {
    const auto& rows = detail::gmp_ecm_schedule;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        CHECK_EQUAL_AT(index, rows[index].factor_digits, 20 + 5 * static_cast<unsigned>(index));
        CHECK_AT(index, rows[index].gmp_ecm_b2 > rows[index].b1);
        if (index > 0) {
            CHECK_AT(index, rows[index].b1 > rows[index - 1].b1);
            CHECK_AT(index, rows[index].gmp_ecm_b2 > rows[index - 1].gmp_ecm_b2);
            CHECK_AT(index, rows[index].expected_curves > rows[index - 1].expected_curves);
        }
    }
}

// ### Exact Sweeps ###

/// For random primes p below 2^34, works out with the reference arithmetic
/// whether each method must find p, and checks the answer: the factor p when
/// it must, and no factor when it must not. The cofactor is large_prime, or
/// a prime below 2^29 that none of the methods can find, so that n fills one
/// word, and the Montgomery arithmetic on one word is covered too.
void check_exact_sweeps() {
    RandomGenerator random(0x5EED0001u);
    constexpr unsigned seeds = 3;

    // A small cofactor that no method can find with the sweep bounds.
    Word small_cofactor = 0;
    for (Word candidate = (Word{1} << 28) + 1; small_cofactor == 0; candidate += 2) {
        if (!test_support::is_prime_by_reference_test(candidate) ||
            predict_p_minus_1(candidate, sweep_b1, sweep_b2)) {
            continue;
        }
        const std::optional<bool> plus = predict_p_plus_1(candidate, sweep_b1, sweep_b2, seeds);
        if (plus && !*plus) {
            small_cofactor = candidate;
        }
    }

    int counts[2][2][2] = {}; // [method][stage two used][found]
    for (int index = 0; index < exact_sweep_count.value(); ++index) {
        const Word p = random_sweep_prime(random);
        const Words cofactor = index % 2 == 0 ? large_prime : Words{small_cofactor};
        const Words n = reference_product({p}, cofactor);
        const std::string label = std::to_string(p);

        for (int stage_two = 0; stage_two < 2; ++stage_two) {
            const std::uint64_t b2 = stage_two != 0 ? sweep_b2 : sweep_b1;
            const bool minus_expected = predict_p_minus_1(p, sweep_b1, b2);
            check_answer(label + " p - 1", n, detail::pollard_p_minus_1(n, sweep_b1, b2),
                         minus_expected ? std::optional<Words>(Words{p}) : std::nullopt);
            ++counts[0][stage_two][minus_expected ? 1 : 0];

            const std::optional<bool> plus_expected = predict_p_plus_1(p, sweep_b1, b2, seeds);
            if (plus_expected) {
                check_answer(label + " p + 1", n, detail::williams_p_plus_1(n, sweep_b1, b2, seeds),
                             *plus_expected ? std::optional<Words>(Words{p}) : std::nullopt);
                ++counts[1][stage_two][*plus_expected ? 1 : 0];
            }
        }
    }
    // The sweep proves little unless both answers occur for each method and
    // stage, and the second stage finds primes that the first one misses.
    for (int method = 0; method < 2; ++method) {
        for (int stage_two = 0; stage_two < 2; ++stage_two) {
            CHECK_AT(method * 2 + stage_two, counts[method][stage_two][0] >= 5);
            CHECK_AT(method * 2 + stage_two, counts[method][stage_two][1] >= 5);
        }
        CHECK_AT(method, counts[method][1][1] > counts[method][0][1]);
    }
}

// ### Built Primes ###

/// A random product of distinct primes from 3 up to bound, times 2, with at
/// least bits bits. One prime, required, is always included, and 3 is
/// always included too.
Words smooth_number(RandomGenerator& random, std::uint64_t bound, std::size_t bits, Word required) {
    const std::vector<bool> is_prime = test_support::sieve_below(bound + 1);
    std::vector<bool> used(is_prime.size(), false);
    Words product = reference_product({2}, {3});
    used[3] = true;
    if (required != 0) {
        product = reference_product(product, {required});
    }
    while (test_support::bit_length_of_words(product) < bits) {
        const std::size_t candidate = static_cast<std::size_t>(3 + random.next_below(bound - 2));
        if (is_prime[candidate] && !used[candidate] && candidate != required) {
            used[candidate] = true;
            product = reference_product(product, {static_cast<Word>(candidate)});
        }
    }
    return product;
}

/// Primes p of about 100 bits with p - 1 = 2 times distinct primes up to b1,
/// times one prime r between b1 and b2 in the second case. The p - 1 method
/// must find p in the first stage in the first case, and only in the second
/// stage in the second case. The order of 3 modulo p keeps the factor r,
/// which the test checks with Euler's theorem: 3^((p - 1) / r) is not 1.
/// The cofactor alternates between large_prime and large_cofactor().
void check_built_p_minus_1() {
    RandomGenerator random(0x5EED0002u);
    constexpr std::uint64_t b1 = 5000;
    constexpr std::uint64_t b2 = 200000;
    for (int index = 0; index < built_prime_count.value(); ++index) {
        for (const Word required : {Word{0}, Word{150001}}) {
            Words p;
            while (true) {
                const Words p_minus_1 = smooth_number(random, b1, 96, required);
                p = detail::add(p_minus_1, {1});
                if (!prime_capacitor::is_prime(prime_capacitor::BigInteger::from_words(p))) {
                    continue;
                }
                if (required == 0 ||
                    !(detail::power_modulo({3}, detail::divide(p_minus_1, {required}).quotient, p) == Words{1})) {
                    break;
                }
            }
            const Words n = reference_product(p, index % 2 == 0 ? large_prime : large_cofactor());
            const std::string label = test_support::reference_decimal_from_words(p);
            const std::optional<Words> expected_first = required == 0 ? std::optional<Words>(p) : std::nullopt;
            check_answer(label + " stage 1", n, detail::pollard_p_minus_1(n, b1, b1), expected_first);
            check_answer(label + " stage 2", n, detail::pollard_p_minus_1(n, b1, b2), p);
        }
    }
}

/// The Lucas value V_k(start) modulo m for large numbers, with the library's
/// tested general arithmetic: products and division, but none of the code
/// of the factor-finding methods.
Words big_lucas(const Words& start, const Words& k, const Words& m) {
    const auto reduce = [&](const Words& value) { return detail::divide(value, m).remainder; };
    const auto minus = [&](const Words& a, const Words& b) {
        return reduce(detail::subtract(detail::add(a, m), b));
    };
    Words low = {2};
    Words high = start;
    const std::size_t bits = test_support::bit_length_of_words(k);
    for (std::size_t bit = bits; bit-- > 0;) {
        const Words cross = minus(reduce(detail::multiply(low, high)), start);
        if (((k[bit / 64] >> (bit % 64)) & 1u) != 0) {
            low = cross;
            high = minus(reduce(detail::multiply(high, high)), {2});
        } else {
            high = cross;
            low = minus(reduce(detail::multiply(low, low)), {2});
        }
    }
    return low;
}

/// Primes p of about 100 bits with p + 1 = 2 times distinct primes up to b1,
/// including 3, times one prime r between b1 and b2 in the second case.
/// Since 3 divides p + 1, p = 2 modulo 3, so -3 is not a square modulo p and
/// the first starting value, 2/7, has P^2 - 4 = -192/49, which is -3 times
/// a square. The method then works in the group of order p + 1 and must find
/// p with one starting value. In the second case, the test checks that the
/// order keeps the factor r: V_((p+1)/r)(P) is not 2. The cofactor
/// alternates between large_prime and large_cofactor().
void check_built_p_plus_1() {
    RandomGenerator random(0x5EED0003u);
    constexpr std::uint64_t b1 = 5000;
    constexpr std::uint64_t b2 = 200000;
    for (int index = 0; index < built_prime_count.value(); ++index) {
        for (const Word required : {Word{0}, Word{150001}}) {
            Words p;
            while (true) {
                const Words p_plus_1 = smooth_number(random, b1, 96, required);
                p = detail::subtract(p_plus_1, {1});
                if (!prime_capacitor::is_prime(prime_capacitor::BigInteger::from_words(p))) {
                    continue;
                }
                if (required == 0) {
                    break;
                }
                const Words seven_inverse = *detail::inverse_modulo({7}, p);
                const Words start = detail::divide(detail::multiply({2}, seven_inverse), p).remainder;
                if (!(big_lucas(start, detail::divide(p_plus_1, {required}).quotient, p) == Words{2})) {
                    break;
                }
            }
            const Words n = reference_product(p, index % 2 == 0 ? large_prime : large_cofactor());
            const std::string label = test_support::reference_decimal_from_words(p);
            const std::optional<Words> expected_first = required == 0 ? std::optional<Words>(p) : std::nullopt;
            check_answer(label + " stage 1", n, detail::williams_p_plus_1(n, b1, b1, 1), expected_first);
            check_answer(label + " stage 2", n, detail::williams_p_plus_1(n, b1, b2, 1), p);
        }
    }
}

// ### Several Primes Found at Once ###

/// A prime p below 2^50 with p - 1 = 2 r times distinct odd primes below 98,
/// where 3^((p - 1) / r) is not 1 modulo p, so that the order of 3 has the
/// factor r.
Word prime_with_largest_factor(RandomGenerator& random, Word r) {
    const Word small_primes[] = {3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97};
    while (true) {
        Word p_minus_1 = 2 * r;
        for (const Word prime : small_primes) {
            if (random.next_below(2) == 0 && p_minus_1 <= (Word{1} << 50) / prime) {
                p_minus_1 *= prime;
            }
        }
        const Word p = p_minus_1 + 1;
        if (p > (Word{1} << 36) && test_support::is_prime_by_reference_test(p) &&
            test_support::power_modulo(3, p_minus_1 / r, p) != 1) {
            return p;
        }
    }
}

/// n = p q where the orders of 3 modulo p and modulo q both finish within
/// the same chunk of primes, so the check after the chunk gives n itself.
/// The method then repeats the chunk one prime at a time. When the orders
/// finish at different primes, p comes out alone; when they finish at the
/// same prime, nothing can split them and the method returns no factor.
void check_found_at_once() {
    RandomGenerator random(0x5EED0004u);
    struct Case {
        Word p_largest;
        Word q_largest;
        std::uint64_t b1;
        std::uint64_t b2;
        bool splits;
    };
    const Case cases[] = {
        {101, 103, 1000, 1000, true},      // Both in the first stage.
        {101, 101, 1000, 1000, false},     // The same prime finishes both.
        {1009, 1013, 1000, 100000, true},  // Both in the second stage.
        {1009, 1009, 1000, 100000, false}, // The same prime finishes both.
    };
    for (const Case& test_case : cases) {
        for (int repeat = 0; repeat < 3; ++repeat) {
            const Word p = prime_with_largest_factor(random, test_case.p_largest);
            Word q = prime_with_largest_factor(random, test_case.q_largest);
            while (q == p) {
                q = prime_with_largest_factor(random, test_case.q_largest);
            }
            const Words n = reference_product({p}, {q});
            const std::string label = std::to_string(p) + " * " + std::to_string(q);
            CHECK_AT(label, predict_p_minus_1(p, test_case.b1, test_case.b2));
            CHECK_AT(label, predict_p_minus_1(q, test_case.b1, test_case.b2));
            check_answer(label, n, detail::pollard_p_minus_1(n, test_case.b1, test_case.b2),
                         test_case.splits ? std::optional<Words>(Words{p}) : std::nullopt);
        }
    }
}

// ### Elliptic Curves ###

/// A prime p and a curve that finds it. The order of the curve's starting
/// point modulo p was computed with exact arithmetic in a separate program,
/// and is listed with its factorization. It is the only multiple of itself
/// from p + 1 - 2 sqrt(p) to p + 1 + 2 sqrt(p), so it also fixes the number
/// of points on the curve.
struct CurveCase {
    const char* prime;
    std::uint64_t sigma;
    std::uint64_t b1;
    std::uint64_t b2;
    bool needs_stage_two;
};

const CurveCase curve_cases[] = {
    // 26 digits. The order of the starting point is
    // 990324708599514847231393 = 7 * 19 * 419 * 617 * 1009 * 5021 * 6997 * 812519,
    // and 812519 is above B1, so the second stage must find it.
    {"23767793006380953108298723", 82, 10000, 1000000, true},
    // 30 digits. The order of the starting point is
    // 81935383566610118132492321716 = 2^2 * 13 * 17 * 103 * 353 * 1303 * 3313 * 3733 * 3907 * 5003 * 8093,
    // so the first stage finds it with B1 = 10,000.
    {"983224602799320754066286345597", 35, 10000, 10000, false},
    // 35 digits. The order of the starting point is
    // 1982075275510190048275699053200172
    //   = 2^2 * 3 * 1801 * 2837 * 5099 * 7607 * 9371 * 9413 * 11423 * 827129,
    // so B1 = 12,000 leaves 827129 for the second stage.
    {"63426408816326081561108421963865637", 68, 12000, 1000000, true},
};

/// Runs the curves of curve_cases: the right sigma finds p, the stage that
/// the order needs is the one that finds it, and a run that starts two curves
/// earlier still ends with p.
void check_curve_cases() {
    for (const CurveCase& test_case : curve_cases) {
        const Words p = test_support::reference_words_from_decimal(test_case.prime);
        const std::string label = test_case.prime;
        CHECK_AT(label, prime_capacitor::is_prime(prime_capacitor::BigInteger::from_words(p)));
        const Words n = reference_product(p, large_prime);
        check_answer(label, n, detail::ecm(n, test_case.b1, test_case.b2, 1, test_case.sigma), p);
        check_answer(label + " from an earlier sigma", n,
                     detail::ecm(n, test_case.b1, test_case.b2, 3, test_case.sigma - 2), p);
        if (test_case.needs_stage_two) {
            check_answer(label + " first stage only", n, detail::ecm(n, test_case.b1, test_case.b1, 1, test_case.sigma),
                         std::nullopt);
        }
    }
}

/// Primes of about 40 bits times large_prime: the method must find each
/// with at most curve_sweep_curves curves. GMP-ECM's table expects 74 curves
/// with B1 = 11,000 for a 20-digit factor, so 400 curves with B1 = 2,000
/// leave a wide margin for 12 digits.
void check_curve_sweep() {
    RandomGenerator random(0x5EED0005u);
    for (int index = 0; index < curve_sweep_count.value(); ++index) {
        Word p = 0;
        while (p == 0) {
            const Word candidate = (Word{1} << 39) + random.next_below(Word{1} << 39);
            if (test_support::is_prime_by_reference_test(candidate | 1u)) {
                p = candidate | 1u;
            }
        }
        const Words n = reference_product({p}, large_prime);
        const std::uint64_t first_sigma = 6 + random.next_below(1000000);
        check_answer(std::to_string(p), n, detail::ecm(n, 2000, 200000, curve_sweep_curves, first_sigma), Words{p});
    }
}

/// The setup of a curve needs the inverse of 16 u^3 v, where u = sigma^2 - 5
/// and v = 4 sigma. When that shares a prime with n, the prime is the answer,
/// even with the smallest bounds. The same holds for the denominators 7 and
/// 5 of the first starting values of the p + 1 method.
void check_failed_inverses() {
    // sigma = 6: u = 31 and v = 24 = 2^3 * 3. sigma = 7: u = 44 = 2^2 * 11.
    check_answer("31 with sigma 6", reference_product({31}, large_prime),
                 detail::ecm(reference_product({31}, large_prime), 2, 2, 1, 6), Words{31});
    check_answer("3 with sigma 6", reference_product({3}, large_prime),
                 detail::ecm(reference_product({3}, large_prime), 2, 2, 1, 6), Words{3});
    check_answer("11 with sigma 7", reference_product({11}, large_prime),
                 detail::ecm(reference_product({11}, large_prime), 2, 2, 1, 7), Words{11});
    check_answer("7 with seed 2/7", reference_product({7}, large_prime),
                 detail::williams_p_plus_1(reference_product({7}, large_prime), 2, 2, 1), Words{7});
    // The first starting value, 2/7, is 1 modulo 5, and V_2(1) - 2 = -3 is
    // not 0 modulo 5, so only the inverse of 5 for 6/5 finds 5.
    check_answer("5 with seed 6/5", reference_product({5}, large_prime),
                 detail::williams_p_plus_1(reference_product({5}, large_prime), 2, 2, 2), Words{5});
}

// ### Other Inputs ###

/// Prime inputs give no factor, zero words at the top change nothing, and
/// n = 15 on one word gives 5: with B1 = 10, the exponent 2^3 * 3^2 * 5 * 7
/// is a multiple of 4, the order of 3 modulo 5.
void check_other_inputs() {
    check_answer("large prime p - 1", large_prime, detail::pollard_p_minus_1(large_prime, 1000, 100000), std::nullopt);
    check_answer("large prime p + 1", large_prime, detail::williams_p_plus_1(large_prime, 1000, 100000, 3),
                 std::nullopt);
    check_answer("large prime ECM", large_prime, detail::ecm(large_prime, 1000, 100000, 3, 6), std::nullopt);
    check_answer("15", {15}, detail::pollard_p_minus_1({15}, 10, 10), Words{5});

    // 4621 is prime and 4620 = 2^2 * 3 * 5 * 7 * 11, so B1 = 20 finds it. The
    // order of 3 modulo 1000000007 has a prime factor far above 20.
    const Word smooth = 4621;
    const Word other = 1000000007;
    CHECK(test_support::is_prime_by_reference_test(smooth));
    CHECK(test_support::is_prime_by_reference_test(other));
    CHECK(predict_p_minus_1(smooth, 20, 20));
    CHECK(!predict_p_minus_1(other, 20, 20));
    const Words n = reference_product({smooth}, {other});
    check_answer("4621 * 1000000007", n, detail::pollard_p_minus_1(n, 20, 20), Words{smooth});
    Words padded = n;
    padded.push_back(0);
    padded.push_back(0);
    check_answer("with zero words at the top", n, detail::pollard_p_minus_1(padded, 20, 20), Words{smooth});
}

// ### Several Threads ###

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED

/// Runs the three methods on four threads at once and compares each answer
/// with the same call made on this thread. ThreadSanitizer builds check the
/// same calls for data races.
void check_several_threads() {
    constexpr unsigned thread_count = 4;
    std::vector<Words> inputs;
    RandomGenerator random(0x5EED0006u);
    for (unsigned index = 0; index < thread_count; ++index) {
        inputs.push_back(reference_product({random_sweep_prime(random)}, large_prime));
    }
    const auto run_all = [](const Words& n) {
        std::vector<std::optional<Words>> answers;
        answers.push_back(detail::pollard_p_minus_1(n, 2000, 100000));
        answers.push_back(detail::williams_p_plus_1(n, 2000, 100000, 3));
        answers.push_back(detail::ecm(n, 500, 20000, 20, 6));
        return answers;
    };
    std::vector<std::vector<std::optional<Words>>> results(thread_count);
    std::vector<std::thread> threads;
    for (unsigned index = 0; index < thread_count; ++index) {
        threads.emplace_back([&, index] { results[index] = run_all(inputs[index]); });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    for (unsigned index = 0; index < thread_count; ++index) {
        const std::vector<std::optional<Words>> expected = run_all(inputs[index]);
        for (std::size_t method = 0; method < expected.size(); ++method) {
            CHECK_EQUAL_AT(index, decimal(results[index][method]), decimal(expected[method]));
        }
    }
}

#endif // PRIME_CAPACITOR_TEST_THREADS_SUPPORTED

void run_tests() {
    check_large_prime();
    check_argument_rules();
    check_stage_two_step();
    check_schedule();
    check_exact_sweeps();
    check_built_p_minus_1();
    check_built_p_plus_1();
    check_found_at_once();
    check_curve_cases();
    check_curve_sweep();
    check_failed_inverses();
    check_other_inputs();
#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
    check_several_threads();
#endif
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-factor-finding", argument_count, arguments, run_tests);
}
