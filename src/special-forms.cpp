/*
This file is part of Prime Capacitor
special-forms.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-21
Summary: Exact tests for large numbers of two special forms: the
         Lucas-Lehmer test for Mersenne numbers 2^p - 1, and Proth's theorem
         for Proth numbers k * 2^m + 1, which includes Pepin's test of Fermat
         numbers. Each costs about as much as one base of the bounded-base
         test.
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

#include "special-forms.hpp"

#include <algorithm>
#include <cstdint>

#include "prime-capacitor/prime-capacitor.hpp"
#include "big-number-arithmetic.hpp"
#include "primality-tests.hpp"

namespace prime_capacitor::detail {
namespace {

using Words = std::vector<Word>;

constexpr Word all_ones = ~Word{0};

/// True when bit index of the value of count words is set. A bit above the
/// top word is not set.
bool bit_is_set(const Word* words, std::size_t count, std::size_t index) noexcept {
    const std::size_t word_index = index / 64;
    return word_index < count && ((words[word_index] >> (index % 64)) & 1u) != 0;
}

/// True when every word of the value is zero.
bool is_zero(const Word* words, std::size_t count) noexcept {
    return std::all_of(words, words + count, [](Word word) { return word == 0; });
}

} // namespace

// ### Arithmetic Modulo A Mersenne Number ###

MersenneModulus::MersenneModulus(std::size_t exponent)
    : exponent_(exponent),
      count_((exponent + 63) / 64),
      top_mask_(exponent % 64 == 0 ? all_ones : (Word{1} << (exponent % 64)) - 1) {}

// 2^p is 1 modulo M, so the bits of product at p and above, shifted down by
// p, add to the low p bits without changing the value modulo M. The sum is
// below 2^(p + 1), and adding its bit p back in once more leaves a value of
// at most M. This needs no division.
void MersenneModulus::reduce(const Word* product, Word* value) const noexcept {
    const std::size_t shift_words = exponent_ / 64;
    const unsigned shift_bits = static_cast<unsigned>(exponent_ % 64);
    Word carry = 0;
    for (std::size_t i = 0; i < count_; ++i) {
        const Word low = i + 1 == count_ ? product[i] & top_mask_ : product[i];
        const Word high = shift_bits == 0 ? product[shift_words + i]
                                          : (product[shift_words + i] >> shift_bits) |
                                                (product[shift_words + i + 1] << (64 - shift_bits));
        value[i] = add_with_carry(low, high, carry);
    }
    // Bit p of the sum is the carry out of the top word when p is a whole
    // number of words, and a bit inside the top word otherwise.
    Word overflow = carry;
    if (shift_bits != 0) {
        overflow = value[count_ - 1] >> shift_bits;
        value[count_ - 1] &= top_mask_;
    }
    for (std::size_t i = 0; i < count_ && overflow != 0; ++i) {
        value[i] += overflow;
        overflow = static_cast<Word>(value[i] == 0);
    }
    // M itself stands for 0.
    if (is_modulus(value)) {
        std::fill(value, value + count_, Word{0});
    }
}

void MersenneModulus::subtract_two(Word* value) const noexcept {
    const bool below_two = value[0] < 2 && is_zero(value + 1, count_ - 1);
    if (!below_two) {
        Word borrow = 2;
        for (std::size_t i = 0; i < count_ && borrow != 0; ++i) {
            const Word before = value[i];
            value[i] = before - borrow;
            borrow = static_cast<Word>(before < borrow);
        }
        return;
    }
    // 0 - 2 and 1 - 2 are M - 2 and M - 1. The lowest word of M has every
    // bit set, because p is at least 65, so this never borrows.
    const Word low = value[0];
    std::fill(value, value + count_, all_ones);
    value[count_ - 1] = top_mask_;
    value[0] -= 2 - low;
}

bool MersenneModulus::is_modulus(const Word* value) const noexcept {
    for (std::size_t i = 0; i + 1 < count_; ++i) {
        if (value[i] != all_ones) {
            return false;
        }
    }
    return value[count_ - 1] == top_mask_;
}

namespace {

// ### Lucas-Lehmer Test ###

/// True when every bit of the value of count words is set, so that it is
/// 2^p - 1 with p = bit_length. The top word must be nonzero.
bool every_bit_is_set(const Word* words, std::size_t count) noexcept {
    for (std::size_t i = 0; i + 1 < count; ++i) {
        if (words[i] != all_ones) {
            return false;
        }
    }
    const Word top = words[count - 1];
    return (top & (top + 1)) == 0; // True for 2^r - 1, including all 64 bits.
}

/// The Lucas-Lehmer test of M = 2^p - 1 for an odd prime p: with s = 4, then
/// s = s^2 - 2 mod M repeated p - 2 times, M is prime exactly when the last s
/// is 0. This is a theorem of Lucas (1878) and Lehmer (1930) with no unproven
/// assumption.
bool passes_lucas_lehmer_test(std::size_t exponent) {
    const MersenneModulus modulus(exponent);
    const std::size_t count = modulus.size();
    const bool use_row_kernel = row_kernel_available();
    // Above the threshold for the loop in use, the Karatsuba square is
    // faster, and the recurrence squares the same size every round, so one
    // buffer of working memory serves the whole run.
    const std::size_t karatsuba_from =
        use_row_kernel ? repeated_square_karatsuba_threshold_rows : repeated_square_karatsuba_threshold_portable;
    const bool use_karatsuba = count >= karatsuba_from;
    Words value(count, 0);
    Words product(2 * count, 0);
    Words scratch(use_karatsuba ? square_scratch_words(count, karatsuba_square_threshold_words) : 0);
    value[0] = 4;
    for (std::size_t round = 2; round < exponent; ++round) {
        if (use_karatsuba) {
            square_into(value.data(), count, product.data(), scratch.data(), karatsuba_square_threshold_words,
                        use_row_kernel);
        } else {
            square_words(value.data(), count, product.data(), use_row_kernel);
        }
        modulus.reduce(product.data(), value.data());
        modulus.subtract_two(value.data());
    }
    return is_zero(value.data(), count);
}

// ### Proth Numbers ###


/// The Jacobi symbol (a / n) for an odd n of at least 1: 1, -1, or 0 when a
/// and n share a factor. Uses the reciprocity law, so it needs no factoring.
int jacobi_symbol(std::uint64_t a, std::uint64_t n) noexcept {
    a %= n;
    int result = 1;
    while (a != 0) {
        while ((a & 1u) == 0) {
            a >>= 1;
            const std::uint64_t n_mod_8 = n & 7u;
            if (n_mod_8 == 3 || n_mod_8 == 5) {
                result = -result;
            }
        }
        std::swap(a, n);
        if ((a & 3u) == 3 && (n & 3u) == 3) {
            result = -result;
        }
        a %= n;
    }
    return n == 1 ? result : 0;
}

/// True when the value of count words is the square of a whole number.
///
/// This finds the integer square root one bit at a time, from the top, and
/// keeps the remainder n - root^2. The value is a square exactly when the
/// final remainder is 0. It costs about bit_length * count word operations,
/// a small part of the exponentiation that follows it.
bool is_perfect_square(const Word* words, std::size_t count) {
    const std::size_t bits = bit_length_of_words(words, count);
    if (bits == 0) {
        return true;
    }
    Words remainder(words, words + count);
    Words root(count, 0);
    const auto set_bit = [&root](std::size_t index, bool on) noexcept {
        const Word mask = Word{1} << (index % 64);
        root[index / 64] = on ? (root[index / 64] | mask) : (root[index / 64] & ~mask);
    };
    // root holds the square root found so far, shifted left by position.
    // Its lowest set bit is always above position + 1, so setting the bit at
    // position adds 2^position without a carry.
    for (std::size_t position = (bits - 1) & ~std::size_t{1};; position -= 2) {
        set_bit(position, true);
        const bool fits = compare_words(remainder.data(), root.data(), count) >= 0;
        if (fits) {
            subtract_words(remainder.data(), root.data(), count);
        }
        set_bit(position, false);
        for (std::size_t i = 0; i < count; ++i) {
            const Word next = i + 1 < count ? root[i + 1] : 0;
            root[i] = (root[i] >> 1) | (next << 63);
        }
        if (fits) {
            set_bit(position, true);
        }
        if (position == 0) {
            break;
        }
    }
    return is_zero(remainder.data(), count);
}

/// value = value + addend mod n, for two values below n of n.size() words.
void add_modulo(Word* value, const Word* addend, const BigMontgomery& modulus) noexcept {
    const std::size_t k = modulus.size();
    Word carry = 0;
    for (std::size_t i = 0; i < k; ++i) {
        value[i] = add_with_carry(value[i], addend[i], carry);
    }
    if (carry != 0 || compare_words(value, modulus.modulus(), k) >= 0) {
        subtract_words(value, modulus.modulus(), k);
    }
}

/// True when base^((n - 1) / 2) is -1 modulo n = k * 2^m + 1, where n has
/// count words, n_minus_one holds n - 1, and k has k_bits bits.
///
/// (n - 1) / 2 is k * 2^(m - 1), so the power is base^k followed by m - 1
/// squarings, all in Montgomery form.
/// value shifted right by this many bits.
Words shifted_right(const Words& value, std::size_t bits) {
    const std::size_t word_shift = bits / 64;
    const unsigned bit_shift = static_cast<unsigned>(bits % 64);
    if (word_shift >= value.size()) {
        return Words(1, 0);
    }
    Words result(value.size() - word_shift, 0);
    for (std::size_t i = 0; i < result.size(); ++i) {
        Word low = value[i + word_shift] >> bit_shift;
        if (bit_shift != 0 && i + word_shift + 1 < value.size()) {
            low |= value[i + word_shift + 1] << (64 - bit_shift);
        }
        result[i] = low;
    }
    return result;
}

/// The lowest bits of value, as a number of its own.
Words lowest_bits(const Words& value, std::size_t bits) {
    const std::size_t wanted = bits / 64 + 1;
    Words result(std::min(wanted, value.size()), 0);
    std::copy(value.begin(), value.begin() + static_cast<std::ptrdiff_t>(result.size()), result.begin());
    if (result.size() == wanted) {
        const unsigned keep = static_cast<unsigned>(bits % 64);
        result.back() &= keep == 0 ? Word{0} : ((Word{1} << keep) - 1);
    }
    return result;
}

/// value multiplied by 2^bits, for bits from 1 to 63.
Words shifted_left_small(const Words& value, unsigned bits) {
    Words result(value.size() + 1, 0);
    Word carry = 0;
    for (std::size_t i = 0; i < value.size(); ++i) {
        result[i] = (value[i] << bits) | carry;
        carry = value[i] >> (64 - bits);
    }
    result[value.size()] = carry;
    return result;
}

/// True when n = k * 2^m + 1 has a factorization into two factors that are
/// each 1 modulo 2^m, given that every prime factor of n is 1 modulo 2^m and
/// that k < 2^(2m).
///
/// Write k = S + T * 2^m, so that S is k modulo 2^m. A composite n is then
/// (1 + u * 2^m)(1 + v * 2^m), which multiplies out to
/// 1 + (u + v) * 2^m + u * v * 2^(2m), so u + v = S and u * v = T. Such u and
/// v are the two roots of x^2 - S x + T, so they are whole numbers exactly
/// when S^2 - 4T is a perfect square. k is odd and T * 2^m is even, so S is
/// odd, S^2 - 4T is odd, and its square root is odd too, which makes both
/// roots whole whenever that discriminant is a square. A T of 0 leaves no
/// pair, which is the case Proth's theorem covers.
///
/// The bound k < 2^(2m) is what makes S and T the halves of k: the two
/// factors give u * v * 2^m <= k < 2^(2m), so u * v < 2^m, and
/// u + v <= u * v + 1 <= 2^m, where equality would force k = 2^(2m). So
/// S = k mod 2^m and T = k div 2^m are the only candidates.
///
/// The method is from Brillhart, Lehmer and Selfridge, "New primality
/// criteria and factorizations of 2^m +/- 1" (Mathematics of Computation 29,
/// 1975).
bool divisor_pair_exists(const Words& k, std::size_t m) {
    const Words t = shifted_right(k, m);
    if (is_zero(t.data(), t.size())) {
        return false;
    }
    const Words s = lowest_bits(k, m);
    Words discriminant(2 * s.size(), 0);
    square_words(s.data(), s.size(), discriminant.data(), row_kernel_available());
    Words four_t = shifted_left_small(t, 2);
    const std::size_t width = std::max(discriminant.size(), four_t.size()) + 1;
    discriminant.resize(width, 0);
    four_t.resize(width, 0);
    if (compare_words(discriminant.data(), four_t.data(), width) < 0) {
        return false;
    }
    subtract_words(discriminant.data(), four_t.data(), width);
    return is_perfect_square(discriminant.data(), width);
}

/// The Proth power with the schoolbook Montgomery arithmetic, which squares
/// in place.
bool power_is_minus_one_schoolbook(const Word* words, std::size_t count, const Words& n_minus_one, std::size_t m,
                                   std::size_t k_bits, std::uint32_t base) {
    const BigMontgomery modulus(words, count);

    // The Montgomery form of base is base * R mod n, built from the
    // Montgomery form of 1 by doubling and adding, one bit of base at a time.
    Words base_form(count, 0);
    for (unsigned bit = 32; bit-- > 0;) {
        modulus.double_value(base_form.data());
        if (((base >> bit) & 1u) != 0) {
            add_modulo(base_form.data(), modulus.one().data(), modulus);
        }
    }

    // Bit j of k is bit m + j of n - 1. The top bit of k is already in value.
    Words value = base_form;
    for (std::size_t bit = k_bits - 1; bit-- > 0;) {
        modulus.square(value.data(), value.data());
        if (bit_is_set(n_minus_one.data(), n_minus_one.size(), m + bit)) {
            modulus.multiply(value.data(), base_form.data(), value.data());
        }
    }
    for (std::size_t round = 1; round < m; ++round) {
        modulus.square(value.data(), value.data());
    }
    return compare_words(value.data(), modulus.minus_one().data(), count) == 0;
}

/// The same power with the large-modulus arithmetic, which reduces a whole
/// product at once and returns a new value each time. The result leaves
/// Montgomery form at the end, so the answer is compared with n - 1 itself.
bool power_is_minus_one_large(const Word* words, std::size_t count, const Words& n_minus_one, std::size_t m,
                              std::size_t k_bits, std::uint32_t base) {
    const LargeMontgomery modulus(Words(words, words + count));
    const Words base_form = modulus.to_montgomery(Words{static_cast<Word>(base)});

    Words value = base_form;
    for (std::size_t bit = k_bits - 1; bit-- > 0;) {
        value = modulus.square(value);
        if (bit_is_set(n_minus_one.data(), n_minus_one.size(), m + bit)) {
            value = modulus.multiply(value, base_form);
        }
    }
    for (std::size_t round = 1; round < m; ++round) {
        value = modulus.square(value);
    }
    Words plain = modulus.from_montgomery(value);
    plain.resize(count, 0);
    return compare_words(plain.data(), n_minus_one.data(), count) == 0;
}

} // namespace

// ### Mersenne Numbers ###

std::optional<bool> decide_mersenne_number(const Word* words, std::size_t count) {
    if (count < 2 || !every_bit_is_set(words, count)) {
        return std::nullopt;
    }
    const std::size_t exponent = bit_length_of_words(words, count);
    // If p = a * b with 1 < a < p, then 2^a - 1 divides 2^p - 1 and lies
    // strictly between 1 and 2^p - 1, so 2^p - 1 is composite.
    if (!prime_capacitor::is_prime(static_cast<std::uint64_t>(exponent), Mode::standard)) {
        return false;
    }
    return passes_lucas_lehmer_test(exponent);
}

// ### Proth Numbers ###

bool power_is_minus_one(const Word* words, std::size_t count, const Words& n_minus_one, std::size_t m,
                        std::size_t k_bits, std::uint32_t base, bool use_large_modulus) {
    return use_large_modulus
               ? power_is_minus_one_large(words, count, n_minus_one, m, k_bits, base)
               : power_is_minus_one_schoolbook(words, count, n_minus_one, m, k_bits, base);
}

std::optional<bool> decide_proth_number(const Word* words, std::size_t count) {
    // ### Check The Form ###
    if (count < 2 || (words[0] & 1u) == 0) {
        return std::nullopt;
    }
    // n is odd, so n - 1 differs from n only in its lowest bit, and the number
    // of twos in n - 1 can be counted without copying the number first.
    std::size_t zero_words = 0;
    Word lowest = words[0] - 1;
    while (lowest == 0) {
        lowest = words[++zero_words];
    }
    const std::size_t m = zero_words * 64 + count_trailing_zeros(lowest);
    // n is odd and above 2, so it is not a power of two, and n - 1 has the
    // same bit length as n. k = (n - 1) / 2^m is odd, so k < 2^(2m) exactly
    // when k has at most 2m bits.
    const std::size_t bits = bit_length_of_words(words, count);
    const std::size_t k_bits = bits - m;
    if (k_bits > 2 * m) {
        return std::nullopt;
    }

    // ### Reject Squares ###
    // A square has no base with Jacobi symbol -1, so the search below would
    // reach its limit without an answer. n is at least 2^64, so its square
    // root is above 1, and this check proves a square n composite at once.
    if (is_perfect_square(words, count)) {
        return false;
    }

    // ### Find A Base With Jacobi Symbol -1 ###
    // n has at least 65 bits and k has at most 2m of them, so 3m >= 65, which
    // gives m >= 22 and n = 1 mod 4. The reciprocity law then gives (a / n) = (n / a) =
    // (n mod a / a) for every odd a, which needs only a small remainder.
    // n = 1 mod 8 as well, so (2 / n) = 1 and the search skips 2. It stops
    // at the base limit of the bounded-base test, and below 2^32 for the
    // remainder routine. For a non-square n, the units with symbol 1 form a
    // proper subgroup, so by the theorem given in primality-tests.hpp and the
    // 2026 proof of the generalized Riemann hypothesis, some prime up to the
    // base limit has symbol -1 or divides n. The base limit reaches 2^32 only
    // from 94,549 bits up, so only there can the search end without an
    // answer. The answer never depends on the search: reaching the limit
    // only means that the caller uses the bounded-base test instead.
    const std::uint64_t search_limit =
        std::min<std::uint64_t>(bounded_base_limit_for_bit_length(bits), UINT32_MAX);
    for (std::uint64_t base = 3; base <= search_limit; base += 2) {
        if (!prime_capacitor::is_prime(base, Mode::standard)) {
            continue;
        }
        const std::uint32_t small_base = static_cast<std::uint32_t>(base);
        const int symbol = jacobi_symbol(remainder_of_words(words, count, small_base), base);
        if (symbol == 0) {
            // The prime base divides n, and 1 < base < n, so n is composite.
            return false;
        }
        if (symbol == -1) {
            // ### Decide With One Exponentiation ###
            // Euler's criterion: if n is prime then
            // base^((n - 1) / 2) = (base / n) = -1 mod n, so any other value
            // proves n composite, whatever the size of k.
            Words n_minus_one(words, words + count);
            n_minus_one[0] -= 1;
            if (!power_is_minus_one(words, count, n_minus_one, m, k_bits, small_base,
                                    count >= proth_large_modulus_threshold_words)) {
                return false;
            }
            // Proth's theorem (1878): with k < 2^m that one power proves n
            // prime.
            if (k_bits <= m) {
                return true;
            }
            // Above that, the same power still shows that every prime factor
            // of n is 1 modulo 2^m, because the order of base modulo any such
            // factor has exactly m twos in it. With k < 2^(2m) the only
            // factorization left to rule out is a pair, which
            // divisor_pair_exists decides exactly. Both steps are proven
            // theorems with no unproven assumption.
            return !divisor_pair_exists(shifted_right(n_minus_one, m), m);
        }
    }
    return std::nullopt;
}

std::optional<bool> decide_special_form(const std::vector<Word>& n) {
    if (const std::optional<bool> mersenne = decide_mersenne_number(n.data(), n.size())) {
        return mersenne;
    }
    return decide_proth_number(n.data(), n.size());
}

} // namespace prime_capacitor::detail
