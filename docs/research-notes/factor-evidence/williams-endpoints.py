#!/usr/bin/env python3
# This file is part of Prime Capacitor
# williams-endpoints.py
# Author(s): Gabriel Mongefranco
# Created: 2026-12-07
# Last Modified: 2026-12-07
# Summary: Counts final stage-one splits for two sets of Williams p + 1 traces.
# Notes: See README file for documentation and full license information.
#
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

"""Print the Williams p + 1 endpoint census as TSV using only the standard library.

Run with Python 3.9 or later. The fixed inputs are distinct primes strictly between
100,000 and 1,000,000. Each prime pair counts once. A split means that at least one
trace yields a proper divisor at the final gcd for B = 100. Earlier checkpoints,
stage two, running time and the complete library factorization are outside this count.
"""

import csv
import math
import random
import sys
from collections import Counter

TRACES = ((2, 7), (6, 5), (3, 1), (6, 1))
STAGE_ONE_EXPONENT = math.lcm(*range(1, 101))
CURRENT_MASK = 0b0111
REPLACEMENT_MASK = 0b1011


def census_primes():
    """Return all primes in the open interval (100,000, 1,000,000) in order."""
    limit = 1_000_000
    prime = bytearray([1]) * limit
    prime[:2] = bytes(2)
    for divisor in range(2, math.isqrt(limit - 1) + 1):
        if prime[divisor]:
            for multiple in range(divisor * divisor, limit, divisor):
                prime[multiple] = 0
    return [n for n in range(100_001, limit, 2) if prime[n]]


def lucas_trace(trace, exponent, modulus):
    """Return V_exponent(trace, 1) modulo modulus by binary doubling."""
    # Start with V_0 = 2 and V_1 = trace. Each bit extends the index k
    # using V_(2k) = V_k² − 2 and V_(2k+1) = V_k V_(k+1) − trace.
    left, right = 2, trace
    for bit in bin(exponent)[2:]:
        middle = (left * right - trace) % modulus
        if bit == "0":
            left, right = (left * left - 2) % modulus, middle
        else:
            left, right = middle, (right * right - 2) % modulus
    return left


def endpoint_mask(prime):
    """Return one bit per trace whose final Lucas value equals 2 modulo prime."""
    mask = 0
    for index, (numerator, denominator) in enumerate(TRACES):
        trace = numerator * pow(denominator, -1, prime) % prime
        discriminant = (trace * trace - 4) % prime
        if discriminant == 0:
            raise ValueError("The census requires distinct roots modulo every prime.")
        # The roots are inverses. Their order divides p−1 in the prime field
        # and divides p+1 when Frobenius exchanges them in its quadratic extension.
        symbol = pow(discriminant, (prime - 1) // 2, prime)
        order_multiple = prime - 1 if symbol == 1 else prime + 1
        if lucas_trace(trace, STAGE_ONE_EXPONENT % order_multiple, prime) == 2:
            mask |= 1 << index
    return mask


def matrix_product(left, right, modulus):
    """Multiply two 2 by 2 matrices stored in row order, reducing each entry."""
    a, b, c, d = left
    e, f, g, h = right
    return ((a*e + b*g) % modulus, (a*f + b*h) % modulus,
            (c*e + d*g) % modulus, (c*f + d*h) % modulus)


def whole_product_gcd(modulus, numerator, denominator):
    """Evaluate the full exponent on the product via a matrix and return its gcd."""
    trace = numerator * pow(denominator, -1, modulus) % modulus
    # This determinant-one matrix has trace P. The trace of its M-th power
    # equals V_M(P, 1), including when arithmetic is modulo a composite.
    power = (trace, -1, 1, 0)
    accumulator = (1, 0, 0, 1)
    remaining = STAGE_ONE_EXPONENT
    while remaining:
        if remaining & 1:
            accumulator = matrix_product(accumulator, power, modulus)
        power = matrix_product(power, power, modulus)
        remaining //= 2
    return math.gcd(accumulator[0] + accumulator[3] - 2, modulus)


def check_whole_products(primes, masks):
    """Cross-check the local hits with 256 direct gcds on 64 seeded prime pairs."""
    rng = random.Random(41)
    for _ in range(64):
        p, q = rng.sample(primes, 2)
        for index, (numerator, denominator) in enumerate(TRACES):
            bit = 1 << index
            expected = (p if masks[p] & bit else 1) * (q if masks[q] & bit else 1)
            actual = whole_product_gcd(p * q, numerator, denominator)
            if expected != actual:
                raise ValueError(f"Endpoint mismatch for {p} times {q}, trace {numerator}/{denominator}.")


def matching_pairs(histogram, selection):
    """Count unordered distinct prime pairs with equal hit bits on the selected traces."""
    projected = Counter()
    for mask, count in histogram.items():
        projected[mask & selection] += count
    return sum(count * (count - 1) // 2 for count in projected.values())


def census_row(name, histogram):
    """Return one cohort's counts for the current traces and the replacement."""
    size = sum(histogram.values())
    pairs = size * (size - 1) // 2
    # A trace splits pq precisely when its hit bits for p and q differ.
    missed_current = matching_pairs(histogram, CURRENT_MASK)
    missed_replacement = matching_pairs(histogram, REPLACEMENT_MASK)
    missed_both = matching_pairs(histogram, CURRENT_MASK | REPLACEMENT_MASK)
    return (name, size, pairs, pairs - missed_current, pairs - missed_replacement,
            missed_replacement - missed_both, missed_current - missed_both)


def main():
    """Check all published totals and write one TSV row per named cohort."""
    primes = census_primes()
    masks = {p: endpoint_mask(p) for p in primes}
    check_whole_products(primes, masks)
    mod60 = [p for p in primes if p % 60 == 1]
    smooth_mod60 = [p for p in mod60 if STAGE_ONE_EXPONENT % (p + 1) == 0]
    cohorts = (
        ("all_primes", primes, (68_906, 2_373_983_965, 647_819_334, 653_333_298)),
        ("one_mod_60", mod60, (4_279, 9_152_781, 3_689_736, 3_977_001)),
        ("one_mod_60_p_plus_1_divides_M", smooth_mod60, (89, 3_916, 1_240, 2_520)),
    )
    rows = []
    for name, members, expected in cohorts:
        row = census_row(name, Counter(masks[p] for p in members))
        if row[1:5] != expected:
            raise ValueError(f"Census mismatch for {name}: expected {expected}, found {row[1:5]}.")
        rows.append(row)

    writer = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    writer.writerow(("cohort", "prime_count", "pair_count", "current_splits",
                     "replacement_splits", "lost_splits", "gained_splits"))
    writer.writerows(rows)


if __name__ == "__main__":
    main()
