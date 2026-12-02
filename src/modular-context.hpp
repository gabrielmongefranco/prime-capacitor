/*
This file is part of Prime Capacitor
modular-context.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Montgomery arithmetic modulo one large odd number n on values of a
         fixed number of words, with inversion that reports the factor of n
         that a value shares, and the classification of a greatest common
         divisor with n. The factor-finding methods and elliptic curve
         primality proving share it.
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

#ifndef PRIME_CAPACITOR_MODULAR_CONTEXT_HPP
#define PRIME_CAPACITOR_MODULAR_CONTEXT_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "big-arithmetic.hpp"
#include "big-number-arithmetic.hpp"

namespace prime_capacitor::detail {

/// True when value is the normalized number 1.
inline bool is_one(const Words& value) noexcept {
    return value.size() == 1 && value[0] == 1;
}

// ### Arithmetic Modulo n ###

/// What a stage reports: still searching, a proper factor found, or failed
/// because every prime of n came out at once in a single step.
enum class Progress { searching, found, failed };

struct StageResult {
    Progress progress = Progress::searching;
    Words factor; // Set only when progress is found.
};

/// Classifies g, a greatest common divisor with n.
inline StageResult classify(Words g, const Words& n) {
    if (is_one(g)) {
        return {};
    }
    if (compare(g, n) == 0) {
        return {Progress::failed, {}};
    }
    return {Progress::found, std::move(g)};
}

/// Montgomery arithmetic modulo n on values of exactly k words, where k is
/// the number of words of n. Every value here is in Montgomery form. R is
/// prime to n, because n is odd, so the greatest common divisor of n with a
/// Montgomery form is the same as with the plain value.
class ModularContext {
public:
    explicit ModularContext(const Words& n) : n_(n), montgomery_(n.data(), n.size()) {
        two_ = montgomery_.one();
        add_modulo(montgomery_, two_.data(), two_.data(), two_.data());
    }

    std::size_t size() const noexcept { return n_.size(); }
    const Words& n() const noexcept { return n_; }
    const Words& one() const noexcept { return montgomery_.one(); }
    const Words& two() const noexcept { return two_; }
    const BigMontgomery& arithmetic() const noexcept { return montgomery_; }

    /// result = a * b. result may be the same vector as a or b.
    void multiply(const Words& a, const Words& b, Words& result) const noexcept {
        montgomery_.multiply(a.data(), b.data(), result.data());
    }

    /// result = a^2. result may be the same vector as a.
    void square(const Words& a, Words& result) const noexcept { montgomery_.square(a.data(), result.data()); }

    /// result = a + b. result may be the same vector as a or b.
    void add(const Words& a, const Words& b, Words& result) const noexcept {
        add_modulo(montgomery_, a.data(), b.data(), result.data());
    }

    /// result = a - b. result may be the same vector as a or b.
    void subtract(const Words& a, const Words& b, Words& result) const noexcept {
        subtract_modulo(montgomery_, a.data(), b.data(), result.data());
    }

    /// The Montgomery form of a small number.
    Words from_small(std::uint64_t value) const { return to_montgomery(montgomery_, Words{value}); }

    /// gcd(value, n), as a normalized number.
    Words gcd_with_n(const Words& value) const { return gcd(value, n_); }

    /// Sets inverse to the Montgomery form of 1 / value and returns true, or
    /// returns false and sets common to gcd(value, n) when value has no
    /// inverse, which makes common a factor of n or n itself.
    bool invert(const Words& value, Words& inverse, Words& common) const {
        const Words plain = from_montgomery(montgomery_, value.data());
        std::optional<Words> plain_inverse = inverse_modulo(plain, n_);
        if (!plain_inverse) {
            common = gcd(plain, n_);
            return false;
        }
        inverse = to_montgomery(montgomery_, *plain_inverse);
        return true;
    }

private:
    Words n_;
    BigMontgomery montgomery_;
    Words two_;
};

/// Replaces each value with its inverse, with one inversion for all of them:
/// the products of the values from the first one on are formed, the last one
/// is inverted, and the inverses are peeled off from the end. That costs three
/// multiplications for each value instead of an inversion each. When a value
/// has no inverse, the result holds the factor of n that it shares, or reports
/// failure when every value that has no inverse is 0 modulo n.
inline StageResult invert_all(const ModularContext& context, std::vector<Words>& values) {
    if (values.empty()) {
        return {};
    }
    const std::size_t k = context.size();
    std::vector<Words> prefix(values.size(), Words(k));
    prefix[0] = values[0];
    for (std::size_t i = 1; i < values.size(); ++i) {
        context.multiply(prefix[i - 1], values[i], prefix[i]);
    }
    Words inverse(k);
    Words common;
    if (!context.invert(prefix.back(), inverse, common)) {
        StageResult result = classify(common, context.n());
        if (result.progress == Progress::found) {
            return result;
        }
        // The product is 0 modulo n, so look at the values one at a time for
        // one that shares only part of n.
        for (const Words& value : values) {
            result = classify(context.gcd_with_n(value), context.n());
            if (result.progress == Progress::found) {
                return result;
            }
        }
        return {Progress::failed, {}};
    }
    Words single_inverse(k);
    for (std::size_t i = values.size(); i-- > 1;) {
        context.multiply(inverse, prefix[i - 1], single_inverse);
        context.multiply(inverse, values[i], inverse);
        values[i] = single_inverse;
    }
    values[0] = inverse;
    return {};
}

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_MODULAR_CONTEXT_HPP
