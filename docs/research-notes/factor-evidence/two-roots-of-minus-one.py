# This file is part of Prime Capacitor
# two-roots-of-minus-one.py
# Author(s): Gabriel Mongefranco
# Created: 2026-12-27
# Last Modified: 2026-12-27
# Summary: Measures how often two primality-test bases give square roots of
#          minus one that split the number, under the rules the library's
#          own tests follow. The answer decides whether issue 89 is worth
#          building.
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

"""Measure the two-roots-of-minus-one split with exact Python integers.

Run it with ``python3 -I two-roots-of-minus-one.py``. It needs nothing but
the standard library and finishes in a few seconds.

The idea of issue 89: if two bases give square roots ``x`` and ``y`` of minus
one modulo ``N``, and ``x`` is neither ``y`` nor ``-y``, then ``N`` divides
``(x - y)(x + y)`` while dividing neither factor, so a greatest common
divisor splits ``N``.

What decides whether that is worth building is not whether it can happen but
how often it happens *to a number the library is actually testing*, under the
rules the library follows:

- A strong test passes through a square root of minus one only when it
  reaches minus one at a squaring step. A base that passes with the first
  power equal to 1 gives no root at all.
- The library tries base 2 by itself, and then the odd prime bases in groups
  the size of its arithmetic lanes: four with the scalar kernel, eight with
  the AVX-512 IFMA kernel. Every base in a group is computed, so a group that
  contains a failure still yields the roots of the bases beside it. The test
  stops after that group.
- The driver's worker runs only bases 2 and 3 on a part of its own.
"""

from math import gcd


def primes_up_to(limit):
    """The primes up to limit, by sieve."""
    sieve = [True] * (limit + 1)
    sieve[0] = sieve[1] = False
    for value in range(2, int(limit ** 0.5) + 1):
        if sieve[value]:
            for multiple in range(value * value, limit + 1, value):
                sieve[multiple] = False
    return [value for value, is_prime_value in enumerate(sieve) if is_prime_value]


PRIMES = primes_up_to(2000)


def is_prime(n):
    """A strong test to the first twelve prime bases, which is exact below 2^64."""
    if n < 2:
        return False
    for base in PRIMES[:12]:
        if n % base == 0:
            return n == base
    odd_part, twos = n - 1, 0
    while odd_part % 2 == 0:
        odd_part //= 2
        twos += 1
    for base in PRIMES[:12]:
        value = pow(base, odd_part, n)
        if value in (1, n - 1):
            continue
        for _ in range(twos - 1):
            value = value * value % n
            if value == n - 1:
                break
        else:
            return False
    return True


def strong_step(n, base):
    """Whether the strong test to this base passes, and the root of minus one
    it passes through, which is the value just before the one that is minus
    one. Returns no root when the test reaches 1 first or fails."""
    odd_part, twos = n - 1, 0
    while odd_part % 2 == 0:
        odd_part //= 2
        twos += 1
    value = pow(base, odd_part, n)
    if value == 1:
        return True, None
    previous = None
    for _ in range(twos):
        if value == n - 1:
            return True, previous
        previous = value
        value = value * value % n
    return False, None


def split_from_roots(n, lanes):
    """The divisor two inequivalent roots expose, or None. base 2 runs alone,
    then the odd prime bases run in groups of lanes."""
    kept = []

    def absorb(root):
        for other in kept:
            if root != other and root != n - other:
                common = gcd(root - other, n)
                if 1 < common < n:
                    return common
        kept.append(root)
        return None

    passed, root = strong_step(n, 2)
    if root is not None and root * root % n == n - 1:
        found = absorb(root)
        if found:
            return found
    if not passed:
        return None
    odd_bases = [base for base in PRIMES[1:] if base < n and gcd(base, n) == 1]
    for start in range(0, len(odd_bases), lanes):
        group = odd_bases[start:start + lanes]
        group_failed = False
        for base in group:
            passed, root = strong_step(n, base)
            if root is not None and root * root % n == n - 1:
                found = absorb(root)
                if found:
                    return found
            if not passed:
                group_failed = True
        if group_failed:
            return None
    return None


def split_from_bases_2_and_3(n):
    """The same with only the two bases the driver's worker runs on a part."""
    _, root_2 = strong_step(n, 2)
    _, root_3 = strong_step(n, 3)
    if root_2 is None or root_3 is None:
        return None
    if root_2 * root_2 % n != n - 1 or root_3 * root_3 % n != n - 1:
        return None
    if root_2 == root_3 or root_2 == n - root_3:
        return None
    common = gcd(root_2 - root_3, n)
    return common if 1 < common < n else None


# The strong pseudoprimes to base 2 below 500,000, from Pomerance, Selfridge
# and Wagstaff. These are the numbers that get past the library's first
# screen, so they are the population the later bases ever see.
STRONG_PSEUDOPRIMES_TO_2 = [
    2047, 3277, 4033, 4681, 8321, 15841, 29341, 42799, 49141, 52633, 65281,
    74665, 80581, 85489, 88357, 90751, 104653, 130561, 196093, 220729, 233017,
    252601, 253241, 256999, 271951, 280601, 314821, 357761, 390937, 458989,
    476971, 486737]


def chernick_carmichael_numbers(wanted):
    """Carmichael numbers (6m + 1)(12m + 1)(18m + 1). They pass the Fermat
    test to every base prime to them, which is the friendliest population
    this idea could be given."""
    found = []
    step = 1
    while len(found) < wanted and step < 4_000_000:
        first, second, third = 6 * step + 1, 12 * step + 1, 18 * step + 1
        if is_prime(first) and is_prime(second) and is_prime(third):
            found.append(first * second * third)
        step += 1
    return found


def main():
    carmichael = chernick_carmichael_numbers(60)
    print("Numbers that split, out of each population:")
    print()
    for name, population in (("strong pseudoprimes to base 2", STRONG_PSEUDOPRIMES_TO_2),
                             ("Carmichael numbers", carmichael)):
        pair_hits = sum(1 for n in population if split_from_bases_2_and_3(n))
        print(f"  {name} ({len(population)} numbers)")
        print(f"    bases 2 and 3, which the worker runs:      {pair_hits}")
        for lanes in (4, 8):
            hits = sum(1 for n in population if split_from_roots(n, lanes))
            print(f"    the bounded-base test, {lanes} bases a group: {hits}")
        print()

    # The only numbers for which the library ever keeps more than one root
    # are strong pseudoprimes to several bases at once. All of these are
    # below 2^64, where the 64-bit factor handles them before any of this.
    hard = [1373653, 25326001, 3215031751, 2152302898747, 3474749660383,
            341550071728321, 3825123056546413051]
    hits = [n for n in hard if split_from_roots(n, 4)]
    print(f"strong pseudoprimes to the first few prime bases ({len(hard)} numbers)")
    print(f"    the bounded-base test, 4 bases a group:    {len(hits)}")
    for n in hits:
        print(f"      {n} splits at {split_from_roots(n, 4)}")


if __name__ == "__main__":
    main()
