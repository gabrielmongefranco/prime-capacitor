/*
This file is part of Prime Capacitor
test-polynomial-arithmetic.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-01
Summary: Tests of the polynomial arithmetic modulo a large odd number: the
         list of transform primes and their roots of unity, products by
         transforms against the schoolbook product and a product of packed
         integers, product trees, reciprocals, remainders, and evaluation at
         the roots of a product tree, with fixed values computed
         independently with exact integers and random inputs checked against
         slow reference methods.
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
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "big-number-arithmetic.hpp"
#include "polynomial-arithmetic.hpp"
#include "test-support.hpp"

namespace {

namespace detail = prime_capacitor::detail;
using detail::Polynomial;
using detail::Word;
using detail::Words;
using test_support::RandomGenerator;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// The longest polynomials whose products the long tier checks: 2,048
/// coefficients against the schoolbook product, and 61,441, the length the
/// second stage multiplies at its highest level, against the packed product.
constexpr TierValue<bool> long_products{false, true};

/// The largest number of roots for which every count from 1 is evaluated,
/// and the larger counts evaluated in the long tier.
constexpr std::size_t evaluated_counts_in_a_row = 64;
constexpr TierValue<std::size_t> largest_evaluated_count{300, 300};
const std::vector<std::size_t> long_evaluated_counts = {1920, 7680};

/// The lengths whose products are checked at 16 and 33 words, and the
/// lengths each is paired with: a few in the quick tier, all of them in the
/// long tier.
const std::vector<std::size_t> wide_lengths = {1,  2,   3,   31,  32,  33,  63,  64,
                                               65, 127, 128, 129, 255, 256, 257, 300};
const std::vector<std::size_t> quick_wide_partners = {1, 33, 300};

// ### Helpers ###

/// An odd modulus of exactly this many words, with its top bit set.
Words random_modulus(RandomGenerator& random, std::size_t words) {
    Words n(words);
    for (Word& word : n) {
        word = random.next();
    }
    n[0] |= 1u;
    n.back() |= Word{1} << 63;
    return n;
}

/// A random value below n, as exactly as many words as n. Any such value is
/// the Montgomery form of some number.
Words random_coefficient(RandomGenerator& random, const Words& n) {
    Words value(n.size());
    for (Word& word : value) {
        word = random.next();
    }
    value.back() >>= 2; // Below 2^(64 k - 2), which is below n.
    return value;
}

Polynomial random_polynomial(RandomGenerator& random, const Words& n, std::size_t length) {
    Polynomial result(length);
    for (Words& coefficient : result) {
        coefficient = random_coefficient(random, n);
    }
    return result;
}

/// A random monic polynomial of this degree.
Polynomial random_monic(RandomGenerator& random, const detail::BigMontgomery& montgomery, const Words& n,
                        std::size_t degree) {
    Polynomial result = random_polynomial(random, n, degree);
    result.push_back(montgomery.one());
    return result;
}

/// value padded with zero words to k words.
Words padded(Words value, std::size_t k) {
    value.resize(k, 0);
    return value;
}

/// The plain number whose Montgomery form is value.
Words plain(const detail::BigMontgomery& montgomery, const Words& value) {
    return detail::from_montgomery(montgomery, value.data());
}

/// The Montgomery form of a plain number.
Words montgomery_form(const detail::BigMontgomery& montgomery, const Words& value) {
    return detail::to_montgomery(montgomery, value);
}

/// The product of a and b computed by packing each polynomial into one
/// integer, with every coefficient in its own slot of 2 k + 1 words, so that
/// no sum of products spills into the next slot, and multiplying the two
/// integers. Slot t of the result is the exact sum of a_i b_j over
/// i + j = t. The coefficients are Montgomery forms a R and b R, so that sum
/// is a b R^2 modulo n, and dividing its remainder by R gives the Montgomery
/// form a b R.
Polynomial packed_product(const detail::BigMontgomery& montgomery, const Words& n, const Polynomial& a,
                          const Polynomial& b) {
    if (a.empty() || b.empty()) {
        return {};
    }
    const std::size_t k = n.size();
    const std::size_t slot = 2 * k + 1;
    Words packed_a(a.size() * slot, 0);
    Words packed_b(b.size() * slot, 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        std::copy(a[i].begin(), a[i].end(), packed_a.begin() + static_cast<std::ptrdiff_t>(i * slot));
    }
    for (std::size_t i = 0; i < b.size(); ++i) {
        std::copy(b[i].begin(), b[i].end(), packed_b.begin() + static_cast<std::ptrdiff_t>(i * slot));
    }
    Words product = detail::multiply(packed_a, packed_b);
    product.resize((a.size() + b.size()) * slot, 0);
    Polynomial result(a.size() + b.size() - 1);
    for (std::size_t t = 0; t < result.size(); ++t) {
        const Words sum(product.begin() + static_cast<std::ptrdiff_t>(t * slot),
                        product.begin() + static_cast<std::ptrdiff_t>((t + 1) * slot));
        const Words reduced = padded(detail::divide(sum, n).remainder, k);
        result[t] = padded(plain(montgomery, reduced), k);
    }
    return result;
}

/// h modulo the monic g by long division, one leading term at a time, with
/// exactly deg g coefficients in the result.
Polynomial long_division_remainder(const detail::BigMontgomery& montgomery, Polynomial h, const Polynomial& g) {
    const std::size_t k = montgomery.size();
    const std::size_t degree = g.size() - 1;
    Words term(k);
    for (std::size_t top = h.size(); top-- > degree;) {
        const Words lead = h[top];
        for (std::size_t i = 0; i <= degree; ++i) {
            montgomery.multiply(lead.data(), g[i].data(), term.data());
            detail::subtract_modulo(montgomery, h[top - degree + i].data(), term.data(), h[top - degree + i].data());
        }
    }
    h.resize(degree, Words(k, 0));
    return h;
}

/// h(x) by Horner's rule.
Words horner(const detail::BigMontgomery& montgomery, const Polynomial& h, const Words& x) {
    Words value(montgomery.size(), 0);
    for (std::size_t i = h.size(); i-- > 0;) {
        montgomery.multiply(value.data(), x.data(), value.data());
        detail::add_modulo(montgomery, value.data(), h[i].data(), value.data());
    }
    return value;
}

/// The text of an exception's type, or "none" when the call throws nothing.
std::string exception_thrown_by(const std::function<void()>& call) {
    try {
        call();
    } catch (const std::invalid_argument&) {
        return "std::invalid_argument";
    } catch (const std::exception&) {
        return "another exception";
    }
    return "none";
}

/// value * 2^shift, as words.
Words shifted(Word value, std::size_t shift) {
    Words result(shift / 64 + 2, 0);
    result[shift / 64] = value << (shift % 64);
    result[shift / 64 + 1] = shift % 64 == 0 ? 0 : value >> (64 - shift % 64);
    test_support::remove_top_zero_words(result);
    return result;
}

// ### Transform Primes ###

/// Checks the prime list against the rule in the header and against values
/// computed independently, and the count of primes that a product needs.
void check_transform_primes() {
    const std::vector<std::uint64_t>& primes = detail::ntt_primes();
    CHECK_EQUAL(primes.size(), detail::maximum_ntt_primes);
    for (std::size_t index = 0; index < primes.size(); ++index) {
        const std::uint64_t p = primes[index];
        CHECK_AT(index, p > (std::uint64_t{1} << 61) && p < (std::uint64_t{1} << 62));
        CHECK_AT(index, (p & 0xFFFFFFFFu) == 1u);
        CHECK_AT(index, (p >> 32) < (std::uint64_t{1} << 30));
        CHECK_AT(index, test_support::is_prime_by_reference_test(p));
        if (index > 0) {
            CHECK_AT(index, p < primes[index - 1]);
        }
    }
    // No prime of the form is skipped between the first and the last.
    std::size_t count = 0;
    for (std::uint64_t c = (std::uint64_t{1} << 30) - 1; ((c << 32) + 1) >= primes.back(); --c) {
        count += test_support::is_prime_by_reference_test((c << 32) + 1) ? 1u : 0u;
    }
    CHECK_EQUAL(count, detail::maximum_ntt_primes);

    // Values recomputed independently with exact integers in Python.
    CHECK_EQUAL(primes[0], std::uint64_t{4611685941117976577u});
    CHECK_EQUAL(primes[1], std::uint64_t{4611685692009873409u});
    CHECK_EQUAL(primes[2], std::uint64_t{4611685606110527489u});
    CHECK_EQUAL(primes[287], std::uint64_t{4611660025285312513u});
    const std::uint64_t roots[3] = {69433692538710738u, 3385523647569167919u, 3318345213167893729u};
    for (std::size_t index = 0; index < 3; ++index) {
        const std::uint64_t p = primes[index];
        const std::uint64_t w = detail::ntt_root_of_unity(p);
        CHECK_EQUAL_AT(index, w, roots[index]);
        CHECK_EQUAL_AT(index, test_support::power_modulo(w, std::uint64_t{1} << 31, p), p - 1);
        CHECK_EQUAL_AT(index, test_support::power_modulo(w, std::uint64_t{1} << 32, p), std::uint64_t{1});
    }
    // Every root has order exactly 2^32 for a sample across the list.
    for (std::size_t index = 0; index < primes.size(); index += 41) {
        const std::uint64_t p = primes[index];
        const std::uint64_t w = detail::ntt_root_of_unity(p);
        CHECK_EQUAL_AT(index, test_support::power_modulo(w, std::uint64_t{1} << 31, p), p - 1);
    }

    // ceil((2 bits + ceil(log2 length) + 1) / 61), and the primes it counts
    // multiply to more than length * 2^(2 bits).
    struct NeededCase {
        std::size_t bits;
        std::size_t length;
        std::size_t primes;
    };
    const NeededCase cases[] = {{287, 61441, 10}, {320, 61441, 11}, {8192, 61441, 269}, {64, 1, 3}, {64, 2, 3}};
    for (const NeededCase& test_case : cases) {
        const std::string label = std::to_string(test_case.bits) + " bits, length " + std::to_string(test_case.length);
        CHECK_EQUAL_AT(label, detail::ntt_primes_needed(test_case.bits, test_case.length), test_case.primes);
        Words product = {1};
        for (std::size_t index = 0; index < test_case.primes; ++index) {
            product = test_support::multiply_words(product, {primes[index]});
        }
        const Words bound = shifted(test_case.length, 2 * test_case.bits);
        CHECK_AT(label, detail::compare(product, bound) > 0);
    }
    CHECK_EQUAL(detail::ntt_primes_needed(64, 0), detail::ntt_primes_needed(64, 1));
}

/// Checks the arguments that a ring refuses: a length of 0, a length that
/// needs a transform above 2^18 points (including lengths near the top of
/// std::size_t), and a modulus that needs more than
/// 288 primes. 137 full words need 288 primes for 241 coefficients, the
/// smallest block of the second stage, and 138 words need 290.
void check_ring_limits() {
    RandomGenerator random(0x9013001u);
    const std::string invalid = "std::invalid_argument";
    const Words n = random_modulus(random, 2);
    const detail::BigMontgomery montgomery(n.data(), n.size());
    CHECK_EQUAL(exception_thrown_by([&] { detail::PolynomialRing ring(montgomery, 0); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::PolynomialRing ring(montgomery, (std::size_t{1} << 17) + 1); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::PolynomialRing ring(montgomery, std::size_t{1} << 17); }),
                std::string("none"));
    // Lengths whose double does not fit in 64 bits must be refused, not wrapped.
    const std::size_t largest = std::numeric_limits<std::size_t>::max();
    CHECK_EQUAL(exception_thrown_by([&] { detail::PolynomialRing ring(montgomery, largest / 2 + 2); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::PolynomialRing ring(montgomery, largest); }), invalid);

    const Words wide = random_modulus(random, 137);
    const detail::BigMontgomery wide_montgomery(wide.data(), wide.size());
    CHECK_EQUAL(exception_thrown_by([&] { detail::PolynomialRing ring(wide_montgomery, 241); }), std::string("none"));
    const Words wider = random_modulus(random, 138);
    const detail::BigMontgomery wider_montgomery(wider.data(), wider.size());
    CHECK_EQUAL(exception_thrown_by([&] { detail::PolynomialRing ring(wider_montgomery, 241); }), invalid);

    const detail::PolynomialRing ring(montgomery, 10);
    const Polynomial short_one = random_polynomial(random, n, 10);
    const Polynomial long_one = random_polynomial(random, n, 11);
    const Polynomial long_wide = random_polynomial(random, n, 40);
    CHECK_EQUAL(exception_thrown_by([&] { ring.multiply(short_one, long_one); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { ring.multiply_ntt(long_one, short_one); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { ring.multiply(long_wide, long_wide); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { ring.multiply(short_one, short_one); }), std::string("none"));
    Polynomial wrong_size = short_one;
    wrong_size[3].push_back(0);
    CHECK_EQUAL(exception_thrown_by([&] { ring.multiply_ntt(wrong_size, short_one); }), invalid);
}

// ### Products ###

/// Checks the transform product against the schoolbook product and the
/// packed product for one pair of polynomials.
void check_product(const std::string& label, const detail::PolynomialRing& ring,
                   const detail::BigMontgomery& montgomery, const Words& n, const Polynomial& a, const Polynomial& b,
                   bool with_schoolbook) {
    const Polynomial expected = packed_product(montgomery, n, a, b);
    CHECK_AT(label, ring.multiply_ntt(a, b) == expected);
    CHECK_AT(label, ring.multiply(a, b) == expected);
    if (with_schoolbook) {
        CHECK_AT(label, ring.multiply_schoolbook(a, b) == expected);
    }
}

/// Random products for moduli of 1, 2, and 5 words with every pair of
/// lengths up to 40 and many longer ones, then the lengths of wide_lengths
/// for 16 and 33 words.
void check_products() {
    RandomGenerator random(0x9013002u);
    std::vector<std::size_t> lengths;
    for (std::size_t length = 1; length <= 40; ++length) {
        lengths.push_back(length);
    }
    const std::vector<std::size_t> longer = {47, 63, 64, 65, 100, 127, 128, 129, 255, 256, 257, 300};
    const std::vector<std::size_t> partners = {1, 2, 31, 32, 33, 40, 64, 300};
    for (const std::size_t words : {std::size_t{1}, std::size_t{2}, std::size_t{5}}) {
        const Words n = random_modulus(random, words);
        const detail::BigMontgomery montgomery(n.data(), n.size());
        const detail::PolynomialRing ring(montgomery, 300);
        for (const std::size_t a_length : lengths) {
            for (const std::size_t b_length : lengths) {
                const std::string label = std::to_string(words) + " words, " + std::to_string(a_length) + " by " +
                                          std::to_string(b_length);
                check_product(label, ring, montgomery, n, random_polynomial(random, n, a_length),
                              random_polynomial(random, n, b_length), true);
            }
        }
        for (const std::size_t a_length : longer) {
            for (const std::size_t b_length : partners) {
                const std::string label = std::to_string(words) + " words, " + std::to_string(a_length) + " by " +
                                          std::to_string(b_length);
                check_product(label, ring, montgomery, n, random_polynomial(random, n, a_length),
                              random_polynomial(random, n, b_length), true);
                check_product(label + " swapped", ring, montgomery, n, random_polynomial(random, n, b_length),
                              random_polynomial(random, n, a_length), true);
            }
        }
    }
    for (const std::size_t words : {std::size_t{16}, std::size_t{33}}) {
        const Words n = random_modulus(random, words);
        const detail::BigMontgomery montgomery(n.data(), n.size());
        const detail::PolynomialRing ring(montgomery, 300);
        const std::vector<std::size_t>& wide_partners = test_support::long_tier() ? wide_lengths : quick_wide_partners;
        for (const std::size_t a_length : wide_lengths) {
            for (const std::size_t b_length : wide_partners) {
                const std::string label = std::to_string(words) + " words, " + std::to_string(a_length) + " by " +
                                          std::to_string(b_length);
                // The schoolbook product of two long polynomials of 33 words
                // takes long, so it is checked when one factor is short.
                const bool with_schoolbook = a_length <= 65 || b_length <= 65;
                check_product(label, ring, montgomery, n, random_polynomial(random, n, a_length),
                              random_polynomial(random, n, b_length), with_schoolbook);
            }
        }
    }
}

/// Products at the edges: every coefficient n - 1, the largest value the
/// reconstruction sees; result lengths 2^j and 2^j + 1, where the transform
/// length steps up; empty and one-coefficient factors; a polynomial times
/// itself, which transforms it once; and a repeated call.
void check_product_edges() {
    RandomGenerator random(0x9013003u);
    for (const std::size_t words : {std::size_t{1}, std::size_t{2}, std::size_t{5}}) {
        const Words n = random_modulus(random, words);
        const detail::BigMontgomery montgomery(n.data(), n.size());
        const detail::PolynomialRing ring(montgomery, 513);
        const std::string prefix = std::to_string(words) + " words, ";

        const Words largest = padded(detail::subtract(n, {1}), words);
        for (const std::size_t length : {std::size_t{1}, std::size_t{32}, std::size_t{300}, std::size_t{513}}) {
            const Polynomial all_largest(length, largest);
            check_product(prefix + "n - 1, length " + std::to_string(length), ring, montgomery, n, all_largest,
                          all_largest, true);
        }
        for (std::size_t power = 32; power <= 512; power *= 2) {
            for (const std::size_t total : {power, power + 1}) {
                const std::size_t a_length = total / 2;
                const std::size_t b_length = total + 1 - a_length;
                check_product(prefix + "result length " + std::to_string(total), ring, montgomery, n,
                              random_polynomial(random, n, a_length), random_polynomial(random, n, b_length), true);
            }
        }
        const Polynomial some = random_polynomial(random, n, 50);
        CHECK_AT(prefix + "empty", ring.multiply(Polynomial{}, some).empty());
        CHECK_AT(prefix + "empty", ring.multiply_ntt(some, Polynomial{}).empty());
        CHECK_AT(prefix + "empty", ring.multiply_schoolbook(Polynomial{}, Polynomial{}).empty());
        check_product(prefix + "one coefficient", ring, montgomery, n, random_polynomial(random, n, 1), some, true);

        const Polynomial square_input = random_polynomial(random, n, 200);
        CHECK_AT(prefix + "square", ring.multiply_ntt(square_input, square_input) ==
                                        packed_product(montgomery, n, square_input, square_input));
        const Polynomial other = random_polynomial(random, n, 200);
        CHECK_AT(prefix + "repeated", ring.multiply_ntt(square_input, other) == ring.multiply_ntt(square_input, other));
    }

    if (!long_products.value()) {
        return;
    }
    for (const std::size_t words : {std::size_t{1}, std::size_t{5}}) {
        const Words n = random_modulus(random, words);
        const detail::BigMontgomery montgomery(n.data(), n.size());
        const detail::PolynomialRing ring(montgomery, 61441);
        const std::string prefix = std::to_string(words) + " words, ";
        check_product(prefix + "2048 by 2048", ring, montgomery, n, random_polynomial(random, n, 2048),
                      random_polynomial(random, n, 2048), true);
        check_product(prefix + "61441 by 61441", ring, montgomery, n, random_polynomial(random, n, 61441),
                      random_polynomial(random, n, 61441), false);
        const Polynomial all_largest(61441, padded(detail::subtract(n, {1}), words));
        check_product(prefix + "61441 of n - 1", ring, montgomery, n, all_largest, all_largest, false);
    }
}

// ### Product Trees ###

/// The roots 1 to 8 modulo 2^127 - 1: the product of X - r is
/// X^8 - 36 X^7 + 546 X^6 - 4536 X^5 + 22449 X^4 - 67284 X^3 + 118124 X^2
/// - 109584 X + 40320, and X^3 + 2 X + 5 takes the values 8, 17, 38, 77,
/// 140, 233, 362, and 533 there. Both were worked out independently with
/// exact integers.
void check_small_tree() {
    const Words n = {~Word{0}, (Word{1} << 63) - 1};
    const detail::BigMontgomery montgomery(n.data(), n.size());
    const detail::PolynomialRing ring(montgomery, 9);
    std::vector<Words> roots;
    for (Word r = 1; r <= 8; ++r) {
        roots.push_back(padded(montgomery_form(montgomery, {r}), 2));
    }
    const detail::ProductTree tree = detail::product_tree(ring, roots);
    const auto minus = [&](Word value) { return detail::subtract(n, {value}); };
    const std::vector<Words> expected = {{40320}, minus(109584), {118124}, minus(67284), {22449},
                                         minus(4536), {546},       minus(36),  {1}};
    CHECK_EQUAL(tree.levels[0][0].size(), expected.size());
    for (std::size_t i = 0; i < expected.size() && i < tree.levels[0][0].size(); ++i) {
        CHECK_AT(i, plain(montgomery, tree.levels[0][0][i]) == expected[i]);
    }
    CHECK_EQUAL(tree.levels.size(), std::size_t{4});

    // X^3 + 2 X + 5.
    const Polynomial h = {padded(montgomery_form(montgomery, {5}), 2), padded(montgomery_form(montgomery, {2}), 2),
                          Words(2, 0), montgomery.one()};
    const std::vector<Words> values =
        detail::evaluate_at_roots(ring, h, tree, detail::reciprocal(ring, tree.levels[0][0]));
    const Word expected_values[] = {8, 17, 38, 77, 140, 233, 362, 533};
    for (std::size_t i = 0; i < 8; ++i) {
        CHECK_AT(i, plain(montgomery, values[i]) == Words{expected_values[i]});
    }
}

/// Checks the shape of a tree over count roots: the number of levels, each
/// node's degree by the halving rule, every internal node equal to the
/// product of its children, and the leaves equal to X - r in the order of
/// the roots.
void check_tree_shape(const std::string& label, const detail::PolynomialRing& ring, const detail::ProductTree& tree,
                      const std::vector<Words>& roots) {
    struct Range {
        std::size_t first;
        std::size_t count;
    };
    std::vector<Range> level = {{0, roots.size()}};
    std::vector<bool> leaf_seen(roots.size(), false);
    std::size_t depth = 0;
    for (; !level.empty(); ++depth) {
        if (depth >= tree.levels.size() || tree.levels[depth].size() != level.size()) {
            CHECK_AT(label + " level " + std::to_string(depth), false);
            return;
        }
        std::vector<Range> next;
        std::size_t child = 0;
        for (std::size_t index = 0; index < level.size(); ++index) {
            const Range range = level[index];
            const Polynomial& node = tree.levels[depth][index];
            CHECK_EQUAL_AT(label, node.size(), range.count + 1);
            CHECK_AT(label, node.back() == ring.arithmetic().one());
            if (range.count == 1) {
                Words root(ring.size());
                const Words zero(ring.size(), 0);
                detail::subtract_modulo(ring.arithmetic(), zero.data(), node[0].data(), root.data());
                CHECK_AT(label, root == roots[range.first]);
                leaf_seen[range.first] = true;
                continue;
            }
            const Range left = {range.first, range.count / 2};
            const Range right = {range.first + range.count / 2, range.count - range.count / 2};
            if (depth + 1 < tree.levels.size() && child + 1 < tree.levels[depth + 1].size()) {
                const Polynomial& left_node = tree.levels[depth + 1][child];
                const Polynomial& right_node = tree.levels[depth + 1][child + 1];
                CHECK_AT(label, node == ring.multiply(left_node, right_node));
                const std::size_t a = left_node.size();
                const std::size_t b = right_node.size();
                CHECK_AT(label, a <= b && b <= a + 1);
            }
            child += 2;
            next.push_back(left);
            next.push_back(right);
        }
        level = std::move(next);
    }
    CHECK_EQUAL_AT(label, depth, tree.levels.size());
    for (std::size_t index = 0; index < leaf_seen.size(); ++index) {
        CHECK_AT(label, leaf_seen[index]);
    }
}

/// Random trees: the shape, the root against the schoolbook product of the
/// leaves for the smaller sizes, and polynomial_from_roots against the root.
void check_product_trees() {
    RandomGenerator random(0x9013004u);
    const Words n = random_modulus(random, 2);
    const detail::BigMontgomery montgomery(n.data(), n.size());
    const detail::PolynomialRing ring(montgomery, 1921);
    for (const std::size_t count : std::vector<std::size_t>{1, 2, 3, 4, 5, 6, 7, 17, 240, 241, 1920}) {
        const std::string label = std::to_string(count) + " roots";
        std::vector<Words> roots;
        for (std::size_t index = 0; index < count; ++index) {
            roots.push_back(random_coefficient(random, n));
        }
        if (count == 6) {
            roots[4] = roots[1]; // Equal roots are allowed.
        }
        const detail::ProductTree tree = detail::product_tree(ring, roots);
        check_tree_shape(label, ring, tree, roots);
        CHECK_AT(label, detail::polynomial_from_roots(ring, roots) == tree.levels[0][0]);
        if (count <= 241) {
            Polynomial product = {ring.arithmetic().one()};
            for (const Words& root : roots) {
                Words negative(ring.size());
                const Words zero(ring.size(), 0);
                detail::subtract_modulo(ring.arithmetic(), zero.data(), root.data(), negative.data());
                product = ring.multiply_schoolbook(product, Polynomial{negative, ring.arithmetic().one()});
            }
            CHECK_AT(label, product == tree.levels[0][0]);
        }
    }
    const std::string invalid = "std::invalid_argument";
    CHECK_EQUAL(exception_thrown_by([&] { detail::product_tree(ring, {}); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::polynomial_from_roots(ring, {}); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::product_tree(ring, {Words{1}}); }), invalid);
}

// ### Reciprocals and Remainders ###

/// RECIP(F) F = X^(2d) - r with deg r < d: the top d + 1 coefficients of the
/// product are 0, ..., 0, 1. Also checks the reciprocals of the children of
/// every node of random trees, and of random pairs of monic polynomials
/// whose degrees differ by 0, 1, and 5.
void check_reciprocals() {
    RandomGenerator random(0x9013005u);
    const Words n = random_modulus(random, 2);
    const detail::BigMontgomery montgomery(n.data(), n.size());
    const detail::PolynomialRing ring(montgomery, 600);
    const Words zero(2, 0);

    std::vector<std::size_t> degrees;
    for (std::size_t degree = 1; degree <= 100; ++degree) {
        degrees.push_back(degree);
    }
    degrees.push_back(240);
    degrees.push_back(241);
    for (const std::size_t degree : degrees) {
        const std::string label = "degree " + std::to_string(degree);
        const Polynomial f = random_monic(random, montgomery, n, degree);
        const Polynomial r = detail::reciprocal(ring, f);
        CHECK_EQUAL_AT(label, r.size(), degree + 1);
        const Polynomial product = ring.multiply(r, f);
        CHECK_EQUAL_AT(label, product.size(), 2 * degree + 1);
        for (std::size_t i = degree; i < 2 * degree && i < product.size(); ++i) {
            CHECK_AT(label, product[i] == zero);
        }
        if (product.size() == 2 * degree + 1) {
            CHECK_AT(label, product[2 * degree] == montgomery.one());
        }
    }

    for (std::size_t count = 2; count <= 64; ++count) {
        std::vector<Words> roots;
        for (std::size_t index = 0; index < count; ++index) {
            roots.push_back(random_coefficient(random, n));
        }
        const detail::ProductTree tree = detail::product_tree(ring, roots);
        for (std::size_t depth = 0; depth + 1 < tree.levels.size(); ++depth) {
            std::size_t child = 0;
            for (const Polynomial& node : tree.levels[depth]) {
                if (node.size() <= 2) {
                    continue;
                }
                const Polynomial& left = tree.levels[depth + 1][child];
                const Polynomial& right = tree.levels[depth + 1][child + 1];
                child += 2;
                const std::pair<Polynomial, Polynomial> children =
                    detail::child_reciprocals(ring, detail::reciprocal(ring, node), left, right);
                CHECK_AT(count, children.first == detail::reciprocal(ring, left));
                CHECK_AT(count, children.second == detail::reciprocal(ring, right));
            }
        }
    }

    for (const std::size_t difference : {std::size_t{0}, std::size_t{1}, std::size_t{5}}) {
        for (std::size_t degree = 1; degree <= 40; ++degree) {
            const std::string label = std::to_string(degree) + " and " + std::to_string(degree + difference);
            const Polynomial a = random_monic(random, montgomery, n, degree);
            const Polynomial b = random_monic(random, montgomery, n, degree + difference);
            const Polynomial g = ring.multiply(a, b);
            const Polynomial g_reciprocal = detail::reciprocal(ring, g);
            const std::pair<Polynomial, Polynomial> both = detail::child_reciprocals(ring, g_reciprocal, a, b);
            CHECK_AT(label, both.first == detail::reciprocal(ring, a));
            CHECK_AT(label, both.second == detail::reciprocal(ring, b));
            const std::pair<Polynomial, Polynomial> swapped = detail::child_reciprocals(ring, g_reciprocal, b, a);
            CHECK_AT(label, swapped.first == both.second);
            CHECK_AT(label, swapped.second == both.first);
        }
    }

    const std::string invalid = "std::invalid_argument";
    Polynomial not_monic = random_monic(random, montgomery, n, 5);
    not_monic.back() = zero;
    CHECK_EQUAL(exception_thrown_by([&] { detail::reciprocal(ring, not_monic); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::reciprocal(ring, Polynomial{montgomery.one()}); }), invalid);
}

/// remainder() against long division for every length of H from 0 to
/// 2 d + 1 and monic G of degree 1 to 60, and its refusals.
void check_remainders() {
    RandomGenerator random(0x9013006u);
    const Words n = random_modulus(random, 3);
    const detail::BigMontgomery montgomery(n.data(), n.size());
    const detail::PolynomialRing ring(montgomery, 130);
    for (std::size_t degree = 1; degree <= 60; ++degree) {
        const Polynomial g = random_monic(random, montgomery, n, degree);
        const Polynomial g_reciprocal = detail::reciprocal(ring, g);
        for (std::size_t length = 0; length <= 2 * degree + 1; ++length) {
            const std::string label = "degree " + std::to_string(degree) + ", length " + std::to_string(length);
            const Polynomial h = random_polynomial(random, n, length);
            CHECK_AT(label, detail::remainder(ring, h, g, g_reciprocal) == long_division_remainder(montgomery, h, g));
        }
    }
    const std::string invalid = "std::invalid_argument";
    const Polynomial g = random_monic(random, montgomery, n, 4);
    const Polynomial g_reciprocal = detail::reciprocal(ring, g);
    CHECK_EQUAL(exception_thrown_by([&] { detail::remainder(ring, random_polynomial(random, n, 10), g, g_reciprocal); }),
                invalid);
    Polynomial wrong_reciprocal = g_reciprocal;
    wrong_reciprocal.push_back(montgomery.one());
    CHECK_EQUAL(
        exception_thrown_by([&] { detail::remainder(ring, random_polynomial(random, n, 9), g, wrong_reciprocal); }),
        invalid);
    Polynomial not_monic = g;
    not_monic.back() = Words(3, 0);
    CHECK_EQUAL(
        exception_thrown_by([&] { detail::remainder(ring, random_polynomial(random, n, 9), not_monic, g_reciprocal); }),
        invalid);
}

// ### Evaluation ###

/// evaluate_at_roots against Horner's rule at every root, for each count of
/// roots in a row up to evaluated_counts_in_a_row, then for every eighth
/// count up to largest_evaluated_count, and, in the long tier, for the
/// counts of long_evaluated_counts. Repeated roots give repeated values.
void check_evaluation() {
    RandomGenerator random(0x9013007u);
    const Words n = random_modulus(random, 2);
    const detail::BigMontgomery montgomery(n.data(), n.size());
    const detail::PolynomialRing ring(montgomery, 7681);

    std::vector<std::size_t> counts;
    for (std::size_t count = 1; count <= evaluated_counts_in_a_row; ++count) {
        counts.push_back(count);
    }
    for (std::size_t count = evaluated_counts_in_a_row + 8; count <= largest_evaluated_count.value(); count += 8) {
        counts.push_back(count);
    }
    if (test_support::long_tier()) {
        counts.insert(counts.end(), long_evaluated_counts.begin(), long_evaluated_counts.end());
    }
    for (const std::size_t count : counts) {
        const std::string label = std::to_string(count) + " roots";
        std::vector<Words> roots;
        for (std::size_t index = 0; index < count; ++index) {
            roots.push_back(random_coefficient(random, n));
        }
        if (count >= 4) {
            roots[count - 1] = roots[0];
            roots[count / 2] = roots[0];
        }
        const detail::ProductTree tree = detail::product_tree(ring, roots);
        const Polynomial root_reciprocal = detail::reciprocal(ring, tree.levels[0][0]);
        for (const std::size_t length : {count, count / 2, std::size_t{0}}) {
            const Polynomial h = random_polynomial(random, n, length);
            const std::vector<Words> values = detail::evaluate_at_roots(ring, h, tree, root_reciprocal);
            CHECK_EQUAL_AT(label, values.size(), count);
            for (std::size_t index = 0; index < count && index < values.size(); ++index) {
                CHECK_AT(label, values[index] == horner(montgomery, h, roots[index]));
            }
            if (count >= 4 && values.size() == count) {
                CHECK_AT(label, values[count - 1] == values[0] && values[count / 2] == values[0]);
            }
        }
        const Polynomial too_long = random_polynomial(random, n, count + 1);
        CHECK_EQUAL_AT(label,
                       exception_thrown_by([&] { detail::evaluate_at_roots(ring, too_long, tree, root_reciprocal); }),
                       std::string("std::invalid_argument"));
    }
}

void run_tests() {
    check_transform_primes();
    check_ring_limits();
    check_products();
    check_product_edges();
    check_small_tree();
    check_product_trees();
    check_reciprocals();
    check_remainders();
    check_evaluation();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-polynomial-arithmetic", argument_count, arguments, run_tests);
}
