/*
This file is part of Prime Capacitor
big-modular.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-01
Summary: Number theory helpers for natural numbers of any size: perfect
         powers and exact k-th roots by the 2-adic method, square roots
         modulo a prime by the Tonelli-Shanks method, a prime as a sum of
         two squares by Cornacchia's method, and Miller's method, which
         splits n with a known multiple of lambda(n).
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

#include "big-modular.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {
namespace {

// ### Small Helpers ###

/// a without zero words at the top.
Words normalized_copy(const Words& a) {
    Words result = a;
    while (!result.empty() && result.back() == 0) {
        result.pop_back();
    }
    return result;
}

std::size_t bit_length_of(const Words& a) noexcept {
    return bit_length_of_words(a.data(), a.size());
}

/// The number of zero bits below the lowest set bit of a nonzero a.
std::size_t trailing_zero_bits(const Words& a) noexcept {
    std::size_t index = 0;
    while (a[index] == 0) {
        ++index;
    }
    std::size_t bits = 64 * index;
    for (Word word = a[index]; (word & 1u) == 0; word >>= 1) {
        ++bits;
    }
    return bits;
}

bool is_one(const Words& a) noexcept {
    return compare(a, Words{1}) == 0;
}

/// base^exponent, by repeated squaring.
Words power_of(const Words& base, std::size_t exponent) {
    Words result{1};
    Words power = base;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result = multiply(result, power);
        }
        exponent >>= 1;
        if (exponent != 0) {
            power = square(power);
        }
    }
    return result;
}

/// base^exponent modulo 2^64. A k-th power must match the number in its
/// lowest word, so this rules out most wrong roots without a full power.
Word lowest_word_of_power(Word base, unsigned exponent) noexcept {
    Word result = 1;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result *= base;
        }
        base *= base;
        exponent >>= 1;
    }
    return result;
}

/// z with z^k * n = 1 (mod 2^64), for odd n and odd k: Algorithm N2 of
/// Bernstein's paper in one word. Each step
/// z <- (z * (k + 1) - n * z^(k + 1)) / k doubles the number of correct low
/// bits, so six steps from z = 1, which is right modulo 2, reach 64 bits.
/// The division by k is a product with the inverse of k modulo 2^64.
Word negative_root_word(Word n, unsigned k) noexcept {
    const Word inverse_of_k = inverse_modulo_2_to_64(k);
    Word z = 1;
    for (int step = 0; step < 6; ++step) {
        const Word power = lowest_word_of_power(z, k) * z; // z^(k + 1); k + 1 may not fit in unsigned.
        z = (z * (Word{k} + 1) - n * power) * inverse_of_k;
    }
    return z;
}

/// floor(value / 2^start) mod 2^count: count bits of value from bit start.
Words bits_from(const Words& value, std::size_t start, std::size_t count) {
    const std::size_t first_word = start / 64;
    if (first_word >= value.size()) {
        return Words();
    }
    const std::size_t last_word = std::min(value.size(), first_word + (count + 63) / 64 + 1);
    const Words slice(value.begin() + static_cast<std::ptrdiff_t>(first_word),
                      value.begin() + static_cast<std::ptrdiff_t>(last_word));
    return truncate_to_bits(shift_right(slice, start % 64), count);
}

/// base^exponent modulo a modulus below 2^32, so every product fits in a word.
Word power_modulo_small(Word base, Word exponent, Word modulus) noexcept {
    Word result = 1 % modulus;
    base %= modulus;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result = result * base % modulus;
        }
        base = base * base % modulus;
        exponent >>= 1;
    }
    return result;
}

/// The primes up to limit, by the sieve of Eratosthenes.
std::vector<unsigned> primes_up_to(std::size_t limit) {
    std::vector<bool> composite(limit + 1, false);
    std::vector<unsigned> primes;
    for (std::size_t candidate = 2; candidate <= limit; ++candidate) {
        if (composite[candidate]) {
            continue;
        }
        primes.push_back(static_cast<unsigned>(candidate));
        for (std::size_t multiple = candidate * candidate; multiple <= limit; multiple += candidate) {
            composite[multiple] = true;
        }
    }
    return primes;
}

[[noreturn]] void report_composite_modulus() {
    throw std::invalid_argument("The modulus is not prime. Use a prime modulus.");
}

[[noreturn]] void report_internal_defect() {
    throw InternalError("Prime Capacitor computed a result that failed its own check. This is a defect in the "
                        "library. Please report it.");
}

/// True when the k words at a equal the k words of b.
bool same_words(const Word* a, const Words& b) noexcept {
    return compare_words(a, b.data(), b.size()) == 0;
}

// ### Numbers That Are Not Squares ###

/// The smallest z of 2 or more that is not a square modulo the odd prime p:
/// the first with z^((p - 1) / 2) = -1. Bach's theorem places one at or
/// below Bach's bound for p, since the squares are a proper subgroup.
///
/// Any other value of that power than 1 and -1 proves that p is not prime,
/// and so does finding no such z up to the bound. The bound also keeps the
/// search short for a composite p whose units all give 1.
Word smallest_non_square(const Words& p, const Words& half_of_p_minus_one, const Words& p_minus_one) {
    const std::uint64_t bound = bach_bound_for_bit_length(bit_length_of(p));
    for (Word z = 2; z <= bound; ++z) {
        const Words value = power_modulo(Words{z}, half_of_p_minus_one, p);
        if (compare(value, p_minus_one) == 0) {
            return z;
        }
        if (!is_one(value)) {
            report_composite_modulus();
        }
    }
    report_composite_modulus();
}

// ### Coprime Parts ###

/// value^exponent, as one part of a number.
struct Part {
    Words value;
    std::size_t exponent;
};

/// Rewrites a^exponent * b^exponent as a product of powers of parts that
/// have no factor in common. While two parts share a factor g, both are
/// divided by g and g becomes a part of its own, with the sum of their
/// exponents. The product of the parts drops each time, so this ends.
std::vector<Part> coprime_parts(Words a, Words b, std::size_t exponent) {
    std::vector<Part> parts;
    parts.push_back({std::move(a), exponent});
    parts.push_back({std::move(b), exponent});
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t i = 0; i < parts.size() && !changed; ++i) {
            for (std::size_t j = i + 1; j < parts.size() && !changed; ++j) {
                Words common = gcd(parts[i].value, parts[j].value);
                if (is_one(common)) {
                    continue;
                }
                parts[i].value = divide(parts[i].value, common).quotient;
                parts[j].value = divide(parts[j].value, common).quotient;
                parts.push_back({std::move(common), parts[i].exponent + parts[j].exponent});
                parts.erase(std::remove_if(parts.begin(), parts.end(),
                                           [](const Part& part) { return is_one(part.value); }),
                            parts.end());
                changed = true;
            }
        }
    }
    return parts;
}

// ### Miller's Method ###

/// A part of n above 2^64 that is not a perfect power and is not yet known
/// to be a prime power, with its Montgomery constants.
struct OpenPart {
    Words value;
    std::size_t exponent;
    std::uint64_t base_bound; // Bach's bound for value.
    BigMontgomery arithmetic;
};

/// Holds the parts of n while Miller's method splits them.
class MillerSplitter {
public:
    /// lambda_multiple = 2^twos * odd_part.
    MillerSplitter(Words odd_part, std::size_t twos) : odd_part_(std::move(odd_part)), twos_(twos) {}

    /// Records value^exponent as part of n: reduces a perfect power to its
    /// root, factors a root below 2^64 at once, and keeps a larger one open.
    void add(const Words& value, std::size_t exponent) {
        if (is_one(value)) {
            return;
        }
        PerfectPower power = perfect_power(value);
        const std::size_t total_exponent = exponent * power.exponent;
        if (power.root.size() == 1) {
            for (const PrimeFactor& factor : prime_capacitor::factor(power.root[0])) {
                finished_.push_back(power_of(Words{factor.prime}, std::size_t{factor.exponent} * total_exponent));
            }
            return;
        }
        const std::uint64_t base_bound = bach_bound_for_bit_length(bit_length_of(power.root));
        BigMontgomery arithmetic(power.root.data(), power.root.size());
        open_.push_back({std::move(power.root), total_exponent, base_bound, std::move(arithmetic)});
    }

    /// Tries the prime base on every open part, and on the parts that it
    /// splits off, until the base splits none of them.
    ///
    /// A base that fails to split a number also fails on each of its
    /// divisors, since the values that it gives modulo a divisor are the same
    /// values reduced further. So the parts split off a part need only this
    /// base and the later ones. They join the end of the list, which this
    /// loop reaches before it ends.
    void try_base(Word base) {
        std::size_t index = 0;
        while (index < open_.size()) {
            const std::optional<Words> factor = factor_from_base(open_[index], base);
            if (!factor) {
                ++index;
                continue;
            }
            OpenPart part = std::move(open_[index]);
            open_.erase(open_.begin() + static_cast<std::ptrdiff_t>(index));
            Words cofactor = divide(part.value, *factor).quotient;
            for (Part& piece : coprime_parts(*factor, std::move(cofactor), part.exponent)) {
                add(piece.value, piece.exponent);
            }
        }
    }

    /// Moves every open part whose bound is below base to the finished
    /// parts: every prime base up to its bound has failed to split it.
    void close_parts_below(std::uint64_t base) {
        std::size_t index = 0;
        while (index < open_.size()) {
            if (open_[index].base_bound >= base) {
                ++index;
                continue;
            }
            finished_.push_back(power_of(open_[index].value, open_[index].exponent));
            open_.erase(open_.begin() + static_cast<std::ptrdiff_t>(index));
        }
    }

    bool has_open_parts() const noexcept { return !open_.empty(); }

    std::vector<Words>& finished() noexcept { return finished_; }

private:
    /// A proper factor of the part found with this base, or no value when
    /// the base fails to split it. Every base is below 2^64 and every open
    /// part above, so a base that divides the part is a proper factor.
    std::optional<Words> factor_from_base(const OpenPart& part, Word base) const {
        Words quotient = part.value;
        if (divide_by_word(quotient, base) == 0) {
            return Words{base};
        }
        const BigMontgomery& arithmetic = part.arithmetic;
        Words value = to_montgomery(arithmetic, power_modulo(Words{base}, odd_part_, part.value));
        if (same_words(value.data(), arithmetic.one())) {
            return std::nullopt;
        }
        Words next(value.size());
        for (std::size_t step = 0; step < twos_; ++step) {
            if (same_words(value.data(), arithmetic.minus_one())) {
                // At least one squaring remains, which turns -1 into 1, so
                // a^m = 1 holds and the base fails to split the part.
                return std::nullopt;
            }
            arithmetic.square(value.data(), next.data());
            if (same_words(next.data(), arithmetic.one())) {
                // value is a square root of 1 other than 1 and -1.
                const Words root = from_montgomery(arithmetic, value.data());
                Words factor = gcd(subtract(root, Words{1}), part.value);
                if (is_one(factor) || compare(factor, part.value) == 0) {
                    report_internal_defect();
                }
                return factor;
            }
            value.swap(next);
        }
        throw std::invalid_argument("The second number is not a multiple of lambda(n), the Carmichael function of "
                                    "n, so Miller's method cannot use it. Check how it was computed.");
    }

    Words odd_part_;
    std::size_t twos_;
    std::vector<OpenPart> open_;
    std::vector<Words> finished_;
};

} // namespace

// ### Perfect Powers ###

bool may_be_kth_power(const Words& n, unsigned k) {
    if (k < 2) {
        return true;
    }
    unsigned log2_of_k = 0;
    while ((k >> (log2_of_k + 1)) != 0) {
        ++log2_of_k;
    }
    const unsigned check_count = (20 + log2_of_k - 1) / log2_of_k;
    const Word step = 2 * Word{k};
    // Above 2^30 bits the primes start at 2^30, so that every q stays below
    // 2^32 and every product modulo q fits in a word.
    const Word start = std::min<Word>(bit_length_of(n), Word{1} << 30);
    unsigned checks = 0;
    for (Word q = start - start % step + 1; checks < check_count && q <= 0xFFFFFFFFu; q += step) {
        if (q <= start || !prime_capacitor::is_prime(q)) {
            continue;
        }
        ++checks;
        const Word residue = remainder_of_words(n.data(), n.size(), static_cast<std::uint32_t>(q));
        if (residue != 0) {
            if (power_modulo_small(residue, (q - 1) / k, q) != 1) {
                return false;
            }
            continue;
        }
        // q is below 2^32, so q^2 fits in a word. Every k-th power that q
        // divides has q^k, and so q^2, as a factor.
        Words quotient = n;
        if (divide_by_word(quotient, q * q) != 0) {
            return false;
        }
    }
    return true;
}

Words two_adic_root(const Words& odd_n, unsigned k, std::size_t bits) {
    const Words n = normalized_copy(odd_n);
    if (n.empty() || (n[0] & 1u) == 0) {
        throw std::invalid_argument("The number is even or zero. Use an odd number.");
    }
    if ((k & 1u) == 0) {
        throw std::invalid_argument("The root index is even. Use an odd root index.");
    }
    if (bits == 0) {
        return Words();
    }
    if (k == 1) {
        return truncate_to_bits(n, bits);
    }
    if (bits <= 64) {
        const Word z = negative_root_word(n[0], k);
        return truncate_to_bits(Words{n[0] * lowest_word_of_power(z, k - 1)}, bits);
    }

    // ### Newton's Iteration ###
    // The precisions from bits down to at most 64, each about half the one
    // before, as in Algorithm N2, which finds the root at b bits from the
    // root at ceil(b / 2) bits.
    std::vector<std::size_t> precisions;
    for (std::size_t precision = bits; precision > 64; precision = (precision + 1) / 2) {
        precisions.push_back(precision);
    }
    Words z{negative_root_word(n[0], k)};
    const Words k_plus_one{Word{k} + 1};
    for (std::size_t index = precisions.size(); index-- > 0;) {
        const std::size_t target = precisions[index];
        // Steps 3 to 5 of Algorithm N2: z <- ((k + 1) z - n z^(k + 1)) / k.
        const Words power = power_modulo_power_of_two(z, k_plus_one, target);
        const Words scaled = multiply_modulo_power_of_two(z, k_plus_one, target);
        const Words difference =
            subtract_modulo_power_of_two(scaled, multiply_modulo_power_of_two(n, power, target), target);
        z = divide_exactly_modulo_power_of_two(difference, k, target);
    }
    // r = n * z^(k - 1) mod 2^bits.
    return multiply_modulo_power_of_two(n, power_modulo_power_of_two(z, Words{Word{k} - 1}, bits), bits);
}

namespace {

/// exact_root for a value with no zero words at the top and k of 1 or more.
/// Every root it returns has no zero words at the top either. perfect_power
/// calls this directly, because a copy of the value for each exponent took
/// about a fifth of its time at 128 bits and most of it at 2,097,151 bits.
std::optional<Words> exact_root_of_normalized(const Words& value, unsigned k) {
    if (k == 1 || value.empty() || is_one(value)) {
        return value;
    }
    // A k-th power of 2 or more has at least k + 1 bits.
    const std::size_t bits = bit_length_of(value);
    if (k >= bits) {
        return std::nullopt;
    }
    const std::size_t twos = trailing_zero_bits(value);
    if (twos % k != 0) {
        return std::nullopt;
    }
    const std::size_t odd_bits = bits - twos;

    // ### Candidate Root ###
    Words root;
    if (odd_bits == 1) {
        root = Words{1};
    } else if ((k & 1u) == 0) {
        if (!may_be_kth_power(value, k)) {
            return std::nullopt;
        }
        // The root of value itself, which already carries the factors of 2.
        root = integer_root(value, k);
        if (lowest_word_of_power(root[0], k) != value[0] || compare(power_of(root, k), value) != 0) {
            return std::nullopt;
        }
        return root;
    } else {
        const bool screen_first = k < two_adic_screen_exponent || bits < two_adic_screen_bits;
        if (screen_first && !may_be_kth_power(value, k)) {
            return std::nullopt;
        }
        // A true root of the odd part m has exactly root_bits bits, and it is
        // the only odd number below 2^root_bits whose k-th power matches m
        // in its low root_bits bits (Lemma 21.5).
        const std::size_t root_bits = (odd_bits - 1) / k + 1;
        const std::size_t check_bits = std::min(odd_bits, 2 * root_bits + 64);
        const Words odd_part_low = bits_from(value, twos, check_bits);
        root = two_adic_root(odd_part_low, k, root_bits);
        if (bit_length_of(root) != root_bits) {
            return std::nullopt;
        }
        // The first step of Algorithm C2, on more bits than the root fixed.
        if (check_bits > root_bits &&
            compare(power_modulo_power_of_two(root, Words{k}, check_bits), odd_part_low) != 0) {
            return std::nullopt;
        }
    }
    root = shift_left(root, twos / k);

    // ### Check the Root ###
    if (compare(power_of(root, k), value) != 0) {
        return std::nullopt;
    }
    return root;
}

} // namespace

std::optional<Words> exact_root(const Words& n, unsigned k) {
    if (k == 0) {
        throw std::domain_error("The root index is 0. Use a root index of 1 or more.");
    }
    return exact_root_of_normalized(normalized_copy(n), k);
}

PerfectPower perfect_power(const Words& n) {
    PerfectPower result{normalized_copy(n), 1};
    // A k-th power of 2 or more has at least k + 1 bits.
    const std::size_t bits = bit_length_of(result.root);
    if (bits < 3) {
        return result;
    }
    for (const unsigned k : primes_up_to(bits - 1)) {
        // Once a k-th root is found, it is not a perfect power for any
        // smaller prime, or the number would have been one too.
        while (bit_length_of(result.root) > k) {
            std::optional<Words> root = exact_root_of_normalized(result.root, k);
            if (!root) {
                break;
            }
            result.root = std::move(*root);
            result.exponent *= k;
        }
    }
    return result;
}

// ### Square Roots Modulo a Prime ###

std::optional<Words> square_root_modulo_prime(const Words& a, const Words& p) {
    const Words modulus = normalized_copy(p);
    if (bit_length_of(modulus) < 2) {
        throw std::invalid_argument("The modulus is below 2. Use a prime modulus.");
    }
    if (compare(modulus, Words{2}) == 0) {
        const bool odd = !a.empty() && (a[0] & 1u) != 0;
        return odd ? Words{1} : Words();
    }
    if ((modulus[0] & 1u) == 0) {
        report_composite_modulus();
    }
    const Words value = divide(a, modulus).remainder;
    if (value.empty()) {
        return Words();
    }

    // ### Euler's Criterion ###
    // value^((p - 1) / 2) is 1 when value is a square modulo p and -1 when not.
    const Words p_minus_one = subtract(modulus, Words{1});
    const Words half = shift_right(p_minus_one, 1);
    const Words euler = power_modulo(value, half, modulus);
    if (compare(euler, p_minus_one) == 0) {
        return std::nullopt;
    }
    if (!is_one(euler)) {
        report_composite_modulus();
    }

    // ### Root ###
    Words root;
    if ((modulus[0] & 3u) == 3) {
        // (value^((p + 1) / 4))^2 = value * value^((p - 1) / 2) = value.
        root = power_modulo(value, shift_right(add(modulus, Words{1}), 2), modulus);
    } else {
        // Tonelli-Shanks: with p - 1 = q * 2^s and q odd, keep
        // root^2 = value * t, where t has order 2^i for a falling i, and
        // c generates the subgroup of order 2^i. Each round lowers i by
        // multiplying t by a power of c.
        const std::size_t s = trailing_zero_bits(p_minus_one);
        const Words q = shift_right(p_minus_one, s);
        const Word z = smallest_non_square(modulus, half, p_minus_one);
        const BigMontgomery arithmetic(modulus.data(), modulus.size());
        const std::size_t k = modulus.size();
        Words c = to_montgomery(arithmetic, power_modulo(Words{z}, q, modulus));
        Words t = to_montgomery(arithmetic, power_modulo(value, q, modulus));
        Words r = to_montgomery(arithmetic, power_modulo(value, shift_right(add(q, Words{1}), 1), modulus));
        Words scratch(k);
        std::size_t order_bits = s;
        while (!same_words(t.data(), arithmetic.one())) {
            // The least i with t^(2^i) = 1. For a prime p it is below
            // order_bits; otherwise p is not prime.
            std::size_t i = 0;
            scratch = t;
            while (!same_words(scratch.data(), arithmetic.one())) {
                arithmetic.square(scratch.data(), scratch.data());
                ++i;
                if (i >= order_bits) {
                    report_composite_modulus();
                }
            }
            Words b = c;
            for (std::size_t step = 0; step + i + 1 < order_bits; ++step) {
                arithmetic.square(b.data(), b.data());
            }
            order_bits = i;
            arithmetic.square(b.data(), c.data());
            arithmetic.multiply(t.data(), c.data(), t.data());
            arithmetic.multiply(r.data(), b.data(), r.data());
        }
        root = from_montgomery(arithmetic, r.data());
    }

    Words other_root = subtract(modulus, root);
    if (compare(other_root, root) < 0) {
        root.swap(other_root);
    }
    if (compare(divide(square(root), modulus).remainder, value) != 0) {
        report_composite_modulus();
    }
    return root;
}

// ### Sums of Two Squares ###

std::pair<Words, Words> two_squares_of_prime(const Words& p) {
    const Words modulus = normalized_copy(p);
    if (compare(modulus, Words{2}) == 0) {
        return {Words{1}, Words{1}};
    }
    if (bit_length_of(modulus) < 2) {
        throw std::invalid_argument("The number is below 2, so it is not prime. Use 2 or a prime that leaves a "
                                    "remainder of 1 when divided by 4.");
    }
    if ((modulus[0] & 3u) != 1) {
        throw std::invalid_argument("The number is not 2 and does not leave a remainder of 1 when divided by 4, so "
                                    "it is not a prime that is a sum of two squares.");
    }
    const Words p_minus_one = subtract(modulus, Words{1});
    const Words half = shift_right(p_minus_one, 1);
    const Word z = smallest_non_square(modulus, half, p_minus_one);
    // z^((p - 1) / 4) squared is z^((p - 1) / 2) = -1.
    Words remainder = power_modulo(Words{z}, shift_right(p_minus_one, 2), modulus);

    // ### Euclid's Algorithm ###
    // The first remainder below the square root of p is x.
    const Words limit = integer_square_root(modulus);
    Words previous = modulus;
    while (compare(remainder, limit) > 0) {
        Words next = divide(previous, remainder).remainder;
        previous = std::move(remainder);
        remainder = std::move(next);
    }
    Words x = std::move(remainder);
    const Words rest = subtract(modulus, square(x));
    Words y = integer_square_root(rest);
    if (y.empty() || compare(square(y), rest) != 0) {
        report_composite_modulus();
    }
    if (compare(x, y) < 0) {
        x.swap(y);
    }
    return {std::move(x), std::move(y)};
}

// ### Miller's Method ###

std::vector<Words> split_with_lambda_multiple(const Words& n, const Words& m) {
    const Words number = normalized_copy(n);
    const Words lambda_multiple = normalized_copy(m);
    if (number.empty()) {
        throw std::invalid_argument("The number to split is zero. Use a number of 1 or more.");
    }
    if (lambda_multiple.empty()) {
        throw std::invalid_argument("The multiple of lambda(n) is zero. Use a multiple of 1 or more.");
    }

    const std::size_t twos_of_m = trailing_zero_bits(lambda_multiple);
    MillerSplitter splitter(shift_right(lambda_multiple, twos_of_m), twos_of_m);
    const std::size_t twos_of_n = trailing_zero_bits(number);
    if (twos_of_n > 0) {
        splitter.finished().push_back(shift_left(Words{1}, twos_of_n));
    }
    splitter.add(shift_right(number, twos_of_n), 1);

    // ### Try Prime Bases ###
    // Each base costs a power modulo every open part, which takes far longer
    // than testing the next odd number with the 64-bit is_prime.
    if (splitter.has_open_parts()) {
        splitter.try_base(2);
    }
    for (Word candidate = 3; splitter.has_open_parts(); candidate += 2) {
        splitter.close_parts_below(candidate);
        if (splitter.has_open_parts() && prime_capacitor::is_prime(candidate)) {
            splitter.try_base(candidate);
        }
    }

    // ### Check the Parts ###
    std::vector<Words>& parts = splitter.finished();
    std::sort(parts.begin(), parts.end(), [](const Words& a, const Words& b) { return compare(a, b) < 0; });
    Words product{1};
    for (const Words& part : parts) {
        product = multiply(product, part);
    }
    if (compare(product, number) != 0) {
        report_internal_defect();
    }
    return std::move(parts);
}

} // namespace prime_capacitor::detail
