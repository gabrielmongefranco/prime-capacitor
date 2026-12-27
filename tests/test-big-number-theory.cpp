/*
This file is part of Prime Capacitor
test-big-number-theory.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-26
Summary: Tests of the public number theory for large integers: the factoring
         driver with its options and part statuses, the p - 1, p + 1, and
         elliptic curve searches, Miller's method, and square roots and two
         squares modulo a large prime. Inputs are built from known primes,
         and every answer is checked by multiplying it back together.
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
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::FactorOptions;
using prime_capacitor::FactorPart;
using prime_capacitor::PartStatus;
using test_support::RandomGenerator;

const BigInteger one{1};

/// The name of the exception that operation throws, or "no exception". The
/// message of an invalid_argument or a length_error must end with a full stop.
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::invalid_argument";
    } catch (const std::length_error& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::length_error";
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

BigInteger power(const BigInteger& value, unsigned exponent) {
    BigInteger result = one;
    for (unsigned step = 0; step < exponent; ++step) {
        result = result * value;
    }
    return result;
}

BigInteger mersenne(std::size_t exponent) {
    return BigInteger::power_of_two(exponent) - 1;
}

/// A prime with exactly bits bits, found with the library's next_prime from
/// a random start. bits must be at least 2.
BigInteger random_prime(RandomGenerator& random, std::size_t bits) {
    for (;;) {
        std::vector<std::uint64_t> words((bits + 63) / 64);
        for (std::uint64_t& word : words) {
            word = random.next();
        }
        const std::size_t top_bits = bits - 64 * (words.size() - 1);
        if (top_bits < 64) {
            words.back() &= (std::uint64_t{1} << top_bits) - 1;
        }
        words.back() |= std::uint64_t{1} << (top_bits - 1);
        const BigInteger prime = prime_capacitor::next_prime(BigInteger::from_words(words));
        if (prime.bit_length() == bits) {
            return prime;
        }
    }
}

/// Checks the shape every answer of factor must have, and returns true when
/// it has it: ascending values above 1, exponents of at least 1, no two
/// values with a common factor, every value labeled prime proven prime by
/// is_prime when it is small enough, and a product equal to n.
bool is_valid_answer(const BigInteger& n, const std::vector<FactorPart>& parts) {
    bool valid = true;
    BigInteger product = one;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        const FactorPart& part = parts[index];
        valid = valid && part.value > one && part.exponent >= 1;
        if (index > 0) {
            valid = valid && parts[index - 1].value < part.value;
        }
        for (std::size_t other = 0; other < index; ++other) {
            valid = valid && prime_capacitor::gcd(parts[other].value, part.value) == one;
        }
        if (part.status == PartStatus::prime && part.value.bit_length() <= 1024) {
            valid = valid && prime_capacitor::is_prime(part.value);
        }
        product = product * power(part.value, part.exponent);
    }
    return valid && product == n;
}

/// The answer as text such as "3^5 193707721^1", with a letter after each
/// part for a status other than prime: c for composite and u for unknown.
std::string answer_text(const std::vector<FactorPart>& parts) {
    std::string text;
    for (const FactorPart& part : parts) {
        if (!text.empty()) {
            text += ' ';
        }
        text += part.value.to_decimal() + '^' + std::to_string(part.exponent);
        if (part.status == PartStatus::composite) {
            text += 'c';
        } else if (part.status == PartStatus::unknown) {
            text += 'u';
        }
    }
    return text;
}

// ### Checks ###

void check_arguments() {
    const std::string invalid = "std::invalid_argument";
    CHECK_EQUAL(exception_thrown_by([] { prime_capacitor::factor(BigInteger()); }), invalid);
    const std::vector<FactorOptions> bad_options = [] {
        std::vector<FactorOptions> options(5);
        options[0].trial_division_bound = 1;
        options[1].trial_division_bound = prime_capacitor::maximum_factor_bound + 1;
        options[2].search_digits = prime_capacitor::maximum_search_digits + 1;
        options[3].maximum_proof_bits = prime_capacitor::maximum_big_integer_bits + 1;
        options[4].thread_count = prime_capacitor::maximum_thread_count + 1;
        return options;
    }();
    for (const FactorOptions& options : bad_options) {
        CHECK_EQUAL(exception_thrown_by([&options] { prime_capacitor::factor(BigInteger(10), options); }), invalid);
    }
    FactorOptions largest;
    largest.trial_division_bound = prime_capacitor::maximum_factor_bound;
    largest.search_digits = prime_capacitor::maximum_search_digits;
    largest.maximum_proof_bits = prime_capacitor::maximum_big_integer_bits;
    CHECK_EQUAL(answer_text(prime_capacitor::factor(BigInteger(360), largest)), std::string("2^3 3^2 5^1"));

    const BigInteger m67 = mersenne(67);
    CHECK_EQUAL(exception_thrown_by([&m67] { prime_capacitor::find_factor_p_minus_1(m67 * 2, 100, 1000); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&m67] { prime_capacitor::find_factor_p_minus_1(m67, 1, 1000); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&m67] {
                    prime_capacitor::find_factor_p_minus_1(m67, prime_capacitor::maximum_search_bound, 0);
                }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&m67] { prime_capacitor::find_factor_p_plus_1(m67, 100, 1000, 0); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&m67] { prime_capacitor::find_factor_p_plus_1(m67, 100, 1000, 11); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&m67] { prime_capacitor::find_factor_ecm(m67, 100, 1000, 1, 5); }), invalid);
    CHECK_EQUAL(exception_thrown_by([] { prime_capacitor::factor_from_lambda_multiple(BigInteger(), one); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([] { prime_capacitor::factor_from_lambda_multiple(BigInteger(15), BigInteger()); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&m67] { prime_capacitor::sqrt_mod_prime(BigInteger(4), m67); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&m67] { prime_capacitor::two_squares_of_prime(m67); }), invalid);
    const BigInteger too_large = prime_capacitor::next_prime(BigInteger(5)).shifted_left(
        prime_capacitor::maximum_big_integer_bits);
    CHECK_EQUAL(exception_thrown_by([&too_large] { prime_capacitor::sqrt_mod_prime(BigInteger(4), too_large); }),
                std::string("std::length_error"));
}

/// Numbers whose factorizations are published, such as 2^67 - 1 = 193707721
/// * 761838257287 (Cole, 1903) and the Fermat number 2^128 + 1 = 59649589127497217
/// * 5704689200685129054721 (Morrison and Brillhart, 1970).
void check_known_numbers() {
    const BigInteger m67 = mersenne(67);
    const std::vector<std::pair<BigInteger, std::string>> cases = {
        {one, ""},
        {BigInteger(360), "2^3 3^2 5^1"},
        {BigInteger(18446744073709551615u), "3^1 5^1 17^1 257^1 641^1 65537^1 6700417^1"},
        {m67, "193707721^1 761838257287^1"},
        {m67 * 243, "3^5 193707721^1 761838257287^1"},
        {m67 * m67 * m67, "193707721^3 761838257287^3"},
        {mersenne(127), "170141183460469231731687303715884105727^1"},
        {mersenne(127) * m67, "193707721^1 761838257287^1 170141183460469231731687303715884105727^1"},
        {BigInteger::power_of_two(128) + 1, "59649589127497217^1 5704689200685129054721^1"},
        {mersenne(256), "3^1 5^1 17^1 257^1 641^1 65537^1 274177^1 6700417^1 67280421310721^1 "
                        "59649589127497217^1 5704689200685129054721^1"},
        {BigInteger::power_of_two(200), "2^200"},
        {power(BigInteger(1000003), 9), "1000003^9"},
    };
    for (const auto& [n, expected] : cases) {
        const std::vector<FactorPart> parts = prime_capacitor::factor(n);
        CHECK_EQUAL_AT(n, answer_text(parts), expected);
        CHECK_AT(n, is_valid_answer(n, parts));
    }
}

/// Each status, from inputs whose answer is known.
void check_statuses() {
    const BigInteger m67 = mersenne(67);
    FactorOptions no_search;
    no_search.search_digits = 0;
    CHECK_EQUAL(answer_text(prime_capacitor::factor(m67, no_search)), std::string("147573952589676412927^1c"));
    CHECK_EQUAL(answer_text(prime_capacitor::factor(m67 * 5, no_search)),
                std::string("5^1 147573952589676412927^1c"));

    // 2^521 - 1 is prime. Above the proof size it is unknown.
    const BigInteger m521 = mersenne(521);
    FactorOptions small_proofs;
    small_proofs.maximum_proof_bits = 256;
    const std::vector<FactorPart> unproven = prime_capacitor::factor(m521, small_proofs);
    CHECK_EQUAL(unproven.size(), std::size_t{1});
    CHECK(unproven.size() == 1 && unproven[0].value == m521 && unproven[0].status == PartStatus::unknown);
    const std::vector<FactorPart> proven = prime_capacitor::factor(m521);
    CHECK(proven.size() == 1 && proven[0].status == PartStatus::prime);

    // 2^1277 - 1 is composite with no known factor. It passes the base-2 test,
    // like every composite 2^p - 1, but the base-3 test shows it composite.
    FactorOptions no_search_small_proofs = no_search;
    no_search_small_proofs.maximum_proof_bits = 256;
    CHECK_EQUAL(answer_text(prime_capacitor::factor(mersenne(1277), no_search_small_proofs)),
                mersenne(1277).to_decimal() + "^1c");
    CHECK_EQUAL(answer_text(prime_capacitor::factor(mersenne(1277), no_search)),
                mersenne(1277).to_decimal() + "^1c");

    // 2^9689 - 1 is prime, but it has more than maximum_tested_cofactor_bits
    // bits, so it is neither tested nor searched.
    const BigInteger m9689 = mersenne(9689);
    const std::vector<FactorPart> untested = prime_capacitor::factor(m9689 * 7);
    CHECK_EQUAL(untested.size(), std::size_t{2});
    CHECK(untested.size() == 2 && untested[1].value == m9689 && untested[1].status == PartStatus::unknown);
    CHECK(is_valid_answer(m9689 * 7, untested));

    // A failing test to base 2 can expose a divisor of a part, which splits
    // it without any search. (2^122 - 1) / 3 is the product of the two
    // primes below, and the sequence of squares the test computes on it
    // reaches 1 from a square root of 1 that is neither 1 nor -1, so both
    // parts come back proven prime even with the search off.
    const BigInteger mersenne_122_third = mersenne(122) / BigInteger(3);
    const std::string split_122 = "768614336404564651^1 2305843009213693951^1";
    CHECK_EQUAL(answer_text(prime_capacitor::factor(mersenne_122_third, no_search)), split_122);
    CHECK(is_valid_answer(mersenne_122_third, prime_capacitor::factor(mersenne_122_third, no_search)));
    // The same split with the default options, so it does not depend on the
    // search being on.
    CHECK_EQUAL(answer_text(prime_capacitor::factor(mersenne_122_third)), split_122);

    // The divisor the test exposes can itself be composite. Here it is
    // 6,000,307 * 18,000,919, which goes back through the worker and is
    // split again, so all three primes come out with the search off.
    const BigInteger carmichael = BigInteger(6000307) * BigInteger(12000613) * BigInteger(18000919);
    const std::vector<FactorPart> three = prime_capacitor::factor(carmichael, no_search);
    CHECK_EQUAL(answer_text(three), std::string("6000307^1 12000613^1 18000919^1"));
    CHECK(is_valid_answer(carmichael, three));

    // A square of a large prime is found as a perfect power.
    const BigInteger m89 = mersenne(89);
    const std::vector<FactorPart> square = prime_capacitor::factor(m89 * m89 * 9);
    CHECK_EQUAL(answer_text(square), std::string("3^2 618970019642690137449562111^2"));
}

/// Parts above the 8,192-bit screening limit that have a shape with an exact
/// test of its own. The caller's proof budget decides whether that test runs.
void check_special_form_parts() {
    // 2^9941 - 1 is prime. It is above the screening limit, so the only
    // exact test it can get is the Lucas-Lehmer test, and the proof budget
    // has to allow it.
    const BigInteger m9941 = mersenne(9941);
    FactorOptions within;
    within.maximum_proof_bits = 9941;
    const std::vector<FactorPart> proven = prime_capacitor::factor(m9941 * 3, within);
    CHECK_EQUAL(proven.size(), std::size_t{2});
    CHECK(proven.size() == 2 && proven[0].value == BigInteger(3) && proven[0].status == PartStatus::prime);
    CHECK(proven.size() == 2 && proven[1].value == m9941 && proven[1].exponent == 1
          && proven[1].status == PartStatus::prime);
    CHECK(is_valid_answer(m9941 * 3, proven));
    // is_valid_answer only reproves parts of at most 1,024 bits, so the large
    // part is checked against the public primality test here.
    CHECK(prime_capacitor::is_prime(m9941));

    // One bit below the size of the part, the budget forbids the proof.
    FactorOptions just_below;
    just_below.maximum_proof_bits = 9940;
    const std::vector<FactorPart> refused = prime_capacitor::factor(m9941 * 3, just_below);
    CHECK_EQUAL(refused.size(), std::size_t{2});
    CHECK(refused.size() == 2 && refused[1].value == m9941 && refused[1].status == PartStatus::unknown);

    // The default budget of 1,024 bits is far below the part, so the default
    // options leave it unknown.
    const std::vector<FactorPart> by_default = prime_capacitor::factor(m9941 * 3);
    CHECK_EQUAL(by_default.size(), std::size_t{2});
    CHECK(by_default.size() == 2 && by_default[1].value == m9941
          && by_default[1].status == PartStatus::unknown);

    // A square of a Mersenne prime becomes its root with exponent 2 in the
    // perfect-power step, and the root is what the exact test receives.
    const BigInteger m9689 = mersenne(9689);
    FactorOptions for_9689;
    for_9689.maximum_proof_bits = 9689;
    const BigInteger square = m9689 * m9689 * 7;
    const std::vector<FactorPart> squared = prime_capacitor::factor(square, for_9689);
    CHECK_EQUAL(squared.size(), std::size_t{2});
    CHECK(squared.size() == 2 && squared[0].value == BigInteger(7) && squared[0].exponent == 1);
    CHECK(squared.size() == 2 && squared[1].value == m9689 && squared[1].exponent == 2
          && squared[1].status == PartStatus::prime);
    CHECK(is_valid_answer(square, squared));

    // 2^8209 - 1 is composite with a prime exponent and no small factor, so
    // it keeps its shape and the Lucas-Lehmer test proves it composite. A
    // part proven composite above the screening limit is settled rather than
    // searched, so it comes back whole.
    FactorOptions roomy;
    roomy.maximum_proof_bits = 9000;
    const BigInteger m8209 = mersenne(8209);
    const std::vector<FactorPart> composite_mersenne = prime_capacitor::factor(m8209 * 3, roomy);
    CHECK_EQUAL(composite_mersenne.size(), std::size_t{2});
    CHECK(composite_mersenne.size() == 2 && composite_mersenne[1].value == m8209
          && composite_mersenne[1].exponent == 1
          && composite_mersenne[1].status == PartStatus::composite);
    CHECK(is_valid_answer(m8209 * 3, composite_mersenne));

    // The Fermat number 2^8192 + 1 is a Proth number with k = 1 and 8,193
    // bits. Pepin's test proves it composite, which keeps the Proth path
    // covered as well as the Mersenne one.
    const BigInteger fermat = BigInteger::power_of_two(8192) + one;
    const std::vector<FactorPart> composite_proth = prime_capacitor::factor(fermat * 5, roomy);
    CHECK_EQUAL(composite_proth.size(), std::size_t{2});
    CHECK(composite_proth.size() == 2 && composite_proth[1].value == fermat
          && composite_proth[1].status == PartStatus::composite);
    CHECK(is_valid_answer(fermat * 5, composite_proth));

    // A Proth prime of 8,214 bits, proven by Proth's theorem inside the
    // budget and left unknown one bit below it.
    const BigInteger proth = BigInteger(13011) * BigInteger::power_of_two(8200) + one;
    CHECK_EQUAL(proth.bit_length(), std::size_t{8214});
    CHECK(prime_capacitor::is_prime(proth));
    FactorOptions for_proth;
    for_proth.maximum_proof_bits = 8214;
    const std::vector<FactorPart> proth_proven = prime_capacitor::factor(proth * 3, for_proth);
    CHECK_EQUAL(proth_proven.size(), std::size_t{2});
    CHECK(proth_proven.size() == 2 && proth_proven[1].value == proth
          && proth_proven[1].status == PartStatus::prime);
    for_proth.maximum_proof_bits = 8213;
    const std::vector<FactorPart> proth_refused = prime_capacitor::factor(proth * 3, for_proth);
    CHECK_EQUAL(proth_refused.size(), std::size_t{2});
    CHECK(proth_refused.size() == 2 && proth_refused[1].value == proth
          && proth_refused[1].status == PartStatus::unknown);

    // A part of neither shape stays unknown even with the largest budget, and
    // must stay fast: nothing above the screening limit may be handed to the
    // general proof.
    const BigInteger ordinary = mersenne(4423) * mersenne(4253) * mersenne(2281);
    FactorOptions largest_budget;
    largest_budget.maximum_proof_bits = prime_capacitor::maximum_big_integer_bits;
    largest_budget.search_digits = 0;
    const std::vector<FactorPart> unrecognized = prime_capacitor::factor(ordinary, largest_budget);
    CHECK_EQUAL(unrecognized.size(), std::size_t{1});
    CHECK(unrecognized.size() == 1 && unrecognized[0].value == ordinary
          && unrecognized[0].status == PartStatus::unknown);

    // 2^10007 - 1 has the small factor 240169, which trial division removes.
    // What is left is no longer of Mersenne shape, so it stays unknown. The
    // shape must be read from the part in hand, never from the input.
    FactorOptions for_10007;
    for_10007.maximum_proof_bits = 10007;
    for_10007.search_digits = 0;
    const BigInteger m10007 = mersenne(10007);
    const std::vector<FactorPart> stripped = prime_capacitor::factor(m10007 * 3, for_10007);
    CHECK(stripped.size() >= 3);
    for (const FactorPart& part : stripped) {
        if (part.value.bit_length() > prime_capacitor::maximum_tested_cofactor_bits) {
            CHECK_AT(part.value.bit_length(), part.status == PartStatus::unknown);
        }
    }
    CHECK(is_valid_answer(m10007 * 3, stripped));
}

/// Products of random primes of 30 to 40 bits, which the default search
/// finds, times a large random prime. Every part must come back prime.
void check_built_numbers() {
    RandomGenerator random(0x5eed0101);
    const std::size_t rounds = test_support::TierValue<std::size_t>{6, 30}.value();
    for (std::size_t round = 0; round < rounds; ++round) {
        BigInteger n = random_prime(random, static_cast<std::size_t>(96 + random.next_below(160)));
        const std::size_t small_count = static_cast<std::size_t>(1 + random.next_below(3));
        for (std::size_t index = 0; index < small_count; ++index) {
            // Drawn in two statements so every compiler builds the same input.
            const BigInteger prime = random_prime(random, static_cast<std::size_t>(30 + random.next_below(11)));
            n = n * power(prime, 1 + static_cast<unsigned>(random.next_below(2)));
        }
        const std::vector<FactorPart> parts = prime_capacitor::factor(n);
        CHECK_AT(n, is_valid_answer(n, parts));
        for (const FactorPart& part : parts) {
            CHECK_EQUAL_AT(n, part.status, PartStatus::prime);
        }
    }
}

/// p^3 * q^2 with p and q near 2^40: whichever factor the search finds, the
/// parts left over share factors and must be split again.
void check_shared_factors() {
    RandomGenerator random(0x5eed0102);
    for (std::size_t round = 0; round < 3; ++round) {
        const BigInteger p = random_prime(random, 40);
        const BigInteger q = random_prime(random, 41);
        const BigInteger n = power(p, 3) * power(q, 2) * mersenne(127);
        const std::vector<FactorPart> parts = prime_capacitor::factor(n);
        CHECK_AT(n, is_valid_answer(n, parts));
        CHECK_EQUAL_AT(n, parts.size(), std::size_t{3});
        if (parts.size() == 3) {
            CHECK_EQUAL_AT(n, parts[0].value, p);
            CHECK_EQUAL_AT(n, parts[0].exponent, 3u);
            CHECK_EQUAL_AT(n, parts[1].value, q);
            CHECK_EQUAL_AT(n, parts[1].exponent, 2u);
        }
    }
}

/// The p - 1 orders of the factors of 2^67 - 1 are 193707720 = 2^3 * 3^3 * 5 *
/// 67 * 2677 and 761838257286 = 2 * 3^2 * 29 * 67 * 2551 * 8539, so the
/// bounds decide which factor p - 1 finds.
void check_single_searches() {
    const BigInteger m67 = mersenne(67);
    const BigInteger first(193707721);
    CHECK_EQUAL(prime_capacitor::find_factor_p_minus_1(m67, 3000, 0), std::optional<BigInteger>(first));
    CHECK_EQUAL(prime_capacitor::find_factor_p_minus_1(m67, 100, 3000), std::optional<BigInteger>(first));
    CHECK_EQUAL(prime_capacitor::find_factor_p_minus_1(m67, 100, 100), std::optional<BigInteger>());
    CHECK_EQUAL(prime_capacitor::find_factor_p_minus_1(mersenne(127), 10000, 100000), std::optional<BigInteger>());

    const std::optional<BigInteger> plus = prime_capacitor::find_factor_p_plus_1(m67, 70000, 1500000, 10);
    CHECK(plus && *plus > one && *plus < m67 && (m67 % *plus).is_zero());
    const std::optional<BigInteger> curve = prime_capacitor::find_factor_ecm(m67, 11000, 1900000, 74, 6);
    CHECK(curve && *curve > one && *curve < m67 && (m67 % *curve).is_zero());
    CHECK_EQUAL(prime_capacitor::find_factor_ecm(m67, 11000, 1900000, 74, 6), curve);
}

/// Keys built from random primes: m = 54 * (p - 1) * (q - 1) is a multiple
/// of lambda(3^4 * p * q), since lambda(3^4) is 54.
void check_lambda_multiple() {
    RandomGenerator random(0x5eed0103);
    for (std::size_t round = 0; round < test_support::TierValue<std::size_t>{3, 12}.value(); ++round) {
        const BigInteger p = random_prime(random, static_cast<std::size_t>(100 + random.next_below(100)));
        const BigInteger q = random_prime(random, static_cast<std::size_t>(100 + random.next_below(100)));
        const BigInteger n = BigInteger(81) * p * q;
        const BigInteger m = BigInteger(54) * (p - 1) * (q - 1);
        const std::vector<FactorPart> parts = prime_capacitor::factor_from_lambda_multiple(n, m);
        CHECK_AT(n, is_valid_answer(n, parts));
        CHECK_EQUAL_AT(n, parts.size(), std::size_t{3});
        if (parts.size() == 3) {
            CHECK_EQUAL_AT(n, answer_text({parts[0]}), std::string("3^4"));
        }
        CHECK_EQUAL_AT(n, exception_thrown_by([&n] { prime_capacitor::factor_from_lambda_multiple(n, one); }),
                       std::string("std::invalid_argument"));
    }
    // 81 * (2^89 - 1): 2^89 - 2 holds 3 once, so 6 * (2^89 - 2) holds 3 only
    // twice, while lambda(81) = 54 needs it three times. Every base passes on
    // the large prime, so only the exact check of lambda(n) can see it.
    const BigInteger m89 = mersenne(89);
    CHECK_EQUAL(exception_thrown_by([&m89] {
                    prime_capacitor::factor_from_lambda_multiple(m89 * 81, (m89 - 1) * 6);
                }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(answer_text(prime_capacitor::factor_from_lambda_multiple(m89 * 81, (m89 - 1) * 54)),
                "3^4 " + m89.to_decimal() + "^1");
    // Wrong multiples that Miller's method itself never tests: n below 2^64,
    // and a power of 2, where lambda(2^100) is 2^98.
    CHECK_EQUAL(exception_thrown_by([] { prime_capacitor::factor_from_lambda_multiple(BigInteger(15), one); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(answer_text(prime_capacitor::factor_from_lambda_multiple(BigInteger(15), BigInteger(4))),
                std::string("3^1 5^1"));
    CHECK_EQUAL(exception_thrown_by([] {
                    prime_capacitor::factor_from_lambda_multiple(BigInteger::power_of_two(100),
                                                                 BigInteger::power_of_two(97));
                }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(answer_text(prime_capacitor::factor_from_lambda_multiple(BigInteger::power_of_two(100),
                                                                         BigInteger::power_of_two(98))),
                std::string("2^100"));
}

void check_large_prime_helpers() {
    RandomGenerator random(0x5eed0104);
    const BigInteger m127 = mersenne(127);
    for (std::size_t round = 0; round < 20; ++round) {
        const BigInteger x = BigInteger::from_words({random.next(), random.next()}) % m127;
        const BigInteger a = x * x % m127;
        const std::optional<BigInteger> root = prime_capacitor::sqrt_mod_prime(a, m127);
        CHECK_AT(a, root && *root * *root % m127 == a && *root <= (m127 - 1) / BigInteger(2));
        // m127 leaves a remainder of 3 when divided by 4, so -1 is not a
        // square and -a is a square exactly when a is not, for a not 0.
        if (!a.is_zero()) {
            CHECK_EQUAL_AT(a, prime_capacitor::sqrt_mod_prime(m127 - a, m127), std::optional<BigInteger>());
        }
    }
    CHECK_EQUAL(prime_capacitor::two_squares_of_prime(m127), (std::optional<std::pair<BigInteger, BigInteger>>()));
    CHECK(prime_capacitor::two_squares_of_prime(BigInteger(2)) == std::make_pair(one, one));
    for (std::size_t round = 0; round < 10; ++round) {
        BigInteger p = random_prime(random, 200);
        while ((p.words()[0] & 3u) != 1u) {
            p = prime_capacitor::next_prime(p);
        }
        const auto squares = prime_capacitor::two_squares_of_prime(p);
        CHECK_AT(p, squares && squares->first > squares->second && squares->second > BigInteger() &&
                        squares->first * squares->first + squares->second * squares->second == p);
    }
}

} // namespace

int main(int argc, char** argv) {
    return test_support::run("test-big-number-theory", argc, argv, [] {
        check_arguments();
        check_known_numbers();
        check_statuses();
        check_special_form_parts();
        check_built_numbers();
        check_shared_factors();
        check_single_searches();
        check_lambda_multiple();
        check_large_prime_helpers();
    });
}
