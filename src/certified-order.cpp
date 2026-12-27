/*
This file is part of Prime Capacitor
certified-order.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-26
Last Modified: 2026-12-26
Summary: Internal checks for the certified orders that the factoring driver
         accepts: the shape and completeness checks that a claim must pass
         before any factoring starts, and the check of one claim against one
         part, which either proves the order, splits the part, or leaves the
         claim unproven.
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

} // namespace prime_capacitor::detail
