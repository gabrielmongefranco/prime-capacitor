/*
This file is part of Prime Capacitor
polynomial-roots.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Polynomials of small degree modulo a large odd number n, for
         elliptic curve primality proving: remainders, greatest common
         divisors, powers modulo a polynomial, and one root of a polynomial
         that splits into distinct linear factors.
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

#ifndef PRIME_CAPACITOR_POLYNOMIAL_ROOTS_HPP
#define PRIME_CAPACITOR_POLYNOMIAL_ROOTS_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "big-number-arithmetic.hpp"
#include "modular-context.hpp"

namespace prime_capacitor::detail {

/// A polynomial modulo n: its coefficients in the Montgomery form of a
/// ModularContext, lowest degree first. Every coefficient has the word count
/// of the context. Functions that return one remove zero coefficients at the
/// top, so the zero polynomial is empty.
using ModularPolynomial = std::vector<Words>;

/// The outcome of an operation that may need the inverse of a leading
/// coefficient. When that coefficient has no inverse modulo n, factor holds
/// its greatest common divisor with n, which is a factor of n above 1.
struct PolynomialResult {
    ModularPolynomial value;
    std::optional<Words> factor;
};

/// The remainder of a divided by b. b must not be zero. The leading
/// coefficient of b is inverted once.
PolynomialResult polynomial_remainder(const ModularContext& context, const ModularPolynomial& a,
                                      const ModularPolynomial& b);

/// The monic greatest common divisor of a and b by Euclid's algorithm, or
/// the zero polynomial when both are zero.
PolynomialResult polynomial_gcd(const ModularContext& context, ModularPolynomial a, ModularPolynomial b);

/// (X + shift)^exponent modulo the monic polynomial modulus of degree at
/// least 1, by squaring from the top bit of the exponent. shift is in
/// Montgomery form. The result has exactly degree(modulus) coefficients,
/// some possibly zero. Each bit costs one square of a polynomial of degree
/// below d and its reduction, about 1.5 d^2 multiplications modulo n.
ModularPolynomial power_of_linear(const ModularContext& context, const Words& shift, const Words& exponent,
                                  const ModularPolynomial& modulus);

/// The value of the polynomial at the Montgomery form x, in Montgomery form.
Words evaluate_polynomial(const ModularContext& context, const ModularPolynomial& polynomial, const Words& x);

/// What find_root reports.
struct RootSearch {
    enum class Outcome {
        /// value is a plain root of the polynomial modulo n.
        root,
        /// No root was found within the attempts allowed. For a prime n this
        /// means the polynomial does not split into distinct linear factors.
        no_root,
        /// value is a factor of n from 2 to n - 1, found as the greatest
        /// common divisor of n and a leading coefficient.
        factor
    };
    Outcome outcome = Outcome::no_root;
    Words value;
};

/// One root of the monic polynomial modulo the odd n of the context, which
/// should be a prime for which the polynomial splits into distinct linear
/// factors, as a class polynomial does for the n of an ECPP step. Uses the
/// equal-degree splitting of Cantor and Zassenhaus: for a shift delta,
/// gcd(f, (X + delta)^((n - 1) / 2) - 1) holds the roots r for which r + delta
/// is a nonzero square, about half of them. The smaller part is kept until
/// one linear factor is left. The shifts come from next_shift, called once
/// for each attempt, and at most maximum_attempts are made. The root is
/// checked by evaluating the polynomial before it is returned.
RootSearch find_root(const ModularContext& context, const ModularPolynomial& polynomial,
                     const std::function<std::uint64_t()>& next_shift, unsigned maximum_attempts);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_POLYNOMIAL_ROOTS_HPP
