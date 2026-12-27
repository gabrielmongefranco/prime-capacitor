/*
This file is part of Prime Capacitor
test-certified-order.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-26
Last Modified: 2026-12-27
Summary: Tests of the internal certified-order checks: the shape and
         completeness checks that refuse a malformed claim, and the check of
         one claim against one value, over the worked examples of the
         research note, the splits it must find, and the cases where a
         greatest common divisor is the whole value and nothing may be
         concluded.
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

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"

#include "certified-order.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::CertifiedOrder;
using prime_capacitor::detail::OrderCheckResult;
using prime_capacitor::detail::OrderOutcome;

const BigInteger one{1};

/// A claim built from 64-bit values, for readable fixtures.
CertifiedOrder claim_of(std::uint64_t base, std::uint64_t order, const std::vector<std::uint64_t>& primes) {
    CertifiedOrder claim;
    claim.base = BigInteger(base);
    claim.order = BigInteger(order);
    for (const std::uint64_t prime : primes) {
        claim.order_primes.push_back(BigInteger(prime));
    }
    return claim;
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

/// The outcome as a word, so a failing check names what it found.
std::string outcome_text(const OrderCheckResult& result) {
    switch (result.outcome) {
    case OrderOutcome::certified:
        return "certified";
    case OrderOutcome::split:
        return "split " + result.split_factor.to_decimal();
    case OrderOutcome::uncertified:
        break;
    }
    return result.claim_is_dead ? "uncertified and dead" : "uncertified";
}

std::string checked(std::uint64_t value, const CertifiedOrder& claim) {
    return outcome_text(prime_capacitor::detail::check_certified_order(BigInteger(value), claim));
}

// ### Checks ###

/// The worked examples of docs/research-notes/factor-orders-and-power-forms.md,
/// which are all below 2^64 and so never reach the factoring worker.
void check_worked_examples() {
    // 4,033 is Phi_12(8). Base 8 has order 12 at both 37 and 109.
    CHECK_EQUAL(checked(4033, claim_of(8, 12, {2, 3})), std::string("certified"));
    // 3,277 is Phi_28(2), the note's second example.
    CHECK_EQUAL(checked(3277, claim_of(2, 28, {2, 7})), std::string("certified"));
    // A single prime divisor, where order / l is 1 and the check becomes the
    // greatest common divisor of base - 1 and the value.
    CHECK_EQUAL(checked(2047, claim_of(2, 11, {11})), std::string("certified"));

    // The case the note warns about: 2 has order 12 modulo 91 as a whole,
    // but only order 3 at the prime 7. The check at l = 2 exposes the split
    // instead of certifying anything.
    CHECK_EQUAL(checked(91, claim_of(2, 12, {2, 3})), std::string("split 7"));
    // The same claim against the factor 7 itself: the greatest common
    // divisor is the whole value, so nothing is proven and the claim is dead
    // for 7 and for every divisor of 7.
    CHECK_EQUAL(checked(7, claim_of(2, 12, {2, 3})), std::string("uncertified and dead"));
    // 13 is the other factor of 91, where base 2 does have order 12.
    CHECK_EQUAL(checked(13, claim_of(2, 12, {2, 3})), std::string("certified"));

    // 2^5 - 1 is 31, which shares no factor with 9, so the first check gives
    // 1. No divisor of 9 divides 31 either, so the claim is dead rather than
    // merely unproven.
    CHECK_EQUAL(checked(9, claim_of(2, 5, {5})), std::string("uncertified and dead"));
}

/// Values for which the claim is false, and the splits that fall out of it.
void check_failed_and_split() {
    // Base 8 has order 12 at every prime factor of 4,033 but order 10 at 11,
    // so the very first check fails on 4,033 * 11 and splits off 4,033.
    CHECK_EQUAL(checked(4033 * 11, claim_of(8, 12, {2, 3})), std::string("split 4033"));
    // 3 has order 5 modulo 11 and order 30 modulo 31, so the first check
    // fails on the product and splits off 11.
    CHECK_EQUAL(checked(11 * 31, claim_of(3, 5, {5})), std::string("split 11"));
    // A claim with nothing to say about the value: 2^3 is 7 modulo 97, and
    // the greatest common divisor of 6 and 97 is 1. Nothing is proven, and
    // the claim is dead for this value, because 97 is the only divisor
    // above 1 and it does not divide 2^3 - 1 either.
    CHECK_EQUAL(checked(97, claim_of(2, 3, {3})), std::string("uncertified and dead"));
    // A base that is 1 modulo the value passes the first check and then
    // fails every later one with the whole value, so it is dead.
    CHECK_EQUAL(checked(97, claim_of(98, 6, {2, 3})), std::string("uncertified and dead"));
    // A base that the value divides: every power is 0, so the first check
    // fails with the greatest common divisor 1, and no divisor of the value
    // can do better, because the base is 0 modulo each of them too.
    CHECK_EQUAL(checked(97, claim_of(97 * 2, 6, {2, 3})), std::string("uncertified and dead"));
}

/// Claims whose shape is wrong. Each must be refused before any factoring
/// starts, with a message that ends in a full stop.
void check_refused_claims() {
    const std::string invalid = "std::invalid_argument";
    const auto refuse = [&invalid](const CertifiedOrder& claim) {
        CHECK_EQUAL(exception_thrown_by([&claim] { prime_capacitor::detail::validate_certified_order(claim, 1); }),
                    invalid);
    };

    refuse(claim_of(0, 12, {2, 3}));
    refuse(claim_of(1, 12, {2, 3}));
    refuse(claim_of(2, 0, {2}));
    refuse(claim_of(2, 1, {2}));
    refuse(claim_of(2, 12, {}));
    // 9 is listed as a prime divisor of 18, and it is not prime.
    refuse(claim_of(2, 18, {9}));
    // The same mistake where the list would otherwise look complete: 9
    // divides 9 exactly and leaves 1, so only the primality check catches
    // it. Accepting it would run the check at 9 instead of at 3, and a base
    // of true order 3 would pass.
    refuse(claim_of(2, 9, {9}));
    refuse(claim_of(2, 8, {8}));
    refuse(claim_of(2, 25, {25}));
    // A listed number that does not divide the order.
    refuse(claim_of(2, 12, {2, 3, 5}));
    refuse(claim_of(2, 12, {13}));
    // Out of order, and a repeat.
    refuse(claim_of(2, 12, {3, 2}));
    refuse(claim_of(2, 12, {2, 2, 3}));

    // The case that matters most: a list that is complete for nothing but
    // the primes it names. The order 12 also has the prime divisor 3, and
    // leaving it out would let a base of true order 4 pass the check.
    refuse(claim_of(2, 12, {2}));
    CHECK_EQUAL(checked(4033, claim_of(8, 12, {2})), std::string("certified"));
    // With 3 restored, the same value still certifies, because base 8 really
    // does have order 12 there. The refusal above is what stops a caller
    // from reaching the shortened check with a base of order 4.
    CHECK_EQUAL(checked(4033, claim_of(8, 12, {2, 3})), std::string("certified"));

    // A base or order larger than the library can prove about is refused
    // rather than passed to is_prime.
    CertifiedOrder huge_order;
    huge_order.base = BigInteger(2);
    huge_order.order = BigInteger::power_of_two(prime_capacitor::maximum_big_integer_bits);
    huge_order.order_primes = {BigInteger(2)};
    CHECK_EQUAL(exception_thrown_by([&huge_order] {
                    prime_capacitor::detail::validate_certified_order(huge_order, 1);
                }),
                invalid);
    CertifiedOrder huge_base = claim_of(2, 12, {2, 3});
    huge_base.base = BigInteger::power_of_two(prime_capacitor::maximum_big_integer_bits);
    CHECK_EQUAL(exception_thrown_by([&huge_base] {
                    prime_capacitor::detail::validate_certified_order(huge_base, 1);
                }),
                invalid);

    // Claims that must be accepted, including an order whose prime divisors
    // are repeated inside it and a large prime divisor.
    const std::vector<CertifiedOrder> accepted = {claim_of(2, 12, {2, 3}), claim_of(2, 1024, {2}),
                                                  claim_of(3, 1001, {7, 11, 13}),
                                                  claim_of(2, 2147483647, {2147483647})};
    for (const CertifiedOrder& claim : accepted) {
        CHECK_EQUAL_AT(claim.order.to_decimal(),
                       exception_thrown_by([&claim] { prime_capacitor::detail::validate_certified_order(claim, 1); }),
                       std::string("no exception"));
    }
}

/// A value above 2^64 built so that the answer is known in advance: the
/// Mersenne number 2^101 - 1, every prime factor of which has order 101 for
/// base 2, and which therefore certifies as a whole.
void check_large_value() {
    const BigInteger m101 = BigInteger::power_of_two(101) - 1;
    const OrderCheckResult certified =
        prime_capacitor::detail::check_certified_order(m101, claim_of(2, 101, {101}));
    CHECK_EQUAL(outcome_text(certified), std::string("certified"));

    // With the order doubled, the check at the prime 2 gives the whole
    // value, because 2^101 - 1 divides itself. Nothing is proven, and the
    // claim is dead for every divisor as well.
    const OrderCheckResult dead =
        prime_capacitor::detail::check_certified_order(m101, claim_of(2, 202, {2, 101}));
    CHECK_EQUAL(outcome_text(dead), std::string("uncertified and dead"));

    // A claim that is simply false for this value proves nothing. Base 3
    // raised to 97 shares no factor with 2^101 - 1, so no divisor of it can
    // pass the first check either and the claim is dead.
    const OrderCheckResult wrong = prime_capacitor::detail::check_certified_order(m101, claim_of(3, 97, {97}));
    CHECK_EQUAL(wrong.outcome, OrderOutcome::uncertified);
    CHECK(wrong.claim_is_dead);

    // A value at the capacity of BigInteger. The first check shifts the
    // remainder of base^order down by one, which must not need a bit more
    // than the value itself: 81 - 1 shares the factor 5 with this value, so
    // the answer is a split rather than an exception.
    const BigInteger capacity_value =
        BigInteger::from_words(std::vector<std::uint64_t>(prime_capacitor::big_integer_capacity_bits / 64, ~0ULL));
    const OrderCheckResult at_capacity =
        prime_capacitor::detail::check_certified_order(capacity_value, claim_of(3, 4, {2}));
    CHECK_EQUAL(outcome_text(at_capacity), std::string("split 5"));

    // Every split the check returns really divides the value. 2^202 - 1 is
    // divisible by 2^101 - 1 and by much else, so the claim of order 101
    // splits it.
    const BigInteger m202 = BigInteger::power_of_two(202) - 1;
    const OrderCheckResult split = prime_capacitor::detail::check_certified_order(m202, claim_of(2, 101, {101}));
    CHECK_EQUAL(split.outcome, OrderOutcome::split);
    CHECK(split.split_factor > one && split.split_factor < m202 &&
          (m202 % split.split_factor).is_zero());
}

/// The cube-bound answer as a word, so a failing check names what it found.
std::string cube_text(const prime_capacitor::detail::CubeBoundResult& result) {
    switch (result.outcome) {
    case prime_capacitor::detail::CubeOutcome::prime:
        return "prime";
    case prime_capacitor::detail::CubeOutcome::split:
        return "split " + result.first_factor.to_decimal() + " " + result.second_factor.to_decimal();
    case prime_capacitor::detail::CubeOutcome::undecided:
        break;
    }
    return "undecided";
}

/// The cube-bound answer for two 64-bit values, for readable fixtures.
std::string cube_of(std::uint64_t value, std::uint64_t order) {
    return cube_text(prime_capacitor::detail::decide_below_cube_bound(BigInteger(value), BigInteger(order)));
}

/// The prime factors of a value below 2^32, with repeats, found by trial
/// division. The test needs its own factoring so that it never asks the
/// library to confirm the library.
std::vector<std::uint64_t> factors_by_division(std::uint64_t value) {
    std::vector<std::uint64_t> factors;
    for (std::uint64_t divisor = 2; divisor * divisor <= value; ++divisor) {
        while (value % divisor == 0) {
            factors.push_back(divisor);
            value /= divisor;
        }
    }
    if (value > 1) {
        factors.push_back(value);
    }
    return factors;
}

void check_cube_bound() {
    // The worked example of the research note. 3277 is Phi_28(2), every
    // prime factor is 1 modulo 28, and 3277 is above 29^2 and below 28^3,
    // so the square bound cannot reach it and this one can.
    CHECK_EQUAL(cube_of(3277, 28), std::string("split 29 113"));
    CHECK(3277U > 29U * 29U && 3277U < 28U * 28U * 28U);

    // A prime in the same range gets the other answer.
    CHECK_EQUAL(cube_of(1709, 28), std::string("prime"));

    // Nothing is decided outside the conditions of the test: an order below
    // 2, a value that is not 1 modulo the order, and a value at or above the
    // cube. 21953 is 28^3 exactly, and it is 1 modulo 28.
    CHECK_EQUAL(cube_of(3277, 1), std::string("undecided"));
    CHECK_EQUAL(cube_of(3277, 0), std::string("undecided"));
    CHECK_EQUAL(cube_of(3276, 28), std::string("undecided"));
    CHECK_EQUAL(cube_of(21953, 28), std::string("undecided"));
    CHECK_EQUAL((21953U - 1U) % 28U, 0U);
    CHECK_EQUAL(cube_of(21952 + 29, 28), std::string("undecided"));

    // An order so large that the test's own arithmetic would not fit is
    // left alone rather than attempted.
    const BigInteger huge_order = BigInteger::power_of_two(prime_capacitor::big_integer_capacity_bits / 2);
    CHECK_EQUAL(cube_text(prime_capacitor::detail::decide_below_cube_bound(BigInteger(3277), huge_order)),
                std::string("undecided"));

    // The largest order the test will still work on, with a value near the
    // capacity of BigInteger. The two factors always multiply back to the
    // value by algebra, so this is a check that the arithmetic around them
    // stays in range at that size, not a check of the division itself.
    const BigInteger largest_order = BigInteger::power_of_two(prime_capacitor::big_integer_capacity_bits / 2 - 2);
    CHECK_EQUAL(largest_order.bit_length() * 2 + 2, prime_capacitor::big_integer_capacity_bits);
    const BigInteger wide_first = one + largest_order;
    const BigInteger wide_second = one + largest_order + largest_order;
    CHECK_EQUAL(cube_text(prime_capacitor::detail::decide_below_cube_bound(wide_first * wide_second, largest_order)),
                "split " + wide_first.to_decimal() + " " + wide_second.to_decimal());
    // A value of the same size with no such pair, where the smaller root
    // would be 0 and so names no prime factor.
    CHECK_EQUAL(cube_text(prime_capacitor::detail::decide_below_cube_bound(one + largest_order * BigInteger(5),
                                                                          largest_order)),
                std::string("prime"));

    // Every value the test may be asked about, for every small order, must
    // get the true answer. A value counts only when every one of its prime
    // factors is 1 modulo the order, which is what the caller proves before
    // calling. The sweep covers both halves: the splits and the primes.
    unsigned long long considered = 0;
    unsigned long long splits = 0;
    unsigned long long primes = 0;
    for (std::uint64_t order = 2; order <= 60; ++order) {
        const std::uint64_t cube = order * order * order;
        for (std::uint64_t value = order + 1; value < cube; value += order) {
            const std::vector<std::uint64_t> factors = factors_by_division(value);
            bool every_factor_fits = true;
            for (const std::uint64_t factor : factors) {
                every_factor_fits = every_factor_fits && factor % order == 1;
            }
            if (!every_factor_fits) {
                continue;
            }
            ++considered;
            const std::string expected =
                factors.size() == 1
                    ? std::string("prime")
                    : "split " + std::to_string(factors.front()) + " " + std::to_string(factors.back());
            // Only one or two prime factors can fit below the cube, so a
            // value with more of them would break the test's own premise.
            CHECK_AT(value, factors.size() <= 2);
            CHECK_EQUAL_AT(value, cube_of(value, order), expected);
            if (factors.size() == 1) {
                ++primes;
            } else {
                ++splits;
            }
        }
    }
    // The exact counts, so that a change which quietly narrows the sweep
    // shows up as a failure rather than as a smaller silent run.
    CHECK_EQUAL(considered, splits + primes);
    CHECK_EQUAL(primes, 14148U);
    CHECK_EQUAL(splits, 437U);
}

/// The Fermat answer as a word, so a failing check names what it found.
std::string fermat_text(const std::optional<BigInteger>& found) {
    return found ? "split " + found->to_decimal() : "nothing";
}

/// The Fermat answer for 64-bit values, for readable fixtures.
std::string fermat_of(std::uint64_t value, std::uint64_t order, std::uint64_t step_limit) {
    return fermat_text(prime_capacitor::detail::fermat_split_with_order(BigInteger(value), BigInteger(order),
                                                                        step_limit));
}

/// How many values of x an ordinary Fermat search, stepping by 1 from the
/// square root, tests before it splits the value. The control the strided
/// search is measured against.
std::uint64_t plain_fermat_steps(std::uint64_t value) {
    std::uint64_t x = 0;
    while (x * x < value) {
        ++x;
    }
    for (std::uint64_t steps = 1;; ++steps, ++x) {
        const std::uint64_t difference = x * x - value;
        std::uint64_t root = 0;
        while (root * root < difference) {
            ++root;
        }
        if (root * root == difference && x - root > 1) {
            return steps;
        }
    }
}

void check_fermat_stride() {
    // The worked example of the research note. 4,033 is Phi_12(8), so every
    // prime factor is 1 modulo 12. The first sum worth testing is 146, and
    // it works at once, so one step is enough.
    CHECK_EQUAL(fermat_of(4033, 12, 1), std::string("split 37"));
    CHECK_EQUAL(fermat_of(4033, 12, 64), std::string("split 37"));

    // The control the research note names: an ordinary search from the
    // square root tests ten values of x on 4,033, and the order cuts that to
    // one. On 3,277 the saving is larger still, fourteen against one.
    CHECK_EQUAL(plain_fermat_steps(4033), 10U);
    CHECK_EQUAL(plain_fermat_steps(3277), 14U);

    // Nothing is tested at all outside the conditions: an even value, an
    // order below 2, and a step limit of 0.
    CHECK_EQUAL(fermat_of(4032, 12, 64), std::string("nothing"));
    CHECK_EQUAL(fermat_of(4033, 1, 64), std::string("nothing"));
    CHECK_EQUAL(fermat_of(4033, 0, 64), std::string("nothing"));
    CHECK_EQUAL(fermat_of(4033, 12, 0), std::string("nothing"));

    // An order so large that its square would not fit is refused.
    const BigInteger huge_order = BigInteger::power_of_two(prime_capacitor::big_integer_capacity_bits / 2);
    CHECK_EQUAL(fermat_text(prime_capacitor::detail::fermat_split_with_order(BigInteger(4033), huge_order, 64)),
                std::string("nothing"));

    // Two equal factors are allowed, which issue 96 asked for. The square
    // root of the value is itself the first x worth testing, and the
    // difference it leaves is 0.
    CHECK_EQUAL(fermat_of(37U * 37U, 12, 1), std::string("split 37"));
    CHECK_EQUAL(fermat_of(113U * 113U, 28, 1), std::string("split 113"));

    // A prime is never split, however many steps it is given.
    CHECK_EQUAL(fermat_of(4051, 2, 500), std::string("nothing"));

    // An order whose square fits, but which carries the first sum past the
    // value on a small one. The search stops there rather than running on.
    const BigInteger wide_order = BigInteger::power_of_two(prime_capacitor::big_integer_capacity_bits / 4);
    CHECK_EQUAL(wide_order.bit_length() * 2 + 2 <= prime_capacitor::big_integer_capacity_bits, true);
    CHECK_EQUAL(fermat_text(prime_capacitor::detail::fermat_split_with_order(BigInteger(4033), wide_order, 4)),
                std::string("nothing"));

    // The other stop: a value above half the capacity with an order large
    // enough that the first sum in the progression is far above twice the
    // square root, yet still below the value. Squaring half of that sum
    // would need more bits than a BigInteger holds, so the search must stop
    // there. Without that stop this call throws.
    const BigInteger half_capacity_value = BigInteger::power_of_two(1500000) - one;
    const BigInteger half_capacity_order = BigInteger::power_of_two(600000);
    CHECK_EQUAL(half_capacity_order.bit_length() * 2 + 2 <= prime_capacitor::big_integer_capacity_bits, true);
    CHECK_EQUAL(fermat_text(prime_capacitor::detail::fermat_split_with_order(half_capacity_value,
                                                                             half_capacity_order, 4)),
                std::string("nothing"));

    // Here the only sum in the progression is 3,234, which is the value plus
    // 1: the trivial split of 1 times the value, which names no factor. The
    // next sum is past that, so the search stops rather than running out its
    // steps. The order 56 is false for 3,233 = 53 * 61, which is how a
    // progression this sparse comes about.
    CHECK_EQUAL(fermat_of(3233, 56, 64), std::string("nothing"));

    // An odd order, where the step is twice the square so that only even
    // sums are tested. 3,277 is Phi_28(2) = 29 * 113, and 29 and 113 are
    // both 1 modulo 7, so the order 7 holds and its square is odd.
    CHECK_EQUAL(fermat_of(3277, 7, 64), std::string("split 29"));
    CHECK_EQUAL(fermat_of(3277, 28, 64), std::string("split 29"));

    // Every factor the search returns must divide the value, and it must
    // find a close pair within a few steps whenever the order is right. The
    // pairs are built so that both primes are 1 modulo the order.
    unsigned long long found = 0;
    for (std::uint64_t order = 2; order <= 40; ++order) {
        for (std::uint64_t first_step = 1; first_step <= 30; ++first_step) {
            const std::uint64_t first = 1 + order * first_step;
            if (!prime_capacitor::is_prime(first)) {
                continue;
            }
            for (std::uint64_t second_step = first_step; second_step <= first_step + 6; ++second_step) {
                const std::uint64_t second = 1 + order * second_step;
                if (first == second || !prime_capacitor::is_prime(second)) {
                    continue;
                }
                const std::uint64_t product = first * second;
                if ((product & 1U) == 0U) {
                    continue;
                }
                const std::optional<BigInteger> split = prime_capacitor::detail::fermat_split_with_order(
                    BigInteger(product), BigInteger(order), 64);
                CHECK_AT(product, split.has_value());
                if (split) {
                    ++found;
                    CHECK_EQUAL_AT(product, split->to_decimal(), BigInteger(first).to_decimal());
                }
            }
        }
    }
    CHECK_EQUAL(found, 775U);
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-certified-order", argument_count, arguments, [] {
        check_worked_examples();
        check_failed_and_split();
        check_refused_claims();
        check_large_value();
        check_cube_bound();
        check_fermat_stride();
    });
}
