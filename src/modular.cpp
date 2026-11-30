/*
This file is part of Prime Capacitor
modular.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Exact 64-bit helpers modulo a prime (smallest non-residue, square and
         k-th roots, primitive roots), sums of two and four squares, and
         primes in an arithmetic progression.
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

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"

#include "bit-operations.hpp"
#include "modular-arithmetic.hpp"

namespace prime_capacitor {
namespace detail {
namespace {

// ### Checks ###

void require_prime_modulus(std::uint64_t p) {
    if (!is_prime(p)) {
        throw std::invalid_argument("The modulus is not prime. Pass a prime modulus.");
    }
}

void require_progression(std::uint64_t a, std::uint64_t q) {
    if (q == 0) {
        throw std::invalid_argument("The modulus of the progression is 0. Pass a modulus of at least 1.");
    }
    if (std::gcd(a % q, q) != 1) {
        throw std::invalid_argument("The remainder and the modulus share a factor, so the progression holds at most "
                                    "one prime. Pass a remainder with no factor in common with the modulus.");
    }
}

[[noreturn]] void report_modular_defect() {
    throw InternalError("Prime Capacitor computed an answer modulo a prime that failed its own check. This is a "
                        "defect in the library. Please report it.");
}

// ### Quadratic Residues ###

/// The smallest quadratic non-residue modulo the odd prime behind arithmetic.
///
/// The smallest non-residue is always prime, because a product of residues is
/// a residue, so only primes are tried. Euler's criterion says that a is a
/// non-residue exactly when a^((p - 1) / 2) is -1 modulo p.
std::uint64_t smallest_nonresidue_of(const OddModulusArithmetic& arithmetic) {
    const std::uint64_t half = (arithmetic.modulus() - 1) / 2;
    for (std::uint64_t candidate = 2;;) {
        if (arithmetic.power(arithmetic.to_form(candidate), half) == arithmetic.minus_one()) {
            return candidate;
        }
        // A non-residue exists below every odd prime p, so this never passes p.
        candidate = *next_prime(candidate);
    }
}

/// The smaller square root of a modulo the odd prime p, for a from 1 to
/// p - 1, by the Tonelli-Shanks method, or no value.
std::optional<std::uint64_t> square_root_modulo_odd_prime(std::uint64_t a, const OddModulusArithmetic& arithmetic) {
    const std::uint64_t p = arithmetic.modulus();
    const std::uint64_t a_form = arithmetic.to_form(a);
    if (arithmetic.power(a_form, (p - 1) / 2) != arithmetic.one()) {
        return std::nullopt;
    }

    // Write p - 1 = odd_part * 2^twos.
    const unsigned twos = count_trailing_zeros(p - 1);
    const std::uint64_t odd_part = (p - 1) >> twos;
    std::uint64_t root = 0;
    if (twos == 1) {
        // p = 3 (mod 4): a^((p + 1) / 4) is a root.
        root = arithmetic.power(a_form, (p + 1) / 4);
    } else {
        const std::uint64_t nonresidue = arithmetic.to_form(smallest_nonresidue_of(arithmetic));
        std::uint64_t generator = arithmetic.power(nonresidue, odd_part); // Has order 2^twos.
        root = arithmetic.power(a_form, (odd_part + 1) / 2);
        std::uint64_t error = arithmetic.power(a_form, odd_part); // root^2 = a * error.
        unsigned order_exponent = twos;
        while (error != arithmetic.one()) {
            // The order of error is 2^least, with least below order_exponent.
            unsigned least = 0;
            for (std::uint64_t power = error; power != arithmetic.one(); power = arithmetic.square(power)) {
                ++least;
            }
            std::uint64_t correction = generator;
            for (unsigned step = 0; step + least + 1 < order_exponent; ++step) {
                correction = arithmetic.square(correction);
            }
            root = arithmetic.multiply(root, correction);
            generator = arithmetic.square(correction);
            error = arithmetic.multiply(error, generator);
            order_exponent = least;
        }
    }
    if (arithmetic.square(root) != a_form) {
        report_modular_defect();
    }
    const std::uint64_t plain = arithmetic.from_form(root);
    return std::min(plain, p - plain);
}

// ### K-th Roots ###

/// The e with x = log_generator(value), for a generator of prime order r and a
/// value in the group it generates, by the baby-step giant-step method. It
/// takes about sqrt(r) steps and memory for sqrt(r) values.
class SmallDiscreteLog {
public:
    SmallDiscreteLog(const OddModulusArithmetic& arithmetic, std::uint64_t generator, std::uint64_t order)
        : arithmetic_(arithmetic), order_(order) {
        steps_ = integer_square_root_of(order);
        if (steps_ * steps_ < order) {
            ++steps_;
        }
        baby_steps_.reserve(static_cast<std::size_t>(steps_));
        std::uint64_t power = arithmetic.one();
        for (std::uint64_t exponent = 0; exponent < steps_; ++exponent) {
            baby_steps_.emplace_back(power, exponent);
            power = arithmetic.multiply(power, generator);
        }
        std::sort(baby_steps_.begin(), baby_steps_.end());
        // generator^(-steps) = generator^(order - steps mod order).
        giant_step_ = arithmetic.power(generator, (order - steps_ % order) % order);
    }

    std::uint64_t log(std::uint64_t value) const {
        std::uint64_t current = value;
        for (std::uint64_t giant = 0; giant <= steps_; ++giant) {
            const auto found = std::lower_bound(baby_steps_.begin(), baby_steps_.end(),
                                                std::make_pair(current, std::uint64_t{0}));
            if (found != baby_steps_.end() && found->first == current) {
                return (giant * steps_ + found->second) % order_;
            }
            current = arithmetic_.multiply(current, giant_step_);
        }
        report_modular_defect();
    }

private:
    const OddModulusArithmetic& arithmetic_;
    std::uint64_t order_;
    std::uint64_t steps_ = 0;
    std::uint64_t giant_step_ = 0;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> baby_steps_;
};

/// The number that is 1 modulo part and 0 modulo whole / part, reduced
/// modulo whole, for a part that has no factor in common with whole / part.
/// Raising a unit to this power keeps only its component of order dividing
/// part.
std::uint64_t component_exponent(std::uint64_t whole, std::uint64_t part) {
    const std::uint64_t rest = whole / part;
    const std::optional<std::uint64_t> inverse = inverse_modulo(rest % part, part);
    if (!inverse) {
        report_modular_defect();
    }
    return multiply_modulo_any(rest, *inverse, whole);
}

/// A k-th root of value inside the cyclic subgroup of order r^t, where r is a
/// prime that divides k, value lies in that subgroup, and a root exists.
std::uint64_t root_in_prime_power_part(const OddModulusArithmetic& arithmetic, std::uint64_t value, std::uint64_t k,
                                       std::uint64_t r, unsigned t) {
    std::uint64_t part_order = 1;
    for (unsigned step = 0; step < t; ++step) {
        part_order *= r;
    }
    unsigned r_exponent = 0; // The power of r in k.
    std::uint64_t k_rest = k;
    while (k_rest % r == 0) {
        k_rest /= r;
        ++r_exponent;
    }
    if (r_exponent >= t) {
        // Every element of the subgroup raised to k is 1, and so is value.
        return arithmetic.one();
    }

    // Remove the part of k that is a unit modulo r^t: with x^(r^e) = value^u,
    // where u * k_rest = 1 (mod r^t), x is a k-th root of value.
    const std::optional<std::uint64_t> rest_inverse = inverse_modulo(k_rest % part_order, part_order);
    if (!rest_inverse) {
        report_modular_defect();
    }
    const std::uint64_t target = arithmetic.power(value, *rest_inverse);

    // ### Find A Generator Of The Subgroup ###
    // z^((p - 1) / r^t) generates it when z is not an r-th power residue.
    const std::uint64_t group_order = arithmetic.modulus() - 1;
    std::uint64_t candidate = 2;
    while (arithmetic.power(arithmetic.to_form(candidate), group_order / r) == arithmetic.one()) {
        candidate = *next_prime(candidate);
    }
    const std::uint64_t generator = arithmetic.power(arithmetic.to_form(candidate), group_order / part_order);

    // ### Discrete Logarithm Of The Target, One Base-r Digit At A Time ###
    std::uint64_t r_to_t_minus_1 = part_order / r;
    const std::uint64_t digit_generator = arithmetic.power(generator, r_to_t_minus_1); // Order r.
    const SmallDiscreteLog digit_log(arithmetic, digit_generator, r);
    const std::uint64_t generator_inverse = arithmetic.power(generator, part_order - 1);
    std::uint64_t logarithm = 0;
    std::uint64_t place = 1;
    std::uint64_t shift = r_to_t_minus_1;
    for (unsigned digit_index = 0; digit_index < t; ++digit_index) {
        const std::uint64_t reduced = arithmetic.multiply(target, arithmetic.power(generator_inverse, logarithm));
        const std::uint64_t digit = digit_log.log(arithmetic.power(reduced, shift));
        logarithm += digit * place;
        place *= r;
        shift /= r;
    }

    std::uint64_t r_to_e = 1;
    for (unsigned step = 0; step < r_exponent; ++step) {
        r_to_e *= r;
    }
    if (logarithm % r_to_e != 0) {
        report_modular_defect();
    }
    return arithmetic.power(generator, logarithm / r_to_e);
}

/// A k-th root of a modulo the odd prime p, for a from 1 to p - 1, or no value.
std::optional<std::uint64_t> kth_root_modulo_odd_prime(std::uint64_t a, std::uint64_t k,
                                                       const OddModulusArithmetic& arithmetic) {
    const std::uint64_t group_order = arithmetic.modulus() - 1;
    const std::uint64_t a_form = arithmetic.to_form(a);
    const std::uint64_t shared = std::gcd(k, group_order);
    // a is a k-th power exactly when a^((p - 1) / gcd(k, p - 1)) is 1.
    if (arithmetic.power(a_form, group_order / shared) != arithmetic.one()) {
        return std::nullopt;
    }

    std::uint64_t root = arithmetic.one();
    if (shared == 1) {
        const std::optional<std::uint64_t> inverse = inverse_modulo(k % group_order, group_order);
        if (!inverse) {
            report_modular_defect();
        }
        root = arithmetic.power(a_form, *inverse);
    } else {
        // The units modulo p form a cyclic group of order p - 1. Split a into
        // its components of prime-power order, take a root of each, and
        // multiply the roots together.
        std::uint64_t coprime_part = group_order; // The part of p - 1 with no prime in common with k.
        for (const PrimeFactor& factor_of_order : factor(group_order)) {
            if (shared % factor_of_order.prime != 0) {
                continue;
            }
            std::uint64_t part = 1;
            for (unsigned step = 0; step < factor_of_order.exponent; ++step) {
                part *= factor_of_order.prime;
            }
            coprime_part /= part;
            const std::uint64_t component =
                arithmetic.power(a_form, component_exponent(group_order, part));
            root = arithmetic.multiply(root, root_in_prime_power_part(arithmetic, component, k,
                                                                      factor_of_order.prime,
                                                                      factor_of_order.exponent));
        }
        if (coprime_part > 1) {
            const std::uint64_t component = arithmetic.power(a_form, component_exponent(group_order, coprime_part));
            const std::optional<std::uint64_t> inverse = inverse_modulo(k % coprime_part, coprime_part);
            if (!inverse) {
                report_modular_defect();
            }
            root = arithmetic.multiply(root, arithmetic.power(component, *inverse));
        }
    }
    if (arithmetic.power(root, k) != a_form) {
        report_modular_defect();
    }
    return arithmetic.from_form(root);
}

// ### Sums Of Two Squares ###

/// A Gaussian integer re + im * i. Every value the library forms has a norm
/// re^2 + im^2 below 2^64, so both parts lie strictly between -2^32 and 2^32.
struct Gaussian {
    std::int64_t re;
    std::int64_t im;
};

/// The product of two Gaussian integers whose product has a norm below 2^64.
///
/// Each partial product can pass 2^63, so the arithmetic is done on unsigned
/// values, which wrap around. The true results are below 2^32 in size, so the
/// wrapped results convert back to the right signed values.
Gaussian multiply_gaussian(const Gaussian& a, const Gaussian& b) noexcept {
    const auto as_unsigned = [](std::int64_t value) { return static_cast<std::uint64_t>(value); };
    const std::uint64_t re = as_unsigned(a.re) * as_unsigned(b.re) - as_unsigned(a.im) * as_unsigned(b.im);
    const std::uint64_t im = as_unsigned(a.re) * as_unsigned(b.im) + as_unsigned(a.im) * as_unsigned(b.re);
    return Gaussian{static_cast<std::int64_t>(re), static_cast<std::int64_t>(im)};
}

std::uint64_t magnitude(std::int64_t value) noexcept {
    return value < 0 ? 0 - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
}

/// x and y with x^2 + y^2 = p for a prime p = 1 (mod 4), by Cornacchia's
/// algorithm: run Euclid's algorithm on p and the larger square root of -1
/// modulo p, and stop at the first remainder below sqrt(p).
std::pair<std::uint64_t, std::uint64_t> two_squares_of_prime(std::uint64_t p) {
    const OddModulusArithmetic arithmetic(p);
    const std::optional<std::uint64_t> smaller_root = square_root_modulo_odd_prime(p - 1, arithmetic);
    if (!smaller_root) {
        report_modular_defect();
    }
    const std::uint64_t limit = integer_square_root_of(p);
    std::uint64_t larger = p;
    std::uint64_t smaller = p - *smaller_root;
    while (smaller > limit) {
        const std::uint64_t next = larger % smaller;
        larger = smaller;
        smaller = next;
    }
    const std::uint64_t x = smaller;
    const std::uint64_t y_squared = p - x * x;
    const std::uint64_t y = integer_square_root_of(y_squared);
    if (y * y != y_squared) {
        report_modular_defect();
    }
    return {x, y};
}

/// Searches every way to combine the Gaussian factors and keeps the result
/// with the largest x.
void search_two_squares(const std::vector<std::vector<Gaussian>>& choices, std::size_t index, const Gaussian& product,
                        std::uint64_t scale, std::pair<std::uint64_t, std::uint64_t>& best) {
    if (index == choices.size()) {
        std::uint64_t x = magnitude(product.re) * scale;
        std::uint64_t y = magnitude(product.im) * scale;
        if (x < y) {
            std::swap(x, y);
        }
        if (x > best.first) {
            best = {x, y};
        }
        return;
    }
    for (const Gaussian& choice : choices[index]) {
        search_two_squares(choices, index + 1, multiply_gaussian(product, choice), scale, best);
    }
}

/// Lagrange's three-square theorem: m is a sum of three squares unless it
/// has the form 4^j * (8k + 7).
bool is_sum_of_three_squares(std::uint64_t m) noexcept {
    if (m == 0) {
        return true;
    }
    while (m % 4 == 0) {
        m /= 4;
    }
    return m % 8 != 7;
}

} // namespace
} // namespace detail

// ### Helpers Modulo A Prime ###

std::uint64_t smallest_nonresidue(std::uint64_t p) {
    detail::require_prime_modulus(p);
    if (p == 2) {
        throw std::invalid_argument("Every number is a square modulo 2, so there is no non-residue. Pass an odd "
                                    "prime.");
    }
    return detail::smallest_nonresidue_of(detail::OddModulusArithmetic(p));
}

std::optional<std::uint64_t> sqrt_mod_prime(std::uint64_t a, std::uint64_t p) {
    detail::require_prime_modulus(p);
    a %= p;
    if (a == 0 || p == 2) {
        return a;
    }
    return detail::square_root_modulo_odd_prime(a, detail::OddModulusArithmetic(p));
}

std::optional<std::uint64_t> kth_root_mod_prime(std::uint64_t a, std::uint64_t k, std::uint64_t p) {
    if (k == 0) {
        throw std::invalid_argument("The root number k is 0. Pass a k of at least 1.");
    }
    detail::require_prime_modulus(p);
    a %= p;
    if (a == 0 || p == 2) {
        return a;
    }
    return detail::kth_root_modulo_odd_prime(a, k, detail::OddModulusArithmetic(p));
}

std::uint64_t primitive_root(std::uint64_t p) {
    detail::require_prime_modulus(p);
    if (p == 2) {
        return 1;
    }
    const detail::OddModulusArithmetic arithmetic(p);
    const std::vector<PrimeFactor> order_factors = factor(p - 1);
    // g has order p - 1 exactly when g^((p - 1) / q) is not 1 for each prime q
    // that divides p - 1. A primitive root exists modulo every prime, so the
    // search always ends below p.
    for (std::uint64_t candidate = 2;; ++candidate) {
        const std::uint64_t candidate_form = arithmetic.to_form(candidate);
        const bool generates = std::all_of(order_factors.begin(), order_factors.end(), [&](const PrimeFactor& f) {
            return arithmetic.power(candidate_form, (p - 1) / f.prime) != arithmetic.one();
        });
        if (generates) {
            return candidate;
        }
    }
}

// ### Sums Of Squares ###

std::optional<std::pair<std::uint64_t, std::uint64_t>> two_squares(std::uint64_t n) {
    if (n == 0) {
        return std::make_pair(std::uint64_t{0}, std::uint64_t{0});
    }

    // ### Sort The Prime Factors ###
    // A prime that leaves a remainder of 3 when divided by 4 stays prime among
    // the Gaussian integers, so it must divide n an even number of times and
    // contributes a plain factor. 2 = (1 + i)(1 - i) contributes (1 + i) once
    // for each 2. Every other prime p = x^2 + y^2 splits into (x + yi)(x - yi),
    // and each copy can come from either factor.
    std::uint64_t scale = 1;
    detail::Gaussian base{1, 0};
    std::vector<std::vector<detail::Gaussian>> choices;
    for (const PrimeFactor& found : factor(n)) {
        if (found.prime == 2) {
            for (unsigned step = 0; step < found.exponent; ++step) {
                base = detail::multiply_gaussian(base, detail::Gaussian{1, 1});
            }
        } else if (found.prime % 4 == 3) {
            if (found.exponent % 2 != 0) {
                return std::nullopt;
            }
            for (unsigned step = 0; step < found.exponent / 2; ++step) {
                scale *= found.prime;
            }
        } else {
            const auto [x, y] = detail::two_squares_of_prime(found.prime);
            const detail::Gaussian split{static_cast<std::int64_t>(x), static_cast<std::int64_t>(y)};
            const detail::Gaussian conjugate{split.re, -split.im};
            std::vector<detail::Gaussian> options;
            for (unsigned from_split = 0; from_split <= found.exponent; ++from_split) {
                detail::Gaussian option{1, 0};
                for (unsigned step = 0; step < found.exponent; ++step) {
                    option = detail::multiply_gaussian(option, step < from_split ? split : conjugate);
                }
                options.push_back(option);
            }
            choices.push_back(std::move(options));
        }
    }

    // ### Combine Every Way And Keep The Largest x ###
    std::pair<std::uint64_t, std::uint64_t> best{0, 0};
    detail::search_two_squares(choices, 0, base, scale, best);
    // x is at most sqrt(n) and y at most x, so neither square can overflow.
    if (best.first > detail::integer_square_root_of(n) || best.second > best.first ||
        n - best.first * best.first != best.second * best.second) {
        detail::report_modular_defect();
    }
    return best;
}

std::array<std::uint64_t, 4> four_squares(std::uint64_t n) {
    // ### Remove Forced Factors Of 4 ###
    // A square leaves a remainder of 0, 1, or 4 when divided by 8, so four
    // squares can add up to a multiple of 8 only when all four are even. Then
    // the answer for n is twice the answer for n / 4, in the same order.
    // Without this step, n = 7 * 4^k would make the searches below try about
    // 2^k candidates for each one that can work.
    std::uint64_t scale = 1;
    while (n != 0 && n % 8 == 0) {
        n /= 4;
        scale *= 2;
    }

    // ### Search ###
    // The largest a whose remainder n - a^2 is a sum of three squares, then
    // the largest b whose remainder is a sum of two squares. Lagrange's
    // theorem guarantees an a, and the three-square theorem guarantees a b.
    // Taking the largest at each step also puts the four values in descending
    // order: a larger later value could swap places to give a larger earlier one.
    for (std::uint64_t a = detail::integer_square_root_of(n);; --a) {
        std::uint64_t after_a = n - a * a;
        if (!detail::is_sum_of_three_squares(after_a)) {
            continue;
        }
        // Three squares add up to a multiple of 4 only when all three are
        // even, so the same reduction applies to what is left after a.
        std::uint64_t inner_scale = 1;
        while (after_a != 0 && after_a % 4 == 0) {
            after_a /= 4;
            inner_scale *= 2;
        }
        for (std::uint64_t b = detail::integer_square_root_of(after_a);; --b) {
            const std::optional<std::pair<std::uint64_t, std::uint64_t>> rest = two_squares(after_a - b * b);
            if (!rest) {
                continue;
            }
            const std::array<std::uint64_t, 4> result{a, b * inner_scale, rest->first * inner_scale,
                                                      rest->second * inner_scale};
            if (!(result[0] >= result[1] && result[1] >= result[2] && result[2] >= result[3])) {
                detail::report_modular_defect();
            }
            return std::array<std::uint64_t, 4>{result[0] * scale, result[1] * scale, result[2] * scale,
                                                result[3] * scale};
        }
    }
}

// ### Primes In A Progression ###

std::optional<std::uint64_t> least_prime_in_progression(std::uint64_t a, std::uint64_t q) {
    detail::require_progression(a, q);
    std::uint64_t candidate = a % q;
    while (candidate < 2) {
        if (candidate > UINT64_MAX - q) {
            return std::nullopt;
        }
        candidate += q;
    }
    for (;;) {
        if (is_prime(candidate)) {
            return candidate;
        }
        if (candidate > UINT64_MAX - q) {
            return std::nullopt;
        }
        candidate += q;
    }
}

std::optional<std::uint64_t> next_prime_in_progression(std::uint64_t n, std::uint64_t a, std::uint64_t q) {
    detail::require_progression(a, q);
    if (q == 1) {
        return next_prime(n);
    }
    if (n == UINT64_MAX) {
        return std::nullopt;
    }
    // The first number above n that leaves the remainder a % q.
    const std::uint64_t start = n + 1;
    const std::uint64_t target = a % q;
    const std::uint64_t start_remainder = start % q;
    const std::uint64_t offset = target >= start_remainder ? target - start_remainder : target + (q - start_remainder);
    if (offset > UINT64_MAX - start) {
        return std::nullopt;
    }
    for (std::uint64_t candidate = start + offset;;) {
        if (is_prime(candidate)) {
            return candidate;
        }
        if (candidate > UINT64_MAX - q) {
            return std::nullopt;
        }
        candidate += q;
    }
}

} // namespace prime_capacitor
