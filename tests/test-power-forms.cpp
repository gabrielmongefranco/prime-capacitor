/*
This file is part of Prime Capacitor
test-power-forms.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-26
Summary: Tests for numbers of the form b^n + c without building them: the
         remainder and divisibility checks against expanded numbers and an
         independent modular power, the exact prime exponents against
         repeated division, and the search for small prime factors against
         trial division of the expanded numbers and published factors.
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
#include <vector>

// Only the documented umbrella header is included, so this test also checks
// that it declares the functions for numbers of the form b^n + c.
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::divides_power_plus_constant;
using prime_capacitor::exponent_in_power_minus_one;
using prime_capacitor::exponent_in_power_plus_one;
using prime_capacitor::find_small_factors_of_power;
using prime_capacitor::power_plus_constant_remainder;
using prime_capacitor::PowerFormSign;
using prime_capacitor::PrimeFactor;
using test_support::RandomGenerator;
using test_support::TierValue;

constexpr std::uint64_t largest_64_bit_value = UINT64_MAX;
constexpr std::uint64_t two_to_32 = std::uint64_t{1} << 32;
constexpr std::uint64_t two_to_63 = std::uint64_t{1} << 63;

// Each TierValue below holds the setting for the quick tier, then for the long
// tier.

// The search is compared with trial division of the expanded b^n - 1 and
// b^n + 1 by every prime up to this limit, for every n up to the next value.
constexpr TierValue<std::uint64_t> brute_force_search_limit{10000, 1000000};
constexpr TierValue<std::uint64_t> brute_force_largest_exponent{64, 128};

// The number of random cases compared with the slow reference power.
constexpr TierValue<int> random_remainder_cases{3000, 100000};

// The number of random searches compared prime by prime with the remainder
// function, and the limit of each search.
constexpr TierValue<int> random_search_cases{60, 600};
constexpr TierValue<std::uint64_t> random_search_limit{20000, 200000};

// ### Helpers ###

/// The name of the exception that operation throws, or "no exception". The
/// message of an invalid_argument must be a sentence that ends with a full stop.
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::invalid_argument";
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

/// The remainder of a BigInteger divided by p, for p below 2^32, read 32 bits
/// at a time from the top so that no product passes 2^64.
std::uint64_t remainder_of(const BigInteger& value, std::uint64_t p) {
    std::uint64_t remainder = 0;
    const std::vector<std::uint64_t>& words = value.words();
    for (std::size_t index = words.size(); index-- > 0;) {
        remainder = ((remainder << 32) | (words[index] >> 32)) % p;
        remainder = ((remainder << 32) | (words[index] & 0xFFFFFFFFu)) % p;
    }
    return remainder;
}

/// The number of times p divides a nonzero value, by repeated division.
std::uint64_t exponent_by_division(BigInteger value, std::uint64_t p) {
    const BigInteger divisor(p);
    std::uint64_t count = 0;
    for (;;) {
        BigInteger::DivisionResult division = value.divide(divisor);
        if (!division.remainder.is_zero()) {
            return count;
        }
        value = division.quotient;
        ++count;
    }
}

/// (b^n + c) mod m from the expanded b^n, with the sign of c handled as in
/// ordinary arithmetic: when b^n + c is negative, the remainder of its
/// magnitude is subtracted from m.
std::uint64_t expanded_remainder(const BigInteger& power, std::int64_t c, std::uint64_t m) {
    const BigInteger modulus(m);
    if (c >= 0) {
        return *(power + static_cast<std::uint64_t>(c)).modulo(modulus).to_uint64();
    }
    const BigInteger magnitude(0 - static_cast<std::uint64_t>(c));
    if (power >= magnitude) {
        return *(power - magnitude).modulo(modulus).to_uint64();
    }
    const std::uint64_t remainder = *(magnitude - power).modulo(modulus).to_uint64();
    return remainder == 0 ? 0 : m - remainder;
}

/// Every prime of the list that divides value, with its exponent, by trial
/// division of the expanded value.
std::vector<PrimeFactor> factors_by_trial_division(const BigInteger& value, const std::vector<std::uint64_t>& primes) {
    std::vector<PrimeFactor> found;
    for (const std::uint64_t prime : primes) {
        if (remainder_of(value, prime) == 0) {
            found.push_back(PrimeFactor{prime, static_cast<unsigned>(exponent_by_division(value, prime))});
        }
    }
    return found;
}

/// The primes up to limit, from the reference sieve.
std::vector<std::uint64_t> primes_up_to(std::uint64_t limit) {
    const std::vector<bool> is_prime_flag = test_support::sieve_below(limit + 1);
    std::vector<std::uint64_t> primes;
    for (std::uint64_t value = 2; value <= limit; ++value) {
        if (is_prime_flag[static_cast<std::size_t>(value)]) {
            primes.push_back(value);
        }
    }
    return primes;
}

std::string describe(std::uint64_t b, std::uint64_t n, PowerFormSign sign, std::uint64_t limit) {
    return std::to_string(b) + "^" + std::to_string(n) + (sign == PowerFormSign::plus_one ? " + 1" : " - 1") +
           " up to " + std::to_string(limit);
}

std::string describe(const std::vector<PrimeFactor>& factors) {
    std::string text = "{";
    for (const PrimeFactor& factor : factors) {
        text += " " + std::to_string(factor.prime) + "^" + std::to_string(factor.exponent);
    }
    return text + " }";
}

void check_factor_list(const std::string& input, const std::vector<PrimeFactor>& actual,
                       const std::vector<PrimeFactor>& expected) {
    CHECK_EQUAL_AT(input, describe(actual), describe(expected));
}

// ### Remainders And Divisibility ###

void check_remainders_against_expansion() {
    const std::int64_t constants[] = {-1000, -7, -1, 0, 1, 2, 1000, INT64_MIN, INT64_MAX};
    const std::uint64_t moduli[] = {1,  2,  3,    4,  7,  8, 9, 10, 64, 97, 1000, two_to_32 + 15, two_to_63,
                                    largest_64_bit_value};
    for (std::uint64_t b = 0; b <= 12; ++b) {
        BigInteger power(1);
        for (std::uint64_t n = 0; n <= 40; ++n) {
            for (const std::int64_t c : constants) {
                for (const std::uint64_t m : moduli) {
                    const std::string input = std::to_string(b) + "^" + std::to_string(n) + " + " +
                                              std::to_string(c) + " mod " + std::to_string(m);
                    const std::uint64_t expected = expanded_remainder(power, c, m);
                    CHECK_EQUAL_AT(input, power_plus_constant_remainder(b, n, c, m), expected);
                    CHECK_EQUAL_AT(input, divides_power_plus_constant(m, b, n, c), expected == 0);
                }
            }
            power = power * b;
        }
    }

    // Special values that follow from the definition.
    CHECK_EQUAL(power_plus_constant_remainder(12345, 0, 5, 7), std::uint64_t{6});  // 1 + 5
    CHECK_EQUAL(power_plus_constant_remainder(0, 0, 0, 7), std::uint64_t{1});      // 0^0 = 1
    CHECK_EQUAL(power_plus_constant_remainder(0, 99, -3, 7), std::uint64_t{4});    // 0 - 3 = -3
    CHECK_EQUAL(power_plus_constant_remainder(largest_64_bit_value, largest_64_bit_value, INT64_MIN, 1),
                std::uint64_t{0});
    CHECK_EQUAL(power_plus_constant_remainder(2, 3, -10, 7), std::uint64_t{5});    // 8 - 10 = -2
    CHECK_EQUAL(power_plus_constant_remainder(2, 64, 0, two_to_63), std::uint64_t{0});
    CHECK_EQUAL(power_plus_constant_remainder(3, 1, INT64_MIN, two_to_63), std::uint64_t{3});

    // m = 0 is rejected by both functions.
    CHECK_EQUAL(exception_thrown_by([] { power_plus_constant_remainder(2, 3, 1, 0); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { divides_power_plus_constant(0, 2, 3, 1); }),
                std::string("std::invalid_argument"));
}

/// Compares random cases with the slow reference power of test-support.hpp,
/// which shares no code with the library. The moduli include odd values,
/// even values, powers of two, and odd values times large powers of two, so
/// that both ways of taking the power are reached with 64-bit exponents.
void check_remainders_against_reference_power() {
    RandomGenerator random(0x5eed0001u);
    const int cases = random_remainder_cases.value();
    for (int index = 0; index < cases; ++index) {
        const std::uint64_t b = random.next();
        const std::uint64_t n = random.next();
        const std::int64_t c = static_cast<std::int64_t>(random.next());
        std::uint64_t m = random.next();
        switch (index % 4) {
        case 0:
            m |= 1u;
            break;
        case 1:
            m &= ~std::uint64_t{1};
            break;
        case 2:
            m = std::uint64_t{1} << random.next_below(64);
            break;
        default:
            m = (m >> 40 | 1u) << random.next_below(24);
            break;
        }
        if (m < 2) {
            m = 2;
        }
        const std::uint64_t power = test_support::power_modulo(b % m, n, m);
        std::uint64_t constant_remainder = 0;
        if (c >= 0) {
            constant_remainder = static_cast<std::uint64_t>(c) % m;
        } else {
            const std::uint64_t magnitude_remainder = (0 - static_cast<std::uint64_t>(c)) % m;
            constant_remainder = magnitude_remainder == 0 ? 0 : m - magnitude_remainder;
        }
        const std::uint64_t expected = test_support::add_modulo(power, constant_remainder, m);
        const std::string input = std::to_string(b) + "^" + std::to_string(n) + " + " + std::to_string(c) +
                                  " mod " + std::to_string(m);
        CHECK_EQUAL_AT(input, power_plus_constant_remainder(b, n, c, m), expected);
    }
}

/// Known factors of 2^67 - 1, 2^32 + 1, and 2^64 + 1. The test multiplies
/// each pair back to the number, and the residues modulo 8, 128, and 134 were
/// also checked with Python integers.
void check_known_divisibility() {
    CHECK(BigInteger(193707721) * BigInteger(761838257287) == BigInteger::power_of_two(67).minus(1));
    CHECK(BigInteger(641) * BigInteger(6700417) == BigInteger::power_of_two(32).plus(1));
    CHECK(BigInteger(274177) * BigInteger(67280421310721) == BigInteger::power_of_two(64).plus(1));

    CHECK(divides_power_plus_constant(193707721, 2, 67, -1));
    CHECK(divides_power_plus_constant(761838257287, 2, 67, -1));
    CHECK(!divides_power_plus_constant(193707723, 2, 67, -1));
    // Every prime factor of 2^67 - 1 is 1 modulo 2 * 67 and 1 or 7 modulo 8.
    CHECK_EQUAL(193707721 % 134, 1);
    CHECK_EQUAL(761838257287 % 134, 1);
    CHECK_EQUAL(193707721 % 8, 1);
    CHECK_EQUAL(761838257287 % 8, 7);

    CHECK(divides_power_plus_constant(641, 2, 32, 1));
    CHECK(divides_power_plus_constant(6700417, 2, 32, 1));
    CHECK(divides_power_plus_constant(274177, 2, 64, 1));
    CHECK(divides_power_plus_constant(67280421310721, 2, 64, 1));
    CHECK_EQUAL(274177 % 128, 1);
    CHECK_EQUAL(67280421310721 % 128, 1);

    // 3 divides 2^64 - 1 and the order of 2 modulo 7 is 3, so 7 divides
    // 2^(2^64 - 1) - 1. A power of 2 with an odd exponent is 2 modulo 3, so 3
    // does not.
    CHECK(divides_power_plus_constant(7, 2, largest_64_bit_value, -1));
    CHECK(!divides_power_plus_constant(3, 2, largest_64_bit_value, -1));
    CHECK_EQUAL(power_plus_constant_remainder(2, largest_64_bit_value, -1, 3), std::uint64_t{1});
}

// ### Exponents ###

void check_exponents_against_division() {
    std::vector<std::uint64_t> primes = primes_up_to(43);
    primes.push_back(1093);
    primes.push_back(3511);
    for (std::uint64_t b = 2; b <= 60; ++b) {
        BigInteger power(1);
        for (std::uint64_t n = 1; n <= 120; ++n) {
            power = power * b;
            const BigInteger minus_one = power - 1;
            const BigInteger plus_one = power + 1;
            for (const std::uint64_t p : primes) {
                const std::string input = std::to_string(b) + "^" + std::to_string(n) + " +- 1 at " + std::to_string(p);
                const std::uint64_t expected_minus = remainder_of(minus_one, p) == 0 ? exponent_by_division(minus_one, p) : 0;
                const std::uint64_t expected_plus = remainder_of(plus_one, p) == 0 ? exponent_by_division(plus_one, p) : 0;
                CHECK_EQUAL_AT(input, exponent_in_power_minus_one(b, n, p), expected_minus);
                CHECK_EQUAL_AT(input, exponent_in_power_plus_one(b, n, p), expected_plus);
            }
        }
    }
}

void check_special_exponents() {
    // 1,093 and 3,511 are the Wieferich primes: their squares divide 2^(p-1) - 1,
    // and the orders of 2 modulo them are 364 and 1,755.
    CHECK_EQUAL(exponent_in_power_minus_one(2, 364, 1093), std::uint64_t{2});
    CHECK_EQUAL(exponent_in_power_minus_one(2, 1755, 3511), std::uint64_t{2});
    // 3 divides 4 - 1 once, and 3^40 = 12,157,665,459,056,928,801 adds 40.
    CHECK_EQUAL(exponent_in_power_minus_one(4, 12157665459056928801u, 3), std::uint64_t{41});
    // (2^64 - 1)^2 - 1 = (2^64 - 2) * 2^64 = 2^65 * (2^63 - 1).
    CHECK_EQUAL(exponent_in_power_minus_one(largest_64_bit_value, 2, 2), std::uint64_t{65});
    CHECK_EQUAL(exponent_in_power_plus_one(largest_64_bit_value, 1, 2), std::uint64_t{64});
    // 3^odd - 1 is 2 modulo 4.
    CHECK_EQUAL(exponent_in_power_minus_one(3, largest_64_bit_value, 2), std::uint64_t{1});
    // 2^61 - 1 is prime, so it divides itself once and does not divide
    // 2^122 + 1, which leaves a remainder of 2.
    const std::uint64_t mersenne_61 = (std::uint64_t{1} << 61) - 1;
    CHECK_EQUAL(exponent_in_power_minus_one(2, 61, mersenne_61), std::uint64_t{1});
    CHECK_EQUAL(exponent_in_power_plus_one(2, 122, mersenne_61), std::uint64_t{0});
    // The largest 64-bit prime p = 2^64 - 59. (p + 1)^1 - 1 = p, and by the
    // binomial theorem (p + 1)^p - 1 = p^2 * (1 + p * (p - 1) / 2 + ...), so p
    // divides it twice; a Python check of (p + 1)^p modulo p^3 agrees.
    const std::uint64_t largest_prime = prime_capacitor::largest_64_bit_prime;
    CHECK_EQUAL(exponent_in_power_minus_one(largest_prime + 1, 1, largest_prime), std::uint64_t{1});
    CHECK_EQUAL(exponent_in_power_minus_one(largest_prime + 1, largest_prime, largest_prime), std::uint64_t{2});
    CHECK_EQUAL(exponent_in_power_plus_one(largest_prime - 1, 1, largest_prime), std::uint64_t{1});
    // A prime that divides b gives 0, and so does 2 with an even b.
    CHECK_EQUAL(exponent_in_power_minus_one(10, 5, 5), std::uint64_t{0});
    CHECK_EQUAL(exponent_in_power_plus_one(10, 5, 2), std::uint64_t{0});

    const std::string invalid = "std::invalid_argument";
    CHECK_EQUAL(exception_thrown_by([] { exponent_in_power_minus_one(0, 5, 3); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { exponent_in_power_minus_one(1, 5, 3); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { exponent_in_power_plus_one(0, 5, 3); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { exponent_in_power_plus_one(1, 5, 3); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { exponent_in_power_minus_one(2, 0, 3); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { exponent_in_power_plus_one(2, 0, 3); }), invalid);
    for (const std::uint64_t not_prime : {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{4}, largest_64_bit_value}) {
        CHECK_EQUAL_AT(not_prime, exception_thrown_by([not_prime] { exponent_in_power_minus_one(3, 5, not_prime); }),
                       invalid);
        CHECK_EQUAL_AT(not_prime, exception_thrown_by([not_prime] { exponent_in_power_plus_one(3, 5, not_prime); }),
                       invalid);
    }
}

// ### Search For Small Factors ###

void check_search_against_trial_division() {
    const std::uint64_t limit = brute_force_search_limit.value();
    const std::uint64_t largest_exponent = brute_force_largest_exponent.value();
    const std::vector<std::uint64_t> primes = primes_up_to(limit);
    for (std::uint64_t b = 2; b <= 12; ++b) {
        BigInteger power(1);
        for (std::uint64_t n = 1; n <= largest_exponent; ++n) {
            power = power * b;
            check_factor_list(describe(b, n, PowerFormSign::minus_one, limit),
                              find_small_factors_of_power(b, n, PowerFormSign::minus_one, limit),
                              factors_by_trial_division(power - 1, primes));
            check_factor_list(describe(b, n, PowerFormSign::plus_one, limit),
                              find_small_factors_of_power(b, n, PowerFormSign::plus_one, limit),
                              factors_by_trial_division(power + 1, primes));
        }
    }
}

// Every prime up to 10^5 that divides (2^40 + 1)^720,720 - 1, with its
// exponent, from a Python script with built-in integers only, which tried
// every prime up to 10^5 with pow(b, n, p^k). 720,720 = 2^4 * 3^2 * 5 * 7 * 11 * 13 has 240 divisors.
const std::vector<PrimeFactor> composite_exponent_minus_factors = {
    {2, 44},     {3, 4},      {5, 2},      {7, 2},      {11, 2},     {13, 2},     {17, 1},     {19, 1},
    {23, 1},     {29, 1},     {31, 1},     {37, 1},     {41, 1},     {43, 1},     {53, 1},     {61, 1},
    {67, 1},     {71, 1},     {73, 1},     {79, 1},     {89, 1},     {109, 1},    {113, 1},    {127, 1},
    {131, 1},    {151, 1},    {157, 1},    {181, 1},    {193, 1},    {199, 1},    {211, 1},    {241, 1},
    {281, 1},    {313, 1},    {317, 1},    {331, 1},    {337, 1},    {353, 1},    {397, 1},    {421, 1},
    {463, 1},    {491, 1},    {521, 1},    {541, 1},    {547, 1},    {571, 1},    {617, 1},    {631, 1},
    {641, 1},    {661, 1},    {673, 1},    {677, 1},    {859, 1},    {881, 1},    {911, 1},    {937, 1},
    {991, 1},    {1009, 1},   {1093, 1},   {1171, 1},   {1201, 1},   {1249, 1},   {1321, 1},   {1327, 1},
    {1549, 1},   {1873, 1},   {2003, 1},   {2017, 1},   {2081, 1},   {2161, 1},   {2311, 1},   {2341, 1},
    {2503, 1},   {2521, 1},   {2731, 1},   {2791, 1},   {2861, 1},   {2971, 1},   {3121, 1},   {3301, 1},
    {3361, 1},   {3433, 1},   {3529, 1},   {3697, 1},   {3719, 1},   {4621, 1},   {4801, 1},   {6007, 1},
    {6553, 1},   {6689, 1},   {7151, 1},   {7333, 1},   {7393, 1},   {7489, 1},   {7723, 1},   {8009, 1},
    {8191, 1},   {8581, 1},   {8933, 1},   {9241, 1},   {9829, 1},   {11551, 1},  {11831, 1},  {13001, 1},
    {13729, 1},  {14561, 1},  {15217, 1},  {16381, 1},  {17041, 1},  {17137, 1},  {18481, 1},  {19013, 1},
    {19531, 1},  {20021, 1},  {20593, 1},  {21841, 1},  {23167, 1},  {23269, 1},  {24091, 1},  {25741, 1},
    {26209, 1},  {30577, 1},  {33601, 1},  {34651, 1},  {35569, 1},  {36037, 1},  {37181, 1},  {38611, 1},
    {42901, 1},  {48049, 1},  {51481, 1},  {55441, 1},  {56629, 1},  {56941, 1},  {61681, 1},  {62581, 1},
    {65521, 1},  {72073, 1},  {73009, 1},  {79561, 1},  {95257, 1},  {97813, 1},  {98869, 1}};

// The same for (2^40 + 1)^720,720 + 1, from the same script.
const std::vector<PrimeFactor> composite_exponent_plus_factors = {
    {2, 1},     {97, 1},    {769, 1},   {1153, 1},  {3169, 1},  {5281, 1},  {6337, 1},  {6977, 1},
    {8737, 1},  {20161, 1}, {21121, 1}, {21313, 1}, {30241, 1}, {37441, 1}, {61153, 1}, {96097, 1}};

// The primes up to 10^4 that divide 10^(2^64 - 1) - 1 and 3^(2^64 - 1) + 1,
// from the same script.
const std::vector<PrimeFactor> base_10_minus_factors = {{3, 3},   {31, 1},  {37, 1},  {41, 1},
                                                        {271, 1}, {613, 1}, {1283, 1}};
const std::vector<PrimeFactor> base_3_plus_factors = {{2, 2},    {7, 1},    {31, 1},   {61, 1},
                                                      {103, 1},  {271, 1},  {307, 1},  {613, 1},
                                                      {1021, 1}, {1531, 1}, {1543, 1}, {3847, 1}};

void check_search_examples() {
    const PowerFormSign minus = PowerFormSign::minus_one;
    const PowerFormSign plus = PowerFormSign::plus_one;

    // One step, 134, with the classes 1 and 7 modulo 8.
    check_factor_list("2^67 - 1", find_small_factors_of_power(2, 67, minus, std::uint64_t{1} << 28),
                      {{193707721, 1}});
    // The order of 2 is 64, and 2^32 + 1 fits in 64 bits, so it is factored.
    check_factor_list("2^32 + 1", find_small_factors_of_power(2, 32, plus, std::uint64_t{1} << 23),
                      {{641, 1}, {6700417, 1}});
    // The order of 2 is 128, and 2^64 + 1 does not fit, so it is searched.
    // Every prime factor of a Fermat number 2^(2^j) + 1 is 1 modulo 2^(j+2),
    // so the step is 256 rather than the order 128.
    check_factor_list("2^64 + 1", find_small_factors_of_power(2, 64, plus, std::uint64_t{1} << 20), {{274177, 1}});
    // The published factor 274177 is 1071 * 256 + 1, so it is the first
    // member of its class that the search reaches, and the limits on either
    // side of it pin down where the walk starts and stops.
    check_factor_list("2^64 + 1 up to 274176", find_small_factors_of_power(2, 64, plus, 274176), {});
    check_factor_list("2^64 + 1 up to 274177", find_small_factors_of_power(2, 64, plus, 274177), {{274177, 1}});
    check_factor_list("2^64 + 1 up to 274178", find_small_factors_of_power(2, 64, plus, 274178), {{274177, 1}});

    // Completeness for the two Fermat numbers that take the search path,
    // checked against divisibility one prime at a time, which shares no code
    // with the search. 2^256 + 1 has no factor anywhere near this limit, and
    // the sweep proves the empty answer rather than assuming it.
    const std::uint64_t fermat_limit = std::uint64_t{1} << 20;
    const std::uint64_t fermat_exponents[] = {64, 256};
    for (const std::uint64_t exponent : fermat_exponents) {
        const std::vector<PrimeFactor> found = find_small_factors_of_power(2, exponent, plus, fermat_limit);
        std::size_t next_fermat = 0;
        for (const std::uint64_t prime : primes_up_to(fermat_limit)) {
            const bool divides = divides_power_plus_constant(prime, 2, exponent, 1);
            const bool listed = next_fermat < found.size() && found[next_fermat].prime == prime;
            CHECK_EQUAL_AT(prime, listed, divides);
            if (listed) {
                ++next_fermat;
            }
        }
        CHECK_EQUAL_AT(exponent, next_fermat, found.size());
    }

    // The same completeness check for exponents that are multiples of four
    // with an odd part above 1. These take the doubled step too, and no
    // Fermat number is among them, so they cover exactly what the narrower
    // rule used to exclude. Checked prime by prime against divisibility,
    // which shares no code with the search.
    const std::uint64_t doubled_limit = std::uint64_t{1} << 20;
    const std::uint64_t doubled_exponents[] = {68, 76, 100, 132, 204};
    for (const std::uint64_t exponent : doubled_exponents) {
        const std::vector<PrimeFactor> found = find_small_factors_of_power(2, exponent, plus, doubled_limit);
        std::size_t next_found = 0;
        for (const std::uint64_t prime : primes_up_to(doubled_limit)) {
            const bool divides = divides_power_plus_constant(prime, 2, exponent, 1);
            const bool listed = next_found < found.size() && found[next_found].prime == prime;
            CHECK_EQUAL_AT(prime, listed, divides);
            if (listed) {
                ++next_found;
            }
        }
        CHECK_EQUAL_AT(exponent, next_found, found.size());
    }

    // Exponents with one factor of two keep the plain order as their step,
    // because the proof of the doubled step needs four to divide the
    // exponent. These are the control for the cases above.
    const std::uint64_t single_two_exponents[] = {6, 10, 14, 22};
    for (const std::uint64_t exponent : single_two_exponents) {
        const std::vector<PrimeFactor> found = find_small_factors_of_power(2, exponent, plus, doubled_limit);
        std::size_t next_found = 0;
        for (const std::uint64_t prime : primes_up_to(doubled_limit)) {
            const bool divides = divides_power_plus_constant(prime, 2, exponent, 1);
            const bool listed = next_found < found.size() && found[next_found].prime == prime;
            CHECK_EQUAL_AT(prime, listed, divides);
            if (listed) {
                ++next_found;
            }
        }
        CHECK_EQUAL_AT(exponent, next_found, found.size());
    }

    // A base other than 2 keeps the plain order, because the proof rests on
    // the quadratic character of 2 and does not carry to another base.
    const std::uint64_t other_base_exponents[] = {4, 8, 12, 20};
    for (const std::uint64_t exponent : other_base_exponents) {
        for (const std::uint64_t base : {std::uint64_t{3}, std::uint64_t{5}, std::uint64_t{7}}) {
            const std::vector<PrimeFactor> found = find_small_factors_of_power(base, exponent, plus, doubled_limit);
            std::size_t next_found = 0;
            for (const std::uint64_t prime : primes_up_to(doubled_limit)) {
                const bool divides = divides_power_plus_constant(prime, base, exponent, 1);
                const bool listed = next_found < found.size() && found[next_found].prime == prime;
                CHECK_EQUAL_AT(prime, listed, divides);
                if (listed) {
                    ++next_found;
                }
            }
            CHECK_EQUAL_AT(exponent, next_found, found.size());
        }
    }

    // An exponent whose odd part puts the order above half the largest useful
    // step. The exponent 2^61 * 3 gives an order of 2^62 * 3, and doubling
    // that would pass 2^64 and wrap to a stride that is not a multiple of the
    // true one, which would quietly miss factors. The search must form no
    // step at all instead, which is right because the smallest number in the
    // class is already above any 64-bit limit. This is the case the old guard
    // on the count of twos did not cover, since 61 + 2 is still below 64.
    check_factor_list("2^(2^61 * 3) + 1", find_small_factors_of_power(2, (std::uint64_t{1} << 61) * 3, plus,
                                                                      largest_64_bit_value),
                      {});

    // n = 2^62 is the largest exponent whose doubled step would need 2^64.
    // No 64-bit number above 1 is 1 modulo 2^64, so the answer is empty and
    // the search must not form a step at all.
    check_factor_list("2^(2^62) + 1", find_small_factors_of_power(2, std::uint64_t{1} << 62, plus,
                                                                  largest_64_bit_value),
                      {});

    // A control for the minus-one form: 257 is 1 modulo 256 but not 1 modulo
    // 512, and it divides 2^128 - 1 rather than 2^128 + 1, so the plus-one
    // answer is empty whichever stride the search takes.
    check_factor_list("2^128 + 1 up to 1000", find_small_factors_of_power(2, 128, plus, 1000), {});
    check_factor_list("2^128 - 1 up to 1000", find_small_factors_of_power(2, 128, minus, 1000),
                      {{3, 1}, {5, 1}, {17, 1}, {257, 1}, {641, 1}});

    // 2^64 - 1 has the divisors 51, 85, 257, and others, which give several
    // steps. Each prime up to 10^4 is also checked on its own.
    const std::vector<PrimeFactor> base_10 = find_small_factors_of_power(10, largest_64_bit_value, minus, 10000);
    check_factor_list("10^(2^64 - 1) - 1", base_10, base_10_minus_factors);
    std::size_t next_found = 0;
    for (const std::uint64_t prime : primes_up_to(10000)) {
        const bool divides = divides_power_plus_constant(prime, 10, largest_64_bit_value, -1);
        const bool listed = next_found < base_10.size() && base_10[next_found].prime == prime;
        CHECK_EQUAL_AT(prime, listed, divides);
        if (listed) {
            ++next_found;
        }
    }
    check_factor_list("3^(2^64 - 1) + 1", find_small_factors_of_power(3, largest_64_bit_value, plus, 10000),
                      base_3_plus_factors);

    // A very composite n, where many orders give steps and most steps are
    // multiples of smaller ones.
    const std::uint64_t base_2_40_plus_1 = (std::uint64_t{1} << 40) + 1;
    check_factor_list("(2^40 + 1)^720720 - 1", find_small_factors_of_power(base_2_40_plus_1, 720720, minus, 100000),
                      composite_exponent_minus_factors);
    check_factor_list("(2^40 + 1)^720720 + 1", find_small_factors_of_power(base_2_40_plus_1, 720720, plus, 100000),
                      composite_exponent_plus_factors);

    // Limits at the edges. 2 is the smallest prime, and 2^n - 1 is odd.
    check_factor_list("2^67 - 1 up to 2", find_small_factors_of_power(2, 67, minus, 2), {});
    check_factor_list("3^1 - 1 up to 2", find_small_factors_of_power(3, 1, minus, 2), {{2, 1}});
    check_factor_list("3^4 - 1 up to 4", find_small_factors_of_power(3, 4, minus, 4), {{2, 4}});
    // The only possible order of a prime factor of 2^(2^32) + 1 is 2^33, whose
    // step, 2^34, is above the limit, so nothing is tried.
    check_factor_list("2^(2^32) + 1", find_small_factors_of_power(2, two_to_32, plus, std::uint64_t{1} << 30), {});
    // With the largest limit, the one candidate for 2^q - 1 with
    // q = 2^63 - 25, a prime, is 2q + 1 = 2^64 - 49, which is composite (a
    // Python check), and the next candidate would pass 2^64.
    check_factor_list("2^(2^63 - 25) - 1", find_small_factors_of_power(2, two_to_63 - 25, minus, largest_64_bit_value),
                      {});
    // For the prime n = 2^63 + 29 the step 2n passes 2^64, so only b - 1 = 2
    // and the exponent of 2 in 3^n - 1, which is 1, remain.
    check_factor_list("3^(2^63 + 29) - 1",
                      find_small_factors_of_power(3, two_to_63 + 29, minus, largest_64_bit_value), {{2, 1}});
    // For n = 2^63 the only order is 2^64, above every 64-bit step.
    check_factor_list("3^(2^63) + 1", find_small_factors_of_power(3, two_to_63, plus, largest_64_bit_value),
                      {{2, 1}});
    // b = 2^64 - 1: b + 1 = 2^64 has no odd prime factor.
    check_factor_list("(2^64 - 1)^1 + 1", find_small_factors_of_power(largest_64_bit_value, 1, plus, 1000), {{2, 64}});

    const std::string invalid = "std::invalid_argument";
    CHECK_EQUAL(exception_thrown_by([] { find_small_factors_of_power(0, 5, PowerFormSign::minus_one, 100); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { find_small_factors_of_power(1, 5, PowerFormSign::plus_one, 100); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { find_small_factors_of_power(2, 0, PowerFormSign::minus_one, 100); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { find_small_factors_of_power(2, 5, PowerFormSign::minus_one, 0); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { find_small_factors_of_power(2, 5, PowerFormSign::plus_one, 1); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { find_small_factors_of_power(2, 5, static_cast<PowerFormSign>(7), 100); }),
                invalid);
}

/// Compares random searches, with 64-bit bases and exponents, with a check of
/// every prime up to the limit by divides_power_plus_constant, which takes the
/// power directly and shares no code with the search. Some exponents are
/// products of small primes with many divisors, so that many steps are kept
/// and many are skipped as multiples of smaller ones.
void check_search_against_divisibility() {
    const std::uint64_t limit = random_search_limit.value();
    const std::vector<std::uint64_t> primes = primes_up_to(limit);
    const std::uint64_t small_primes[] = {2, 3, 5, 7, 11, 13};
    RandomGenerator random(0x5eed0002u);
    const int cases = random_search_cases.value();
    for (int index = 0; index < cases; ++index) {
        std::uint64_t b = 0;
        switch (index % 3) {
        case 0:
            b = 2 + random.next_below(30);
            break;
        case 1:
            b = random.next();
            break;
        default:
            b = largest_64_bit_value - random.next_below(4);
            break;
        }
        if (b < 2) {
            b = 2;
        }
        std::uint64_t n = 1;
        if (index % 2 == 0) {
            n = random.next() | 1u;
        } else {
            // A product of small prime powers that stays below 2^40.
            while (n < (std::uint64_t{1} << 30)) {
                n *= small_primes[random.next_below(6)];
            }
        }
        for (const PowerFormSign sign : {PowerFormSign::minus_one, PowerFormSign::plus_one}) {
            const std::int64_t constant = sign == PowerFormSign::plus_one ? 1 : -1;
            const std::vector<PrimeFactor> found = find_small_factors_of_power(b, n, sign, limit);
            const std::string input = describe(b, n, sign, limit);
            std::size_t next_found = 0;
            for (const std::uint64_t prime : primes) {
                const bool divides = divides_power_plus_constant(prime, b, n, constant);
                const bool listed = next_found < found.size() && found[next_found].prime == prime;
                CHECK_EQUAL_AT(input + " at " + std::to_string(prime), listed, divides);
                if (listed) {
                    CHECK_AT(input, found[next_found].exponent >= 1);
                    ++next_found;
                }
            }
            CHECK_EQUAL_AT(input, next_found, found.size());
        }
    }
}

/// Finds both prime factors of 2^67 - 1 with the class search alone.
void check_long_search() {
    if (!test_support::long_tier()) {
        return;
    }
    check_factor_list("2^67 - 1 up to 10^12",
                      find_small_factors_of_power(2, 67, PowerFormSign::minus_one, 1000000000000u),
                      {{193707721, 1}, {761838257287, 1}});
}

} // namespace

int main(int argc, char** argv) {
    return test_support::run("test-power-forms", argc, argv, [] {
        check_remainders_against_expansion();
        check_remainders_against_reference_power();
        check_known_divisibility();
        check_exponents_against_division();
        check_special_exponents();
        check_search_against_trial_division();
        check_search_examples();
        check_search_against_divisibility();
        check_long_search();
    });
}
