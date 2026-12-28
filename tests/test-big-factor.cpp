/*
This file is part of Prime Capacitor
test-big-factor.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-26
Summary: Tests of bounded factoring of large integers: factor_with_bound,
         SmallPrimeProducts, and the tree of prime products and trial
         division behind them. Each input is built from known primes with
         arithmetic written for the tests, so the expected answer is known
         without the library, and the two methods are compared with each
         other and with slow trial division.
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
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
#include <thread>
#endif

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#include "big-factor.hpp"
#include "big-primality.hpp"
#endif

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::BoundedFactorization;
using prime_capacitor::CofactorKind;
using prime_capacitor::PrimeFactor;
using prime_capacitor::SmallPrimeProducts;
using test_support::RandomGenerator;
using test_support::ReferenceWords;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// The number of numbers built from random primes, and the number of random
/// numbers compared with slow trial division.
constexpr TierValue<int> built_number_count{120, 1500};
constexpr TierValue<int> random_number_count{30, 200};

/// The largest number of words of the random numbers. Most of the time goes
/// to the strong probable-prime test of each cofactor, which grows with the
/// cube of its size up to maximum_tested_cofactor_bits.
constexpr TierValue<std::size_t> largest_random_words{100, 160};

/// The index of the ternary Fuss-Catalan number that is factored completely.
constexpr TierValue<std::uint64_t> fuss_catalan_index{4096, 16384};

/// The bounds used for the numbers built from random primes. The list holds
/// the smallest and largest bounds, bounds just below and at a prime, and
/// bounds on each side of the size where the tree replaces trial division
/// in the tests that use the internal functions.
constexpr std::uint64_t test_bounds[] = {2, 3, 4, 28, 100, 101, 1000, 65536, 1000003, 16777216};

// ### Reference Arithmetic ###

// These functions share no code with the library. Products come from
// test_support::multiply_words, and division by a small number works on
// 32-bit pieces, so every intermediate value fits in 64 bits.

ReferenceWords reference_from(std::uint64_t value) {
    return value == 0 ? ReferenceWords() : ReferenceWords{value};
}

/// Divides words by divisor in place and returns the remainder. divisor must
/// be from 1 to 2^32 - 1.
std::uint64_t reference_divide_small(ReferenceWords& words, std::uint64_t divisor) {
    std::uint64_t remainder = 0;
    for (std::size_t index = words.size(); index-- > 0;) {
        const std::uint64_t high = (remainder << 32) | (words[index] >> 32);
        const std::uint64_t high_quotient = high / divisor;
        remainder = high % divisor;
        const std::uint64_t low = (remainder << 32) | (words[index] & 0xFFFFFFFFu);
        const std::uint64_t low_quotient = low / divisor;
        remainder = low % divisor;
        words[index] = (high_quotient << 32) | low_quotient;
    }
    test_support::remove_top_zero_words(words);
    return remainder;
}

ReferenceWords reference_power(std::uint64_t base, unsigned exponent) {
    ReferenceWords result{1};
    const ReferenceWords factor = reference_from(base);
    for (unsigned step = 0; step < exponent; ++step) {
        result = test_support::multiply_words(result, factor);
    }
    return result;
}

/// 2^exponent - 1.
ReferenceWords mersenne_number(unsigned exponent) {
    ReferenceWords words((exponent + 63) / 64, ~std::uint64_t{0});
    if (exponent % 64 != 0) {
        words.back() = (std::uint64_t{1} << (exponent % 64)) - 1;
    }
    return words;
}

BigInteger to_big(const ReferenceWords& words) {
    return BigInteger::from_words(words);
}

/// The smallest prime at or above value, by the reference test.
std::uint64_t reference_next_prime(std::uint64_t value) {
    while (!test_support::is_prime_by_reference_test(value)) {
        ++value;
    }
    return value;
}

// ### Expected Answers ###

std::string factors_text(const std::vector<PrimeFactor>& factors) {
    if (factors.empty()) {
        return "no factors";
    }
    std::string text;
    for (const PrimeFactor& factor : factors) {
        text += (text.empty() ? "" : " * ") + std::to_string(factor.prime);
        if (factor.exponent != 1) {
            text += "^" + std::to_string(factor.exponent);
        }
    }
    return text;
}

/// A number built from known parts, and the answer expected for a bound.
struct BuiltNumber {
    ReferenceWords value;
    /// The primes below 2^64 in the number, distinct and ascending.
    std::vector<PrimeFactor> word_primes;
    /// A prime of 2^64 or more in the number, or empty for none.
    ReferenceWords large_prime;
};

ReferenceWords value_of(const std::vector<PrimeFactor>& word_primes, const ReferenceWords& large_prime) {
    ReferenceWords value = large_prime.empty() ? ReferenceWords{1} : large_prime;
    for (const PrimeFactor& factor : word_primes) {
        value = test_support::multiply_words(value, reference_power(factor.prime, factor.exponent));
    }
    return value;
}

BuiltNumber build_number(std::vector<PrimeFactor> word_primes, ReferenceWords large_prime) {
    std::sort(word_primes.begin(), word_primes.end(),
              [](const PrimeFactor& a, const PrimeFactor& b) { return a.prime < b.prime; });
    BuiltNumber built;
    built.value = value_of(word_primes, large_prime);
    built.word_primes = std::move(word_primes);
    built.large_prime = std::move(large_prime);
    return built;
}

/// Checks one answer against the parts the number was built from.
void check_against_parts(const std::string& input, const BuiltNumber& built, std::uint64_t bound,
                         const BoundedFactorization& actual) {
    std::vector<PrimeFactor> small;
    std::vector<PrimeFactor> large;
    unsigned large_count = built.large_prime.empty() ? 0u : 1u;
    for (const PrimeFactor& factor : built.word_primes) {
        (factor.prime <= bound ? small : large).push_back(factor);
        if (factor.prime > bound) {
            large_count += factor.exponent;
        }
    }
    const ReferenceWords cofactor = value_of(large, built.large_prime);
    if (cofactor.size() <= 1) {
        // A cofactor below 2^64 is factored completely.
        CHECK_EQUAL_AT(input, factors_text(actual.factors), factors_text(built.word_primes));
        CHECK_EQUAL_AT(input, actual.cofactor, BigInteger(1));
        CHECK_EQUAL_AT(input, actual.cofactor_kind, CofactorKind::one);
        return;
    }
    CHECK_EQUAL_AT(input, factors_text(actual.factors), factors_text(small));
    CHECK_EQUAL_AT(input, actual.cofactor, to_big(cofactor));
    if (large_count == 1) {
        // A prime of 2^64 or more passes every strong probable-prime test.
        CHECK_EQUAL_AT(input, actual.cofactor_kind, CofactorKind::unknown);
    } else {
        CHECK_AT(input, actual.cofactor_kind == CofactorKind::composite ||
                            actual.cofactor_kind == CofactorKind::unknown);
    }
}

bool same_answer(const BoundedFactorization& a, const BoundedFactorization& b) {
    return a.factors == b.factors && a.cofactor == b.cofactor && a.cofactor_kind == b.cofactor_kind;
}

/// The name of the exception that operation throws, or "no exception". The
/// message of an invalid_argument must end with a full stop.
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

// ### Checks ###

void check_arguments() {
    CHECK_EQUAL(exception_thrown_by([] { prime_capacitor::factor_with_bound(BigInteger(), 100); }),
                std::string("std::invalid_argument"));
    for (const std::uint64_t bound : {std::uint64_t{0}, std::uint64_t{1}, prime_capacitor::maximum_factor_bound + 1,
                                      ~std::uint64_t{0}}) {
        CHECK_EQUAL_AT(bound, exception_thrown_by([bound] { prime_capacitor::factor_with_bound(BigInteger(10), bound); }),
                       std::string("std::invalid_argument"));
        CHECK_EQUAL_AT(bound, exception_thrown_by([bound] { SmallPrimeProducts products(bound); }),
                       std::string("std::invalid_argument"));
    }
    const SmallPrimeProducts products(100);
    CHECK_EQUAL(products.bound(), std::uint64_t{100});
    CHECK_EQUAL(exception_thrown_by([&products] { products.factor(BigInteger()); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(prime_capacitor::maximum_factor_bound, std::uint64_t{16777216});
}

/// Below 2^64 the answer is the whole factorization from factor(), for every
/// bound.
void check_small_numbers() {
    RandomGenerator random(0x5eed0001);
    const SmallPrimeProducts products(1000);
    std::vector<std::uint64_t> inputs = {1, 2, 3, 4, 10403, 1000003, 999983ull * 1000003ull, 18446744073709551557ull,
                                         18446744073709551615ull};
    for (int index = 0; index < 60; ++index) {
        inputs.push_back(random.next_with_bits(static_cast<unsigned>(1 + random.next_below(64))));
    }
    for (const std::uint64_t n : inputs) {
        const std::vector<PrimeFactor> expected = prime_capacitor::factor(n);
        for (const std::uint64_t bound : {std::uint64_t{2}, std::uint64_t{28}, std::uint64_t{1000}}) {
            const BoundedFactorization answer = prime_capacitor::factor_with_bound(BigInteger(n), bound);
            CHECK_EQUAL_AT(n, factors_text(answer.factors), factors_text(expected));
            CHECK_EQUAL_AT(n, answer.cofactor, BigInteger(1));
            CHECK_EQUAL_AT(n, answer.cofactor_kind, CofactorKind::one);
        }
        CHECK_AT(n, same_answer(products.factor(BigInteger(n)), prime_capacitor::factor_with_bound(BigInteger(n), 1000)));
    }
    // 10403 = 101 * 103 has no prime factor up to 28, but it is below 2^64,
    // so it is factored completely.
    const BoundedFactorization small = prime_capacitor::factor_with_bound(BigInteger(10403), 28);
    CHECK_EQUAL(factors_text(small.factors), std::string("101 * 103"));
}

/// Numbers with known answers, written out.
void check_known_numbers() {
    const ReferenceWords m61 = mersenne_number(61);
    const ReferenceWords m67 = mersenne_number(67);
    const ReferenceWords m127 = mersenne_number(127);

    // 2^67 - 1 = 193,707,721 * 761,838,257,287. Both factors are above the
    // largest bound, and the number is a strong probable prime to base 2, as
    // every composite Mersenne number with a prime exponent is.
    for (const std::uint64_t bound : {std::uint64_t{1000}, prime_capacitor::maximum_factor_bound}) {
        const BoundedFactorization answer = prime_capacitor::factor_with_bound(to_big(m67), bound);
        CHECK_EQUAL_AT(bound, factors_text(answer.factors), std::string("no factors"));
        CHECK_EQUAL_AT(bound, answer.cofactor, to_big(m67));
        CHECK_EQUAL_AT(bound, answer.cofactor_kind, CofactorKind::unknown);
    }

    // 2^70 * 3^4 * 761,838,257,287: the cofactor is below 2^64, so it is
    // factored and merged.
    {
        const BuiltNumber built = build_number({{2, 70}, {3, 4}, {761838257287ull, 1}}, {});
        const BoundedFactorization answer = prime_capacitor::factor_with_bound(to_big(built.value), 1000);
        CHECK_EQUAL(factors_text(answer.factors), std::string("2^70 * 3^4 * 761838257287"));
        CHECK_EQUAL(answer.cofactor, BigInteger(1));
        CHECK_EQUAL(answer.cofactor_kind, CofactorKind::one);
    }

    // The example in the documentation of factor_with_bound.
    {
        const BuiltNumber built = build_number({{2, 64}, {3, 1}, {1000003, 1}, {1000033, 1}, {2305843009213693951ull, 1}}, {});
        const BoundedFactorization answer = prime_capacitor::factor_with_bound(to_big(built.value), 1000);
        CHECK_EQUAL(factors_text(answer.factors), std::string("2^64 * 3"));
        CHECK_EQUAL(answer.cofactor,
                    to_big(value_of({{1000003, 1}, {1000033, 1}, {2305843009213693951ull, 1}}, {})));
        CHECK_EQUAL(answer.cofactor_kind, CofactorKind::composite);
    }

    // (2^61 - 1) * (2^31 - 1) with no prime factor up to 28 fails the test
    // to base 2.
    {
        const ReferenceWords product = test_support::multiply_words(m61, reference_from(2147483647));
        const BoundedFactorization answer = prime_capacitor::factor_with_bound(to_big(product), 28);
        CHECK_EQUAL(factors_text(answer.factors), std::string("no factors"));
        CHECK_EQUAL(answer.cofactor, to_big(product));
        CHECK_EQUAL(answer.cofactor_kind, CofactorKind::composite);
    }

    // Smooth numbers times the prime 2^127 - 1, and times two such primes.
    {
        const BuiltNumber built = build_number({{2, 5}, {3, 3}, {65521, 2}, {16777213, 1}}, m127);
        for (const std::uint64_t bound : {std::uint64_t{65521}, prime_capacitor::maximum_factor_bound}) {
            check_against_parts("smooth * (2^127 - 1)", built, bound,
                                prime_capacitor::factor_with_bound(to_big(built.value), bound));
            check_against_parts("smooth * (2^127 - 1)", built, bound, SmallPrimeProducts(bound).factor(to_big(built.value)));
        }
        const ReferenceWords two_primes = test_support::multiply_words(m127, mersenne_number(89));
        const BoundedFactorization answer = prime_capacitor::factor_with_bound(
            to_big(test_support::multiply_words(two_primes, reference_power(7, 9))), 100);
        CHECK_EQUAL(factors_text(answer.factors), std::string("7^9"));
        CHECK_EQUAL(answer.cofactor, to_big(two_primes));
        CHECK_EQUAL(answer.cofactor_kind, CofactorKind::composite);
    }

    // Prime powers, with the prime at, below, and above the bound.
    for (const std::uint64_t prime : {std::uint64_t{2}, std::uint64_t{3}, std::uint64_t{101}, std::uint64_t{16777213}}) {
        for (const unsigned exponent : {1u, 2u, 7u, 40u, 41u, 64u, 300u}) {
            if (exponent > 41 && prime > 101) {
                continue; // Large powers of the large primes take a tenth of a second or more each.
            }
            const BuiltNumber built = build_number({{prime, exponent}}, m127);
            const std::string input = std::to_string(prime) + "^" + std::to_string(exponent) + " * (2^127 - 1)";
            for (const std::uint64_t bound : {prime, prime - 1 < 2 ? std::uint64_t{2} : prime - 1}) {
                check_against_parts(input, built, bound, prime_capacitor::factor_with_bound(to_big(built.value), bound));
            }
            check_against_parts(input, build_number({{prime, exponent}}, {}), prime,
                                prime_capacitor::factor_with_bound(to_big(reference_power(prime, exponent)), prime));
        }
    }

    // The product of the primes up to 400 divides a node of the tree, so the
    // product of the top nodes is 0 modulo its odd part.
    {
        std::vector<PrimeFactor> primes;
        for (std::uint64_t p = 2; p <= 400; ++p) {
            if (test_support::is_prime_by_trial_division(p)) {
                primes.push_back(PrimeFactor{p, 1});
            }
        }
        const BuiltNumber built = build_number(primes, {});
        for (const std::uint64_t bound : {std::uint64_t{400}, std::uint64_t{1000}, std::uint64_t{1000003}}) {
            check_against_parts("product of the primes up to 400", built, bound,
                                SmallPrimeProducts(bound).factor(to_big(built.value)));
        }
    }

    // A power of 2 with a large exponent.
    {
        // 2^131071, the largest power of 2 that a BigInteger of 131,072 bits holds.
        ReferenceWords power(2048, 0);
        power.back() = std::uint64_t{1} << 63;
        const BoundedFactorization answer = prime_capacitor::factor_with_bound(to_big(power), 2);
        CHECK_EQUAL(factors_text(answer.factors), std::string("2^131071"));
        CHECK_EQUAL(answer.cofactor_kind, CofactorKind::one);
    }
}

/// The ternary Fuss-Catalan number binomial(3n, n) / (2n + 1). Every prime
/// factor is at most 3n, so a bound of twice its bit length factors it
/// completely. The expected exponents come from Legendre's formula.
void check_fuss_catalan() {
    const std::uint64_t index = fuss_catalan_index.value();
    // binomial(3n, n) = product over i from 1 to n of (2n + i) / i; each
    // partial product is a binomial coefficient, so each division is exact.
    ReferenceWords value{1};
    bool exact = true;
    for (std::uint64_t i = 1; i <= index; ++i) {
        value = test_support::multiply_words(value, reference_from(2 * index + i));
        exact = exact && reference_divide_small(value, i) == 0;
    }
    exact = exact && reference_divide_small(value, 2 * index + 1) == 0;
    CHECK(exact);

    // Legendre: the exponent of p in m! is the sum of floor(m / p^k).
    const auto factorial_exponent = [](std::uint64_t m, std::uint64_t p) {
        std::uint64_t total = 0;
        for (std::uint64_t power = p; power <= m; power *= p) {
            total += m / power;
        }
        return total;
    };
    std::vector<PrimeFactor> expected;
    const std::vector<bool> is_prime = test_support::sieve_below(3 * index + 1);
    for (std::uint64_t p = 2; p <= 3 * index; ++p) {
        if (!is_prime[static_cast<std::size_t>(p)]) {
            continue;
        }
        std::uint64_t exponent = factorial_exponent(3 * index, p) - factorial_exponent(index, p) -
                                 factorial_exponent(2 * index, p);
        for (std::uint64_t rest = 2 * index + 1; rest % p == 0; rest /= p) {
            --exponent;
        }
        if (exponent != 0) {
            expected.push_back(PrimeFactor{p, static_cast<unsigned>(exponent)});
        }
    }

    const std::uint64_t bound = 2 * test_support::bit_length_of_words(value);
    const BigInteger n = to_big(value);
    const BoundedFactorization answer = prime_capacitor::factor_with_bound(n, bound);
    CHECK_EQUAL(factors_text(answer.factors), factors_text(expected));
    CHECK_EQUAL(answer.cofactor, BigInteger(1));
    CHECK_EQUAL(answer.cofactor_kind, CofactorKind::one);
    CHECK(same_answer(SmallPrimeProducts(bound).factor(n), answer));
}

/// Numbers built from random primes, some up to the bound and some above
/// it, with and without a large prime.
void check_built_numbers() {
    RandomGenerator random(0x5eed0002);
    const ReferenceWords large_primes[] = {{}, mersenne_number(89), mersenne_number(107), mersenne_number(127),
                                           mersenne_number(521)};
    std::vector<SmallPrimeProducts> products;
    for (const std::uint64_t bound : test_bounds) {
        products.emplace_back(bound);
    }
    for (int round = 0; round < built_number_count.value(); ++round) {
        const std::size_t bound_index = static_cast<std::size_t>(random.next_below(std::size(test_bounds)));
        const std::uint64_t bound = test_bounds[bound_index];
        std::vector<PrimeFactor> parts;
        const std::uint64_t part_count = 1 + random.next_below(12);
        for (std::uint64_t part = 0; part < part_count; ++part) {
            // Primes of up to 40 bits, mostly small so that many are within
            // the bound, and sometimes the bound itself or the next prime.
            std::uint64_t prime = 0;
            const std::uint64_t choice = random.next_below(8);
            if (choice == 0) {
                prime = reference_next_prime(bound);
            } else if (choice == 1 && test_support::is_prime_by_reference_test(bound)) {
                prime = bound;
            } else {
                prime = reference_next_prime(random.next_with_bits(static_cast<unsigned>(2 + random.next_below(choice < 6 ? 24 : 39))));
            }
            const bool repeated = std::any_of(parts.begin(), parts.end(),
                                              [prime](const PrimeFactor& factor) { return factor.prime == prime; });
            if (!repeated) {
                parts.push_back(PrimeFactor{prime, static_cast<unsigned>(1 + random.next_below(random.next_below(4) == 0 ? 60 : 4))});
            }
        }
        const ReferenceWords& large = large_primes[random.next_below(std::size(large_primes))];
        const BuiltNumber built = build_number(parts, large);
        if (built.value.size() <= 1) {
            continue; // Below 2^64; check_small_numbers covers it.
        }
        const BigInteger n = to_big(built.value);
        const std::string input = "built number " + std::to_string(round) + " with bound " + std::to_string(bound);
        const BoundedFactorization answer = prime_capacitor::factor_with_bound(n, bound);
        check_against_parts(input, built, bound, answer);
        CHECK_AT(input, same_answer(products[bound_index].factor(n), answer));
    }
}

/// Random numbers, compared with slow trial division by every prime up to
/// the bound.
void check_random_numbers() {
    RandomGenerator random(0x5eed0003);
    const std::uint64_t bounds[] = {2, 97, 1000, 4096};
    const std::vector<bool> is_prime = test_support::sieve_below(4097);
    for (int round = 0; round < random_number_count.value(); ++round) {
        const std::uint64_t bound = bounds[random.next_below(std::size(bounds))];
        ReferenceWords value(static_cast<std::size_t>(2 + random.next_below(largest_random_words.value() - 1)));
        for (std::uint64_t& word : value) {
            word = random.next();
        }
        value.back() |= std::uint64_t{1} << 63;
        // Multiply in a few small primes so that most numbers have several.
        for (int extra = 0; extra < 3; ++extra) {
            value = test_support::multiply_words(value, reference_from(1 + random.next_below(5000)));
        }

        ReferenceWords cofactor = value;
        std::vector<PrimeFactor> expected;
        for (std::uint64_t p = 2; p <= bound; ++p) {
            if (!is_prime[static_cast<std::size_t>(p)]) {
                continue;
            }
            unsigned exponent = 0;
            for (;;) {
                ReferenceWords quotient = cofactor;
                if (reference_divide_small(quotient, p) != 0) {
                    break;
                }
                cofactor = std::move(quotient);
                ++exponent;
            }
            if (exponent != 0) {
                expected.push_back(PrimeFactor{p, exponent});
            }
        }
        const std::string input = "random number " + std::to_string(round) + " with bound " + std::to_string(bound);
        const BoundedFactorization answer = prime_capacitor::factor_with_bound(to_big(value), bound);
        if (cofactor.size() <= 1) {
            // The rest is below 2^64; factor() finishes it.
            for (const PrimeFactor& factor : prime_capacitor::factor(cofactor.empty() ? 1 : cofactor[0])) {
                expected.push_back(factor);
            }
            cofactor = ReferenceWords{1};
            CHECK_EQUAL_AT(input, answer.cofactor_kind, CofactorKind::one);
        } else {
            CHECK_AT(input, answer.cofactor_kind == CofactorKind::composite ||
                                answer.cofactor_kind == CofactorKind::unknown);
        }
        CHECK_EQUAL_AT(input, factors_text(answer.factors), factors_text(expected));
        CHECK_EQUAL_AT(input, answer.cofactor, to_big(cofactor));
        CHECK_AT(input, same_answer(SmallPrimeProducts(bound).factor(to_big(value)), answer));
    }
}

/// A cofactor of up to maximum_tested_cofactor_bits bits gets the strong
/// probable-prime test to base 2; a longer one is returned untested as
/// unknown. Each 2^e - 1 below is composite, because e is not prime, and
/// fails that test, so the kind shows whether the test ran. 2^65536 - 1
/// would take tens of seconds to test, so a slow run here also points to a
/// test that should have been skipped.
void check_untested_cofactors() {
    CHECK_EQUAL(prime_capacitor::maximum_tested_cofactor_bits, std::size_t{8192});
    struct Case {
        unsigned exponent;
        CofactorKind kind;
    };
    for (const Case& test : {Case{4096, CofactorKind::composite}, Case{8192, CofactorKind::composite},
                             Case{8193, CofactorKind::unknown}, Case{65536, CofactorKind::unknown}}) {
        const BigInteger n = to_big(mersenne_number(test.exponent));
        // The bound 2 removes no prime from an odd n, so the cofactor is n.
        for (const BoundedFactorization& answer :
             {prime_capacitor::factor_with_bound(n, 2), SmallPrimeProducts(2).factor(n)}) {
            CHECK_EQUAL_AT(test.exponent, factors_text(answer.factors), std::string("no factors"));
            CHECK_EQUAL_AT(test.exponent, answer.cofactor, n);
            CHECK_EQUAL_AT(test.exponent, answer.cofactor_kind, test.kind);
        }
    }
}

/// The largest bound holds every prime up to 2^24, including 16,777,213,
/// the largest.
void check_largest_bound() {
    const SmallPrimeProducts products(prime_capacitor::maximum_factor_bound);
    std::uint64_t largest_prime = prime_capacitor::maximum_factor_bound;
    while (!test_support::is_prime_by_reference_test(largest_prime)) {
        --largest_prime;
    }
    CHECK_EQUAL(largest_prime, std::uint64_t{16777213});
    const std::uint64_t next_prime = reference_next_prime(prime_capacitor::maximum_factor_bound);
    const ReferenceWords m127 = mersenne_number(127);
    const BuiltNumber built = build_number({{largest_prime, 3}, {next_prime, 1}}, m127);
    check_against_parts("primes near 2^24", built, prime_capacitor::maximum_factor_bound,
                        products.factor(to_big(built.value)));

    // Copies share the tree, and an object that was moved from still works.
    SmallPrimeProducts copy = products;
    SmallPrimeProducts moved = std::move(copy);
    CHECK_EQUAL(copy.bound(), prime_capacitor::maximum_factor_bound);
    CHECK(same_answer(copy.factor(to_big(built.value)), moved.factor(to_big(built.value))));
}

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
/// One SmallPrimeProducts used by several threads at once gives each the
/// same answers as one thread.
void check_threads() {
    const SmallPrimeProducts products(1000003);
    std::vector<BigInteger> inputs;
    std::vector<BoundedFactorization> expected;
    for (unsigned index = 0; index < 16; ++index) {
        const BuiltNumber built =
            build_number({{3, index + 1}, {999983, 2}, {1000003, 1}, {1000033, index % 3 + 1}}, mersenne_number(89));
        inputs.push_back(to_big(built.value));
        expected.push_back(products.factor(inputs.back()));
    }
    std::vector<int> matches(4, 0);
    std::vector<std::thread> threads;
    for (std::size_t thread = 0; thread < matches.size(); ++thread) {
        threads.emplace_back([&, thread] {
            for (std::size_t index = 0; index < inputs.size(); ++index) {
                matches[thread] += same_answer(products.factor(inputs[index]), expected[index]) ? 1 : 0;
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    for (const int count : matches) {
        CHECK_EQUAL(count, static_cast<int>(inputs.size()));
    }
}
#endif

// ### Checks Of Internal Functions ###

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
namespace detail = prime_capacitor::detail;
using detail::Word;
using detail::Words;

/// Exact division by one word, and the test of divisibility in it.
void check_exact_division() {
    RandomGenerator random(0x5eed0004);
    for (int round = 0; round < 300; ++round) {
        const Word divisor = random.next() | 1u;
        const Word inverse = prime_capacitor::detail::inverse_modulo_2_to_64(divisor);
        ReferenceWords quotient(static_cast<std::size_t>(1 + random.next_below(20)));
        for (std::uint64_t& word : quotient) {
            word = random.next();
        }
        test_support::remove_top_zero_words(quotient);
        const ReferenceWords product = test_support::multiply_words(quotient, reference_from(divisor));
        Words result(product.size());
        CHECK_AT(divisor, detail::divide_exactly_by_odd_word(product.data(), product.size(), divisor, inverse,
                                                             result.data()));
        test_support::remove_top_zero_words(result);
        CHECK_AT(divisor, result == quotient);
        // Adding a value from 1 to divisor - 1 leaves a remainder.
        const ReferenceWords shifted =
            test_support::add_words(product, reference_from(1 + random.next_below(divisor - 1)));
        CHECK_AT(divisor, !detail::divide_exactly_by_odd_word(shifted.data(), shifted.size(), divisor, inverse, nullptr));
    }
}

/// remove_prime finds every exponent, including those that need every power
/// of p in its table.
void check_remove_prime() {
    const ReferenceWords rest = mersenne_number(127);
    for (const std::uint64_t prime : {std::uint64_t{2}, std::uint64_t{3}, std::uint64_t{65537}, std::uint64_t{16777213},
                                      std::uint64_t{4294967291u}}) {
        for (unsigned exponent = 0; exponent <= 130; exponent += (exponent < 70 ? 1 : 13)) {
            Words n = test_support::multiply_words(reference_power(prime, exponent), rest);
            CHECK_EQUAL_AT(prime, detail::remove_prime(n, prime), exponent);
            CHECK_AT(prime, n == rest);
        }
    }
}

/// The reduction gives a value with the same remainder class as the input,
/// up to a power of 2^64.
void check_reduction() {
    RandomGenerator random(0x5eed0005);
    for (int round = 0; round < 200; ++round) {
        Words modulus(static_cast<std::size_t>(1 + random.next_below(6)));
        for (Word& word : modulus) {
            word = random.next();
        }
        modulus[0] |= 1u;
        modulus.back() |= 1u << 20;
        Words value(static_cast<std::size_t>(random.next_below(30)));
        for (Word& word : value) {
            word = random.next();
        }
        const Words reduced = detail::reduce_by_odd_modulus(value.data(), value.size(), modulus);
        const std::size_t removed = value.size() > modulus.size() ? value.size() - modulus.size() : 0;
        // reduced * 2^(64 * removed) and value are the same modulo the modulus.
        const Words lifted = detail::shift_left(reduced, 64 * removed);
        CHECK_AT(round, detail::divide(lifted, modulus).remainder == detail::divide(value, modulus).remainder);
        CHECK_AT(round, reduced.size() <= modulus.size() + 1);
    }
}

/// The tree and trial division agree with each other for trees of several
/// shapes, including many top nodes and odd node counts.
void check_tree_against_trial_division() {
    RandomGenerator random(0x5eed0006);
    for (const std::uint64_t bound : {std::uint64_t{2}, std::uint64_t{3}, std::uint64_t{50}, std::uint64_t{1000},
                                      std::uint64_t{30011}}) {
        const std::vector<detail::PrimeProductTree> trees = {
            detail::PrimeProductTree(bound, 1), detail::PrimeProductTree(bound, 3), detail::PrimeProductTree(bound)};
        for (int round = 0; round < 25; ++round) {
            Words n(static_cast<std::size_t>(2 + random.next_below(8)));
            for (Word& word : n) {
                word = random.next();
            }
            n.back() |= Word{1} << 63;
            for (int extra = 0; extra < 6; ++extra) {
                n = test_support::multiply_words(n, reference_from(1 + random.next_below(bound * 3)));
            }
            Words trial_rest = n;
            std::vector<PrimeFactor> trial = detail::remove_small_primes_by_trial_division(trial_rest, bound);
            const BoundedFactorization expected =
                detail::finish_bounded_factorization(n, std::move(trial), std::move(trial_rest), bound);
            for (const detail::PrimeProductTree& tree : trees) {
                Words tree_rest = n;
                std::vector<PrimeFactor> found = tree.remove_small_primes(tree_rest);
                const BoundedFactorization actual =
                    detail::finish_bounded_factorization(n, std::move(found), std::move(tree_rest), bound);
                CHECK_AT(bound, same_answer(actual, expected));
            }
        }
        // Below 2^64 the tree still finds just the primes up to the bound.
        for (int round = 0; round < 25; ++round) {
            const std::uint64_t value = random.next_with_bits(static_cast<unsigned>(1 + random.next_below(64)));
            Words rest = reference_from(value);
            const std::vector<PrimeFactor> found = trees[0].remove_small_primes(rest);
            std::vector<PrimeFactor> expected;
            std::uint64_t expected_rest = value;
            for (const PrimeFactor& factor : prime_capacitor::factor(value)) {
                if (factor.prime <= bound) {
                    expected.push_back(factor);
                    for (unsigned step = 0; step < factor.exponent; ++step) {
                        expected_rest /= factor.prime;
                    }
                }
            }
            CHECK_EQUAL_AT(value, factors_text(found), factors_text(expected));
            CHECK_AT(value, rest == reference_from(expected_rest));
        }
    }
}

/// The tree holds every prime up to the bound, compared with a sieve, and
/// its levels multiply to the same product at every level.
void check_tree_shape() {
    const std::vector<bool> is_prime = test_support::sieve_below(prime_capacitor::maximum_factor_bound + 1);
    const std::size_t prime_count = static_cast<std::size_t>(std::count(is_prime.begin(), is_prime.end(), true));
    CHECK_EQUAL(prime_count, std::size_t{1077871});
    const detail::PrimeProductTree largest(prime_capacitor::maximum_factor_bound);
    CHECK_EQUAL(largest.prime_count(), prime_count);
    CHECK_EQUAL(largest.bound(), prime_capacitor::maximum_factor_bound);

    for (const std::uint64_t bound : {std::uint64_t{2}, std::uint64_t{3}, std::uint64_t{100}, std::uint64_t{5000}}) {
        const detail::PrimeProductTree tree(bound, 1u << 30);
        Words product{1};
        for (std::uint64_t p = 2; p <= bound; ++p) {
            if (is_prime[static_cast<std::size_t>(p)]) {
                product = test_support::multiply_words(product, reference_from(p));
            }
        }
        // With no size limit the tree goes up to a single root.
        CHECK_EQUAL_AT(bound, tree.node_count(tree.level_count() - 1), std::size_t{1});
        CHECK_AT(bound, tree.node(tree.level_count() - 1, 0) == product);
        for (std::size_t level = 0; level < tree.level_count(); ++level) {
            Words level_product{1};
            for (std::size_t index = 0; index < tree.node_count(level); ++index) {
                level_product = test_support::multiply_words(level_product, tree.node(level, index));
            }
            CHECK_AT(bound, level_product == product);
        }
    }
}

/// Requires that divisor is a proper divisor of n: above 1, below n, and
/// leaving no remainder.
void check_divides(const std::string& name, const ReferenceWords& n, const ReferenceWords& divisor) {
    CHECK_AT(name, detail::compare(divisor, reference_from(1)) > 0);
    CHECK_AT(name, detail::compare(divisor, n) < 0);
    CHECK_AT(name, detail::divide(n, divisor).remainder.empty());
}

/// The strong probable-prime test to base 2 that classifies cofactors, on
/// numbers whose answers are known: the primes 3 and 2^127 - 1 pass, and so
/// do the composite numbers 2,047 = 23 * 89, 2^67 - 1, and 2^128 + 1, which
/// are strong pseudoprimes to base 2. 9, (2^61 - 1) * (2^31 - 1), and
/// 2^8192 - 1 fail.
///
/// Each number is also tested with a divisor sink. The answer must be the
/// same, and the sink must hold the divisor that the test's own sequence of
/// squares exposes, or nothing when that sequence never reaches 1 from a
/// square root of 1 other than 1 and -1. The divisors below were computed
/// from the definition of the test.
///
/// (2^122 - 1) / 3 and 1,296,198,694,153,288,947,529, which is
/// 6,000,307 * 12,000,613 * 18,000,919, expose a divisor inside the loop of
/// squarings, and so does 341 = 11 * 31 on a one-word number. 645 and 1,387
/// expose one only on the squaring that follows the loop, which is the step
/// that reaches 2^(n - 1). The divisor of 1,296,198,694,153,288,947,529 is
/// composite, so a caller must not assume a prime divisor.
void check_strong_test_to_base_2() {
    const ReferenceWords two_to_128_plus_1{1, 0, 1};
    // (2^122 - 1) / 3 = 768,614,336,404,564,651 * 2,305,843,009,213,693,951.
    ReferenceWords mersenne_122_third = mersenne_number(122);
    CHECK_EQUAL(reference_divide_small(mersenne_122_third, 3), std::uint64_t{0});
    const ReferenceWords carmichael_71_bit = test_support::multiply_words(
        test_support::multiply_words(reference_from(6000307), reference_from(12000613)),
        reference_from(18000919));
    struct Case {
        std::string name;
        ReferenceWords n;
        bool passes;
        /// The divisor the test exposes, or empty when it exposes none.
        ReferenceWords divisor;
    };
    const Case cases[] = {
        {"3", reference_from(3), true, {}},
        {"2047", reference_from(2047), true, {}},
        {"9", reference_from(9), false, {}},
        {"2^67 - 1", mersenne_number(67), true, {}},
        {"2^127 - 1", mersenne_number(127), true, {}},
        {"2^128 + 1", two_to_128_plus_1, true, {}},
        {"(2^61 - 1) * (2^31 - 1)", test_support::multiply_words(mersenne_number(61), reference_from(2147483647)),
         false, {}},
        {"2^8192 - 1", mersenne_number(8192), false, {}},
        {"(2^122 - 1) / 3", mersenne_122_third, false, reference_from(2305843009213693951ULL)},
        {"6000307 * 12000613 * 18000919", carmichael_71_bit, false, reference_from(108011040282133ULL)},
        {"341", reference_from(341), false, reference_from(31)},
        {"645", reference_from(645), false, reference_from(129)},
        {"1387", reference_from(1387), false, reference_from(73)},
    };
    for (const Case& test : cases) {
        CHECK_EQUAL_AT(test.name, detail::passes_strong_test_to_base_2(test.n), test.passes);
        // A sink that already holds something must not be mistaken for a
        // divisor of this number.
        ReferenceWords sink = reference_from(12345);
        CHECK_EQUAL_AT(test.name, detail::passes_strong_test_to_base_2(test.n, &sink), test.passes);
        CHECK_AT(test.name, sink == test.divisor);
        if (!sink.empty()) {
            check_divides(test.name, test.n, sink);
        }
    }
}

/// Random odd numbers with no factor below 2^20, through the strong test to
/// base 2 with a divisor sink. The answer must be the one the test gives
/// without a sink, and the sink must be empty or hold a checked proper
/// divisor. Numbers of this size almost never expose one, which is the
/// honest expectation: the invariant is what is being checked here, not a
/// rate.
void check_screen_divisor_sweep() {
    RandomGenerator random(0x5eed0107);
    const int rounds = test_support::TierValue<int>{64, 4000}.value();
    for (int round = 0; round < rounds; ++round) {
        ReferenceWords value(static_cast<std::size_t>(2 + random.next_below(3)));
        for (std::uint64_t& word : value) {
            word = random.next();
        }
        value.back() |= std::uint64_t{1} << 63;
        value[0] |= 1u;
        const BigInteger n = to_big(value);
        if (prime_capacitor::factor_with_bound(n, 1u << 20).cofactor != n) {
            continue; // It has a factor below 2^20, which is not this sweep.
        }
        const std::string input = "random number " + std::to_string(round);
        ReferenceWords sink;
        const bool with_sink = detail::passes_strong_test_to_base_2(value, &sink);
        CHECK_EQUAL_AT(input, with_sink, detail::passes_strong_test_to_base_2(value));
        if (with_sink) {
            CHECK_AT(input, sink.empty());
            continue;
        }
        if (!sink.empty()) {
            check_divides(input, value, sink);
        }
    }
}

/// What the first screen of the cofactor reports, which the factoring driver
/// reuses instead of running the same test on the same number again.
void check_cofactor_screen() {
    // A constant this small needs no capture, which Clang points out.
    constexpr std::uint64_t bound = 1u << 20;
    const auto screen_of = [](const BigInteger& n) {
        detail::CofactorScreen screen;
        const BoundedFactorization bounded = detail::factor_with_bound_screened(n, bound, &screen);
        CHECK_EQUAL_AT(n.to_decimal(), bounded.cofactor.to_decimal(),
                       prime_capacitor::factor_with_bound(n, bound).cofactor.to_decimal());
        return screen;
    };

    // A number whose cofactor is 1, and one whose cofactor is small enough
    // to be prime by the bound alone. Neither is tested, so neither reports.
    const detail::CofactorScreen smooth = screen_of(BigInteger(360));
    CHECK(!smooth.base_2_ran);
    const detail::CofactorScreen small = screen_of(BigInteger(1000003));
    CHECK(!small.base_2_ran);

    // A prime cofactor within the screening limit is tested and passes.
    const BigInteger prime = BigInteger::power_of_two(521) - BigInteger(1);
    const detail::CofactorScreen passed = screen_of(prime);
    CHECK(passed.base_2_ran);
    CHECK(passed.base_2_passed);
    CHECK(passed.base_2_divisor.empty());

    // A composite cofactor within the limit is tested and fails. The two
    // factors are Mersenne primes, so neither is below the bound.
    const BigInteger composite = prime * (BigInteger::power_of_two(607) - BigInteger(1));
    const detail::CofactorScreen failed = screen_of(composite);
    CHECK(failed.base_2_ran);
    CHECK(!failed.base_2_passed);

    // A composite that passes the test to base 2 reports that it passed,
    // which is a different state from never having been tested. Every
    // composite 2^p - 1 with an odd prime p passes it.
    const detail::CofactorScreen fooled = screen_of(BigInteger::power_of_two(1061) - BigInteger(1));
    CHECK(fooled.base_2_ran);
    CHECK(fooled.base_2_passed);

    // Above the screening limit nothing is tested, so nothing is reported
    // and the cofactor's status stays unknown for that reason rather than
    // for a failed test.
    const BigInteger beyond = BigInteger::power_of_two(9689) - BigInteger(1);
    detail::CofactorScreen above;
    const BoundedFactorization bounded = detail::factor_with_bound_screened(beyond, bound, &above);
    CHECK(!above.base_2_ran);
    CHECK_EQUAL(bounded.cofactor_kind == CofactorKind::unknown, true);

    // Every divisor the screen reports really divides the cofactor. The
    // sweep above shows how rarely one appears, so this walks the same
    // numbers through the screened path and checks whatever it finds.
    RandomGenerator random(0x5eed0108);
    unsigned long long reported = 0;
    for (int round = 0; round < 64; ++round) {
        ReferenceWords value(3);
        for (std::uint64_t& word : value) {
            word = random.next();
        }
        value.back() |= std::uint64_t{1} << 63;
        value[0] |= 1u;
        const BigInteger n = to_big(value);
        const detail::CofactorScreen screen = screen_of(n);
        if (screen.base_2_divisor.empty()) {
            continue;
        }
        ++reported;
        CHECK_AT(round, !screen.base_2_passed);
        const BigInteger divisor = BigInteger::from_words(screen.base_2_divisor);
        CHECK_AT(round, divisor > BigInteger(1) && divisor < n && (n % divisor).is_zero());
    }
    static_cast<void>(reported);
}

/// factor_with_bound uses trial division for n of fewer than 96 words, which
/// is n of at most 6,080 bits, as its documentation says, for every bound.
void check_trial_division_threshold() {
    for (const std::uint64_t bound : test_bounds) {
        CHECK_AT(bound, detail::trial_division_is_faster(bound, 95));
        CHECK_AT(bound, !detail::trial_division_is_faster(bound, 96));
    }
}

/// A defect check: factors that do not multiply back to n are reported.
void check_defect_detection() {
    const Words n = test_support::multiply_words(mersenne_number(127), reference_from(9));
    std::string thrown = "no exception";
    try {
        detail::finish_bounded_factorization(n, {{3, 1}}, mersenne_number(127), 100);
    } catch (const prime_capacitor::InternalError&) {
        thrown = "InternalError";
    }
    CHECK_EQUAL(thrown, std::string("InternalError"));
}
#endif

} // namespace

int main(int argc, char** argv) {
    return test_support::run("test-big-factor", argc, argv, [] {
        check_arguments();
        check_small_numbers();
        check_known_numbers();
        check_fuss_catalan();
        check_built_numbers();
        check_random_numbers();
        check_untested_cofactors();
        check_largest_bound();
#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
        check_threads();
#endif
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
        check_exact_division();
        check_remove_prime();
        check_reduction();
        check_tree_against_trial_division();
        check_tree_shape();
        check_strong_test_to_base_2();
        check_screen_divisor_sweep();
        check_cofactor_screen();
        check_trial_division_threshold();
        check_defect_detection();
#endif
    });
}
