/*
This file is part of Prime Capacitor
certified-order.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-26
Last Modified: 2026-12-27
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

#ifndef PRIME_CAPACITOR_CERTIFIED_ORDER_HPP
#define PRIME_CAPACITOR_CERTIFIED_ORDER_HPP

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"

namespace prime_capacitor::detail {

/// What checking one certified order against one value found.
enum class OrderOutcome {
    /// Every prime factor of the value has the claimed order for the base,
    /// so every prime factor is 1 modulo the order.
    certified,
    /// The check found a factor of the value strictly between 1 and the
    /// value, which splits it. Nothing is concluded about any order.
    split,
    /// The check neither proved the order nor found a factor. The value may
    /// still be composite, prime, or anything else; nothing is concluded.
    uncertified
};

/// The answer of check_certified_order.
struct OrderCheckResult {
    /// What the check found.
    OrderOutcome outcome = OrderOutcome::uncertified;

    /// The factor found, set only when outcome is split. It is strictly
    /// between 1 and the value that was checked. The caller must still
    /// divide to confirm it, because this struct carries no proof.
    BigInteger split_factor;

    /// True when the same claim cannot certify any divisor of the value
    /// either, so a caller that splits the value may drop the claim. False
    /// whenever the claim might still work lower down. This is only a hint
    /// for saving work; dropping or keeping a claim cannot change an answer.
    bool claim_is_dead = false;
};

/// Checks the shape of one claim, without any modulus. Throws
/// std::invalid_argument when the base is below 2, the order is below 2,
/// either is larger than maximum_big_integer_bits, the list of prime
/// divisors is empty, not strictly ascending, holds a number below 2 or a
/// number that is not prime, or does not account for the whole order.
///
/// The completeness check is the one that matters. A list that leaves out a
/// prime divisor of the order would let a base of a smaller true order pass
/// the check below, and the conclusion drawn from it would be false. Rather
/// than take the caller's word, this divides the order by each listed prime
/// as often as it goes and insists that exactly 1 is left.
///
/// Each listed prime is proven prime with the library's exact is_prime, in
/// standard mode and on thread_count threads, which is why the order is
/// capped at the size is_prime accepts. That proof is extra work that
/// FactorOptions::maximum_proof_bits does not bound, because it is about
/// the claim rather than about a part.
void validate_certified_order(const CertifiedOrder& claim, unsigned thread_count);

/// Checks one claim against one value, using arithmetic on that value alone.
/// The claim must already have passed validate_certified_order, and value
/// must be at least 2.
///
/// The test is the one derived in the research note
/// docs/research-notes/factor-orders-and-power-forms.md. Write b for the
/// base and d for the order.
///
/// 1. b^d modulo value must be 1. If it is not, the greatest common divisor
///    of b^d - 1 and the value splits the value when it lies strictly
///    between 1 and the value, and the claim stays alive, because the
///    congruence can hold on a divisor of the value even when it fails on
///    the value itself. A divisor of 1 leaves the claim unproven and dead:
///    no prime factor of the value divides b^d - 1, so no divisor of the
///    value can clear this step either.
/// 2. For each listed prime l, the greatest common divisor of b^(d/l) - 1
///    and the value must be 1. A divisor strictly between 1 and the value
///    splits it. A divisor equal to the value leaves the claim unproven and
///    dead, because then the value divides b^(d/l) - 1, so every divisor of
///    the value does too, and the same check can never clear lower down.
///
/// When every listed prime clears, the order of b is exactly d at each prime
/// factor p of the value, so d divides p - 1 and p is 1 modulo d.
///
/// Returns on the first split rather than finishing the loop, because the
/// remaining primes are checked again on the two new values anyway. Throws
/// std::bad_alloc when memory runs out.
OrderCheckResult check_certified_order(const BigInteger& value, const CertifiedOrder& claim);

/// What deciding a value below the cube of its common order found.
enum class CubeOutcome {
    /// The value is prime. No pair of primes that are 1 modulo the common
    /// order multiplies to it, and below the cube bound no other shape of
    /// composite fits.
    prime,
    /// The value is the product of the two factors, and both are prime.
    split,
    /// Nothing was decided, because a condition of the test did not hold.
    undecided
};

/// The answer of decide_below_cube_bound.
struct CubeBoundResult {
    /// What the test found.
    CubeOutcome outcome = CubeOutcome::undecided;

    /// The two factors, set only when outcome is split. Their product is
    /// the value, each is larger than 1, and each is prime.
    BigInteger first_factor;
    BigInteger second_factor;
};

/// Decides a value whose every prime factor is known to be 1 modulo
/// common_order, when the value is below the cube of that order. Write C for
/// the value and F for the order.
///
/// The caller must have proved that every prime factor of C is 1 modulo F,
/// as check_certified_order does, and should already have applied the square
/// bound: a C below (F + 1)^2 is prime for a simpler reason and needs none of
/// this. The test below works above that bound, up to F^3.
///
/// Why one square root settles it, from the research note
/// docs/research-notes/factor-orders-and-power-forms.md. Every prime factor
/// of C is at least F + 1, so three of them would make C at least
/// (F + 1)^3, which is above F^3. A composite C is therefore the product of
/// exactly two primes, counting a repeat twice, say C = (1 + F u)(1 + F v)
/// with u and v at least 1.
///
/// Expanding that product gives K = F u v + u + v, where K is (C - 1) / F,
/// which is a whole number because C is 1 modulo F. The size bound makes
/// u v at most F - 1, so u + v is at most u v + 1, which is at most F. So
/// u + v is the one representative of K modulo F that lies from 1 to F.
/// Call it S, and set T to (K - S) / F, which is u v. Then u and v are the
/// roots of z^2 - S z + T, and one discriminant decides whether such roots
/// exist.
///
/// So: if the roots exist, are whole, are at least 1, and the two factors
/// they give multiply back to C, then C is that product and both factors are
/// prime. In every other case C has no such pair, so C is prime. The
/// multiplication back to C is what makes the second half safe: a prime C
/// whose quadratic happens to have whole roots is caught there.
///
/// Returns undecided, deciding nothing, when common_order is below 2, when
/// C is not below F^3, when C is not 1 modulo F, or when F is so large that
/// the test's own arithmetic would not fit in a BigInteger. None of those
/// says anything about C. Throws std::bad_alloc when memory runs out.
CubeBoundResult decide_below_cube_bound(const BigInteger& value, const BigInteger& common_order);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_CERTIFIED_ORDER_HPP
