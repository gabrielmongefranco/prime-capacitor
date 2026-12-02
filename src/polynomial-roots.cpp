/*
This file is part of Prime Capacitor
polynomial-roots.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Polynomials of small degree modulo a large odd number n:
         remainders, greatest common divisors, powers of X + shift modulo a
         polynomial, and one root by equal-degree splitting, for the class
         polynomials of elliptic curve primality proving.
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

#include "polynomial-roots.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "big-arithmetic.hpp"

namespace prime_capacitor::detail {
namespace {

bool is_zero_value(const Words& value) noexcept {
    for (const Word word : value) {
        if (word != 0) {
            return false;
        }
    }
    return true;
}

/// Removes zero coefficients at the top.
void trim(ModularPolynomial& polynomial) noexcept {
    while (!polynomial.empty() && is_zero_value(polynomial.back())) {
        polynomial.pop_back();
    }
}

/// The quotient and remainder of a divided by b, with b not zero. When the
/// leading coefficient of b has no inverse, factor is set and the other
/// fields are empty.
struct PolynomialDivision {
    ModularPolynomial quotient;
    ModularPolynomial remainder;
    std::optional<Words> factor;
};

PolynomialDivision divide_polynomials(const ModularContext& context, ModularPolynomial a, ModularPolynomial b) {
    PolynomialDivision result;
    trim(a);
    trim(b);
    const std::size_t k = context.size();
    Words inverse(k);
    Words common;
    if (!context.invert(b.back(), inverse, common)) {
        result.factor = std::move(common);
        return result;
    }
    if (a.size() < b.size()) {
        result.remainder = std::move(a);
        return result;
    }
    const std::size_t divisor_degree = b.size() - 1;
    result.quotient.assign(a.size() - divisor_degree, Words(k, 0));
    Words factor(k), product(k);
    for (std::size_t top = a.size(); top-- > divisor_degree;) {
        context.multiply(a[top], inverse, factor);
        result.quotient[top - divisor_degree] = factor;
        for (std::size_t index = 0; index < divisor_degree; ++index) {
            context.multiply(factor, b[index], product);
            context.subtract(a[top - divisor_degree + index], product, a[top - divisor_degree + index]);
        }
        a[top].assign(k, 0);
    }
    trim(a);
    trim(result.quotient);
    result.remainder = std::move(a);
    return result;
}

/// The monic multiple of a nonzero polynomial, or the factor of n that its
/// leading coefficient shares.
PolynomialResult make_monic(const ModularContext& context, ModularPolynomial polynomial) {
    PolynomialResult result;
    const std::size_t k = context.size();
    Words inverse(k);
    Words common;
    if (!context.invert(polynomial.back(), inverse, common)) {
        result.factor = std::move(common);
        return result;
    }
    for (Words& coefficient : polynomial) {
        context.multiply(coefficient, inverse, coefficient);
    }
    result.value = std::move(polynomial);
    return result;
}

} // namespace

PolynomialResult polynomial_remainder(const ModularContext& context, const ModularPolynomial& a,
                                      const ModularPolynomial& b) {
    PolynomialDivision division = divide_polynomials(context, a, b);
    PolynomialResult result;
    result.factor = std::move(division.factor);
    result.value = std::move(division.remainder);
    return result;
}

PolynomialResult polynomial_gcd(const ModularContext& context, ModularPolynomial a, ModularPolynomial b) {
    trim(a);
    trim(b);
    while (!b.empty()) {
        PolynomialDivision division = divide_polynomials(context, a, b);
        if (division.factor) {
            PolynomialResult failed;
            failed.factor = std::move(division.factor);
            return failed;
        }
        a = std::move(b);
        b = std::move(division.remainder);
    }
    if (a.empty()) {
        return PolynomialResult{};
    }
    return make_monic(context, std::move(a));
}

ModularPolynomial power_of_linear(const ModularContext& context, const Words& shift, const Words& exponent,
                                  const ModularPolynomial& modulus) {
    const std::size_t k = context.size();
    const std::size_t degree = modulus.size() - 1;
    ModularPolynomial residue(degree, Words(k, 0));
    residue[0] = context.one();
    ModularPolynomial product(2 * degree, Words(k, 0));
    Words term(k), scaled(k);
    const std::size_t bits = bit_length_of_words(exponent.data(), exponent.size());
    for (std::size_t bit = bits; bit-- > 0;) {
        // ### Square ###
        // Each cross product r_i r_j with i < j appears twice in the square.
        for (Words& coefficient : product) {
            coefficient.assign(k, 0);
        }
        for (std::size_t i = 0; i < degree; ++i) {
            if (is_zero_value(residue[i])) {
                continue;
            }
            for (std::size_t j = i + 1; j < degree; ++j) {
                context.multiply(residue[i], residue[j], term);
                context.add(product[i + j], term, product[i + j]);
            }
        }
        for (std::size_t index = 0; index + 1 < 2 * degree; ++index) {
            context.add(product[index], product[index], product[index]);
        }
        for (std::size_t i = 0; i < degree; ++i) {
            context.square(residue[i], term);
            context.add(product[2 * i], term, product[2 * i]);
        }
        // ### Reduce Modulo the Monic Modulus ###
        for (std::size_t top = 2 * degree - 1; top-- > degree;) {
            if (is_zero_value(product[top])) {
                continue;
            }
            for (std::size_t index = 0; index < degree; ++index) {
                context.multiply(product[top], modulus[index], term);
                context.subtract(product[top - degree + index], term, product[top - degree + index]);
            }
        }
        for (std::size_t index = 0; index < degree; ++index) {
            residue[index] = product[index];
        }
        if (((exponent[bit / 64] >> (bit % 64)) & 1u) == 0) {
            continue;
        }
        // ### Multiply by X + shift ###
        // r (X + shift) = sum r_i X^(i + 1) + shift r_i X^i; the term of
        // degree d becomes -r_(d-1) times the lower coefficients of the
        // modulus.
        const Words top = residue[degree - 1];
        for (std::size_t index = degree; index-- > 0;) {
            context.multiply(residue[index], shift, scaled);
            if (index > 0) {
                context.add(scaled, residue[index - 1], scaled);
            }
            context.multiply(top, modulus[index], term);
            context.subtract(scaled, term, residue[index]);
        }
    }
    return residue;
}

Words evaluate_polynomial(const ModularContext& context, const ModularPolynomial& polynomial, const Words& x) {
    const std::size_t k = context.size();
    Words value(k, 0);
    for (std::size_t index = polynomial.size(); index-- > 0;) {
        context.multiply(value, x, value);
        context.add(value, polynomial[index], value);
    }
    return value;
}

RootSearch find_root(const ModularContext& context, const ModularPolynomial& polynomial,
                     const std::function<std::uint64_t()>& next_shift, unsigned maximum_attempts) {
    RootSearch result;
    const std::size_t k = context.size();
    ModularPolynomial current = polynomial;
    trim(current);
    if (current.size() < 2) {
        return result;
    }
    const Words exponent = shift_right(subtract(context.n(), Words{1}), 1);
    unsigned attempts = 0;
    while (current.size() > 2) {
        if (attempts == maximum_attempts) {
            return result;
        }
        ++attempts;
        const Words shift = to_montgomery(context.arithmetic(), Words{next_shift()});
        ModularPolynomial power = power_of_linear(context, shift, exponent, current);
        context.subtract(power[0], context.one(), power[0]);
        PolynomialResult common = polynomial_gcd(context, current, std::move(power));
        if (common.factor) {
            result.outcome = RootSearch::Outcome::factor;
            result.value = std::move(*common.factor);
            return result;
        }
        const std::size_t common_size = common.value.size();
        if (common_size < 2 || common_size >= current.size()) {
            continue;
        }
        // Keep the part of smaller degree, so that each split at least halves
        // the degree.
        if (2 * (common_size - 1) <= current.size() - 1) {
            current = std::move(common.value);
        } else {
            PolynomialDivision division = divide_polynomials(context, current, common.value);
            if (division.factor) {
                result.outcome = RootSearch::Outcome::factor;
                result.value = std::move(*division.factor);
                return result;
            }
            if (!division.remainder.empty()) {
                return result;
            }
            current = std::move(division.quotient);
        }
    }
    // ### Root of the Linear Factor ###
    PolynomialResult linear = make_monic(context, std::move(current));
    if (linear.factor) {
        result.outcome = RootSearch::Outcome::factor;
        result.value = std::move(*linear.factor);
        return result;
    }
    Words root(k);
    context.subtract(Words(k, 0), linear.value[0], root);
    // ### Check the Root ###
    if (!is_zero_value(evaluate_polynomial(context, polynomial, root))) {
        return result;
    }
    result.outcome = RootSearch::Outcome::root;
    result.value = from_montgomery(context.arithmetic(), root.data());
    return result;
}

} // namespace prime_capacitor::detail
