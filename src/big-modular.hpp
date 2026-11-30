/*
This file is part of Prime Capacitor
big-modular.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Number theory helpers for natural numbers of any size held as
         vectors of words: Bach's bound from a bit length, perfect powers,
         square roots modulo a prime, a prime as a sum of two squares, and
         Miller's method, which splits n with a known multiple of the
         Carmichael function lambda(n).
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

#ifndef PRIME_CAPACITOR_BIG_MODULAR_HPP
#define PRIME_CAPACITOR_BIG_MODULAR_HPP

#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "big-number-arithmetic.hpp"

namespace prime_capacitor::detail {

// Every function below takes natural numbers as vectors of words, lowest word
// first, and returns normalized values, as in big-number-arithmetic.hpp.
// Inputs may carry zero words at the top. The functions allocate memory and
// throw std::bad_alloc when it runs out.

// ### Bach's Bound ###

/// Bach's bound for a number with this many bits: bits^2 * 2 * ln(2)^2,
/// rounded down. Since bits * ln(2) is never below ln(n), the result is never
/// below 2 * ln(n)^2 for any n with this many bits.
///
/// Bach proved in 1990 ("Explicit bounds for primality testing and related
/// problems", Math. Comp. 55), on the condition that the generalized Riemann
/// hypothesis holds, that every proper subgroup of the units modulo n misses
/// a positive whole number below 2 * ln(n)^2. Some prime at or below the
/// bound is then also outside the subgroup, since the subgroup holds every
/// product of its members. docs/architecture.md describes the proof of the
/// hypothesis that removed the condition.
///
/// The product is split at one billion so that nothing overflows: the result
/// is exact for every bit count below 2^32, which covers every vector of
/// words that fits in memory. Larger bit counts give the largest 64-bit value.
constexpr std::uint64_t bach_bound_for_bit_length(std::uint64_t bits) noexcept {
    if (bits >= (std::uint64_t{1} << 32)) {
        return std::numeric_limits<std::uint64_t>::max();
    }
    // 2 * ln(2)^2 = 0.96090602783..., rounded up, as a fraction of one billion.
    constexpr std::uint64_t scale = 1000000000u;
    constexpr std::uint64_t scaled_factor = 960906028u;
    const std::uint64_t square = bits * bits;
    return square / scale * scaled_factor + square % scale * scaled_factor / scale;
}

// ### Perfect Powers ###

/// A number written as root^exponent.
struct PerfectPower {
    Words root;
    unsigned exponent;
};

/// Writes n as root^exponent with the largest possible exponent, so the root
/// is not itself a perfect power. For example, 2^12 gives 2 and 12, and 36
/// gives 6 and 2. A number that is not a perfect power gives itself and 1, and
/// so do 0 and 1.
///
/// Tries every prime exponent k that the size of n allows, and keeps taking
/// k-th roots with integer_root while they are exact. Before each root,
/// may_be_kth_power rules out most numbers that are not k-th powers, so
/// nearly every k costs a few remainders of n rather than a root.
/// Measured on 2026-11-30 on an Intel Xeon processor with GCC 13.3 at -O2,
/// a random number of 131,072 bits took 0.27 seconds, and one of 2^21 - 1
/// bits took 55 seconds. The product of the primes up to 100,000, which has
/// 143,816 bits, and that product plus or minus 1 each took 0.33 seconds,
/// the same as a random number of that size.
PerfectPower perfect_power(const Words& n);

/// False when n is certainly not a k-th power, for a k of 2 or more; true
/// when it may be one. Every k-th power gives true. k below 2 gives true.
///
/// Checks the remainders of n modulo a few primes q = 1 (mod 2k) above the
/// bit length of n: a remainder that is not a k-th power modulo q rules n
/// out, and so does a q that divides n while q^2 does not. A number that is
/// not a k-th power passes each q with a chance of about 1/k, and about
/// 20 / log2(k) primes q are checked, so about one in a million passes.
///
/// Starting above the bit length matters for numbers built from all the
/// small primes, such as primorials, factorials, and these plus or minus 1.
/// They leave 0, 1 or -1 modulo every small prime, which passes for every
/// k, so small primes q would rule out none of them.
bool may_be_kth_power(const Words& n, unsigned k);

// ### Square Roots Modulo a Prime ###

/// The smaller square root of a modulo the prime p: the x from 0 to
/// (p - 1) / 2 with x^2 = a (mod p), or no value when a is not a square
/// modulo p. Any a is accepted and reduced modulo p first. Modulo 2 every
/// number is its own only square root, so the answer for p = 2 is a mod 2.
///
/// Uses the Tonelli-Shanks method, which needs a number that is not a square
/// modulo p. It tries 2, 3, 4, ... up to Bach's bound for p, where one always
/// lies when p is prime, by the theorem of Bach described above.
///
/// p must be prime; the caller checks. Throws std::invalid_argument when p is
/// below 2 or is even and not 2, and also when the arithmetic shows that p is
/// not prime. A composite p is not always caught, but any root returned is
/// checked, so it always satisfies x^2 = a (mod p).
std::optional<Words> square_root_modulo_prime(const Words& a, const Words& p);

// ### Sums of Two Squares ###

/// The two whole numbers x > y > 0 with x^2 + y^2 = p, for a prime p that
/// leaves a remainder of 1 when divided by 4. Fermat's theorem says that such
/// a p has exactly one such pair. For p = 2 the answer is 1 and 1.
///
/// Finds a square root i of -1 modulo p from a number that is not a square,
/// then runs Euclid's algorithm on p and i until the remainder drops below
/// the square root of p (Cornacchia's method; the remainder is x). This also
/// gives the Gaussian prime x + y * i that divides p.
///
/// p must be prime; the caller checks. Throws std::invalid_argument when p is
/// below 2, when p is not 2 and does not leave a remainder of 1 when divided
/// by 4, and also when the arithmetic shows that p is not prime. Any answer
/// returned is checked, so x^2 + y^2 = p always holds.
std::pair<Words, Words> two_squares_of_prime(const Words& p);

// ### Miller's Method ###

/// Splits n with m, a multiple of the Carmichael function lambda(n) (the
/// least e with a^e = 1 modulo n for every a with no factor in common with
/// n). For an RSA modulus n = p * q with public exponent e and private
/// exponent d, m = e * d - 1 is such a multiple.
///
/// Returns parts of n that multiply to n, in ascending order, with no factor
/// in common between any two. Each part is a power of one prime, p^k with
/// k >= 1, which is as far as the method can split. n = 1 gives no parts.
///
/// The power of 2 in n is its own part. Parts below 2^64 are factored with
/// the 64-bit factor function, so m is not used when n is below 2^64. A
/// larger part r that is not a perfect power is split by Miller's method:
/// with m = 2^s * t and t odd, for each prime base a, the values a^t, a^(2t),
/// ..., a^m modulo r end at 1. A value other than 1 and r - 1 whose square is
/// 1 gives the factor gcd(value - 1, r), and a base that divides r is a
/// factor itself. When r has two different prime factors, the bases that
/// fail to split it lie in a proper subgroup of the units modulo r, so by
/// Bach's theorem some prime base up to Bach's bound for r splits it. A part
/// counts as a prime power once every prime base up to its bound has failed.
///
/// A part that stays above 2^64 needs every prime base up to Bach's bound
/// B = 0.96 * bits^2, each with a power modulo the part. There are a little
/// more than B / ln(B) such primes: 1,836 for 128 bits and 79,060 for 1024
/// bits. So parts of thousands of bits take a long time.
///
/// Every base must give a^m = 1 modulo every part, and a part counts as a
/// prime power only after all the bases up to its bound did. Since those
/// bases generate the units modulo the part, a wrong m cannot make a
/// composite part look like a prime power: a base shows it instead.
///
/// Throws std::invalid_argument when n or m is zero, and when a base shows
/// that m is not a multiple of lambda(n), because a^m modulo some part is not
/// 1. Throws InternalError only if the library detects a defect in itself.
std::vector<Words> split_with_lambda_multiple(const Words& n, const Words& m);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIG_MODULAR_HPP
