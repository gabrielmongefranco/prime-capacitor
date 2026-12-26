/*
This file is part of Prime Capacitor
power-forms.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-26
Summary: C++17 interface for numbers of the form b^n + c that works without
         building the number: the remainder of b^n + c modulo m, whether m
         divides it, the exact exponent of a prime in b^n - 1 and b^n + 1,
         and a search for every prime up to a limit that divides b^n - 1 or
         b^n + 1.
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

#ifndef PRIME_CAPACITOR_POWER_FORMS_HPP
#define PRIME_CAPACITOR_POWER_FORMS_HPP

#include <cstdint>
#include <vector>

#include "number-theory.hpp"
#include "prime-capacitor.h"

namespace prime_capacitor {

// ### Numbers Of The Form b^n + c ###
//
// The functions below learn about b^n + c with arithmetic on 64-bit numbers
// only, so n can be any 64-bit value, far beyond the size of a BigInteger.
// They find factors and exact exponents. They never prove that b^n + c is
// prime, and they never show that every factor of it was found.

/// Power plus constant remainder. Returns (b^n + c) mod m, the remainder from
/// 0 to m - 1 that a mathematician would give, so a negative b^n + c still
/// gives a remainder of 0 or more. For example, 2^3 - 10 = -2 gives 5 modulo 7.
///
/// Any b is allowed, including 0. Any n is allowed, and b^0 is 1 for every b,
/// including 0^0, so n = 0 gives (1 + c) mod m. Any c is allowed, including
/// INT64_MIN. Any m of at least 1 is allowed, and m = 1 gives 0.
///
/// The power takes one modular squaring for each bit of n. An odd m uses
/// Montgomery arithmetic. An even m is split into a power of two, where the
/// power is taken with 64-bit arithmetic that wraps, and an odd part, and the
/// two remainders are joined with the Chinese remainder theorem. On one core
/// of a 2026 Intel Xeon processor, in a Release build with GCC 13, n = 2^64 - 1
/// took about 0.28 microseconds for the odd m = 2^64 - 59, 0.42 microseconds
/// for the even m = 2^64 - 2, and 0.04 microseconds for m = 2^63.
/// For comparison, square-and-multiply with shift-and-add products, without
/// the split, takes about 22 microseconds for m = 2^64 - 2.
///
/// Throws std::invalid_argument when m is 0, and InternalError only if the
/// library detects a defect in itself. Safe to use from several threads at
/// once. It does not run in constant time, so do not use it on values that
/// must stay secret.
PRIME_CAPACITOR_API std::uint64_t power_plus_constant_remainder(std::uint64_t b, std::uint64_t n, std::int64_t c,
                                                                std::uint64_t m);

/// Divides power plus constant. Returns true when m divides b^n + c, that is,
/// when power_plus_constant_remainder(b, n, c, m) is 0. The argument order
/// reads as the sentence "m divides b^n + c", so m comes first here and last
/// in power_plus_constant_remainder.
///
/// The rules for b, n, c, and m, the time, and the exceptions are those of
/// power_plus_constant_remainder. As an example, divides_power_plus_constant(
/// 641, 2, 32, 1) is true, because 2^32 + 1 = 641 * 6,700,417.
///
/// For a prime p that does not divide b, p divides b^n - 1 exactly when the
/// order of b modulo p divides n. The order is the smallest d of at least 1
/// for which b^d leaves a remainder of 1 when divided by p.
///
/// Safe to use from several threads at once. It does not run in constant
/// time, so do not use it on values that must stay secret.
PRIME_CAPACITOR_API bool divides_power_plus_constant(std::uint64_t m, std::uint64_t b, std::uint64_t n,
                                                     std::int64_t c);

/// Exponent in power minus one. Returns the exact number of times the prime p
/// divides b^n - 1, which is 0 when p does not divide it. b^n - 1 is never
/// built, so n can be any 64-bit value.
///
/// The answer comes from the lifting-the-exponent lemma. For an odd prime p
/// that does not divide b, write n = p^s * m with p not dividing m. Then p
/// divides b^n - 1 exactly when it divides b^m - 1, and when it does, the
/// exponent of p in b^n - 1 is the exponent of p in b^m - 1 plus s. In the
/// words of the project's research page, the exponent of p in b^n - 1 is the
/// exponent of p in b^d - 1 plus the exponent of p in n, where d is the order
/// of b modulo p. The exponent in b^m - 1 is read from b^m modulo p^2, p^4,
/// p^8, and so on, until the remainder is not 0. The prime 2 has its own form
/// of the lemma, and a prime that divides b gives 0. For example, the exponent
/// of 3 in 4^(3^40) - 1 is 1 + 40 = 41, and the exponent of 1,093 in
/// 2^364 - 1 is 2, because 1,093 is a Wieferich prime.
///
/// On one core of a 2026 Intel Xeon processor, in a Release build with GCC 13,
/// with n = 2^64 - 1, a call with a prime that does not divide b^n - 1 took
/// about 0.6 microseconds for p below 2^32 and 1.1 microseconds for p near
/// 2^64, most of it the check that p is prime. A call with a prime that
/// divides it took about 2.5 microseconds for p below 2^32 and 4 microseconds
/// for p near 2^64, because the exponent is then read from b^m modulo p^2
/// with BigInteger arithmetic.
///
/// Throws std::invalid_argument when b is 0 or 1 (b = 1 makes b^n - 1 zero,
/// which has no finite exponent), when n is 0, or when p is not prime.
/// Throws std::length_error in the extreme case that the exponent needs p^t
/// above half the capacity of a BigInteger, which needs an exponent of more
/// than about 2^20 / log2(p), and std::bad_alloc when memory runs out. Safe to
/// use from several threads at once. It does not run in constant time, so do
/// not use it on values that must stay secret.
PRIME_CAPACITOR_API std::uint64_t exponent_in_power_minus_one(std::uint64_t b, std::uint64_t n, std::uint64_t p);

/// Exponent in power plus one. Returns the exact number of times the prime p
/// divides b^n + 1, which is 0 when p does not divide it. b^n + 1 is never
/// built, so n can be any 64-bit value.
///
/// The lifting-the-exponent lemma works here as for b^n - 1: for an odd prime
/// p that does not divide b, with n = p^s * m and p not dividing m, p divides
/// b^n + 1 exactly when it divides b^m + 1, and then the exponent is the
/// exponent of p in b^m + 1 plus s. The prime 2 has its own form: for an odd
/// b, it divides b^n + 1 once when n is even, and as often as it divides b + 1
/// when n is odd. For example, the exponent of 2 in (2^64 - 1) + 1 is 64.
///
/// The time, the rules for b, n, and p, and the exceptions are those of
/// exponent_in_power_minus_one. Safe to use from several threads at once. It
/// does not run in constant time, so do not use it on values that must stay
/// secret.
PRIME_CAPACITOR_API std::uint64_t exponent_in_power_plus_one(std::uint64_t b, std::uint64_t n, std::uint64_t p);

/// Chooses between b^n - 1 and b^n + 1 for find_small_factors_of_power.
enum class PowerFormSign {
    /// The number b^n - 1.
    minus_one,
    /// The number b^n + 1.
    plus_one
};

/// Find small factors of power. Returns every prime p up to limit that
/// divides b^n - 1 (for PowerFormSign::minus_one) or b^n + 1 (for
/// PowerFormSign::plus_one), in ascending order, each with the exact number
/// of times it divides that number. For example, (2, 67, minus_one, 2^28)
/// gives one entry, the prime 193,707,721 with exponent 1.
///
/// The list is complete for the primes up to limit, and says nothing about
/// the primes above it. It never proves that b^n - 1 or b^n + 1 is prime, and
/// it never shows that the number was factored completely.
///
/// The search tries only the numbers that a prime factor must be. For an odd
/// prime p that does not divide b, the order of b modulo p divides p - 1, and
/// it divides n for b^n - 1, or divides 2n but not n for b^n + 1. The primes
/// whose order is small enough that b^order - 1 fits in 64 bits are found by
/// factoring that number. For each larger order o, the search tries
/// p = 1 + k * s for k = 1, 2, 3, ..., with s the least common multiple of 2
/// and o, and a step that is a multiple of another step is skipped. For the
/// Fermat numbers 2^(2^j) + 1 with j of at least 2, every prime factor is
/// 1 modulo 2^(j+2), which is twice the order, so the search steps by twice
/// the order there and tries half as many numbers. For b = 2 and an odd n it
/// also skips the numbers outside the classes 1 and 7 modulo 8
/// (for 2^n - 1) or 1 and 3 modulo 8 (for 2^n + 1). The project's research
/// page notes that the Great Internet Mersenne Prime Search (GIMPS) trial
/// factors 2^p - 1, for a prime p, by trying only numbers of the form
/// 2kp + 1 in the classes 1 and 7 modulo 8. Every number tried costs one
/// modular power, of up to 64 squarings, and a number that passes is then
/// proven prime.
///
/// The time grows with the sum of limit / s over the steps that are kept, and
/// the caller chooses it with limit, which may be any 64-bit value. For 2^q - 1
/// with q prime there is one step, 2q, and the classes modulo 8 halve the
/// numbers tried. An n with small divisors can have several steps, the smallest
/// as small as 4 or 6.
///
/// On one core of a 2026 Intel Xeon processor, in a Release build with GCC 13:
///  - (2, 67, minus_one, 2^30), one step of 134, went through 8.0 million
///    numbers of the class in 0.058 seconds, about 140 million per second,
///    counting the numbers skipped by the classes modulo 8 and by division by
///    small primes, and found 193,707,721.
///  - (2, 67, minus_one, 10^12) went through 7.5 billion numbers in 39 seconds
///    and found both prime factors of 2^67 - 1.
///  - (2, 1277, minus_one, 2^36), one step of 2,554, went through 27 million
///    numbers in 0.26 seconds, about 100 million per second, and found no
///    prime.
///  - (10, 15015, minus_one, 2^26), with 9 steps from 42 to 286, went through
///    6.6 million numbers in 0.29 seconds, about 23 million per second, since
///    a base other than 2 needs a full modular power with an exponent of 14
///    bits and has no classes modulo 8.
///  - (2, 2^32, plus_one, 2^30) returns an empty list at once, because the
///    only possible order is 2^33, whose step, 2^34, is above the limit.
///
/// Throws std::invalid_argument when b is below 2, when n is 0, when limit is
/// below 2, or when sign is not one of the two values above. Throws std::length_error in the extreme case that
/// exponent_in_power_minus_one documents, std::bad_alloc when memory runs out,
/// and InternalError only if the library detects a defect in itself. Safe to
/// use from several threads at once. It does not run in constant time, so do
/// not use it on values that must stay secret.
PRIME_CAPACITOR_API std::vector<PrimeFactor> find_small_factors_of_power(std::uint64_t b, std::uint64_t n,
                                                                         PowerFormSign sign, std::uint64_t limit);

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_POWER_FORMS_HPP
