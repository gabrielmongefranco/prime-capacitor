/*
This file is part of Prime Capacitor
test-ifma-arithmetic.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Tests the AVX-512 IFMA kernels against the scalar Montgomery
         arithmetic on the same inputs. Single steps run on values at the
         edges (0, 1, n - 1, n - 2, n, n + 1, 2n - 2, 2n - 1) and on random
         values, and powers of small bases run with random exponents and with
         0, 1, 2, n - 1, and n - 2, for moduli of 65 to 4,200 bits on both sides
         of every multiple of 52 and of 64 bits, for moduli just below a power
         of two, and for the largest modulus the kernels accept. The
         bounded-base test then runs the strong pseudoprimes, composite
         numbers, and primes of the big-integer test vectors with each kernel
         forced. On a processor without IFMA, or in a build without the
         kernels or with a shared library, it reports the checks it skipped.
         It also checks that the arrays the kernels load as whole registers
         start on 64-byte boundaries.
         The quick tier checks the moduli of up to 1,300 bits and both ends
         of the range, and primes of up to 128 bits; --long checks every size
         up to 4,200 bits and primes of up to 192 bits.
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

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#  include "big-arithmetic.hpp"
#  include "big-primality.hpp"
#  include "ifma-arithmetic.hpp"
#endif

namespace {

using prime_capacitor::BigInteger;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

// The big-integer test vectors supply the numbers for the bounded-base test.
const char* const vectors_file_name = "test-vectors-big.csv";
const char* const vectors_file_header = "value,isprime,previous-prime,next-prime,category";

// Primes in the test vectors above this many bits are left out, because each
// prime runs every base once with each kernel and thread count.
constexpr TierValue<std::size_t> largest_vector_prime_bits{128, 192};

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

using prime_capacitor::detail::BaseKernel;
using prime_capacitor::detail::BigMontgomery;
using prime_capacitor::detail::IfmaModulus;
using prime_capacitor::detail::IfmaWorkspace;
using prime_capacitor::detail::Word;
using Words = std::vector<Word>;

// One seed for every pseudo-random modulus, value, and exponent, so that each
// run checks the same numbers.
constexpr std::uint64_t random_seed = 0x5EED1F3A5C7E9B2Du;

// The moduli have every size from smallest_bits to largest_bits that lies
// within one bit of a multiple of 52, the size of a limb in the kernels, or of
// 64, the size of a word in the scalar arithmetic. The quick tier sweeps the
// sizes up to 1,300 bits, which still gives every number of limbs from 2 to
// 26 and so every remainder of the 4-column blocks, and adds largest_bits.
constexpr std::size_t smallest_bits = 65;
constexpr std::size_t largest_bits = 4200;
constexpr TierValue<std::size_t> largest_swept_bits{1300, largest_bits};
constexpr TierValue<std::size_t> minimum_size_count{100, 400};

// Random exponents have at most this many bits, so that the scalar reference
// stays fast. A kernel takes the same steps for every bit of an exponent, so
// short exponents run the same code as long ones.
constexpr std::size_t short_exponent_maximum_bits = 48;

// The exponents n - 1 and n - 2 have as many bits as n. Both run for every
// modulus of up to full_exponent_maximum_bits bits. Above that, n - 1 runs
// for the random modulus of every full_exponent_interval-th size, because
// the scalar reference takes tenths of a second there.
constexpr std::size_t full_exponent_maximum_bits = 640;
constexpr std::size_t full_exponent_interval = 50;

// The exponent of the powers for the largest modulus. Each step at that size
// takes milliseconds in the scalar reference.
constexpr unsigned largest_modulus_exponent_bits = 12;

// The IFMA kernels need bases below 2^51.
constexpr Word base_limit = Word{1} << 51;

// Chunk sizes for the bounded-base test. With groups of eight bases, the
// chunks of 1 to 7 bases each hold one short group of that size, and the
// chunks of 9 and 30 bases also hold full groups. The last entry is the size
// that the library uses.
constexpr std::size_t chunk_sizes[] = {1, 2, 3, 4, 5, 6, 7, 9, 30, prime_capacitor::detail::bounded_base_chunk_size};

// The thread counts for the bounded-base test with each kernel.
constexpr unsigned thread_counts[] = {1, 3};

// ### Helpers ###

/// Makes every later bounded-base test use one kernel, and restores the
/// normal choice when it goes out of scope, so a failed check cannot leave
/// the kernel forced for the checks that follow.
class ForcedKernel {
public:
    explicit ForcedKernel(BaseKernel kernel) : active_(prime_capacitor::detail::force_base_kernel(kernel)) {}
    ForcedKernel(const ForcedKernel&) = delete;
    ForcedKernel& operator=(const ForcedKernel&) = delete;
    ~ForcedKernel() { prime_capacitor::detail::force_base_kernel(BaseKernel::automatic); }

    /// False when the kernel is not available, and nothing was forced.
    bool active() const noexcept { return active_; }

private:
    bool active_;
};

/// The value of words as a BigInteger, which a failed check prints in decimal.
BigInteger as_number(const Words& words) {
    return BigInteger::from_words(words);
}

/// A random odd modulus with exactly bits bits.
Words random_modulus(test_support::RandomGenerator& generator, std::size_t bits) {
    Words n((bits + 63) / 64);
    for (Word& word : n) {
        word = generator.next();
    }
    const unsigned top_bits = static_cast<unsigned>((bits - 1) % 64 + 1);
    n.back() = top_bits == 64 ? n.back() | (Word{1} << 63) : generator.next_with_bits(top_bits);
    n[0] |= 1;
    return n;
}

/// 2^bits - offset, for an odd offset below 2^63. Its words are all ones
/// except near the bottom, which makes every limb of n as large as it can be.
Words modulus_below_power_of_two(std::size_t bits, Word offset) {
    Words n((bits + 63) / 64, ~Word{0});
    if (bits % 64 != 0) {
        n.back() = (Word{1} << (bits % 64)) - 1;
    }
    n[0] -= offset - 1;
    return n;
}

/// value + addend for values of the same number of words, with no carry out.
Words plus(Words value, const Words& addend) {
    Word carry = 0;
    for (std::size_t i = 0; i < value.size(); ++i) {
        value[i] = prime_capacitor::detail::add_with_carry(value[i], i < addend.size() ? addend[i] : 0, carry);
    }
    return value;
}

/// value - small, for small at most value.
Words minus_small(Words value, Word small) {
    Word borrow = small;
    for (std::size_t i = 0; i < value.size() && borrow != 0; ++i) {
        const Word before = value[i];
        value[i] = before - borrow;
        borrow = static_cast<Word>(before < borrow);
    }
    return value;
}

/// The value with its size changed to count words. Words that are dropped must be zero.
Words resized(Words value, std::size_t count) {
    value.resize(count, 0);
    return value;
}

/// True when bit index of the value is set.
bool bit_of(const Words& value, std::size_t index) {
    return index / 64 < value.size() && ((value[index / 64] >> (index % 64)) & 1u) != 0;
}

/// The number of bits needed to write the value in binary.
std::size_t bit_count(const Words& value) {
    return prime_capacitor::detail::bit_length_of_words(value.data(), value.size());
}

/// 2^exponent * R mod n: the Montgomery form of 2^exponent, by squaring and
/// doubling, as the base-2 test computes it.
Words two_to_power(const BigMontgomery& scalar, const Words& exponent) {
    Words value = scalar.one();
    for (std::size_t bit = bit_count(exponent); bit-- > 0;) {
        scalar.square(value.data(), value.data());
        if (bit_of(exponent, bit)) {
            scalar.double_value(value.data());
        }
    }
    return value;
}

/// 2^exponent mod n: the Montgomery form of 2^exponent divided by R, which is
/// a Montgomery multiplication by 1.
Words power_of_two_modulo(const BigMontgomery& scalar, std::size_t exponent) {
    Words one(scalar.size(), 0);
    one[0] = 1;
    Words value = two_to_power(scalar, Words{static_cast<Word>(exponent)});
    scalar.multiply(value.data(), one.data(), value.data());
    return value;
}

/// The number of limbs that the IFMA kernels use for a modulus of this many
/// bits: the fewest with 2^(52 * L) at least 2^(bits + 2).
std::size_t limb_count_for_bits(std::size_t bits) {
    return (bits + 2 + 51) / 52;
}

// ### Scalar References ###

/// The scalar arithmetic for one modulus, with the constants that give the
/// expected results of the IFMA kernels. R = 2^(64k) for the scalar
/// arithmetic and R' = 2^(52L) for the kernels.
class ScalarReference {
public:
    explicit ScalarReference(const Words& n)
        : n_(n),
          scalar_(n.data(), n.size()),
          limb_count_(limb_count_for_bits(bit_count(n))),
          r_squared_(power_of_two_modulo(scalar_, 128 * n.size())),
          limb_factor_(power_of_two_modulo(scalar_, 128 * n.size() - 52 * limb_count_)),
          small_factor_(power_of_two_modulo(scalar_, 64 * n.size() - 52)) {
        twice_n_ = resized(n_, n_.size() + 1);
        twice_n_ = plus(twice_n_, resized(n_, n_.size() + 1));
    }

    const BigMontgomery& scalar() const noexcept { return scalar_; }
    std::size_t size() const noexcept { return n_.size(); }
    std::size_t limb_count() const noexcept { return limb_count_; }
    const Words& n() const noexcept { return n_; }
    const Words& twice_n() const noexcept { return twice_n_; }

    /// A value of k + 1 words below 2n, reduced below n, as k words.
    Words reduced(const Words& value) const {
        Words result(size());
        scalar_.finish(value.data(), result.data());
        return result;
    }

    /// x * y / R mod n, for x and y below n.
    Words multiply(const Words& x, const Words& y) const {
        Words result(size());
        scalar_.multiply(x.data(), y.data(), result.data());
        return result;
    }

    /// a^2 / R' mod n for a below 2n: (a^2 / R) * (R^2 / R') / R.
    Words expected_square(const Words& a) const {
        const Words a_reduced = reduced(a);
        return multiply(multiply(a_reduced, a_reduced), limb_factor_);
    }

    /// a * b / R' mod n for a and b below 2n.
    Words expected_product(const Words& a, const Words& b) const {
        return multiply(multiply(reduced(a), reduced(b)), limb_factor_);
    }

    /// a * small / 2^52 mod n for a below 2n: a * (small * 2^(64k - 52)) / R.
    Words expected_small_product(const Words& a, Word small) const {
        Words small_words(size(), 0);
        small_words[0] = small;
        const Words small_times_factor = multiply(multiply(small_words, r_squared_), small_factor_);
        return multiply(reduced(a), small_times_factor);
    }

    /// base^exponent * R mod n, by square and multiply with the Montgomery
    /// form of the base. This uses none of the shortcuts of the
    /// Miller-Rabin code, which multiplies by the base directly and corrects
    /// at the end.
    Words expected_power(Word base, const Words& exponent) const {
        Words base_words(size(), 0);
        base_words[0] = base;
        const Words base_form = multiply(base_words, r_squared_);
        Words result = scalar_.one();
        for (std::size_t bit = bit_count(exponent); bit-- > 0;) {
            result = multiply(result, result);
            if (bit_of(exponent, bit)) {
                result = multiply(result, base_form);
            }
        }
        return result;
    }

private:
    Words n_;
    BigMontgomery scalar_;
    std::size_t limb_count_; // L, as the IFMA kernels choose it.
    Words r_squared_;        // R^2 mod n, which converts a value to Montgomery form.
    Words limb_factor_;      // R^2 / R' mod n.
    Words small_factor_;     // 2^(64k - 52) mod n.
    Words twice_n_;          // 2n, as k + 1 words.
};

/// The lanes of one call to the kernels, as arrays of k + 1 words.
class LaneValues {
public:
    LaneValues(std::size_t lane_count, std::size_t word_count) : values_(lane_count, Words(word_count + 1, 0)) {
        for (Words& value : values_) {
            pointers_.push_back(value.data());
        }
    }

    Words& operator[](std::size_t lane) { return values_[lane]; }
    Word* const* pointers() noexcept { return pointers_.data(); }
    const Word* const* const_pointers() const noexcept { return pointers_.data(); }
    std::size_t size() const noexcept { return values_.size(); }

private:
    std::vector<Words> values_;
    std::vector<Word*> pointers_;
};

/// The values at the edges, each as k + 1 words: 0, 1, n - 1, n - 2, n,
/// n + 1, 2n - 2, and 2n - 1. The kernels accept every value below 2n.
std::vector<Words> edge_values(const ScalarReference& reference) {
    const std::size_t count = reference.size() + 1;
    const Words n = resized(reference.n(), count);
    Words one(count, 0);
    one[0] = 1;
    return {Words(count, 0),
            one,
            minus_small(n, 1),
            minus_small(n, 2),
            n,
            plus(n, one),
            minus_small(reference.twice_n(), 2),
            minus_small(reference.twice_n(), 1)};
}

/// A random value below 2n, as k + 1 words.
Words random_value_below_twice_n(test_support::RandomGenerator& generator, const ScalarReference& reference) {
    const Words& limit = reference.twice_n();
    const std::size_t bits = bit_count(limit);
    for (;;) {
        Words value(limit.size(), 0);
        for (std::size_t i = 0; i * 64 < bits; ++i) {
            value[i] = generator.next();
        }
        if (bits % 64 != 0) {
            value[(bits - 1) / 64] &= (Word{1} << (bits % 64)) - 1;
        }
        if (prime_capacitor::detail::compare_words(value.data(), limit.data(), limit.size()) < 0) {
            return value;
        }
    }
}

/// A random exponent of 1 to maximum_bits bits.
Words random_exponent(test_support::RandomGenerator& generator, std::size_t maximum_bits) {
    const std::size_t bits = 1 + static_cast<std::size_t>(generator.next_below(maximum_bits));
    Words exponent((bits + 63) / 64);
    for (Word& word : exponent) {
        word = generator.next();
    }
    const unsigned top_bits = static_cast<unsigned>((bits - 1) % 64 + 1);
    exponent.back() = generator.next_with_bits(top_bits);
    return exponent;
}

// ### Checks Of One Modulus ###

/// Compares the results of one kernel step with the expected values: each
/// lane must hold a value below 2n that reduces to the expected value.
void check_lanes(const std::string& label, const ScalarReference& reference, LaneValues& results,
                 const std::vector<Words>& expected) {
    for (std::size_t lane = 0; lane < results.size(); ++lane) {
        const std::string lane_label = label + ", lane " + std::to_string(lane);
        CHECK_AT(lane_label, prime_capacitor::detail::compare_words(results[lane].data(), reference.twice_n().data(),
                                                                    reference.size() + 1) < 0);
        CHECK_EQUAL_AT(lane_label, as_number(reference.reduced(results[lane])), as_number(expected[lane]));
    }
}

/// Single steps of the kernels on values at the edges and random values.
void check_single_steps(const std::string& label, const ScalarReference& reference, const IfmaModulus& ifma,
                        IfmaWorkspace& workspace, test_support::RandomGenerator& generator) {
    const std::size_t lanes = ifma.lane_count();
    const std::size_t k = reference.size();
    std::vector<Words> edges = edge_values(reference);
    edges.resize(lanes, edges.back());
    std::vector<Words> randoms(lanes);
    for (Words& value : randoms) {
        value = random_value_below_twice_n(generator, reference);
    }

    for (const std::vector<Words>* inputs : {&edges, &randoms}) {
        const std::string kind = inputs == &edges ? " on edge values" : " on random values";
        // ### Square ###
        LaneValues values(lanes, k);
        std::vector<Words> expected(lanes);
        for (std::size_t lane = 0; lane < lanes; ++lane) {
            values[lane] = (*inputs)[lane];
            expected[lane] = reference.expected_square((*inputs)[lane]);
        }
        ifma.square(values.pointers(), workspace);
        check_lanes(label + ", square" + kind, reference, values, expected);

        // ### Product With The Other Set Of Values ###
        const std::vector<Words>& others = inputs == &edges ? randoms : edges;
        LaneValues factors(lanes, k);
        for (std::size_t lane = 0; lane < lanes; ++lane) {
            values[lane] = (*inputs)[lane];
            factors[lane] = others[lane];
            expected[lane] = reference.expected_product((*inputs)[lane], others[lane]);
        }
        ifma.multiply(values.pointers(), factors.const_pointers(), workspace);
        check_lanes(label + ", product" + kind, reference, values, expected);

        // ### Product With Small Numbers ###
        std::vector<Word> smalls = {0, 1, 2, 3, base_limit - 1, base_limit - 2, generator.next_below(base_limit),
                                    generator.next_below(1u << 20)};
        smalls.resize(lanes, smalls.back());
        for (std::size_t lane = 0; lane < lanes; ++lane) {
            values[lane] = (*inputs)[lane];
            expected[lane] = reference.expected_small_product((*inputs)[lane], smalls[lane]);
        }
        ifma.multiply_small(values.pointers(), smalls.data(), workspace);
        check_lanes(label + ", small product" + kind, reference, values, expected);
    }
}

/// One group of powers: the IFMA result of each lane, reduced below n, must
/// equal the scalar result word for word.
void check_powers(const std::string& label, const ScalarReference& reference, const IfmaModulus& ifma,
                  IfmaWorkspace& workspace, const std::vector<Word>& bases, const Words& exponent) {
    const std::size_t lanes = ifma.lane_count();
    const std::size_t k = reference.size();
    LaneValues results(lanes, k);
    const Words exponent_words = exponent.empty() ? Words(1, 0) : exponent;
    const Words correction =
        IfmaModulus::correction_for_bases(reference.scalar(), two_to_power(reference.scalar(), exponent));
    ifma.power_of_small_bases(bases.data(), exponent_words.data(), bit_count(exponent_words), correction.data(),
                              results.pointers(), workspace);
    const std::string exponent_text = "the " + std::to_string(bit_count(exponent_words)) +
                                      "-bit exponent with lowest word " + std::to_string(exponent_words[0]);
    Words expected;
    for (std::size_t lane = 0; lane < lanes; ++lane) {
        const std::string lane_label = label + ", base " + std::to_string(bases[lane]) + ", " + exponent_text +
                                       ", lane " + std::to_string(lane);
        // A repeated base, as in a short group, has the same expected power.
        if (lane == 0 || bases[lane] != bases[lane - 1]) {
            expected = reference.expected_power(bases[lane], exponent_words);
        }
        CHECK_AT(lane_label, prime_capacitor::detail::compare_words(results[lane].data(), reference.twice_n().data(),
                                                                    k + 1) < 0);
        CHECK_EQUAL_AT(lane_label, as_number(reference.reduced(results[lane])), as_number(expected));
    }
}

/// Every check of one modulus. size_index varies the number of distinct
/// bases in a group, from 1 to 8, from one size to the next. full_exponents
/// adds the exponent n - 1 for a modulus above full_exponent_maximum_bits.
void check_modulus(const Words& n, std::size_t size_index, bool full_exponents,
                   test_support::RandomGenerator& generator) {
    const std::size_t bits = bit_count(n);
    const std::string label = std::to_string(bits) + "-bit modulus " + as_number(n).to_decimal();
    const ScalarReference reference(n);
    const IfmaModulus ifma(reference.scalar());
    CHECK_EQUAL_AT(label, ifma.limb_count(), reference.limb_count());
    IfmaWorkspace workspace(ifma);
    const std::size_t lanes = ifma.lane_count();

    check_single_steps(label, reference, ifma, workspace, generator);

    // ### Random Bases, With A Short Last Group ###
    // The library fills a short last group by repeating its last base.
    const std::size_t distinct = size_index % lanes + 1;
    std::vector<Word> bases(lanes);
    for (std::size_t lane = 0; lane < lanes; ++lane) {
        bases[lane] = lane < distinct ? generator.next_below(base_limit) : bases[distinct - 1];
    }
    check_powers(label, reference, ifma, workspace, bases, random_exponent(generator, short_exponent_maximum_bits));

    // ### Bases And Exponents At The Edges ###
    std::vector<Word> edge_bases = {0, 1, 2, 3, base_limit - 1, generator.next_below(base_limit), 41, 43};
    edge_bases.resize(lanes, edge_bases.back());
    check_powers(label, reference, ifma, workspace, edge_bases, Words{});
    check_powers(label, reference, ifma, workspace, edge_bases, Words{1});
    check_powers(label, reference, ifma, workspace, edge_bases, Words{2});
    if (bits <= full_exponent_maximum_bits) {
        check_powers(label, reference, ifma, workspace, edge_bases, minus_small(n, 1));
        check_powers(label, reference, ifma, workspace, edge_bases, minus_small(n, 2));
    } else if (full_exponents) {
        check_powers(label, reference, ifma, workspace, edge_bases, minus_small(n, 1));
    }
}

/// The sizes from smallest_bits to largest_swept_bits that lie within one bit
/// of a multiple of 52 or of 64, and both ends of the full range.
std::vector<std::size_t> sizes_to_check() {
    std::vector<std::size_t> sizes;
    for (std::size_t bits = smallest_bits; bits <= largest_swept_bits.value(); ++bits) {
        const bool near_limb = (bits + 1) % 52 <= 2;
        const bool near_word = (bits + 1) % 64 <= 2;
        if (near_limb || near_word || bits == smallest_bits) {
            sizes.push_back(bits);
        }
    }
    if (sizes.back() != largest_bits) {
        sizes.push_back(largest_bits);
    }
    return sizes;
}

void test_moduli_of_many_sizes() {
    test_support::RandomGenerator generator(random_seed);
    const std::vector<std::size_t> sizes = sizes_to_check();
    CHECK_AT(sizes.size(), sizes.size() >= minimum_size_count.value());
    for (std::size_t index = 0; index < sizes.size(); ++index) {
        check_modulus(random_modulus(generator, sizes[index]), index, index % full_exponent_interval == 0, generator);
        // Odd offsets from 1 to 15 below the power of two.
        check_modulus(modulus_below_power_of_two(sizes[index], 2 * (index % 8) + 1), index, false, generator);
    }
}

/// The largest modulus the kernels accept, where the sums of products come
/// closest to their bound, and the first size they refuse.
void test_largest_modulus() {
    using prime_capacitor::detail::maximum_ifma_bits;
    test_support::RandomGenerator generator(random_seed + 1);
    const Words n = modulus_below_power_of_two(maximum_ifma_bits, 1);
    const ScalarReference reference(n);
    const IfmaModulus ifma(reference.scalar());
    CHECK_EQUAL(ifma.limb_count(), std::size_t{1023});
    IfmaWorkspace workspace(ifma);
    const std::string label = "the modulus 2^" + std::to_string(maximum_ifma_bits) + " - 1";

    // 2n - 1 and its neighbors have every limb but the lowest and the highest
    // equal to 2^52 - 1, the largest that a limb can hold.
    LaneValues values(ifma.lane_count(), reference.size());
    std::vector<Words> expected(ifma.lane_count());
    const std::vector<Words> edges = edge_values(reference);
    for (std::size_t lane = 0; lane < ifma.lane_count(); ++lane) {
        values[lane] = edges[lane % edges.size()];
        expected[lane] = reference.expected_square(values[lane]);
    }
    ifma.square(values.pointers(), workspace);
    check_lanes(label + ", square on edge values", reference, values, expected);

    std::vector<Word> bases = {2, 3, 5, base_limit - 1, generator.next_below(base_limit), 0, 1, 7};
    bases.resize(ifma.lane_count(), bases.back());
    Words exponent(1, generator.next_with_bits(largest_modulus_exponent_bits));
    check_powers(label, reference, ifma, workspace, bases, exponent);

    // One bit more is refused, and the library uses the scalar arithmetic there.
    const Words too_large = modulus_below_power_of_two(maximum_ifma_bits + 1, 1);
    const BigMontgomery scalar_too_large(too_large.data(), too_large.size());
    bool refused = false;
    try {
        const IfmaModulus refused_modulus(scalar_too_large);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    CHECK(refused);
    CHECK(prime_capacitor::detail::choose_base_kernel(maximum_ifma_bits + 1) == BaseKernel::scalar);
}

/// The arrays that the kernels load as whole registers start on a 64-byte
/// boundary, and copies, moves, and larger sizes keep that alignment.
void test_cache_line_words() {
    using prime_capacitor::detail::CacheLineWords;
    const auto aligned = [](const CacheLineWords& words) {
        return reinterpret_cast<std::uintptr_t>(words.data()) % 64 == 0;
    };
    for (std::size_t size = 1; size <= 41; size += 5) {
        const std::string label = std::to_string(size) + " words";
        CacheLineWords words(size, size);
        CHECK_AT(label, aligned(words));
        const CacheLineWords copy = words;
        CHECK_AT(label + ", copy", aligned(copy));
        CHECK_AT(label + ", copy", copy == words);
        CacheLineWords assigned(3, 0);
        assigned = copy;
        CHECK_AT(label + ", assigned copy", aligned(assigned));
        const CacheLineWords moved = std::move(assigned);
        CHECK_AT(label + ", move", aligned(moved));
        words.resize(9 * size + 13, 1);
        CHECK_AT(label + ", resized", aligned(words));
    }
}

/// Inputs that the kernels must refuse instead of computing a wrong result.
void test_refused_inputs() {
    test_support::RandomGenerator generator(random_seed + 2);
    const Words n = random_modulus(generator, 300);
    const ScalarReference reference(n);
    const BigMontgomery& scalar = reference.scalar();
    const IfmaModulus ifma(scalar);
    IfmaWorkspace workspace(ifma);
    LaneValues values(ifma.lane_count(), n.size());

    // A base of 2^51 or more.
    std::vector<Word> bases(ifma.lane_count(), 3);
    bases[5] = base_limit;
    const Words exponent(1, 5);
    const Words correction = IfmaModulus::correction_for_bases(scalar, two_to_power(reference.scalar(), exponent));
    bool refused_base = false;
    try {
        ifma.power_of_small_bases(bases.data(), exponent.data(), 3, correction.data(), values.pointers(), workspace);
    } catch (const std::invalid_argument&) {
        refused_base = true;
    }
    CHECK(refused_base);

    // An exponent whose top bit is 0: 5 is 101 in binary, so bit 3 is 0.
    bases[5] = 3;
    bool refused_exponent = false;
    try {
        ifma.power_of_small_bases(bases.data(), exponent.data(), 4, correction.data(), values.pointers(), workspace);
    } catch (const std::invalid_argument&) {
        refused_exponent = true;
    }
    CHECK(refused_exponent);

    // A value of 2n.
    values[3] = reference.twice_n();
    bool refused_value = false;
    try {
        ifma.square(values.pointers(), workspace);
    } catch (const std::invalid_argument&) {
        refused_value = true;
    }
    CHECK(refused_value);

    // A workspace made for a modulus with another number of limbs.
    const Words other_n = random_modulus(generator, 700);
    const BigMontgomery other_scalar(other_n.data(), other_n.size());
    const IfmaModulus other_ifma(other_scalar);
    IfmaWorkspace other_workspace(other_ifma);
    values[3] = Words(n.size() + 1, 0);
    bool refused_workspace = false;
    try {
        ifma.square(values.pointers(), other_workspace);
    } catch (const std::invalid_argument&) {
        refused_workspace = true;
    }
    CHECK(refused_workspace);
}

#endif // PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

// ### Bounded-Base Test With Each Kernel ###

/// A number from the test vectors with its expected answer.
struct VectorNumber {
    std::string label;
    BigInteger value;
    bool is_prime;
    bool strong_pseudoprime;
};

/// The odd rows of the big-integer test vectors from 2^64 up, without the
/// primes above largest_vector_prime_bits bits.
std::vector<VectorNumber> numbers_from_test_vectors() {
    std::vector<VectorNumber> numbers;
    test_support::CsvRows rows;
    if (!test_support::load_dataset(vectors_file_name, vectors_file_header, rows)) {
        return numbers;
    }
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const std::vector<std::string>& fields = rows[index];
        BigInteger value;
        try {
            value = BigInteger::from_decimal(fields[0], prime_capacitor::maximum_big_integer_bits);
        } catch (const std::exception&) {
            test_support::report_failure(vectors_file_name, 0, "row " + std::to_string(index + 1),
                                         "The value is not a whole number of up to 131,072 bits. "
                                         "Restore the file from the repository.");
            continue;
        }
        const bool is_prime = fields[1] == "1";
        if (value.bit_length() <= 64 || (value.words()[0] & 1u) == 0 ||
            (is_prime && value.bit_length() > largest_vector_prime_bits.value())) {
            continue;
        }
        numbers.push_back({fields[0] + " (" + fields[4] + ")", value, is_prime, fields[4] == "strong-pseudoprime"});
    }
    return numbers;
}

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

/// The bounded-base test with one kernel forced, on every number, with
/// several chunk sizes and thread counts. Composite numbers run every chunk
/// size, which leaves last groups of every size, with every thread count.
/// Primes, which run every base, use the library's chunk size, with the
/// largest thread count here and with one thread through
/// is_prime_bounded_base.
void check_bounded_base_test(BaseKernel kernel, const std::string& kernel_name,
                             const std::vector<VectorNumber>& numbers) {
    const ForcedKernel forced(kernel);
    CHECK_AT(kernel_name, forced.active());
    for (const VectorNumber& number : numbers) {
        for (const std::size_t chunk_size : chunk_sizes) {
            if (number.is_prime && chunk_size != prime_capacitor::detail::bounded_base_chunk_size) {
                continue;
            }
            for (const unsigned thread_count : thread_counts) {
                if (number.is_prime && thread_count != thread_counts[std::size(thread_counts) - 1]) {
                    continue;
                }
                const std::string label = number.label + " with the " + kernel_name + " kernel, chunks of " +
                                          std::to_string(chunk_size) + ", " + std::to_string(thread_count) +
                                          (thread_count == 1 ? " thread" : " threads");
                CHECK_EQUAL_AT(label,
                               prime_capacitor::detail::passes_bounded_base_test(number.value.words(), thread_count,
                                                                                 chunk_size),
                               number.is_prime);
            }
        }
        CHECK_EQUAL_AT(number.label + " with the " + kernel_name + " kernel",
                       prime_capacitor::is_prime_bounded_base(number.value), number.is_prime);
    }
}

#endif

void test_bounded_base_test_with_each_kernel(bool ifma_checked) {
    const std::vector<VectorNumber> numbers = numbers_from_test_vectors();
    std::size_t strong_pseudoprimes = 0;
    std::size_t primes = 0;
    for (const VectorNumber& number : numbers) {
        strong_pseudoprimes += number.strong_pseudoprime ? 1 : 0;
        primes += number.is_prime ? 1 : 0;
    }
    // The file holds strong pseudoprimes of 65 to 331 bits, and dozens of
    // primes of 65 to 128 bits and more up to 192 bits.
    CHECK_AT(strong_pseudoprimes, strong_pseudoprimes >= 10);
    CHECK_AT(primes, primes >= 50);
    CHECK_AT(numbers.size(), numbers.size() >= 150);

    // The default choice, which uses the IFMA kernels where they can run.
    for (const VectorNumber& number : numbers) {
        CHECK_EQUAL_AT(number.label, prime_capacitor::is_prime_bounded_base(number.value), number.is_prime);
    }
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    check_bounded_base_test(BaseKernel::scalar, "scalar", numbers);
    if (ifma_checked) {
        check_bounded_base_test(BaseKernel::ifma, "IFMA", numbers);
    }
#else
    static_cast<void>(ifma_checked);
#endif
}

// ### Kernel Choice ###

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

/// The checks of the kernel choice that hold on every processor. Returns true
/// when the IFMA kernels can run here.
bool test_kernel_choice() {
    using prime_capacitor::detail::base_kernel_available;
    using prime_capacitor::detail::choose_base_kernel;
    using prime_capacitor::detail::force_base_kernel;
    using prime_capacitor::detail::lanes_of;

    CHECK(base_kernel_available(BaseKernel::automatic));
    CHECK(base_kernel_available(BaseKernel::scalar));
    CHECK_EQUAL(lanes_of(BaseKernel::scalar), std::size_t{4});
    CHECK_EQUAL(lanes_of(BaseKernel::ifma), std::size_t{8});
    const bool ifma_available = base_kernel_available(BaseKernel::ifma);
#  if !defined(PRIME_CAPACITOR_IFMA_KERNEL)
    // A build without the kernels never offers them.
    CHECK(!ifma_available);
#  endif
    CHECK_EQUAL(ifma_available, prime_capacitor::detail::ifma_kernels_available());

    // The normal choice.
    CHECK(choose_base_kernel(1024) == (ifma_available ? BaseKernel::ifma : BaseKernel::scalar));
    CHECK(choose_base_kernel(prime_capacitor::detail::maximum_ifma_bits) ==
          (ifma_available ? BaseKernel::ifma : BaseKernel::scalar));
    CHECK(choose_base_kernel(prime_capacitor::detail::maximum_ifma_bits + 1) == BaseKernel::scalar);

    // A forced kernel, and the return to the normal choice.
    {
        const ForcedKernel forced(BaseKernel::scalar);
        CHECK(forced.active());
        CHECK(choose_base_kernel(1024) == BaseKernel::scalar);
    }
    CHECK(choose_base_kernel(1024) == (ifma_available ? BaseKernel::ifma : BaseKernel::scalar));
    {
        const ForcedKernel forced(BaseKernel::ifma);
        CHECK_EQUAL(forced.active(), ifma_available);
        CHECK(choose_base_kernel(1024) == (ifma_available ? BaseKernel::ifma : BaseKernel::scalar));
        CHECK(choose_base_kernel(prime_capacitor::detail::maximum_ifma_bits + 1) == BaseKernel::scalar);
    }
    return ifma_available;
}

#endif

void run_tests() {
    bool ifma_checked = false;
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    test_cache_line_words();
    ifma_checked = test_kernel_choice();
    if (ifma_checked) {
        test_refused_inputs();
        test_moduli_of_many_sizes();
        test_largest_modulus();
    } else {
        std::cout << "This processor cannot run the AVX-512 IFMA kernels, or the library was built without them, "
                     "so the comparison of the IFMA kernels with the scalar arithmetic was skipped. The bounded-base "
                     "test still runs with the scalar arithmetic.\n";
    }
#else
    std::cout << "This test links to a shared library, which does not export the internal functions, so the "
                 "comparison of the IFMA kernels with the scalar arithmetic was skipped. The bounded-base test "
                 "still runs through the public functions.\n";
#endif
    test_bounded_base_test_with_each_kernel(ifma_checked);
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-ifma-arithmetic", argument_count, arguments, run_tests);
}
