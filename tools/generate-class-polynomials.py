#!/usr/bin/env python3
"""
Summary: Builds src/class-polynomials.cpp, the table of class polynomials that
elliptic curve primality proving (ECPP) uses to build curves with a known
number of points. The table holds one monic polynomial with integer
coefficients for every fundamental discriminant D < 0 whose class number h(D)
is at most 16. The polynomial is in the invariant gamma2 (the cube root of j)
when 3 does not divide D, and in j otherwise.

This file is part of Prime Capacitor
generate-class-polynomials.py

Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Notes: See README file for documentation and full license information.

Usage:
    python3 tools/generate-class-polynomials.py
    python3 tools/generate-class-polynomials.py --output PATH
    python3 tools/generate-class-polynomials.py --check PATH

Method:
    1. Count the primitive reduced forms of every discriminant down to
       -SEARCH_LIMIT, keep the fundamental discriminants with at most
       MAXIMUM_CLASS_NUMBER forms, and compare the count for each class number
       with the published table of M. Watkins, "Class numbers of imaginary
       quadratic fields", Math. Comp. 73 (2004) 907-938, Table 4.
    2. For each discriminant, evaluate the invariant at the root of each
       reduced form with fixed-precision complex arithmetic (the decimal
       module), multiply out the polynomial, and round each coefficient to an
       integer. For gamma2 each form is first moved to an equivalent one with
       the normalization of A. O. L. Atkin and F. Morain, "Elliptic curves and
       primality proving", INRIA research report 1256 (1990), Theorem 7.1 and
       procedure GAMMA2: 3 divides B and not A, or 3 divides A and C and not B.
    3. The precision is Mahler's bound on the coefficients, computed from the
       sizes of the roots, plus GUARD_BITS. Every coefficient must lie within
       2^-INTEGRALITY_BITS of an integer, or the precision is doubled, at most
       MAXIMUM_DOUBLINGS times.
    4. Self-checks, any failure of which stops the script: the degree is h;
       for gamma2, the polynomial divides H_j(X^3) in exact integer arithmetic,
       where H_j is computed separately from j at the reduced forms; and modulo
       each of SPLIT_PRIME_COUNT primes p near 2^61 with 4p = u^2 + |D| v^2,
       the polynomial has h distinct roots.

Output file:
    A C++ source file with two constant arrays: the coefficient words and an
    index with one entry for each discriminant, ordered by class number and
    then by |D|. The layout is described in src/class-polynomials.hpp.

Exit codes:
    0  The file was written, or --check found no difference.
    1  A file could not be read or written, or --check found a difference.
    2  The command-line arguments were not valid.
    3  A self-check failed. No file was written.

This script needs only the Python 3 standard library and shares no code with
the C++ library. Its output is the same on every run and platform.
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

import argparse
import decimal
import math
import sys
import time
from pathlib import Path

__author__ = "Gabriel Mongefranco"
__copyright__ = "Copyright (C) 2026 Gabriel Mongefranco"
__license__ = "GPLv3 or later"
__date__ = "2026-12-02"


### Configuration ###

REPOSITORY_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT_PATH = REPOSITORY_ROOT / "src" / "class-polynomials.cpp"

# The dates in the header of the written file. They are constants so that the
# output does not depend on the day the script runs.
OUTPUT_CREATED = "2026-12-02"
OUTPUT_LAST_MODIFIED = "2026-12-02"

MAXIMUM_CLASS_NUMBER = 16

# Every fundamental discriminant with class number at most 16 has |D| below
# this. The count check against WATKINS_COUNTS fails if one is missed.
SEARCH_LIMIT = 40000

# The number of fundamental discriminants D < 0 with each class number h, from
# Table 4 of Watkins (2004). They add up to 1,225.
WATKINS_COUNTS = {
    1: 9, 2: 18, 3: 16, 4: 54, 5: 25, 6: 51, 7: 31, 8: 131,
    9: 34, 10: 87, 11: 41, 12: 206, 13: 37, 14: 95, 15: 68, 16: 322,
}

GUARD_BITS = 64
INTEGRALITY_BITS = 32
MAXIMUM_DOUBLINGS = 3

# Decimal digits used to measure the size of the roots for Mahler's bound.
SIZE_DIGITS = 40

SPLIT_PRIME_COUNT = 3
SPLIT_PRIME_TARGET = 1 << 61

# The bases of the strong test that make it exact below 2^64 (the same set
# that the certificate format uses for its small steps).
BASES_BELOW_2_64 = (2, 325, 9375, 28178, 450775, 9780504, 1795265022)

WORDS_PER_OUTPUT_LINE = 4

EXIT_SUCCESS = 0
EXIT_FAILURE = 1
EXIT_USAGE = 2
EXIT_CHECK_FAILED = 3


class InputError(Exception):
    """A file could not be read or written, or --check found a difference."""


class SelfCheckError(Exception):
    """A computed value failed one of the self-checks."""


### Discriminants and Reduced Forms ###

def is_squarefree(value):
    """True when no square of a prime above 1 divides value, for value >= 1."""
    divisor = 2
    while divisor * divisor <= value:
        if value % (divisor * divisor) == 0:
            return False
        divisor += 1
    return True


def is_fundamental(discriminant):
    """True for a fundamental discriminant D < 0, given as |D|."""
    if discriminant % 4 == 3:
        return is_squarefree(discriminant)
    if discriminant % 4 == 0:
        quarter = discriminant // 4
        return quarter % 4 in (1, 2) and is_squarefree(quarter)
    return False


def reduced_forms(limit, wanted=None):
    """
    The primitive reduced forms (a, b, c) with b^2 - 4ac = -|D| for every
    |D| up to limit, as a dictionary from |D| to a list of forms. A form is
    reduced when |b| <= a <= c, and b >= 0 when |b| = a or a = c. With wanted,
    only the |D| in that set are listed.
    """
    forms = {}
    a = 1
    while 3 * a * a <= limit:
        for b in range(-a + 1, a + 1):
            c = a
            while True:
                discriminant = 4 * a * c - b * b
                if discriminant > limit:
                    break
                if not (c == a and b < 0) and math.gcd(math.gcd(a, b), c) == 1:
                    if wanted is None or discriminant in wanted:
                        forms.setdefault(discriminant, []).append((a, b, c))
                c += 1
        a += 1
    return forms


def select_discriminants():
    """
    The fundamental |D| with class number at most MAXIMUM_CLASS_NUMBER, as a
    list of (h, |D|, forms) sorted by h and then |D|. Checks the counts against
    WATKINS_COUNTS.
    """
    class_numbers = {}
    a = 1
    while 3 * a * a <= SEARCH_LIMIT:
        for b in range(-a + 1, a + 1):
            c = a
            while True:
                discriminant = 4 * a * c - b * b
                if discriminant > SEARCH_LIMIT:
                    break
                if not (c == a and b < 0) and math.gcd(math.gcd(a, b), c) == 1:
                    class_numbers[discriminant] = class_numbers.get(discriminant, 0) + 1
                c += 1
        a += 1
    chosen = {
        discriminant
        for discriminant, count in class_numbers.items()
        if count <= MAXIMUM_CLASS_NUMBER and is_fundamental(discriminant)
    }
    counts = {}
    for discriminant in chosen:
        h = class_numbers[discriminant]
        counts[h] = counts.get(h, 0) + 1
    if counts != WATKINS_COUNTS:
        raise SelfCheckError(
            f"The counts of discriminants by class number, {sorted(counts.items())}, differ from Watkins's table."
        )
    forms = reduced_forms(SEARCH_LIMIT, chosen)
    table = []
    for discriminant in chosen:
        found = sorted(forms[discriminant], key=lambda form: (form[0], abs(form[1]), form[1]))
        if len(found) != class_numbers[discriminant]:
            raise SelfCheckError(f"The forms of D = -{discriminant} were not listed the same way twice.")
        table.append((len(found), discriminant, found))
    table.sort(key=lambda entry: (entry[0], entry[1]))
    return table


def gamma2_form(form):
    """
    An equivalent form for gamma2 by procedure GAMMA2 of Atkin and Morain: when
    3 does not divide a, shift so that 3 divides b; otherwise shift so that 3
    divides c. Returns (a, b, c); the root of the new form is the root of the
    old one minus k, which keeps the form equivalent.
    """
    a, b, c = form
    if a % 3 != 0:
        k = (-b * pow(2 * a, -1, 3)) % 3
    else:
        if b % 3 == 0:
            raise SelfCheckError(f"The form {form} has 3 dividing both a and b, so 3 divides D.")
        k = (-c * pow(b, -1, 3)) % 3
    shifted = (a, b + 2 * a * k, c + b * k + a * k * k)
    if not ((shifted[1] % 3 == 0 and shifted[0] % 3 != 0) or (shifted[0] % 3 == 0 and shifted[2] % 3 == 0)):
        raise SelfCheckError(f"The form {form} could not be normalized for gamma2.")
    return shifted


### Complex Numbers With Fixed Precision ###

class Precision:
    """Constants of one working precision: pi, its decimal context, and the
    smallest term that the series keep."""

    def __init__(self, digits):
        self.digits = digits
        self.context = decimal.Context(prec=digits + 10, Emax=decimal.MAX_EMAX, Emin=decimal.MIN_EMIN)
        self.negligible = decimal.Decimal(10) ** (-(digits + 8))
        with decimal.localcontext(self.context):
            self.pi = compute_pi(digits + 10)


def compute_pi(digits):
    """pi to digits decimal digits, from Machin's formula
    pi = 16 arctan(1/5) - 4 arctan(1/239), with exact integer arithmetic."""
    scale = 10 ** (digits + 10)

    def arctan_inverse(x):
        total = 0
        term = scale // x
        k = 0
        x_squared = x * x
        while term != 0:
            if k % 2 == 0:
                total += term // (2 * k + 1)
            else:
                total -= term // (2 * k + 1)
            term //= x_squared
            k += 1
        return total

    value = 16 * arctan_inverse(5) - 4 * arctan_inverse(239)
    return decimal.Decimal(value) / decimal.Decimal(scale)


def multiply(x, y):
    """The product of two complex numbers held as pairs of Decimals."""
    return (x[0] * y[0] - x[1] * y[1], x[0] * y[1] + x[1] * y[0])


def divide(x, y):
    """x / y for complex numbers held as pairs of Decimals."""
    norm = y[0] * y[0] + y[1] * y[1]
    return ((x[0] * y[0] + x[1] * y[1]) / norm, (x[1] * y[0] - x[0] * y[1]) / norm)


def power(x, exponent):
    """x^exponent for exponent >= 1."""
    result = None
    base = x
    while exponent > 0:
        if exponent & 1:
            result = base if result is None else multiply(result, base)
        exponent >>= 1
        if exponent:
            base = multiply(base, base)
    return result


def unit_circle_point(numerator, denominator, precision):
    """
    exp(2 pi i numerator / denominator), from the Taylor series of exp at a
    small angle followed by repeated squaring.
    """
    numerator %= denominator
    halvings = 20
    angle = 2 * precision.pi * numerator / denominator / (decimal.Decimal(2) ** halvings)
    cosine = decimal.Decimal(1)
    sine = decimal.Decimal(0)
    term = (decimal.Decimal(1), decimal.Decimal(0))
    k = 1
    while True:
        term = multiply(term, (decimal.Decimal(0), angle / k))
        if abs(term[0]) + abs(term[1]) < precision.negligible:
            break
        cosine += term[0]
        sine += term[1]
        k += 1
    point = (cosine, sine)
    for _ in range(halvings):
        point = multiply(point, point)
    return point


def euler_function(x, precision):
    """prod_{n >= 1} (1 - x^n), from Euler's pentagonal number series
    sum over all integers k of (-1)^k x^(k(3k - 1)/2), for |x| < 1."""
    total = (decimal.Decimal(1), decimal.Decimal(0))
    k = 1
    while True:
        first = power(x, k * (3 * k - 1) // 2)
        second = multiply(first, power(x, k))
        if abs(first[0]) + abs(first[1]) < precision.negligible:
            break
        sign = -1 if k % 2 == 1 else 1
        total = (total[0] + sign * (first[0] + second[0]), total[1] + sign * (first[1] + second[1]))
        k += 1
    return total


def invariant_parts(form, discriminant, precision):
    """
    For tau = (-b + sqrt(-|D|)) / (2a): w = exp(2 pi i tau / 3), q = w^3, and
    P = prod (1 + q^n) = prod (1 - q^(2n)) / prod (1 - q^n). With Weber's
    f2(tau)^24 = 4096 q P^24, j = (f2^24 + 16)^3 / f2^24 and
    gamma2 = (f2^24 + 16) / f2^8.
    """
    a, b, _ = form
    with decimal.localcontext(precision.context):
        imaginary = decimal.Decimal(discriminant).sqrt() / (2 * a)
        size = (-2 * precision.pi * imaginary / 3).exp()
        rotation = unit_circle_point(-b, 6 * a, precision)
        w = (size * rotation[0], size * rotation[1])
        q = power(w, 3)
        p_value = divide(euler_function(multiply(q, q), precision), euler_function(q, precision))
        return w, q, p_value


def j_value(form, discriminant, precision):
    """j at the root of a form: (256 q P^24 + 1)^3 / (q P^24)."""
    with decimal.localcontext(precision.context):
        _, q, p_value = invariant_parts(form, discriminant, precision)
        q_p24 = multiply(q, power(p_value, 24))
        numerator = (256 * q_p24[0] + 1, 256 * q_p24[1])
        return divide(power(numerator, 3), q_p24)


def gamma2_value(form, discriminant, precision):
    """gamma2 at the root of a form normalized by gamma2_form:
    (256 q P^24 + 1) / (w P^8)."""
    with decimal.localcontext(precision.context):
        w, q, p_value = invariant_parts(gamma2_form(form), discriminant, precision)
        p8 = power(p_value, 8)
        q_p24 = multiply(q, power(p8, 3))
        numerator = (256 * q_p24[0] + 1, 256 * q_p24[1])
        return divide(numerator, multiply(w, p8))


### Class Polynomials ###

def mahler_bound_bits(roots):
    """
    An upper bound, in bits, on every coefficient of prod (X - root):
    coefficient k is at most binomial(h, k) times the product of
    max(1, |root|) (Mahler). Two bits cover the error of the low-precision
    sizes.
    """
    total = decimal.Decimal(0)
    log_two = decimal.Decimal(2).ln()
    for real, imaginary in roots:
        size_squared = real * real + imaginary * imaginary
        if size_squared > 1:
            total += size_squared.ln() / (2 * log_two)
    h = len(roots)
    return math.ceil(float(total) + math.log2(math.comb(h, h // 2)) + 2)


def enge_bound_bits(discriminant):
    """The bound of A. Enge, "The complexity of class polynomial computation
    via floating point approximations", Math. Comp. 78 (2009), Theorem 1.2, on
    the height of the class polynomial for j, converted from natural
    logarithms to bits: c1 N log^2 N + c2 N log N + c3 N + c1 log N + c4 with
    N = sqrt(|D| / 3)."""
    n = math.sqrt(discriminant / 3)
    log_n = math.log(n)
    c1 = math.sqrt(3) * math.pi
    c2, c3, c4 = 18.587, 17.442, 11.594
    return (c1 * n * log_n * log_n + c2 * n * log_n + c3 * n + c1 * log_n + c4) / math.log(2)


def polynomial_from_roots(roots):
    """The coefficients of prod (X - root), lowest degree first, as complex
    pairs."""
    zero = decimal.Decimal(0)
    coefficients = [(decimal.Decimal(1), zero)]
    for root in roots:
        shifted = [(zero, zero)] + coefficients
        for index, coefficient in enumerate(coefficients):
            product = multiply(coefficient, root)
            shifted[index] = (shifted[index][0] - product[0], shifted[index][1] - product[1])
        coefficients = shifted
    return coefficients


def rounded_coefficients(coefficients):
    """The nearest integers to the coefficients, or None when one is not
    within 2^-INTEGRALITY_BITS of an integer."""
    tolerance = decimal.Decimal(2) ** (-INTEGRALITY_BITS)
    result = []
    for real, imaginary in coefficients:
        nearest = int(real.to_integral_value(rounding=decimal.ROUND_HALF_EVEN))
        if abs(real - nearest) > tolerance or abs(imaginary) > tolerance:
            return None
        result.append(nearest)
    return result


def class_polynomial(discriminant, forms, evaluate):
    """The integer coefficients, lowest degree first, of the polynomial whose
    roots are evaluate(form) for the forms, and the bound in bits used."""
    size_precision = Precision(SIZE_DIGITS)
    with decimal.localcontext(size_precision.context):
        estimates = [evaluate(form, discriminant, size_precision) for form in forms]
        bound_bits = mahler_bound_bits(estimates)
    bits = bound_bits + GUARD_BITS
    for _ in range(MAXIMUM_DOUBLINGS + 1):
        precision = Precision(math.ceil(bits * math.log10(2)) + 2)
        with decimal.localcontext(precision.context):
            roots = [evaluate(form, discriminant, precision) for form in forms]
            coefficients = rounded_coefficients(polynomial_from_roots(roots))
        if coefficients is not None:
            return coefficients, bound_bits
        bits *= 2
    raise SelfCheckError(
        f"The class polynomial of D = -{discriminant} has a coefficient that is not close to an integer at "
        f"{bits // 2} bits of precision."
    )


### Exact Checks ###

def polynomial_remainder(dividend, divisor):
    """The remainder of exact integer polynomial division by a monic divisor,
    lowest degree first."""
    remainder = list(dividend)
    degree = len(divisor) - 1
    for top in range(len(remainder) - 1, degree - 1, -1):
        factor = remainder[top]
        if factor:
            for index in range(degree + 1):
                remainder[top - degree + index] -= factor * divisor[index]
    return remainder[:degree]


def check_gamma2_divides_j(gamma2_coefficients, j_coefficients, discriminant):
    """Checks that H_gamma2(X) divides H_j(X^3) exactly."""
    cubed = [0] * (3 * (len(j_coefficients) - 1) + 1)
    for index, value in enumerate(j_coefficients):
        cubed[3 * index] = value
    if any(polynomial_remainder(cubed, gamma2_coefficients)):
        raise SelfCheckError(f"H_gamma2 does not divide H_j(X^3) for D = -{discriminant}.")


def passes_strong_test(n, base):
    """The strong probable-prime test of the odd n > 2 to one base."""
    base %= n
    if base == 0:
        return True
    odd = n - 1
    twos = 0
    while odd % 2 == 0:
        odd //= 2
        twos += 1
    value = pow(base, odd, n)
    if value in (1, n - 1):
        return True
    for _ in range(twos - 1):
        value = value * value % n
        if value == n - 1:
            return True
    return False


def is_prime_below_2_64(n):
    """Exact primality for n below 2^64."""
    if n < 2:
        return False
    for small in (2, 3, 5, 7, 11, 13):
        if n % small == 0:
            return n == small
    return all(passes_strong_test(n, base) for base in BASES_BELOW_2_64)


def split_primes(discriminant):
    """The first SPLIT_PRIME_COUNT primes p = (u^2 + |D| v^2) / 4 with v of 1
    or 2, for u falling from sqrt(4 * SPLIT_PRIME_TARGET). Such a p is the norm
    of a principal ideal, so the class polynomial splits into distinct linear
    factors modulo p. v = 2 is needed when |D| = 7 (mod 8), where v = 1 makes
    p even."""
    primes = []
    u = math.isqrt(4 * SPLIT_PRIME_TARGET)
    while len(primes) < SPLIT_PRIME_COUNT:
        for v in (1, 2):
            total = u * u + discriminant * v * v
            if total % 4 == 0 and is_prime_below_2_64(total // 4) and len(primes) < SPLIT_PRIME_COUNT:
                primes.append(total // 4)
        u -= 1
    return primes


def polynomial_multiply_modulo(x, y, modulus_polynomial, p):
    """x * y modulo the monic modulus_polynomial and p, lowest degree first."""
    product = [0] * (len(x) + len(y) - 1)
    for i, xi in enumerate(x):
        if xi:
            for j, yj in enumerate(y):
                product[i + j] = (product[i + j] + xi * yj) % p
    degree = len(modulus_polynomial) - 1
    for top in range(len(product) - 1, degree - 1, -1):
        factor = product[top]
        if factor:
            for index in range(degree + 1):
                product[top - degree + index] = (product[top - degree + index] - factor * modulus_polynomial[index]) % p
    result = product[:degree]
    return result + [0] * (degree - len(result))


def polynomial_gcd_degree(x, y, p):
    """The degree of gcd(x, y) modulo the prime p."""
    def trimmed(values):
        values = [value % p for value in values]
        while values and values[-1] == 0:
            values.pop()
        return values

    x = trimmed(x)
    y = trimmed(y)
    while y:
        inverse = pow(y[-1], -1, p)
        while len(x) >= len(y):
            factor = x[-1] * inverse % p
            shift = len(x) - len(y)
            for index, value in enumerate(y):
                x[shift + index] = (x[shift + index] - factor * value) % p
            x = trimmed(x)
        x, y = y, x
    return len(x) - 1


def check_distinct_roots(coefficients, discriminant):
    """Checks that the polynomial has h distinct roots modulo each split prime:
    gcd(H, X^p - X) has degree h."""
    h = len(coefficients) - 1
    for p in split_primes(discriminant):
        reduced = [value % p for value in coefficients]
        if h == 1:
            continue
        x_power = [0, 1] + [0] * (h - 2)
        result = [1] + [0] * (h - 1)
        exponent = p
        base = x_power
        while exponent:
            if exponent & 1:
                result = polynomial_multiply_modulo(result, base, reduced, p)
            exponent >>= 1
            if exponent:
                base = polynomial_multiply_modulo(base, base, reduced, p)
        result[1] = (result[1] - 1) % p
        if polynomial_gcd_degree(reduced, result, p) != h:
            raise SelfCheckError(f"The class polynomial of D = -{discriminant} does not have {h} roots modulo {p}.")


### Output ###

def coefficient_words(value):
    """The header word and the magnitude words of one coefficient: bit 63 of
    the header is the sign and the low bits the word count; the magnitude is
    least significant word first. Zero has no magnitude words."""
    magnitude = abs(value)
    words = []
    while magnitude:
        words.append(magnitude & ((1 << 64) - 1))
        magnitude >>= 64
    header = len(words) | ((1 << 63) if value < 0 else 0)
    return [header] + words


def format_source(table):
    """The text of src/class-polynomials.cpp for the computed table."""
    words = []
    index_lines = []
    for discriminant, class_number, invariant, coefficients in table:
        index_lines.append(f"    {{{discriminant}, {class_number}, ClassInvariant::{invariant}, {len(words)}}},")
        for value in reversed(coefficients[:-1]):
            words.extend(coefficient_words(value))
    word_lines = []
    for start in range(0, len(words), WORDS_PER_OUTPUT_LINE):
        chunk = words[start:start + WORDS_PER_OUTPUT_LINE]
        word_lines.append("    " + " ".join(f"0x{word:016x}u," for word in chunk))
    header = f"""/*
This file is part of Prime Capacitor
class-polynomials.cpp
Author(s): Gabriel Mongefranco
Created: {OUTPUT_CREATED}
Last Modified: {OUTPUT_LAST_MODIFIED}
Summary: The table of class polynomials for elliptic curve primality proving:
         one monic polynomial for every fundamental discriminant D < 0 with
         class number at most {MAXIMUM_CLASS_NUMBER}, in gamma2 when 3 does not divide D and
         in j otherwise. tools/generate-class-polynomials.py writes this file
         and checks it with its --check option. Do not edit it by hand.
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

#include "class-polynomials.hpp"

#include <cstddef>
#include <cstdint>

namespace prime_capacitor::detail {{
namespace {{

// The coefficients of every polynomial, in the order of the index below.
// Each polynomial lists its coefficients from degree h - 1 down to degree 0;
// the leading 1 is not stored. Each coefficient is a header word (bit 63 the
// sign, the low bits the number of magnitude words) followed by its magnitude,
// least significant word first.
const std::uint64_t coefficient_words[] = {{
"""
    middle = f"""}};

// One entry for each discriminant: |D|, h(D), the invariant, and the index of
// the first word of its polynomial. Ordered by h and then by |D|.
const ClassPolynomialEntry entries[] = {{
"""
    footer = f"""}};

static_assert(sizeof(entries) / sizeof(entries[0]) == class_polynomial_count,
              "the table must have one entry for each discriminant");

}} // namespace

const ClassPolynomialEntry* class_polynomial_entries() noexcept {{
    return entries;
}}

const std::uint64_t* class_polynomial_words() noexcept {{
    return coefficient_words;
}}

std::size_t class_polynomial_word_count() noexcept {{
    return sizeof(coefficient_words) / sizeof(coefficient_words[0]);
}}

}} // namespace prime_capacitor::detail
"""
    text = header + "\n".join(word_lines) + "\n" + middle + "\n".join(index_lines) + "\n" + footer
    return text.encode("utf-8"), len(words)


### Build ###

def build_table(report):
    """Computes and checks every class polynomial. Returns the table as a list
    of (|D|, h, invariant, coefficients lowest degree first)."""
    selected = select_discriminants()
    report(f"Found {len(selected):,} fundamental discriminants with class number at most {MAXIMUM_CLASS_NUMBER}.")
    table = []
    largest_bound = 0
    for class_number, discriminant, forms in selected:
        j_coefficients, j_bound = class_polynomial(discriminant, forms, j_value)
        if j_bound > enge_bound_bits(discriminant) + 1:
            raise SelfCheckError(f"The bound for D = -{discriminant} is above the bound of Enge's theorem.")
        if discriminant % 3 == 0:
            invariant = "j"
            coefficients, bound = j_coefficients, j_bound
        else:
            invariant = "gamma2"
            coefficients, bound = class_polynomial(discriminant, forms, gamma2_value)
            check_gamma2_divides_j(coefficients, j_coefficients, discriminant)
        if len(coefficients) != class_number + 1 or coefficients[-1] != 1:
            raise SelfCheckError(f"The class polynomial of D = -{discriminant} is not monic of degree {class_number}.")
        check_distinct_roots(coefficients, discriminant)
        largest_bound = max(largest_bound, bound)
        table.append((discriminant, class_number, invariant, coefficients))
    report(f"The largest coefficient bound was {largest_bound:,} bits.")
    return table


def parse_arguments(arguments):
    """Read the command line. Invalid arguments end the program with exit code 2."""
    parser = argparse.ArgumentParser(
        description=(
            "Build the table of class polynomials for elliptic curve primality proving and write it as a "
            "C++ source file."
        )
    )
    action = parser.add_mutually_exclusive_group()
    action.add_argument(
        "--output",
        metavar="PATH",
        type=Path,
        help=f"Write the table to PATH. The default is {DEFAULT_OUTPUT_PATH}.",
    )
    action.add_argument(
        "--check",
        metavar="PATH",
        type=Path,
        help="Write nothing. Build the table in memory, compare it with the file at PATH, and report any difference.",
    )
    return parser.parse_args(arguments)


def main(arguments=None):
    """Run the program and return its exit code."""
    ### Load Configuration ###
    options = parse_arguments(arguments)
    output_path = options.output if options.output is not None else DEFAULT_OUTPUT_PATH

    try:
        ### Validate Inputs ###
        if options.check is not None:
            if not options.check.is_file():
                raise InputError(f"Cannot check {options.check} because it is not a file. Correct the path and run again.")
        elif not output_path.parent.is_dir():
            raise InputError(
                f"Cannot write to {output_path} because the folder {output_path.parent} does not exist. "
                "Create the folder and run again."
            )

        ### Build the Table ###
        start = time.monotonic()
        table = build_table(print)
        content, word_count = format_source(table)
        print(f"The table has {word_count:,} words ({word_count * 8:,} bytes of coefficients).")
        print(f"Computing and checking took {time.monotonic() - start:.1f} seconds.")

        ### Compare or Save Results ###
        if options.check is not None:
            try:
                existing = options.check.read_bytes()
            except OSError as error:
                raise InputError(f"Could not read {options.check} ({error}).") from None
            if existing != content:
                raise InputError(
                    f"{options.check} does not match the table this script builds. "
                    "Run this script without --check to rebuild the file."
                )
            print(f"{options.check} matches the table this script builds.")
        else:
            try:
                output_path.write_bytes(content)
            except OSError as error:
                raise InputError(f"Could not write {output_path} ({error}).") from None
            print(f"Wrote {output_path}.")
    except InputError as error:
        print(f"Error: {error}", file=sys.stderr)
        return EXIT_FAILURE
    except SelfCheckError as error:
        print(f"Error: a self-check failed, so no file was written. {error}", file=sys.stderr)
        return EXIT_CHECK_FAILED
    return EXIT_SUCCESS


if __name__ == "__main__":
    sys.exit(main())
