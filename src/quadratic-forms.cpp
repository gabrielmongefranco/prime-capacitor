/*
This file is part of Prime Capacitor
quadratic-forms.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Kronecker and Jacobi symbols for large numbers, prime discriminants,
         cached square roots of discriminants modulo n, the modified
         Cornacchia method, and reduced quadratic forms, for elliptic curve
         primality proving.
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

#include "quadratic-forms.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

#include "big-arithmetic.hpp"
#include "bit-operations.hpp"

namespace prime_capacitor::detail {
namespace {

/// The remainder of the words of value divided by a divisor from 1 to
/// 2^32 - 1.
std::uint32_t remainder_by_small(const Words& value, std::uint32_t divisor) noexcept {
    return remainder_of_words(value.data(), value.size(), divisor);
}

/// value mod 8, for a normalized value.
unsigned low_three_bits(const Words& value) noexcept {
    return value.empty() ? 0u : static_cast<unsigned>(value[0] & 7u);
}

/// The Words form of a 64-bit value: empty for 0.
Words words_of(std::uint64_t value) {
    return value == 0 ? Words() : Words{value};
}

/// (n - value) mod n for a value below n.
Words negated_modulo(const Words& value, const Words& n) {
    return value.empty() ? Words() : subtract(n, value);
}

} // namespace

// ### Symbols ###

int jacobi_symbol_small(std::uint64_t a, std::uint64_t m) noexcept {
    a %= m;
    int result = 1;
    while (a != 0) {
        const unsigned twos = count_trailing_zeros(a);
        a >>= twos;
        const std::uint64_t m_mod_8 = m & 7u;
        if ((twos & 1u) != 0 && (m_mod_8 == 3 || m_mod_8 == 5)) {
            result = 0 - result;
        }
        std::swap(a, m);
        if ((a & 3u) == 3 && (m & 3u) == 3) {
            result = 0 - result;
        }
        a %= m;
    }
    return m == 1 ? result : 0;
}

int jacobi_symbol_of_words(const Words& a, const Words& m) {
    // The same steps as jacobi_symbol_small: remove factors of 2 with the
    // rule for (2 / m), then swap by quadratic reciprocity and reduce. At the
    // start of each round top is below bottom.
    Words top = divide(a, m).remainder;
    Words bottom = m;
    int result = 1;
    while (!top.empty()) {
        if (bottom.size() == 1) {
            // Both fit in one word now, so 64-bit arithmetic finishes.
            return result * jacobi_symbol_small(top[0], bottom[0]);
        }
        std::size_t twos = 0;
        std::size_t word = 0;
        while (top[word] == 0) {
            twos += 64;
            ++word;
        }
        twos += count_trailing_zeros(top[word]);
        top = shift_right(top, twos);
        const unsigned bottom_mod_8 = low_three_bits(bottom);
        if ((twos & 1u) != 0 && (bottom_mod_8 == 3 || bottom_mod_8 == 5)) {
            result = 0 - result;
        }
        std::swap(top, bottom);
        if ((low_three_bits(top) & 3u) == 3 && (low_three_bits(bottom) & 3u) == 3) {
            result = 0 - result;
        }
        top = divide(top, bottom).remainder;
    }
    return (bottom.size() == 1 && bottom[0] == 1) ? result : 0;
}

int kronecker_symbol(std::int64_t d, const Words& m) {
    // (d / m) = (-1 / m)^[d < 0] * (2 / m)^e * (odd / m) for |d| = 2^e * odd,
    // and (odd / m) = (m mod odd / odd) * (-1)^((odd - 1)(m - 1) / 4).
    const unsigned m_mod_8 = low_three_bits(m);
    int result = 1;
    std::uint64_t magnitude = d < 0 ? 0 - static_cast<std::uint64_t>(d) : static_cast<std::uint64_t>(d);
    if (magnitude == 0) {
        return (m.size() == 1 && m[0] == 1) ? 1 : 0;
    }
    if (d < 0 && (m_mod_8 & 3u) == 3) {
        result = 0 - result;
    }
    const unsigned twos = count_trailing_zeros(magnitude);
    magnitude >>= twos;
    if ((twos & 1u) != 0 && (m_mod_8 == 3 || m_mod_8 == 5)) {
        result = 0 - result;
    }
    if (magnitude == 1) {
        return result;
    }
    if ((magnitude & 3u) == 3 && (m_mod_8 & 3u) == 3) {
        result = 0 - result;
    }
    const std::uint32_t odd = static_cast<std::uint32_t>(magnitude);
    return result * jacobi_symbol_small(remainder_by_small(m, odd), odd);
}

// ### Discriminants ###

std::vector<std::int64_t> prime_discriminants(std::uint64_t discriminant) {
    std::vector<std::int64_t> result;
    // Every factor of 2 is removed, so that only odd primes are left. A
    // fundamental discriminant has 1, 4 or 8 as its power of 2.
    std::uint64_t rest = discriminant;
    while (rest % 2 == 0) {
        rest /= 2;
    }
    // The product of the odd prime discriminants; the rest of -D is the
    // discriminant of the prime 2, which is -4, 8 or -8.
    std::int64_t odd_product = 1;
    for (std::uint64_t q = 3; q * q <= rest; q += 2) {
        if (rest % q == 0) {
            rest /= q;
            const std::int64_t signed_q = static_cast<std::int64_t>(q);
            const std::int64_t q_star = (q % 4 == 1) ? signed_q : 0 - signed_q;
            result.push_back(q_star);
            odd_product *= q_star;
        }
    }
    if (rest > 1) {
        const std::int64_t signed_q = static_cast<std::int64_t>(rest);
        const std::int64_t q_star = (rest % 4 == 1) ? signed_q : 0 - signed_q;
        result.push_back(q_star);
        odd_product *= q_star;
    }
    const std::int64_t whole = 0 - static_cast<std::int64_t>(discriminant);
    const std::int64_t two_part = whole / odd_product;
    if (two_part != 1) {
        result.push_back(two_part);
    }
    return result;
}

DiscriminantRoots::DiscriminantRoots(Words n) : n_(std::move(n)) {}

bool DiscriminantRoots::prepare() {
    if (prepared_) {
        return ready_;
    }
    prepared_ = true;
    // n - 1 = odd * 2^twos.
    const Words n_minus_one = subtract(n_, Words{1});
    twos_ = 0;
    while (((n_minus_one[twos_ / 64] >> (twos_ % 64)) & 1u) == 0) {
        ++twos_;
    }
    odd_part_ = shift_right(n_minus_one, twos_);
    if (twos_ > 1) {
        // A number with Jacobi symbol -1 is not a square modulo n when n is
        // prime. The search stops at a fixed limit; when it finds none the
        // roots fail, which is never taken as evidence about n.
        std::uint64_t candidate = 2;
        while (candidate <= maximum_non_square_search && jacobi_symbol_of_words(Words{candidate}, n_) != -1) {
            ++candidate;
        }
        if (candidate > maximum_non_square_search) {
            return false;
        }
        non_square_power_ = power_modulo(Words{candidate}, odd_part_, n_);
    }
    ready_ = true;
    return true;
}

std::optional<Words> DiscriminantRoots::tonelli_shanks(const Words& value) {
    // With n - 1 = odd * 2^twos: w = value^((odd - 1) / 2), r = value * w and
    // t = r * w = value^odd keep r^2 = value * t. While t != 1, its order is
    // 2^i with i below the order of c, a power of the non-square; multiplying
    // t by c^(2^(order - i)) lowers i. A prime n always finishes, so a
    // failure means that n is composite or that value is not a square.
    const Words w = power_modulo(value, shift_right(odd_part_, 1), n_);
    Words root = divide(multiply(value, w), n_).remainder;
    Words t = divide(multiply(root, w), n_).remainder;
    Words c = non_square_power_;
    std::size_t order_bits = twos_;
    while (!(t.size() == 1 && t[0] == 1)) {
        std::size_t i = 0;
        Words square_value = t;
        while (!(square_value.size() == 1 && square_value[0] == 1)) {
            square_value = divide(square(square_value), n_).remainder;
            ++i;
            if (i >= order_bits) {
                return std::nullopt;
            }
        }
        Words b = c;
        for (std::size_t step = 0; step + i + 1 < order_bits; ++step) {
            b = divide(square(b), n_).remainder;
        }
        order_bits = i;
        c = divide(square(b), n_).remainder;
        t = divide(multiply(t, c), n_).remainder;
        root = divide(multiply(root, b), n_).remainder;
    }
    return root;
}

const std::optional<Words>& DiscriminantRoots::prime_root(std::int64_t prime_discriminant) {
    const auto found = cache_.find(prime_discriminant);
    if (found != cache_.end()) {
        return found->second;
    }
    const std::uint64_t magnitude = prime_discriminant < 0 ? 0 - static_cast<std::uint64_t>(prime_discriminant)
                                                           : static_cast<std::uint64_t>(prime_discriminant);
    const Words value = divide(words_of(magnitude), n_).remainder;
    const Words residue = prime_discriminant < 0 ? negated_modulo(value, n_) : value;
    std::optional<Words> root;
    ++roots_computed_;
    if (prepare()) {
        if (twos_ == 1) {
            // n = 3 (mod 4): residue^((n + 1) / 4) squares to residue when
            // residue is a square modulo a prime n.
            root = power_modulo(residue, shift_right(add(n_, Words{1}), 2), n_);
        } else {
            root = tonelli_shanks(residue);
        }
    }
    // ### Self-Check: root^2 = residue (mod n) ###
    if (root && compare(divide(square(*root), n_).remainder, residue) != 0) {
        root.reset();
    }
    return cache_.emplace(prime_discriminant, std::move(root)).first->second;
}

DiscriminantRoots::Result DiscriminantRoots::root_of(std::uint64_t discriminant) {
    Result result;
    Words product{1};
    for (const std::int64_t prime_discriminant : prime_discriminants(discriminant)) {
        const std::optional<Words>& root = prime_root(prime_discriminant);
        if (!root) {
            result.outcome = Outcome::failed;
            return result;
        }
        product = divide(multiply(product, *root), n_).remainder;
    }
    // ### Self-Check: root^2 = -discriminant (mod n) ###
    const Words square_value = divide(square(product), n_).remainder;
    const Words expected = negated_modulo(divide(words_of(discriminant), n_).remainder, n_);
    if (compare(square_value, expected) != 0) {
        throw InternalError("A square root of a discriminant built from the roots of its prime discriminants "
                            "does not square to the discriminant. This is a defect in the library. Please "
                            "report it.");
    }
    result.outcome = Outcome::found;
    result.root = std::move(product);
    return result;
}

// ### Cornacchia's Method ###

std::optional<std::pair<Words, Words>> modified_cornacchia(const Words& n, std::uint64_t discriminant,
                                                           const Words& root) {
    // Make r = D (mod 2), so that r^2 = D (mod 4n): D = 0 or 1 (mod 4) and
    // n is odd, so n - r has the other parity.
    const bool discriminant_odd = (discriminant & 1u) != 0;
    const bool root_odd = !root.empty() && (root[0] & 1u) != 0;
    Words b = root_odd == discriminant_odd ? root : negated_modulo(root, n);
    Words a = shift_left(n, 1);
    const Words four_n = shift_left(n, 2);
    const Words limit = integer_square_root(four_n);
    while (compare(b, limit) > 0) {
        Words remainder = divide(a, b).remainder;
        a = std::move(b);
        b = std::move(remainder);
    }
    const Words b_squared = square(b);
    if (compare(b_squared, four_n) > 0) {
        return std::nullopt;
    }
    const DivisionResult division = divide(subtract(four_n, b_squared), words_of(discriminant));
    if (!division.remainder.empty()) {
        return std::nullopt;
    }
    Words v = integer_square_root(division.quotient);
    if (compare(square(v), division.quotient) != 0 || v.empty() || b.empty()) {
        return std::nullopt;
    }
    // ### Self-Check: u^2 + |D| v^2 = 4n ###
    const Words total = add(b_squared, multiply(square(v), words_of(discriminant)));
    if (compare(total, four_n) != 0) {
        throw InternalError("Cornacchia's method returned a pair that does not solve its equation. This is a "
                            "defect in the library. Please report it.");
    }
    return std::make_pair(std::move(b), std::move(v));
}

// ### Reduced Forms ###

std::vector<QuadraticForm> reduced_forms(std::uint64_t discriminant) {
    std::vector<QuadraticForm> forms;
    const std::int64_t size = static_cast<std::int64_t>(discriminant);
    for (std::int64_t a = 1; 3 * a * a <= size; ++a) {
        for (std::int64_t b = 0 - a + 1; b <= a; ++b) {
            const std::int64_t numerator = b * b + size;
            if (numerator % (4 * a) != 0) {
                continue;
            }
            const std::int64_t c = numerator / (4 * a);
            if (c < a || (b < 0 && (c == a))) {
                continue;
            }
            const std::int64_t common = std::gcd(std::gcd(a, b < 0 ? 0 - b : b), c);
            if (common != 1) {
                continue;
            }
            forms.push_back({a, b, c});
        }
    }
    // Ordered by a, then |b|, then b, as the generator of the table lists
    // them.
    std::sort(forms.begin(), forms.end(), [](const QuadraticForm& left, const QuadraticForm& right) {
        const std::int64_t left_size = left.b < 0 ? 0 - left.b : left.b;
        const std::int64_t right_size = right.b < 0 ? 0 - right.b : right.b;
        if (left.a != right.a) {
            return left.a < right.a;
        }
        if (left_size != right_size) {
            return left_size < right_size;
        }
        return left.b < right.b;
    });
    return forms;
}

} // namespace prime_capacitor::detail
