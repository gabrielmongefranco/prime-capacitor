/*
This file is part of Prime Capacitor
test-big-number-theory.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-27
Summary: Tests of the public number theory for large integers: the factoring
         driver with its options, its part statuses, and the certified
         orders a caller can supply, the p - 1, p + 1, and elliptic curve
         searches, Miller's method, and square roots and two squares modulo
         a large prime. Inputs are built from known primes, and every answer
         is checked by multiplying it back together.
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
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::CertifiedOrder;
using prime_capacitor::FactorOptions;
using prime_capacitor::FactorPart;
using prime_capacitor::PartStatus;
using test_support::RandomGenerator;

const BigInteger one{1};

/// A certified order, which claims that base has the order order at every
/// prime factor of the number being factored.
CertifiedOrder order_claim(BigInteger base, BigInteger order, std::vector<BigInteger> order_primes) {
    CertifiedOrder claim;
    claim.base = std::move(base);
    claim.order = std::move(order);
    claim.order_primes = std::move(order_primes);
    return claim;
}

/// True when the claim can still find a factor of value, which must not
/// happen for any part factor has finished with: if it could, a claim was
/// dropped somewhere instead of being asked again. Written with the public
/// functions only, so it shares no code with the library's own checks.
bool claim_can_still_split(const BigInteger& value, const CertifiedOrder& claim) {
    // The greatest common divisor of base^exponent - 1 and value, with the
    // subtraction done modulo value so it never goes negative and never
    // needs more bits than the value.
    const auto shared_factor = [&value](const BigInteger& base, const BigInteger& exponent) {
        const BigInteger residue = prime_capacitor::power_modulo(base, exponent, value);
        return prime_capacitor::gcd(residue.is_zero() ? value - one : residue - one, value);
    };
    const BigInteger whole = shared_factor(claim.base, claim.order);
    if (whole != value) {
        return whole > one;
    }
    for (const BigInteger& prime : claim.order_primes) {
        const BigInteger partial = shared_factor(claim.base, claim.order / prime);
        if (partial > one && partial < value) {
            return true;
        }
    }
    return false;
}

/// The same, from 64-bit values, for readable fixtures.
CertifiedOrder small_claim(std::uint64_t base, std::uint64_t order, const std::vector<std::uint64_t>& primes) {
    std::vector<BigInteger> order_primes;
    for (const std::uint64_t prime : primes) {
        order_primes.push_back(BigInteger(prime));
    }
    return order_claim(BigInteger(base), BigInteger(order), std::move(order_primes));
}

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

    // Certified orders are checked at the call, before any factoring, so a
    // malformed claim is reported even for an input that needs no work.
    const std::vector<CertifiedOrder> bad_claims = {
        small_claim(0, 12, {2, 3}),   // A base below 2 proves nothing.
        small_claim(1, 12, {2, 3}),   //
        small_claim(2, 0, {2}),       // An order below 2 says nothing about the factors.
        small_claim(2, 1, {2}),       //
        small_claim(2, 12, {}),       // No prime divisors listed.
        small_claim(2, 18, {9}),      // 9 is listed as a prime and is not one.
        small_claim(2, 9, {9}),       // The same, where the list looks complete.
        small_claim(2, 8, {8}),       //
        small_claim(2, 12, {13}),     // 13 does not divide 12.
        small_claim(2, 12, {3, 2}),   // Out of ascending order.
        small_claim(2, 12, {2, 2, 3}), // A repeat.
        small_claim(2, 12, {2})};     // Incomplete: 3 also divides 12.
    for (const CertifiedOrder& claim : bad_claims) {
        FactorOptions options;
        options.certified_orders = {claim};
        CHECK_EQUAL_AT(claim.order.to_decimal(),
                       exception_thrown_by([&options] { prime_capacitor::factor(BigInteger(10), options); }),
                       invalid);
    }
    FactorOptions too_many;
    too_many.certified_orders.assign(prime_capacitor::maximum_certified_orders + 1, small_claim(2, 12, {2, 3}));
    CHECK_EQUAL(exception_thrown_by([&too_many] { prime_capacitor::factor(BigInteger(10), too_many); }), invalid);
    FactorOptions the_most;
    the_most.certified_orders.assign(prime_capacitor::maximum_certified_orders, small_claim(2, 12, {2, 3}));
    CHECK_EQUAL(answer_text(prime_capacitor::factor(BigInteger(360), the_most)), std::string("2^3 3^2 5^1"));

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

/// The search runs its curves on several threads, and the factor it returns
/// must not depend on how many. These numbers need enough curves that the
/// batches really do run more than one at a time.
void check_search_threads() {
    const auto describe = [](const std::vector<FactorPart>& parts) {
        std::string text;
        for (const FactorPart& part : parts) {
            if (!text.empty()) {
                text += " ";
            }
            text += part.value.to_decimal() + "^" + std::to_string(part.exponent);
        }
        return text;
    };

    struct Case {
        BigInteger value;
        unsigned digits;
    };
    std::vector<Case> cases = {
        {next_prime(BigInteger::power_of_two(60) + BigInteger(12345)) *
             next_prime(BigInteger::power_of_two(61) + BigInteger(999)),
         20},

        // A square, so the perfect-power root runs before the search.
        {next_prime(BigInteger::power_of_two(63) + BigInteger(55)) *
             next_prime(BigInteger::power_of_two(63) + BigInteger(55)),
         20},
    };
    if (test_support::long_tier()) {
        cases.push_back({next_prime(BigInteger::power_of_two(72) + BigInteger(77)) *
                             next_prime(BigInteger::power_of_two(74) + BigInteger(31)),
                         25});
    }
    for (const Case& sample : cases) {
        FactorOptions options;
        options.search_digits = sample.digits;
        options.thread_count = 1;
        const std::string expected = describe(prime_capacitor::factor(sample.value, options));
        CHECK(!expected.empty());
        const std::vector<unsigned> counts = test_support::long_tier()
                                                 ? std::vector<unsigned>{2u, 3u, 4u, 8u, prime_capacitor::all_processors}
                                                 : std::vector<unsigned>{2u, 4u};
        for (const unsigned threads : counts) {
            options.thread_count = threads;
            CHECK_EQUAL(describe(prime_capacitor::factor(sample.value, options)), expected);
        }
    }

    if (!test_support::long_tier()) {
        return;
    }

    // Asking for every processor must really use them. The answer is the
    // same at every thread count by design, so time is the only thing that
    // shows whether the count was honoured, and a count resolved to 1 by
    // mistake looks exactly like one thread. This runs only where there are
    // at least four processors, and only in the long tier, so the margin it
    // asserts is far wider than the noise: one thread took about 17 seconds
    // on the machine this was written on and every processor about 6.5.
    if (std::thread::hardware_concurrency() >= 4) {
        FactorOptions timed;
        timed.search_digits = 25;
        const BigInteger hard = next_prime(BigInteger::power_of_two(72) + BigInteger(77)) *
                                next_prime(BigInteger::power_of_two(74) + BigInteger(31));

        timed.thread_count = 1;
        const auto one_start = std::chrono::steady_clock::now();
        const std::string one_answer = describe(prime_capacitor::factor(hard, timed));
        const double one_thread = std::chrono::duration<double>(std::chrono::steady_clock::now() - one_start).count();

        timed.thread_count = prime_capacitor::all_processors;
        const auto all_start = std::chrono::steady_clock::now();
        const std::string all_answer = describe(prime_capacitor::factor(hard, timed));
        const double every_processor =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - all_start).count();

        CHECK_EQUAL(all_answer, one_answer);
        CHECK(every_processor < one_thread * 0.75);
    }

    // A step whose second stage needs a large working set must still answer
    // the same way, however many threads the caller offers.
    FactorOptions wide;
    wide.search_digits = 30;
    wide.thread_count = 1;
    const BigInteger pair = next_prime(BigInteger::power_of_two(96) + BigInteger(61)) *
                            next_prime(BigInteger::power_of_two(97) + BigInteger(15));
    const std::string expected = describe(prime_capacitor::factor(pair, wide));
    wide.thread_count = 4;
    CHECK_EQUAL(describe(prime_capacitor::factor(pair, wide)), expected);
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

/// Certified orders, end to end through factor. Every fixture is built in
/// the test, and every answer is checked by multiplying it back together.
///
/// The claim for 2^1001 - 1 is that 2 has order 1,001 at every prime factor,
/// which holds for the part of 2^1001 - 1 left after the smaller numbers
/// 2^d - 1, for d dividing 1,001, are divided out. 1,001 is 7 * 11 * 13.
void check_certified_orders() {
    const BigInteger m1001 = mersenne(1001);
    const CertifiedOrder thousand_and_one =
        order_claim(BigInteger(2), BigInteger(1001), {BigInteger(7), BigInteger(11), BigInteger(13)});

    // With the search off, the claim splits a part that nothing else in the
    // library can reach: the remainder is 929 bits, far beyond the size the
    // elliptic curve search is set up for.
    FactorOptions no_search;
    no_search.search_digits = 0;
    FactorOptions no_search_claimed = no_search;
    no_search_claimed.certified_orders = {thousand_and_one};
    const std::vector<FactorPart> unsplit = prime_capacitor::factor(m1001, no_search);
    const std::vector<FactorPart> split = prime_capacitor::factor(m1001, no_search_claimed);
    CHECK(is_valid_answer(m1001, unsplit));
    CHECK(is_valid_answer(m1001, split));
    CHECK(split.size() > unsplit.size());
    CHECK(!split.empty() && !unsplit.empty() && split.back().value < unsplit.back().value);
    // The claim must be used up on every part that comes back. A part the
    // claim can still split means the claim was dropped on the way down
    // instead of being asked again.
    for (const FactorPart& part : split) {
        CHECK_AT(part.value.bit_length(), !claim_can_still_split(part.value, thousand_and_one));
    }
    CHECK(claim_can_still_split(unsplit.back().value, thousand_and_one));

    // The same input squared. The perfect-power step reduces it to the root
    // with exponent 2, and every part of a certified split must keep that
    // exponent.
    const std::vector<FactorPart> squared = prime_capacitor::factor(m1001 * m1001, no_search_claimed);
    CHECK(is_valid_answer(m1001 * m1001, squared));
    CHECK_EQUAL(squared.size(), split.size());
    for (std::size_t index = 0; index < squared.size(); ++index) {
        CHECK_EQUAL_AT(index, squared[index].exponent, 2u);
        if (index < split.size()) {
            CHECK_EQUAL_AT(index, squared[index].value, split[index].value);
        }
    }

    // A claim that is false for the input changes nothing: 3 does not have
    // order 97 at the prime factors of 2^1001 - 1.
    FactorOptions false_claim = no_search;
    false_claim.certified_orders = {order_claim(BigInteger(3), BigInteger(97), {BigInteger(97)})};
    CHECK_EQUAL(answer_text(prime_capacitor::factor(m1001, false_claim)), answer_text(unsplit));

    // 2^101 - 1 certifies as a whole, because every prime factor of it has
    // order 101 for base 2, but it is far above (101 + 1)^2, so nothing may
    // be concluded about primality and the answer must not move.
    const BigInteger m101 = mersenne(101);
    const std::vector<FactorPart> composite = prime_capacitor::factor(m101, no_search);
    CHECK_EQUAL(answer_text(composite), m101.to_decimal() + "^1c");
    FactorOptions certifies = no_search;
    certifies.certified_orders = {order_claim(BigInteger(2), BigInteger(101), {BigInteger(101)})};
    CHECK_EQUAL(answer_text(prime_capacitor::factor(m101, certifies)), answer_text(composite));

    // The same value with the order doubled. The check at the prime 2 gives
    // the whole part, which is the case the research note warns about with 91: a
    // greatest common divisor equal to the part certifies nothing and splits
    // nothing.
    FactorOptions whole_part = no_search;
    whole_part.certified_orders =
        {order_claim(BigInteger(2), BigInteger(202), {BigInteger(2), BigInteger(101)})};
    CHECK_EQUAL(answer_text(prime_capacitor::factor(m101, whole_part)), answer_text(composite));

    // The square bound, at the tightest size it can fire. q is prime and
    // p = q^2 + q + 1 is prime, so p is at least q^2 and below (q + 1)^2: a
    // bound of F^2 would miss it and the right bound of (F + 1)^2 catches
    // it. The base has order exactly q modulo p, because its q-th power is 1
    // and it is not 1 itself.
    RandomGenerator random(0x5eed0105);
    BigInteger q = random_prime(random, 81);
    BigInteger p = q * q + q + one;
    while (!prime_capacitor::is_prime(p)) {
        q = prime_capacitor::next_prime(q);
        p = q * q + q + one;
    }
    BigInteger base;
    for (std::uint64_t seed = 2;; ++seed) {
        base = prime_capacitor::power_modulo(BigInteger(seed), q + one, p);
        if (base != one) {
            break;
        }
    }
    CHECK(p >= q * q && p < (q + one) * (q + one));
    // With no proof allowed and no search, the ordinary path can only say
    // unknown, so a prime answer can come from the certified order alone.
    FactorOptions no_proof;
    no_proof.search_digits = 0;
    no_proof.maximum_proof_bits = 0;
    CHECK_EQUAL(answer_text(prime_capacitor::factor(p, no_proof)), p.to_decimal() + "^1u");
    FactorOptions proven = no_proof;
    proven.certified_orders = {order_claim(base, q, {q})};
    CHECK_EQUAL(answer_text(prime_capacitor::factor(p, proven)), p.to_decimal() + "^1");

    // A composite that certifies with the same order: two primes 2 * k * q + 1
    // whose shared base has order q modulo each of them, so it has order q
    // modulo the product. The pair is built twice below, from different
    // starting steps, so this does the work once.
    struct SharedOrderPair {
        BigInteger first;
        BigInteger second;
        BigInteger base;
        BigInteger product;
    };
    const auto pair_with_shared_order = [&q](const BigInteger& from) {
        SharedOrderPair pair;
        BigInteger first_step;
        BigInteger second_step;
        for (BigInteger step = from; pair.second.is_zero(); step = step + one) {
            const BigInteger candidate = q * step * 2 + one;
            if (!prime_capacitor::is_prime(candidate)) {
                continue;
            }
            if (pair.first.is_zero()) {
                pair.first = candidate;
                first_step = step;
            } else {
                pair.second = candidate;
                second_step = step;
            }
        }
        BigInteger first_base;
        for (std::uint64_t seed = 2;; ++seed) {
            first_base = prime_capacitor::power_modulo(BigInteger(seed), first_step * 2, pair.first);
            if (first_base != one) {
                break;
            }
        }
        BigInteger second_base;
        for (std::uint64_t seed = 2;; ++seed) {
            second_base = prime_capacitor::power_modulo(BigInteger(seed), second_step * 2, pair.second);
            if (second_base != one) {
                break;
            }
        }
        // The Chinese remainder theorem joins the two bases into one base
        // that has order q modulo the product.
        const std::optional<BigInteger> inverse =
            prime_capacitor::inverse_modulo(pair.first % pair.second, pair.second);
        CHECK(inverse.has_value());
        pair.base = first_base
                    + pair.first * ((second_base + pair.second - first_base % pair.second) % pair.second * *inverse
                                    % pair.second);
        pair.product = pair.first * pair.second;
        return pair;
    };

    // The two steps are small, so the product is far below the cube of q,
    // and the cube bound must take it apart.
    const SharedOrderPair close_pair = pair_with_shared_order(one);
    const BigInteger& first_prime = close_pair.first;
    const BigInteger& second_prime = close_pair.second;
    const BigInteger& shared_base = close_pair.base;
    const BigInteger& product = close_pair.product;
    // The claim really does pass for the product: these are the two
    // conditions the worker checks.
    CHECK(prime_capacitor::power_modulo(shared_base, q, product) == one);
    CHECK(prime_capacitor::gcd(shared_base - one, product) == one);
    CHECK(product > (q + one) * (q + one));
    CHECK(product / q / q < q);
    const std::vector<FactorPart> unhelped = prime_capacitor::factor(product, no_proof);
    FactorOptions above_bound = no_proof;
    above_bound.certified_orders = {order_claim(shared_base, q, {q})};
    // Without the claim nothing here can reach the factors: the search is
    // off and no proof is allowed. With it, the cube bound names both of
    // them and proves each one prime on the way.
    CHECK(!unhelped.empty() && unhelped[0].status != PartStatus::prime);
    CHECK_EQUAL(answer_text(prime_capacitor::factor(product, above_bound)),
                first_prime.to_decimal() + "^1 " + second_prime.to_decimal() + "^1");

    // The other half of the cube bound: a prime between the square and the
    // cube of the order. The square bound cannot reach it and no proof is
    // allowed, so the claim is the only thing that can settle it, and the
    // answer it gives is primality rather than a split.
    BigInteger between;
    for (BigInteger step = q + one;; step = step + one) {
        const BigInteger candidate = q * step + one;
        if (candidate > (q + one) * (q + one) && prime_capacitor::is_prime(candidate)) {
            between = candidate;
            break;
        }
    }
    BigInteger between_base;
    for (std::uint64_t seed = 2;; ++seed) {
        between_base = prime_capacitor::power_modulo(BigInteger(seed), (between - one) / q, between);
        if (between_base != one) {
            break;
        }
    }
    CHECK(between > (q + one) * (q + one));
    CHECK(between / q / q < q);
    CHECK_EQUAL(answer_text(prime_capacitor::factor(between, no_proof)), between.to_decimal() + "^1u");
    FactorOptions between_claimed = no_proof;
    between_claimed.certified_orders = {order_claim(between_base, q, {q})};
    CHECK_EQUAL(answer_text(prime_capacitor::factor(between, between_claimed)), between.to_decimal() + "^1");

    // Above the cube of the order neither bound decides anything, but the
    // order still says which factor sums are possible, and Fermat's method
    // walks only those. This pair is built from steps near q, so the product
    // is far above the cube of q, and the two primes are close enough that
    // the first sum worth testing is their own. Each factor then lands below
    // the cube of q and is proven prime by the bound above, so the two parts
    // come back named and settled.
    const SharedOrderPair far_pair = pair_with_shared_order(q);
    CHECK(far_pair.product / q / q >= q);
    CHECK(far_pair.first / q / q < q && far_pair.first > (q + one) * (q + one));
    CHECK(prime_capacitor::power_modulo(far_pair.base, q, far_pair.product) == one);
    CHECK(prime_capacitor::gcd(far_pair.base - one, far_pair.product) == one);
    // Without the claim the library knows the product is composite, because
    // it fails the test to base 2, but nothing can name a factor of it.
    CHECK_EQUAL(answer_text(prime_capacitor::factor(far_pair.product, no_proof)),
                far_pair.product.to_decimal() + "^1c");
    FactorOptions far_claimed = no_proof;
    far_claimed.certified_orders = {order_claim(far_pair.base, q, {q})};
    CHECK_EQUAL(answer_text(prime_capacitor::factor(far_pair.product, far_claimed)),
                far_pair.first.to_decimal() + "^1 " + far_pair.second.to_decimal() + "^1");

    // The order 2 holds for every odd number, with the base one less than
    // it: that base squared is 1, and the base less 1 shares no factor with
    // an odd number. It is the weakest claim there is, and it is enough to
    // turn the step above into a bounded search for two factors that lie
    // close together. Two neighbouring primes of 256 bits are the case
    // nothing else here can reach.
    const BigInteger near_first = random_prime(random, 256);
    const BigInteger near_second = prime_capacitor::next_prime(near_first);
    const BigInteger near_product = near_first * near_second;
    FactorOptions weakest = no_proof;
    weakest.certified_orders = {order_claim(near_product - one, BigInteger(2), {BigInteger(2)})};
    CHECK_EQUAL(answer_text(prime_capacitor::factor(near_product, no_proof)),
                near_product.to_decimal() + "^1c");
    CHECK_EQUAL(answer_text(prime_capacitor::factor(near_product, weakest)),
                near_first.to_decimal() + "^1u " + near_second.to_decimal() + "^1u");

    // A part that is a perfect square never reaches the cube bound, because
    // the step before it writes the part as a power. That is what lets the
    // cube bound treat two equal factors as a defect in itself.
    CHECK_EQUAL(answer_text(prime_capacitor::factor(between * between, between_claimed)),
                between.to_decimal() + "^2");

    // The default path must not move when a claim has nothing to do with the
    // input. These are fixtures the file already factors.
    FactorOptions irrelevant;
    irrelevant.certified_orders = {small_claim(5, 12, {2, 3})};
    const std::vector<BigInteger> sweep = {BigInteger(360), mersenne(67), mersenne(67) * 243,
                                           BigInteger::power_of_two(128) + 1, mersenne(127)};
    for (const BigInteger& n : sweep) {
        CHECK_EQUAL_AT(n, answer_text(prime_capacitor::factor(n, irrelevant)),
                       answer_text(prime_capacitor::factor(n)));
    }

    // The full default search over 2^1001 - 1 takes seconds, so it runs in
    // the long tier. The claim finds the same factors the search finds, and
    // the answer must be identical either way.
    if (test_support::long_tier()) {
        FactorOptions searched_claim;
        searched_claim.certified_orders = {thousand_and_one};
        CHECK_EQUAL(answer_text(prime_capacitor::factor(m1001, searched_claim)),
                    answer_text(prime_capacitor::factor(m1001)));
    }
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
        check_search_threads();
        check_lambda_multiple();
        check_certified_orders();
        check_large_prime_helpers();
    });
}
