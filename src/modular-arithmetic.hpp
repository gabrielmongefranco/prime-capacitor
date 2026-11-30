/*
This file is part of Prime Capacitor
modular-arithmetic.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Internal 64-bit arithmetic shared by factoring and the modular helpers:
         arithmetic modulo an odd number on plain values, integer roots, and
         multiplication modulo any number.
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

#ifndef PRIME_CAPACITOR_MODULAR_ARITHMETIC_HPP
#define PRIME_CAPACITOR_MODULAR_ARITHMETIC_HPP

#include <cmath>
#include <cstdint>
#include <optional>

#include "bit-operations.hpp"
#include "montgomery.hpp"

namespace prime_capacitor::detail {

/// (a + b) mod modulus, for a and b below modulus. a + b may pass 2^64.
constexpr std::uint64_t add_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    const std::uint64_t room = modulus - b;
    return a >= room ? a - room : a + b;
}

/// (a - b) mod modulus, for a and b below modulus.
constexpr std::uint64_t subtract_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    return a >= b ? a - b : a + (modulus - b);
}

/// (a * b) mod modulus for any modulus of at least 1, by shift and add.
///
/// It takes up to 64 rounds, so it is meant for setup work and for even moduli,
/// which the Montgomery arithmetic cannot use.
constexpr std::uint64_t multiply_modulo_any(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    a %= modulus;
    b %= modulus;
    std::uint64_t result = 0;
    while (b != 0) {
        if ((b & 1u) != 0) {
            result = add_modulo(result, a, modulus);
        }
        a = add_modulo(a, a, modulus);
        b >>= 1;
    }
    return result;
}

/// The inverse of a modulo modulus, or no value when they share a factor.
/// modulus must be at least 1; the inverse modulo 1 is 0.
inline std::optional<std::uint64_t> inverse_modulo(std::uint64_t a, std::uint64_t modulus) noexcept {
    // The extended Euclidean algorithm, with each coefficient kept as a
    // residue modulo the modulus so that no value needs a sign.
    std::uint64_t old_remainder = a % modulus;
    std::uint64_t remainder = modulus;
    std::uint64_t old_coefficient = 1 % modulus;
    std::uint64_t coefficient = 0;
    while (remainder != 0) {
        const std::uint64_t quotient = old_remainder / remainder;
        const std::uint64_t next_remainder = old_remainder - quotient * remainder;
        old_remainder = remainder;
        remainder = next_remainder;
        const std::uint64_t next_coefficient =
            subtract_modulo(old_coefficient, multiply_modulo_any(quotient, coefficient, modulus), modulus);
        old_coefficient = coefficient;
        coefficient = next_coefficient;
    }
    if (old_remainder != 1 && modulus != 1) {
        return std::nullopt;
    }
    return old_coefficient;
}

/// base^exponent, or no value when the result does not fit in 64 bits.
constexpr std::optional<std::uint64_t> checked_power(std::uint64_t base, unsigned exponent) noexcept {
    std::uint64_t result = 1;
    for (unsigned step = 0; step < exponent; ++step) {
        if (base != 0 && result > UINT64_MAX / base) {
            return std::nullopt;
        }
        result *= base;
    }
    return result;
}

/// The largest r with r^k <= n, for k of at least 1.
///
/// The floating-point estimate can be off by a little near 2^64, so the
/// answer is corrected with exact checks in both directions.
inline std::uint64_t integer_root(std::uint64_t n, unsigned k) noexcept {
    if (k == 1 || n < 2) {
        return n;
    }
    if (k >= 64) {
        return 1; // 2^64 is already too large.
    }
    const double estimate = std::pow(static_cast<double>(n), 1.0 / static_cast<double>(k));
    std::uint64_t root = estimate >= 18446744073709551615.0 ? UINT64_MAX : static_cast<std::uint64_t>(estimate);
    auto power_fits = [n, k](std::uint64_t value) {
        const std::optional<std::uint64_t> power = checked_power(value, k);
        return power && *power <= n;
    };
    while (root > 0 && !power_fits(root)) {
        --root;
    }
    while (root < UINT64_MAX && power_fits(root + 1)) {
        ++root;
    }
    return root;
}

/// The largest r with r^2 <= n.
inline std::uint64_t integer_square_root_of(std::uint64_t n) noexcept {
    return integer_root(n, 2);
}

/// Arithmetic modulo an odd number n of at least 3 on values in Montgomery
/// form, with conversions to and from plain values below n.
class OddModulusArithmetic {
public:
    explicit OddModulusArithmetic(std::uint64_t odd_modulus) noexcept
        : modulus_(odd_modulus), conversion_factor_(modulus_.compute_conversion_factor()) {}

    std::uint64_t modulus() const noexcept { return modulus_.modulus(); }
    std::uint64_t one() const noexcept { return modulus_.one(); }
    std::uint64_t minus_one() const noexcept { return modulus_.minus_one(); }

    /// The Montgomery form of any 64-bit value.
    std::uint64_t to_form(std::uint64_t value) const noexcept {
        return modulus_.to_montgomery(value, conversion_factor_);
    }

    /// The plain value, below n, of a value in Montgomery form.
    std::uint64_t from_form(std::uint64_t value) const noexcept { return modulus_.from_montgomery(value); }

    std::uint64_t multiply(std::uint64_t a, std::uint64_t b) const noexcept { return modulus_.multiply(a, b); }
    std::uint64_t square(std::uint64_t a) const noexcept { return modulus_.square(a); }

    std::uint64_t add(std::uint64_t a, std::uint64_t b) const noexcept {
        return add_modulo(a, b, modulus_.modulus());
    }

    std::uint64_t subtract(std::uint64_t a, std::uint64_t b) const noexcept {
        return subtract_modulo(a, b, modulus_.modulus());
    }

    /// base^exponent, with base and result in Montgomery form.
    std::uint64_t power(std::uint64_t base, std::uint64_t exponent) const noexcept {
        std::uint64_t result = modulus_.one();
        while (exponent != 0) {
            if ((exponent & 1u) != 0) {
                result = modulus_.multiply(result, base);
            }
            base = modulus_.square(base);
            exponent >>= 1;
        }
        return result;
    }

private:
    MontgomeryModulus modulus_;
    std::uint64_t conversion_factor_;
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_MODULAR_ARITHMETIC_HPP
