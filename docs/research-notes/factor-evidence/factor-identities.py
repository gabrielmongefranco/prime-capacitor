# This file is part of Prime Capacitor
# factor-identities.py
# Author(s): Gabriel Mongefranco
# Created: 2026-12-07
# Last Modified: 2026-12-07
# Summary: Checks the arithmetic examples in the factor research notes.
# Notes: See README file for documentation and full license information.
#
# Copyright © 2026 Gabriel Mongefranco
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along
# with this program. If not, see <https://www.gnu.org/licenses/>.

"""Check the factor research examples with exact Python integers.

Run with `python3 docs/research-notes/factor-evidence/factor-identities.py`.
The program needs only the standard library. A failed check exits with code 1.
"""

from math import gcd, isqrt, lcm
import unittest


# ### Arithmetic helpers ###

def _is_prime(value):
    return value >= 2 and all(value % d for d in range(2, isqrt(value) + 1))


def _factor_pairs(value):
    return {(d, value // d) for d in range(1, value + 1) if value % d == 0}


def _weighted_count(limit):
    return sum(x * (limit // x) for x in range(1, limit + 1))


def _add_finite_points(left, right, modulus, curve_coefficient):
    x, y = left
    other_x, other_y = right
    if left == right:
        numerator, denominator = 3 * x * x + curve_coefficient, 2 * y
    else:
        numerator, denominator = other_y - y, other_x - x
    slope = numerator * pow(denominator, -1, modulus) % modulus
    sum_x = (slope * slope - x - other_x) % modulus
    return sum_x, (slope * (x - sum_x) - y) % modulus


# ### Check the research examples ###

class FactorIdentities(unittest.TestCase):
    """Check the identities on small inputs and the stated worked examples."""

    def test_order_and_sum_of_factors(self):
        """Check the order evidence and the tighter residue for the factor sum."""
        base, order = 8, 12
        number = base**4 - base**2 + 1
        self.assertEqual(number, 4033)
        self.assertEqual(pow(base, order, number), 1)
        for prime in (2, 3):
            with self.subTest(prime=prime):
                partial = pow(base, order // prime, number)
                self.assertEqual(gcd(partial - 1, number), 1)
        factor_sum = 146
        self.assertEqual(factor_sum % (order * order), 2)
        self.assertEqual((number + 1) % (order * order), 2)
        difference = 72
        self.assertEqual(factor_sum**2 - 4 * number, difference**2)
        factors = ((factor_sum - difference) // 2, (factor_sum + difference) // 2)
        self.assertEqual(factors, (37, 109))
        self.assertEqual(factors[0] * factors[1], number)
        self.assertEqual((factors[0] - 1) * (factors[1] - 1), number + 1 - factor_sum)
        self.assertTrue(all(p % order == 1 and _is_prime(p) for p in factors))

    def test_m121_square_root(self):
        """Recover both factors of the 121-bit example from a square root of 1."""
        number = (2**122 - 1) // 3
        exponent, remainder = divmod(number - 1, 4)
        self.assertEqual(remainder, 0)
        self.assertEqual(exponent % 2, 1)
        root = pow(2, exponent, number)
        self.assertEqual(root, 2**61)
        self.assertEqual(pow(root, 2, number), 1)
        self.assertTrue(1 < root < number - 1)
        left, right = gcd(root - 1, number), gcd(root + 1, number)
        self.assertEqual(left, 2**61 - 1)
        self.assertEqual(right, (2**61 + 1) // 3)
        self.assertEqual(left * right, number)

    def test_fermat_factor_progressions(self):
        """Check the doubled progression on factors of F2 through F6."""
        fixtures = ((2, 17), (3, 257), (4, 65537), (5, 641), (5, 6700417), (6, 274177))
        for index, prime in fixtures:
            with self.subTest(index=index, prime=prime):
                exponent = 2**index
                self.assertTrue(_is_prime(prime))
                self.assertEqual(pow(2, exponent, prime), prime - 1)
                self.assertEqual(prime % (4 * exponent), 1)

    def test_sophie_germain_identity(self):
        """Check the Sophie Germain split used by the existing recognizer."""
        for base in range(1, 33):
            with self.subTest(base=base):
                center = 2 * base**2 + 1
                self.assertEqual((center - 2 * base) * (center + 2 * base), 4 * base**4 + 1)
        for exponent in range(8):
            with self.subTest(exponent=exponent):
                base = 2**exponent
                center = 2 * base**2 + 1
                product = (center - 2 * base) * (center + 2 * base)
                self.assertEqual(product, 2**(4 * exponent + 2) + 1)

    def test_aurifeuillean_children(self):
        """Check both symbolic children, their product, and their coprimality."""
        for u in range(1, 101):
            with self.subTest(u=u):
                x = 5 * u**2
                phi = x**4 + x**3 + x**2 + x + 1
                center = x**2 + 3*x + 1
                offset = 5*u*(x + 1)
                smaller, larger = center - offset, center + offset
                even_terms = 25*u**4 + 15*u**2 + 1
                odd_terms = 25*u**3 + 5*u
                self.assertEqual((even_terms - odd_terms, even_terms + odd_terms),
                                 (smaller, larger))
                self.assertGreater(smaller, 1)
                self.assertEqual(smaller * larger, phi)
                self.assertEqual(gcd(smaller, larger), 1)
        self.assertEqual((5**2 + 3*5 + 1 - 5*6, 5**2 + 3*5 + 1 + 5*6), (11, 71))

    def test_trace_choice_with_one_discriminant(self):
        """Verify that opposite quadratic characters alone do not ensure a split."""
        for trace, divisor in ((14, 65), (-4, 5)):
            with self.subTest(trace=trace):
                trace_three = trace**3 - 3*trace
                trace_six = trace_three**2 - 2
                self.assertEqual(gcd(trace_six - 2, 65), divisor)

    def test_two_roots_of_minus_one(self):
        """Recover a divisor when two roots differ up to sign."""
        self.assertEqual((pow(2, 3, 65), pow(7, 3, 65)), (8, 18))
        self.assertEqual((8**2 % 65, 18**2 % 65), (64, 64))
        self.assertEqual((gcd(18 - 8, 65), gcd(18 + 8, 65)), (5, 13))

    def test_polynomial_common_root(self):
        """Check the common root for the two polynomials for 2**1009 - 1."""
        number = 2**1009 - 1
        root = 2**201
        self.assertEqual(16 * root**5 - 1, number)
        self.assertEqual((16 * pow(root, 5, number) - 1) % number, 0)
        self.assertEqual((root - 2**201) % number, 0)

    def test_pollard_base_choice(self):
        """Check the Pollard p - 1 example for both bases."""
        number = 88573
        left, right = 23, 3851
        self.assertEqual(left * right, number)
        for prime in (left, right):
            with self.subTest(prime=prime):
                self.assertTrue(_is_prime(prime))
                self.assertEqual(pow(3, 11, prime), 1)
                self.assertNotEqual(3 % prime, 1)
        exponent = lcm(*range(1, 12))
        self.assertEqual(exponent, 27720)
        self.assertEqual(gcd(pow(3, exponent, number) - 1, number), number)
        self.assertEqual(gcd(pow(2, exponent, number) - 1, number), left)

    def test_cone_and_integer_slice(self):
        """Recover the positive factor pairs only from the unit slice."""
        number = 15
        points = {
            (u, v)
            for u in range(2, number + 2)
            for v in range(2 - u, u, 2)
            if u**2 - v**2 == 4 * number
        }
        self.assertIn((8, 2), points)
        pairs = {((u + v) // 2, (u - v) // 2) for u, v in points}
        self.assertEqual(pairs, _factor_pairs(number))
        self.assertEqual(19**2 - (-11)**2, 4 * number * 2**2)
        self.assertNotEqual((19 - (-11)) % (2 * 2), 0)

    def test_hyperbola_shell(self):
        """Check the integer shell counts for 15 and 17."""
        for number, expected in ((15, 1), (17, 0)):
            with self.subTest(number=number):
                count = sum(number // x - (number - 1) // x for x in range(2, 5))
                self.assertEqual(count, expected)

    def test_hull_supporting_lines(self):
        """Check which points disappear and which lines expose the vertices."""
        for number in range(2, 25):
            with self.subTest(number=number):
                grid = range(1, number + 2)
                lower = {(x, y) for x in grid for y in grid if x * y >= number}
                higher = {(x, y) for x, y in lower if x * y >= number + 1}
                pairs = _factor_pairs(number)
                self.assertEqual(lower - higher, pairs)
                for d, e in pairs:
                    on_or_below_line = {
                        (x, y) for x, y in lower if e * x + d * y <= 2 * number
                    }
                    self.assertEqual(on_or_below_line, {(d, e)})
                    self.assertTrue(all(e * x + d * y > 2 * number for x, y in higher))

    def test_weighted_divisor_sum(self):
        """Check the weighted difference for composite numbers and prime powers."""
        for number in range(1, 101):
            with self.subTest(number=number):
                difference = _weighted_count(number) - _weighted_count(number - 1)
                self.assertEqual(difference, sum(d for d, _ in _factor_pairs(number)))
        self.assertEqual(_weighted_count(15) - _weighted_count(14), 24)
        distinct_prime_sum = 24 - 15 - 1
        self.assertEqual(distinct_prime_sum, 3 + 5)
        self.assertEqual(distinct_prime_sum**2 - 4 * 15, 2**2)
        square_divisor_sum = _weighted_count(25) - _weighted_count(24)
        self.assertEqual(square_divisor_sum, 1 + 5 + 25)
        self.assertLess((square_divisor_sum - 25 - 1)**2 - 4 * 25, 0)

    def test_rational_slope(self):
        """Check the only integer level in the interval for 77."""
        number = 77
        low, high = 7, 9
        self.assertLess(low**2, number)
        self.assertGreater(high**2, number)
        self.assertEqual(isqrt(4 * number) + 1, 18)
        self.assertEqual(max(low + number // low, high + number // high), 18)
        self.assertEqual(18**2 - 4 * number, 4**2)
        self.assertEqual([d for d in ((18 - 4) // 2, (18 + 4) // 2) if low <= d <= high], [7])
        self.assertEqual(number % 7, 0)

    def test_rank_two_curve(self):
        """Check addition and independence for the two order-seven points."""
        modulus, coefficient, order = 113, 5, 7
        imaginary_unit = 15
        point = (2, 40)
        self.assertTrue(_is_prime(order))
        self.assertEqual(order % 4, 3)
        self.assertEqual(gcd(-64 * coefficient**3, modulus), 1)
        self.assertEqual(imaginary_unit**2 % modulus, modulus - 1)
        self.assertEqual((point[1]**2 - point[0]**3 - coefficient * point[0]) % modulus, 0)
        doubled = _add_finite_points(point, point, modulus, coefficient)
        tripled = _add_finite_points(point, doubled, modulus, coefficient)
        quadrupled = _add_finite_points(doubled, doubled, modulus, coefficient)
        self.assertEqual((doubled, tripled, quadrupled), ((11, 16), (82, 98), (82, 15)))
        self.assertEqual(gcd(80 * 9 * 32, modulus), 1)
        self.assertEqual(quadrupled, (tripled[0], -tripled[1] % modulus))
        transformed = (-point[0] % modulus, imaginary_unit * point[1] % modulus)
        self.assertEqual(transformed, (111, 35))
        transformed_twice = (-transformed[0] % modulus, imaginary_unit * transformed[1] % modulus)
        self.assertEqual(transformed_twice, (2, 73))
        self.assertNotIn(order - 1, {b * b % order for b in range(order)})
        self.assertGreater((order - 1)**4, modulus)


if __name__ == "__main__":
    unittest.main()
