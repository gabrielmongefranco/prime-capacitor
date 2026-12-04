/*
This file is part of Prime Capacitor
weierstrass-curve.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Points on elliptic curves y^2 = x^3 + a x + b modulo an odd number
         n, for elliptic curve primality proving: fast scalar multiplication
         in Jacobian coordinates, and exact affine addition that fails
         whenever it needs an inverse that does not exist.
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

#ifndef PRIME_CAPACITOR_WEIERSTRASS_CURVE_HPP
#define PRIME_CAPACITOR_WEIERSTRASS_CURVE_HPP

#include "big-number-arithmetic.hpp"
#include "modular-context.hpp"

namespace prime_capacitor::detail {

/// A point given by plain coordinates below n, or the point at infinity O.
struct AffinePoint {
    bool infinity = true;
    Words x;
    Words y;
};

/// What a curve operation produced.
enum class CurveOutcome {
    /// A point other than O, in CurveResult::point.
    point,
    /// The point at infinity O.
    infinity,
    /// The operation needed an inverse that does not exist modulo n.
    /// CurveResult::common holds the greatest common divisor of the
    /// offending value and n. It is above 1 for a non-invertible value, so it
    /// is a factor of n, but it can be 1 when the inputs were not points of
    /// the curve.
    failed
};

struct CurveResult {
    CurveOutcome outcome = CurveOutcome::infinity;
    AffinePoint point;
    Words common;
};

/// The curve y^2 = x^3 + a x + b modulo the odd n of the context, which must
/// be at least 5. Only a enters the formulas for addition, so b is not kept;
/// the caller keeps the points on the curve.
class WeierstrassCurve {
public:
    /// a is a plain value below n.
    WeierstrassCurve(const ModularContext& context, const Words& a);

    /// k P for k >= 1, by a signed window of width 4 in Jacobian coordinates
    /// (X : Y : Z), which stand for (X / Z^2, Y / Z^3), with an explicit flag
    /// for O. The sums of equal and of opposite points are handled as their
    /// own cases. The result is turned back into affine coordinates with one
    /// inverse; when Z has no inverse the outcome is failed with gcd(Z, n).
    /// For a prime n the result is exactly k P. For a composite n it can be
    /// wrong, so the prover checks every step it keeps with the exact affine
    /// arithmetic below. Throws std::invalid_argument when k is zero.
    CurveResult multiply_jacobian(const AffinePoint& p, const Words& k) const;

    /// P + Q by the exact affine rule of the certificate format:
    ///   1. O + Q = Q and P + O = P.
    ///   2. x1 != x2: fails when gcd(x2 - x1, n) != 1, else
    ///      lambda = (y2 - y1) / (x2 - x1).
    ///   3. x1 = x2 and y1 + y2 = 0 (mod n): O. This comes before doubling,
    ///      so y1 = y2 = 0 gives O.
    ///   4. x1 = x2 and y1 = y2: fails when gcd(2 y1, n) != 1, else
    ///      lambda = (3 x1^2 + a) / (2 y1).
    ///   5. Otherwise (same x, y neither equal nor opposite): fails.
    ///   6. x3 = lambda^2 - x1 - x2, y3 = lambda (x1 - x3) - y1.
    /// For a failure, common is the gcd of the value that has no inverse, or
    /// of y1 - y2 in case 5, with n.
    CurveResult add_affine(const AffinePoint& p, const AffinePoint& q) const;

    /// k P for k >= 1 with add_affine: start with O and, for each bit of k from
    /// the top, double, then add P when the bit is 1. Stops at the first
    /// failure. Throws std::invalid_argument when k is zero.
    CurveResult multiply_affine(const AffinePoint& p, const Words& k) const;

private:
    struct JacobianPoint;
    struct MontgomeryPoint;

    MontgomeryPoint to_montgomery_point(const AffinePoint& point) const;
    CurveResult to_plain_result(CurveOutcome outcome, const MontgomeryPoint& point, Words common) const;
    /// The rule of add_affine on points in Montgomery form. sum must not be
    /// the same object as p or q.
    CurveOutcome add_montgomery(const MontgomeryPoint& p, const MontgomeryPoint& q, MontgomeryPoint& sum,
                                Words& common) const;

    void double_point(JacobianPoint& point) const;
    void add_points(JacobianPoint& sum, const JacobianPoint& other) const;
    CurveResult to_affine(const JacobianPoint& point) const;

    const ModularContext& context_;
    Words a_;
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_WEIERSTRASS_CURVE_HPP
