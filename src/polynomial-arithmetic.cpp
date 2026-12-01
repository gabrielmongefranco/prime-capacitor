/*
This file is part of Prime Capacitor
polynomial-arithmetic.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-01
Summary: Polynomials with coefficients modulo a large odd n: schoolbook and
         number-theoretic transform products, product trees, reciprocals by
         Newton's iteration, remainders, and evaluation at the roots of a
         product tree.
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

#include "polynomial-arithmetic.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {
namespace {

// ### Configuration ###

/// The transform primes are c * 2^32 + 1, so each has roots of unity of
/// every order up to 2^32, far more than the longest transform needs.
constexpr unsigned ntt_prime_two_adic_bits = 32;

/// Every transform prime is above 2^61, so each adds at least 61 bits to the
/// product of the primes.
constexpr std::uint64_t ntt_prime_bits_each = 61;

// ### Small Helpers ###

/// ceil(log2(value)) for a value of 1 or more.
unsigned ceiling_log2(std::uint64_t value) noexcept {
    return value <= 1 ? 0u : bit_length(value - 1);
}

/// (a + b) mod p for a and b below p < 2^62, where a + b cannot wrap.
std::uint64_t add_residues(std::uint64_t a, std::uint64_t b, std::uint64_t p) noexcept {
    const std::uint64_t sum = a + b;
    return sum >= p ? sum - p : sum;
}

/// (a - b) mod p for a and b below p.
std::uint64_t subtract_residues(std::uint64_t a, std::uint64_t b, std::uint64_t p) noexcept {
    return a >= b ? a - b : a + (p - b);
}

/// base^exponent for a Montgomery form base, as a Montgomery form.
std::uint64_t power_residue(const MontgomeryModulus& modulus, std::uint64_t base, std::uint64_t exponent) noexcept {
    std::uint64_t result = modulus.one();
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result = modulus.multiply(result, base);
        }
        base = modulus.square(base);
        exponent >>= 1;
    }
    return result;
}

/// The coefficient at value, k words, modulo p, times 2^-64. Horner's rule
/// runs over the words from the top, and each step folds in one word with a
/// single Montgomery reduction: with residue = T 2^-64 for the value T read
/// so far, the reduction of the 128-bit number (T mod p) 2^64 + word gives
/// (T 2^64 + word) 2^-64, the same form for the longer value.
std::uint64_t scaled_residue(const MontgomeryModulus& modulus, std::uint64_t conversion, const Word* value,
                             std::size_t k) noexcept {
    std::uint64_t residue = 0;
    for (std::size_t index = k; index-- > 0;) {
        // multiply(residue, conversion) = residue * 2^128 / 2^64 = T mod p.
        residue = modulus.reduce(Product128{value[index], modulus.multiply(residue, conversion)});
    }
    return residue;
}

/// The forward transform of length L = length, in place: natural order in,
/// bit-reversed order out, the orders of Algorithm 2.2 (ForwardFFT) in
/// R. P. Brent and P. Zimmermann, Modern Computer Arithmetic, Cambridge
/// University Press, 2010, version 0.5.9, section 2.3.2,
/// https://members.loria.fr/PZimmermann/mca/mca-cup-0.5.9.pdf . Each pass
/// takes pairs half apart, writes their sum to the first and their
/// difference times a root of unity to the second, and halves the distance.
/// roots[h + j] is the Montgomery form of w_(2h)^j, where w_(2h) is a
/// primitive root of unity of order 2h. The values stay below p.
void forward_transform(const MontgomeryModulus& modulus, const std::uint64_t* roots, std::uint64_t* values,
                       std::size_t length) noexcept {
    const std::uint64_t p = modulus.modulus();
    for (std::size_t half = length / 2; half >= 1; half /= 2) {
        const std::uint64_t* pass_roots = roots + half;
        for (std::size_t start = 0; start < length; start += 2 * half) {
            std::uint64_t* low = values + start;
            std::uint64_t* high = low + half;
            for (std::size_t j = 0; j < half; ++j) {
                const std::uint64_t u = low[j];
                const std::uint64_t v = high[j];
                low[j] = add_residues(u, v, p);
                high[j] = modulus.multiply(subtract_residues(u, v, p), pass_roots[j]);
            }
        }
    }
}

/// The backward transform of length L, in place: bit-reversed order in,
/// natural order out, the orders of Algorithm 2.3 (BackwardFFT) in the same
/// book. Each pass multiplies the second of a pair by a root of unity, then
/// writes the sum and the difference, and doubles the distance. It uses the
/// same roots as forward_transform instead of their inverses, so after a
/// forward transform it gives L times the input with the entries 1 to L - 1
/// in reverse order. The product code reads the entries in reverse order to
/// undo that.
void backward_transform(const MontgomeryModulus& modulus, const std::uint64_t* roots, std::uint64_t* values,
                        std::size_t length) noexcept {
    const std::uint64_t p = modulus.modulus();
    for (std::size_t half = 1; half < length; half *= 2) {
        const std::uint64_t* pass_roots = roots + half;
        for (std::size_t start = 0; start < length; start += 2 * half) {
            std::uint64_t* low = values + start;
            std::uint64_t* high = low + half;
            for (std::size_t j = 0; j < half; ++j) {
                const std::uint64_t u = low[j];
                const std::uint64_t v = modulus.multiply(high[j], pass_roots[j]);
                low[j] = add_residues(u, v, p);
                high[j] = subtract_residues(u, v, p);
            }
        }
    }
}

/// Adds the full product a * b of two k-word values into the 2k + 1 words
/// at sum, carrying upward.
void add_product(const Word* a, const Word* b, std::size_t k, Word* sum) noexcept {
    for (std::size_t u = 0; u < k; ++u) {
        Word carry = 0;
        for (std::size_t v = 0; v < k; ++v) {
            sum[u + v] = multiply_add(a[u], b[v], sum[u + v], carry, carry);
        }
        for (std::size_t index = u + k; carry != 0; ++index) {
            const Word word = sum[index] + carry;
            carry = static_cast<Word>(word < carry);
            sum[index] = word;
        }
    }
}

/// count * width words, or std::bad_alloc when that is more than a vector of
/// words can hold. The product is formed in 64 bits, because std::size_t
/// has only 32 bits on some platforms.
std::size_t word_count_for(std::size_t count, std::size_t width) {
    const std::uint64_t total = static_cast<std::uint64_t>(count) * static_cast<std::uint64_t>(width);
    if (width != 0 && total / width != count) {
        throw std::bad_alloc();
    }
    if (total > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max() / sizeof(Word))) {
        throw std::bad_alloc();
    }
    return static_cast<std::size_t>(total);
}

/// Checks that every coefficient of a has exactly k words.
void check_coefficients(const Polynomial& a, std::size_t k) {
    for (const Words& coefficient : a) {
        if (coefficient.size() != k) {
            throw std::invalid_argument("A polynomial coefficient does not have as many words as the modulus. Pass "
                                        "coefficients as Montgomery forms of exactly that size.");
        }
    }
}

/// True when the last coefficient of a is the Montgomery form of 1.
bool is_monic(const PolynomialRing& ring, const Polynomial& a) {
    return !a.empty() && a.back() == ring.arithmetic().one();
}

void require_monic(const PolynomialRing& ring, const Polynomial& a) {
    if (a.size() < 2 || !is_monic(ring, a)) {
        throw std::invalid_argument("The polynomial must be monic, with degree 1 or more. Pass a polynomial whose "
                                    "leading coefficient is the Montgomery form of 1.");
    }
}

/// The negative of a Montgomery form, modulo n.
Words negated(const PolynomialRing& ring, const Words& value) {
    Words result(ring.size(), 0);
    const Words zero(ring.size(), 0);
    subtract_modulo(ring.arithmetic(), zero.data(), value.data(), result.data());
    return result;
}

/// The leaf X - root, lowest coefficient first.
Polynomial leaf_polynomial(const PolynomialRing& ring, const Words& root) {
    if (root.size() != ring.size()) {
        throw std::invalid_argument("A root does not have as many words as the modulus. Pass roots as Montgomery "
                                    "forms of exactly that size.");
    }
    return Polynomial{negated(ring, root), ring.arithmetic().one()};
}

/// Builds the node of the product tree over count roots from first, with
/// its subtree, and stores it at the end of levels[depth]. Returns its
/// position there. The children go to levels[depth + 1], left first, so
/// each level is filled from left to right.
std::size_t build_tree_node(const PolynomialRing& ring, const std::vector<Words>& roots, std::size_t first,
                            std::size_t count, std::size_t depth, std::vector<std::vector<Polynomial>>& levels) {
    Polynomial node;
    if (count == 1) {
        node = leaf_polynomial(ring, roots[first]);
    } else {
        const std::size_t left_count = count / 2;
        const std::size_t left = build_tree_node(ring, roots, first, left_count, depth + 1, levels);
        const std::size_t right = build_tree_node(ring, roots, first + left_count, count - left_count, depth + 1, levels);
        node = ring.multiply(levels[depth + 1][left], levels[depth + 1][right]);
    }
    levels[depth].push_back(std::move(node));
    return levels[depth].size() - 1;
}

/// The product of X - r over count roots from first, split as the tree is.
Polynomial product_of_roots(const PolynomialRing& ring, const std::vector<Words>& roots, std::size_t first,
                            std::size_t count) {
    if (count == 1) {
        return leaf_polynomial(ring, roots[first]);
    }
    const std::size_t left_count = count / 2;
    const Polynomial left = product_of_roots(ring, roots, first, left_count);
    const Polynomial right = product_of_roots(ring, roots, first + left_count, count - left_count);
    return ring.multiply(left, right);
}

/// A node of the remainder tree that evaluate_at_roots walks down.
struct PendingNode {
    Polynomial remainder;  // H mod the node.
    Polynomial reciprocal; // RECIP of the node.
    std::size_t first;     // The first of the node's roots.
    std::size_t count;     // The number of the node's roots.
};

} // namespace

// ### Transform Primes ###

const std::vector<std::uint64_t>& ntt_primes() {
    static const std::vector<std::uint64_t> primes = [] {
        std::vector<std::uint64_t> list;
        list.reserve(maximum_ntt_primes);
        for (std::uint64_t c = (std::uint64_t{1} << 30) - 1; list.size() < maximum_ntt_primes; --c) {
            const std::uint64_t candidate = (c << ntt_prime_two_adic_bits) + 1;
            if (prime_capacitor::is_prime(candidate)) {
                list.push_back(candidate);
            }
        }
        return list;
    }();
    return primes;
}

std::uint64_t ntt_root_of_unity(std::uint64_t prime) noexcept {
    const MontgomeryModulus modulus(prime);
    const std::uint64_t conversion = modulus.compute_conversion_factor();
    for (std::uint64_t g = 3;; ++g) {
        const std::uint64_t base = modulus.to_montgomery(g, conversion);
        if (power_residue(modulus, base, (prime - 1) / 2) != modulus.one()) {
            return modulus.from_montgomery(power_residue(modulus, base, (prime - 1) >> ntt_prime_two_adic_bits));
        }
    }
}

std::size_t ntt_primes_needed(std::size_t modulus_bits, std::size_t length) noexcept {
    const std::uint64_t bits = static_cast<std::uint64_t>(modulus_bits);
    if (bits > (std::uint64_t{1} << 60)) {
        return std::numeric_limits<std::size_t>::max();
    }
    const std::uint64_t needed_bits = 2 * bits + ceiling_log2(length == 0 ? 1 : length) + 1;
    const std::uint64_t needed = (needed_bits + ntt_prime_bits_each - 1) / ntt_prime_bits_each;
    if (needed > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
        return std::numeric_limits<std::size_t>::max();
    }
    return static_cast<std::size_t>(needed);
}

// ### Products ###

PolynomialRing::PolynomialRing(const BigMontgomery& montgomery, std::size_t maximum_length)
    : montgomery_(montgomery),
      modulus_(montgomery.modulus(), montgomery.modulus() + montgomery.size()),
      maximum_length_(maximum_length),
      maximum_log_length_(0) {
    if (maximum_length == 0) {
        throw std::invalid_argument("The longest polynomial factor must be 1 or more coefficients. Pass a larger "
                                    "length.");
    }
    // Checked before doubling, so a length near 2^64 cannot wrap to a short transform.
    const std::uint64_t longest_factor = std::uint64_t{1} << (maximum_ntt_log_length - 1);
    if (static_cast<std::uint64_t>(maximum_length) > longest_factor) {
        throw std::invalid_argument("The polynomial factors would need a transform longer than 2^18 points. Pass a "
                                    "shorter length.");
    }
    maximum_log_length_ = ceiling_log2(2 * static_cast<std::uint64_t>(maximum_length) - 1);
    if (maximum_log_length_ > maximum_ntt_log_length) {
        throw std::invalid_argument("The polynomial factors would need a transform longer than 2^18 points. Pass a "
                                    "shorter length.");
    }
    const std::size_t k = montgomery.size();
    const std::size_t modulus_bits = bit_length_of_words(modulus_.data(), k);
    const std::size_t count = ntt_primes_needed(modulus_bits, maximum_length);
    if (count > maximum_ntt_primes) {
        throw std::invalid_argument("The modulus is too large for the transform primes: its products would need "
                                    "more than 288 of them. Pass a smaller modulus or a shorter length.");
    }

    const std::vector<std::uint64_t>& prime_list = ntt_primes();
    const std::size_t longest = std::size_t{1} << maximum_log_length_;
    primes_.reserve(count);
    for (std::size_t t = 0; t < count; ++t) {
        const std::uint64_t p = prime_list[t];
        const MontgomeryModulus modulus(p);
        const std::uint64_t conversion = modulus.compute_conversion_factor();
        TransformPrime prime{modulus, conversion, {}, {}, {}};

        // roots[h + j] = w_(2h)^j for each power of two h below the longest
        // length and each j below h, so each pass reads its roots in a row.
        prime.roots.assign(longest, modulus.one());
        std::uint64_t root = modulus.to_montgomery(ntt_root_of_unity(p), conversion); // Order 2^32.
        for (unsigned step = maximum_log_length_; step < ntt_prime_two_adic_bits; ++step) {
            root = modulus.square(root);
        }
        // root now has order equal to the longest length.
        for (std::size_t half = longest / 2; half >= 1; half /= 2) {
            for (std::size_t j = 1; j < half; ++j) {
                prime.roots[half + j] = modulus.multiply(prime.roots[half + j - 1], root);
            }
            root = modulus.square(root);
        }

        // Garner's method divides by each earlier prime.
        prime.inverses.reserve(t);
        for (std::size_t j = 0; j < t; ++j) {
            const std::uint64_t earlier = modulus.to_montgomery(prime_list[j] % p, conversion);
            prime.inverses.push_back(power_residue(modulus, earlier, p - 2));
        }

        // The residues enter the transform as value * 2^-64 each, and the
        // pointwise product adds another 2^-64, so a transform of length L
        // returns L * 2^-192 times the product. Multiplying by 2^256 / L,
        // which Montgomery multiplication turns into 2^192 / L, removes both.
        prime.scales.reserve(maximum_log_length_ + 1u);
        for (unsigned log_length = 0; log_length <= maximum_log_length_; ++log_length) {
            const std::uint64_t length = modulus.to_montgomery(std::uint64_t{1} << log_length, conversion);
            std::uint64_t scale = power_residue(modulus, length, p - 2); // 2^64 / L.
            for (int round = 0; round < 3; ++round) {
                scale = modulus.multiply(scale, conversion); // Times 2^64.
            }
            prime.scales.push_back(scale);
        }
        primes_.push_back(std::move(prime));
    }

    // (p_0 ... p_(t-1)) R^-1 mod n: from_montgomery divides by R.
    reconstruction_.reserve(count);
    Words product = {1};
    for (std::size_t t = 0; t < count; ++t) {
        Words reduced = divide(product, modulus_).remainder;
        reduced.resize(k, 0);
        Words constant = from_montgomery(montgomery_, reduced.data());
        constant.resize(k, 0);
        reconstruction_.push_back(std::move(constant));
        product = detail::multiply(product, Words{prime_list[t]});
    }
}

Polynomial PolynomialRing::multiply(const Polynomial& a, const Polynomial& b) const {
    if (a.empty() || b.empty()) {
        return {};
    }
    if (std::min(a.size(), b.size()) < ntt_product_threshold) {
        if (a.size() > maximum_length_ || b.size() > maximum_length_) {
            throw std::invalid_argument("A polynomial factor is longer than the ring allows. Pass shorter factors "
                                        "or prepare a ring for longer ones.");
        }
        return multiply_schoolbook(a, b);
    }
    return multiply_ntt(a, b);
}

Polynomial PolynomialRing::multiply_schoolbook(const Polynomial& a, const Polynomial& b) const {
    if (a.empty() || b.empty()) {
        return {};
    }
    const std::size_t k = size();
    check_coefficients(a, k);
    check_coefficients(b, k);
    // Each sum is below min(A, B) * n^2, which fits in 2k + 1 words.
    const std::size_t width = 2 * k + 1;
    const std::size_t result_length = a.size() + b.size() - 1;
    std::vector<Word> sums(word_count_for(result_length, width), 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        for (std::size_t j = 0; j < b.size(); ++j) {
            add_product(a[i].data(), b[j].data(), k, sums.data() + (i + j) * width);
        }
    }
    // A sum of products a R times b R is a b R^2 modulo n; its remainder
    // divided by R is the Montgomery form a b R.
    Polynomial result(result_length);
    Words sum(width);
    for (std::size_t index = 0; index < result_length; ++index) {
        std::copy(sums.begin() + static_cast<std::ptrdiff_t>(index * width),
                  sums.begin() + static_cast<std::ptrdiff_t>((index + 1) * width), sum.begin());
        Words reduced = divide(sum, modulus_).remainder;
        reduced.resize(k, 0);
        result[index] = from_montgomery(montgomery_, reduced.data());
        result[index].resize(k, 0);
    }
    return result;
}

Polynomial PolynomialRing::multiply_ntt(const Polynomial& a, const Polynomial& b) const {
    if (a.empty() || b.empty()) {
        return {};
    }
    if (a.size() > maximum_length_ || b.size() > maximum_length_) {
        throw std::invalid_argument("A polynomial factor is longer than the ring allows. Pass shorter factors or "
                                    "prepare a ring for longer ones.");
    }
    const std::size_t k = size();
    check_coefficients(a, k);
    check_coefficients(b, k);
    const bool squaring = &a == &b;
    const std::size_t result_length = a.size() + b.size() - 1;
    const unsigned log_length = ceiling_log2(result_length);
    const std::size_t length = std::size_t{1} << log_length;
    const std::size_t count =
        ntt_primes_needed(bit_length_of_words(modulus_.data(), k), std::min(a.size(), b.size()));

    // residues[t * result_length + i] is coefficient i of the exact product
    // modulo prime t, as a plain value.
    std::vector<std::uint64_t> residues(word_count_for(count, result_length));
    std::vector<std::uint64_t> first(length);
    std::vector<std::uint64_t> second(squaring ? 0 : length);
    for (std::size_t t = 0; t < count; ++t) {
        const TransformPrime& prime = primes_[t];
        const MontgomeryModulus& modulus = prime.modulus;
        std::fill(first.begin(), first.end(), 0);
        for (std::size_t i = 0; i < a.size(); ++i) {
            first[i] = scaled_residue(modulus, prime.conversion, a[i].data(), k);
        }
        forward_transform(modulus, prime.roots.data(), first.data(), length);
        if (squaring) {
            for (std::size_t i = 0; i < length; ++i) {
                first[i] = modulus.square(first[i]);
            }
        } else {
            std::fill(second.begin(), second.end(), 0);
            for (std::size_t i = 0; i < b.size(); ++i) {
                second[i] = scaled_residue(modulus, prime.conversion, b[i].data(), k);
            }
            forward_transform(modulus, prime.roots.data(), second.data(), length);
            for (std::size_t i = 0; i < length; ++i) {
                first[i] = modulus.multiply(first[i], second[i]);
            }
        }
        backward_transform(modulus, prime.roots.data(), first.data(), length);
        const std::uint64_t scale = prime.scales[log_length];
        std::uint64_t* row = residues.data() + t * result_length;
        for (std::size_t i = 0; i < result_length; ++i) {
            // Entry L - i holds coefficient i; see backward_transform.
            row[i] = modulus.multiply(first[(length - i) & (length - 1)], scale);
        }
    }

    // Garner's method: the digits v_t, with v_0 = x_0 and
    // v_t = (x_t - (v_0 + v_1 p_0 + ...)) / (p_0 ... p_(t-1)) mod p_t, give the
    // exact coefficient as the sum of v_t p_0 ... p_(t-1). The sum of
    // v_t (p_0 ... p_(t-1)) R^-1 mod n is below count * 2^62 * n < 2^71 n,
    // so it fits in k + 2 words, and one division leaves the Montgomery form.
    Polynomial result(result_length);
    std::vector<std::uint64_t> digits(count);
    Words sum(k + 2);
    for (std::size_t i = 0; i < result_length; ++i) {
        for (std::size_t t = 0; t < count; ++t) {
            const TransformPrime& prime = primes_[t];
            const std::uint64_t p = prime.modulus.modulus();
            std::uint64_t value = residues[t * result_length + i];
            for (std::size_t j = 0; j < t; ++j) {
                // Every listed prime is between 2^61 and 2^62, so a digit for
                // an earlier prime is below 2 p.
                const std::uint64_t digit = digits[j] >= p ? digits[j] - p : digits[j];
                value = prime.modulus.multiply(subtract_residues(value, digit, p), prime.inverses[j]);
            }
            digits[t] = value;
        }
        std::fill(sum.begin(), sum.end(), 0);
        for (std::size_t t = 0; t < count; ++t) {
            const Words& constant = reconstruction_[t];
            Word carry = 0;
            for (std::size_t word = 0; word < k; ++word) {
                sum[word] = multiply_add(constant[word], digits[t], sum[word], carry, carry);
            }
            const Word top = sum[k] + carry;
            sum[k + 1] += static_cast<Word>(top < carry);
            sum[k] = top;
        }
        result[i] = divide(sum, modulus_).remainder;
        result[i].resize(k, 0);
    }
    return result;
}

// ### Product Trees ###

ProductTree product_tree(const PolynomialRing& ring, const std::vector<Words>& roots) {
    if (roots.empty()) {
        throw std::invalid_argument("A product tree needs at least one root. Pass one or more roots.");
    }
    ProductTree tree;
    // Halving with the larger half on the right gives ceil(log2(m)) levels
    // below the root.
    tree.levels.resize(ceiling_log2(roots.size()) + 1u);
    build_tree_node(ring, roots, 0, roots.size(), 0, tree.levels);
    return tree;
}

Polynomial polynomial_from_roots(const PolynomialRing& ring, const std::vector<Words>& roots) {
    if (roots.empty()) {
        throw std::invalid_argument("A product of roots needs at least one root. Pass one or more roots.");
    }
    return product_of_roots(ring, roots, 0, roots.size());
}

// ### Reciprocals, Remainders, and Evaluation ###

Polynomial reciprocal(const PolynomialRing& ring, const Polynomial& monic) {
    require_monic(ring, monic);
    check_coefficients(monic, ring.size());
    const std::size_t degree = monic.size() - 1;
    const Polynomial reversed(monic.rbegin(), monic.rend()); // Constant term 1.

    // The precisions from d + 1 down to 2, each about half of the one before,
    // so that each Newton step at most doubles the precision.
    std::vector<std::size_t> precisions;
    for (std::size_t precision = degree + 1; precision > 1; precision = (precision + 1) / 2) {
        precisions.push_back(precision);
    }

    Polynomial inverse = {ring.arithmetic().one()}; // 1 / rev(F) modulo X^1.
    std::size_t current = 1;
    for (auto step = precisions.rbegin(); step != precisions.rend(); ++step) {
        const std::size_t target = *step;
        // rev(F) g = 1 + e X^current modulo X^target, and the step adds
        // -g e X^current, which makes the product 1 modulo X^target.
        const Polynomial truncated(reversed.begin(), reversed.begin() + static_cast<std::ptrdiff_t>(target));
        const Polynomial product = ring.multiply(truncated, inverse);
        const Polynomial error(product.begin() + static_cast<std::ptrdiff_t>(current),
                               product.begin() + static_cast<std::ptrdiff_t>(target));
        const Polynomial correction = ring.multiply(inverse, error);
        inverse.resize(target);
        for (std::size_t i = 0; i < target - current; ++i) {
            inverse[current + i] = negated(ring, correction[i]);
        }
        current = target;
    }
    return Polynomial(inverse.rbegin(), inverse.rend());
}

Polynomial remainder(const PolynomialRing& ring, const Polynomial& h, const Polynomial& monic,
                     const Polynomial& monic_reciprocal) {
    require_monic(ring, monic);
    const std::size_t degree = monic.size() - 1;
    if (monic_reciprocal.size() != degree + 1) {
        throw std::invalid_argument("The reciprocal does not match the divisor. Pass RECIP of the divisor.");
    }
    if (h.size() > 2 * degree + 1) {
        throw std::invalid_argument("The dividend has more than twice the degree of the divisor. Reduce it in "
                                    "smaller pieces.");
    }
    check_coefficients(h, ring.size());
    const Words zero(ring.size(), 0);
    Polynomial result(degree, zero);
    if (h.size() <= degree) {
        std::copy(h.begin(), h.end(), result.begin());
        return result;
    }
    // The temporaries are scoped so that each is freed once used, which
    // lowers the peak memory of the second stage.
    Polynomial quotient;
    {
        const Polynomial top(h.begin() + static_cast<std::ptrdiff_t>(degree), h.end());
        const Polynomial scaled = ring.multiply(top, monic_reciprocal);
        quotient.assign(scaled.begin() + static_cast<std::ptrdiff_t>(degree), scaled.end());
    }
    const Polynomial product = ring.multiply(monic, quotient);
    for (std::size_t i = 0; i < degree; ++i) {
        subtract_modulo(ring.arithmetic(), h[i].data(), product[i].data(), result[i].data());
    }
    return result;
}

std::pair<Polynomial, Polynomial> child_reciprocals(const PolynomialRing& ring, const Polynomial& parent_reciprocal,
                                                    const Polynomial& left, const Polynomial& right) {
    require_monic(ring, left);
    require_monic(ring, right);
    const std::size_t a = left.size() - 1;
    const std::size_t b = right.size() - 1;
    if (parent_reciprocal.size() != a + b + 1) {
        throw std::invalid_argument("The reciprocal does not match the two children. Pass RECIP of their "
                                    "product.");
    }
    const Polynomial top_for_left(parent_reciprocal.begin() + static_cast<std::ptrdiff_t>(b), parent_reciprocal.end());
    const Polynomial left_product = ring.multiply(top_for_left, right);
    const Polynomial top_for_right(parent_reciprocal.begin() + static_cast<std::ptrdiff_t>(a), parent_reciprocal.end());
    const Polynomial right_product = ring.multiply(top_for_right, left);
    return {Polynomial(left_product.begin() + static_cast<std::ptrdiff_t>(b), left_product.end()),
            Polynomial(right_product.begin() + static_cast<std::ptrdiff_t>(a), right_product.end())};
}

std::vector<Words> evaluate_at_roots(const PolynomialRing& ring, const Polynomial& h, const ProductTree& tree,
                                     const Polynomial& root_reciprocal) {
    if (tree.levels.empty() || tree.levels[0].size() != 1 || tree.levels[0][0].size() < 2) {
        throw std::invalid_argument("The product tree has no root. Build it with product_tree.");
    }
    const std::size_t root_count = tree.levels[0][0].size() - 1;
    if (h.size() > root_count) {
        throw std::invalid_argument("The polynomial to evaluate must have a lower degree than the tree's root. "
                                    "Reduce it modulo the root first.");
    }
    check_coefficients(h, ring.size());
    const Words zero(ring.size(), 0);
    std::vector<Words> values(root_count);

    // H has a lower degree than the root, so it is its own remainder there.
    std::vector<PendingNode> current;
    current.push_back(PendingNode{h, root_reciprocal, 0, root_count});
    current.back().remainder.resize(root_count, zero);
    for (std::size_t depth = 0; !current.empty(); ++depth) {
        std::vector<PendingNode> next;
        std::size_t child = 0;
        for (PendingNode& node : current) {
            if (node.count == 1) {
                values[node.first] = std::move(node.remainder[0]); // H mod (X - r) = H(r).
                continue;
            }
            if (depth + 1 >= tree.levels.size() || child + 1 >= tree.levels[depth + 1].size()) {
                throw std::invalid_argument("The product tree is missing nodes. Build it with product_tree.");
            }
            const Polynomial& left = tree.levels[depth + 1][child];
            const Polynomial& right = tree.levels[depth + 1][child + 1];
            child += 2;
            std::pair<Polynomial, Polynomial> reciprocals = child_reciprocals(ring, node.reciprocal, left, right);
            const std::size_t left_count = node.count / 2;
            Polynomial left_remainder = remainder(ring, node.remainder, left, reciprocals.first);
            Polynomial right_remainder = remainder(ring, node.remainder, right, reciprocals.second);
            next.push_back(PendingNode{std::move(left_remainder), std::move(reciprocals.first), node.first, left_count});
            next.push_back(PendingNode{std::move(right_remainder), std::move(reciprocals.second),
                                       node.first + left_count, node.count - left_count});
        }
        current = std::move(next);
    }
    return values;
}

} // namespace prime_capacitor::detail
