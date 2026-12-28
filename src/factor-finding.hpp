/*
This file is part of Prime Capacitor
factor-finding.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-01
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
#include <cstddef>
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
// - b1 must be at least 2 and below odd_prime_generator_limit, about
//   1.1 * 10^12, which is the largest bound the prime sieve accepts. b2 must
//   be at most maximum_polynomial_stage_two_bound, 2^50.
// - The second stage runs only when b2 is above b1, on one of the two paths
//   described below. With StageTwoKind::automatic and b2 at least
//   odd_prime_generator_limit, it is the polynomial second stage, which needs
//   polynomial_stage_two_plan(b1, b2, words of n, false) to have a value.
//   With StageTwoKind::automatic and a smaller b2, it is the polynomial
//   second stage when polynomial_stage_two_plan(b1, b2, words of n) has a
//   value whose level is at least polynomial_stage_two_minimum_level, and
//   the standard continuation otherwise. The standard continuation needs b2
//   below odd_prime_generator_limit. StageTwoKind::polynomial needs the plan with
//   apply_threshold false, which exists when b1 is at least 1,155 and n has
//   at most 137 words, about 8,700 bits.
// - Each method checks the greatest common divisor with n after every few
//   thousand primes. When a check returns n itself, because every prime of n
//   was found at once, the method repeats those primes one at a time from the
//   last good check, so that the primes of n can still come out one by one.
//   The polynomial second stage does the same with its values, as described
//   below.
//
// Each throws std::invalid_argument when an argument breaks the rules above,
// before it tries any curve or starting value, and std::bad_alloc when
// memory runs out. Each call keeps all its state in local variables, so
// several threads can call these functions at once.
//
// ### The Two Second Stages ###
//
// Both second stages write the numbers to try as i d - j and i d + j, with a
// step d, giant steps i, and baby steps j, and compare the value of the
// element at i d with the value at j: their difference is 0 modulo a prime p
// of n exactly when the order of the element modulo p divides i d - j or
// i d + j. For the p - 1 and p + 1 methods the values are V_(i d) and V_j
// of a Lucas sequence, since x^a + x^-a - x^b - x^-b =
// (x^a - x^b)(1 - x^(-a-b)); for the curves they are the x coordinates of
// i d Q and j Q.
//
// The standard continuation (stage_two_step) multiplies the differences for
// each prime q from b1 to b2 together, one multiplication for each prime.
//
// The polynomial second stage, Montgomery's FFT continuation, tests every
// pair (i, j) with a fixed number of polynomial operations per block of
// giant steps instead. It follows chapter 8 of R. P. Brent, A. Kruppa, and
// P. Zimmermann, "FFT extension for algebraic-group factorization
// algorithms", in Topics in Computational Number Theory Inspired by Peter L.
// Montgomery (J. W. Bos and A. K. Lenstra, eds.), Cambridge University
// Press, 2017, pages 189-205, sections 8.2 and 8.3,
// https://maths-people.anu.edu.au/brent/pd/rpb264.pdf , and the function
// stage2 in the file stage2.c of GMP-ECM,
// https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/stage2.c . Its step is
// d = 2310 * 2^a for a level a from 0 to 8, and its baby steps are the set
// T = {j : 1 <= j < d / 2, gcd(j, d) = 1}, which has dF = 240 * 2^a members
// (section 8.2.4 of the chapter). F is the product of X - x_j over T. Each
// block of dF giant steps gives G, the product of X - y_i over the block,
// and the stage keeps H, the product of G - F over the blocks so far,
// modulo F. At the end, H(x_j) for each j is the product of x_j - y_i over
// every giant step i, because F(x_j) = 0. The method multiplies those
// values together and takes the greatest common divisor with n.
//
// polynomial_stage_two_plan below gives the step, the giant steps, and the
// highest prime covered. Every prime q with b1 < q <= covered_b2 is
// i d +- j for a giant step i and a j in T: q is above b1 >= d / 2 >= 1,155,
// so q is prime to d, whose primes are 2, 3, 5, 7, and 11. So is
// j = |q - i d| for the nearest multiple i d, and j is at most d / 2. It is
// below d / 2, because d / 2 is a multiple of 3 and j is not. The
// polynomial stage finds p when the order left after the
// first stage divides i d - j or i d + j for some giant step i of the plan
// and some j in T.
//
// When the product of all the values gives n, the method looks at the
// values in the order of T, multiplying them together and checking the
// greatest common divisor after each group of 256 and then after each value,
// and returns the first proper factor. When one value alone is 0 modulo n,
// it walks the giant steps again for that j alone, in order, and returns the
// first proper factor there, leaving out a difference that is 0 modulo n by
// itself; if none comes out, it leaves that value out and goes on.
//
// GMP-ECM also uses the Brent-Suyama extension, which replaces i d and j by
// f(i d) and f(j) for a polynomial f such as a Dickson polynomial, and so
// also catches some orders with a second large prime. It is left out here.
// Its gain is small: Table 1 of the GMP-ECM README shows 5 to 12 percent
// fewer curves for the rows from 30 to 65 digits (453 against 430 at 30
// digits, 47173 against 42017 at 60), and 0 to 3 percent for 20 and 25
// digits. It costs more than that. The values f(i d) Q come from tables of
// finite differences (section 8.2.4 of the chapter), which add points whose
// difference is not known, and the x coordinate alone cannot do that, so
// GMP-ECM changes to Weierstrass form before stage 2 (the function
// montgomery_to_weierstrass in its file ecm.c,
// https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/ecm.c ) and makes each
// value with one affine addition for each degree of f. For the Dickson
// polynomial of degree 30 of the rows from 55 digits on, that is about 30
// additions of about 6 multiplications modulo n each, with the inversions
// shared, so about 5.8 microseconds at 287 bits, where one multiplication
// took 32 nanoseconds on the computer described under gmp_ecm_schedule.
// Each giant step of the polynomial stage took about 21 microseconds there
// at dF = 61,440 (1.30 seconds per block), so the extension would add about
// 27 percent to stage 2 of the 65-digit row and about 13 percent to each of
// its curves, for about 11 percent fewer curves (69408 against 77666).
//
// Montgomery and Kruppa's faster second stage for the p - 1 and p + 1
// methods (P. L. Montgomery and A. Kruppa, "Improved Stage 2 to P+/-1
// Factoring Algorithms", ANTS-VIII, LNCS 5011, Springer, 2008, pages
// 180-195, https://inria.hal.science/inria-00188192 ) is not used either;
// those methods share the second stage of the curves.

// ### Second-Stage Choice ###

/// The largest b2 that any method accepts: 2^50 = 1,125,899,906,842,624.
/// Larger values throw std::invalid_argument.
inline constexpr std::uint64_t maximum_polynomial_stage_two_bound = std::uint64_t{1} << 50;

/// One row of polynomial_stage_two_thresholds.
struct PolynomialStageTwoThreshold {
    std::size_t maximum_words;   // The largest modulus the row covers, in 64-bit words.
    std::uint64_t minimum_range; // The smallest b2 - b1 at which the automatic choice takes the polynomial stage.
};

/// The automatic choice below odd_prime_generator_limit uses the polynomial
/// second stage only when b2 - b1 is at least the minimum range for the size
/// of n: the minimum range of the first row whose maximum_words is at least
/// the number of words of n, or of the last row for a larger n. The
/// polynomial stage costs more next to the standard continuation as n
/// grows, so the minimum range grows with n.
///
/// Each minimum range is the smallest measured range at which the
/// polynomial stage was not slower, at that range and at every larger range
/// measured, on the computer described under gmp_ecm_schedule.
///
/// The first row comes from one curve of ECM on a number of 287 bits (5
/// words), stage 2 in seconds (median of 3 or 5 runs), standard
/// continuation against polynomial stage:
///
///   b2 - b1:        5,000,000     10,000,000    20,000,000    50,000,000    100,000,000
///   b1 = 50,000:    0.025/0.033   0.050/0.044   0.093/0.076   0.224/0.110   0.445/0.173
///   b1 = 250,000:   0.025/0.033   0.049/0.044   0.090/0.076   0.224/0.111   0.447/0.171
///
/// The other rows come from the p - 1 method with B1 = 50,000 on a random
/// odd number of maximum_words words with no prime factor below 10^7, whole
/// calls in seconds (stage 1 is the same on both paths), the smallest of 3
/// runs up to 24 words, of 2 at 32 to 64 words, and one run at 128 words:
///
///   words   below the minimum range     at the minimum range        larger ranges
///   7       10,000,000: 0.071/0.078     15,000,000: 0.101/0.095     20,000,000: 0.131/0.131; 30,000,000: 0.189/0.149
///   12      20,000,000: 0.232/0.278     30,000,000: 0.333/0.318     50,000,000: 0.532/0.400; 100,000,000: 1.040/0.613
///   16      30,000,000: 0.477/0.518     40,000,000: 0.620/0.585     50,000,000 to 100,000,000: faster
///   24      30,000,000: 0.890/1.087     50,000,000: 1.421/1.369     100,000,000: 2.713/2.102
///   32      50,000,000: 2.299/2.387     70,000,000: 3.133/2.875     100,000,000: 4.378/3.657
///   48      50,000,000: 4.919/5.442     70,000,000: 6.701/6.567     100,000,000 and 150,000,000: faster
///   64                                  70,000,000: 11.746/11.368   100,000,000 to 200,000,000: faster
///   128     50,000,000: 36.375/36.443   70,000,000: 49.657/43.855   100,000,000 to 200,000,000: faster
///
/// The same p - 1 calls agreed with the first row: at 10,000,000 the
/// polynomial stage was not slower at 1 to 5 words (0.052/0.051 at 5
/// words). At 6 words it was slower at 10,000,000 (0.061/0.065) and not
/// slower from 15,000,000 on. At 8 words it was slower at 20,000,000
/// (0.138/0.153) and faster at 30,000,000 (0.200/0.175), so 8 words share
/// the row of 12. One curve of ECM, the smallest of 2 runs, gave for the
/// range below the minimum range and the minimum range 0.129/0.133 and
/// 0.162/0.151 at 7 words, 0.357/0.394 and 0.468/0.433 at 12 words,
/// 0.683/0.694 and 0.837/0.763 at 16 words, 1.283/1.437 and 1.853/1.735 at
/// 24 words, and 3.020/2.983 and 3.949/3.499 at 32 words, where ECM was
/// about 1 percent faster on the polynomial stage below the minimum range
/// and the p - 1 method was not. The last row was
/// measured up to 128 words and covers every larger n, up to the 137 words
/// at which plans stop.
inline constexpr std::array<PolynomialStageTwoThreshold, 6> polynomial_stage_two_thresholds = {{
    {5, 10000000},
    {7, 15000000},
    {12, 30000000},
    {16, 40000000},
    {24, 50000000},
    {137, 70000000},
}};

/// The minimum range of the automatic choice for a modulus of
/// modulus_words words, from polynomial_stage_two_thresholds.
constexpr std::uint64_t polynomial_stage_two_threshold(std::size_t modulus_words) noexcept {
    for (const PolynomialStageTwoThreshold& row : polynomial_stage_two_thresholds) {
        if (modulus_words <= row.maximum_words) {
            return row.minimum_range;
        }
    }
    return polynomial_stage_two_thresholds.back().minimum_range;
}

/// The automatic choice below odd_prime_generator_limit uses the polynomial
/// second stage only when its plan reaches at least this level a. At level
/// 0, with dF = 240, the polynomial work for each giant step costs about as
/// much as the standard continuation. Measured as above, stage 2 with
/// B1 = 1,155 and B2 = 10^9, where the plan has a = 0, took 4.24 to 4.41
/// seconds on the polynomial stage and 4.11 to 4.43 seconds on the standard
/// continuation, in 4 runs of each; with B1 = 2,310, where the plan has
/// a = 1, it took 2.41 to 2.44 seconds against 4.12.
inline constexpr std::uint64_t polynomial_stage_two_minimum_level = 1;

/// The polynomial second stage plans to use at most about this much memory:
/// 256 MiB.
inline constexpr std::uint64_t polynomial_stage_two_memory_limit = std::uint64_t{256} << 20;

/// The plan takes the smallest step whose stage needs at most this many
/// blocks of giant steps. Measured as above, stage 2 of the rows for 30, 35,
/// and 40 digits took 0.27, 0.74, and 3.09 seconds with a target of 2; 0.20,
/// 0.74 to 0.77, and 1.93 seconds with 4; and 0.20, 0.59 to 0.67, and 1.92
/// seconds with 8. At 1,024 bits the 35-digit row took 4.29 seconds with 4
/// and 3.92 seconds with 8. The other rows have the same plans with 4 and 8.
inline constexpr std::uint64_t polynomial_stage_two_target_blocks = 8;

/// The second stage that a method uses when b2 is above b1.
enum class StageTwoKind {
    automatic,             // The choice described in the rules at the top of this file.
    standard_continuation, // One multiplication for each prime; needs b2 below odd_prime_generator_limit.
    polynomial             // The polynomial stage; needs a plan with the threshold left out.
};

/// The plan of a polynomial second stage. Every field is a 64-bit count, so
/// the struct is the same on every platform.
struct PolynomialStageTwoPlan {
    std::uint64_t level;           // a, from 0 to 8.
    std::uint64_t step;            // d = 2310 * 2^a.
    std::uint64_t block_size;      // dF = 240 * 2^a, the size of T and the giant steps in each block.
    std::uint64_t first_giant;     // i0, the giant step of b1 + 1; at least 1.
    std::uint64_t block_count;     // Blocks of dF giant steps.
    std::uint64_t last_giant;      // i0 + block_count * dF - 1.
    std::uint64_t covered_b2;      // last_giant * d + d / 2 - 1, at least b2.
    std::uint64_t ntt_prime_count; // Transform primes for a product of dF + 1 coefficients.
    std::uint64_t memory_bytes;    // The estimate that the plan keeps below the limit.
};

/// The plan of the polynomial second stage for these bounds and a modulus of
/// modulus_words words, or no value when there is none: when b2 <= b1,
/// b1 < 1,155, b2 > maximum_polynomial_stage_two_bound, or, with
/// apply_threshold, b2 - b1 < polynomial_stage_two_threshold(modulus_words).
///
/// For a = 0, 1, ..., 8, with d = 2310 * 2^a and dF = 240 * 2^a, the rule
/// stops before an a with d / 2 > b1, with more than maximum_ntt_primes
/// transform primes for dF + 1 coefficients of 64 * modulus_words bits, or
/// with a memory estimate above polynomial_stage_two_memory_limit. Otherwise
/// it takes i0 = (b1 + 1 + d / 2) / d, the giant step of b1 + 1, which is at
/// least 1 because d / 2 <= b1, and i1 = (b2 + d / 2) / d, the giant step of
/// b2, then ceil((i1 - i0 + 1) / dF) blocks. It keeps that a, and stops
/// there when the blocks are at most polynomial_stage_two_target_blocks.
/// The result is the last a kept.
///
/// The memory estimate, in bytes, is
/// (8 k + 40) * dF * (ceil(log2 dF) + 20) + 16 * s * L, for k words, s
/// transform primes, and L the smallest power of two of at least 2 dF + 1.
/// The first term counts the coefficients, at 8 k bytes of data and about 40
/// bytes of vector and memory allocator overhead each: about
/// dF (ceil(log2 dF) + 1) for the product tree of the baby steps, and 19 dF
/// more for the baby steps, the reciprocal of F, H, the giant steps, the
/// polynomials of a block, the products and remainders in flight, the levels
/// of the evaluation, and memory that the allocator keeps after it is freed.
/// The second term counts the roots of unity and the residues of one
/// transform product. The measured peak of the resident memory of a whole
/// program running one curve, on the computer described under
/// gmp_ecm_schedule, was below the estimate in every case measured: at 287
/// bits, 76.6 MiB against 93.0 MiB at a = 7 and 155.0 MiB against
/// 190.8 MiB at a = 8; at 512 bits, 220.1 to 227.7 MiB for one curve in 3
/// runs and 213.7 MiB for p - 1, against 255.4 MiB at a = 8 with 3 blocks;
/// at 1,024 bits, 90.5 MiB against 100.7 MiB at a = 6 and 182.3 MiB against
/// 206.3 MiB at a = 7, with 4 and with 27 blocks; and at 6,400 bits, 221.9
/// MiB for one curve and 213.8 MiB for p - 1, against 255.8 MiB at a = 5
/// with 3 blocks. The plans at 512 and 6,400 bits are the two whose estimates
/// come closest to the limit.
std::optional<PolynomialStageTwoPlan> polynomial_stage_two_plan(std::uint64_t b1, std::uint64_t b2,
                                                                std::size_t modulus_words,
                                                                bool apply_threshold = true) noexcept;

// ### Factor Finding ###

/// The most starting values that pollard_p_minus_1 tries.
inline constexpr unsigned maximum_p_minus_1_bases = 8;

/// Pollard's p - 1 method, with 3 as the starting value. Finds a prime p of n
/// when the order of 3 modulo p, a divisor of p - 1, divides the product of
/// the prime powers up to b1, times at most one prime above b1 and up to b2.
/// The second stage also catches a few other orders; see stage_two_step and
/// polynomial_stage_two_plan.
///
/// bases, from 1 to maximum_p_minus_1_bases, is how many starting values the
/// method may try. A second one is reached only when the first raised its
/// power to 1 modulo every prime factor of n at once, which finds nothing
/// and says nothing about n: the greatest common divisor is n itself. That
/// happens when the order of the starting value divides the bound's product
/// at every prime factor, and another starting value usually has a larger
/// order at one of them. For n = p q with p - 1 dividing the product and
/// q - 1 not, a starting value taken at random separates the two with
/// probability at least one half, so a few are enough.
///
/// A run that simply reaches the end of its bounds is not retried, because
/// another starting value would run the same bounds again for a smaller
/// chance. So bases above 1 costs nothing except in the case it is for.
std::optional<Words> pollard_p_minus_1(const Words& n, std::uint64_t b1, std::uint64_t b2, StageTwoKind kind,
                                       unsigned bases);

/// The same with one starting value.
std::optional<Words> pollard_p_minus_1(const Words& n, std::uint64_t b1, std::uint64_t b2, StageTwoKind kind);

/// The same with StageTwoKind::automatic and one starting value.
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
std::optional<Words> williams_p_plus_1(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned seeds,
                                       StageTwoKind kind);

/// The same with StageTwoKind::automatic.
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
/// Montgomery ladder, and the second stage compares the x coordinates of
/// i d times the point with j times the point, as described above. A curve
/// whose setup needs the inverse of a number that shares a factor with n
/// returns that factor at once.
///
/// first_sigma must be at least 6, which avoids 0, 1, 3, and 5: sigma = 0
/// divides by zero, and 1, 3, and 5 give A = 2 or A = -2, where the curve
/// has a repeated root and is not an elliptic curve. first_sigma +
/// curve_count must stay below 2^63.
std::optional<Words> ecm(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned curve_count,
                         std::uint64_t first_sigma, StageTwoKind kind);

/// The same with StageTwoKind::automatic.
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
/// arithmetic, and so does the polynomial second stage here, which the
/// automatic choice uses for every row from 30 digits on, and for the
/// 25-digit row on numbers of up to 5 words (320 bits), by the minimum
/// ranges in polynomial_stage_two_thresholds. The B2 values of
/// the rows for 60 and 65 digits are above odd_prime_generator_limit, which
/// only the polynomial second stage accepts. Measured on 2026-11-30 and
/// 2026-12-01 on an Intel Xeon processor with BMI2, ADX, and AVX-512 IFMA,
/// on one core, built with GCC 13.3 at -O3, for one curve on a number of 287
/// bits with the automatic choice (median of 3 runs up to 35 digits, one run
/// above):
///
///   row:        B1            B2                    stage 1    stage 2
///   20 digits:  11,000        1,900,000             0.008 s    0.010 s
///   25 digits:  50,000        13,000,000            0.037 s    0.049 s
///   30 digits:  250,000       130,000,000           0.18 s     0.20 s
///   35 digits:  1,000,000     1,000,000,000         0.73 s     0.67 s
///   40 digits:  3,000,000     5,700,000,000         2.3 s      1.9 s
///   45 digits:  11,000,000    35,000,000,000        8.2 s      4.9 s
///   50 digits:  43,000,000    240,000,000,000       33 s       13 s
///   55 digits:  110,000,000   780,000,000,000       82 s       34 s (estimated)
///   60 digits:  260,000,000   3,200,000,000,000     192 s      121 s (estimated)
///   65 digits:  850,000,000   16,000,000,000,000    625 s      579 s (estimated)
///
/// The rows for 55 to 65 digits were not run whole. Their stage 2 times are
/// estimated from the plans at a = 8, with 22, 89, and 441 blocks: 1.30
/// seconds for each block plus 5.7 seconds for the work outside the blocks,
/// both measured from plans of 3 and 7 blocks. Their stage 1 times were
/// measured. The 20-digit row uses the standard continuation. On the
/// standard continuation alone, stage 2 of the 30-digit row took 0.58 s. At
/// 1,024 bits, stage 2 of the 30-digit row took 1.16 s, against 1.94 s on
/// the standard continuation, and of the 40-digit row 11.6 s, with 11.5 s
/// for stage 1.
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
