/*
This file is part of Prime Capacitor
valuations.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-06
Summary: C++17 interface for the exponent of a prime in n!, in the binomial
         coefficient C(n, k), in the q-factorial, and in the q-binomial
         coefficient, found without building those numbers, and for the
         multiplicative order of a number modulo a prime.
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

#ifndef PRIME_CAPACITOR_VALUATIONS_HPP
#define PRIME_CAPACITOR_VALUATIONS_HPP

#include <cstdint>

#include "prime-capacitor.h"

namespace prime_capacitor {

// ### Prime Exponents ###
//
// Each function here returns the exponent of a prime p in a number: the
// largest e for which p^e divides it. The numbers can be far too large to
// build. For example, the q-factorial [10^12]_3! has about 7.9 * 10^23
// bits, but each of its exponents takes about a microsecond.
//
// The formulas behind these functions are derived in docs/derivations.md.
//
// Every function checks that p is prime with the exact 64-bit is_prime and
// throws std::invalid_argument when it is not, including for p = 0 and p = 1.
// Every function is safe to use from several threads at once, because none
// keeps state between calls. None runs in constant time, so do not use them
// on values that must stay secret.
//
// The times below were measured on one core of a 2026 Intel Xeon processor,
// in a Release build with GCC 13, by timing 20,000 calls one at a time with
// random inputs. The slowest calls include time when other programs ran on
// the same processor.

/// Factorial exponent. Returns the exponent of the prime p in n!, by
/// Legendre's formula: the sum of floor(n / p^i) for i = 1, 2, 3, ...
/// For example, factorial_exponent(100, 5) is 24, so 100! ends in 24 zeros.
/// Any n is accepted; 0! = 1! = 1, so n = 0 and n = 1 give 0. The answer is
/// below n for n of at least 1, so it always fits.
///
/// A call took about 0.06 microseconds for p below 1,000 and 0.9
/// microseconds for p near 2^64, where checking that p is prime takes most
/// of the time.
///
/// Throws std::invalid_argument when p is not prime.
PRIME_CAPACITOR_API std::uint64_t factorial_exponent(std::uint64_t n, std::uint64_t p);

/// Binomial exponent. Returns the exponent of the prime p in the binomial
/// coefficient C(n, k) = n! / (k! (n - k)!), for 0 <= k <= n. It is found as
/// the exponent in n! minus the exponents in k! and (n - k)!. By Kummer's
/// theorem it also equals the number of carries when k and n - k are added
/// in base p; the library counts the carries too and checks that the two
/// answers agree. For example, C(100, 50) has exponent 3 at 2 and 4 at 3.
///
/// A call took about 0.14 microseconds for p below 1,000 and 0.9
/// microseconds for p near 2^64.
///
/// Throws std::invalid_argument when p is not prime or when k is greater
/// than n (C(n, k) is 0 then, and 0 has no finite exponent), and
/// InternalError only if the library detects a defect in itself.
PRIME_CAPACITOR_API std::uint64_t binomial_exponent(std::uint64_t n, std::uint64_t k, std::uint64_t p);

/// Multiplicative order modulo a prime. Returns the smallest r of at least 1
/// with a^r = 1 (mod p). For example, the order of 2 modulo 7 is 3, and
/// modulo 1,093 it is 364. Any a is accepted and reduced modulo p first. For
/// p = 2 the answer is 1.
///
/// The method factors p - 1 with the 64-bit factor, starts from r = p - 1,
/// and for each prime f of p - 1 divides r by f as long as f divides r and
/// a^(r / f) = 1 (mod p). Factoring p - 1 takes most of the time for a large
/// p; for a 64-bit p - 1 it takes at most about half a millisecond, as
/// documented for factor. For p near 2^64 the median call took about 6
/// microseconds, 1 call in 100 took more than 0.24 milliseconds, and the
/// slowest of 20,000 calls took 1.9 milliseconds. For p below 1,000 a call
/// took about 0.2 microseconds. The answer is checked with a^r = 1 (mod p)
/// before it is returned.
///
/// Throws std::invalid_argument when p is not prime, or when p divides a
/// (including a = 0), because then no power of a is 1 modulo p. Throws
/// std::bad_alloc when memory runs out, and InternalError only if the library
/// detects a defect in itself.
PRIME_CAPACITOR_API std::uint64_t multiplicative_order_modulo_prime(std::uint64_t a, std::uint64_t p);

/// q-factorial exponent. Returns the exponent of the prime p in the
/// q-factorial [n]_q! = R_1(q) R_2(q) ... R_n(q), where
/// R_j(q) = (q^j - 1) / (q - 1) = 1 + q + ... + q^(j - 1) is the number
/// written as j ones in base q. [0]_q! = [1]_q! = 1, so n = 0 and n = 1 give
/// 0. q must be at least 2. For q = 1 every R_j would be j and the product
/// would be n!, which factorial_exponent covers.
///
/// The method uses the lifting-the-exponent lemma. When p divides q, every
/// R_j leaves a remainder of 1 when divided by p, so the answer is 0. Otherwise p
/// divides R_j only when j is a multiple of a block length r: 2 when p = 2,
/// 1 when p is odd and divides q - 1, and otherwise the multiplicative order
/// of q modulo p. For j = r t the exponent of p in R_j is e plus the
/// exponent of p in t, where e is the exponent of p in R_r(q). So with
/// m = floor(n / r), the answer is m e plus the exponent of p in m!.
///
/// For example, [10^12]_3! has exponent 1,499,999,999,987 at 2 and
/// 312,499,999,997 at 5, so written in decimal it ends in exactly
/// 312,499,999,997 zeros.
///
/// Most of the time goes to the order of q modulo p, so the time follows
/// multiplicative_order_modulo_prime. For random q and n below 2^40, the
/// median call took about 1 microsecond for p below 1,000, and the slowest of
/// 20,000 took 24 microseconds. For p near 2^64 and n = 2^64 - 1, the median
/// call took about 9 microseconds, 1 call in 100 took more than 0.25
/// milliseconds, and the slowest of 20,000 took 2.1 milliseconds.
///
/// Throws std::invalid_argument when q is less than 2 or p is not prime, and
/// std::overflow_error when the exact answer is greater than 2^64 - 1. For
/// example, q = 3, n = 2^64 - 1, and p = 2 give 27,670,116,110,564,327,358,
/// which does not fit. The exponent e of an odd p is found from q^r modulo
/// p^2, p^4, p^8, and so on, and std::length_error is thrown if that power
/// of p would pass 2^20 bits, half the capacity of a BigInteger, before e is
/// found. That needs a power of p with more than 2^19 bits to divide
/// q^r - 1, which has at most 64 r bits, so it can only happen when r is
/// above 8,192. Throws std::bad_alloc when memory runs out, and
/// InternalError only if the library detects a defect in itself.
PRIME_CAPACITOR_API std::uint64_t q_factorial_exponent(std::uint64_t q, std::uint64_t n, std::uint64_t p);

/// q-binomial exponent. Returns the exponent of the prime p in the
/// q-binomial (Gaussian binomial) coefficient
/// [n choose k]_q = [n]_q! / ([k]_q! [n - k]_q!), for 0 <= k <= n and q of at
/// least 2. For example, the q-binomial coefficient with q = 2, n = 64, and
/// k = 32 is a 1,026-bit number with exponent 2 at 3 and at 7, and exponent 1
/// at 2^61 - 1.
///
/// With the block length r and exponent e described for
/// q_factorial_exponent, and a = floor(n / r), b = floor(k / r), and
/// c = floor((n - k) / r), the answer is (a - b - c) e plus the exponent of
/// p in a! minus those in b! and c!. a - b - c is 0 or 1, so the answer
/// always fits in 64 bits and is never found by subtracting exponents that
/// might not fit. e is only computed when a - b - c is 1.
///
/// For random q, n, and k, the median call took about 0.4 microseconds for p
/// below 1,000. For p near 2^64 it took about 7 microseconds, 1 call in 100
/// took more than 0.24 milliseconds, and the slowest of 20,000 took 0.8
/// milliseconds.
///
/// Throws std::invalid_argument when q is less than 2, k is greater than n,
/// or p is not prime. Throws std::length_error in the same extreme case as
/// q_factorial_exponent, std::bad_alloc when memory runs out, and
/// InternalError only if the library detects a defect in itself.
PRIME_CAPACITOR_API std::uint64_t q_binomial_exponent(std::uint64_t q, std::uint64_t n, std::uint64_t k,
                                                      std::uint64_t p);

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_VALUATIONS_HPP
