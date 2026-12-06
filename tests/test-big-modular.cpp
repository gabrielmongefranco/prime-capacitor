/*
This file is part of Prime Capacitor
test-big-modular.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-06
Summary: Tests of the number theory helpers for large numbers: Bach's bound,
         perfect powers, square roots modulo a prime, primes as sums of two
         squares, and Miller's method with a multiple of lambda(n). Small
         inputs are compared with brute force and with the 64-bit functions
         of the library; large inputs are built from known primes and checked
         with products written for the tests.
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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"

#include "big-modular.hpp"
#include "big-number-arithmetic.hpp"
#include "primality-tests.hpp"
#include "test-support.hpp"

namespace {

namespace detail = prime_capacitor::detail;
using detail::Word;
using detail::Words;
using prime_capacitor::BigInteger;
using test_support::RandomGenerator;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// Every prime below this limit is checked with every a by brute force.
constexpr TierValue<Word> brute_force_prime_limit{400, 2000};

/// Every prime that leaves a remainder of 1 modulo 4 below this limit is
/// written as a sum of two squares and compared with the 64-bit function.
constexpr TierValue<Word> small_two_squares_limit{20000, 300000};

/// Every number below this limit is checked for perfect powers by brute force.
constexpr TierValue<Word> perfect_power_brute_force_limit{1u << 14, 1u << 20};

/// The number of random 64-bit primes for the comparisons with the 64-bit
/// functions.
constexpr TierValue<int> random_64_bit_prime_count{40, 400};

/// The sizes in bits of the random large primes for square roots and two
/// squares.
const TierValue<std::vector<std::size_t>> large_prime_bits{{65, 96, 128, 160, 192},
                                                            {65, 96, 128, 192, 256, 384, 521, 768}};

/// The sizes in bits of the primes in the public moduli given to Miller's
/// method. Every prime part needs every prime base up to Bach's bound
/// B = 0.96 * bits^2, a little more than B / ln(B) bases, so larger primes
/// cost much more.
const TierValue<std::vector<std::size_t>> two_prime_bits{{66, 80, 128}, {66, 80, 128, 192, 256}};

// ### Checks and Text ###

/// The value in decimal for a failure message. Long values show their first
/// and last digits only.
std::string decimal_text(const Words& words) {
    Words normalized = words;
    test_support::remove_top_zero_words(normalized);
    std::string text = test_support::reference_decimal_from_words(normalized);
    if (text.size() > 90) {
        text = text.substr(0, 40) + "..." + text.substr(text.size() - 40) + " (" + std::to_string(text.size()) +
               " digits)";
    }
    return text;
}

/// Fails when actual differs from expected, and prints both numbers. The
/// text is built only for a failure.
void check_words(const Words& actual, const Words& expected, const char* expression, const std::string& input,
                 const char* file, int line) {
    ++test_support::counters().checks;
    if (detail::compare(actual, expected) != 0) {
        test_support::report_failure(file, line, input,
                                     std::string(expression) + " gave " + decimal_text(actual) +
                                         ", but the expected value is " + decimal_text(expected) + ".");
    }
}

#define CHECK_WORDS(input, actual, expected) check_words((actual), (expected), #actual, (input), __FILE__, __LINE__)

/// The name of the exception that operation throws, or "no exception". Each
/// message must be a sentence.
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::invalid_argument";
    } catch (const prime_capacitor::InternalError&) {
        return "InternalError";
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

// ### Numbers for the Tests ###

/// A number with exactly this many bits.
Words random_number_with_bits(RandomGenerator& random, std::size_t bits) {
    Words words((bits + 63) / 64);
    for (Word& word : words) {
        word = random.next();
    }
    const std::size_t top_bits = bits - 64 * (words.size() - 1);
    if (top_bits < 64) {
        words.back() &= (Word{1} << top_bits) - 1;
    }
    words.back() |= Word{1} << (top_bits - 1);
    return words;
}

/// A number below limit, which must not be zero.
Words random_number_below(RandomGenerator& random, const Words& limit) {
    Words words(limit.size());
    for (Word& word : words) {
        word = random.next();
    }
    return detail::divide(words, limit).remainder;
}

bool is_prime_number(const Words& n) {
    Words normalized = n;
    test_support::remove_top_zero_words(normalized);
    if (normalized.size() <= 1) {
        return prime_capacitor::is_prime(normalized.empty() ? Word{0} : normalized[0]);
    }
    return prime_capacitor::is_prime(BigInteger::from_words(normalized));
}

/// A random prime with exactly this many bits. A remainder_modulo_4 of 1 or
/// 3 asks for a prime with that remainder modulo 4; 0 accepts any prime.
Words random_prime(RandomGenerator& random, std::size_t bits, Word remainder_modulo_4) {
    for (;;) {
        BigInteger prime = prime_capacitor::next_prime(BigInteger::from_words(random_number_with_bits(random, bits)));
        while (remainder_modulo_4 != 0 && (prime.words()[0] & 3u) != remainder_modulo_4) {
            prime = prime_capacitor::next_prime(prime);
        }
        if (prime.bit_length() == bits) {
            return prime.words();
        }
    }
}

/// The smallest Proth prime k * 2^exponent + 1 with odd k of at least
/// first_k.
Words proth_prime(Word first_k, std::size_t exponent) {
    for (Word k = first_k | 1u;; k += 2) {
        const Words candidate = detail::add(detail::shift_left(Words{k}, exponent), Words{1});
        if (is_prime_number(candidate)) {
            return candidate;
        }
    }
}

Words least_common_multiple(const Words& a, const Words& b) {
    return detail::multiply(detail::divide(a, detail::gcd(a, b)).quotient, b);
}

Words minus_one(const Words& a) {
    return detail::subtract(a, Words{1});
}

/// The factors of a Carmichael number (6k + 1)(12k + 1)(18k + 1) of
/// J. Chernick, with the smallest odd k of at least first_k for which all
/// three factors are prime. Each factor minus 1 divides 36k, which divides
/// the number minus 1.
std::vector<Words> chernick_factors(Word first_k) {
    for (Word k = first_k | 1u;; k += 2) {
        std::vector<Words> factors;
        for (const Word multiplier : {Word{6}, Word{12}, Word{18}}) {
            const Words factor = detail::add(detail::multiply(Words{k}, Words{multiplier}), Words{1});
            if (!is_prime_number(factor)) {
                break;
            }
            factors.push_back(factor);
        }
        if (factors.size() == 3) {
            return factors;
        }
    }
}

/// x * y, by the products written for the tests.
Words reference_product(const Words& x, const Words& y) {
    Words product = test_support::multiply_words(x, y);
    test_support::remove_top_zero_words(product);
    return product;
}

/// True when x^2 = a (mod p), checked as x^2 = a + q * p with a below p, with
/// the quotient q from the library and the products written for the tests.
bool is_square_root(const Words& x, const Words& a, const Words& p) {
    const Words reduced = detail::divide(a, p).remainder;
    const Words square = reference_product(x, x);
    const Words quotient = detail::divide(square, p).quotient;
    Words expected = test_support::add_words(reference_product(quotient, p), reduced);
    test_support::remove_top_zero_words(expected);
    return detail::compare(reduced, p) < 0 && detail::compare(square, expected) == 0;
}

// ### Bach's Bound ###

void check_bach_bound() {
    // The bound must agree with the one that the bounded-base test uses,
    // over the range where that one is exact.
    for (std::uint64_t bits = 0; bits <= (std::uint64_t{1} << 17); bits += (bits < 5000 ? 1 : 997)) {
        CHECK_EQUAL_AT(bits, detail::bach_bound_for_bit_length(bits), detail::bach_base_limit_for_bit_length(bits));
    }

    // Above that range, compare with 2 * (bits * ln 2)^2 in floating point,
    // which is precise to far less than 1 at these sizes. The bound may be
    // larger by the rounding of the factor, less than 2 * 10^-10 * bits^2.
    const long double factor = 2.0L * std::log(2.0L) * std::log(2.0L);
    std::uint64_t previous = 0;
    for (std::uint64_t bits = 1; bits <= (std::uint64_t{1} << 22); bits += 4099) {
        const long double square = static_cast<long double>(bits) * static_cast<long double>(bits);
        const long double exact = factor * square;
        const std::uint64_t bound = detail::bach_bound_for_bit_length(bits);
        CHECK_AT(bits, static_cast<long double>(bound) >= std::floor(exact) - 0.5L);
        CHECK_AT(bits, static_cast<long double>(bound) <= exact + 2e-10L * square + 1.0L);
        CHECK_AT(bits, bound >= previous);
        previous = bound;
    }

    // The largest exact bit count does not overflow, and larger counts give
    // the largest value.
    const std::uint64_t largest_exact = (std::uint64_t{1} << 32) - 1;
    const std::uint64_t at_largest = detail::bach_bound_for_bit_length(largest_exact);
    const long double expected_at_largest =
        factor * static_cast<long double>(largest_exact) * static_cast<long double>(largest_exact);
    CHECK(std::fabs(static_cast<long double>(at_largest) / expected_at_largest - 1.0L) < 1e-8L);
    CHECK(at_largest > detail::bach_bound_for_bit_length(largest_exact - 1));
    CHECK_EQUAL(detail::bach_bound_for_bit_length(largest_exact + 1), std::numeric_limits<std::uint64_t>::max());

    // The header of split_with_lambda_multiple gives the number of prime
    // bases up to the bound, which is the work for a part that stays large.
    const std::pair<std::uint64_t, std::ptrdiff_t> base_counts[] = {{128, 1836}, {1024, 79060}};
    for (const auto& [bits, expected_count] : base_counts) {
        const std::vector<bool> is_prime = test_support::sieve_below(detail::bach_bound_for_bit_length(bits) + 1);
        CHECK_EQUAL_AT(bits, std::count(is_prime.begin(), is_prime.end(), true), expected_count);
    }
}

// ### Perfect Powers ###

void check_one_perfect_power(const Words& n, const Words& expected_root, unsigned expected_exponent,
                             const std::string& label) {
    const detail::PerfectPower power = detail::perfect_power(n);
    CHECK_WORDS(label, power.root, expected_root);
    CHECK_EQUAL_AT(label, power.exponent, expected_exponent);
}

/// The product of the primes from first to last.
Words product_of_primes(Word first, Word last) {
    const std::vector<bool> is_prime = test_support::sieve_below(last + 1);
    Words product{1};
    for (Word p = first; p <= last; ++p) {
        if (is_prime[static_cast<std::size_t>(p)]) {
            product = reference_product(product, Words{p});
        }
    }
    return product;
}

/// The number of primes k below the bit length of n for which
/// may_be_kth_power gives true.
std::size_t exponents_passing_filter(const Words& n) {
    const std::size_t bits = detail::bit_length_of_words(n.data(), n.size());
    const std::vector<bool> is_prime = test_support::sieve_below(bits);
    std::size_t passing = 0;
    for (std::size_t k = 2; k < bits; ++k) {
        if (is_prime[k] && detail::may_be_kth_power(n, static_cast<unsigned>(k))) {
            ++passing;
        }
    }
    return passing;
}

void check_kth_power_filter() {
    // Every k-th power passes, including those with a factor q among the
    // primes that the filter checks, which leave a remainder of 0.
    const unsigned small_exponents[] = {2, 3, 4, 5, 6, 7, 11, 13, 17, 31, 37, 61};
    for (const unsigned k : small_exponents) {
        for (Word root = 2; root < 3000; ++root) {
            Words power{1};
            for (unsigned step = 0; step < k; ++step) {
                power = reference_product(power, Words{root});
            }
            CHECK_AT(std::to_string(root) + "^" + std::to_string(k), detail::may_be_kth_power(power, k));
        }
    }
    CHECK(detail::may_be_kth_power(Words{7}, 1));
    CHECK(detail::may_be_kth_power(Words{7}, 0));

    // Numbers built from all the small primes leave 0, 1 or -1 modulo each
    // of them, which passes for every k. The filter must still rule out
    // nearly every k, so that perfect_power seldom takes a k-th root.
    Words factorial{1};
    for (Word factor = 2; factor <= 3000; ++factor) {
        factorial = reference_product(factorial, Words{factor});
    }
    const Words primorial = product_of_primes(2, 20000);
    const std::pair<Words, std::string> structured[] = {
        {primorial, "the product of the primes up to 20000"},
        {detail::add(primorial, Words{1}), "the product of the primes up to 20000, plus 1"},
        {minus_one(primorial), "the product of the primes up to 20000, minus 1"},
        {factorial, "3000!"},
        {detail::add(factorial, Words{1}), "3000! plus 1"},
        {minus_one(factorial), "3000! minus 1"},
    };
    for (const auto& [n, label] : structured) {
        CHECK_AT(label, exponents_passing_filter(n) <= 1);
        check_one_perfect_power(n, n, 1, label);
    }

    // Every prime from 20000 to 40000 divides this number exactly once, and
    // it has 28,803 bits, so each prime q that the filter checks
    // for k = 2 and 3 divides it. Only the test for q^2 can rule it out.
    const Words squarefree = product_of_primes(20000, 40000);
    CHECK(!detail::may_be_kth_power(squarefree, 2));
    CHECK(!detail::may_be_kth_power(squarefree, 3));
    CHECK_EQUAL(exponents_passing_filter(squarefree), std::size_t{0});
    check_one_perfect_power(squarefree, squarefree, 1, "the product of the primes from 20000 to 40000");
    check_one_perfect_power(reference_product(squarefree, squarefree), squarefree, 2,
                            "the square of the product of the primes from 20000 to 40000");
    check_one_perfect_power(reference_product(primorial, reference_product(primorial, primorial)), primorial, 3,
                            "the cube of the product of the primes up to 20000");
}

void check_perfect_powers() {
    // Brute force: the first root found for each power, going up from 2, is
    // the smallest root and so gives the largest exponent.
    const Word limit = perfect_power_brute_force_limit.value();
    std::vector<Word> smallest_root(static_cast<std::size_t>(limit), 0);
    std::vector<unsigned> largest_exponent(static_cast<std::size_t>(limit), 1);
    for (Word root = 2; root * root < limit; ++root) {
        Word power = root * root;
        for (unsigned exponent = 2; power < limit; ++exponent, power *= root) {
            if (smallest_root[static_cast<std::size_t>(power)] == 0) {
                smallest_root[static_cast<std::size_t>(power)] = root;
                largest_exponent[static_cast<std::size_t>(power)] = exponent;
            }
            if (power > limit / root) {
                break;
            }
        }
    }
    for (Word n = 0; n < limit; ++n) {
        const Word root = smallest_root[static_cast<std::size_t>(n)] != 0 ? smallest_root[static_cast<std::size_t>(n)]
                                                                           : n;
        check_one_perfect_power(n == 0 ? Words() : Words{n}, root == 0 ? Words() : Words{root},
                                largest_exponent[static_cast<std::size_t>(n)], "n = " + std::to_string(n));
    }

    // A root of the form 2 * odd has a single factor 2, and a root of the form
    // 3 * s with s not a multiple of 3 has a single factor 3, so neither is a
    // perfect power. Its powers then have exactly the known exponent.
    RandomGenerator random(0x5EED0B16'0001u);
    const unsigned exponents[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 16, 30, 31, 37, 60};
    const std::size_t root_sizes[] = {2, 3, 20, 63, 64, 65, 100, 200};
    for (const std::size_t root_bits : root_sizes) {
        for (const unsigned exponent : exponents) {
            Words root = random_number_with_bits(random, root_bits);
            if (random.next() % 2 == 0 || root_bits < 4) {
                root[0] = (root[0] & ~Word{3}) | 2u; // 2 * odd.
            } else {
                root = detail::shift_right(root, 2);
                Words quotient = root;
                if (detail::divide_by_word(quotient, 3) == 0) {
                    root = detail::add(root, Words{1});
                }
                root = detail::multiply(root, Words{3});
            }
            Words power{1};
            for (unsigned step = 0; step < exponent; ++step) {
                power = reference_product(power, root);
            }
            const std::string label = std::to_string(root_bits) + "-bit root to the power " + std::to_string(exponent);
            check_one_perfect_power(power, root, exponent, label);
            if (exponent >= 2) {
                // By Mihailescu's theorem the only perfect powers that differ
                // by 1 are 8 and 9, and these roots are at least 2^63.
                if (root_bits >= 63) {
                    const Words above = detail::add(power, Words{1});
                    const Words below = detail::subtract(power, Words{1});
                    check_one_perfect_power(above, above, 1, label + " plus 1");
                    check_one_perfect_power(below, below, 1, label + " minus 1");
                }
            }
        }
    }

    // Powers of 2, of 6, and of a Mersenne prime, and zero words at the top.
    for (unsigned exponent = 2; exponent < 400; exponent += 7) {
        check_one_perfect_power(detail::shift_left(Words{1}, exponent), Words{2}, exponent,
                                "2^" + std::to_string(exponent));
    }
    Words six_power{1};
    for (unsigned exponent = 1; exponent <= 60; ++exponent) {
        six_power = reference_product(six_power, Words{6});
        check_one_perfect_power(six_power, Words{6}, exponent, "6^" + std::to_string(exponent));
    }
    const Words mersenne_127 = minus_one(detail::shift_left(Words{1}, 127));
    Words mersenne_power{1};
    for (unsigned exponent = 1; exponent <= 8; ++exponent) {
        mersenne_power = reference_product(mersenne_power, mersenne_127);
        check_one_perfect_power(mersenne_power, mersenne_127, exponent, "(2^127 - 1)^" + std::to_string(exponent));
    }
    Words padded = detail::shift_left(Words{1}, 128);
    padded.push_back(0);
    padded.push_back(0);
    check_one_perfect_power(padded, Words{2}, 128, "2^128 with zero words at the top");
}

// ### Square Roots Modulo a Prime ###

void check_square_roots_of_small_primes() {
    const Word limit = brute_force_prime_limit.value();
    for (Word p = 2; p < limit; ++p) {
        if (!test_support::is_prime_by_trial_division(p)) {
            continue;
        }
        // The smallest root of each square from 0 to p - 1.
        std::vector<std::optional<Word>> smallest(static_cast<std::size_t>(p));
        for (Word x = 0; x <= p / 2; ++x) {
            std::optional<Word>& entry = smallest[static_cast<std::size_t>(x * x % p)];
            if (!entry) {
                entry = x;
            }
        }
        for (Word a = 0; a < p; ++a) {
            const std::optional<Words> root = detail::square_root_modulo_prime(Words{a}, Words{p});
            const std::optional<Word> expected = smallest[static_cast<std::size_t>(a)];
            const std::string label = "a = " + std::to_string(a) + ", p = " + std::to_string(p);
            CHECK_EQUAL_AT(label, root.has_value(), expected.has_value());
            if (root && expected) {
                CHECK_WORDS(label, *root, *expected == 0 ? Words() : Words{*expected});
            }
        }
    }
}

void check_square_roots_of_64_bit_primes() {
    RandomGenerator random(0x5EED0B16'0002u);
    for (int index = 0; index < random_64_bit_prime_count.value(); ++index) {
        // Primes p = 1 + j * 2^s with s up to 40 make the Tonelli-Shanks loop long.
        const unsigned twos = static_cast<unsigned>(index % 41);
        Word p = 0;
        do {
            const Word multiplier = random.next() >> (twos + 1);
            p = (multiplier << twos) + 1;
        } while (p < 3 || !prime_capacitor::is_prime(p));
        for (int trial = 0; trial < 8; ++trial) {
            const Word x = random.next() % p;
            const Word square = test_support::multiply_modulo(x, x, p);
            const Word a = trial % 2 == 0 ? square : random.next();
            const std::optional<std::uint64_t> expected = prime_capacitor::sqrt_mod_prime(a, p);
            const std::optional<Words> root = detail::square_root_modulo_prime(Words{a}, Words{p});
            const std::string label = "a = " + std::to_string(a) + ", p = " + std::to_string(p);
            CHECK_EQUAL_AT(label, root.has_value(), expected.has_value());
            if (root && expected) {
                CHECK_WORDS(label, *root, *expected == 0 ? Words() : Words{*expected});
            }
            if (trial % 2 == 0) {
                CHECK_AT(label, root.has_value());
                if (root) {
                    CHECK_EQUAL_AT(label, root->empty() ? Word{0} : (*root)[0], std::min(x, p - x));
                }
            }
        }
    }
}

/// Checks square roots modulo one large prime: squares give back the smaller
/// root, and other values give a root exactly when Euler's criterion says so.
void check_square_roots_modulo(const Words& p, RandomGenerator& random, const std::string& name) {
    const Words p_minus_one = minus_one(p);
    const Words half = detail::shift_right(p_minus_one, 1);
    for (int trial = 0; trial < 6; ++trial) {
        const std::string label = name + ", trial " + std::to_string(trial);
        const Words x = random_number_below(random, p);
        const Words a = detail::divide(reference_product(x, x), p).remainder;
        CHECK_AT(label, is_square_root(x, a, p));
        const Words other = detail::subtract(p, x);
        const Words smaller = detail::compare(x, other) <= 0 ? x : other;
        // Adding multiples of p must not change the answer.
        const Words a_plus_p = detail::add(a, reference_product(p, Words{static_cast<Word>(trial) + 1}));
        const std::optional<Words> root = detail::square_root_modulo_prime(trial % 2 == 0 ? a : a_plus_p, p);
        CHECK_AT(label, root.has_value());
        if (root) {
            CHECK_WORDS(label, *root, x.empty() ? Words() : smaller);
        }

        const Words b = random_number_below(random, p);
        const bool is_square = b.empty() || detail::compare(detail::power_modulo(b, half, p), Words{1}) == 0;
        const std::optional<Words> root_of_b = detail::square_root_modulo_prime(b, p);
        CHECK_EQUAL_AT(label + ", random value", root_of_b.has_value(), is_square);
        if (root_of_b) {
            CHECK_AT(label + ", random value", is_square_root(*root_of_b, b, p));
            CHECK_AT(label + ", random value", detail::compare(*root_of_b, half) <= 0);
        }
    }
    CHECK_WORDS(name + ", a = 0", detail::square_root_modulo_prime(Words(), p).value_or(Words{7}), Words());
    CHECK_WORDS(name + ", a = p", detail::square_root_modulo_prime(p, p).value_or(Words{7}), Words());
    CHECK_WORDS(name + ", a = 1", detail::square_root_modulo_prime(Words{1}, p).value_or(Words{7}), Words{1});
    // -1 is a square exactly when p leaves a remainder of 1 modulo 4.
    CHECK_EQUAL_AT(name + ", a = -1", detail::square_root_modulo_prime(p_minus_one, p).has_value(), (p[0] & 3u) == 1);
}

/// Large primes for the tests of square roots and two squares, with their
/// names for failure messages. Proth primes have p - 1 divisible by a large
/// power of 2, which makes the Tonelli-Shanks loop run longest.
std::vector<std::pair<Words, std::string>> large_test_primes() {
    std::vector<std::pair<Words, std::string>> primes;
    RandomGenerator random(0x5EED0B16'0003u);
    for (const std::size_t bits : large_prime_bits.value()) {
        for (const Word remainder : {Word{1}, Word{3}}) {
            primes.emplace_back(random_prime(random, bits, remainder),
                                "random " + std::to_string(bits) + "-bit prime");
        }
    }
    const std::size_t proth_exponents[] = {64, 130, 189, 300};
    for (const std::size_t exponent : proth_exponents) {
        const Words prime = proth_prime(3, exponent);
        primes.emplace_back(prime, "the Proth prime " + decimal_text(detail::shift_right(prime, exponent)) + " * 2^" +
                                       std::to_string(exponent) + " + 1");
    }
    if (test_support::long_tier()) {
        primes.emplace_back(proth_prime(3, 1000), "a Proth prime above 2^1000");
    }
    primes.emplace_back(minus_one(detail::shift_left(Words{1}, 521)), "2^521 - 1");
    return primes;
}

void check_square_roots_of_large_primes(const std::vector<std::pair<Words, std::string>>& primes) {
    RandomGenerator random(0x5EED0B16'0004u);
    for (const auto& [prime, name] : primes) {
        CHECK_AT(name, is_prime_number(prime));
        check_square_roots_modulo(prime, random, name);
    }
}

void check_square_root_errors() {
    for (const Words& modulus : {Words(), Words{0, 0}, Words{1}, Words{4}, Words{100}, Words{0, 2}}) {
        CHECK_EQUAL_AT(decimal_text(modulus),
                       exception_thrown_by([&] { detail::square_root_modulo_prime(Words{3}, modulus); }),
                       std::string("std::invalid_argument"));
    }
    for (Word a = 0; a < 6; ++a) {
        CHECK_WORDS("p = 2", detail::square_root_modulo_prime(Words{a}, Words{2}).value_or(Words{7}),
                    a % 2 == 0 ? Words() : Words{1});
    }
    CHECK_WORDS("p = 2 with zero words at the top",
                detail::square_root_modulo_prime(Words{5, 0}, Words{2, 0, 0}).value_or(Words{7}), Words{1});

    // A composite odd modulus either throws or gives a correct root.
    for (Word n = 9; n < 400; n += 2) {
        if (test_support::is_prime_by_trial_division(n)) {
            continue;
        }
        for (Word a = 0; a < n; ++a) {
            std::optional<Words> root;
            const std::string outcome =
                exception_thrown_by([&] { root = detail::square_root_modulo_prime(Words{a}, Words{n}); });
            const std::string label = "a = " + std::to_string(a) + ", n = " + std::to_string(n);
            CHECK_AT(label, outcome == "no exception" || outcome == "std::invalid_argument");
            if (root) {
                CHECK_AT(label, is_square_root(*root, Words{a}, Words{n}));
            }
        }
    }

    // Every unit u modulo a Chernick Carmichael number n with odd k has
    // u^((n - 1) / 2) = 1, so the search for a value that is not a square
    // finds none and stops at Bach's bound.
    const std::vector<Words> factors = chernick_factors((Word{1} << 33) + 1);
    const Words carmichael = reference_product(reference_product(factors[0], factors[1]), factors[2]);
    const Words k = detail::divide(minus_one(factors[0]), Words{6}).quotient;
    CHECK((k[0] & 1u) == 1 && (carmichael[0] & 3u) == 1);
    CHECK_EQUAL(exception_thrown_by([&] { detail::square_root_modulo_prime(Words{4}, carmichael); }),
                std::string("std::invalid_argument"));
}

// ### Sums of Two Squares ###

/// Checks x^2 + y^2 = p and x > y > 0 with the products written for the tests.
void check_two_squares_of(const Words& p, const std::string& label) {
    const std::pair<Words, Words> squares = detail::two_squares_of_prime(p);
    Words sum = test_support::add_words(reference_product(squares.first, squares.first),
                                        reference_product(squares.second, squares.second));
    test_support::remove_top_zero_words(sum);
    CHECK_WORDS(label, sum, p);
    CHECK_AT(label, detail::compare(squares.first, squares.second) > 0);
    CHECK_AT(label, !squares.second.empty());
}

void check_two_squares(const std::vector<std::pair<Words, std::string>>& large_primes) {
    // Small primes, against the 64-bit function, which gives x >= y.
    const std::vector<bool> is_prime = test_support::sieve_below(small_two_squares_limit.value());
    for (Word p = 5; p < small_two_squares_limit.value(); p += 4) {
        if (!is_prime[static_cast<std::size_t>(p)]) {
            continue;
        }
        const auto expected = prime_capacitor::two_squares(p);
        const std::pair<Words, Words> squares = detail::two_squares_of_prime(Words{p});
        const std::string label = "p = " + std::to_string(p);
        CHECK_AT(label, expected.has_value());
        if (expected) {
            CHECK_WORDS(label, squares.first, Words{expected->first});
            CHECK_WORDS(label, squares.second, Words{expected->second});
        }
    }
    const std::pair<Words, Words> two = detail::two_squares_of_prime(Words{2});
    CHECK_WORDS("p = 2", two.first, Words{1});
    CHECK_WORDS("p = 2", two.second, Words{1});

    // Random 64-bit primes.
    RandomGenerator random(0x5EED0B16'0005u);
    for (int index = 0; index < random_64_bit_prime_count.value(); ++index) {
        Word p = 0;
        do {
            p = (random.next() | 1u) & ~Word{2};
        } while (!prime_capacitor::is_prime(p));
        const auto expected = prime_capacitor::two_squares(p);
        const std::pair<Words, Words> squares = detail::two_squares_of_prime(Words{p});
        const std::string label = "p = " + std::to_string(p);
        CHECK_AT(label, expected.has_value());
        if (expected) {
            CHECK_WORDS(label, squares.first, Words{expected->first});
            CHECK_WORDS(label, squares.second, Words{expected->second});
        }
        check_two_squares_of(Words{p}, label);
    }

    // Large primes that leave a remainder of 1 modulo 4.
    for (const auto& [prime, name] : large_primes) {
        if ((prime[0] & 3u) == 1) {
            check_two_squares_of(prime, name);
        }
    }
    const Words proth_189 = detail::add(detail::shift_left(Words{3}, 189), Words{1});
    if (is_prime_number(proth_189)) {
        check_two_squares_of(proth_189, "3 * 2^189 + 1");
    }

    // Errors: numbers that are not 2 and leave another remainder modulo 4.
    for (const Words& n : {Words(), Words{1}, Words{3}, Words{4}, Words{7}, Words{0, 1}, minus_one(detail::shift_left(Words{1}, 127))}) {
        CHECK_EQUAL_AT(decimal_text(n), exception_thrown_by([&] { detail::two_squares_of_prime(n); }),
                       std::string("std::invalid_argument"));
    }
    // 0 and 1 are below 2, and the message says so instead of naming the
    // remainder modulo 4, which is 1 for the number 1.
    for (const Words& n : {Words(), Words{1}, Words{1, 0}}) {
        std::string message = "no exception";
        try {
            detail::two_squares_of_prime(n);
        } catch (const std::invalid_argument& error) {
            message = error.what();
        }
        CHECK_AT(decimal_text(n) + ": " + message, message.find("below 2") != std::string::npos);
    }

    // A composite number that leaves a remainder of 1 either throws or gives
    // a correct sum.
    for (Word n = 9; n < 3000; n += 4) {
        if (test_support::is_prime_by_trial_division(n)) {
            continue;
        }
        std::pair<Words, Words> squares;
        const std::string outcome = exception_thrown_by([&] { squares = detail::two_squares_of_prime(Words{n}); });
        const std::string label = "n = " + std::to_string(n);
        CHECK_AT(label, outcome == "no exception" || outcome == "std::invalid_argument");
        if (outcome == "no exception") {
            check_two_squares_of(Words{n}, label);
        }
    }
    const std::vector<Words> factors = chernick_factors((Word{1} << 33) + 1);
    const Words carmichael = reference_product(reference_product(factors[0], factors[1]), factors[2]);
    CHECK_EQUAL(exception_thrown_by([&] { detail::two_squares_of_prime(carmichael); }),
                std::string("std::invalid_argument"));
}

// ### Miller's Method ###

/// Splits n with m and compares the parts with the expected prime powers,
/// given in any order. Also checks, with the products written for the tests,
/// that the parts multiply to n.
void check_split(const Words& n, const Words& m, std::vector<Words> expected, const std::string& label) {
    std::vector<Words> parts;
    const std::string outcome = exception_thrown_by([&] { parts = detail::split_with_lambda_multiple(n, m); });
    CHECK_EQUAL_AT(label, outcome, std::string("no exception"));
    std::sort(expected.begin(), expected.end(),
              [](const Words& a, const Words& b) { return detail::compare(a, b) < 0; });
    CHECK_EQUAL_AT(label, parts.size(), expected.size());
    for (std::size_t index = 0; index < std::min(parts.size(), expected.size()); ++index) {
        CHECK_WORDS(label + ", part " + std::to_string(index), parts[index], expected[index]);
    }
    Words product{1};
    for (const Words& part : parts) {
        product = reference_product(product, part);
    }
    Words normalized_n = n;
    test_support::remove_top_zero_words(normalized_n);
    CHECK_WORDS(label + ", product of the parts", product, normalized_n.empty() ? Words{1} : normalized_n);
}

/// p^exponent.
Words power_of(const Words& p, unsigned exponent) {
    Words result{1};
    for (unsigned step = 0; step < exponent; ++step) {
        result = reference_product(result, p);
    }
    return result;
}

/// The private exponent d for a public key with public exponent 65537 or the
/// next odd number that has an inverse, and returns e * d - 1, a multiple of
/// lambda.
Words exponent_multiple(const Words& lambda) {
    for (Word e = 65537;; e += 2) {
        const std::optional<Words> d = detail::inverse_modulo(Words{e}, lambda);
        if (d) {
            return minus_one(reference_product(Words{e}, *d));
        }
    }
}

void check_miller_small() {
    // Numbers below 2^64 are factored directly; m is not used.
    check_split(Words{600851475143u}, Words{1}, {Words{71}, Words{839}, Words{1471}, Words{6857}},
                "600851475143");
    check_split(Words{82944}, Words{3}, {Words{1024}, Words{81}}, "2^10 * 3^4");
    check_split(Words{1}, Words{5}, {}, "1");
    check_split(Words{2}, Words{5}, {Words{2}}, "2");
    check_split(Words{0, 1}, Words{5}, {Words{0, 1}}, "2^64");
    check_split(Words{18446744073709551557u}, Words{1}, {Words{18446744073709551557u}}, "the largest 64-bit prime");

    const std::pair<Words, Words> zero_inputs[] = {{Words(), Words{4}}, {Words{15}, Words()}, {Words{0, 0}, Words{4}}};
    for (const std::pair<Words, Words>& inputs : zero_inputs) {
        CHECK_EQUAL_AT(decimal_text(inputs.first) + " and " + decimal_text(inputs.second),
                       exception_thrown_by([&] { detail::split_with_lambda_multiple(inputs.first, inputs.second); }),
                       std::string("std::invalid_argument"));
    }
}

void check_miller_two_primes() {
    RandomGenerator random(0x5EED0B16'0006u);
    for (const std::size_t bits : two_prime_bits.value()) {
        const std::string size = std::to_string(bits) + "-bit primes";
        const Words p = random_prime(random, bits, 0);
        const Words q = random_prime(random, bits + 3, 0);
        const Words n = reference_product(p, q);
        const Words lambda = least_common_multiple(minus_one(p), minus_one(q));
        check_split(n, exponent_multiple(lambda), {p, q}, "product of two " + size);
        check_split(n, lambda, {p, q}, "product of two " + size + " with lambda itself");
        check_split(n, reference_product(minus_one(p), minus_one(q)), {p, q},
                    "product of two " + size + " with (p - 1)(q - 1)");

        // Zero words at the top of both numbers.
        Words padded_n = n;
        padded_n.push_back(0);
        Words padded_lambda = lambda;
        padded_lambda.push_back(0);
        check_split(padded_n, padded_lambda, {p, q}, "product of two " + size + " with zero words at the top");

        // Wrong multiples: 1, and p - 1, which q - 1 does not divide.
        CHECK_EQUAL_AT(size, exception_thrown_by([&] { detail::split_with_lambda_multiple(n, Words{1}); }),
                       std::string("std::invalid_argument"));
        CHECK_EQUAL_AT(size, exception_thrown_by([&] { detail::split_with_lambda_multiple(n, minus_one(p)); }),
                       std::string("std::invalid_argument"));
    }

    // Three and four primes.
    const Words p = random_prime(random, 70, 0);
    const Words q = random_prime(random, 90, 0);
    const Words r = random_prime(random, 100, 0);
    const Words s = random_prime(random, 66, 0);
    const Words lambda_pqr = least_common_multiple(least_common_multiple(minus_one(p), minus_one(q)), minus_one(r));
    check_split(reference_product(reference_product(p, q), r), exponent_multiple(lambda_pqr), {p, q, r}, "three primes");
    const Words lambda_pqrs = least_common_multiple(lambda_pqr, minus_one(s));
    check_split(reference_product(reference_product(reference_product(p, q), r), s), lambda_pqrs, {p, q, r, s},
                "four primes");
}

void check_miller_prime_powers() {
    RandomGenerator random(0x5EED0B16'0007u);
    const Words p = random_prime(random, 70, 0);
    const Words q = random_prime(random, 80, 0);
    const Words r = random_prime(random, 96, 0);

    // lambda(p^k) = p^(k - 1) * (p - 1) for odd p.
    const Words lambda_p3 = reference_product(reference_product(p, p), minus_one(p));
    const Words lambda_q2 = reference_product(q, minus_one(q));
    check_split(power_of(p, 7), reference_product(power_of(p, 6), minus_one(p)), {power_of(p, 7)}, "p^7");

    const Words pq = reference_product(p, q);
    const Words lambda_pq3 = least_common_multiple(reference_product(power_of(p, 2), minus_one(p)),
                                                   reference_product(power_of(q, 2), minus_one(q)));
    check_split(power_of(pq, 3), lambda_pq3, {power_of(p, 3), power_of(q, 3)}, "(p * q)^3");

    // 2^5 * 3^4 * 1000003 * p^3 * q^2 * r. lambda(2^5) = 8, lambda(3^4) = 54.
    Words n = reference_product(Words{32 * 81}, Words{1000003});
    n = reference_product(reference_product(reference_product(n, power_of(p, 3)), power_of(q, 2)), r);
    Words lambda = least_common_multiple(Words{8}, Words{54});
    lambda = least_common_multiple(lambda, Words{1000002});
    lambda = least_common_multiple(lambda, lambda_p3);
    lambda = least_common_multiple(lambda, lambda_q2);
    lambda = least_common_multiple(lambda, minus_one(r));
    check_split(n, reference_product(lambda, Words{14}),
                {Words{32}, Words{81}, Words{1000003}, power_of(p, 3), power_of(q, 2), r}, "mixed prime powers");

    // p^2 * q, where the first factor found shares p with its cofactor.
    const Words lambda_p2q = least_common_multiple(reference_product(p, minus_one(p)), minus_one(q));
    check_split(reference_product(power_of(p, 2), q), lambda_p2q, {power_of(p, 2), q}, "p^2 * q");
}

void check_miller_carmichael() {
    // For a Carmichael number n, n - 1 is a multiple of lambda(n). With k
    // near 2^62 every factor is above 2^64, so each one goes through every
    // base up to its bound.
    const std::vector<Words> factors = chernick_factors(Word{1} << 62);
    const Words n = reference_product(reference_product(factors[0], factors[1]), factors[2]);
    check_split(n, minus_one(n), factors, "a Chernick Carmichael number with factors above 2^64");

    const std::vector<Words> small_factors = chernick_factors(Word{1} << 30);
    const Words m = reference_product(reference_product(small_factors[0], small_factors[1]), small_factors[2]);
    check_split(m, minus_one(m), small_factors, "a Chernick Carmichael number with factors below 2^64");
}

void run_tests() {
    check_bach_bound();
    check_perfect_powers();
    check_kth_power_filter();
    check_square_roots_of_small_primes();
    check_square_roots_of_64_bit_primes();
    const std::vector<std::pair<Words, std::string>> large_primes = large_test_primes();
    check_square_roots_of_large_primes(large_primes);
    check_square_root_errors();
    check_two_squares(large_primes);
    check_miller_small();
    check_miller_two_primes();
    check_miller_prime_powers();
    check_miller_carmichael();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-big-modular", argument_count, arguments, run_tests);
}
