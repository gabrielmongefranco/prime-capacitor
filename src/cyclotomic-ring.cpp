/*
This file is part of Prime Capacitor
cyclotomic-ring.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Arithmetic in the ring Z[zeta_{p^k}]/(n) for the Jacobi sum tests
         of APR-CL: products and squares with lazy reduction and with plain
         Montgomery products, the automorphisms sigma_x, powers, and the
         search for a root of unity.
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

#include "cyclotomic-ring.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {
namespace {

/// The number of exponent bits in each group of the power, the m of Remark
/// 3.6 of Cohen and A. K. Lenstra (1987).
constexpr unsigned window_bits = 5;

/// The number of odd powers that the power keeps: base^1, base^3, ...,
/// base^(2^window_bits - 1).
constexpr std::size_t odd_power_count = std::size_t{1} << (window_bits - 1);

/// The largest p^k that the ring accepts. The listed t values need at most 32.
constexpr std::uint64_t largest_order = 64;

/// The bit of the exponent at position bit, 0 or 1.
unsigned exponent_bit(const Words& exponent, std::size_t bit) noexcept {
    return static_cast<unsigned>((exponent[bit / 64] >> (bit % 64)) & 1u);
}

} // namespace

BigMontgomery make_ring_modulus(const Words& n) {
    Words padded = n;
    while (!padded.empty() && padded.back() == 0) {
        padded.pop_back();
    }
    if (padded.empty() || (padded[0] & 1u) == 0 || (padded.size() == 1 && padded[0] < 3)) {
        throw std::invalid_argument("The ring of the APR-CL test needs an odd modulus of 3 or more.");
    }
    padded.push_back(0);
    return BigMontgomery(padded.data(), padded.size());
}

CyclotomicRing::CyclotomicRing(std::uint64_t p, unsigned k, const BigMontgomery& modulus)
    : prime_(p), exponent_(k), order_(0), degree_(0), step_(0), words_(modulus.size()), modulus_(modulus),
      use_row_kernel_(row_kernel_available()) {
    if (p < 2 || k == 0 || !prime_capacitor::is_prime(p) || cyclotomic_order(p, k - 1) > largest_order / p) {
        throw std::invalid_argument("The ring of the APR-CL test needs a prime power p^k from 2 to 64.");
    }
    if (words_ < 2 || modulus.modulus()[words_ - 1] != 0) {
        throw std::invalid_argument("The ring of the APR-CL test needs the modulus from make_ring_modulus.");
    }
    order_ = static_cast<std::size_t>(cyclotomic_order(p, k));
    degree_ = cyclotomic_degree(p, k);
    step_ = static_cast<std::size_t>(cyclotomic_order(p, k - 1));

    // ### Constants ###
    const Words n(modulus.modulus(), modulus.modulus() + words_);
    // Products and squares by halves need an even phi of 4 or more; the
    // listed t give phi = 1, 2, 4, 6, 8, 10, 12, 16, 18 or 20.
    use_halves_ = degree_ >= 4 && degree_ % 2 == 0;
    const std::size_t half = use_halves_ ? degree_ / 2 : degree_;
    const Words n_squared = detail::square(n);
    offset_ = detail::multiply(n_squared, Words{static_cast<Word>(4 * degree_)});
    offset_.resize(2 * words_, 0);
    middle_offset_ = detail::multiply(n_squared, Words{static_cast<Word>(2 * half)});
    middle_offset_.resize(2 * words_, 0);
    radix_squared_ = to_montgomery(modulus, modulus.one());
    totals_.assign(order_ * 2 * words_, 0);
    parts_.assign(3 * (2 * half - 1) * 2 * words_, 0);
    sums_.assign(2 * half * words_, 0);
    scratch_.assign(2 * words_, 0);

    // ### Powers Of zeta ###
    // zeta^h for h below phi is the single coefficient 1 at h. For
    // h = phi + r with r below p^(k - 1), it is -1 at j * p^(k - 1) + r for
    // j from 0 to p - 2.
    roots_.assign(order_ * degree_, 0);
    for (std::size_t h = 0; h < order_; ++h) {
        std::int8_t* pattern = roots_.data() + h * degree_;
        if (h < degree_) {
            pattern[h] = 1;
        } else {
            for (std::size_t c = h - degree_; c < degree_; c += step_) {
                pattern[c] = -1;
            }
        }
    }
}

CyclotomicRing::Element CyclotomicRing::zero() const {
    return Element(degree_ * words_, 0);
}

CyclotomicRing::Element CyclotomicRing::one() const {
    Element result = zero();
    const Words& montgomery_one = modulus_.one();
    for (std::size_t i = 0; i < words_; ++i) {
        result[i] = montgomery_one[i];
    }
    return result;
}

CyclotomicRing::Element CyclotomicRing::from_integers(const SmallCyclotomic& coefficients) const {
    if (coefficients.size() != degree_) {
        throw std::invalid_argument("A ring element of the APR-CL test has the wrong number of coefficients.");
    }
    Element result = zero();
    Words plain(words_, 0);
    for (std::size_t c = 0; c < degree_; ++c) {
        const std::int64_t value = coefficients[c];
        plain[0] = value < 0 ? 0 - static_cast<Word>(value) : static_cast<Word>(value);
        Word* target = result.data() + c * words_;
        // plain * R^2 / R = plain * R mod n. plain is below 2^64 and R^2 mod n
        // is below n, so their product is below n * R, as the reduction needs.
        modulus_.multiply(plain.data(), radix_squared_.data(), target);
        if (value < 0) {
            const Words zero_value(words_, 0);
            subtract_modulo(modulus_, zero_value.data(), target, target);
        }
    }
    return result;
}

void CyclotomicRing::accumulate_product(Word* sum, const Word* a, const Word* b) const noexcept {
    const std::size_t significant = words_ - 1;
    const std::size_t sum_words = 2 * words_;
    for (std::size_t x = 0; x < significant; ++x) {
        if (a[x] == 0) {
            continue;
        }
        Word carry = 0;
#if defined(PRIME_CAPACITOR_ADX_KERNEL)
        if (use_row_kernel_) {
            carry = add_row_adx(sum + x, b, significant, a[x]);
        } else
#endif
        {
            for (std::size_t y = 0; y < significant; ++y) {
                sum[x + y] = multiply_add(a[x], b[y], sum[x + y], carry, carry);
            }
        }
        // The totals stay below 2^(64 * sum_words), so the carry stops in time.
        for (std::size_t index = x + significant; carry != 0 && index < sum_words; ++index) {
            const Word word = sum[index] + carry;
            carry = static_cast<Word>(word < carry);
            sum[index] = word;
        }
    }
}

void CyclotomicRing::accumulate_wide(Word* sum, const Word* value) const noexcept {
    const std::size_t value_words = 2 * (words_ - 1);
    Word carry = 0;
    for (std::size_t i = 0; i < value_words; ++i) {
        sum[i] = add_with_carry(sum[i], value[i], carry);
    }
    for (std::size_t i = value_words; carry != 0 && i < 2 * words_; ++i) {
        const Word word = sum[i] + carry;
        carry = static_cast<Word>(word < carry);
        sum[i] = word;
    }
}

void CyclotomicRing::reduce_totals(Word* result) const noexcept {
    const std::size_t sum_words = 2 * words_;
    Word* value = scratch_.data();
    for (std::size_t c = 0; c < degree_; ++c) {
        const Word* added = totals_.data() + c * sum_words;
        const Word* subtracted = totals_.data() + (degree_ + c % step_) * sum_words;
        Word carry = 0;
        for (std::size_t i = 0; i < sum_words; ++i) {
            value[i] = add_with_carry(added[i], offset_[i], carry);
        }
        // The subtracted total is at most phi * n^2 = C, so no borrow is left.
        subtract_words(value, subtracted, sum_words);
        modulus_.reduce_wide(value, result + c * words_);
    }
}

void CyclotomicRing::linear_product(const Word* a, const Word* b, std::size_t length, Word* totals) const noexcept {
    const std::size_t sum_words = 2 * words_;
    for (std::size_t i = 0; i < (2 * length - 1) * sum_words; ++i) {
        totals[i] = 0;
    }
    for (std::size_t i = 0; i < length; ++i) {
        for (std::size_t j = 0; j < length; ++j) {
            accumulate_product(totals + (i + j) * sum_words, a + i * words_, b + j * words_);
        }
    }
}

void CyclotomicRing::linear_square(const Word* a, std::size_t length, Word* totals) const noexcept {
    const std::size_t sum_words = 2 * words_;
    const std::size_t total_count = 2 * length - 1;
    for (std::size_t i = 0; i < total_count * sum_words; ++i) {
        totals[i] = 0;
    }
    // ### Products Of Two Different Coefficients, Doubled ###
    for (std::size_t i = 0; i < length; ++i) {
        for (std::size_t j = i + 1; j < length; ++j) {
            accumulate_product(totals + (i + j) * sum_words, a + i * words_, a + j * words_);
        }
    }
    for (std::size_t position = 0; position < total_count; ++position) {
        Word* total = totals + position * sum_words;
        Word top_bit = 0;
        for (std::size_t i = 0; i < sum_words; ++i) {
            const Word word = total[i];
            total[i] = (word << 1) | top_bit;
            top_bit = word >> 63;
        }
    }
    // ### Squares Of Each Coefficient ###
    Word* square_value = scratch_.data();
    for (std::size_t i = 0; i < length; ++i) {
        square_words(a + i * words_, words_ - 1, square_value, use_row_kernel_);
        accumulate_wide(totals + 2 * i * sum_words, square_value);
    }
}

void CyclotomicRing::combine_halves(const Word* low, const Word* high, const Word* middle) const noexcept {
    // The product is low + x^h * (middle - low - high) + x^(2h) * high, with
    // middle the product of the sums of the halves. Each total of low and
    // high is at most h * n^2, so adding 2h * n^2 keeps the middle term from
    // going below zero without changing it modulo n.
    const std::size_t sum_words = 2 * words_;
    const std::size_t half = degree_ / 2;
    for (Word& word : totals_) {
        word = 0;
    }
    Word* value = scratch_.data();
    for (std::size_t j = 0; j + 1 < 2 * half; ++j) {
        const Word* low_total = low + j * sum_words;
        const Word* high_total = high + j * sum_words;
        const Word* middle_total = middle + j * sum_words;
        Word carry = 0;
        for (std::size_t i = 0; i < sum_words; ++i) {
            value[i] = add_with_carry(middle_total[i], middle_offset_[i], carry);
        }
        subtract_words(value, low_total, sum_words);
        subtract_words(value, high_total, sum_words);
        const std::size_t low_position = j;
        std::size_t middle_position = j + half;
        middle_position = middle_position >= order_ ? middle_position - order_ : middle_position;
        std::size_t high_position = j + 2 * half;
        high_position = high_position >= order_ ? high_position - order_ : high_position;
        accumulate_total(totals_.data() + low_position * sum_words, low_total);
        accumulate_total(totals_.data() + middle_position * sum_words, value);
        accumulate_total(totals_.data() + high_position * sum_words, high_total);
    }
}

void CyclotomicRing::accumulate_total(Word* sum, const Word* value) const noexcept {
    Word carry = 0;
    for (std::size_t i = 0; i < 2 * words_; ++i) {
        sum[i] = add_with_carry(sum[i], value[i], carry);
    }
}

void CyclotomicRing::add_halves(const Word* a, Word* sum) const noexcept {
    const std::size_t half = degree_ / 2;
    for (std::size_t c = 0; c < half; ++c) {
        add_modulo(modulus_, a + c * words_, a + (c + half) * words_, sum + c * words_);
    }
}

void CyclotomicRing::multiply(const Element& a, const Element& b, Element& result) const {
    const std::size_t sum_words = 2 * words_;
    if (use_halves_) {
        // ### Three Products Of Halves (Karatsuba) ###
        const std::size_t half = degree_ / 2;
        const std::size_t part_words = (2 * half - 1) * sum_words;
        Word* low = parts_.data();
        Word* high = low + part_words;
        Word* middle = high + part_words;
        Word* a_sum = sums_.data();
        Word* b_sum = a_sum + half * words_;
        add_halves(a.data(), a_sum);
        add_halves(b.data(), b_sum);
        linear_product(a.data(), b.data(), half, low);
        linear_product(a.data() + half * words_, b.data() + half * words_, half, high);
        linear_product(a_sum, b_sum, half, middle);
        combine_halves(low, high, middle);
    } else {
        for (Word& word : totals_) {
            word = 0;
        }
        for (std::size_t i = 0; i < degree_; ++i) {
            for (std::size_t j = 0; j < degree_; ++j) {
                // i + j is below 2 * phi, which is at most 2 * p^k.
                std::size_t position = i + j;
                position = position >= order_ ? position - order_ : position;
                accumulate_product(totals_.data() + position * sum_words, a.data() + i * words_,
                                   b.data() + j * words_);
            }
        }
    }
    result.resize(degree_ * words_);
    reduce_totals(result.data());
}

void CyclotomicRing::square(const Element& a, Element& result) const {
    if (use_halves_) {
        // ### Three Squares Of Halves (Karatsuba) ###
        const std::size_t half = degree_ / 2;
        const std::size_t part_words = (2 * half - 1) * 2 * words_;
        Word* low = parts_.data();
        Word* high = low + part_words;
        Word* middle = high + part_words;
        Word* a_sum = sums_.data();
        add_halves(a.data(), a_sum);
        linear_square(a.data(), half, low);
        linear_square(a.data() + half * words_, half, high);
        linear_square(a_sum, half, middle);
        combine_halves(low, high, middle);
    } else {
        // phi is 1 or 2 here, so the linear square has no wrap-around.
        const std::size_t sum_words = 2 * words_;
        Word* linear = parts_.data();
        linear_square(a.data(), degree_, linear);
        for (Word& word : totals_) {
            word = 0;
        }
        for (std::size_t position = 0; position + 1 < 2 * degree_; ++position) {
            const std::size_t target = position >= order_ ? position - order_ : position;
            accumulate_total(totals_.data() + target * sum_words, linear + position * sum_words);
        }
    }
    result.resize(degree_ * words_);
    reduce_totals(result.data());
}

void CyclotomicRing::multiply_reference(const Element& a, const Element& b, Element& result) const {
    Element sum = zero();
    Words product(words_, 0);
    for (std::size_t i = 0; i < degree_; ++i) {
        for (std::size_t j = 0; j < degree_; ++j) {
            modulus_.multiply(a.data() + i * words_, b.data() + j * words_, product.data());
            const std::size_t position = (i + j) % order_;
            if (position < degree_) {
                Word* target = sum.data() + position * words_;
                add_modulo(modulus_, target, product.data(), target);
            } else {
                // zeta^(phi + r) = -(zeta^r + zeta^(r + p^(k - 1)) + ...).
                for (std::size_t c = position - degree_; c < degree_; c += step_) {
                    Word* target = sum.data() + c * words_;
                    subtract_modulo(modulus_, target, product.data(), target);
                }
            }
        }
    }
    result = std::move(sum);
}

CyclotomicRing::Element CyclotomicRing::inverse_automorphism(const Element& a, std::uint64_t x) const {
    // Coefficient i before the reduction is coefficient (x * i) mod p^k of a,
    // or 0 when that position is phi or above. Each nonzero coefficient lands
    // on one position, since x has no factor p.
    const std::uint64_t order = order_;
    const std::uint64_t shift = x % order;
    Element result = zero();
    for (std::size_t c = 0; c < degree_; ++c) {
        const std::size_t source = static_cast<std::size_t>(shift * c % order);
        if (source < degree_) {
            const Word* from = a.data() + source * words_;
            for (std::size_t w = 0; w < words_; ++w) {
                result[c * words_ + w] = from[w];
            }
        }
    }
    for (std::size_t i = degree_; i < order_; ++i) {
        const std::size_t source = static_cast<std::size_t>(shift * i % order);
        if (source >= degree_) {
            continue;
        }
        const Word* from = a.data() + source * words_;
        for (std::size_t c = i - degree_; c < degree_; c += step_) {
            Word* target = result.data() + c * words_;
            subtract_modulo(modulus_, target, from, target);
        }
    }
    return result;
}

CyclotomicRing::Element CyclotomicRing::power(const Element& base, const Words& exponent, bool reference) const {
    const std::size_t bits = bit_length_of_words(exponent.data(), exponent.size());
    if (bits == 0) {
        return one();
    }
    const auto product = [this, reference](const Element& a, const Element& b, Element& result) {
        if (reference) {
            multiply_reference(a, b, result);
        } else {
            multiply(a, b, result);
        }
    };
    const auto square_in_place = [this, reference](Element& value) {
        if (reference) {
            multiply_reference(value, value, value);
        } else {
            square(value, value);
        }
    };

    // ### Odd Powers Of The Base ###
    std::vector<Element> odd_powers(odd_power_count);
    odd_powers[0] = base;
    Element base_squared;
    product(base, base, base_squared);
    for (std::size_t index = 1; index < odd_power_count; ++index) {
        product(odd_powers[index - 1], base_squared, odd_powers[index]);
    }

    // ### Groups Of Exponent Bits, From The Top ###
    // The exponent is split into groups of window_bits bits from the bottom,
    // so the top group may be shorter. A group u = v * 2^l with v odd costs
    // the squares before it, one product by base^v, and l squares after it.
    const std::size_t group_count = (bits + window_bits - 1) / window_bits;
    Element result;
    bool started = false;
    for (std::size_t group = group_count; group-- > 0;) {
        unsigned digit = 0;
        for (unsigned bit = window_bits; bit-- > 0;) {
            const std::size_t position = group * window_bits + bit;
            digit = (digit << 1) | (position < bits ? exponent_bit(exponent, position) : 0u);
        }
        if (digit == 0) {
            for (unsigned count = 0; count < window_bits; ++count) {
                square_in_place(result);
            }
            continue;
        }
        unsigned trailing_zeros = 0;
        while (((digit >> trailing_zeros) & 1u) == 0) {
            ++trailing_zeros;
        }
        const Element& odd_power = odd_powers[(digit >> trailing_zeros) / 2];
        if (!started) {
            result = odd_power;
            started = true;
        } else {
            for (unsigned count = 0; count < window_bits - trailing_zeros; ++count) {
                square_in_place(result);
            }
            product(result, odd_power, result);
        }
        for (unsigned count = 0; count < trailing_zeros; ++count) {
            square_in_place(result);
        }
    }
    return result;
}

std::optional<std::uint64_t> CyclotomicRing::root_of_unity_exponent(const Element& a) const {
    const Word* one_words = modulus_.one().data();
    const Word* minus_one_words = modulus_.minus_one().data();
    for (std::size_t h = 0; h < order_; ++h) {
        const std::int8_t* pattern = roots_.data() + h * degree_;
        bool matches = true;
        for (std::size_t c = 0; c < degree_ && matches; ++c) {
            const Word* coefficient = a.data() + c * words_;
            if (pattern[c] == 1) {
                matches = compare_words(coefficient, one_words, words_) == 0;
            } else if (pattern[c] == -1) {
                matches = compare_words(coefficient, minus_one_words, words_) == 0;
            } else {
                for (std::size_t w = 0; w < words_ && matches; ++w) {
                    matches = coefficient[w] == 0;
                }
            }
        }
        if (matches) {
            return h;
        }
    }
    return std::nullopt;
}

} // namespace prime_capacitor::detail
