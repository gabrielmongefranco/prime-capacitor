#!/usr/bin/env python3
"""
Summary: Recomputes the expected values in tests/test-valuations.cpp that the
test file credits to this script, using only Python integers. Each value is
found in at least two separate ways, and every way must give the value written
in the test file.

This file is part of Prime Capacitor
check-valuation-values.py

Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-06
Notes: See README file for documentation and full license information.

Usage:
    python3 tools/check-valuation-values.py

Methods:
    legendre        Legendre's formula: the exponent of p in n! is the sum of
                    floor(n / p^i) for i >= 1.
    divide          The number is built in full and divided by p until it no
                    longer divides.
    kummer          Kummer's theorem: the exponent of p in C(n, k) is the
                    number of carries when k and n - k are added in base p.
    walk            The order of a modulo p is found by multiplying by a until
                    the product is 1. Used only where the order is small.
    closed-form     The closed-form q-factorial formulas, which give the
                    exponent directly from n, q, and p without building the
                    number or walking the orders.
    count           The exponent of p in [n]_q! is the sum over i >= 1 of the
                    number of j <= n for which p^i divides R_j(q) =
                    (q^j - 1) / (q - 1). That happens exactly when q^j = 1
                    modulo p^(i + v), where v is the exponent of p in q - 1, so
                    the count is floor(n / o_i), where o_i is the order of q
                    modulo p^(i + v). The q-binomial count uses
                    floor(n / o_i) - floor(k / o_i) - floor((n - k) / o_i).
    bit_length      The bit length of a number built in full.
    bounds          The bit length of [n]_2! without building it. The product
                    is 2^S * c with S = n(n + 1) / 2 and c the product of
                    (1 - 2^-j). Exact fractions bound c from above by its first
                    factors and from below by those factors times
                    1 - (sum of the remaining 2^-j). When both bounds have the
                    same floor(log2), the bit length is S + floor(log2 c) + 1.

Exit codes:
    0  Every case has at least two methods, and every method gave the
       expected value for every case.
    1  A case has fewer than two methods, or at least one method gave a
       different value. Each problem is printed.

This script needs only the Python 3 standard library and finishes in a few
seconds on one processor core.
"""

# Copyright © 2026 Gabriel Mongefranco
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or (at your option) any later version.
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
# You should have received a copy of the GNU General Public License along
# with this program. If not, see <https://www.gnu.org/licenses/>.

import math
import sys
from fractions import Fraction

__author__ = "Gabriel Mongefranco"
__copyright__ = "Copyright (C) 2026 Gabriel Mongefranco"
__license__ = "GPLv3 or later"
__date__ = "2026-11-30"


### Configuration ###

ALL_ONES = 2**64 - 1
MERSENNE_61 = 2**61 - 1
TRILLION = 10**12

# The walk method stops after this many steps, so a case with a large order
# fails loudly instead of running for a very long time.
WALK_STEP_LIMIT = 1_000_000


### Number Theory Helpers ###

def exponent_by_division(value, p):
    """Return the exponent of the prime p in the positive integer value."""
    if value <= 0:
        raise ValueError("exponent_by_division needs a positive integer")
    exponent = 0
    while value % p == 0:
        value //= p
        exponent += 1
    return exponent


def legendre(n, p):
    """Return the exponent of the prime p in n! by Legendre's formula."""
    total = 0
    while n:
        n //= p
        total += n
    return total


def carries_in_base(a, b, p):
    """Return the number of carries when a and b are added digit by digit in base p."""
    carries = 0
    carry = 0
    while a or b or carry:
        carry = 1 if a % p + b % p + carry >= p else 0
        carries += carry
        a //= p
        b //= p
    return carries


def floor_log2_of_fraction(value):
    """Return the integer e with 2^e <= value < 2^(e + 1) for a positive Fraction."""
    if value <= 0:
        raise ValueError("floor_log2_of_fraction needs a positive value")
    numerator, denominator = value.numerator, value.denominator
    exponent = numerator.bit_length() - denominator.bit_length()
    # The estimate is exact or one too large; compare exactly to decide.
    if exponent >= 0:
        too_large = numerator < denominator << exponent
    else:
        too_large = numerator << -exponent < denominator
    return exponent - 1 if too_large else exponent


def order_by_walking(a, modulus):
    """Return the least r >= 1 with a^r = 1 modulo modulus, by repeated multiplication."""
    a %= modulus
    if math.gcd(a, modulus) != 1:
        raise ValueError("a has no order because it shares a factor with the modulus")
    power = a
    steps = 1
    while power != 1 % modulus:
        power = power * a % modulus
        steps += 1
        if steps > WALK_STEP_LIMIT:
            raise RuntimeError("the order is too large to find by walking")
    return steps


def order_is_minimal(a, order, modulus):
    """Return True when a^order = 1 and no a^(order / f) = 1 for a prime f of order."""
    if pow(a, order, modulus) != 1 % modulus:
        return False
    remaining = order
    factor = 2
    while factor * factor <= remaining:
        if remaining % factor == 0:
            if pow(a, order // factor, modulus) == 1 % modulus:
                return False
            while remaining % factor == 0:
                remaining //= factor
        factor += 1
    if remaining > 1 and pow(a, order // remaining, modulus) == 1 % modulus:
        return False
    return True


def repunit(q, j):
    """Return R_j(q) = 1 + q + ... + q^(j - 1)."""
    return (q**j - 1) // (q - 1)


### Methods For q-Factorials and q-Binomial Coefficients ###

def q_factorial_closed_form(q, n, p):
    """Exponent of p in [n]_q! by the closed-form formulas."""
    if q % p == 0 or n < 2:
        return 0
    if p == 2:
        return legendre(n, 2) + (n // 2) * (exponent_by_division(q + 1, 2) - 1)
    if q % p == 1:
        return legendre(n, p)
    order = order_by_walking(q, p)
    blocks = n // order
    if blocks == 0:
        return 0
    return blocks * exponent_by_division(q**order - 1, p) + legendre(blocks, p)


def q_binomial_closed_form(q, n, k, p):
    """Exponent of p in [n choose k]_q as a difference of closed-form q-factorial exponents."""
    return q_factorial_closed_form(q, n, p) - q_factorial_closed_form(q, k, p) - q_factorial_closed_form(q, n - k, p)


def repunit_orders(q, n, p):
    """Yield o_1, o_2, ... while o_i <= n, where o_i is the order of q modulo p^(i + v)."""
    exponent_in_q_minus_1 = exponent_by_division(q - 1, p)
    order = order_by_walking(q, p)
    exponent = 1
    i = 1
    while True:
        target = i + exponent_in_q_minus_1
        # Going from modulo p^e to modulo p^(e + 1) multiplies the order by 1 or p.
        while exponent < target:
            exponent += 1
            if pow(q, order, p**exponent) != 1:
                order *= p
        if order > n:
            return
        yield order
        i += 1


def q_factorial_count(q, n, p):
    """Exponent of p in [n]_q! by counting the j <= n with p^i dividing R_j(q)."""
    if q % p == 0:
        return 0
    return sum(n // order for order in repunit_orders(q, n, p))


def q_binomial_count(q, n, k, p):
    """Exponent of p in [n choose k]_q by the same count as q_factorial_count."""
    if q % p == 0:
        return 0
    return sum(n // order - k // order - (n - k) // order for order in repunit_orders(q, n, p))


def q2_factorial_bit_length_by_bounds(n, exact_factor_count=8):
    """Bit length of [n]_2! = (2 - 1)(2^2 - 1)...(2^n - 1), found without building it."""
    exact_count = min(n, exact_factor_count)
    upper = math.prod((Fraction(1) - Fraction(1, 2**j) for j in range(1, exact_count + 1)), start=Fraction(1))
    # The product of (1 - x_j) is at least 1 - (sum of x_j) when every x_j is between 0 and 1.
    remaining = sum((Fraction(1, 2**j) for j in range(exact_count + 1, n + 1)), start=Fraction(0))
    lower = upper * (1 - remaining)
    exponent = floor_log2_of_fraction(lower)
    if floor_log2_of_fraction(upper) != exponent:
        raise RuntimeError("the bounds do not settle the bit length; use more exact factors")
    return n * (n + 1) // 2 + exponent + 1


def q_factorial_divide(q, n, p):
    """Exponent of p in [n]_q!, adding the exponent of each R_j(q) found by division."""
    return sum(exponent_by_division(repunit(q, j), p) for j in range(1, n + 1))


### Cases ###

def build_cases():
    """Return (description, expected value, {method name: function}) for each case."""
    cases = []

    def add(description, expected, methods):
        cases.append((description, expected, methods))

    # check_factorial_exponent
    for n, p, expected in ((100, 5, 24), (1000, 3, 498)):
        add(f"factorial_exponent({n}, {p})", expected, {
            "legendre": lambda n=n, p=p: legendre(n, p),
            "divide": lambda n=n, p=p: exponent_by_division(math.factorial(n), p),
        })

    # check_binomial_exponent
    for n, k, p, expected in ((10, 5, 2, 2), (100, 50, 2, 3), (100, 50, 3, 4), (1000, 500, 7, 0)):
        add(f"binomial_exponent({n}, {k}, {p})", expected, {
            "legendre": lambda n=n, k=k, p=p: legendre(n, p) - legendre(k, p) - legendre(n - k, p),
            "divide": lambda n=n, k=k, p=p: exponent_by_division(math.comb(n, k), p),
            "kummer": lambda n=n, k=k, p=p: carries_in_base(k, n - k, p),
        })
    for k, expected in ((0, 0), (ALL_ONES, 0)):
        add(f"binomial_exponent(2^64 - 1, {k}, 2)", expected, {
            "legendre": lambda k=k: legendre(ALL_ONES, 2) - legendre(k, 2) - legendre(ALL_ONES - k, 2),
            "kummer": lambda k=k: carries_in_base(k, ALL_ONES - k, 2),
        })

    # check_order_examples
    for a, p, expected in ((2, 1093, 364), (2, 3511, 1755), (2, MERSENNE_61, 61), (2, 7, 3)):
        add(f"multiplicative_order_modulo_prime({a}, {p})", expected, {
            "walk": lambda a=a, p=p: order_by_walking(a, p),
            "minimal": lambda a=a, p=p, expected=expected: expected if order_is_minimal(a, expected, p) else None,
        })

    # check_wieferich
    full_product = math.prod(2**j - 1 for j in range(1, 1093))
    add("q_factorial_exponent(2, 1092, 1093)", 6, {
        "closed-form": lambda: q_factorial_closed_form(2, 1092, 1093),
        "count": lambda: q_factorial_count(2, 1092, 1093),
        "divide": lambda: exponent_by_division(full_product, 1093),
    })
    add("bit length of [1092]_2!", 596777, {
        "bit_length": lambda: full_product.bit_length(),
        "bounds": lambda: q2_factorial_bit_length_by_bounds(1092),
    })

    # Large q-factorial and q-binomial exponents at n = 10^12.
    for q, p, expected in ((3, 2, 1499999999987), (3, 5, 312499999997), (20, 3, 749999999986),
                           (20, 7, 583333333326)):
        add(f"q_factorial_exponent({q}, 10^12, {p})", expected, {
            "closed-form": lambda q=q, p=p: q_factorial_closed_form(q, TRILLION, p),
            "count": lambda q=q, p=p: q_factorial_count(q, TRILLION, p),
        })
    for q, p, expected in ((3, 2, 13), (3, 5, 1)):
        add(f"q_binomial_exponent({q}, 10^12, 5 * 10^11, {p})", expected, {
            "closed-form": lambda q=q, p=p: q_binomial_closed_form(q, TRILLION, TRILLION // 2, p),
            "count": lambda q=q, p=p: q_binomial_count(q, TRILLION, TRILLION // 2, p),
        })

    # check_large_values
    add("q_factorial_exponent(2, 2^64 - 1, 2^61 - 1)", 302405640552615600, {
        "closed-form": lambda: q_factorial_closed_form(2, ALL_ONES, MERSENNE_61),
        "count": lambda: q_factorial_count(2, ALL_ONES, MERSENNE_61),
    })
    for q, n, k, p, expected in ((2, ALL_ONES, 2**63, MERSENNE_61, 0), (2, ALL_ONES, 60, MERSENNE_61, 1),
                                 (3, 2**63, 2**62, 2, 1)):
        add(f"q_binomial_exponent({q}, {n}, {k}, {p})", expected, {
            "closed-form": lambda q=q, n=n, k=k, p=p: q_binomial_closed_form(q, n, k, p),
            "count": lambda q=q, n=n, k=k, p=p: q_binomial_count(q, n, k, p),
        })
    for q, n, p, expected in ((ALL_ONES - 1, 1000, 3, 747), (ALL_ONES, 1000, 2, 32494)):
        add(f"q_factorial_exponent({q}, {n}, {p})", expected, {
            "closed-form": lambda q=q, n=n, p=p: q_factorial_closed_form(q, n, p),
            "count": lambda q=q, n=n, p=p: q_factorial_count(q, n, p),
            "divide": lambda q=q, n=n, p=p: q_factorial_divide(q, n, p),
        })
    add("q_factorial_exponent(5, 2^64 - 1, 2)", 18446744073709551551, {
        "closed-form": lambda: q_factorial_closed_form(5, ALL_ONES, 2),
        "count": lambda: q_factorial_count(5, ALL_ONES, 2),
    })
    for n, expected in ((1001, 0), (1000, 66)):
        add(f"q_binomial_exponent(2^64 - 1, {n}, 1, 2)", expected, {
            "closed-form": lambda n=n: q_binomial_closed_form(ALL_ONES, n, 1, 2),
            "count": lambda n=n: q_binomial_count(ALL_ONES, n, 1, 2),
            "divide": lambda n=n: exponent_by_division(repunit(ALL_ONES, n), 2),
        })

    # check_q_errors: the exact answer that does not fit in 64 bits.
    add("q_factorial_exponent(3, 2^64 - 1, 2)", 27670116110564327358, {
        "closed-form": lambda: q_factorial_closed_form(3, ALL_ONES, 2),
        "count": lambda: q_factorial_count(3, ALL_ONES, 2),
    })
    return cases


### Run Checks ###

def main():
    """Run every case and return the process exit code."""
    mismatches = 0
    cases_with_too_few_methods = 0
    checks = 0
    for description, expected, methods in build_cases():
        if len(methods) < 2:
            cases_with_too_few_methods += 1
            print(f"TOO FEW METHODS {description}: each value needs at least two separate ways")
        for method_name, method in methods.items():
            checks += 1
            actual = method()
            if actual != expected:
                mismatches += 1
                print(f"MISMATCH {description}: {method_name} gave {actual}, expected {expected}")
    if mismatches or cases_with_too_few_methods:
        print(f"{mismatches} of {checks} checks gave a different value.")
        if cases_with_too_few_methods:
            print(f"Cases with fewer than two methods: {cases_with_too_few_methods}.")
        return 1
    print(f"All {checks} checks gave the expected values.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
