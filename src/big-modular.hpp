/*
This file is part of Prime Capacitor
big-modular.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-06
Summary: Number theory helpers for natural numbers of any size held as
         vectors of words: Bach's bound from a bit length, perfect powers,
         exact k-th roots by the 2-adic method, square roots modulo a prime,
         a prime as a sum of two squares, and Miller's method, which splits
         n with a known multiple of the Carmichael function lambda(n).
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
/// product of its members. docs/roadmap.md describes the proof of the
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
/// k-th roots with exact_root while they exist. How exact_root rules out a k
/// depends on the size of n. Below two_adic_screen_bits (3,584 bits),
/// may_be_kth_power rules out nearly every k with one remainder by a prime
/// below 2^32, before any root is computed. From that size on, the same happens
/// for k = 2 and for odd k below two_adic_screen_exponent (127), while for
/// larger odd k exact_root finds the only possible root from the low bits of n
/// and rules it out with one more short power, so the time for each k shrinks
/// as k grows. On one core of a 2026 Intel Xeon processor, with GCC 13.3 at
/// -O3, a random odd number took 0.010 seconds at 131,072 bits, 0.056 seconds
/// at 524,288 bits, 0.11 seconds at 1,048,576 bits, and 0.16 seconds at
/// 2,097,151 bits (median of 5 numbers). The product of the primes up to
/// 100,000, which has 143,816 bits, took 0.001 seconds, and that product minus
/// 1 and plus 1 took 0.008 and 0.015 seconds. 3^1323000, of 2,096,906 bits,
/// took 0.17 seconds, and (2^1048573 - 1)^2 took 0.20 seconds.
PerfectPower perfect_power(const Words& n);

/// For odd exponents below this, exact_root runs may_be_kth_power before
/// the 2-adic root; from this exponent on, the 2-adic root comes first. For
/// a number that is not a k-th power, may_be_kth_power nearly always stops
/// after one remainder by a 32-bit prime, which took 0.35 milliseconds at
/// 2,097,151 bits for every k. The 2-adic root and its check took 30
/// milliseconds for k = 3 and fall as k grows, to 0.30 milliseconds for
/// k = 127.
///
/// Measured on 2026-12-01 on an Intel Xeon processor, built with GCC 13.3
/// at -O3: perfect_power on a random odd number, in seconds (median of 5
/// numbers), with each value of this constant:
///
///   value:            3      7      17     31     61     127
///   131,072 bits:     0.012  0.011  0.010  0.010  0.010  0.010
///   524,288 bits:     0.068  0.062  0.057  0.056  0.055  0.055
///   2,097,151 bits:   0.300  0.226  0.194  0.177  0.166  0.160
inline constexpr unsigned two_adic_screen_exponent = 127;

/// For numbers of fewer bits than this, exact_root runs may_be_kth_power
/// before the 2-adic root for every odd exponent, whatever
/// two_adic_screen_exponent says. At these sizes one remainder costs less
/// than the few short vectors that the 2-adic root and its check allocate
/// for each exponent, and a random number has a k-th root candidate to rule
/// out for every prime k below its bit length.
///
/// Measured on 2026-12-01 on an Intel Xeon processor, built with GCC 13.3
/// at -O3: perfect_power on random numbers, in microseconds per number
/// (median of 5 rounds over 300 to 2,000 numbers), with the screen first
/// only for k below 127, and with the screen first for every k:
///
///   bits:              512    1,024  2,048  3,072  3,584  4,096  5,120
///   k below 127:       20.5   44.6   98.5   146.6  160.9  202.1  258.3
///   every k:           8.9    23.3   70.6   138.5  163.5  228.1  346.3
inline constexpr std::size_t two_adic_screen_bits = 3584;

/// The r from 0 to 2^bits - 1 with r^k = n (mod 2^bits), for odd n and odd
/// k. For odd k, x -> x^k maps the odd numbers below 2^bits one to one onto
/// themselves, so there is exactly one such r.
///
/// Uses the 2-adic Newton's method of D. J. Bernstein, "Detecting perfect
/// powers in essentially linear time", Mathematics of Computation 67 (1998),
/// no. 223, pages 1253-1283, section 21 "The 2-adic variant",
/// https://cr.yp.to/papers/powers-ams.pdf . Algorithm N2 there finds z with
/// z^k * n = 1 (mod 2^bits) by Newton's iteration from z = 1, doubling the
/// number of correct bits each step (Lemma 21.3). Then r = n * z^(k - 1) mod
/// 2^bits, since r^k = n^k * (z^k)^(k - 1) = n (mod 2^bits). Precisions of
/// at most 64 bits use one word.
///
/// bits = 0 gives 0, and k = 1 gives n mod 2^bits. Throws
/// std::invalid_argument when n or k is even.
Words two_adic_root(const Words& odd_n, unsigned k, std::size_t bits);

/// The r with r^k = n, or no value when n is not a k-th power. k = 1 gives
/// n, and n = 0 and n = 1 give themselves. Throws std::domain_error when k
/// is 0.
///
/// For n = 2^t * m with m odd, n is a k-th power only when k divides t and
/// m is a k-th power. When m = 1 the root is 2^(t / k). For an even k, the
/// root comes from may_be_kth_power, then integer_root. For an odd k, the
/// root comes from the low bits of m by the 2-adic method of Bernstein's
/// paper, section 21 (Algorithm K2 and Lemma 21.5): with f the bit length of
/// m and L = ceil(f / k), a true root of m has exactly L bits and is the r of
/// two_adic_root(m, k, L). Any other r is ruled out. Then r^k and m are
/// compared modulo 2^min(f, 2L + 64), the first step of Bernstein's
/// Algorithm C2, which rules out nearly every r that is not the root at the
/// cost of a short power. For odd k below two_adic_screen_exponent, and for
/// every odd k when n has fewer than two_adic_screen_bits bits,
/// may_be_kth_power runs first, as in section 22 of the paper ("Check the
/// character of residues of n").
///
/// Every root returned is checked with r^k = n in full.
std::optional<Words> exact_root(const Words& n, unsigned k);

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
/// n). For a public modulus n = p * q with public exponent e and private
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
