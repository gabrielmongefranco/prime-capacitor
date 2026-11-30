/*
This file is part of Prime Capacitor
factor-finding.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Methods that look for one factor of a large odd composite number:
         Pollard's p - 1 method, Williams' p + 1 method, and the elliptic
         curve method (ECM) on Montgomery curves, each with a first stage up to
         a bound B1 and a second stage over the primes up to a bound B2. Also
         holds the table of B1, B2, and curve counts that GMP-ECM recommends
         for each size of factor.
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

#ifndef PRIME_CAPACITOR_FACTOR_FINDING_HPP
#define PRIME_CAPACITOR_FACTOR_FINDING_HPP

#include <array>
#include <cstdint>
#include <optional>

#include "big-number-arithmetic.hpp"
#include "prime-table.hpp" // odd_prime_generator_limit, which the rules below name.

namespace prime_capacitor::detail {

// Each method below looks for a prime factor p of n for which a group with
// about p elements has an order made of small primes. The first stage raises
// a starting element to every prime power up to B1. The second stage then
// tries each prime from just above B1 up to B2 as the one remaining factor of
// the order. A method that succeeds returns a factor d of n with 1 < d < n.
// The factor is not always prime: when several primes of n are found in the
// same step, d is their product. A method that finds nothing returns no
// value; that proves nothing about n.
//
// Rules shared by the three methods:
//
// - n must be odd and at least 3. Zero words at the top are ignored. The
//   methods are meant for composite numbers that are not perfect powers and
//   have no small prime factors, which the caller removes first by trial
//   division. A prime n gives no value.
// - b1 must be at least 2. The second stage runs only when b2 is above b1.
//   Both bounds must be below odd_prime_generator_limit, about 1.1 * 10^12,
//   which is the largest bound the prime sieve accepts.
// - Each method checks the greatest common divisor with n after every few
//   thousand primes. When a check returns n itself, because every prime of n
//   was found at once, the method repeats those primes one at a time from the
//   last good check, so that the primes of n can still come out one by one.
//
// Each throws std::invalid_argument when an argument breaks the rules above,
// and std::bad_alloc when memory runs out. Each call keeps all its state in
// local variables, so several threads can call these functions at once.

// ### Factor Finding ###

/// Pollard's p - 1 method, with 3 as the starting value. Finds a prime p of n
/// when the order of 3 modulo p, a divisor of p - 1, divides the product of
/// the prime powers up to b1, times at most one prime above b1 and up to b2.
/// The second stage also catches a few other orders; see stage_two_step.
std::optional<Words> pollard_p_minus_1(const Words& n, std::uint64_t b1, std::uint64_t b2);

/// The most starting values that williams_p_plus_1 tries.
inline constexpr unsigned maximum_p_plus_1_seeds = 10;

/// Williams' p + 1 method, run once for each of the first seeds starting
/// values in the list 2/7, 6/5, 3, 4, 5, 6, 8, 9, 10, 11. For a starting
/// value P, the method finds a prime p of n when P^2 - 4 is not a square
/// modulo p and p + 1 has the same smoothness that pollard_p_minus_1 needs
/// of p - 1. When P^2 - 4 is a square modulo p, it works on p - 1 instead.
/// About half of the starting values are not squares modulo a given p, so
/// each value adds a fresh chance. The values in the list give P^2 - 4 with
/// different square-free parts (-3, -1, 5, 3, 21, 2, 15, 77, 6, and 13), so
/// no two of them behave the same for every p. 2/7 and 6/5 come first
/// because, as the GMP-ECM README notes, they make the group order divisible
/// by 6 and by 4, which gives them a slightly better chance. seeds must be
/// from 1 to maximum_p_plus_1_seeds.
std::optional<Words> williams_p_plus_1(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned seeds);

/// The elliptic curve method on curves in Montgomery form,
/// b y^2 = x^3 + A x^2 + x, using only the x coordinate. It tries
/// curve_count curves, with Suyama's parameter sigma equal to first_sigma,
/// first_sigma + 1, and so on. Each curve finds a prime p of n when the order
/// of its starting point modulo p has the smoothness that pollard_p_minus_1
/// needs of p - 1. Suyama's curves have 12 dividing their order, and the
/// order of a curve modulo p is spread from p + 1 - 2 sqrt(p) to
/// p + 1 + 2 sqrt(p), so new curves keep giving new chances.
///
/// The first stage multiplies the point by the prime powers up to b1 with the
/// Montgomery ladder, and the second stage uses the standard continuation:
/// each prime q from b1 to b2 is written as q = m D +- j, and the method
/// compares the x coordinates of m D times the point with j times the point.
/// A curve whose setup needs the inverse of a number that shares a factor
/// with n returns that factor at once.
///
/// first_sigma must be at least 6, which avoids 0, 1, 3, and 5: sigma = 0
/// divides by zero, and 1, 3, and 5 give A = 2 or A = -2, where the curve
/// has a repeated root and is not an elliptic curve. first_sigma +
/// curve_count must stay below 2^63.
std::optional<Words> ecm(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned curve_count,
                         std::uint64_t first_sigma);

/// The step D of the standard continuation for these bounds: the largest of
/// 2, 6, 30, 210, 2310, and 30030 whose half is at most b1 and whose square
/// is at most 10 (b2 - b1). Each prime q of the second stage is handled as
/// q = m D +- j with j at most D / 2, and one comparison covers both m D - j
/// and m D + j. The baby steps cost about D / 10 operations and the giant
/// steps (b2 - b1) / D, so a D near the square root of 10 (b2 - b1) keeps
/// both small next to the one multiplication for each prime. Every prime q
/// of the second stage is above b1, so a D of at most 2 b1 keeps m at 1 or
/// more. Each prime factor of these D is at most D / 2, and so at most b1,
/// which makes q, and with it j, prime to D. The tests use this to predict
/// exactly which numbers the second stage catches.
std::uint64_t stage_two_step(std::uint64_t b1, std::uint64_t b2) noexcept;

// ### Recommended Bounds ###

/// One row of the table of recommended ECM bounds.
struct EcmScheduleRow {
    unsigned factor_digits;          // The size of the factor the row aims for, in decimal digits.
    std::uint64_t b1;                // The bound of the first stage.
    std::uint64_t gmp_ecm_b2;        // The bound of the second stage that GMP-ECM uses with b1.
    unsigned expected_curves;        // Curves expected to find a factor of that size, with gmp_ecm_b2.
};

/// The bounds and curve counts that GMP-ECM recommends for finding a factor
/// of each size, copied from Table 1 in section 2 of the GMP-ECM README:
///
///   https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/README
///
/// read on 2026-11-30, from the master branch of the GMP-ECM repository at
/// version 7.0.7 (the version in its configure.ac), where the README was last
/// changed by commit 216d5809 of 2024-06-20.
///
/// The curve counts are the "-power 1" column, which leaves out the extra
/// factors that the Brent-Suyama extension of GMP-ECM finds in stage 2. This
/// code has no such extension, so that column is the one that fits. After
/// that many curves, the README puts the chance of having missed a factor of
/// the stated size at exp(-1), about 37 percent, and after twice as many at
/// exp(-2), about 14 percent.
///
/// GMP-ECM reaches these B2 values with a fast stage 2 based on polynomial
/// arithmetic. The standard continuation here costs about one multiplication
/// for each prime up to B2, so its second stage takes longer than the first
/// with these values. Measured on 2026-11-30 on an Intel Xeon processor with
/// BMI2, ADX, and AVX-512 IFMA, built with GCC 13.3 at -O3, for one curve on
/// a number of 287 bits:
///
///   row:        B1        B2            stage 1    stage 2
///   25 digits:  50,000    13,000,000    0.037 s    0.062 s
///   30 digits:  250,000   130,000,000   0.22 s     0.55 s
///
/// A caller may therefore choose a smaller B2 and run more curves than the
/// table states. The B2 values of the rows for 60 and 65 digits are above
/// odd_prime_generator_limit, so those rows need a smaller B2 here.
inline constexpr std::array<EcmScheduleRow, 10> gmp_ecm_schedule = {{
    {20, 11000, 1900000, 74},
    {25, 50000, 13000000, 221},
    {30, 250000, 130000000, 453},
    {35, 1000000, 1000000000, 984},
    {40, 3000000, 5700000000, 2541},
    {45, 11000000, 35000000000, 4949},
    {50, 43000000, 240000000000, 8266},
    {55, 110000000, 780000000000, 20158},
    {60, 260000000, 3200000000000, 47173},
    {65, 850000000, 16000000000000, 77666},
}};

/// The same README section advises, for a target size with bound B1, to run
/// the p - 1 method once with 10 B1, then the p + 1 method 3 times with 5 B1,
/// each with the default B2, before the ECM curves. These are those numbers.
inline constexpr std::uint64_t gmp_ecm_p_minus_1_b1_multiplier = 10;
inline constexpr std::uint64_t gmp_ecm_p_plus_1_b1_multiplier = 5;
inline constexpr unsigned gmp_ecm_p_plus_1_runs = 3;

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_FACTOR_FINDING_HPP
