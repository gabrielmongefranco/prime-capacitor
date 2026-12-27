/*
This file is part of Prime Capacitor
big-factor.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-27
Summary: Internal parts of bounded factoring: the tree of products of the
         primes up to a bound, trial division by those primes, and the steps
         that classify and check what is left over.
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

#ifndef PRIME_CAPACITOR_BIG_FACTOR_HPP
#define PRIME_CAPACITOR_BIG_FACTOR_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "prime-capacitor/number-theory.hpp"

#include "big-number-arithmetic.hpp"

namespace prime_capacitor::detail {

// ### Tree Of Prime Products ###

/// Every prime up to a bound, and a binary tree of their products.
///
/// The bottom level packs consecutive primes into single words: each node
/// there is the product of as many primes as fit in 64 bits, which is at
/// least two for every bound up to maximum_factor_bound. Each node above is
/// the product of two nodes below it, or a copy of one when the level below
/// has an odd count.
///
/// The tree stops at the first level with a node of top_node_words or more,
/// or with a single node. The levels above it would hold the same primes in
/// fewer, larger nodes, and multiplying those large numbers is most of the
/// time to build a whole tree: for the bound 2^24, the whole tree took 2.1
/// seconds and 83 MB, and the tree up to nodes of 4,096 words takes the
/// figures in the documentation of SmallPrimeProducts. The product of all
/// the primes is only needed modulo n, which the top nodes give directly.
///
/// A level keeps all of its nodes in one vector of words, with the start of
/// each node in a second vector, because one vector per node would add about
/// 40 bytes of bookkeeping to each of the hundreds of thousands of nodes.
/// The tree never changes after it is built, so several threads can use it
/// at once.
class PrimeProductTree {
public:
    /// The node size at which the library stops building levels.
    ///
    /// Measured on 2026-11-30 on an Intel Xeon processor with BMI2, ADX, and
    /// AVX-512 IFMA, built with GCC 13.3 at -O2, for the bound 2^24:
    ///
    ///   top node words:          1,024   4,096   16,384   whole tree
    ///   build time (seconds):     0.11    0.22     0.54         2.06
    ///   memory (MB):              55.7    64.8     70.8         82.9
    ///   factor 2,048 words (s):   0.97    0.60
    ///
    /// Each top node costs one product modulo n, so fewer, larger top nodes
    /// factor large numbers faster, while the build time grows with the node
    /// size. 4,096 keeps the build near a fifth of a second.
    static constexpr std::size_t default_top_node_words = 4096;

    /// Builds the tree for the primes from 2 to bound. bound must be from 2
    /// to maximum_factor_bound; the public functions check it. The tests pass
    /// a small top_node_words to get many top nodes from a small bound; any
    /// value gives the same answers. Throws std::bad_alloc when memory runs
    /// out.
    explicit PrimeProductTree(std::uint64_t bound, std::size_t top_node_words = default_top_node_words);

    std::uint64_t bound() const noexcept { return bound_; }

    /// The number of primes up to the bound.
    std::size_t prime_count() const noexcept { return primes_.size(); }

    /// The number of levels, counting the bottom and the top level.
    std::size_t level_count() const noexcept { return levels_.size(); }

    /// The number of nodes on a level; level 0 is the bottom.
    std::size_t node_count(std::size_t level) const noexcept { return levels_[level].starts.size() - 1; }

    /// A copy of one node, normalized.
    Words node(std::size_t level, std::size_t index) const;

    /// The bytes held by the tree and its list of primes, for the memory
    /// figures in the documentation and the tests.
    std::size_t memory_bytes() const noexcept;

    /// Divides out of n every prime up to the bound, as often as it divides,
    /// and returns those primes in ascending order with their exponents. n is
    /// left holding the cofactor, which has no prime factor up to the bound.
    /// n must be at least 1.
    ///
    /// After the factors of 2 are removed, the greatest common divisor of n
    /// and the product of every prime up to the bound is the product of the
    /// distinct odd primes up to the bound that divide n. Walking down the
    /// tree with greatest common divisors finds those primes, skipping every
    /// branch that holds none of them. Each prime is then divided out by
    /// exact division, which also gives its exponent.
    std::vector<PrimeFactor> remove_small_primes(Words& n) const;

private:
    /// One level of the tree: node i is words[starts[i]] up to
    /// words[starts[i + 1]], lowest word first.
    struct Level {
        std::vector<Word> words;
        std::vector<std::size_t> starts;
    };

    /// gcd(odd_part, node), for an odd odd_part.
    Words gcd_with_node(std::size_t level, std::size_t index, const Words& odd_part) const;

    /// The product of the distinct primes up to the bound that divide the odd
    /// odd_n, which must be at least 3.
    Words support_of_odd(const Words& odd_n) const;

    /// Adds to found, in ascending order, the primes of one node that divide
    /// part. part is the greatest common divisor of the node and the product
    /// of the primes being looked for, and is above 1.
    void find_dividing_primes(std::size_t level, std::size_t index, const Words& part,
                              std::vector<std::uint64_t>& found) const;

    std::uint64_t bound_;
    std::vector<std::uint32_t> primes_;
    /// The index in primes_ of the first prime of each bottom node, with one
    /// more entry for the end.
    std::vector<std::uint32_t> leaf_first_prime_;
    std::vector<Level> levels_;
};

// ### Reduction For Greatest Common Divisors ###

/// A value r below 2^(64 * k) + m, where m is odd_modulus with k words, that
/// has the same greatest common divisor with m as the count words at value.
/// When count is at most k, r is the value itself. Otherwise r is
/// value * 2^(-64 * (count - k)) modulo m, from Montgomery's reduction,
/// which needs one multiplication of a word by m for each word removed and
/// no division. odd_modulus must be odd and normalized.
Words reduce_by_odd_modulus(const Word* value, std::size_t count, const Words& odd_modulus);

// ### Division By One Word ###

/// Returns true when the odd divisor divides the value of count words. inverse
/// must be the inverse of divisor modulo 2^64. When it divides and quotient
/// is not null, the count words of the quotient are written there; quotient
/// may be the same array as value only when the caller does not need value
/// after a false answer, since the words are written as they are found.
///
/// This is the exact division of Jebelean and of Montgomery: each quotient
/// word is the next word times the inverse modulo 2^64, so it needs one
/// multiplication per word and no division instruction.
bool divide_exactly_by_odd_word(const Word* value, std::size_t count, Word divisor, Word inverse,
                                Word* quotient) noexcept;

/// Divides out every factor p of n and returns how many there were. p must
/// be a prime and n at least 1.
unsigned remove_prime(Words& n, std::uint64_t p);

// ### Trial Division ###

/// Does the same as PrimeProductTree::remove_small_primes by testing each
/// prime up to bound in turn. It stops early when n drops below 2^64, and
/// leaves that n for the 64-bit factor function, which is much faster on it;
/// in that case n may still have prime factors up to the bound. bound must
/// be from 2 to maximum_factor_bound.
std::vector<PrimeFactor> remove_small_primes_by_trial_division(Words& n, std::uint64_t bound);

/// True when factor_with_bound should use trial division rather than build
/// the tree, for a number of word_count words and the given bound. The
/// measurements are in big-factor.cpp; at present the answer depends only on
/// word_count.
bool trial_division_is_faster(std::uint64_t bound, std::size_t word_count) noexcept;

// ### Finishing ###

/// What the classification of the cofactor learned, for a caller that would
/// otherwise run the same test on the same number again. Every field is
/// about the exact cofactor that comes back in the BoundedFactorization and
/// about nothing else, so a caller that changes that value, by splitting it,
/// by taking a root of it, or by joining it to another, must drop this.
struct CofactorScreen {
    /// True when the strong probable-prime test to base 2 was run. It is not
    /// run on a cofactor of 1, on one below the square of the bound, or on
    /// one above maximum_tested_cofactor_bits bits. A cofactor of
    /// CofactorKind::unknown with this false was never tested; one with this
    /// true was tested and passed.
    bool base_2_ran = false;

    /// The answer of that test, meaningful only when base_2_ran is true.
    bool base_2_passed = false;

    /// A proper divisor of the cofactor that the failing test exposed, if it
    /// exposed one. Empty otherwise. The test reaches 1 from a square root
    /// of 1 other than 1 and -1 only sometimes, so a failing test usually
    /// leaves this empty.
    Words base_2_divisor;
};

/// Builds the answer from the primes found and the cofactor left: factors
/// a cofactor below 2^64 completely, classifies a larger one, and checks
/// that the factors and the cofactor multiply back to n. Throws
/// InternalError when that check fails. Only a cofactor of at most
/// maximum_tested_cofactor_bits bits gets the strong probable-prime test to
/// base 2, as the documentation of that constant explains.
///
/// screen, when it is not null, receives what that test found, so that a
/// caller which would run it again on the same number does not have to.
BoundedFactorization finish_bounded_factorization(const Words& n, std::vector<PrimeFactor> factors, Words cofactor,
                                                  std::uint64_t bound, CofactorScreen* screen = nullptr);

/// The work of the public factor_with_bound, with a place to report what the
/// first screen of the cofactor found. The public function is this with no
/// screen, and SmallPrimeProducts::factor is the same with a tree the caller
/// keeps. Throws what the public function throws.
BoundedFactorization factor_with_bound_screened(const BigInteger& n, std::uint64_t bound, CofactorScreen* screen);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIG_FACTOR_HPP
