/*
This file is part of Prime Capacitor
certified-order.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-26
Last Modified: 2026-12-27
Summary: Internal checks for the certified orders that the factoring driver
         accepts: the shape and completeness checks that a claim must pass
         before any factoring starts, the check of one claim against one
         part, which either proves the order, splits the part, or leaves the
         claim unproven, and the two things a proved order then allows: one
         square root that decides a part below the cube of the order, and a
         Fermat search that tests only the factor sums the order allows.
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
#include <stdexcept>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"

#include "certified-order.hpp"
#include "square-filter.hpp"

namespace prime_capacitor::detail {
namespace {

const BigInteger one{1};
const BigInteger two{2};

/// The greatest common divisor of base^exponent - 1 and value, for a value
/// of at least 2.
///
/// BigInteger holds natural numbers only, so the subtraction is done modulo
/// the value: the residue r of base^exponent stands for r - 1, which is
/// r - 1 when r is at least 1 and value - 1 when r is 0. Neither form ever
/// goes negative, and neither is larger than the value, so a value at the
/// capacity of BigInteger is handled like any other. A residue of 1 gives 0,
/// and the greatest common divisor of 0 and the value is the value itself,
/// which is the right answer: the value divides base^exponent - 1 exactly.
BigInteger gcd_of_power_minus_one(const BigInteger& base, const BigInteger& exponent, const BigInteger& value) {
    const BigInteger residue = power_modulo(base, exponent, value);
    const BigInteger shifted = residue.is_zero() ? value - one : residue - one;
    return gcd(shifted, value);
}

} // namespace

void validate_certified_order(const CertifiedOrder& claim, const unsigned thread_count) {
    if (claim.base < two) {
        throw std::invalid_argument("The base of a certified order is below 2. Bases 0 and 1 prove nothing, so "
                                    "pass a base of at least 2.");
    }
    if (claim.base.bit_length() > maximum_big_integer_bits) {
        throw std::invalid_argument("The base of a certified order has more than 131,072 bits, the largest the "
                                    "library accepts. Pass a smaller base.");
    }
    if (claim.order < two) {
        throw std::invalid_argument("The order of a certified order is below 2. An order of 0 or 1 says nothing "
                                    "about the prime factors, so pass an order of at least 2.");
    }
    if (claim.order.bit_length() > maximum_big_integer_bits) {
        throw std::invalid_argument("The order of a certified order has more than 131,072 bits, the largest that "
                                    "is_prime accepts for its prime divisors. Pass a smaller order.");
    }
    if (claim.order_primes.empty()) {
        throw std::invalid_argument("A certified order lists no prime divisors of its order. List every distinct "
                                    "prime divisor, in ascending order.");
    }

    // Each listed number must divide the order, must be prime, and the list
    // must be strictly ascending, which also rules out repeats. Divisibility
    // is checked before primality so that is_prime never sees a number
    // larger than the order, whose size is already capped above.
    for (std::size_t index = 0; index < claim.order_primes.size(); ++index) {
        const BigInteger& prime = claim.order_primes[index];
        if (index > 0 && claim.order_primes[index - 1] >= prime) {
            throw std::invalid_argument("The prime divisors of a certified order are not in ascending order, or "
                                        "one of them is listed twice. List each distinct prime once, in "
                                        "ascending order.");
        }
        if (prime < two) {
            throw std::invalid_argument("A number listed as a prime divisor of a certified order is below 2, so "
                                        "it is not prime. List only the prime divisors of the order.");
        }
        if (prime > claim.order || !(claim.order % prime).is_zero()) {
            throw std::invalid_argument("A number listed as a prime divisor of a certified order does not divide "
                                        "the order. List only the prime divisors of the order.");
        }
        if (!is_prime(prime, Mode::standard, thread_count)) {
            throw std::invalid_argument("A number listed as a prime divisor of a certified order is not prime. "
                                        "List only the prime divisors of the order.");
        }
    }

    // Completeness, which is the check the exactness of the whole feature
    // rests on. A missing prime divisor would leave one of the checks in
    // check_certified_order unrun, and a base of a smaller true order would
    // then pass, making the conclusion false. Dividing the order by the
    // listed primes until nothing is left proves the list complete, so the
    // caller is never taken at their word.
    BigInteger rest = claim.order;
    for (const BigInteger& prime : claim.order_primes) {
        while ((rest % prime).is_zero()) {
            rest = rest / prime;
        }
    }
    if (rest != one) {
        throw std::invalid_argument("The prime divisors listed for a certified order do not account for the "
                                    "whole order. List every distinct prime divisor of the order.");
    }
}

OrderCheckResult check_certified_order(const BigInteger& value, const CertifiedOrder& claim) {
    OrderCheckResult result;
    if (value < two) {
        // No part the driver holds is below 2, so this is only a guard that
        // keeps the arithmetic below well defined.
        return result;
    }

    // Step 1: the base raised to the whole order must be 1. A shared factor
    // strictly between 1 and the value splits it, and the claim may still
    // hold on a divisor of the value even though it failed here. A shared
    // factor of 1 is different: no prime factor of the value divides
    // base^order - 1, so no divisor of the value can pass this step either,
    // and the claim is dead.
    const BigInteger whole = gcd_of_power_minus_one(claim.base, claim.order, value);
    if (whole != value) {
        if (whole > one) {
            result.outcome = OrderOutcome::split;
            result.split_factor = whole;
        } else {
            result.claim_is_dead = true;
        }
        return result;
    }

    // Step 2: for each prime divisor l of the order, the base raised to
    // order / l must share no factor with the value, which is what rules out
    // every proper divisor of the order as the true order.
    for (const BigInteger& prime : claim.order_primes) {
        const BigInteger partial = gcd_of_power_minus_one(claim.base, claim.order / prime, value);
        if (partial == one) {
            continue;
        }
        if (partial == value) {
            // The value divides base^(order / l) - 1, so every divisor of
            // the value does too, and this check gives back that divisor
            // itself. The claim can never pass here or at any divisor.
            result.claim_is_dead = true;
            return result;
        }
        result.outcome = OrderOutcome::split;
        result.split_factor = partial;
        return result;
    }

    result.outcome = OrderOutcome::certified;
    return result;
}

CubeBoundResult decide_below_cube_bound(const BigInteger& value, const BigInteger& common_order) {
    CubeBoundResult result;
    if (common_order < two || value < two) {
        return result;
    }

    // The test squares numbers that are no larger than the order, so an
    // order whose square would not fit in a BigInteger is left alone and
    // nothing is decided. Such an order needs more than half the capacity,
    // which no order below the cube of a value this library can hold ever
    // reaches in practice.
    if (common_order.bit_length() * 2 + 2 > big_integer_capacity_bits) {
        return result;
    }

    // The value must be below the cube of the order, compared by dividing
    // twice so that the cube itself is never formed.
    const BigInteger below_cube = value / common_order / common_order;
    if (!(below_cube < common_order)) {
        return result;
    }

    // K = (value - 1) / order. The division is exact when every prime factor
    // of the value is 1 modulo the order, which is what the caller proved. A
    // remainder means the caller's promise does not hold here, so nothing is
    // decided.
    const BigInteger::DivisionResult split_k = (value - one).divide(common_order);
    if (!split_k.remainder.is_zero()) {
        return result;
    }
    const BigInteger& k = split_k.quotient;

    // S is the one representative of K modulo the order that lies from 1 to
    // the order, so a remainder of 0 stands for the order itself.
    const BigInteger::DivisionResult split_s = k.divide(common_order);
    const BigInteger sum = split_s.remainder.is_zero() ? common_order : split_s.remainder;
    const BigInteger product = (k - sum) / common_order;

    // The roots of z^2 - sum z + product are the u and v of the two factors
    // 1 + order u and 1 + order v. BigInteger holds no negative numbers, so
    // a discriminant that would be negative is read off the comparison
    // instead of from a subtraction.
    const BigInteger squared_sum = sum * sum;
    const BigInteger four_product = product * BigInteger{4};
    if (squared_sum < four_product) {
        result.outcome = CubeOutcome::prime;
        return result;
    }
    const BigInteger discriminant = squared_sum - four_product;
    const BigInteger root = integer_square_root(discriminant);
    if (root * root != discriminant || !(sum + root).is_even()) {
        result.outcome = CubeOutcome::prime;
        return result;
    }

    // Both roots must be at least 1. The smaller one is the only one that
    // can fail that, and a sum below the root would make it negative.
    if (sum < root + two) {
        result.outcome = CubeOutcome::prime;
        return result;
    }
    const BigInteger smaller = (sum - root) / two;
    const BigInteger larger = (sum + root) / two;
    const BigInteger first = one + common_order * smaller;
    const BigInteger second = one + common_order * larger;

    // The two factors always multiply back to the value, because
    // F^2 T = F (K - S) and F K = value - 1 were both settled above, so
    // 1 + F S + F^2 T is the value by algebra alone. What makes the
    // primality half safe is the test just before this one: both roots must
    // be at least 1, so each factor is at least F + 1, and a prime value
    // cannot be two such factors multiplied together. This division is kept
    // because the conclusion drawn from it is a factorization, and one
    // division is a small price for not taking the algebra on trust. It
    // divides rather than multiplies so that no number here can need more
    // bits than a BigInteger holds.
    const BigInteger::DivisionResult divided = value.divide(first);
    if (!divided.remainder.is_zero() || divided.quotient != second) {
        result.outcome = CubeOutcome::prime;
        return result;
    }
    result.outcome = CubeOutcome::split;
    result.first_factor = first;
    result.second_factor = second;
    return result;
}

std::optional<BigInteger> fermat_split_with_order(const BigInteger& value, const BigInteger& common_order,
                                                  const std::uint64_t step_limit) {
    if (common_order < two || value < two || value.is_even() || step_limit == 0) {
        return std::nullopt;
    }
    // The square of the order is the step, so an order whose square would
    // not fit is refused rather than attempted, as for the cube bound.
    if (common_order.bit_length() * 2 + 2 > big_integer_capacity_bits) {
        return std::nullopt;
    }

    // The sums to test are those congruent to value + 1 modulo the square of
    // the order. Only even sums are wanted, because the value is odd, so
    // both factors are odd. When the square of the order is even every sum
    // in the progression is already even; when it is odd they alternate, so
    // the step doubles and the odd ones are stepped over.
    const BigInteger squared_order = common_order * common_order;
    const bool even_step = squared_order.is_even();
    const BigInteger stride = even_step ? squared_order : squared_order + squared_order;

    // The smallest x whose square reaches the value, and the smallest sum
    // from it. A sum below twice the square root belongs to no split.
    const BigInteger root = integer_square_root(value);
    const BigInteger smallest_x = root * root < value ? root + one : root;
    const BigInteger smallest_sum = smallest_x + smallest_x;

    // The first sum at or above that which lies in the progression. The
    // remainder is taken before the 1 is added, because a value at the full
    // capacity of a BigInteger leaves no room for value + 1.
    const BigInteger wanted = (value % squared_order + one) % squared_order;
    const BigInteger reached = smallest_sum % squared_order;
    const BigInteger ahead = wanted >= reached ? wanted - reached : squared_order - reached + wanted;
    BigInteger sum = smallest_sum + ahead;
    if (!even_step && !sum.is_even()) {
        sum = sum + squared_order;
    }

    // Both factors of a split are at least 2, so the smaller is at most half
    // the value and the sum is below the value itself. Comparing against the
    // value rather than against value + 1, which is the sum of the split
    // into 1 and the value, costs nothing here and never needs a bit the
    // value does not already have.

    static const SquareFilter filter;
    BigInteger difference_root;
    for (std::uint64_t step = 0; step < step_limit; ++step, sum = sum + stride) {
        if (sum > value) {
            break;
        }
        const BigInteger half_sum = sum / two;
        // The square of half the sum is the one number here that can grow
        // past what a BigInteger holds, because the first sum in the
        // progression can be almost a whole step above twice the square
        // root. Stopping is right rather than merely safe: every later sum
        // is larger still.
        if (half_sum.bit_length() * 2 + 2 > big_integer_capacity_bits) {
            break;
        }
        const BigInteger difference = half_sum * half_sum - value;
        if (!filter.possible_square(difference) || !is_square(difference, difference_root)) {
            continue;
        }
        // The smaller factor. A difference root equal to half the sum would
        // make it 0, and one just below makes it 1; neither splits anything.
        const BigInteger smaller = half_sum - difference_root;
        if (smaller <= one) {
            continue;
        }
        // Confirmed by division rather than taken from the algebra, so a
        // caller never acts on a factor that was not checked against the
        // value itself.
        if ((value % smaller).is_zero()) {
            return smaller;
        }
    }
    return std::nullopt;
}

} // namespace prime_capacitor::detail
