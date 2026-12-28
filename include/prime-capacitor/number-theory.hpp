/*
This file is part of Prime Capacitor
number-theory.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-27
Summary: C++17 interface for factoring 64-bit and large integers, for
         removing the small prime factors of large integers, for finding one
         factor with the p - 1, p + 1, and elliptic curve methods, for
         certified orders that say where every prime factor of a part lies,
         for Miller's method, and for exact helpers modulo a prime: square
         and k-th roots, primitive roots, sums of squares, primes in a
         progression, and proven prime count bounds.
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

#ifndef PRIME_CAPACITOR_NUMBER_THEORY_HPP
#define PRIME_CAPACITOR_NUMBER_THEORY_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "big-integer.hpp"
#include "prime-capacitor.h"

namespace prime_capacitor {

// ### Factoring ###

/// One prime factor and the number of times it divides a number.
struct PrimeFactor {
    std::uint64_t prime;
    unsigned exponent;
};

inline bool operator==(const PrimeFactor& a, const PrimeFactor& b) noexcept {
    return a.prime == b.prime && a.exponent == b.exponent;
}
inline bool operator!=(const PrimeFactor& a, const PrimeFactor& b) noexcept { return !(a == b); }

/// The most distinct primes a 64-bit number can have: 15. The product of the
/// first 16 primes is above 2^64.
inline constexpr std::size_t maximum_distinct_prime_factors = PC_MAX_PRIME_FACTORS_U64;

/// Factor. Returns the prime factorization of n as primes in ascending order,
/// each with its exponent. factor(360) is {2, 3}, {3, 2}, {5, 1}. factor(1) is
/// an empty list, because 1 is the product of no primes. The answer is exact.
///
/// Small primes are removed by trial division, and the rest is split with
/// Pollard's rho method in Brent's form. Before returning, the library checks
/// that every prime passes is_prime and that the factors multiply back to n.
/// Inputs near 10^12 take about 1.6 microseconds on average, and inputs
/// near 2^63 about 16. The slowest are products of two primes near 2^32,
/// which take about half a millisecond, because the rho method needs about
/// the square root of the smaller prime in steps.
///
/// Throws std::invalid_argument when n is 0, std::bad_alloc when memory runs
/// out, and InternalError only if the library detects a defect in itself. Safe
/// to use from several threads at once. It does not run in constant time, so
/// do not use it on values that must stay secret.
PRIME_CAPACITOR_API std::vector<PrimeFactor> factor(std::uint64_t n);

/// Called by factor_range for each number with its factorization. Return true
/// to go on to the next number, or false to stop.
using FactorVisitor = std::function<bool(std::uint64_t n, const std::vector<PrimeFactor>& factors)>;

/// Factor a range. Calls visit once for each n from first to last, both
/// included, in ascending order, with the same factorization that factor(n)
/// returns. Stops early when visit returns false.
///
/// The range is sieved in blocks with the primes up to a limit that depends
/// on the length of the range, and each part left over is finished like
/// factor. Up to about 10^12 the sieve leaves only primes, and a long range
/// costs about a tenth as much per number as separate calls to factor. Near
/// 2^64 most of the time goes to the parts left over, and the gain is small.
/// The memory stays near 10 megabytes however long the range is.
///
/// Throws std::invalid_argument when first is 0 or above last or when visit
/// is empty, std::bad_alloc when memory runs out, InternalError only if the
/// library detects a defect in itself, and any exception that visit throws.
/// Safe to use from several threads at once.
PRIME_CAPACITOR_API void factor_range(std::uint64_t first, std::uint64_t last, const FactorVisitor& visit);

/// Prime power. Returns the prime p and the exponent e when n is p^e with e
/// at least 2, such as {2, 6} for 64. Returns no value for 0, 1, a prime, or a
/// number with two different prime factors. Never throws. Safe to use from
/// several threads at once.
PRIME_CAPACITOR_API std::optional<PrimeFactor> prime_power(std::uint64_t n) noexcept;

// ### Small Prime Factors Of Large Numbers ###

/// The largest bound that factor_with_bound and SmallPrimeProducts accept:
/// 2^24, which is 16,777,216. There are 1,077,871 primes up to it.
inline constexpr std::uint64_t maximum_factor_bound = std::uint64_t{1} << 24;

/// The largest cofactor, in bits, that factor_with_bound and
/// SmallPrimeProducts give the strong probable-prime test to base 2: 8,192.
///
/// The test takes one modular squaring per bit of the cofactor, so its time
/// grows with the cube of the cofactor's length, while the time to find the
/// small primes grows much more slowly. On one core of a 2026 Intel Xeon
/// processor the test took about 0.1 seconds at 8,192 bits, 0.7 seconds at
/// 16,384 bits, and 6 seconds at 32,768 bits, against a few milliseconds to
/// find the primes up to 2^16 at those sizes. A larger cofactor is returned
/// untested, as CofactorKind::unknown.
///
/// The limit applies to this test alone. In factor, a part above it can
/// still be proven prime, or split, by a certified order, which costs a few
/// modular powers whatever the size; see FactorOptions::certified_orders.
inline constexpr std::size_t maximum_tested_cofactor_bits = 8192;

/// What is known about the cofactor of a BoundedFactorization: the part of n
/// that has no prime factor up to the bound.
enum class CofactorKind {
    /// The cofactor is 1, so the factors are the whole factorization of n.
    one,
    /// The cofactor is above 1 and proven prime. A cofactor below
    /// (bound + 1)^2 has no room for two primes above the bound, so it is
    /// prime. With bounds up to maximum_factor_bound such a cofactor is below
    /// 2^64 and is factored completely instead, so the functions below
    /// return one in that case.
    prime,
    /// The cofactor is proven composite: it failed the strong probable-prime
    /// test to base 2. Its prime factors are all above the bound.
    composite,
    /// The cofactor is at least 2^64 and either passed the strong
    /// probable-prime test to base 2, so it is very likely prime but not
    /// proven, or has more than maximum_tested_cofactor_bits bits and was not
    /// tested. Pass it to is_prime for an exact answer.
    unknown
};

/// The result of factoring with a bound: the prime factors up to the bound
/// and what is left.
///
/// n equals the product of each prime raised to its exponent, times the
/// cofactor. The factors are in ascending order. Every prime up to the bound
/// that divides n is in factors, and the cofactor has no prime factor up to
/// the bound. When the cofactor would be below 2^64, it is factored
/// completely with factor(), so factors can also hold primes above the
/// bound, the cofactor is 1, and the kind is CofactorKind::one.
struct BoundedFactorization {
    std::vector<PrimeFactor> factors;
    BigInteger cofactor;
    CofactorKind cofactor_kind = CofactorKind::one;
};

/// Factor with a bound. Finds every prime up to bound that divides n, with
/// its exponent, and returns them with the cofactor left over. For example,
/// with bound 1,000, 2^64 * 3 * 1,000,003 * 1,000,033 * (2^61 - 1) gives the
/// factors {2, 64} and {3, 1} and the cofactor 1,000,003 * 1,000,033 *
/// (2^61 - 1), which failed the strong probable-prime test, so its kind is
/// CofactorKind::composite. The answer is exact.
///
/// bound must be from 2 to maximum_factor_bound, and n at least 1. An n below
/// 2^64 is factored completely with factor(), whatever the bound.
///
/// For n of at most 6,080 bits (fewer than 96 words of 64 bits) the primes
/// are tried one at a time, each with about one multiplication per word of
/// n. Larger n build a SmallPrimeProducts for the bound and use it once; keep
/// a SmallPrimeProducts instead when factoring many numbers with one bound.
/// Near 96 words the two methods took about the same time for most bounds
/// measured; with some bounds, such as 2^16, the tree was faster from 48
/// words on, by less than a millisecond.
///
/// A cofactor of 2^64 or more and up to maximum_tested_cofactor_bits bits is
/// given the strong probable-prime test to base 2, which for such sizes
/// usually takes longer than finding the primes: about 0.1 seconds at 8,192
/// bits on the processor described at maximum_tested_cofactor_bits. A larger
/// cofactor is not tested. Before returning, the library checks that the
/// factors and the cofactor multiply back to n.
///
/// Throws std::invalid_argument when n is 0 or bound is outside its range,
/// std::bad_alloc when memory runs out, and InternalError only if the
/// library detects a defect in itself. Safe to use from several threads at
/// once. It does not run in constant time.
PRIME_CAPACITOR_API BoundedFactorization factor_with_bound(const BigInteger& n, std::uint64_t bound);

namespace detail {
class PrimeProductTree;
} // namespace detail

/// The primes up to a bound and a tree of their products, kept to find the
/// small prime factors of many large numbers quickly.
///
/// The bottom of the tree holds the primes, packed several to a 64-bit word,
/// and each node above holds the product of the two nodes below it, up to
/// nodes of about 4,096 words. factor takes the greatest common divisor of
/// the odd part of n and the product of every prime, found modulo n from the
/// top nodes, which holds each prime up to the bound that divides n. It then
/// walks down the tree to find those primes, and divides each one out.
///
/// The tree takes memory and time to build, both growing with the bound. On
/// one core of a 2026 Intel Xeon processor, the bound 2^20 takes about 0.015
/// seconds and 4 MB, and the largest bound, 2^24, about 0.2 seconds and
/// 65 MB. With the bound 2^24, finding the primes takes about 5
/// milliseconds for a random number of 1,024 bits and about 0.4 seconds for
/// one of 131,072 bits, against about 0.05 and 5 seconds for trying each
/// prime in turn. The strong probable-prime test of the cofactor adds to
/// that, as described at maximum_tested_cofactor_bits.
/// A number made of thousands of distinct primes near the bound takes
/// longer, about 2 seconds at 128,000 bits, because the tree is searched
/// along thousands of paths.
///
/// Copies share one tree, which never changes, so a copy is cheap and every
/// copy can be used by several threads at once.
class SmallPrimeProducts {
public:
    /// Builds the tree for the primes from 2 to bound. Throws
    /// std::invalid_argument when bound is below 2 or above
    /// maximum_factor_bound, and std::bad_alloc when memory runs out.
    PRIME_CAPACITOR_API explicit SmallPrimeProducts(std::uint64_t bound);

    /// Copies share the tree. These declarations also make a move copy, so
    /// an object that was moved from keeps its tree and still works.
    SmallPrimeProducts(const SmallPrimeProducts&) = default;
    SmallPrimeProducts& operator=(const SmallPrimeProducts&) = default;
    ~SmallPrimeProducts() = default;

    /// The bound given to the constructor.
    PRIME_CAPACITOR_API std::uint64_t bound() const noexcept;

    /// Factor with this bound: the same answer as factor_with_bound(n,
    /// bound()). Throws std::invalid_argument when n is 0, std::bad_alloc
    /// when memory runs out, and InternalError only if the library detects a
    /// defect in itself. Safe to use from several threads at once.
    PRIME_CAPACITOR_API BoundedFactorization factor(const BigInteger& n) const;

private:
    std::shared_ptr<const detail::PrimeProductTree> tree_;
};

// ### Factoring Large Numbers ###

/// What is known about one part of the answer of factor for a BigInteger.
enum class PartStatus {
    /// The part is proven prime.
    prime = PC_PART_PRIME,
    /// The part is proven composite, but neither the base-2 test nor the
    /// search exposed a divisor to split it with.
    composite = PC_PART_COMPOSITE,
    /// The part was neither proven prime nor proven composite, so it can be
    /// either. This happens when the part has more than
    /// maximum_tested_cofactor_bits bits, so it was not tested, or when it
    /// passed the strong probable-prime tests to bases 2 and 3 but has more
    /// than FactorOptions::maximum_proof_bits bits, so it was not proven
    /// prime. A part above maximum_tested_cofactor_bits bits is an exception
    /// when it is a Mersenne number 2^p - 1 or a Proth number k * 2^m + 1 and
    /// is within FactorOptions::maximum_proof_bits bits: those shapes have
    /// exact tests of their own, so such a part is proven prime or composite
    /// instead, unless the Proth test finds no usable base, which leaves the
    /// part unknown. Some composite numbers pass both probable-prime tests.
    /// Pass the part to is_prime for an exact answer. An unknown part is not
    /// searched.
    ///
    /// A certified order can settle a part of any shape that either limit
    /// would otherwise leave unknown, because it decides a part from a few
    /// modular powers and at most one square root rather than from a full
    /// test; see FactorOptions::certified_orders.
    unknown = PC_PART_UNKNOWN
};

/// One part of the answer of factor for a BigInteger: value raised to
/// exponent divides n, and status says whether value is prime.
struct FactorPart {
    BigInteger value;
    unsigned exponent = 1;
    PartStatus status = PartStatus::prime;
};

/// The largest search size that FactorOptions::search_digits accepts: 65
/// digits, the largest row of the curve table that the search follows.
inline constexpr unsigned maximum_search_digits = PC_MAXIMUM_SEARCH_DIGITS;

/// The largest number of certified orders that FactorOptions accepts: 8.
/// Every claim that is still alive costs one modular power, and one more for
/// each prime divisor of its order, on every part the search visits, so the
/// list is kept short on purpose.
inline constexpr std::size_t maximum_certified_orders = 8;

/// A claim that the base has the order order at every prime factor of the
/// number being factored, together with the distinct prime divisors of
/// order. The name says "order", not "certificate", because a certificate in
/// this library is a primality certificate; see primality-proof.hpp.
///
/// The claim is a hint, never a fact the answer rests on. factor re-proves it
/// against each part it holds, with arithmetic on that part alone, before it
/// draws any conclusion. A claim that is wrong for the number costs a few
/// modular powers and changes no answer. The claim does not say which number
/// it was proved against, and factor never asks.
///
/// Where such a claim comes from: a number given by a formula often tells you
/// the order before you know any factor. Every prime factor of the cyclotomic
/// value Phi_d(b) that does not divide d has order exactly d for the base b,
/// so a cofactor of b^d - 1 with the smaller cyclotomic values divided out
/// takes the claim {b, d, the prime divisors of d}. The library does not
/// discover such a claim by itself; the caller supplies it.
///
/// What factor does with a claim that passes on a part:
///
/// - Every prime factor p of that part is 1 modulo order, so p is at least
///   order + 1. When the part is below (F + 1)^2, where F is the least common
///   multiple of the orders that passed on it, the part has no room for two
///   such primes and is proven prime.
/// - Between (F + 1)^2 and F^3, one square root decides the part either
///   way. Three prime factors would not fit below F^3, so a composite part
///   is the product of exactly two primes, and that pair is the root of one
///   quadratic. Either the part is split into two primes, which are reported
///   as proven, or there is no such pair and the part is proven prime.
/// - A check that finds a factor strictly between 1 and the part splits
///   the part. The split is verified by division before it is used, and it
///   can find factors far larger than the search reaches.
/// - Above F^3, where nothing is decided, the order still says which sums
///   P + Q a split can have: every such sum is congruent to the part plus 1
///   modulo F^2. A short run of Fermat's method tries only those sums, which
///   splits a part whose two factors lie close together. That is the case
///   the elliptic curve search is worst at, so the two complement each
///   other. The run is a fixed small number of sums, and it finds a split
///   whose two factors differ by less than about the fourth root of the
///   part, times F. Even an order of 2, which any caller may claim for any
///   odd number, already reaches that far.
///
/// The research note docs/research-notes/factor-orders-and-power-forms.md
/// derives all four rules. For example, 4,033 is Phi_12(8), so the claim
/// {base 8, order 12, order_primes {2, 3}} passes for it, and 91 with the
/// claim {base 2, order 12, order_primes {2, 3}} splits off 7 instead of
/// passing, because 2 has order 3 at 7.
struct CertifiedOrder {
    /// The base b. At least 2, and at most maximum_big_integer_bits bits.
    BigInteger base;

    /// The claimed order of the base at every prime factor. At least 2, and
    /// at most maximum_big_integer_bits bits.
    BigInteger order;

    /// The distinct prime divisors of order, in ascending order, with no
    /// repeats. factor proves each one prime with is_prime, in standard mode
    /// and on FactorOptions::thread_count threads, and proves the list
    /// complete by dividing order by its entries until nothing is left. An
    /// incomplete list is refused rather than believed, because it is the
    /// one input that could otherwise make a wrong answer.
    ///
    /// Two things follow from that. The proof happens before any factoring
    /// and is not bounded by FactorOptions::maximum_proof_bits, so a large
    /// prime divisor makes even a trivial call slow. And it is standard
    /// mode, so outside the sizes where APR-CL decides the number, the
    /// bounded-base test is what proves these primes, exactly as elsewhere
    /// in factor; see is_prime for what each mode uses.
    std::vector<BigInteger> order_primes;
};

/// How much work factor does on a BigInteger. The defaults take about 2
/// seconds for a 512-bit number with no factor that the search finds; see
/// factor for the timings.
struct FactorOptions {
    /// The primes up to this bound are found exactly, as by
    /// factor_with_bound. From 2 to maximum_factor_bound. The default is
    /// 2^20, which is 1,048,576.
    std::uint64_t trial_division_bound = PC_DEFAULT_TRIAL_DIVISION_BOUND;

    /// The size, in decimal digits, of the prime factors that the search is
    /// set up to find. 0 turns the search off, so no time is spent looking
    /// for a factor. A part can still be split without the search, when the
    /// strong probable-prime test to base 2 exposes a divisor of it as a
    /// by-product of work it has already done. The divisor itself is nearly
    /// free, but splitting is not: the two new parts go through the rest of
    /// the steps, so a part that splits can cost one or two primality proofs
    /// of parts no larger than maximum_proof_bits. See step 3 of factor.
    /// Other values from 1 to maximum_search_digits are rounded up to the
    /// next row of the curve table: 20, 25, 30, and so on to 65. Each row
    /// takes several times as long as the one before it. The default is 20.
    unsigned search_digits = PC_DEFAULT_SEARCH_DIGITS;

    /// The largest part, in bits, that is proven prime with is_prime. A part
    /// that passes the base-2 and base-3 tests and is larger than this is
    /// reported as PartStatus::unknown. This size also decides whether a part
    /// above maximum_tested_cofactor_bits bits that is a Mersenne or Proth
    /// number is settled by the exact test for its shape; a part above it is
    /// left unknown. From 0 to maximum_big_integer_bits. The
    /// default is 1,024 bits, for which a proof takes about 2 seconds on one
    /// core with the AVX-512 IFMA instructions and about 10 seconds without
    /// them. The proof time grows quickly with the size; see is_prime. The
    /// Mersenne and Proth tests cost about one modular exponentiation, far
    /// less than a general proof, but their time still grows quickly with the
    /// size too, so a budget near maximum_big_integer_bits can leave factor
    /// running for minutes on a part of one of those shapes. The Lucas-Lehmer
    /// test on 2^44497 - 1, for example, takes about 2.4 seconds on one core.
    std::size_t maximum_proof_bits = PC_DEFAULT_MAXIMUM_PROOF_BITS;

    /// The number of threads for the proofs and for the search, as for
    /// is_prime: 1 for the calling thread only, all_processors (0) for one
    /// thread per processor, and at most maximum_thread_count.
    ///
    /// The search runs the curves of each step on these threads. The answer
    /// is the same whatever the count is: the curves are taken in batches of
    /// neighbouring starting values, and the factor returned is always the
    /// one the smallest starting value found, which is the factor one thread
    /// would have returned. Memory holds the count down where a step needs a
    /// large working set, so a high count does not always run that many
    /// curves at once.
    unsigned thread_count = 1;

    /// Claims about the order of a base at every prime factor of n, each
    /// re-proved against every part before it is used. At most
    /// maximum_certified_orders of them. The default is an empty list, which
    /// costs nothing and leaves every other step exactly as it was. See
    /// CertifiedOrder for what a claim is and what a claim that passes
    /// allows. A C caller builds the same list with pc_certified_orders_add
    /// and names it in pc_factor_options.
    std::vector<CertifiedOrder> certified_orders;
};

/// Factor a large number. Returns parts in ascending order of value, each
/// with an exponent and a status, whose product is n. The values have no
/// common factor with each other. factor(1) is an empty list. For example,
/// (2^67 - 1) * 3^5 gives {3, 5, prime}, {193707721, 1, prime}, and
/// {761838257287, 1, prime}.
///
/// The steps:
///
/// 1. An n below 2^64 is factored completely with the 64-bit factor.
/// 2. The primes up to options.trial_division_bound are found exactly, as by
///    factor_with_bound.
/// 3. Each part left over below 2^64 is factored completely. Each larger one
///    is written as a perfect power when it is one.
/// 4. Every claim in options.certified_orders is re-proved against the part,
///    from scratch. A check that finds a factor strictly between 1 and the
///    part splits it, and the new parts go back to step 3. When the part is
///    below (F + 1)^2, where F is the least common multiple of the orders
///    that passed on it, the part is proven prime: every prime factor is 1
///    modulo F, so two of them would not fit. From (F + 1)^2 up to F^3, one
///    square root decides the part instead: a composite there is the product
///    of exactly two primes, and that pair is the root of one quadratic, so
///    the part is either split into two parts that are both proven prime or
///    proven prime itself. Nothing here uses a test from step 5 or 6, so it
///    settles parts above maximum_tested_cofactor_bits and above
///    options.maximum_proof_bits as well, whatever their shape. Above F^3 a
///    short run of Fermat's method tries the few factor sums the order
///    allows, which splits a part whose two factors lie close together, and
///    the new parts go back to step 3.
///    With the default empty list this step does nothing at all.
/// 5. A part above maximum_tested_cofactor_bits bits that is at most
///    options.maximum_proof_bits bits gets the exact test for its shape when
///    it is a Mersenne number 2^p - 1 or a Proth number k * 2^m + 1: the
///    Lucas-Lehmer test or Proth's theorem. An answer settles the part, and
///    a part settled composite here is not searched. A part of any other
///    shape, one above the proof size, and the rare Proth-shaped part that
///    the test leaves open are reported as unknown.
/// 6. A part of at most maximum_tested_cofactor_bits bits is tested. It gets
///    the strong probable-prime test to base 2; one that passes and is
///    at most options.maximum_proof_bits is proven prime or composite with
///    is_prime. A larger one that passes also gets the test to base 3, which
///    every composite Mersenne number 2^p - 1 fails although it passes the
///    test to base 2. A part that fails the test to base 2 is split there and
///    then when that test exposed a divisor of it, which costs one greatest
///    common divisor and happens whatever options.search_digits says; the two
///    new parts go back to step 3.
/// 7. A part proven composite at or below maximum_tested_cofactor_bits bits
///    that is still whole is searched for a factor with Pollard's p - 1
///    method, Williams' p + 1 method, and the elliptic curve method (ECM),
///    with the bounds and curve counts that the GMP-ECM program advises for
///    factors of options.search_digits digits. Each factor found splits its
///    part, and the new parts go back to step 3.
///
/// Every step is exact and repeatable: the same n and options always give
/// the same answer. Only primes and proven composites are labeled so. The
/// search finds a factor of up to search_digits digits with good odds, not
/// certainty, and finds larger factors only by luck. A number above about
/// 100 digits made of two large primes of similar size needs the general
/// number field sieve, such as the CADO-NFS program, which this library does
/// not have.
///
/// On one core of a 2026 Intel Xeon processor, the search with the default
/// 20 digits took about 1.3 seconds for a 256-bit part with no factor found,
/// 2.3 seconds at 512 bits, 6 seconds at 1,024 bits, 19 seconds at 2,048
/// bits, and 73 seconds at 4,096 bits. With 25 digits it took about 15 times
/// as long. Parts that are found prime or that are too large to test are not
/// searched.
///
/// From 30 digits on, and for 25 digits on parts of up to 320 bits, the
/// search uses the second stage based on polynomial arithmetic described
/// under "Finding One Factor" below. It plans for at most 256 MiB
/// (mebibytes; one MiB is 1,048,576 bytes) at a time, and the largest peak
/// measured was about 228 MiB, on a part of 512 bits. Searches with 20
/// digits, and with 25 digits on parts above 320 bits, need only a few MiB.
///
/// Throws std::invalid_argument when n is 0, when an option is outside its
/// range, or when a certified order is malformed, which includes a list of
/// prime divisors that is incomplete or holds a number that is not prime;
/// std::bad_alloc when memory runs out; and InternalError only if the library
/// detects a defect in itself, including when the parts do not multiply back
/// to n. Safe to use from several threads at once. It does not run in
/// constant time, so do not use it on values that must stay secret.
PRIME_CAPACITOR_API std::vector<FactorPart> factor(const BigInteger& n, const FactorOptions& options);
PRIME_CAPACITOR_API std::vector<FactorPart> factor(const BigInteger& n);

/// The bounds b1 and b2 of the methods below must be below this value,
/// 1,099,540,988,100 (about 1.1 * 10^12), the limit of the internal prime
/// sieve.
inline constexpr std::uint64_t maximum_search_bound = PC_MAXIMUM_SEARCH_BOUND;

// ### Finding One Factor ###
//
// Each method below looks for a prime factor p of n for which a group with
// about p elements has an order made only of small primes. The first stage
// uses every prime power up to b1. The second stage, which runs only when
// b2 is above b1, also allows one prime above b1 and up to b2. A method that
// succeeds returns a factor d of n with 1 < d < n. d is not always prime:
// when several primes of n are found in the same step, d is their product. A
// method that finds nothing returns no value, which proves nothing about n.
//
// n must be odd and at least 3. The methods are meant for composite numbers
// that are not perfect powers and have no small prime factors; remove those
// first with factor_with_bound. A prime n gives no value. b1 must be at least
// 2, and b1 and b2 must be below maximum_search_bound, the limit of the
// internal prime sieve. Each throws std::invalid_argument when an
// argument is outside these rules, and std::bad_alloc when memory runs out.
// The time grows with b1 and b2 and with the square of the length of n. Each
// is safe to use from several threads at once.
//
// Memory: when b2 - b1 is large enough, the second stage uses polynomial
// arithmetic, which is much faster for a large b2 but needs much more memory.
// This happens when b1 is at least 2,310, n has at most 137 words (about
// 8,700 bits), and b2 - b1 is at least a minimum that grows with the size of
// n, from 10,000,000 for n of up to 320 bits to 70,000,000 above 1,536 bits.
// That stage plans for at most 256 MiB (mebibytes; one MiB is 1,048,576
// bytes) for each call, and frees it before the call returns. On one core of
// a 2026 Intel Xeon processor, the largest peak measured for a whole program
// was about 228 MiB, for one curve on a number of 512 bits with b1 =
// 295,680 and b2 = 10^11. Each thread that calls one of these methods at
// the same time can use that much. A smaller b2 - b1 uses the standard
// second stage, which needs only a few MiB.

/// Pollard's p - 1 method with 3 as the starting value. Finds a prime p of n
/// when the order of 3 modulo p, which divides p - 1, is made of the prime
/// powers up to b1 and at most one prime up to b2.
PRIME_CAPACITOR_API std::optional<BigInteger> find_factor_p_minus_1(const BigInteger& n, std::uint64_t b1,
                                                                    std::uint64_t b2);

/// The same, allowed to try up to bases starting values, from 1 to 8. The
/// first is 3 and the rest are the small primes. A second one is tried only
/// when the first raised its power to 1 modulo every prime factor of n at
/// once: the greatest common divisor is then n itself, which finds nothing
/// and says nothing. Another starting value usually has a larger order at
/// one of the primes, and for n = p q with p - 1 smooth enough and q - 1 not
/// it separates them with probability at least one half, so a few are
/// enough. A run that simply reaches the end of its bounds is not retried.
/// So a count above 1 costs nothing except in the case it is for, and the
/// same arguments always give the same answer.
PRIME_CAPACITOR_API std::optional<BigInteger> find_factor_p_minus_1(const BigInteger& n, std::uint64_t b1,
                                                                    std::uint64_t b2, unsigned bases);

/// Williams' p + 1 method, run once for each of the first seeds starting
/// values, from 1 to 10. Each run finds a prime p of n when either p + 1 or
/// p - 1, depending on the starting value and on p, is made of small primes
/// as for find_factor_p_minus_1. The GMP-ECM program advises three runs.
PRIME_CAPACITOR_API std::optional<BigInteger> find_factor_p_plus_1(const BigInteger& n, std::uint64_t b1,
                                                                   std::uint64_t b2, unsigned seeds);

/// The elliptic curve method of Lenstra, on curve_count Montgomery curves
/// chosen by Suyama's parametrization with sigma = first_sigma, first_sigma
/// + 1, and so on. Each curve finds a prime p of n when the number of points
/// of the curve modulo p is made of small primes as for find_factor_p_minus_1.
/// Each curve has a new chance, so the method can find factors that p - 1 and
/// p + 1 cannot. first_sigma must be at least 6, and first_sigma +
/// curve_count below 2^63. The same arguments always give the same answer.
PRIME_CAPACITOR_API std::optional<BigInteger> find_factor_ecm(const BigInteger& n, std::uint64_t b1,
                                                              std::uint64_t b2, unsigned curve_count,
                                                              std::uint64_t first_sigma);

/// Miller's method. Factors n completely, given any m that is a multiple of
/// lambda(n), the smallest positive e with a^e = 1 (mod n) for every a with
/// no common factor with n. For example, for a public key with modulus n = p *
/// q, the product e * d - 1 of the public and private exponents is such a
/// multiple, so the key's private exponent reveals p and q. Returns the
/// prime factors in ascending order with their exponents, all with
/// PartStatus::prime.
///
/// Parts below 2^64 are factored with the 64-bit factor. A larger part is
/// split by bases 2, 3, 5, ... and is proven to be a prime power when no
/// base up to Bach's bound, 2 * ln(part)^2, splits it. This proof rests on
/// the generalized Riemann hypothesis, which was proven in 2026. A part that
/// splits usually does so with the first few bases. A part that is prime
/// takes one power modulo the part for each prime up to that bound, about
/// 22,000 for a 512-bit part.
///
/// Throws std::invalid_argument when n or m is 0, or when m is not a
/// multiple of lambda(n). The method finds most wrong m values when a base a
/// has a^m != 1 (mod n), and the library checks every answer by computing
/// lambda(n) exactly from the factorization. Throws std::bad_alloc when memory runs out, and
/// InternalError only if the library detects a defect in itself.
PRIME_CAPACITOR_API std::vector<FactorPart> factor_from_lambda_multiple(const BigInteger& n, const BigInteger& m);

// ### Helpers Modulo A Large Prime ###
//
// Each helper checks that p is prime with is_prime, which takes most of the
// time for a large p: about 2 seconds for a 1,024-bit prime on one core with
// the AVX-512 IFMA instructions. Each throws std::invalid_argument when p is
// not prime, std::length_error when p has more than maximum_big_integer_bits
// bits, and std::bad_alloc when memory runs out. Each answer is checked
// before it is returned. Each is safe to use from several threads at once.

/// Square root modulo a large prime, as sqrt_mod_prime for 64-bit numbers:
/// the smaller x of the two with x^2 = a (mod p), or no value when a is not a
/// square modulo p. Any a is accepted and reduced modulo p first.
PRIME_CAPACITOR_API std::optional<BigInteger> sqrt_mod_prime(const BigInteger& a, const BigInteger& p);

/// Two squares of a large prime: the x and y with x^2 + y^2 = p and x > y >
/// 0, which are unique. They exist exactly when p is 2 or leaves a
/// remainder of 1 when divided by 4; for p = 2 the answer is {1, 1}. Returns
/// no value when p leaves a remainder of 3. Uses Cornacchia's algorithm.
PRIME_CAPACITOR_API std::optional<std::pair<BigInteger, BigInteger>> two_squares_of_prime(const BigInteger& p);

// ### Helpers Modulo A Prime ###
//
// Each helper checks that its modulus p is prime and throws
// std::invalid_argument when it is not. Each answer is exact and is checked
// before it is returned. A search that runs to an upper limit proven with the
// generalized Riemann hypothesis, which was proven in 2026, never needs to go
// past that limit, but no answer depends on the limit: every search runs until
// it finds its answer. None of these functions runs in constant time. Each is
// safe to use from several threads at once.

/// The smallest quadratic non-residue modulo an odd prime p: the smallest
/// positive a for which no x has x^2 = a (mod p). For example, it is 2 for 5
/// and 7 for 71.
///
/// Lamzouri, Li, and Soundararajan (Corollary 1.1) proved that it is below
/// ln(p)^2 for every prime p of at least 5, which for a 64-bit prime means
/// at most 1,967.
///
/// Throws std::invalid_argument when p is 2 or not prime. Modulo 2 every
/// number is a square.
PRIME_CAPACITOR_API std::uint64_t smallest_nonresidue(std::uint64_t p);

/// Square root modulo a prime. Returns the smaller x of the two with
/// x^2 = a (mod p), with x from 0 to (p - 1) / 2, or no value when a is not a
/// square modulo p. Modulo 2 every number is its own only square root, so the
/// answer for p = 2 is a mod 2. Any a is accepted and reduced modulo p first.
/// Uses the Tonelli-Shanks method.
///
/// Throws std::invalid_argument when p is not prime.
PRIME_CAPACITOR_API std::optional<std::uint64_t> sqrt_mod_prime(std::uint64_t a, std::uint64_t p);

/// K-th root modulo a prime. Returns an x with x^k = a (mod p), or no value
/// when none exists. When several roots exist, the same inputs always give the
/// same one, but it need not be the smallest. Any a is accepted and reduced
/// modulo p first.
///
/// The method splits the group of units modulo p into its parts of prime-power
/// order, which is the approach of Adleman, Manders, and Miller. It factors
/// p - 1, and its time grows with the square root of the largest prime that
/// divides both k and p - 1 more than once in p - 1; for a 64-bit p that is
/// at most a few milliseconds.
///
/// Throws std::invalid_argument when k is 0 or p is not prime.
PRIME_CAPACITOR_API std::optional<std::uint64_t> kth_root_mod_prime(std::uint64_t a, std::uint64_t k,
                                                                    std::uint64_t p);

/// Primitive root. Returns the smallest g whose powers modulo the prime p give
/// every number from 1 to p - 1. For example, it is 2 for 5 and 3 for 7. For
/// p = 2 it is 1. The method factors p - 1 and tests g = 2, 3, 4, ... until
/// one has order p - 1.
///
/// Throws std::invalid_argument when p is not prime.
PRIME_CAPACITOR_API std::uint64_t primitive_root(std::uint64_t p);

// ### Sums Of Squares ###

/// Two squares. Returns x and y with x^2 + y^2 = n and x >= y >= 0, choosing
/// the largest possible x, or no value when n is not a sum of two squares.
/// For example, 25 gives {5, 0} and 65 gives {8, 1}.
///
/// n is a sum of two squares exactly when every prime that leaves a remainder
/// of 3 when divided by 4 divides n an even number of times. For a prime p
/// that leaves a remainder of 1, Cornacchia's algorithm finds the only answer.
/// For other n, the library factors n, finds the answer for each prime, and
/// combines them in every possible way to find the largest x.
///
/// Throws std::bad_alloc when memory runs out, and InternalError only if the
/// library detects a defect in itself.
PRIME_CAPACITOR_API std::optional<std::pair<std::uint64_t, std::uint64_t>> two_squares(std::uint64_t n);

/// Four squares. Returns a, b, c, and d with a^2 + b^2 + c^2 + d^2 = n and
/// a >= b >= c >= d >= 0. Lagrange proved that every n has such an answer.
/// The library returns the one that comes first in descending order: the
/// largest possible a, then the largest b, then the largest c.
///
/// Throws std::bad_alloc when memory runs out, and InternalError only if the
/// library detects a defect in itself.
PRIME_CAPACITOR_API std::array<std::uint64_t, 4> four_squares(std::uint64_t n);

// ### Primes In A Progression ###

/// The least prime p with p = a (mod q). For example, the least prime that
/// leaves a remainder of 1 when divided by 10 is 11.
///
/// a and q must have no common factor, because otherwise the progression holds
/// at most one prime. Lamzouri, Li, and Soundararajan (Corollary 1.2) proved
/// that the answer is at most (phi(q) * ln(q))^2 for every q above 3, where
/// phi(q) counts the numbers from 1 to q with no factor in common with q.
///
/// Returns no value when the least such prime is above 2^64. Throws
/// std::invalid_argument when q is 0 or when a and q have a common factor.
PRIME_CAPACITOR_API std::optional<std::uint64_t> least_prime_in_progression(std::uint64_t a, std::uint64_t q);

/// The smallest prime p greater than n with p = a (mod q). The search is
/// strict, like next_prime. Unlike least_prime_in_progression, it has no
/// proven limit on its length, but in practice primes in a progression are
/// close together and the search ends quickly.
///
/// Returns no value when no such prime fits in 64 bits. Throws
/// std::invalid_argument when q is 0 or when a and q have a common factor.
PRIME_CAPACITOR_API std::optional<std::uint64_t> next_prime_in_progression(std::uint64_t n, std::uint64_t a,
                                                                           std::uint64_t q);

// ### Proven Bounds ###

/// A lower and an upper bound, both included.
struct ProvenBounds {
    std::uint64_t lower;
    std::uint64_t upper;
};

/// Prime count bounds. Returns bounds with lower <= pi(x) <= upper, where
/// pi(x) is the number of primes up to x, in microseconds for any 64-bit x.
///
/// Below built_in_table_limit both bounds are the exact count. Above it they
/// come from Schoenfeld's 1976 limit, |pi(x) - li(x)| < sqrt(x) * ln(x) / (8 *
/// pi) for x of at least 2,657, which became unconditional with the 2026 proof
/// of the Riemann hypothesis. The bounds are widened slightly to cover
/// floating-point rounding. Near 10^18 they are about 3.3 * 10^9 apart, while
/// pi(10^18) is about 2.5 * 10^16. Use count_primes for an exact count up to
/// 10^14. Never throws.
PRIME_CAPACITOR_API ProvenBounds prime_count_bounds(std::uint64_t x) noexcept;

/// The number of primes below 2^64: 425,656,284,035,217,743. The n-th prime
/// fits in 64 bits for every n up to this value.
inline constexpr std::uint64_t primes_below_2_to_64 = PC_PRIMES_BELOW_2_TO_64;

/// N-th prime bounds. Returns bounds with lower <= p_n <= upper, where p_n is
/// the n-th prime, counting 2 as the first. For n up to the number of primes
/// in the built-in table both bounds are exact. Above that they come from
/// the same limit as prime_count_bounds. Use nth_prime for an exact answer up
/// to maximum_nth_prime_index.
///
/// Throws std::invalid_argument when n is 0, and std::length_error when n is
/// above primes_below_2_to_64.
PRIME_CAPACITOR_API ProvenBounds nth_prime_bounds(std::uint64_t n);

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_NUMBER_THEORY_HPP
