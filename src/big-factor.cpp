/*
This file is part of Prime Capacitor
big-factor.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-27
Summary: Bounded factoring of large integers: finds every prime up to a
         bound that divides a number, with a tree of prime products or by
         trial division, and classifies the cofactor that is left.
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

#include "big-factor.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

#include "big-primality.hpp"
#include "bit-operations.hpp"
#include "montgomery.hpp"
#include "prime-table.hpp"

namespace prime_capacitor {
namespace detail {
namespace {

// ### Shared Helpers ###

constexpr Word largest_word = std::numeric_limits<Word>::max();

/// The number of primes asked of the prime generator at a time.
constexpr std::size_t prime_chunk_size = 4096;

bool is_one(const Words& value) noexcept {
    return value.size() == 1 && value[0] == 1;
}

void remove_top_zero_words(Words& value) noexcept {
    while (!value.empty() && value.back() == 0) {
        value.pop_back();
    }
}

/// The number of zero bits below the lowest set bit. value must not be zero.
std::size_t trailing_zero_bits(const Words& value) noexcept {
    std::size_t index = 0;
    while (value[index] == 0) {
        ++index;
    }
    return index * 64 + count_trailing_zeros(value[index]);
}

/// value = value * multiplier, for a multiplier of at least 1.
void multiply_by_word_in_place(Words& value, Word multiplier) {
    Word carry = 0;
    for (Word& word : value) {
        word = multiply_add(word, multiplier, 0, carry, carry);
    }
    if (carry != 0) {
        value.push_back(carry);
    }
}

[[noreturn]] void report_bounded_factor_defect() {
    throw InternalError("Prime Capacitor computed a bounded factorization that failed its own check. This is a "
                        "defect in the library. Please report it.");
}

void check_bound(std::uint64_t bound) {
    if (bound < 2 || bound > maximum_factor_bound) {
        throw std::invalid_argument("The bound is outside the range the library accepts. Pass a bound from 2 to "
                                    "16,777,216 (2^24).");
    }
}

void check_not_zero(const BigInteger& n) {
    if (n.words().empty()) {
        throw std::invalid_argument("0 has no prime factorization, because every prime divides it. Pass a number "
                                    "of at least 1.");
    }
}

/// The answer for an n below 2^64, which the 64-bit factor function finds
/// completely and checks itself.
BoundedFactorization factor_completely(std::uint64_t n) {
    return BoundedFactorization{prime_capacitor::factor(n), BigInteger(1), CofactorKind::one};
}

/// Sorts the factors by prime and merges repeated primes.
void sort_and_merge(std::vector<PrimeFactor>& factors) {
    std::sort(factors.begin(), factors.end(),
              [](const PrimeFactor& a, const PrimeFactor& b) { return a.prime < b.prime; });
    std::size_t kept = 0;
    for (std::size_t index = 0; index < factors.size(); ++index) {
        if (kept > 0 && factors[kept - 1].prime == factors[index].prime) {
            factors[kept - 1].exponent += factors[index].exponent;
        } else {
            factors[kept++] = factors[index];
        }
    }
    factors.resize(kept);
}

/// Returns true when the primes ascend, every exponent is at least 1, and
/// the product of the prime powers times the cofactor is n.
bool product_matches(const Words& n, const std::vector<PrimeFactor>& factors, const Words& cofactor) {
    Words product = cofactor;
    // Prime powers are packed into one word before each multiplication, so a
    // power of 2 with a large exponent costs one pass per 63 factors of 2.
    Word packed = 1;
    std::uint64_t previous = 1;
    for (const PrimeFactor& factor : factors) {
        if (factor.prime <= previous || factor.exponent == 0) {
            return false;
        }
        previous = factor.prime;
        for (unsigned step = 0; step < factor.exponent; ++step) {
            if (packed > largest_word / factor.prime) {
                multiply_by_word_in_place(product, packed);
                packed = 1;
            }
            packed *= factor.prime;
        }
    }
    multiply_by_word_in_place(product, packed);
    return compare(product, n) == 0;
}

// ### Choosing Between The Tree And Trial Division ###

/// Numbers with fewer words than this are factored with a bound by trial
/// division; larger ones build the tree.
///
/// Measured on 2026-11-30 on an Intel Xeon processor with BMI2, ADX, and
/// AVX-512 IFMA, built with GCC 13.3 at -O2, on random odd numbers (best of
/// 5 runs). Trial division costs about 2.4 nanoseconds per prime per word of
/// n. Building the tree and factoring once, divided by the time of trial
/// division:
///
///   words of n:     48    64    80    96   112   128
///   bound 2^8:    1.55  1.19  0.96  0.84  0.77  0.76
///   bound 2^12:   1.26  1.19  1.17  1.12  0.96  0.84
///   bound 2^16:   0.87  0.67  0.56  0.49  0.44  0.40
///   bound 2^20:   1.59  1.19  0.97  0.83  0.72  0.64
///   bound 2^24:   1.89  1.42  1.16  0.98  0.86  0.76
///
/// A ratio below 1 means the tree was faster. The two cost about the same
/// near 96 words for most bounds, so one size serves every bound. With the
/// bound 2^16 the tree is faster from 48 words on, but trial division there
/// takes under 1.3 milliseconds at 80 words, so the tree saves less than a
/// millisecond, and the strong probable-prime test of the cofactor, which
/// follows either way, takes about 20 milliseconds at that size.
constexpr std::size_t tree_minimum_words = 96;

} // namespace

// ### Tree Of Prime Products ###

PrimeProductTree::PrimeProductTree(std::uint64_t bound, std::size_t top_node_words) : bound_(bound) {
    // ### List The Primes ###
    primes_.push_back(2);
    if (bound >= 3) {
        OddPrimeGenerator generator(3, bound);
        std::vector<std::uint64_t> chunk;
        while (generator.next(chunk, prime_chunk_size)) {
            for (const std::uint64_t prime : chunk) {
                primes_.push_back(static_cast<std::uint32_t>(prime));
            }
        }
    }

    // ### Pack The Primes Into Words ###
    Level bottom;
    bottom.starts.push_back(0);
    leaf_first_prime_.push_back(0);
    Word product = 1;
    for (std::size_t index = 0; index < primes_.size(); ++index) {
        const Word prime = primes_[index];
        if (product > largest_word / prime) {
            bottom.words.push_back(product);
            bottom.starts.push_back(bottom.words.size());
            leaf_first_prime_.push_back(static_cast<std::uint32_t>(index));
            product = 1;
        }
        product *= prime;
    }
    bottom.words.push_back(product);
    bottom.starts.push_back(bottom.words.size());
    leaf_first_prime_.push_back(static_cast<std::uint32_t>(primes_.size()));
    levels_.push_back(std::move(bottom));

    // ### Multiply Pairs Up To The Top Level ###
    std::size_t largest_node_words = 1;
    while (node_count(levels_.size() - 1) > 1 && largest_node_words < top_node_words) {
        const std::size_t below = levels_.size() - 1;
        const std::size_t below_count = node_count(below);
        Level above;
        // A product has at most as many words as its two factors together.
        above.words.reserve(levels_[below].words.size());
        above.starts.reserve(below_count / 2 + 2);
        above.starts.push_back(0);
        for (std::size_t index = 0; index < below_count; index += 2) {
            Words node_product = node(below, index);
            if (index + 1 < below_count) {
                node_product = multiply(node_product, node(below, index + 1));
            }
            largest_node_words = std::max(largest_node_words, node_product.size());
            above.words.insert(above.words.end(), node_product.begin(), node_product.end());
            above.starts.push_back(above.words.size());
        }
        levels_.push_back(std::move(above));
    }
}

Words PrimeProductTree::node(std::size_t level, std::size_t index) const {
    const Level& source = levels_[level];
    const auto first = source.words.begin() + static_cast<std::ptrdiff_t>(source.starts[index]);
    const auto last = source.words.begin() + static_cast<std::ptrdiff_t>(source.starts[index + 1]);
    return Words(first, last);
}

std::size_t PrimeProductTree::memory_bytes() const noexcept {
    std::size_t bytes = primes_.capacity() * sizeof(std::uint32_t) +
                        leaf_first_prime_.capacity() * sizeof(std::uint32_t) + levels_.capacity() * sizeof(Level);
    for (const Level& level : levels_) {
        bytes += level.words.capacity() * sizeof(Word) + level.starts.capacity() * sizeof(std::size_t);
    }
    return bytes;
}

Words PrimeProductTree::gcd_with_node(std::size_t level, std::size_t index, const Words& odd_part) const {
    const Level& source = levels_[level];
    const Word* first = source.words.data() + source.starts[index];
    const std::size_t count = source.starts[index + 1] - source.starts[index];
    return gcd(odd_part, reduce_by_odd_modulus(first, count, odd_part));
}

Words PrimeProductTree::support_of_odd(const Words& odd_n) const {
    // The product of the top nodes is the product of every prime up to the
    // bound. Each node is first brought below 2^(64 * k) + n by Montgomery's
    // reduction, which multiplies it by a power of 2^-64; that power has no
    // common factor with an odd n, so the greatest common divisor stays the
    // same.
    const std::size_t top = levels_.size() - 1;
    Words product{1};
    for (std::size_t index = 0; index < node_count(top) && !product.empty(); ++index) {
        const Level& source = levels_[top];
        const Words reduced = reduce_by_odd_modulus(source.words.data() + source.starts[index],
                                                    source.starts[index + 1] - source.starts[index], odd_n);
        product = divide(multiply(product, reduced), odd_n).remainder;
    }
    // A product of 0 means that n divides it, and gcd(n, 0) is n.
    return gcd(odd_n, product);
}

void PrimeProductTree::find_dividing_primes(std::size_t level, std::size_t index, const Words& part,
                                            std::vector<std::uint64_t>& found) const {
    if (level == 0) {
        // part divides one packed word, so it fits in one word too.
        const Word value = part[0];
        for (std::uint32_t prime_index = leaf_first_prime_[index]; prime_index < leaf_first_prime_[index + 1];
             ++prime_index) {
            const Word prime = primes_[prime_index];
            if (value % prime == 0) {
                found.push_back(prime);
            }
        }
        return;
    }
    const std::size_t left = 2 * index;
    const std::size_t right = left + 1;
    if (right >= node_count(level - 1)) {
        find_dividing_primes(level - 1, left, part, found);
        return;
    }
    // The primes of the two children are different, and part is a product of
    // distinct primes, so the primes of part that are not on the left are
    // exactly part divided by its greatest common divisor with the left.
    const Words left_part = gcd_with_node(level - 1, left, part);
    if (!is_one(left_part)) {
        find_dividing_primes(level - 1, left, left_part, found);
    }
    if (left_part == part) {
        return;
    }
    const Words right_part = is_one(left_part) ? part : divide(part, left_part).quotient;
    find_dividing_primes(level - 1, right, right_part, found);
}

std::vector<PrimeFactor> PrimeProductTree::remove_small_primes(Words& n) const {
    std::vector<PrimeFactor> factors;
    remove_top_zero_words(n);
    if (n.empty()) {
        return factors;
    }
    // Every bound includes 2. Removing it first leaves an odd n, which the
    // reduction in support_of_odd needs.
    if (const unsigned twos = remove_prime(n, 2); twos != 0) {
        factors.push_back(PrimeFactor{2, twos});
    }
    if (is_one(n)) {
        return factors;
    }

    // ### Find The Primes That Divide n ###
    Words remaining = support_of_odd(n);
    std::vector<std::uint64_t> found;
    const std::size_t top = levels_.size() - 1;
    for (std::size_t index = 0; index < node_count(top) && !is_one(remaining); ++index) {
        const Words part = gcd_with_node(top, index, remaining);
        if (is_one(part)) {
            continue;
        }
        find_dividing_primes(top, index, part, found);
        remaining = divide(remaining, part).quotient;
    }

    // ### Divide Them Out ###
    factors.reserve(factors.size() + found.size());
    for (const std::uint64_t prime : found) {
        const unsigned exponent = remove_prime(n, prime);
        if (exponent == 0) {
            report_bounded_factor_defect();
        }
        factors.push_back(PrimeFactor{prime, exponent});
    }
    return factors;
}

// ### Reduction For Greatest Common Divisors ###

Words reduce_by_odd_modulus(const Word* value, std::size_t count, const Words& odd_modulus) {
    const std::size_t modulus_count = odd_modulus.size();
    while (count > 0 && value[count - 1] == 0) {
        --count;
    }
    if (count <= modulus_count) {
        return Words(value, value + count);
    }
    // Each round adds the multiple of the modulus that clears the lowest
    // word left, so after rounds = count - k rounds the low words are all
    // zero and the words above them hold
    // (value + multiple of the modulus) / 2^(64 * rounds). The sum stays
    // below 2 * 2^(64 * count), so one extra word holds every carry.
    const Word negative_inverse = 0 - inverse_modulo_2_to_64(odd_modulus[0]);
    Words sum(value, value + count);
    sum.push_back(0);
    const std::size_t rounds = count - modulus_count;
    for (std::size_t round = 0; round < rounds; ++round) {
        const Word multiplier = sum[round] * negative_inverse;
        Word carry = 0;
        for (std::size_t index = 0; index < modulus_count; ++index) {
            sum[round + index] = multiply_add(multiplier, odd_modulus[index], sum[round + index], carry, carry);
        }
        for (std::size_t index = round + modulus_count; carry != 0; ++index) {
            sum[index] = add_with_carry(sum[index], 0, carry);
        }
    }
    Words result(sum.begin() + static_cast<std::ptrdiff_t>(rounds), sum.end());
    remove_top_zero_words(result);
    return result;
}

// ### Division By One Word ###

bool divide_exactly_by_odd_word(const Word* value, std::size_t count, Word divisor, Word inverse,
                                Word* quotient) noexcept {
    // With borrow_0 = 0, each step finds the q_i with q_i * divisor equal to
    // value_i - borrow_i modulo 2^64, and carries the high word of that
    // product, plus 1 when the subtraction wrapped, as borrow_(i+1). Then
    // q * divisor = value + borrow_count * 2^(64 * count). When divisor
    // divides value, value / divisor is the only q below 2^(64 * count) with
    // that remainder, so the last borrow is 0; otherwise it cannot be 0.
    Word borrow = 0;
    for (std::size_t index = 0; index < count; ++index) {
        const Word word = value[index];
        const Word wrapped = word < borrow ? 1 : 0;
        const Word quotient_word = (word - borrow) * inverse;
        if (quotient != nullptr) {
            quotient[index] = quotient_word;
        }
        // The high word is below divisor, so adding 1 cannot wrap.
        borrow = multiply_full(quotient_word, divisor).high + wrapped;
    }
    return borrow == 0;
}

unsigned remove_prime(Words& n, std::uint64_t p) {
    if (p == 2) {
        const std::size_t twos = trailing_zero_bits(n);
        n = shift_right(n, twos);
        return static_cast<unsigned>(twos);
    }

    // The powers p, p^2, p^4, ... that fit in one word. Dividing by the
    // largest first and then by each smaller one at most once finds the
    // exponent in its binary digits, with about one pass over n per digit.
    Word powers[6];
    std::size_t power_count = 0;
    for (Word power = p;; power *= power) {
        powers[power_count++] = power;
        if (power > largest_word / power) {
            break;
        }
    }

    unsigned exponent = 0;
    Words quotient(n.size());
    for (std::size_t level = power_count; level-- > 0;) {
        const Word divisor = powers[level];
        const Word inverse = inverse_modulo_2_to_64(divisor);
        while (divide_exactly_by_odd_word(n.data(), n.size(), divisor, inverse, quotient.data())) {
            quotient.resize(n.size());
            remove_top_zero_words(quotient);
            std::swap(n, quotient);
            quotient.resize(n.size() + 1);
            exponent += 1u << level;
        }
    }
    return exponent;
}

// ### Trial Division ###

std::vector<PrimeFactor> remove_small_primes_by_trial_division(Words& n, std::uint64_t bound) {
    std::vector<PrimeFactor> factors;
    if (n.size() <= 1) {
        return factors;
    }
    if (const unsigned twos = remove_prime(n, 2); twos != 0) {
        factors.push_back(PrimeFactor{2, twos});
    }
    if (bound < 3 || n.size() <= 1) {
        return factors;
    }
    OddPrimeGenerator generator(3, bound);
    std::vector<std::uint64_t> chunk;
    while (n.size() > 1 && generator.next(chunk, prime_chunk_size)) {
        for (const std::uint64_t prime : chunk) {
            if (n.size() <= 1) {
                break;
            }
            if (!divide_exactly_by_odd_word(n.data(), n.size(), prime, inverse_modulo_2_to_64(prime), nullptr)) {
                continue;
            }
            factors.push_back(PrimeFactor{prime, remove_prime(n, prime)});
        }
    }
    return factors;
}

bool trial_division_is_faster(std::uint64_t bound, std::size_t word_count) noexcept {
    static_cast<void>(bound); // The measurements above show no need to depend on it.
    return word_count < tree_minimum_words;
}

// ### Finishing ###

BoundedFactorization finish_bounded_factorization(const Words& n, std::vector<PrimeFactor> factors, Words cofactor,
                                                  std::uint64_t bound, CofactorScreen* screen) {
    remove_top_zero_words(cofactor);
    if (screen != nullptr) {
        *screen = CofactorScreen{};
    }
    CofactorKind kind = CofactorKind::one;
    if (cofactor.size() <= 1) {
        // Every prime factor of a cofactor below 2^64 is found by the 64-bit
        // factor function, which checks its own answer.
        if (!cofactor.empty() && cofactor[0] > 1) {
            const std::vector<PrimeFactor> rest = prime_capacitor::factor(cofactor[0]);
            factors.insert(factors.end(), rest.begin(), rest.end());
        }
        cofactor = Words{1};
        sort_and_merge(factors);
    } else if ((cofactor[0] & 1u) == 0) {
        report_bounded_factor_defect(); // 2 is always within the bound.
    } else if (compare(cofactor, square(Words{bound + 1})) < 0) {
        kind = CofactorKind::prime;
    } else if (bit_length_of_words(cofactor.data(), cofactor.size()) <= maximum_tested_cofactor_bits) {
        // The divisor sink costs nothing: a failing test sometimes reaches 1
        // from a square root of 1 other than 1 and -1, and that square root
        // less 1 shares a factor with the cofactor. Taking it here means a
        // caller does not have to run the whole test again to get it.
        Words divisor;
        const bool passed = passes_strong_test_to_base_2(cofactor, screen == nullptr ? nullptr : &divisor);
        if (screen != nullptr) {
            screen->base_2_ran = true;
            screen->base_2_passed = passed;
            screen->base_2_divisor = std::move(divisor);
        }
        kind = passed ? CofactorKind::unknown : CofactorKind::composite;
    } else {
        // Larger cofactors are left untested, because the test's time grows
        // with the cube of their length and soon far exceeds the factoring.
        kind = CofactorKind::unknown;
    }
    if (!product_matches(n, factors, cofactor)) {
        report_bounded_factor_defect();
    }
    return BoundedFactorization{std::move(factors), BigInteger::from_words(std::move(cofactor)), kind};
}

BoundedFactorization factor_with_bound_screened(const BigInteger& n, std::uint64_t bound, CofactorScreen* screen) {
    check_bound(bound);
    check_not_zero(n);
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        if (screen != nullptr) {
            *screen = CofactorScreen{};
        }
        return factor_completely(*small);
    }
    Words cofactor(n.words().begin(), n.words().end());
    std::vector<PrimeFactor> factors =
        trial_division_is_faster(bound, n.words().size())
            ? remove_small_primes_by_trial_division(cofactor, bound)
            : PrimeProductTree(bound).remove_small_primes(cofactor);
    return finish_bounded_factorization(n.words(), std::move(factors), std::move(cofactor), bound, screen);
}

} // namespace detail

// ### Public Functions ###

SmallPrimeProducts::SmallPrimeProducts(std::uint64_t bound) {
    detail::check_bound(bound);
    tree_ = std::make_shared<const detail::PrimeProductTree>(bound);
}

std::uint64_t SmallPrimeProducts::bound() const noexcept {
    return tree_->bound();
}

BoundedFactorization SmallPrimeProducts::factor(const BigInteger& n) const {
    detail::check_not_zero(n);
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        return detail::factor_completely(*small);
    }
    detail::Words cofactor(n.words().begin(), n.words().end());
    std::vector<PrimeFactor> factors = tree_->remove_small_primes(cofactor);
    return detail::finish_bounded_factorization(n.words(), std::move(factors), std::move(cofactor), tree_->bound());
}

BoundedFactorization factor_with_bound(const BigInteger& n, std::uint64_t bound) {
    return detail::factor_with_bound_screened(n, bound, nullptr);
}

} // namespace prime_capacitor
