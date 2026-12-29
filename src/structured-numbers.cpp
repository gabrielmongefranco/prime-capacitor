/*
This file is part of Prime Capacitor
structured-numbers.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-29
Summary: Recognizes central binomial coefficients, Catalan numbers, and
         ternary Fuss-Catalan numbers from their value, factors any number
         with the bound that is enough for every member of those families,
         and splits numbers of the form 4y^4 + 1, and the two Aurifeuillean
         families, into their two parts.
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

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/structured-numbers.hpp"

#include "big-number-arithmetic.hpp"
#include "big-primality.hpp"
#include "bit-operations.hpp"
#include "modular-arithmetic.hpp"
#include "prime-exponents.hpp"
#include "prime-table.hpp"

namespace prime_capacitor {
namespace {

using detail::Words;

// ### Family Limits ###

// The largest index of each family whose value has at most
// big_integer_capacity_bits (2^21) bits. They were computed with Python 3.13:
// the border was found with math.lgamma, and then the exact bit lengths of
// the values at the border indices were taken from math.comb. For the
// central binomial coefficients, index 1,048,581 gives 2,097,152 bits and
// 1,048,582 gives 2,097,154; for the Catalan numbers, 1,048,591 gives
// 2,097,152 and 1,048,592 gives 2,097,154; for the ternary Fuss-Catalan
// numbers, 761,259 gives 2,097,152 and 761,260 gives 2,097,155. The tests
// build the value at each of these indices and check that the next index is
// refused.
inline constexpr std::uint64_t maximum_central_binomial_index = 1048581;
inline constexpr std::uint64_t maximum_catalan_index = 1048591;
inline constexpr std::uint64_t maximum_ternary_fuss_catalan_index = 761259;

static_assert(big_integer_capacity_bits == std::size_t{1} << 21,
              "the largest indices above hold for a capacity of 2^21 bits only");

// The largest prime range is 3 * 761,259 = 2,283,777 for the ternary family,
// far below the limit of the sieve.
static_assert(3 * maximum_ternary_fuss_catalan_index < detail::odd_prime_generator_limit,
              "the primes of every family must be within the range of the sieve");
static_assert(2 * maximum_catalan_index < detail::odd_prime_generator_limit,
              "the primes of every family must be within the range of the sieve");

/// The small primes that screen a candidate index before it is built.
inline constexpr std::uint64_t screen_primes[] = {2, 3, 5, 7, 11, 13};

/// The number of odd primes that the sieve lists at a time.
inline constexpr std::size_t prime_chunk_size = 4096;

bool is_known_family(CombinatorialFamily family) noexcept {
    return family == CombinatorialFamily::central_binomial || family == CombinatorialFamily::catalan ||
           family == CombinatorialFamily::ternary_fuss_catalan;
}

void check_family(CombinatorialFamily family) {
    if (!is_known_family(family)) {
        throw std::invalid_argument("The family is not one of the values of CombinatorialFamily. Use "
                                    "central_binomial, catalan, or ternary_fuss_catalan.");
    }
}

void check_index(CombinatorialFamily family, std::uint64_t index) {
    check_family(family);
    if (index == 0) {
        throw std::invalid_argument("The index is 0. The families start at index 1.");
    }
    const std::uint64_t largest = maximum_combinatorial_index(family);
    if (index > largest) {
        throw std::length_error("The index is above " + std::to_string(largest) + ", the largest index whose " +
                                combinatorial_family_name(family) + " value fits in a BigInteger of " +
                                std::to_string(big_integer_capacity_bits) + " bits. Use a smaller index.");
    }
}

void check_not_zero(const BigInteger& value) {
    if (value.is_zero()) {
        throw std::invalid_argument("The value is 0, which is not a member of any family. Use a value of 1 or more.");
    }
}

/// The largest prime that can divide the member with index n: 2n for the
/// central binomial and Catalan numbers, 3n for the ternary family. n is at
/// most the family's largest index, so the product fits.
std::uint64_t prime_range(CombinatorialFamily family, std::uint64_t n) noexcept {
    return family == CombinatorialFamily::ternary_fuss_catalan ? 3 * n : 2 * n;
}

// ### Exponents From Legendre's Formula ###

/// The exponent of the prime p in the member with index n. With L(m) the
/// exponent of p in m!, the member is (2n)! / (n! n!), (2n)! / (n! (n + 1)!),
/// or (3n)! / (n! (2n + 1)!), so the exponent is L(2n) - 2 L(n),
/// L(2n) - L(n) - L(n + 1), or L(3n) - L(n) - L(2n + 1). The members are
/// integers, so the difference is never negative; the subtraction is checked
/// anyway, after the two parts below it are added.
std::uint64_t predicted_exponent(CombinatorialFamily family, std::uint64_t n, std::uint64_t p) {
    using detail::factorial_exponent_of_prime;
    std::uint64_t numerator = 0;
    std::uint64_t denominator = 0;
    switch (family) {
    case CombinatorialFamily::central_binomial:
        numerator = factorial_exponent_of_prime(2 * n, p);
        denominator = 2 * factorial_exponent_of_prime(n, p);
        break;
    case CombinatorialFamily::catalan:
        numerator = factorial_exponent_of_prime(2 * n, p);
        denominator = factorial_exponent_of_prime(n, p) + factorial_exponent_of_prime(n + 1, p);
        break;
    case CombinatorialFamily::ternary_fuss_catalan:
        numerator = factorial_exponent_of_prime(3 * n, p);
        denominator = factorial_exponent_of_prime(n, p) + factorial_exponent_of_prime(2 * n + 1, p);
        break;
    }
    if (numerator < denominator) {
        throw InternalError("A prime exponent of a combinatorial number came out negative.");
    }
    return numerator - denominator;
}

/// p^exponent. Kummer's theorem gives p^e <= 3n for every exponent e of a
/// member, so it fits; a power that does not fit means a defect.
std::uint64_t prime_power(std::uint64_t p, std::uint64_t exponent) {
    if (exponent >= 64) {
        throw InternalError("A prime exponent of a combinatorial number is too large.");
    }
    const std::optional<std::uint64_t> power = detail::checked_power(p, static_cast<unsigned>(exponent));
    if (!power) {
        throw InternalError("A prime power of a combinatorial number does not fit in 64 bits.");
    }
    return *power;
}

/// Adds {p, e} to factors when e is not 0.
void add_factor(std::vector<PrimeFactor>& factors, std::uint64_t p, std::uint64_t exponent) {
    if (exponent == 0) {
        return;
    }
    if (exponent >= 64) {
        throw InternalError("A prime exponent of a combinatorial number is too large.");
    }
    factors.push_back(PrimeFactor{p, static_cast<unsigned>(exponent)});
}

/// The factorization of the member with index n, for an index already
/// checked: 2 and then every odd prime up to the family's prime range.
std::vector<PrimeFactor> factors_of_member(CombinatorialFamily family, std::uint64_t n) {
    std::vector<PrimeFactor> factors;
    const std::uint64_t range = prime_range(family, n);
    add_factor(factors, 2, predicted_exponent(family, n, 2));
    detail::OddPrimeGenerator generator(3, range);
    std::vector<std::uint64_t> chunk;
    while (generator.next(chunk, prime_chunk_size)) {
        for (const std::uint64_t p : chunk) {
            add_factor(factors, p, predicted_exponent(family, n, p));
        }
    }
    return factors;
}

// ### Products ###

/// The product of the prime powers in factors, as normalized words.
///
/// Consecutive powers are packed into one word while the product fits in
/// 64 bits, and the words are then multiplied in a balanced tree, so that
/// the large products are of numbers of about the same size, where the
/// Karatsuba method of detail::multiply gains the most.
Words product_of_factors(const std::vector<PrimeFactor>& factors) {
    std::vector<Words> level;
    std::uint64_t packed = 1;
    for (const PrimeFactor& factor : factors) {
        const std::uint64_t power = prime_power(factor.prime, factor.exponent);
        if (detail::multiply_full(packed, power).high != 0) {
            level.push_back(Words{packed});
            packed = 1;
        }
        packed *= power;
    }
    level.push_back(Words{packed});
    while (level.size() > 1) {
        std::vector<Words> above;
        above.reserve((level.size() + 1) / 2);
        for (std::size_t index = 0; index + 1 < level.size(); index += 2) {
            above.push_back(detail::multiply(level[index], level[index + 1]));
        }
        if (level.size() % 2 != 0) {
            above.push_back(std::move(level.back()));
        }
        level = std::move(above);
    }
    return std::move(level.front());
}

// ### Index Estimate ###

/// log2(m!). The exact factorial is used for m up to 20, the largest whose
/// factorial fits in 64 bits. Above that, Stirling's series
/// ln m! = m ln m - m + ln(2 pi m) / 2 + 1 / (12 m) - 1 / (360 m^3) +
/// 1 / (1260 m^5) is used; the first term left out is below 1 / (1680 m^7),
/// about 3 * 10^-13 at m = 21. std::lgamma is not used because the POSIX
/// version writes the global variable signgam, which is not safe when
/// several threads call it at once.
double log2_factorial(std::uint64_t m) {
    if (m <= 20) {
        std::uint64_t factorial = 1;
        for (std::uint64_t k = 2; k <= m; ++k) {
            factorial *= k;
        }
        return std::log2(static_cast<double>(factorial));
    }
    const double x = static_cast<double>(m);
    const double two_pi = 2.0 * std::acos(-1.0);
    const double natural = x * std::log(x) - x + 0.5 * std::log(two_pi * x) + 1.0 / (12.0 * x) -
                           1.0 / (360.0 * x * x * x) + 1.0 / (1260.0 * x * x * x * x * x);
    return natural / std::log(2.0);
}

/// The estimated log2 of the member with index n.
double estimated_log2(CombinatorialFamily family, std::uint64_t n) {
    switch (family) {
    case CombinatorialFamily::central_binomial:
        return log2_factorial(2 * n) - 2.0 * log2_factorial(n);
    case CombinatorialFamily::catalan:
        return log2_factorial(2 * n) - log2_factorial(n) - log2_factorial(n + 1);
    case CombinatorialFamily::ternary_fuss_catalan:
        return log2_factorial(3 * n) - log2_factorial(n) - log2_factorial(2 * n + 1);
    }
    return 0.0;
}

/// The largest index n from 1 to the family's largest index whose estimated
/// log2 is below bits, or 0 when there is none. A member with bits bits has
/// its log2 from bits - 1 up to bits, so its index is this one or next to it.
std::uint64_t estimated_index(CombinatorialFamily family, std::size_t bits) {
    const double target = static_cast<double>(bits);
    std::uint64_t low = 0; // Every index up to low is below the target, and 0 stands for none.
    std::uint64_t high = maximum_combinatorial_index(family);
    while (low < high) {
        const std::uint64_t middle = low + (high - low + 1) / 2;
        if (estimated_log2(family, middle) < target) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }
    return low;
}

// ### Screen ###

/// The number of zero bits below the lowest set bit of a nonzero value.
std::uint64_t trailing_zero_bits(const Words& words) noexcept {
    std::uint64_t count = 0;
    for (const detail::Word word : words) {
        if (word != 0) {
            return count + detail::count_trailing_zeros(word);
        }
        count += 64;
    }
    return count;
}

/// True when the exponent of each screen prime in value equals its exponent
/// in the member with index n. For an odd p with predicted exponent e, the
/// remainder r of value divided by p^(e + 1) must be nonzero and divisible by
/// p^e. Kummer's theorem gives p^e <= 3n, so p^(e + 1) fits in 64 bits.
bool passes_screen(const BigInteger& value, CombinatorialFamily family, std::uint64_t n) {
    const std::uint64_t range = prime_range(family, n);
    for (const std::uint64_t p : screen_primes) {
        if (p > range) {
            break;
        }
        const std::uint64_t exponent = predicted_exponent(family, n, p);
        if (p == 2) {
            if (trailing_zero_bits(value.words()) != exponent) {
                return false;
            }
            continue;
        }
        const std::uint64_t power = prime_power(p, exponent);
        const std::uint64_t next_power = prime_power(p, exponent + 1);
        const std::uint64_t remainder = *value.modulo(BigInteger(next_power)).to_uint64();
        if (remainder == 0 || remainder % power != 0) {
            return false;
        }
    }
    return true;
}

// ### Parts Of 4y^4 + 1 ###

/// The remainder of the value of words divided by a modulus from 1 to 2^31.
std::uint64_t remainder_of_words(const Words& words, std::uint64_t modulus) noexcept {
    // 2^64 modulo the modulus. UINT64_MAX is 2^64 - 1.
    const std::uint64_t word_base = (UINT64_MAX % modulus + 1) % modulus;
    std::uint64_t remainder = 0;
    for (std::size_t index = words.size(); index-- > 0;) {
        // remainder and word_base are below 2^31, so their product is below
        // 2^62 and the sum below 2^63.
        remainder = (remainder * word_base + words[index] % modulus) % modulus;
    }
    return remainder;
}

/// True when w can be a fourth power, judged by its remainders modulo 16, 5,
/// and 13. The fourth powers modulo 16 are 0 and 1, modulo 5 they are 0 and
/// 1, and modulo 13 they are 0, 1, 3, and 9; these lists were computed with
/// Python by raising every residue to the fourth power. A random number
/// passes all three with a chance of 2/16 * 2/5 * 4/13, about 1.5 percent.
bool may_be_fourth_power(const Words& w) noexcept {
    const std::uint64_t low_bits = w.empty() ? 0 : w[0] & 15u;
    if (low_bits > 1) {
        return false;
    }
    const std::uint64_t modulo_65 = remainder_of_words(w, 65);
    const std::uint64_t modulo_5 = modulo_65 % 5;
    const std::uint64_t modulo_13 = modulo_65 % 13;
    if (modulo_5 > 1) {
        return false;
    }
    return modulo_13 == 0 || modulo_13 == 1 || modulo_13 == 3 || modulo_13 == 9;
}

/// The part with its proven status, as split_sophie_germain describes.
FactorPart classify_part(BigInteger part) {
    PartStatus status = PartStatus::unknown;
    if (const std::optional<std::uint64_t> small = part.to_uint64()) {
        status = is_prime(*small) ? PartStatus::prime : PartStatus::composite;
    } else if (part.bit_length() <= maximum_tested_cofactor_bits) {
        // The part is odd and at least 2^64, as the test requires.
        status = detail::passes_strong_test_to_base_2(part.words()) ? PartStatus::unknown : PartStatus::composite;
    }
    return FactorPart{std::move(part), 1, status};
}

} // namespace

// ### Combinatorial Families ###

const char* combinatorial_family_name(CombinatorialFamily family) noexcept {
    switch (family) {
    case CombinatorialFamily::central_binomial:
        return "central_binomial";
    case CombinatorialFamily::catalan:
        return "catalan";
    case CombinatorialFamily::ternary_fuss_catalan:
        return "ternary_fuss_catalan";
    }
    return "unknown";
}

std::uint64_t maximum_combinatorial_index(CombinatorialFamily family) noexcept {
    switch (family) {
    case CombinatorialFamily::central_binomial:
        return maximum_central_binomial_index;
    case CombinatorialFamily::catalan:
        return maximum_catalan_index;
    case CombinatorialFamily::ternary_fuss_catalan:
        return maximum_ternary_fuss_catalan_index;
    }
    return 0;
}

std::vector<PrimeFactor> combinatorial_factors(CombinatorialFamily family, std::uint64_t index) {
    check_index(family, index);
    return factors_of_member(family, index);
}

BigInteger combinatorial_value(CombinatorialFamily family, std::uint64_t index) {
    check_index(family, index);
    return BigInteger::from_words(product_of_factors(factors_of_member(family, index)));
}

std::vector<CombinatorialMatch> recognize_combinatorial_number(const BigInteger& value) {
    check_not_zero(value);
    std::vector<CombinatorialMatch> matches;
    const std::size_t bits = value.bit_length();
    for (const CombinatorialFamily family :
         {CombinatorialFamily::central_binomial, CombinatorialFamily::catalan,
          CombinatorialFamily::ternary_fuss_catalan}) {
        const std::uint64_t largest = maximum_combinatorial_index(family);
        const std::uint64_t estimate = estimated_index(family, bits);
        // The candidates are estimate - 1, estimate, and estimate + 1, kept
        // when they are from 1 to the largest index. The values grow with the
        // index, so at most one of them can equal value.
        const std::uint64_t first = estimate > 1 ? estimate - 1 : 1;
        const std::uint64_t last = estimate < largest ? estimate + 1 : largest;
        for (std::uint64_t n = first; n <= last; ++n) {
            if (!passes_screen(value, family, n)) {
                continue;
            }
            std::vector<PrimeFactor> factors = factors_of_member(family, n);
            if (detail::compare(product_of_factors(factors), value.words()) == 0) {
                matches.push_back(CombinatorialMatch{family, n, std::move(factors)});
                break;
            }
        }
    }
    return matches;
}

std::uint64_t combinatorial_factor_bound(const BigInteger& value) {
    check_not_zero(value);
    // The bit length is at most 2^21, so the bound is at most 2^22.
    return 2 * static_cast<std::uint64_t>(value.bit_length());
}

CombinatorialFactorization factor_combinatorial_number(const BigInteger& value) {
    CombinatorialFactorization result;
    result.matches = recognize_combinatorial_number(value);
    if (!result.matches.empty()) {
        result.factorization.factors = result.matches.front().factors;
        result.factorization.cofactor = BigInteger(1);
        result.factorization.cofactor_kind = CofactorKind::one;
        return result;
    }
    result.factorization = factor_with_bound(value, combinatorial_factor_bound(value));
    return result;
}

// ### Numbers Of The Form 4y^4 + 1 ###

std::optional<SophieGermainSplit> split_sophie_germain(const BigInteger& value) {
    // y = 1 gives 5 and the part 1, so the smallest value with y >= 2 is 65.
    if (value < BigInteger(65) || (value.words()[0] & 3u) != 1) {
        return std::nullopt;
    }
    // value - 1 is divisible by 4, so (value - 1) / 4 is value shifted right
    // by two bits.
    const Words w = detail::shift_right(value.words(), 2);
    if (!may_be_fourth_power(w)) {
        return std::nullopt;
    }
    const Words y_words = detail::integer_root(w, 4);
    const Words y_squared_words = detail::square(y_words);
    if (detail::compare(detail::square(y_squared_words), w) != 0) {
        return std::nullopt;
    }
    const BigInteger y = BigInteger::from_words(y_words);
    if (y < BigInteger(2)) {
        return std::nullopt;
    }
    // 2y^2 - 2y + 1 and 2y^2 + 2y + 1. Both are below value, so they fit.
    const BigInteger twice_y_squared = BigInteger::from_words(y_squared_words).shifted_left(1);
    const BigInteger twice_y = y.shifted_left(1);
    BigInteger smaller = twice_y_squared.minus(twice_y).plus(1);
    BigInteger larger = twice_y_squared.plus(twice_y).plus(1);
    if (smaller.times(larger) != value) {
        throw InternalError("The two parts of 4y^4 + 1 do not multiply back to the value.");
    }
    return SophieGermainSplit{y, classify_part(std::move(smaller)), classify_part(std::move(larger))};
}

// ### Aurifeuillean Numbers ###

namespace {

/// 16 * 9 * 5 * 7 * 11 * 13. One remainder by this covers every modulus the
/// two screens below use, so a value that is not of either form is usually
/// rejected after a single division.
constexpr std::uint32_t aurifeuillean_filter = 720720u;

bool holds(const std::uint32_t residue, const std::initializer_list<std::uint32_t> allowed) noexcept {
    for (const std::uint32_t one : allowed) {
        if (residue == one) {
            return true;
        }
    }
    return false;
}

/// The residues of x^4 + x^3 + x^2 + x + 1 with x = 5u^2, computed by
/// running u over a full period of each modulus. Three of the eight odd
/// residues modulo 16 pass, and the other five moduli cut that further, so
/// about one odd number in 890 passes all six.
bool may_be_fifth_at_five(const std::uint32_t residue) noexcept {
    return holds(residue % 16u, {1u, 5u, 13u}) && holds(residue % 9u, {1u, 4u, 7u}) &&
           residue % 5u == 1u && holds(residue % 7u, {1u, 2u, 4u}) &&
           holds(residue % 11u, {0u, 1u, 5u}) && holds(residue % 13u, {1u, 5u, 6u, 8u, 11u});
}

/// The residues of y^2 - y + 1 with y = 3u^2, found the same way. About one
/// odd number in 250 passes all six.
bool may_be_sixth_at_three(const std::uint32_t residue) noexcept {
    return holds(residue % 16u, {1u, 5u, 7u, 15u}) && holds(residue % 9u, {1u, 7u}) &&
           holds(residue % 5u, {1u, 2u, 3u}) && holds(residue % 7u, {0u, 1u, 3u}) &&
           holds(residue % 11u, {1u, 2u, 7u, 10u}) && holds(residue % 13u, {0u, 1u, 3u, 7u, 8u});
}

/// u when argument is multiplier times a perfect square, and no value
/// otherwise. The two families write their argument as 5u^2 and as 3u^2.
std::optional<BigInteger> square_part(const BigInteger& argument, const std::uint32_t multiplier) {
    const BigInteger divisor(multiplier);
    if (!(argument % divisor).is_zero()) {
        return std::nullopt;
    }
    const BigInteger quotient = argument / divisor;
    const BigInteger root = BigInteger::from_words(detail::integer_square_root(quotient.words()));
    if (root.times(root) != quotient) {
        return std::nullopt;
    }
    return root;
}

/// The split of x^4 + x^3 + x^2 + x + 1 at x = 5u^2, or no value.
///
/// The fourth root recovers x exactly because x^4 is below the value and
/// (x + 1)^4 is above it: the value exceeds x^4 by x^3 + x^2 + x + 1, which
/// is less than the 4x^3 + 6x^2 + 4x + 1 that separates the two fourth
/// powers.
std::optional<AurifeuilleanSplit> split_fifth_at_five(const BigInteger& value) {
    const BigInteger x = BigInteger::from_words(detail::integer_root(value.words(), 4));
    const BigInteger x_squared = x.times(x);
    if (x_squared.times(x_squared).plus(x_squared.times(x)).plus(x_squared).plus(x).plus(1) != value) {
        return std::nullopt;
    }
    const std::optional<BigInteger> u = square_part(x, 5);
    if (!u || *u < BigInteger(1)) {
        return std::nullopt;
    }
    // x^2 + 3x + 1, and 5u(x + 1), whose squares differ by the value.
    const BigInteger middle = x_squared.plus(x.times(BigInteger(3))).plus(1);
    const BigInteger offset = u->times(BigInteger(5)).times(x.plus(1));
    if (middle <= offset) {
        return std::nullopt;
    }
    BigInteger smaller = middle.minus(offset);
    BigInteger larger = middle.plus(offset);
    if (smaller <= BigInteger(1) || smaller.times(larger) != value) {
        throw InternalError("The two parts of the fifth Aurifeuillean family do not multiply back "
                            "to the value.");
    }
    return AurifeuilleanSplit{AurifeuilleanFamily::fifth_at_five, *u, classify_part(std::move(smaller)),
                              classify_part(std::move(larger))};
}

/// The split of y^2 - y + 1 at y = 3u^2, or no value.
///
/// The square root recovers y because the value lies between (y - 1)^2 and
/// y^2: it exceeds (y - 1)^2 by y and falls short of y^2 by y - 1. So the
/// root is y - 1 for every y of at least 2.
///
/// The membership test multiplies y by y - 1 rather than squaring y, because
/// y^2 can need one bit more than the library can hold while the value
/// itself fits: a value just below the largest representable one has a root
/// of about half its width, whose successor squares to one bit too many.
/// Since y^2 - y + 1 is y(y - 1) + 1, the same question has a form that
/// always fits: any value the library can hold is below 2^2097152, so its
/// root puts y at 2^1048576 or less, and y(y - 1) + 1 is then below 2^2097152
/// as well. The intermediate is bounded by the capacity, not by the value
/// being tested, which it can exceed: for a square input r^2 the root gives
/// y = r + 1, and r(r + 1) is larger than r^2.
std::optional<AurifeuilleanSplit> split_sixth_at_three(const BigInteger& value) {
    const BigInteger y = BigInteger::from_words(detail::integer_square_root(value.words())).plus(1);
    if (y.times(y.minus(1)).plus(1) != value) {
        return std::nullopt;
    }
    const std::optional<BigInteger> u = square_part(y, 3);
    if (!u || *u < BigInteger(2)) {
        return std::nullopt;
    }
    // 3u^2 - 3u + 1 and 3u^2 + 3u + 1.
    const BigInteger offset = u->times(BigInteger(3));
    BigInteger smaller = y.minus(offset).plus(1);
    BigInteger larger = y.plus(offset).plus(1);
    if (smaller <= BigInteger(1) || smaller.times(larger) != value) {
        throw InternalError("The two parts of the sixth Aurifeuillean family do not multiply back "
                            "to the value.");
    }
    return AurifeuilleanSplit{AurifeuilleanFamily::sixth_at_three, *u, classify_part(std::move(smaller)),
                              classify_part(std::move(larger))};
}

} // namespace

std::optional<AurifeuilleanSplit> split_aurifeuillean(const BigInteger& value) {
    // u = 2 in the sixth family gives 133, the smallest value of either.
    if (value < BigInteger(133)) {
        return std::nullopt;
    }
    const std::uint32_t residue =
        static_cast<std::uint32_t>(remainder_of_words(value.words(), aurifeuillean_filter));
    if (may_be_fifth_at_five(residue)) {
        if (std::optional<AurifeuilleanSplit> found = split_fifth_at_five(value)) {
            return found;
        }
    }
    if (may_be_sixth_at_three(residue)) {
        return split_sixth_at_three(value);
    }
    return std::nullopt;
}

} // namespace prime_capacitor
