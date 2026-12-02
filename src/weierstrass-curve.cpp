/*
This file is part of Prime Capacitor
weierstrass-curve.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Points on elliptic curves y^2 = x^3 + a x + b modulo an odd number
         n: scalar multiplication in Jacobian coordinates with a signed
         window, and the exact affine addition and scalar multiplication that
         the prover uses to check each step it keeps.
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

#include "weierstrass-curve.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include "big-arithmetic.hpp"

namespace prime_capacitor::detail {
namespace {

/// The signed window width: the digits are odd numbers from -7 to 7, and
/// P, 3P, 5P and 7P are computed in advance.
constexpr unsigned window_bits = 4;
constexpr std::size_t table_size = std::size_t{1} << (window_bits - 2);

bool is_zero_value(const Words& value) noexcept {
    for (const Word word : value) {
        if (word != 0) {
            return false;
        }
    }
    return true;
}

bool same_value(const Words& left, const Words& right) noexcept {
    return compare_words(left.data(), right.data(), left.size()) == 0;
}

/// The digits of k in the signed window form (width-w NAF), least
/// significant first: each digit is 0 or odd from -(2^(w-1) - 1) to
/// 2^(w-1) - 1, and every nonzero digit is followed by at least w - 1 zeros.
std::vector<int> signed_window_digits(Words k) {
    std::vector<int> digits;
    const Word window_mask = (Word{1} << window_bits) - 1;
    const int half_window = 1 << (window_bits - 1);
    while (!k.empty()) {
        int digit = 0;
        if ((k[0] & 1u) != 0) {
            digit = static_cast<int>(k[0] & window_mask);
            if (digit >= half_window) {
                digit -= 1 << window_bits;
            }
            if (digit > 0) {
                k = subtract(k, Words{static_cast<Word>(digit)});
            } else {
                k = add(k, Words{static_cast<Word>(0 - digit)});
            }
        }
        digits.push_back(digit);
        k = shift_right(k, 1);
    }
    return digits;
}

void require_positive_scalar(const Words& k) {
    if (k.empty()) {
        throw std::invalid_argument("The scalar of a point multiplication must be at least 1.");
    }
}

} // namespace

/// (X : Y : Z) in Montgomery form, which stands for (X / Z^2, Y / Z^3), or
/// O when infinity is true.
struct WeierstrassCurve::JacobianPoint {
    Words x;
    Words y;
    Words z;
    bool infinity = true;
};

WeierstrassCurve::WeierstrassCurve(const ModularContext& context, const Words& a)
    : context_(context), a_(to_montgomery(context.arithmetic(), a)) {}

// ### Jacobian Coordinates ###

void WeierstrassCurve::double_point(JacobianPoint& point) const {
    // The formulas "dbl-2007-bl" of the Explicit-Formulas Database by
    // D. J. Bernstein and T. Lange, for any a. A point with Y = 0 has order 2.
    if (point.infinity) {
        return;
    }
    if (is_zero_value(point.y)) {
        point.infinity = true;
        return;
    }
    const ModularContext& c = context_;
    const std::size_t k = c.size();
    Words xx(k), yy(k), yyyy(k), zz(k), s(k), m(k), t(k), scratch(k);
    c.square(point.x, xx);
    c.square(point.y, yy);
    c.square(yy, yyyy);
    c.square(point.z, zz);
    // S = 2 ((X + YY)^2 - XX - YYYY)
    c.add(point.x, yy, s);
    c.square(s, s);
    c.subtract(s, xx, s);
    c.subtract(s, yyyy, s);
    c.add(s, s, s);
    // M = 3 XX + a ZZ^2
    c.square(zz, scratch);
    c.multiply(scratch, a_, scratch);
    c.add(xx, xx, m);
    c.add(m, xx, m);
    c.add(m, scratch, m);
    // X3 = M^2 - 2 S
    c.square(m, t);
    c.subtract(t, s, t);
    c.subtract(t, s, t);
    // Z3 = (Y + Z)^2 - YY - ZZ
    c.add(point.y, point.z, scratch);
    c.square(scratch, scratch);
    c.subtract(scratch, yy, scratch);
    c.subtract(scratch, zz, point.z);
    // Y3 = M (S - X3) - 8 YYYY
    c.subtract(s, t, s);
    c.multiply(m, s, s);
    c.add(yyyy, yyyy, yyyy);
    c.add(yyyy, yyyy, yyyy);
    c.add(yyyy, yyyy, yyyy);
    c.subtract(s, yyyy, point.y);
    point.x = std::move(t);
}

void WeierstrassCurve::add_points(JacobianPoint& sum, const JacobianPoint& other) const {
    // The formulas "add-2007-bl" of the Explicit-Formulas Database, with
    // the sums of equal and of opposite points as their own cases.
    if (other.infinity) {
        return;
    }
    if (sum.infinity) {
        sum = other;
        return;
    }
    const ModularContext& c = context_;
    const std::size_t k = c.size();
    Words z1z1(k), z2z2(k), u1(k), u2(k), s1(k), s2(k), h(k), r(k);
    c.square(sum.z, z1z1);
    c.square(other.z, z2z2);
    c.multiply(sum.x, z2z2, u1);
    c.multiply(other.x, z1z1, u2);
    c.multiply(sum.y, other.z, s1);
    c.multiply(s1, z2z2, s1);
    c.multiply(other.y, sum.z, s2);
    c.multiply(s2, z1z1, s2);
    c.subtract(u2, u1, h);
    c.subtract(s2, s1, r);
    if (is_zero_value(h)) {
        if (is_zero_value(r)) {
            double_point(sum);
        } else {
            sum.infinity = true;
        }
        return;
    }
    Words i(k), j(k), v(k), scratch(k);
    // I = (2 H)^2, J = H I, r = 2 (S2 - S1), V = U1 I
    c.add(h, h, i);
    c.square(i, i);
    c.multiply(h, i, j);
    c.add(r, r, r);
    c.multiply(u1, i, v);
    // Z3 = ((Z1 + Z2)^2 - Z1Z1 - Z2Z2) H
    c.add(sum.z, other.z, scratch);
    c.square(scratch, scratch);
    c.subtract(scratch, z1z1, scratch);
    c.subtract(scratch, z2z2, scratch);
    c.multiply(scratch, h, sum.z);
    // X3 = r^2 - J - 2 V
    c.square(r, sum.x);
    c.subtract(sum.x, j, sum.x);
    c.subtract(sum.x, v, sum.x);
    c.subtract(sum.x, v, sum.x);
    // Y3 = r (V - X3) - 2 S1 J
    c.subtract(v, sum.x, v);
    c.multiply(r, v, v);
    c.multiply(s1, j, s1);
    c.add(s1, s1, s1);
    c.subtract(v, s1, sum.y);
}

CurveResult WeierstrassCurve::to_affine(const JacobianPoint& point) const {
    CurveResult result;
    if (point.infinity) {
        result.outcome = CurveOutcome::infinity;
        return result;
    }
    const ModularContext& c = context_;
    const std::size_t k = c.size();
    Words inverse(k);
    if (!c.invert(point.z, inverse, result.common)) {
        result.outcome = CurveOutcome::failed;
        return result;
    }
    Words inverse_squared(k), value(k);
    c.square(inverse, inverse_squared);
    c.multiply(point.x, inverse_squared, value);
    result.point.x = from_montgomery(c.arithmetic(), value.data());
    c.multiply(inverse_squared, inverse, inverse_squared);
    c.multiply(point.y, inverse_squared, value);
    result.point.y = from_montgomery(c.arithmetic(), value.data());
    result.point.infinity = false;
    result.outcome = CurveOutcome::point;
    return result;
}

CurveResult WeierstrassCurve::multiply_jacobian(const AffinePoint& p, const Words& k) const {
    require_positive_scalar(k);
    if (p.infinity) {
        return CurveResult{};
    }
    const ModularContext& c = context_;
    JacobianPoint base;
    base.x = to_montgomery(c.arithmetic(), p.x);
    base.y = to_montgomery(c.arithmetic(), p.y);
    base.z = c.one();
    base.infinity = false;

    // ### Odd Multiples P, 3P, 5P, 7P ###
    std::array<JacobianPoint, table_size> odd_multiples;
    odd_multiples[0] = base;
    JacobianPoint twice = base;
    double_point(twice);
    for (std::size_t index = 1; index < table_size; ++index) {
        odd_multiples[index] = odd_multiples[index - 1];
        add_points(odd_multiples[index], twice);
    }

    // ### Signed Window From the Top Digit ###
    const std::vector<int> digits = signed_window_digits(k);
    const Words zero(c.size(), 0);
    JacobianPoint result;
    for (std::size_t index = digits.size(); index-- > 0;) {
        double_point(result);
        const int digit = digits[index];
        if (digit > 0) {
            add_points(result, odd_multiples[static_cast<std::size_t>((digit - 1) / 2)]);
        } else if (digit < 0) {
            JacobianPoint negative = odd_multiples[static_cast<std::size_t>((0 - digit - 1) / 2)];
            c.subtract(zero, negative.y, negative.y);
            add_points(result, negative);
        }
    }
    return to_affine(result);
}

// ### Exact Affine Arithmetic ###

/// An affine point with coordinates in Montgomery form, or O.
struct WeierstrassCurve::MontgomeryPoint {
    bool infinity = true;
    Words x;
    Words y;
};

WeierstrassCurve::MontgomeryPoint WeierstrassCurve::to_montgomery_point(const AffinePoint& point) const {
    MontgomeryPoint result;
    if (!point.infinity) {
        result.infinity = false;
        result.x = to_montgomery(context_.arithmetic(), point.x);
        result.y = to_montgomery(context_.arithmetic(), point.y);
    }
    return result;
}

CurveResult WeierstrassCurve::to_plain_result(CurveOutcome outcome, const MontgomeryPoint& point,
                                              Words common) const {
    CurveResult result;
    result.outcome = outcome;
    result.common = std::move(common);
    if (outcome == CurveOutcome::point) {
        result.point.infinity = false;
        result.point.x = from_montgomery(context_.arithmetic(), point.x.data());
        result.point.y = from_montgomery(context_.arithmetic(), point.y.data());
    }
    return result;
}

CurveOutcome WeierstrassCurve::add_montgomery(const MontgomeryPoint& p, const MontgomeryPoint& q,
                                              MontgomeryPoint& sum, Words& common) const {
    if (p.infinity) {
        sum = q;
        return q.infinity ? CurveOutcome::infinity : CurveOutcome::point;
    }
    if (q.infinity) {
        sum = p;
        return CurveOutcome::point;
    }
    const ModularContext& c = context_;
    const std::size_t k = c.size();
    Words lambda(k), inverse(k), scratch(k);
    if (!same_value(p.x, q.x)) {
        // Case 2: lambda = (y2 - y1) / (x2 - x1).
        c.subtract(q.x, p.x, scratch);
        if (!c.invert(scratch, inverse, common)) {
            return CurveOutcome::failed;
        }
        c.subtract(q.y, p.y, lambda);
        c.multiply(lambda, inverse, lambda);
    } else {
        c.add(p.y, q.y, scratch);
        if (is_zero_value(scratch)) {
            // Case 3, tested before doubling: opposite points give O.
            sum.infinity = true;
            return CurveOutcome::infinity;
        }
        if (!same_value(p.y, q.y)) {
            // Case 5: same x, y neither equal nor opposite.
            c.subtract(p.y, q.y, scratch);
            common = c.gcd_with_n(from_montgomery(c.arithmetic(), scratch.data()));
            return CurveOutcome::failed;
        }
        // Case 4: lambda = (3 x1^2 + a) / (2 y1).
        c.add(p.y, p.y, scratch);
        if (!c.invert(scratch, inverse, common)) {
            return CurveOutcome::failed;
        }
        c.square(p.x, lambda);
        c.add(lambda, lambda, scratch);
        c.add(lambda, scratch, lambda);
        c.add(lambda, a_, lambda);
        c.multiply(lambda, inverse, lambda);
    }
    // Case 6: x3 = lambda^2 - x1 - x2, y3 = lambda (x1 - x3) - y1.
    Words x3(k), y3(k);
    c.square(lambda, x3);
    c.subtract(x3, p.x, x3);
    c.subtract(x3, q.x, x3);
    c.subtract(p.x, x3, y3);
    c.multiply(lambda, y3, y3);
    c.subtract(y3, p.y, y3);
    sum.infinity = false;
    sum.x = std::move(x3);
    sum.y = std::move(y3);
    return CurveOutcome::point;
}

CurveResult WeierstrassCurve::add_affine(const AffinePoint& p, const AffinePoint& q) const {
    MontgomeryPoint sum;
    Words common;
    const CurveOutcome outcome = add_montgomery(to_montgomery_point(p), to_montgomery_point(q), sum, common);
    return to_plain_result(outcome, sum, std::move(common));
}

CurveResult WeierstrassCurve::multiply_affine(const AffinePoint& p, const Words& k) const {
    require_positive_scalar(k);
    const MontgomeryPoint base = to_montgomery_point(p);
    MontgomeryPoint result;
    MontgomeryPoint next;
    Words common;
    CurveOutcome outcome = CurveOutcome::infinity;
    const std::size_t bits = bit_length_of_words(k.data(), k.size());
    for (std::size_t index = bits; index-- > 0;) {
        outcome = add_montgomery(result, result, next, common);
        if (outcome == CurveOutcome::failed) {
            return to_plain_result(outcome, next, std::move(common));
        }
        std::swap(result, next);
        if (((k[index / 64] >> (index % 64)) & 1u) != 0) {
            outcome = add_montgomery(result, base, next, common);
            if (outcome == CurveOutcome::failed) {
                return to_plain_result(outcome, next, std::move(common));
            }
            std::swap(result, next);
        }
    }
    return to_plain_result(outcome, result, std::move(common));
}

} // namespace prime_capacitor::detail
