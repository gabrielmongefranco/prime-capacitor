#!/usr/bin/env python3
"""
Summary: Builds the big-integer test vectors for the exact library: a CSV file
of integers from just below 2^64 up to 607 bits, with the expected answers for
"is prime", "previous prime", and "next prime". Every prime is proven with the
bounded-base test and confirmed by a strong Lucas test, and the primes of the
structured categories also carry a proof of a different kind. With
--proof-vectors it builds the smaller file of proof test vectors instead:
primes of 1,024 to 2,048 bits, each with a Pocklington certificate, and
composite numbers of 256 to 2,048 bits that are composite by construction.

This file is part of Prime Capacitor
generate-big-test-vectors.py

Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-02
Notes: See README file for documentation and full license information.

Usage:
    python3 tools/generate-big-test-vectors.py
    python3 tools/generate-big-test-vectors.py --output PATH
    python3 tools/generate-big-test-vectors.py --check PATH
    python3 tools/generate-big-test-vectors.py --skip-dataset-check
    python3 tools/generate-big-test-vectors.py --proof-vectors
    python3 tools/generate-big-test-vectors.py --proof-vectors --check PATH

Output file:
    Grain: one row per integer value. Values are unique.
    Columns:
        value           Decimal integer, 2^64 - 100 <= value < 2^640.
        isprime         1 when value is prime, 0 otherwise.
        previous-prime  Largest prime below value. Always present.
        next-prime      Smallest prime above value.
        category        Lowercase label that says why the row is included.
    Rows are ordered by category, in the order of CATEGORY_ORDER, and then by
    value. The file is ASCII text with LF line endings and no comments.

Output file with --proof-vectors (default data/test-vectors-proofs.csv):
    Grain: one row per integer value. Values are unique.
    Columns:
        value     Decimal integer of 256 to 2,048 bits.
        isprime   1 when value is prime, 0 otherwise.
        category  constructed-prime-large, strong-pseudoprime-large or
                  composite-large.
    The file has no previous-prime or next-prime columns, so no row needs a
    proof of a neighboring prime. Rows are ordered by category, in the order
    of PROOF_CATEGORY_ORDER, and then by value. ASCII text with LF line
    endings and no comments.

Exit codes:
    0  The file was written, or --check found no difference.
    1  A file could not be read or written, or --check found a difference.
    2  The command-line arguments were not valid.
    3  Two checks that must agree did not. No file was written.

This script needs only the Python 3 standard library and shares no code with
the C++ library. It uses about 50 MB of memory and takes about five minutes on
one processor core. Almost all of that time goes to the bounded-base test of
the largest primes. The proof test vectors take about two minutes on one
core; they never run the bounded-base test of this script, because a
2,048-bit prime would take hours.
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
import bisect
import csv
import math
import random
import sys
import time
from pathlib import Path

__author__ = "Gabriel Mongefranco"
__copyright__ = "Copyright (C) 2026 Gabriel Mongefranco"
__license__ = "GPLv3 or later"
__date__ = "2026-11-29"


### Configuration ###

REPOSITORY_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT_PATH = REPOSITORY_ROOT / "data" / "test-vectors-big.csv"
SMALL_VECTORS_PATH = REPOSITORY_ROOT / "data" / "test-vectors.csv"

CSV_HEADER = ("value", "isprime", "previous-prime", "next-prime", "category")
SMALL_VECTORS_HEADER = list(CSV_HEADER)

# Every value in the file lies in this range. The lower end leaves room for a
# few rows just below 2^64, so the change from 64-bit to big inputs is covered.
VALUE_MINIMUM = 2**64 - 100
VALUE_MAXIMUM_BITS = 640

# This script tries every prime base up to Bach's bound, 2 * ln(n)^2. With
# ln(n) replaced by bit_length(n) * ln(2), the limit is bits^2 * 2 * ln(2)^2.
# The constant 2 * ln(2)^2 = 0.9609060278... is rounded up to 9 decimal places
# and applied in integers. The C++ library uses ln(n)^2 from 3,000 up and
# Bach's bound below 3,000, so this limit is never below the library's, and
# the script tries every base that the library tries.
BOUND_NUMERATOR = 960_906_028
BOUND_DENOMINATOR = 10**9

# The sieve supplies the bases of the bounded-base test, and it proves the
# smallest primes at the bottom of each Pocklington certificate. It must reach
# the base limit for VALUE_MAXIMUM_BITS, which is 393,587.
SIEVE_LIMIT = 2**22

# A common factor with the product of the primes below this number proves
# that a candidate is composite before any Miller-Rabin round is spent on it.
SMALL_FACTOR_LIMIT = 2_000

# The bounded-base test is compared with the sieve for every integer from
# SELF_CHECK_FIRST up to SELF_CHECK_LIMIT. Below 64 the base limit is not
# smaller than n, so the test does not apply there.
SELF_CHECK_FIRST = 64
SELF_CHECK_LIMIT = 100_000

# The strong Lucas test must reject every base-2 strong pseudoprime below this
# number. They are found with the sieve.
LUCAS_PSEUDOPRIME_SEARCH_LIMIT = 1_000_000

# Mersenne numbers 2^p - 1 with p below this number are compared between the
# Lucas-Lehmer test and the bounded-base test before any row is computed.
LUCAS_LEHMER_SELF_CHECK_LIMIT = 64

# Seed for the pseudo-random rows. Changing it changes the output file.
RANDOM_SEED = 20261129

BOUNDARY_CENTER = 2**64
BOUNDARY_RADIUS = 64

POWER_OF_TWO_EXPONENTS = (65, 80, 96, 100, 127, 128, 160, 192, 200, 255, 256, 257, 320, 384, 512)

# 2^67 - 1 and 2^257 - 1 are composite. The other exponents give primes.
MERSENNE_EXPONENTS = (67, 89, 107, 127, 257, 521, 607)
MERSENNE_NEIGHBOR_EXPONENTS = (89, 127)
# Frank Nelson Cole's factorization of 2^67 - 1, multiplied back before use.
MERSENNE_67_FACTORS = (193_707_721, 761_838_257_287)

# Bit lengths of the primes built with a Pocklington certificate. They stop
# at 384 bits, because each row also needs the previous and next prime, and
# the bounded-base test of one 512-bit prime takes about ten seconds. The
# powers-of-two and random-prime categories hold 512-bit primes.
POCKLINGTON_PRIME_BITS = (
    65, 66, 67, 68, 70, 72, 76, 80, 88, 96,
    100, 104, 112, 120, 126, 128, 129, 136, 144, 160,
    176, 192, 200, 224, 240, 255, 256, 257, 320, 384,
)
# Bit lengths of the primes of the form k * 2^m + 1 proven with Proth's theorem.
PROTH_PRIME_BITS = (65, 72, 81, 96, 110, 127, 128, 150, 192, 256)
# Proth primes use an odd k with this many bits, and 2^m makes up the rest.
PROTH_MULTIPLIER_BITS = 24

# Each semiprime is the product of two primes with these bit lengths. A pair
# with equal lengths and the word "square" gives p^2 for one prime p.
SEMIPRIME_FACTOR_BITS = (
    (33, 33), (36, 36), (40, 40), (48, 48), (56, 56), (64, 64), (72, 72), (80, 80),
    (96, 96), (112, 112), (128, 128), (160, 160), (224, 224),
    (20, 46), (24, 48), (16, 64), (30, 60), (32, 64), (24, 80), (20, 100),
    (32, 96), (40, 88), (48, 96), (64, 96), (17, 128), (64, 128), (32, 160),
    (96, 128), (100, 100), (32, 192), (64, 192), (24, 232),
)
SEMIPRIME_SQUARE_BITS = (33, 40, 50, 64, 65, 80, 100, 128)

# Chernick's Carmichael numbers (6k + 1)(12k + 1)(18k + 1): the first few above
# 2^64, then the first one above each larger power of two.
CHERNICK_COUNT_ABOVE_64_BITS = 6
CHERNICK_LARGER_EXPONENTS = (96, 128, 160, 192)

# Strong pseudoprimes built from three primes p1, p2 = k2 * (p1 - 1) + 1 and
# p3 = k3 * (p1 - 1) + 1. Each entry is (largest base, k2, k3). The result is
# a strong pseudoprime to every prime base up to the largest base.
MULTI_BASE_PSEUDOPRIME_SETTINGS = ((37, 41, 53), (53, 61, 73), (71, 73, 89))
MULTI_BASE_SEARCH_LIMIT = 200_000
# Strong pseudoprimes to base 2 of the forms (k + 1)(2k + 1) and Chernick's
# form, the first ones above 2^64.
TWO_FACTOR_PSEUDOPRIME_COUNT = 3
CHERNICK_PSEUDOPRIME_COUNT = 2
# The smallest strong pseudoprimes to the first 12 and the first 13 prime
# bases (Sorenson and Webster, "Strong pseudoprimes to twelve prime bases",
# Mathematics of Computation, 2017). Each entry is (number, prime factors,
# largest base it passes, first base it fails). Every part is checked.
KNOWN_STRONG_PSEUDOPRIMES = (
    (318_665_857_834_031_151_167_461, (399_165_290_221, 798_330_580_441), 37, 41),
    (3_317_044_064_679_887_385_961_981, (1_287_836_182_261, 2_575_672_364_521), 41, 43),
)
# Factors of strong pseudoprimes below this number also get a Pocklington
# certificate, because their n - 1 is small enough to factor quickly.
PSEUDOPRIME_FACTOR_CERTIFICATE_LIMIT = 2**64

# Pseudo-random integers: (bit length, how many). The largest sizes have
# fewer values, because the previous and next prime of each one must be
# proven with the bounded-base test.
RANDOM_BIT_LENGTHS = (
    (65, 8), (66, 8), (72, 8), (80, 8), (96, 8), (112, 8), (128, 8), (160, 8),
    (192, 8), (224, 8), (256, 8), (320, 1), (384, 1), (448, 1), (512, 1),
)
# Pseudo-random primes: (bit length, how many). Each needs three proofs.
RANDOM_PRIME_BIT_LENGTHS = (
    (65, 3), (72, 3), (96, 3), (128, 3), (192, 3), (256, 3), (384, 1), (512, 1),
)

# The order of the categories in the file. A value that fits several
# categories is listed once, under the first of them.
CATEGORY_ORDER = (
    "boundary-64-bit",
    "powers-of-two",
    "mersenne",
    "constructed-prime",
    "semiprime",
    "carmichael",
    "strong-pseudoprime",
    "random",
    "random-prime",
)

# Settings for building and checking Pocklington certificates.
CERTIFICATE_BASE_LIMIT = 1_000
CERTIFICATE_SEARCH_LIMIT = 1_000_000
RHO_BATCH_SIZE = 128
RHO_INCREMENT_LIMIT = 50

### Proof Test Vectors ###

DEFAULT_PROOF_OUTPUT_PATH = REPOSITORY_ROOT / "data" / "test-vectors-proofs.csv"
PROOF_CSV_HEADER = ("value", "isprime", "category")

# Seed for the proof test vectors. Changing it changes the output file.
PROOF_RANDOM_SEED = 20261202

# Bit lengths of the primes built with a Pocklington certificate.
PROOF_PRIME_BITS = (1024, 1280, 1536, 1792, 2048)

# Bit lengths of the composite numbers p * (2p - 1) that pass the strong test
# to base 2. The rows of 256, 512 and 768 bits are the composite inputs of the
# benchmark for those sizes; the others are the large test cases.
PROOF_PSEUDOPRIME_BITS = (256, 512, 768, 1024, 1280, 1536, 1792, 2048)

# Each composite-large row is the product of two constructed primes with these
# bit lengths.
PROOF_PRODUCT_FACTOR_BITS = ((512, 512), (1024, 1024))

# The most values of p that the search for one p * (2p - 1) tries.
PROOF_PSEUDOPRIME_SEARCH_LIMIT = 10_000_000

PROOF_CATEGORY_ORDER = (
    "constructed-prime-large",
    "strong-pseudoprime-large",
    "composite-large",
)

EXIT_OK = 0
EXIT_FAILURE = 1
EXIT_DISAGREEMENT = 3


class InputError(Exception):
    """A file could not be read or written, or its content was not valid."""


class DisagreementError(Exception):
    """Two checks that must agree did not, so no result can be trusted."""


def report_progress(message):
    """Write one progress line to standard error, so standard output stays short."""
    print(message, file=sys.stderr, flush=True)


def plural(count, singular):
    """Return the count with its noun, such as "1 row" or "2,345 rows"."""
    return f"{count:,} {singular}" if count == 1 else f"{count:,} {singular}s"


def random_below(rng, limit):
    """Return a pseudo-random integer from 0 to limit - 1.

    Uses only getrandbits, whose output for a given seed has not changed
    between Python versions, so the file stays the same on every version.
    """
    if limit < 1:
        raise ValueError("The limit must be 1 or more.")
    bits = limit.bit_length()
    while True:
        value = rng.getrandbits(bits)
        if value < limit:
            return value


def random_integer_with_bits(rng, bits):
    """Return a pseudo-random integer whose binary form has exactly this many bits."""
    return (1 << (bits - 1)) | rng.getrandbits(bits - 1)


### Sieve of Eratosthenes ###


def build_sieve(limit):
    """Return a bytearray where entry n is 1 when n is prime, for 0 <= n < limit."""
    flags = bytearray([1]) * limit
    flags[0:2] = bytes(min(limit, 2))
    for p in range(2, math.isqrt(max(limit - 1, 0)) + 1):
        if flags[p]:
            flags[p * p :: p] = bytes(len(range(p * p, limit, p)))
    return flags


### Miller-Rabin Test ###


def is_strong_probable_prime(n, base):
    """Run one round of the strong probable prime test.

    Parameters:
        n: an odd integer greater than 2.
        base: an integer from 2 to n - 2.

    Returns True when n passes the test for this base. A prime always passes,
    so a failed round proves that n is composite. A composite number that
    passes is called a strong pseudoprime to the base.
    """
    odd_part = n - 1
    twos = (odd_part & -odd_part).bit_length() - 1
    odd_part >>= twos
    x = pow(base, odd_part, n)
    if x == 1 or x == n - 1:
        return True
    for _ in range(twos - 1):
        x = x * x % n
        if x == n - 1:
            return True
    return False


def bounded_base_limit(n):
    """Return the largest base that this script tries for n: Bach's bound.

    The limit is floor(bits^2 * 960906028 / 10^9), where bits is the bit length
    of n. It is at least 2 * ln(n)^2, because bits * ln(2) is at least ln(n).
    It is never below the limit of the C++ library, which is ln(n)^2 from
    3,000 up and Bach's bound below 3,000.
    """
    bits = n.bit_length()
    return bits * bits * BOUND_NUMERATOR // BOUND_DENOMINATOR


### Strong Lucas Test ###


def jacobi_symbol(a, n):
    """Return the Jacobi symbol (a/n) for an odd positive integer n."""
    a %= n
    result = 1
    while a:
        while a % 2 == 0:
            a //= 2
            if n % 8 in (3, 5):
                result = -result
        a, n = n, a
        if a % 4 == 3 and n % 4 == 3:
            result = -result
        a %= n
    return result if n == 1 else 0


def is_strong_lucas_probable_prime(n):
    """Run the strong Lucas probable prime test with Selfridge's parameters.

    Parameters:
        n: an odd integer greater than 2.

    Returns True when n passes. Every odd prime passes. The test works with
    Lucas sequences and not with powers of a base, so a mistake in the
    Miller-Rabin code would not repeat itself here.
    """
    root = math.isqrt(n)
    if root * root == n:
        return False

    # Selfridge's method: take the first D in 5, -7, 9, -11, ... whose Jacobi
    # symbol (D/n) is -1, then use P = 1 and Q = (1 - D) / 4.
    discriminant = 5
    while True:
        common = math.gcd(abs(discriminant), n)
        if 1 < common < n:
            return False
        if common == 1 and jacobi_symbol(discriminant, n) == -1:
            break
        discriminant = -(discriminant + 2) if discriminant > 0 else -(discriminant - 2)
    q_parameter = (1 - discriminant) // 4

    odd_part = n + 1
    twos = (odd_part & -odd_part).bit_length() - 1
    odd_part >>= twos

    # u and v hold the Lucas numbers U_k and V_k modulo n, and q_power holds
    # Q^k. The loop reads the bits of odd_part from the top, doubling k at
    # each bit and adding 1 to k when the bit is set.
    u, v, q_power = 1, 1, q_parameter % n
    for bit in bin(odd_part)[3:]:
        u = u * v % n
        v = (v * v - 2 * q_power) % n
        q_power = q_power * q_power % n
        if bit == "1":
            next_u = u + v
            next_v = discriminant * u + v
            # Dividing by 2 modulo an odd n: add n first when the number is odd.
            if next_u % 2:
                next_u += n
            if next_v % 2:
                next_v += n
            u = (next_u // 2) % n
            v = (next_v // 2) % n
            q_power = q_power * q_parameter % n

    if u == 0 or v == 0:
        return True
    for _ in range(twos - 1):
        v = (v * v - 2 * q_power) % n
        q_power = q_power * q_power % n
        if v == 0:
            return True
    return False


def is_baillie_psw_probable_prime(n):
    """Return True when the odd integer n > 2 passes the Baillie-PSW test.

    The test is a base-2 strong test followed by a strong Lucas test. No
    composite number is known to pass it, but that is not proven, so this
    script uses it only as a second opinion.
    """
    return is_strong_probable_prime(n, 2) and is_strong_lucas_probable_prime(n)


### Bounded-Base Prover ###


class Prover:
    """Decides primality with proofs and keeps the evidence for each number.

    A number is recorded as prime only when it passes the Miller-Rabin test for
    every prime base up to bounded_base_limit(n) and also passes the strong
    Lucas test. A number is recorded as composite only with a proof: a prime
    factor below SMALL_FACTOR_LIMIT, or a base for which the Miller-Rabin test
    fails. Results are cached, so each number is tested once.
    """

    def __init__(self, sieve):
        """Prepare the list of bases and the product of the small primes.

        Parameters:
            sieve: the bytearray from build_sieve. It must reach the base limit
                for VALUE_MAXIMUM_BITS.
        """
        self.sieve = sieve
        self.base_primes = [p for p in range(2, len(sieve)) if sieve[p]]
        self.small_primes = [p for p in range(2, SMALL_FACTOR_LIMIT) if sieve[p]]
        self.small_prime_product = math.prod(self.small_primes)
        # n -> number of bases tested, for primes.
        self.primes = {}
        # n -> ("factor", p) or ("base", a), for composite numbers.
        self.composites = {}
        self.bases_tested = 0

    def bases_for(self, n):
        """Return the prime bases the bounded-base test uses for n, in ascending order."""
        limit = bounded_base_limit(n)
        if limit >= len(self.sieve):
            raise DisagreementError(f"The sieve is too small for the bounded-base test of {n}.")
        return self.base_primes[: bisect.bisect_right(self.base_primes, limit)]

    def small_factor(self, n):
        """Return the smallest prime below SMALL_FACTOR_LIMIT that divides n, or None."""
        if math.gcd(n, self.small_prime_product) == 1:
            return None
        for p in self.small_primes:
            if n % p == 0:
                return p
        raise DisagreementError(f"A common factor of {n} with the small primes could not be found.")

    def is_prime(self, n):
        """Return True when n is proven prime, and False when n is proven composite.

        Parameters:
            n: an integer greater than SMALL_FACTOR_LIMIT and greater than the
                base limit for its size.

        Raises DisagreementError when the bounded-base test and the strong
        Lucas test disagree.
        """
        if n in self.primes:
            return True
        if n in self.composites:
            return False
        if n <= SMALL_FACTOR_LIMIT:
            raise DisagreementError(f"{n} is too small for this primality test.")

        factor = self.small_factor(n)
        if factor is not None:
            # n is larger than every small prime, so the factor is a proper one.
            self.composites[n] = ("factor", factor)
            return False

        bases = self.bases_for(n)
        if bases[-1] >= n - 1:
            raise DisagreementError(f"{n} is too small for the bounded-base test.")
        for base in bases:
            if not is_strong_probable_prime(n, base):
                self.composites[n] = ("base", base)
                if base != 2 and is_strong_lucas_probable_prime(n):
                    # n would pass the Baillie-PSW test, yet a failed base
                    # proves it composite.
                    raise DisagreementError(
                        f"{n} fails the Miller-Rabin test for base {base}, but it passes the "
                        "Baillie-PSW test."
                    )
                return False

        self.bases_tested += len(bases)
        if not is_strong_lucas_probable_prime(n):
            raise DisagreementError(
                f"{n} passes the bounded-base test, but the strong Lucas test rejects it."
            )
        self.primes[n] = len(bases)
        return True

    def is_composite_quickly(self, n):
        """Return True when a small factor or the base-2 round proves n composite.

        This is a cheap filter for searches. False means only that the cheap
        checks did not settle the question.
        """
        if n in self.composites:
            return True
        if self.small_factor(n) is not None:
            return True
        return not is_strong_probable_prime(n, 2)

    def next_prime(self, n):
        """Return the smallest prime greater than n.

        Every integer between n and the result is proven composite by is_prime.
        """
        candidate = n + 1
        while not self.is_prime(candidate):
            candidate += 1
        return candidate

    def previous_prime(self, n):
        """Return the largest prime less than n.

        Every integer between the result and n is proven composite by is_prime.
        """
        candidate = n - 1
        while not self.is_prime(candidate):
            candidate -= 1
        return candidate

    def strong_bases_passed(self, n):
        """Return how many prime bases in a row, starting at 2, n passes.

        Parameters:
            n: an odd composite number with a recorded failing base.
        """
        count = 0
        for base in self.base_primes:
            if not is_strong_probable_prime(n, base):
                return count
            count += 1
        raise DisagreementError(f"{n} passes the Miller-Rabin test for every base in the sieve.")


### Lucas-Lehmer Test ###


def lucas_lehmer(exponent):
    """Return True when 2^exponent - 1 is prime, for an odd prime exponent.

    Lucas-Lehmer test: with s = 4 and s -> s^2 - 2 modulo M = 2^p - 1 repeated
    p - 2 times, M is prime if and only if the final s is 0. This is a proof in
    both directions and shares no code with the Miller-Rabin test.
    """
    mersenne = (1 << exponent) - 1
    s = 4
    for _ in range(exponent - 2):
        s = (s * s - 2) % mersenne
    return s == 0


### Pocklington and Proth Certificates ###


def multiplicity(value, prime):
    """Return the largest power of prime that divides value."""
    power = 1
    while value % (power * prime) == 0:
        power *= prime
    return power


def verify_pocklington(n, certificates, sieve, verified):
    """Return True when the stored certificate proves that n is prime.

    Parameters:
        n: the integer to check.
        certificates: a dict from n to a tuple of (q, a) pairs.
        sieve: the bytearray from build_sieve. Values below its limit are
            decided by the sieve.
        verified: a set of integers already verified. Verified ones are added.

    Pocklington's theorem: let F be the product of the full powers of distinct
    primes q that divide n - 1. If for each q some base a has a^(n-1) = 1
    modulo n and gcd(a^((n-1)/q) - 1, n) = 1, then every prime factor of n is
    1 more than a multiple of F. When F^2 > n, n is therefore prime. Each q is
    checked the same way, down to primes below the sieve limit.
    """
    if n < len(sieve):
        return sieve[n] == 1
    if n in verified:
        return True
    steps = certificates.get(n)
    if not steps:
        return False
    divisors = [q for q, _base in steps]
    if len(set(divisors)) != len(divisors):
        return False
    factored_part = 1
    for q, base in steps:
        if q < 2 or (n - 1) % q:
            return False
        if not verify_pocklington(q, certificates, sieve, verified):
            return False
        if pow(base, n - 1, n) != 1:
            return False
        if math.gcd(pow(base, (n - 1) // q, n) - 1, n) != 1:
            return False
        factored_part *= multiplicity(n - 1, q)
    if factored_part * factored_part <= n:
        return False
    verified.add(n)
    return True


def verify_proth(n, multiplier, exponent, base):
    """Return True when Proth's theorem proves that n = multiplier * 2^exponent + 1 is prime.

    Proth's theorem: when the multiplier is odd and less than 2^exponent, n is
    prime if some base a has a^((n-1)/2) = -1 modulo n.
    """
    return (
        multiplier % 2 == 1
        and multiplier < (1 << exponent)
        and n == (multiplier << exponent) + 1
        and pow(base, (n - 1) // 2, n) == n - 1
    )


def find_factor(n):
    """Return a factor of n that is greater than 1 and less than n.

    Parameters:
        n: an odd composite integer.

    Uses Pollard's rho method with a fixed starting point, so the result is the
    same on every run. Raises DisagreementError when no factor is found.
    """
    root = math.isqrt(n)
    if root * root == n:
        return root
    for increment in range(1, RHO_INCREMENT_LIMIT):
        slow = fast = 2
        divisor = 1
        while divisor == 1:
            saved_slow, saved_fast = slow, fast
            product = 1
            # One greatest-common-divisor call covers a whole batch of steps.
            for _ in range(RHO_BATCH_SIZE):
                slow = (slow * slow + increment) % n
                fast = (fast * fast + increment) % n
                fast = (fast * fast + increment) % n
                product = product * (slow - fast) % n
            divisor = math.gcd(product, n)
        if divisor == n:
            # Every prime factor of n turned up within this batch. Repeat the
            # batch one step at a time to separate them.
            slow, fast = saved_slow, saved_fast
            divisor = 1
            while divisor == 1:
                slow = (slow * slow + increment) % n
                fast = (fast * fast + increment) % n
                fast = (fast * fast + increment) % n
                divisor = math.gcd(slow - fast, n)
        if divisor != n:
            return divisor
    raise DisagreementError(f"Could not find a factor of {n}, which was shown to be composite.")


def factorize(n, prover):
    """Return the prime factors of n in ascending order, with repeats.

    Parameters:
        n: an integer of 1 or more.
        prover: the Prover, which decides whether each large part is prime.
    """
    factors = []
    remaining = n
    for p in prover.small_primes:
        while remaining % p == 0:
            factors.append(p)
            remaining //= p
    pending = [remaining] if remaining > 1 else []
    while pending:
        part = pending.pop()
        # A part with no prime factor below the small-factor limit, and below
        # the square of that limit, cannot be a product of two factors.
        if part < SMALL_FACTOR_LIMIT**2 or prover.is_prime(part):
            factors.append(part)
        else:
            divisor = find_factor(part)
            pending.append(divisor)
            pending.append(part // divisor)
    factors.sort()
    return factors


def find_pocklington_base(n, q):
    """Return a base a with a^(n-1) = 1 and gcd(a^((n-1)/q) - 1, n) = 1 modulo n.

    Returns None when a base proves n composite or no base below
    CERTIFICATE_BASE_LIMIT works.
    """
    for base in range(2, CERTIFICATE_BASE_LIMIT):
        if pow(base, n - 1, n) != 1:
            # Fermat's little theorem: this cannot happen when n is prime.
            return None
        common = math.gcd(pow(base, (n - 1) // q, n) - 1, n)
        if common == 1:
            return base
        if common != n:
            return None
    return None


def certify_by_factoring(n, prover, certificates):
    """Store a Pocklington certificate for the prime n by factoring n - 1 completely.

    Parameters:
        n: a prime whose n - 1 is easy to factor, such as a factor of a
            Chernick number.
        prover: the Prover.
        certificates: the dict of certificates, which is updated.

    Each prime factor of n - 1 above the sieve limit is certified the same way.
    Raises DisagreementError when no certificate can be built.
    """
    if n < len(prover.sieve) or n in certificates:
        return
    factors = factorize(n - 1, prover)
    if math.prod(factors) != n - 1:
        raise DisagreementError(f"The factors found for {n - 1} do not multiply back to it.")
    steps = []
    for q in sorted(set(factors)):
        certify_by_factoring(q, prover, certificates)
        base = find_pocklington_base(n, q)
        if base is None:
            raise DisagreementError(f"Could not build a Pocklington certificate for {n}.")
        steps.append((q, base))
    certificates[n] = tuple(steps)


def construct_pocklington_prime(rng, bits, prover, certificates):
    """Build a prime with exactly this many bits, together with its certificate.

    Parameters:
        rng: the random.Random generator.
        bits: the bit length of the result, at least 2.
        prover: the Prover, whose sieve supplies primes below its limit.
        certificates: the dict of certificates, which is updated.

    Below the sieve limit the prime is drawn from the sieve. Above it, a prime q
    of about half the size is built first, then n = 2 * R * q + 1 is tried for
    random R with q^2 > n until one base a meets Pocklington's conditions for q.
    A failed condition proves that a candidate is composite.
    """
    sieve = prover.sieve
    if (1 << bits) <= len(sieve):
        low = 1 << (bits - 1)
        while True:
            candidate = low + random_below(rng, low)
            if sieve[candidate]:
                return candidate

    q = construct_pocklington_prime(rng, bits // 2 + 2, prover, certificates)
    # n = 2Rq + 1 must have exactly `bits` bits, and q^2 > n must hold.
    lowest_r = -(-((1 << (bits - 1)) - 1) // (2 * q))
    highest_r = min(((1 << bits) - 2) // (2 * q), (q * q - 2) // (2 * q))
    if highest_r < lowest_r:
        raise DisagreementError(f"There is no room for a {bits}-bit prime built from {q}.")
    for _ in range(CERTIFICATE_SEARCH_LIMIT):
        r = lowest_r + random_below(rng, highest_r - lowest_r + 1)
        n = 2 * r * q + 1
        if prover.is_composite_quickly(n):
            continue
        base = find_pocklington_base(n, q)
        if base is not None:
            certificates[n] = ((q, base),)
            return n
    raise DisagreementError(f"Could not build a {bits}-bit prime with a Pocklington certificate.")


def construct_proth_prime(rng, bits, prover):
    """Build a prime k * 2^m + 1 with exactly this many bits.

    Returns (prime, k, m, base), where the base satisfies Proth's theorem. The
    odd multiplier k has PROTH_MULTIPLIER_BITS bits and is tried from a random
    starting point upward. A base with Jacobi symbol -1 decides each candidate:
    for a prime n, a^((n-1)/2) must then be -1 modulo n, so any other result
    proves n composite.
    """
    exponent = bits - PROTH_MULTIPLIER_BITS
    if exponent <= PROTH_MULTIPLIER_BITS:
        raise DisagreementError(f"A {bits}-bit Proth prime needs more bits than the multiplier.")
    multiplier = random_integer_with_bits(rng, PROTH_MULTIPLIER_BITS) | 1
    while multiplier.bit_length() == PROTH_MULTIPLIER_BITS:
        n = (multiplier << exponent) + 1
        if not prover.is_composite_quickly(n):
            # A perfect square has no base with Jacobi symbol -1, and is skipped.
            base = next((a for a in prover.small_primes if jacobi_symbol(a, n) == -1), None)
            if base is not None and pow(base, (n - 1) // 2, n) == n - 1:
                return n, multiplier, exponent, base
        multiplier += 2
    raise DisagreementError(f"Could not find a {bits}-bit Proth prime.")


### Values for Each Category ###


def boundary_values():
    """Return every integer within BOUNDARY_RADIUS of 2^64."""
    return set(range(BOUNDARY_CENTER - BOUNDARY_RADIUS, BOUNDARY_CENTER + BOUNDARY_RADIUS + 1))


def power_of_two_values(prover):
    """Return 2^k - 1, 2^k, 2^k + 1, and the nearest primes below and above 2^k."""
    values = set()
    for exponent in POWER_OF_TWO_EXPONENTS:
        power = 1 << exponent
        values.update((power - 1, power, power + 1))
        values.add(prover.previous_prime(power))
        values.add(prover.next_prime(power))
    return values


def mersenne_values(prover):
    """Return 2^p - 1 for each listed exponent, and the neighbors of some of them.

    Returns (values, results), where results maps each exponent to the outcome
    of the Lucas-Lehmer test.
    """
    values = set()
    results = {}
    for exponent in MERSENNE_EXPONENTS:
        if not prover.sieve[exponent]:
            raise DisagreementError(f"The Mersenne exponent {exponent} is not prime.")
        values.add((1 << exponent) - 1)
        results[exponent] = lucas_lehmer(exponent)
    for exponent in MERSENNE_NEIGHBOR_EXPONENTS:
        mersenne = (1 << exponent) - 1
        values.add(prover.previous_prime(mersenne))
        values.add(prover.next_prime(mersenne))
    return values, results


def constructed_prime_values(rng, prover, certificates):
    """Return the primes built with Pocklington certificates and with Proth's theorem.

    Returns (values, proth_proofs), where proth_proofs maps each Proth prime to
    (k, m, base).
    """
    values = set()
    for bits in POCKLINGTON_PRIME_BITS:
        values.add(construct_pocklington_prime(rng, bits, prover, certificates))
    proth_proofs = {}
    for bits in PROTH_PRIME_BITS:
        prime, multiplier, exponent, base = construct_proth_prime(rng, bits, prover)
        proth_proofs[prime] = (multiplier, exponent, base)
        values.add(prime)
    return values, proth_proofs


def semiprime_values(rng, prover, certificates):
    """Return products of two primes built with Pocklington certificates.

    Returns a dict from each product to its two factors.
    """
    products = {}
    for first_bits, second_bits in SEMIPRIME_FACTOR_BITS:
        while True:
            p = construct_pocklington_prime(rng, first_bits, prover, certificates)
            q = construct_pocklington_prime(rng, second_bits, prover, certificates)
            if p != q:
                break
        products[p * q] = (p, q)
    for bits in SEMIPRIME_SQUARE_BITS:
        p = construct_pocklington_prime(rng, bits, prover, certificates)
        products[p * p] = (p, p)
    return products


def chernick_factors(k):
    """Return the three factors 6k + 1, 12k + 1, and 18k + 1 of Chernick's form."""
    return (6 * k + 1, 12 * k + 1, 18 * k + 1)


def first_chernick_k_at_or_above(limit):
    """Return the smallest k whose Chernick product (6k+1)(12k+1)(18k+1) is at least limit."""
    # The product is about 1296 * k^3, so start just below the cube root.
    k = max(1, int((limit / 1296) ** (1 / 3)) - 2)
    while math.prod(chernick_factors(k)) >= limit and k > 1:
        k -= 1
    while math.prod(chernick_factors(k)) < limit:
        k += 1
    return k


def chernick_numbers_from(k, prover):
    """Yield (k, number, factors) for each Chernick Carmichael number from k upward.

    All three factors are proven prime by the Prover.
    """
    while True:
        factors = chernick_factors(k)
        if not any(prover.is_composite_quickly(f) for f in factors):
            if all(prover.is_prime(f) for f in factors):
                yield k, math.prod(factors), factors
        k += 1


def carmichael_values(prover):
    """Return Chernick's Carmichael numbers above 2^64 and above larger powers of two.

    Returns a dict from each number to its three prime factors.
    """
    numbers = {}
    found = chernick_numbers_from(first_chernick_k_at_or_above(2**64), prover)
    for _ in range(CHERNICK_COUNT_ABOVE_64_BITS):
        _k, number, factors = next(found)
        numbers[number] = factors
    for exponent in CHERNICK_LARGER_EXPONENTS:
        _k, number, factors = next(chernick_numbers_from(first_chernick_k_at_or_above(2**exponent), prover))
        numbers[number] = factors
    return numbers


def satisfies_korselt(number, factors):
    """Return True when number = product of distinct primes and each p - 1 divides number - 1.

    Korselt's criterion: a composite, square-free n is a Carmichael number if
    and only if p - 1 divides n - 1 for every prime p that divides n. The
    caller must have proven the factors prime.
    """
    return (
        len(factors) >= 2
        and len(set(factors)) == len(factors)
        and math.prod(factors) == number
        and all((number - 1) % (p - 1) == 0 for p in factors)
    )


def chinese_remainder(residues, moduli):
    """Return (x, M) with x = residue modulo each modulus, M = product of the moduli.

    The moduli must be pairwise coprime.
    """
    x, product = 0, 1
    for residue, modulus in zip(residues, moduli):
        # Solve x + product * t = residue modulo modulus for t.
        t = (residue - x) * pow(product, -1, modulus) % modulus
        x += product * t
        product *= modulus
    return x % product, product


def multi_base_pseudoprime(rng, prover, largest_base, k2, k3):
    """Build a Carmichael number that is a strong pseudoprime to every prime base up to largest_base.

    Parameters:
        rng: the random.Random generator.
        prover: the Prover.
        largest_base: every prime base up to this number must pass.
        k2, k3: distinct primes above largest_base, each 1 more than a multiple of 4.

    Returns (number, (p1, p2, p3)). The number is p1 * p2 * p3 with
    p2 = k2 * (p1 - 1) + 1 and p3 = k3 * (p1 - 1) + 1, all three prime and
    3 more than a multiple of 4. The method is similar to the one F. Arnault
    published in 1995. When each pi - 1 divides n - 1, the Miller-Rabin round
    for a base a reduces to the Legendre symbols (a/pi), and n passes when the
    three symbols are equal. Congruences on p1 for each base make them equal.
    The property is not taken on trust: every base is tested directly.
    """
    bases = [p for p in prover.small_primes if p <= largest_base]
    for k in (k2, k3):
        if k % 4 != 1 or k <= largest_base or not prover.sieve[k]:
            raise DisagreementError(
                f"The multiplier {k} must be a prime above {largest_base} that is 1 more than a multiple of 4."
            )
    if k2 == k3:
        raise DisagreementError("The two multipliers of a multi-base pseudoprime must differ.")
    allowed = []
    moduli = []
    # Modulo 8: p1 is 3 or 7, and then p2 and p3 have the same residue as p1,
    # so (2/pi) is the same for all three.
    allowed.append((3, 7))
    moduli.append(8)
    for a in bases[1:]:
        residues = []
        for r in range(1, a):
            r2 = (k2 * (r - 1) + 1) % a
            r3 = (k3 * (r - 1) + 1) % a
            if r2 and r3 and jacobi_symbol(r, a) == jacobi_symbol(r2, a) == jacobi_symbol(r3, a):
                residues.append(r)
        allowed.append(tuple(residues))
        moduli.append(a)
    # p2 - 1 and p3 - 1 divide n - 1 when m = p1 - 1 meets these congruences.
    allowed.append(((-(k3 + 1) * pow(k3, -1, k2) + 1) % k2,))
    moduli.append(k2)
    allowed.append(((-(k2 + 1) * pow(k2, -1, k3) + 1) % k3,))
    moduli.append(k3)

    for _ in range(MULTI_BASE_SEARCH_LIMIT):
        choice = [options[random_below(rng, len(options))] for options in allowed]
        start, step = chinese_remainder(choice, moduli)
        p1 = start + step * random_below(rng, 16)
        factors = (p1, k2 * (p1 - 1) + 1, k3 * (p1 - 1) + 1)
        if any(prover.is_composite_quickly(f) for f in factors):
            continue
        if not all(prover.is_prime(f) for f in factors):
            continue
        number = math.prod(factors)
        if all(is_strong_probable_prime(number, a) for a in bases):
            return number, factors
    raise DisagreementError(f"Could not build a strong pseudoprime to every prime base up to {largest_base}.")


def strong_pseudoprime_values(rng, prover, carmichael_numbers):
    """Return composite numbers above 2^64 that pass the Miller-Rabin test for base 2 or more.

    Returns a dict from each number to its prime factors. The numbers are
    the entries of KNOWN_STRONG_PSEUDOPRIMES, products (k + 1)(2k + 1),
    Chernick numbers not already in the carmichael category, and the
    multi-base numbers from multi_base_pseudoprime.
    """
    numbers = {number: factors for number, factors, _largest, _failing in KNOWN_STRONG_PSEUDOPRIMES}

    # (k + 1)(2k + 1) is about 2k^2, so the search starts near sqrt(2^63).
    k = math.isqrt(2**63)
    found = 0
    while found < TWO_FACTOR_PSEUDOPRIME_COUNT:
        factors = (k + 1, 2 * k + 1)
        number = factors[0] * factors[1]
        if (
            number >= 2**64
            and not any(prover.is_composite_quickly(f) for f in factors)
            and all(prover.is_prime(f) for f in factors)
            and is_strong_probable_prime(number, 2)
        ):
            numbers[number] = factors
            found += 1
        k += 1

    found = 0
    for _k, number, factors in chernick_numbers_from(first_chernick_k_at_or_above(2**64), prover):
        if found == CHERNICK_PSEUDOPRIME_COUNT:
            break
        if number not in carmichael_numbers and is_strong_probable_prime(number, 2):
            numbers[number] = factors
            found += 1

    for largest_base, k2, k3 in MULTI_BASE_PSEUDOPRIME_SETTINGS:
        number, factors = multi_base_pseudoprime(rng, prover, largest_base, k2, k3)
        numbers[number] = factors
    return numbers


def random_values(rng):
    """Return pseudo-random integers with the bit lengths in RANDOM_BIT_LENGTHS."""
    values = set()
    for bits, count in RANDOM_BIT_LENGTHS:
        drawn = set()
        while len(drawn) < count:
            drawn.add(random_integer_with_bits(rng, bits))
        values.update(drawn)
    return values


def random_prime_values(rng, prover):
    """Return pseudo-random primes with the bit lengths in RANDOM_PRIME_BIT_LENGTHS.

    Each is the next prime after a random integer of that size. A draw whose
    next prime needs one more bit is discarded.
    """
    values = set()
    for bits, count in RANDOM_PRIME_BIT_LENGTHS:
        primes = set()
        while len(primes) < count:
            prime = prover.next_prime(random_integer_with_bits(rng, bits))
            if prime.bit_length() == bits:
                primes.add(prime)
        values.update(primes)
    return values


### Checks of the Primality Tests ###


def check_bounded_base_test(prover, sieve):
    """Check the bounded-base test against the sieve from SELF_CHECK_FIRST to SELF_CHECK_LIMIT.

    The cache of the Prover is not used, so the check leaves no records.
    """
    for n in range(SELF_CHECK_FIRST, SELF_CHECK_LIMIT):
        if n % 2 == 0:
            result = False
        else:
            bases = prover.bases_for(n)
            result = all(is_strong_probable_prime(n, a) for a in bases if a < n - 1)
        if result != (sieve[n] == 1):
            raise DisagreementError(f"The bounded-base test and the sieve disagree about {n}.")


def check_strong_lucas_test(sieve):
    """Check that the strong Lucas test accepts odd primes and rejects base-2 pseudoprimes.

    It must accept every odd prime below SELF_CHECK_LIMIT and reject every
    base-2 strong pseudoprime below LUCAS_PSEUDOPRIME_SEARCH_LIMIT. Returns the
    number of pseudoprimes rejected.
    """
    for n in range(3, SELF_CHECK_LIMIT, 2):
        if sieve[n] and not is_strong_lucas_probable_prime(n):
            raise DisagreementError(f"The strong Lucas test rejects the prime {n}.")
    pseudoprimes = [
        n
        for n in range(9, LUCAS_PSEUDOPRIME_SEARCH_LIMIT, 2)
        if not sieve[n] and is_strong_probable_prime(n, 2)
    ]
    for n in pseudoprimes:
        if is_strong_lucas_probable_prime(n):
            raise DisagreementError(f"The strong Lucas test accepts the composite number {n}.")
    return len(pseudoprimes)


def check_lucas_lehmer_test(prover):
    """Compare the Lucas-Lehmer test with the bounded-base test for small Mersenne numbers.

    Returns the number of exponents compared.
    """
    exponents = [p for p in range(3, LUCAS_LEHMER_SELF_CHECK_LIMIT) if prover.sieve[p]]
    for exponent in exponents:
        mersenne = (1 << exponent) - 1
        bases = [a for a in prover.bases_for(mersenne) if a < mersenne - 1]
        bounded = all(is_strong_probable_prime(mersenne, a) for a in bases)
        if bounded != lucas_lehmer(exponent):
            raise DisagreementError(
                f"The Lucas-Lehmer test and the bounded-base test disagree about 2^{exponent} - 1."
            )
    return len(exponents)


def read_small_vectors(path):
    """Read the rows of data/test-vectors.csv whose value is at least VALUE_MINIMUM.

    Returns a dict from value to (isprime, previous prime, next prime). Raises
    InputError when the file cannot be read or does not have the documented
    layout.
    """
    advice = "Restore the file from the repository, or run again with --skip-dataset-check."
    rows = {}
    try:
        with open(path, newline="", encoding="ascii") as handle:
            reader = csv.reader(handle)
            if next(reader, None) != SMALL_VECTORS_HEADER:
                raise InputError(f"{path} does not start with the header line {','.join(CSV_HEADER)}. {advice}")
            for line_number, fields in enumerate(reader, start=2):
                try:
                    value_text, flag_text, previous_text, next_text, _category = fields
                    value = int(value_text)
                    if value >= VALUE_MINIMUM:
                        rows[value] = (int(flag_text), int(previous_text), int(next_text))
                except ValueError:
                    raise InputError(f"Line {line_number} of {path} is not valid. {advice}") from None
    except (OSError, UnicodeError) as error:
        raise InputError(f"Could not read {path} ({error}). {advice}") from None
    return rows


def compare_with_small_vectors(rows, path):
    """Check the rows that also appear in data/test-vectors.csv.

    That file was built by a different script with a different proof for
    values below 2^64. Returns the number of values compared.
    """
    expected = read_small_vectors(path)
    compared = 0
    for value, flag, previous, following, _category in rows:
        if value in expected:
            compared += 1
            if expected[value] != (flag, previous, following):
                raise DisagreementError(f"This script and {path} disagree about {value}.")
    if compared == 0:
        raise InputError(
            f"{path} has no values at or above {VALUE_MINIMUM}, so nothing could be compared. "
            "Restore the file from the repository, or run again with --skip-dataset-check."
        )
    return compared


### Expected Results and Their Confirmation ###


def assign_categories(values_by_category):
    """Give each value the first category that lists it.

    Parameters:
        values_by_category: a dict from category name to a collection of values.

    Returns a list of (category, value), ordered by CATEGORY_ORDER and then by
    value. Raises DisagreementError when a value is outside the documented range.
    """
    assigned = []
    seen = set()
    for category in CATEGORY_ORDER:
        for value in sorted(values_by_category[category]):
            if value < VALUE_MINIMUM or value.bit_length() > VALUE_MAXIMUM_BITS:
                raise DisagreementError(f"The value {value} in category {category} is outside the documented range.")
            if value not in seen:
                seen.add(value)
                assigned.append((category, value))
    return assigned


def compute_rows(assigned, prover, progress):
    """Return (value, isprime, previous prime, next prime, category) for each value."""
    rows = []
    for index, (category, value) in enumerate(assigned, start=1):
        flag = 1 if prover.is_prime(value) else 0
        rows.append((value, flag, prover.previous_prime(value), prover.next_prime(value), category))
        if index % 50 == 0:
            progress(f"Computed {plural(index, 'row')} of {len(assigned):,}.")
    return rows


def confirm_rows(rows, prover):
    """Check the rows once more with the Baillie-PSW test and the recorded evidence.

    Every value must get the same answer from the Baillie-PSW test as from the
    bounded-base test, and every previous and next prime must have a recorded
    proof. Returns the number of distinct primes in the file.
    """
    primes = set()
    for value, flag, previous, following, _category in rows:
        is_odd_value = value % 2 == 1
        if (is_odd_value and is_baillie_psw_probable_prime(value)) != bool(flag):
            raise DisagreementError(f"The Baillie-PSW test and the bounded-base test disagree about {value}.")
        if bool(flag) != (value in prover.primes) or (not flag and value not in prover.composites):
            raise DisagreementError(f"The evidence recorded for {value} does not match its row.")
        for neighbor in (previous, following):
            if neighbor not in prover.primes:
                raise DisagreementError(f"The neighboring prime {neighbor} of {value} has no recorded proof.")
            primes.add(neighbor)
        if not previous < value < following:
            raise DisagreementError(f"The neighboring primes of {value} are on the wrong side of it.")
        if flag:
            primes.add(value)
    return len(primes)


def confirm_mersenne(lucas_lehmer_results, prover):
    """Check each Mersenne number with the Lucas-Lehmer test and the bounded-base test.

    The two must agree. Composite ones must also have a failed Miller-Rabin
    base, and the factorization of 2^67 - 1 must multiply back. Returns a list
    of summary lines.
    """
    lines = []
    for exponent in MERSENNE_EXPONENTS:
        mersenne = (1 << exponent) - 1
        if prover.is_prime(mersenne) != lucas_lehmer_results[exponent]:
            raise DisagreementError(
                f"The Lucas-Lehmer test and the bounded-base test disagree about 2^{exponent} - 1."
            )
        if lucas_lehmer_results[exponent]:
            lines.append(f"  2^{exponent} - 1 is prime by the Lucas-Lehmer test and the bounded-base test.")
            continue
        kind, witness = prover.composites[mersenne]
        if kind != "base":
            raise DisagreementError(f"2^{exponent} - 1 was expected to fail a Miller-Rabin base.")
        line = f"  2^{exponent} - 1 is composite: the Lucas-Lehmer test fails and base {witness} fails"
        if exponent == 67:
            if math.prod(MERSENNE_67_FACTORS) != mersenne or min(MERSENNE_67_FACTORS) < 2:
                raise DisagreementError("The factors listed for 2^67 - 1 do not multiply back to it.")
            line += f", and {MERSENNE_67_FACTORS[0]} * {MERSENNE_67_FACTORS[1]} multiplies back to it"
        lines.append(line + ".")
    return lines


def confirm_factors(products, prover, certificates, verified):
    """Check that each product is composite and that each factor is proven twice.

    Each factor must pass the bounded-base test and the strong Lucas test (both
    run by the Prover), and must have a verified Pocklington certificate or be
    below the sieve limit. Returns the number of distinct factors checked.
    """
    factors_checked = set()
    for number, factors in products.items():
        if math.prod(factors) != number or min(factors) < 2:
            raise DisagreementError(f"The factors listed for {number} do not multiply back to it.")
        if prover.is_prime(number):
            raise DisagreementError(f"The bounded-base test reports the product {number} as prime.")
        for factor in factors:
            if factor <= SMALL_FACTOR_LIMIT:
                factor_is_prime = prover.sieve[factor] == 1
            else:
                factor_is_prime = prover.is_prime(factor)
            if not factor_is_prime:
                raise DisagreementError(f"The factor {factor} of {number} is not prime.")
            if not verify_pocklington(factor, certificates, prover.sieve, verified):
                raise DisagreementError(f"The Pocklington certificate of {factor} does not verify.")
            factors_checked.add(factor)
    return len(factors_checked)


def confirm_strong_pseudoprimes(numbers, prover, certificates, verified):
    """Check each strong pseudoprime and the published facts about some of them.

    Parameters:
        numbers: a dict from each strong pseudoprime to its prime factors.
        prover: the Prover.
        certificates: the dict of certificates, which is updated.
        verified: the set of verified certificates, which is updated.

    Each number must equal the product of its factors, each factor must be
    proven prime, and the number must pass the base-2 strong test while the
    bounded-base test proves it composite with a failed base. Factors below
    PSEUDOPRIME_FACTOR_CERTIFICATE_LIMIT also need a verified Pocklington
    certificate. Each entry of KNOWN_STRONG_PSEUDOPRIMES must pass every prime
    base up to its stated largest base and fail its stated base. Returns the
    number of factors with a verified certificate.
    """
    certified = set()
    for number, factors in numbers.items():
        if math.prod(factors) != number or min(factors) < 2:
            raise DisagreementError(f"The factors listed for {number} do not multiply back to it.")
        for factor in factors:
            if not prover.is_prime(factor):
                raise DisagreementError(f"The factor {factor} of {number} is not prime.")
            if factor < PSEUDOPRIME_FACTOR_CERTIFICATE_LIMIT:
                certify_by_factoring(factor, prover, certificates)
                if not verify_pocklington(factor, certificates, prover.sieve, verified):
                    raise DisagreementError(f"The Pocklington certificate of {factor} does not verify.")
                certified.add(factor)
        if prover.is_prime(number) or prover.composites[number][0] != "base":
            raise DisagreementError(f"{number} was expected to fail a Miller-Rabin base.")
        if not is_strong_probable_prime(number, 2):
            raise DisagreementError(f"{number} does not pass the base-2 strong test.")

    for number, _factors, largest_base, failing_base in KNOWN_STRONG_PSEUDOPRIMES:
        tested = [a for a in prover.base_primes if a <= failing_base]
        passing = [a for a in tested if is_strong_probable_prime(number, a)]
        expected = [a for a in tested if a <= largest_base]
        if passing != expected or tested[-1] != failing_base:
            raise DisagreementError(
                f"{number} passes the bases {passing}, but it should pass exactly the prime bases "
                f"up to {largest_base} and fail base {failing_base}."
            )
    return len(certified)


def describe_bases_passed(rows, category, factors_by_number, prover):
    """Return one summary line for each row of the category.

    Each line gives the value, its bit length, its number of prime factors,
    and how many prime bases in a row, starting at 2, it passes.
    """
    lines = []
    for value, _flag, _previous, _following, row_category in rows:
        if row_category != category:
            continue
        factors = factors_by_number[value]
        passed = prover.strong_bases_passed(value)
        if passed == 0:
            bases_text = "fails base 2, so it passes no bases"
        elif passed == 1:
            bases_text = "passes base 2 only and fails base 3"
        else:
            bases_text = (
                f"passes {plural(passed, 'base')}, every prime from 2 through "
                f"{prover.base_primes[passed - 1]}, and fails base {prover.base_primes[passed]}"
            )
        carmichael_text = "; a Carmichael number" if satisfies_korselt(value, factors) else ""
        lines.append(
            f"  {value} ({value.bit_length()} bits, {len(factors)} prime factors{carmichael_text}): {bases_text}."
        )
    return lines


def format_csv(rows):
    """Return the file content as bytes: a header line, then one line per row."""
    lines = [",".join(CSV_HEADER)]
    for value, flag, previous, following, category in rows:
        lines.append(f"{value},{flag},{previous},{following},{category}")
    return ("\n".join(lines) + "\n").encode("ascii")


### Building the Proof Test Vectors ###


def construct_two_factor_pseudoprime(rng, bits, prover):
    """Build n = p * (2p - 1) with exactly this many bits that passes the strong test to base 2.

    Returns (n, p). n is composite by construction, because 1 < p < 2p - 1.
    p is drawn with p = 5 modulo 8, so 2p - 1 = 9 modulo 16. When both
    factors are prime, 2 is then a non-residue modulo p and a residue modulo
    2p - 1, and n passes the strong test to base 2 exactly when 2 is not a
    fourth power modulo 2p - 1, which holds for about half of the pairs.
    Neither factor needs to be proven prime: the row is composite either way,
    and the base-2 property is tested directly.
    """
    # n = 2p^2 - p has exactly `bits` bits when p lies in [low, high].
    low = math.isqrt(1 << (bits - 2)) + 1
    high = math.isqrt((1 << (bits - 1)) - 1)
    while 2 * low * low - low < (1 << (bits - 1)):
        low += 1
    while 2 * high * high - high >= (1 << bits):
        high -= 1
    for _ in range(PROOF_PSEUDOPRIME_SEARCH_LIMIT):
        p = low + random_below(rng, high - low + 1)
        p += (5 - p) % 8
        if p > high:
            continue
        q = 2 * p - 1
        if prover.is_composite_quickly(p) or prover.is_composite_quickly(q):
            continue
        n = p * q
        if n.bit_length() == bits and is_strong_probable_prime(n, 2):
            return n, p
    raise DisagreementError(f"Could not build a {bits}-bit number p * (2p - 1) that passes base 2.")


def build_proof_vectors():
    """Compute and confirm every row of the proof test vectors.

    Returns (file content as bytes, list of summary lines). Raises
    DisagreementError when a constructed value does not have the property it
    was built for. No value is tested with the bounded-base test of this
    script: primes are proven by their Pocklington certificates, and
    composite numbers are composite by construction.
    """
    started = time.monotonic()

    def progress(message):
        report_progress(f"[{time.monotonic() - started:6.1f} s] {message}")

    ### Build the Sieve ###
    progress(f"Building the sieve of primes below {SIEVE_LIMIT:,}.")
    sieve = build_sieve(SIEVE_LIMIT)
    prover = Prover(sieve)
    rng = random.Random(PROOF_RANDOM_SEED)
    certificates = {}
    verified = set()

    ### Build the Primes ###
    primes = []
    for bits in PROOF_PRIME_BITS:
        progress(f"Building a {bits}-bit prime with a Pocklington certificate.")
        primes.append(construct_pocklington_prime(rng, bits, prover, certificates))

    ### Build the Composite Numbers ###
    pseudoprimes = {}
    for bits in PROOF_PSEUDOPRIME_BITS:
        progress(f"Building a {bits}-bit number p * (2p - 1) that passes the strong test to base 2.")
        n, p = construct_two_factor_pseudoprime(rng, bits, prover)
        pseudoprimes[n] = (p, 2 * p - 1)
    products = {}
    for first_bits, second_bits in PROOF_PRODUCT_FACTOR_BITS:
        progress(f"Building the product of a {first_bits}-bit prime and a {second_bits}-bit prime.")
        while True:
            p = construct_pocklington_prime(rng, first_bits, prover, certificates)
            q = construct_pocklington_prime(rng, second_bits, prover, certificates)
            if p != q:
                break
        products[p * q] = (p, q)

    ### Confirm the Rows ###
    progress("Confirming the certificates and the constructions.")
    for bits, prime in zip(PROOF_PRIME_BITS, primes):
        if prime.bit_length() != bits or not verify_pocklington(prime, certificates, sieve, verified):
            raise DisagreementError(f"The Pocklington certificate of the {bits}-bit prime does not verify.")
    for n, (p, q) in pseudoprimes.items():
        if p * q != n or not 1 < p < q or not is_strong_probable_prime(n, 2):
            raise DisagreementError(f"The constructed number {n} is not a product that passes base 2.")
    for n, (p, q) in products.items():
        if p * q != n or min(p, q) < 2:
            raise DisagreementError(f"The factors listed for {n} do not multiply back to it.")
        for factor in (p, q):
            if not verify_pocklington(factor, certificates, sieve, verified):
                raise DisagreementError(f"The Pocklington certificate of the factor {factor} does not verify.")

    ### Assemble the Rows ###
    rows = []
    seen = set()
    for category, values, flag in (
        ("constructed-prime-large", primes, 1),
        ("strong-pseudoprime-large", list(pseudoprimes), 0),
        ("composite-large", list(products), 0),
    ):
        for value in sorted(values):
            if value in seen:
                raise DisagreementError(f"The value {value} was built twice.")
            seen.add(value)
            rows.append((value, flag, category))
    lines = [",".join(PROOF_CSV_HEADER)] + [f"{value},{flag},{category}" for value, flag, category in rows]
    content = ("\n".join(lines) + "\n").encode("ascii")
    progress("All checks passed.")

    counts = {category: sum(1 for row in rows if row[2] == category) for category in PROOF_CATEGORY_ORDER}
    width = max(len(category) for category in PROOF_CATEGORY_ORDER)
    summary = ["Rows in each category:"]
    summary += [f"  {category:<{width}}  {counts[category]:>6,}" for category in PROOF_CATEGORY_ORDER]
    summary += [
        f"  {'total':<{width}}  {len(rows):>6,}",
        "",
        "Checks that passed:",
        f"  Pocklington certificates verified for {plural(len(primes), 'prime')} of "
        f"{PROOF_PRIME_BITS[0]:,} to {PROOF_PRIME_BITS[-1]:,} bits and for "
        f"{plural(2 * len(products), 'factor')} of the products.",
        f"  {plural(len(pseudoprimes), 'number')} p * (2p - 1) pass the strong test to base 2 and are "
        "composite by construction.",
    ]
    return content, summary


### Main Program ###


def build_test_vectors(skip_dataset_check):
    """Compute and confirm every row.

    Parameters:
        skip_dataset_check: True to leave out the comparison with
            data/test-vectors.csv, which is the only file this reads.

    Returns (file content as bytes, list of summary lines for the person
    running the script). Raises DisagreementError when two methods disagree,
    and InputError when data/test-vectors.csv cannot be used.
    """
    started = time.monotonic()

    def progress(message):
        report_progress(f"[{time.monotonic() - started:6.1f} s] {message}")

    ### Validate Configuration ###
    largest_limit = bounded_base_limit((1 << VALUE_MAXIMUM_BITS) - 1)
    if largest_limit >= SIEVE_LIMIT or SELF_CHECK_LIMIT > SIEVE_LIMIT:
        raise DisagreementError("A limit in the configuration of this script is larger than the sieve limit.")

    ### Build the Sieve ###
    progress(f"Building the sieve of primes below {SIEVE_LIMIT:,}.")
    sieve = build_sieve(SIEVE_LIMIT)
    prover = Prover(sieve)

    ### Check the Primality Tests ###
    progress(f"Comparing the bounded-base test with the sieve below {SELF_CHECK_LIMIT:,}.")
    check_bounded_base_test(prover, sieve)
    progress("Checking the strong Lucas test.")
    lucas_pseudoprimes = check_strong_lucas_test(sieve)
    progress("Comparing the Lucas-Lehmer test with the bounded-base test.")
    lucas_lehmer_checked = check_lucas_lehmer_test(prover)

    ### Collect the Values for Each Category ###
    # The pseudo-random categories draw from one generator in a fixed order,
    # so the same seed always gives the same file.
    rng = random.Random(RANDOM_SEED)
    certificates = {}

    progress("Building primes with Pocklington certificates and Proth's theorem.")
    constructed, proth_proofs = constructed_prime_values(rng, prover, certificates)
    progress("Building semiprimes.")
    semiprimes = semiprime_values(rng, prover, certificates)
    progress("Searching for Carmichael numbers of Chernick's form.")
    carmichael_numbers = carmichael_values(prover)
    progress("Searching for strong pseudoprimes.")
    strong_pseudoprimes = strong_pseudoprime_values(rng, prover, carmichael_numbers)
    random_integers = random_values(rng)
    progress("Searching for pseudo-random primes.")
    random_primes = random_prime_values(rng, prover)
    progress("Finding the primes next to powers of two and Mersenne numbers.")
    powers_of_two = power_of_two_values(prover)
    mersenne, lucas_lehmer_results = mersenne_values(prover)

    progress("Building Pocklington certificates for the factors of Carmichael numbers.")
    for factors in list(carmichael_numbers.values()):
        for factor in factors:
            certify_by_factoring(factor, prover, certificates)

    values_by_category = {
        "boundary-64-bit": boundary_values(),
        "powers-of-two": powers_of_two,
        "mersenne": mersenne,
        "constructed-prime": constructed,
        "semiprime": set(semiprimes),
        "carmichael": set(carmichael_numbers),
        "strong-pseudoprime": set(strong_pseudoprimes),
        "random": random_integers,
        "random-prime": random_primes,
    }

    ### Compute the Expected Results ###
    assigned = assign_categories(values_by_category)
    progress(f"Computing expected results for {plural(len(assigned), 'value')}.")
    rows = compute_rows(assigned, prover, progress)

    ### Confirm the Expected Results ###
    progress("Confirming the results with the Baillie-PSW test and the recorded proofs.")
    distinct_primes = confirm_rows(rows, prover)
    mersenne_lines = confirm_mersenne(lucas_lehmer_results, prover)

    verified = set()
    for prime in sorted(constructed):
        if not prover.is_prime(prime):
            raise DisagreementError(f"The constructed prime {prime} fails the bounded-base test.")
        if prime in proth_proofs:
            if not verify_proth(prime, *proth_proofs[prime]):
                raise DisagreementError(f"Proth's theorem does not confirm {prime}.")
        elif not verify_pocklington(prime, certificates, sieve, verified):
            raise DisagreementError(f"The Pocklington certificate of {prime} does not verify.")
    semiprime_factor_count = confirm_factors(semiprimes, prover, certificates, verified)
    carmichael_factor_count = confirm_factors(carmichael_numbers, prover, certificates, verified)
    for number, factors in carmichael_numbers.items():
        if not satisfies_korselt(number, factors):
            raise DisagreementError(f"{number} does not meet Korselt's criterion.")

    pseudoprime_factor_count = confirm_strong_pseudoprimes(strong_pseudoprimes, prover, certificates, verified)
    strong_lines = describe_bases_passed(rows, "strong-pseudoprime", strong_pseudoprimes, prover)
    carmichael_lines = describe_bases_passed(rows, "carmichael", carmichael_numbers, prover)

    dataset_line = "  The comparison with data/test-vectors.csv was skipped."
    if not skip_dataset_check:
        progress(f"Comparing results with {SMALL_VECTORS_PATH}.")
        compared = compare_with_small_vectors(rows, SMALL_VECTORS_PATH)
        dataset_line = f"  All three answers matched data/test-vectors.csv for {plural(compared, 'value')}."
    progress("All checks passed.")

    ### Summarize ###
    counts = {category: 0 for category in CATEGORY_ORDER}
    for row in rows:
        counts[row[4]] += 1
    by_factor = sum(1 for kind, _ in prover.composites.values() if kind == "factor")
    by_base = len(prover.composites) - by_factor
    width = max(len(category) for category in CATEGORY_ORDER)
    summary = ["Rows in each category:"]
    summary += [f"  {category:<{width}}  {counts[category]:>6,}" for category in CATEGORY_ORDER]
    summary += [
        f"  {'total':<{width}}  {len(rows):>6,}",
        "",
        "Checks that passed:",
        f"  The bounded-base test matched the sieve for every integer from {SELF_CHECK_FIRST} "
        f"to {SELF_CHECK_LIMIT - 1:,}.",
        "  The strong Lucas test accepted every odd prime below "
        f"{SELF_CHECK_LIMIT:,} and rejected {plural(lucas_pseudoprimes, 'base-2 strong pseudoprime')} "
        f"below {LUCAS_PSEUDOPRIME_SEARCH_LIMIT:,}.",
        "  The Lucas-Lehmer test matched the bounded-base test for "
        f"{plural(lucas_lehmer_checked, 'Mersenne number')} 2^p - 1 with p below {LUCAS_LEHMER_SELF_CHECK_LIMIT}.",
        f"  The bounded-base test and the strong Lucas test proved {plural(len(prover.primes), 'prime')}, "
        f"{distinct_primes:,} of them in the file, with {prover.bases_tested:,} Miller-Rabin rounds.",
        f"  Proved {plural(len(prover.composites), 'number')} composite: "
        f"{by_factor:,} by a small factor and {by_base:,} by a failed Miller-Rabin base.",
        f"  The Baillie-PSW test matched for all {plural(len(rows), 'value')} in the file.",
        f"  {plural(len(constructed) - len(proth_proofs), 'Pocklington certificate')} and "
        f"{plural(len(proth_proofs), 'Proth proof')} verified for the constructed primes.",
        f"  Certificates verified for {plural(semiprime_factor_count, 'semiprime factor')} and "
        f"{plural(carmichael_factor_count, 'Carmichael factor')}.",
        f"  Korselt's criterion holds for {plural(len(carmichael_numbers), 'Carmichael number')}.",
        "  Every strong pseudoprime is composite by its factors and by a failed base. Certificates "
        f"verified for {plural(pseudoprime_factor_count, 'factor')} below 2^64.",
        f"  The {plural(len(KNOWN_STRONG_PSEUDOPRIMES), 'published strong pseudoprime')} pass exactly the "
        "bases stated for them.",
        dataset_line,
        "",
        "Mersenne numbers:",
        *mersenne_lines,
        "",
        "Consecutive prime bases, from 2, passed by each strong-pseudoprime row:",
        *strong_lines,
        "",
        "Consecutive prime bases, from 2, passed by each carmichael row:",
        *carmichael_lines,
    ]
    return format_csv(rows), summary


def parse_arguments(arguments):
    """Read the command line. Invalid arguments end the program with exit code 2."""
    parser = argparse.ArgumentParser(
        description=(
            "Build the big-integer test vectors for the exact library. Each row holds an integer "
            "and the expected answers for is prime, previous prime, and next prime."
        )
    )
    action = parser.add_mutually_exclusive_group()
    action.add_argument(
        "--output",
        metavar="PATH",
        type=Path,
        help=f"Write the test vectors to PATH. The default is {DEFAULT_OUTPUT_PATH}.",
    )
    action.add_argument(
        "--check",
        metavar="PATH",
        type=Path,
        help=(
            "Write nothing. Build the test vectors in memory, compare them with the file at PATH, "
            "and report any difference."
        ),
    )
    parser.add_argument(
        "--skip-dataset-check",
        action="store_true",
        help="Do not compare results with data/test-vectors.csv.",
    )
    parser.add_argument(
        "--proof-vectors",
        action="store_true",
        help=(
            "Build the proof test vectors instead: primes of 1,024 to 2,048 bits with Pocklington "
            f"certificates and composite numbers built to pass base 2. The default output is "
            f"{DEFAULT_PROOF_OUTPUT_PATH}."
        ),
    )
    return parser.parse_args(arguments)


def first_different_line(expected, actual):
    """Return the 1-based number of the first line where two byte strings differ."""
    expected_lines = expected.split(b"\n")
    actual_lines = actual.split(b"\n")
    for number, (expected_line, actual_line) in enumerate(zip(expected_lines, actual_lines), start=1):
        if expected_line != actual_line:
            return number
    return min(len(expected_lines), len(actual_lines)) + 1


def main(arguments=None):
    """Run the program and return its exit code."""
    ### Load Configuration ###
    options = parse_arguments(arguments)
    default_path = DEFAULT_PROOF_OUTPUT_PATH if options.proof_vectors else DEFAULT_OUTPUT_PATH
    output_path = options.output if options.output is not None else default_path
    # The proof test vectors do not read data/test-vectors.csv.
    skip_dataset_check = options.skip_dataset_check or options.proof_vectors

    try:
        ### Validate Inputs ###
        # These checks run first so that a mistyped path is reported at once
        # and not after several minutes of computing.
        if options.check is not None:
            if not options.check.is_file():
                raise InputError(
                    f"Cannot check {options.check} because it is not a file. Correct the path and run again."
                )
        else:
            if output_path.is_dir():
                raise InputError(
                    f"Cannot write to {output_path} because it is a folder. Give the path of a file."
                )
            if not output_path.parent.is_dir():
                raise InputError(
                    f"Cannot write to {output_path} because the folder {output_path.parent} does not exist. "
                    "Create the folder and run again."
                )
        if not skip_dataset_check and not SMALL_VECTORS_PATH.is_file():
            raise InputError(
                f"Cannot find {SMALL_VECTORS_PATH}. Restore the file from the repository, "
                "or run again with --skip-dataset-check."
            )

        ### Build and Confirm the Test Vectors ###
        if options.proof_vectors:
            content, summary = build_proof_vectors()
        else:
            content, summary = build_test_vectors(skip_dataset_check)

        ### Compare or Save Results ###
        if options.check is not None:
            try:
                existing = options.check.read_bytes()
            except OSError as error:
                raise InputError(f"Could not read {options.check} ({error}).") from None
            if existing != content:
                line_number = first_different_line(content, existing)
                raise InputError(
                    f"{options.check} does not match the test vectors this script builds. "
                    f"The first difference is on line {line_number:,}. "
                    "Run this script with the same options but without --check to rebuild the file."
                )
            print(f"{options.check} matches the test vectors this script builds.")
        else:
            try:
                output_path.write_bytes(content)
            except OSError as error:
                raise InputError(f"Could not write {output_path} ({error}).") from None
            row_count = content.count(b"\n") - 1
            print(f"Wrote {plural(row_count, 'row')} to {output_path}.")
        print()
        print("\n".join(summary))
    except InputError as error:
        print(f"Error: {error}", file=sys.stderr)
        return EXIT_FAILURE
    except DisagreementError as error:
        print(
            f"Error: {error} No file was written. Two checks that must agree did not, "
            "so report this message to the project maintainers.",
            file=sys.stderr,
        )
        return EXIT_DISAGREEMENT
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
