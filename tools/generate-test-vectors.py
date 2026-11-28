#!/usr/bin/env python3
"""
Summary: Builds the test vectors for the exact library: a CSV file of integers
with the expected answers for "is prime", "previous prime", and "next prime".
Every expected answer is computed here with Python integers and is confirmed by
at least one other method before the file is written.

This file is part of Prime Capacitor
generate-test-vectors.py

Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Notes: See README file for documentation and full license information.

Usage:
    python3 tools/generate-test-vectors.py
    python3 tools/generate-test-vectors.py --output PATH
    python3 tools/generate-test-vectors.py --check PATH
    python3 tools/generate-test-vectors.py --skip-dataset-check

Output file:
    Grain: one row per integer value. Values are unique.
    Columns:
        value           Decimal integer, 0 <= value < 2^64.
        isprime         1 when value is prime, 0 otherwise.
        previous-prime  Largest prime below value. Empty when value is 2 or less.
        next-prime      Smallest prime above value. This is the true answer, so
                        it can be 2^64 or more for the largest values.
        category        Lowercase label that says why the row is included.
    Rows are ordered by category, in the order of CATEGORY_ORDER, and then by
    value. The file is ASCII text with LF line endings and no comments.

Exit codes:
    0  The file was written, or --check found no difference.
    1  A file could not be read or written, or --check found a difference.
    2  The command-line arguments were not valid.
    3  Two checks that must agree did not. No file was written.

This script needs only the Python 3 standard library. It uses about 100 MB of
memory for the sieve and takes a few minutes on one processor core.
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
import csv
import math
import random
import sys
import time
from pathlib import Path

__author__ = "Gabriel Mongefranco"
__copyright__ = "Copyright (C) 2026 Gabriel Mongefranco"
__license__ = "GPLv3 or later"
__date__ = "2026-11-28"


### Configuration ###

REPOSITORY_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT_PATH = REPOSITORY_ROOT / "data" / "test-vectors.csv"
SMALL_DATASET_PATH = REPOSITORY_ROOT / "data" / "prime-tests-small.csv"

CSV_HEADER = ("value", "isprime", "previous-prime", "next-prime", "category")

# Values in the file are unsigned 64-bit integers, so they are below this number.
VALUE_LIMIT = 2**64

# The Miller-Rabin test with these 12 bases is correct for every n below
# MILLER_RABIN_PROVEN_LIMIT (Sorenson and Webster, "Strong pseudoprimes to
# twelve prime bases", Mathematics of Computation, 2017).
MILLER_RABIN_BASES = (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37)
MILLER_RABIN_PROVEN_LIMIT = 318_665_857_834_031_151_167_461

# The sieve of Eratosthenes marks every prime below this number. It is the
# second source for every expected answer that is small enough.
SIEVE_LIMIT = 10**8

# Every integer below this number is tested with Miller-Rabin and compared
# with the sieve before any row is computed.
EXHAUSTIVE_COMPARISON_LIMIT = 10**7

# The strong Lucas test must accept every odd prime below this number.
LUCAS_SELF_CHECK_LIMIT = 10**6

# data/prime-tests-small.csv stores each distance as the gap between two
# integers multiplied by this number. See docs/datasets.md.
SMALL_DATASET_DISTANCE_UNIT = 31_557_600
SMALL_DATASET_LAST_VALUE = 100_000
SMALL_DATASET_HEADER = [
    "value",
    "isprime",
    "previous-prime-distance",
    "next-prime-distance",
]

# Seed for the pseudo-random rows. Changing it changes the output file.
RANDOM_SEED = 20261128

# Edge rows: every integer from 0 through EDGE_SMALL_LAST_VALUE, and windows
# around powers of 2 and powers of 10. The powers of 2 are common integer
# sizes: 8, 16, 32, and 64 bits, the signed limits 2^31 and 2^63, the largest
# range a double holds exactly (2^53), and the 2^20 size of the built-in table.
EDGE_SMALL_LAST_VALUE = 300
EDGE_POWER_OF_TWO_EXPONENTS = (8, 16, 20, 31, 32, 53, 63, 64)
EDGE_POWER_OF_TWO_RADIUS = 70
EDGE_POWER_OF_TEN_EXPONENTS = tuple(range(3, 20))
EDGE_POWER_OF_TEN_RADIUS = 30

# Table-limit rows: the built-in prime table of the C++ library ends between
# 1,048,576 and 1,048,590, and 4,759,123,141 is the number below which the
# bases 2, 7, and 61 are enough for the Miller-Rabin test.
TABLE_LIMIT_WINDOWS = (
    (1_048_576 - 100, 1_048_590 + 100),
    (4_759_123_141 - 100, 4_759_123_141 + 100),
)

LARGEST_PRIME_COUNT = 20

# Maximal gaps are searched for among primes below this number.
MAXIMAL_GAP_START_LIMIT = 10**8

# The largest gap between primes below 2^64 starts at this prime.
LARGEST_GAP_START = 18_361_375_334_787_046_697
LARGEST_GAP_LENGTH = 1_550

# Base-2 strong pseudoprimes are searched for below this number.
PSEUDOPRIME_SEARCH_LIMIT = 10**8

# Composite numbers that pass the strong test for many prime bases, each with
# its prime factors. The factors are multiplied back before the number is used.
KNOWN_STRONG_PSEUDOPRIMES = (
    (3_215_031_751, (151, 751, 28_351)),
    (2_152_302_898_747, (6_763, 10_627, 29_947)),
    (3_474_749_660_383, (1_303, 16_927, 157_543)),
    (341_550_071_728_321, (10_670_053, 32_010_157)),
    (3_825_123_056_546_413_051, (149_491, 747_451, 34_233_211)),
)

CARMICHAEL_SEARCH_LIMIT = 10**7
CHERNICK_CARMICHAEL_COUNT = 100

PRIME_SQUARE_LARGE_COUNT = 30
PRIME_SQUARE_SMALL_LIMIT = 1_000
SQUARE_ROOT_LIMIT = 2**32

SEMIPRIME_CONSECUTIVE_COUNT = 200
SEMIPRIME_RANDOM_COUNT = 200
SEMIPRIME_FIRST_FACTOR_BITS = (20, 32)
SEMIPRIME_PRODUCT_BITS = (60, 64)

MERSENNE_EXPONENTS = tuple(range(2, 65))
FERMAT_INDEXES = tuple(range(0, 6))

RANDOM_PRIME_BIT_LENGTHS = tuple(range(21, 65))
RANDOM_PRIMES_PER_BIT_LENGTH = 20
RANDOM_BIT_LENGTHS = tuple(range(1, 65))
RANDOM_VALUES_PER_BIT_LENGTH = 40

# The order of the categories in the file. A value that fits several
# categories is listed once, under the first of them.
CATEGORY_ORDER = (
    "edge",
    "table-limit",
    "largest-64-bit-primes",
    "maximal-gap",
    "strong-pseudoprime-base-2",
    "carmichael",
    "prime-square",
    "semiprime",
    "mersenne-and-fermat",
    "random-prime",
    "random",
)

# Settings for factoring n - 1 in the primality proofs.
PROOF_TRIAL_DIVISION_LIMIT = 4_096
PROOF_BASE_LIMIT = 1_000
RHO_BATCH_SIZE = 128
RHO_INCREMENT_LIMIT = 50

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


### Miller-Rabin Test ###


def is_strong_probable_prime(n, base):
    """Run one round of the strong probable prime test.

    Parameters:
        n: an odd integer greater than 2.
        base: an integer that n does not divide.

    Returns True when n passes the test for this base. A prime always passes.
    A composite number that passes is called a strong pseudoprime to the base.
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


def is_prime(n):
    """Return True when n is prime, using the Miller-Rabin test with 12 bases.

    The answer is exact for every n below MILLER_RABIN_PROVEN_LIMIT. Larger
    values raise ValueError, because the result would not be proven.
    """
    if n < 2:
        return False
    if n >= MILLER_RABIN_PROVEN_LIMIT:
        raise ValueError(f"{n} is too large for the 12-base Miller-Rabin test.")
    for small_prime in MILLER_RABIN_BASES:
        if n % small_prime == 0:
            return n == small_prime
    for base in MILLER_RABIN_BASES:
        if not is_strong_probable_prime(n, base):
            return False
    return True


def next_prime(n):
    """Return the smallest prime greater than n.

    Every integer between n and the result is tested, so each skipped number
    has been shown to be composite.
    """
    candidate = max(n + 1, 2)
    while not is_prime(candidate):
        candidate += 1
    return candidate


def previous_prime(n):
    """Return the largest prime less than n, or None when n is 2 or less.

    Every integer between the result and n is tested, so each skipped number
    has been shown to be composite.
    """
    if n <= 2:
        return None
    candidate = n - 1
    while not is_prime(candidate):
        candidate -= 1
    return candidate


### Sieve of Eratosthenes ###


def build_sieve(limit):
    """Return a bytearray where entry n is 1 when n is prime, for 0 <= n < limit."""
    flags = bytearray([1]) * limit
    flags[0:2] = bytes(min(limit, 2))
    for p in range(2, math.isqrt(max(limit - 1, 0)) + 1):
        if flags[p]:
            flags[p * p :: p] = bytes(len(range(p * p, limit, p)))
    return flags


def sieve_has_prime_between(sieve, low, high):
    """Return True when the sieve marks a prime p with low < p < high.

    The part of the range at or above the sieve limit is not examined.
    """
    start = max(low + 1, 0)
    end = min(high, len(sieve))
    return start < end and sieve.find(1, start, end) != -1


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
    """Return True when n passes the Baillie-PSW test.

    The test is a base-2 strong test followed by a strong Lucas test. No
    composite number below 2^64 passes both. That is known from the list of
    base-2 pseudoprimes below 2^64 computed by Jan Feitsma and arranged by
    William Galway. For those inputs the result must match is_prime.
    """
    if n < 2:
        return False
    for small_prime in MILLER_RABIN_BASES:
        if n % small_prime == 0:
            return n == small_prime
    return is_strong_probable_prime(n, 2) and is_strong_lucas_probable_prime(n)


### Primality Proofs ###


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
    raise DisagreementError(
        f"Could not find a factor of {n}, which the Miller-Rabin test reports as composite."
    )


def factorize(n, trial_primes):
    """Return the prime factors of n in ascending order, with repeats.

    Parameters:
        n: an integer of 1 or more.
        trial_primes: every prime below PROOF_TRIAL_DIVISION_LIMIT, ascending.

    Large factors are separated with find_factor and tested with is_prime.
    A caller that needs a proof must prove each returned factor separately.
    """
    factors = []
    remaining = n
    for p in trial_primes:
        if p * p > remaining:
            break
        while remaining % p == 0:
            factors.append(p)
            remaining //= p
    pending = [remaining] if remaining > 1 else []
    while pending:
        part = pending.pop()
        # A number with no prime factor below the trial limit, and smaller
        # than the square of that limit, cannot be a product of two factors.
        if part < PROOF_TRIAL_DIVISION_LIMIT**2 or is_prime(part):
            factors.append(part)
        else:
            divisor = find_factor(part)
            pending.append(divisor)
            pending.append(part // divisor)
    factors.sort()
    return factors


def prove_prime(n, sieve, trial_primes, proven):
    """Return True when n is proven prime, and False when n is shown composite.

    Parameters:
        n: an integer of 2 or more.
        sieve: the bytearray from build_sieve.
        trial_primes: every prime below PROOF_TRIAL_DIVISION_LIMIT, ascending.
        proven: a set of integers already proven prime. Proven primes are added.

    Below the sieve limit the sieve decides. Above it, the proof factors n - 1
    completely and finds, for each prime factor q, a base a where a^(n-1) is 1
    modulo n and a^((n-1)/q) - 1 shares no factor with n. By Pocklington's
    theorem n is then prime. Each q is proven the same way, so the whole proof
    rests on the sieve and on modular arithmetic, not on a probable prime test.
    Raises DisagreementError when no proof is found.
    """
    if n < len(sieve):
        return sieve[n] == 1
    if n in proven:
        return True
    if n % 2 == 0:
        return False

    factors = factorize(n - 1, trial_primes)
    if math.prod(factors) != n - 1:
        raise DisagreementError(f"The factors found for {n - 1} do not multiply back to it.")

    for q in sorted(set(factors)):
        if not prove_prime(q, sieve, trial_primes, proven):
            raise DisagreementError(f"{q} was reported as a prime factor of {n - 1}, but it is composite.")
        for base in range(2, PROOF_BASE_LIMIT):
            if pow(base, n - 1, n) != 1:
                return False
            common = math.gcd(pow(base, (n - 1) // q, n) - 1, n)
            if common == 1:
                break
            if common != n:
                return False
        else:
            raise DisagreementError(f"Could not find a base that proves {n} is prime.")

    proven.add(n)
    return True


### Checks of the Primality Tests ###


def compare_miller_rabin_with_sieve(sieve, limit):
    """Check that is_prime and the sieve agree on every integer below limit."""
    for n in range(limit):
        if is_prime(n) != (sieve[n] == 1):
            raise DisagreementError(f"The Miller-Rabin test and the sieve disagree about {n}.")


def read_small_dataset(path):
    """Read data/prime-tests-small.csv.

    Returns a list of (value, isprime, previous prime or None, next prime),
    with the distance columns converted back to primes. Raises InputError when
    the file cannot be read or does not have the documented layout.
    """
    entries = []
    try:
        with open(path, newline="", encoding="ascii") as handle:
            reader = csv.reader(handle)
            header = next(reader, None)
            if header != SMALL_DATASET_HEADER:
                raise InputError(
                    f"{path} does not start with the header line "
                    f"{','.join(SMALL_DATASET_HEADER)}. Restore the file from the repository, "
                    "or run again with --skip-dataset-check."
                )
            for line_number, fields in enumerate(reader, start=2):
                try:
                    value_text, flag_text, previous_text, next_text = fields
                    value = int(value_text)
                    flag = int(flag_text)
                    previous_distance = int(previous_text) if previous_text else None
                    next_distance = int(next_text)
                except ValueError:
                    raise InputError(
                        f"Line {line_number} of {path} is not valid. Restore the file from the "
                        "repository, or run again with --skip-dataset-check."
                    ) from None
                distances = [next_distance] + ([] if previous_distance is None else [previous_distance])
                if any(distance % SMALL_DATASET_DISTANCE_UNIT for distance in distances):
                    raise InputError(
                        f"Line {line_number} of {path} has a distance that is not a multiple of "
                        f"{SMALL_DATASET_DISTANCE_UNIT:,}. Restore the file from the repository, "
                        "or run again with --skip-dataset-check."
                    )
                previous = None
                if previous_distance is not None:
                    previous = value - previous_distance // SMALL_DATASET_DISTANCE_UNIT
                following = value + next_distance // SMALL_DATASET_DISTANCE_UNIT
                entries.append((value, flag, previous, following))
    except (OSError, UnicodeError) as error:
        raise InputError(
            f"Could not read {path} ({error}). Restore the file from the repository, "
            "or run again with --skip-dataset-check."
        ) from None
    return entries


def compare_with_small_dataset(path):
    """Check is_prime, previous_prime, and next_prime against the small dataset.

    The dataset must hold every integer from 0 through SMALL_DATASET_LAST_VALUE
    once, in ascending order. Returns the number of integers compared.
    """
    entries = read_small_dataset(path)
    if [entry[0] for entry in entries] != list(range(SMALL_DATASET_LAST_VALUE + 1)):
        raise InputError(
            f"{path} does not list every integer from 0 through {SMALL_DATASET_LAST_VALUE:,} "
            "once, in order. Restore the file from the repository, or run again with "
            "--skip-dataset-check."
        )
    for value, flag, previous, following in entries:
        computed = (1 if is_prime(value) else 0, previous_prime(value), next_prime(value))
        if computed != (flag, previous, following):
            raise DisagreementError(f"This script and {path} disagree about {value}.")
    return len(entries)


def check_strong_lucas_test(sieve, limit, strong_pseudoprimes):
    """Check the strong Lucas test against numbers whose status is known.

    It must accept every odd prime below limit, and it must reject every
    base-2 strong pseudoprime in strong_pseudoprimes.
    """
    for n in range(3, limit, 2):
        if sieve[n] and not is_strong_lucas_probable_prime(n):
            raise DisagreementError(f"The strong Lucas test rejects the prime {n}.")
    for n in strong_pseudoprimes:
        if is_strong_lucas_probable_prime(n):
            raise DisagreementError(f"The strong Lucas test accepts the composite number {n}.")


### Values for Each Category ###


def window(center, radius):
    """Return the integers from center - radius through center + radius."""
    return range(center - radius, center + radius + 1)


def edge_values():
    """Return small integers and the integers around powers of 2 and of 10, below 2^64."""
    values = set(range(0, EDGE_SMALL_LAST_VALUE + 1))
    for exponent in EDGE_POWER_OF_TWO_EXPONENTS:
        values.update(window(2**exponent, EDGE_POWER_OF_TWO_RADIUS))
    for exponent in EDGE_POWER_OF_TEN_EXPONENTS:
        values.update(window(10**exponent, EDGE_POWER_OF_TEN_RADIUS))
    # The window around 2^64 reaches past the largest value the file can hold.
    return {value for value in values if 0 <= value < VALUE_LIMIT}


def table_limit_values():
    """Return the integers around the table limit and the three-base limit."""
    values = set()
    for first, last in TABLE_LIMIT_WINDOWS:
        values.update(range(first, last + 1))
    return values


def primes_below(limit, count):
    """Return the count largest primes below limit, largest first."""
    primes = []
    current = limit
    while len(primes) < count:
        current = previous_prime(current)
        if current is None:
            raise DisagreementError(f"There are fewer than {count:,} primes below {limit:,}.")
        primes.append(current)
    return primes


def largest_prime_values(largest_primes):
    """Return each of the given primes with the integer on each side of it, below 2^64."""
    values = set()
    for p in largest_primes:
        values.update((p - 1, p, p + 1))
    return {value for value in values if value < VALUE_LIMIT}


def find_maximal_gaps(sieve, start_limit):
    """Return (p, q) for each maximal gap whose first prime p is below start_limit.

    A maximal gap is a gap between consecutive primes p and q that is longer
    than every gap that starts at a smaller prime.
    """
    gaps = []
    record = 0
    p = 2
    while p < start_limit:
        q = sieve.find(1, p + 1)
        if q == -1:
            # The next prime is at or above the sieve limit.
            q = next_prime(p)
        if q - p > record:
            record = q - p
            gaps.append((p, q))
        p = q
    return gaps


def check_largest_gap():
    """Confirm the gap of LARGEST_GAP_LENGTH after LARGEST_GAP_START.

    Both ends must be prime and every integer between them composite. Returns
    the two ends as (p, q).
    """
    p = LARGEST_GAP_START
    q = p + LARGEST_GAP_LENGTH
    if not is_prime(p) or not is_prime(q):
        raise DisagreementError(f"The gap after {p} cannot be used, because {p} and {q} are not both prime.")
    for n in range(p + 1, q):
        if is_prime(n):
            raise DisagreementError(
                f"The gap after {p} is shorter than {LARGEST_GAP_LENGTH:,}, because {n} is prime."
            )
    return p, q


def gap_values(gaps):
    """Return five integers for each gap.

    They are the two primes at the ends, the integer just inside each end,
    and the integer halfway between the ends.
    """
    values = set()
    for p, q in gaps:
        values.update((p, p + 1, p + (q - p) // 2, q - 1, q))
    return values


def find_base_2_pseudoprimes(sieve, limit):
    """Find the odd composite numbers below limit that pass base-2 tests.

    Returns two ascending lists. The first holds every odd composite n with
    2^(n-1) equal to 1 modulo n. The second holds those that also pass the
    base-2 strong test. Every number that passes the strong test also passes
    the first test, so the cheaper test is used to select candidates.
    """
    fermat_pseudoprimes = [n for n in range(9, limit, 2) if not sieve[n] and pow(2, n - 1, n) == 1]
    strong_pseudoprimes = [n for n in fermat_pseudoprimes if is_strong_probable_prime(n, 2)]
    return fermat_pseudoprimes, strong_pseudoprimes


def check_known_strong_pseudoprimes():
    """Confirm each entry of KNOWN_STRONG_PSEUDOPRIMES and return the numbers.

    The listed factors must multiply back to the number, which proves it is
    composite. The number must also pass the base-2 strong test, and is_prime
    must still report it as composite.
    """
    numbers = []
    for number, factors in KNOWN_STRONG_PSEUDOPRIMES:
        if len(factors) < 2 or min(factors) < 2 or math.prod(factors) != number:
            raise DisagreementError(f"The factors listed for {number} do not multiply back to it.")
        if not is_strong_probable_prime(number, 2):
            raise DisagreementError(
                f"{number} does not pass the base-2 strong test, so it is not a strong pseudoprime."
            )
        if is_prime(number):
            raise DisagreementError(f"The Miller-Rabin test reports the composite number {number} as prime.")
        numbers.append(number)
    return numbers


def is_carmichael(n, sieve, trial_primes):
    """Return True when n is a Carmichael number, by Korselt's criterion.

    Parameters:
        n: an integer below the sieve limit.
        sieve: the bytearray from build_sieve.
        trial_primes: every prime up to the square root of n, ascending.

    Korselt's criterion: n is composite, no prime squared divides n, and
    p - 1 divides n - 1 for every prime p that divides n. The factors are
    found by trial division.
    """
    if n < 3 or n % 2 == 0 or sieve[n]:
        return False
    remaining = n
    for p in trial_primes:
        if p * p > remaining:
            break
        if remaining % p == 0:
            remaining //= p
            if remaining % p == 0 or (n - 1) % (p - 1):
                return False
    # What is left is 1 or the largest prime factor of n.
    return remaining == 1 or (n - 1) % (remaining - 1) == 0


def find_carmichael_numbers(sieve, limit):
    """Return every Carmichael number below limit, in ascending order."""
    trial_primes = [p for p in range(2, math.isqrt(limit) + 1) if sieve[p]]
    return [n for n in range(9, limit, 2) if not sieve[n] and is_carmichael(n, sieve, trial_primes)]


def find_chernick_carmichael_numbers(count):
    """Return the count largest Carmichael numbers below 2^64 of Chernick's form.

    Chernick's form is (6k + 1)(12k + 1)(18k + 1) with all three factors prime.
    The search starts at the largest k whose product is below 2^64 and moves
    down. Korselt's criterion is checked for each number found.
    """

    def product(k):
        return (6 * k + 1) * (12 * k + 1) * (18 * k + 1)

    # The product is about 1296 * k^3. Start a little above the real limit and
    # step down, so a rounding error in the cube root cannot skip a value.
    k = int((VALUE_LIMIT / 1296) ** (1 / 3)) + 2
    if product(k) < VALUE_LIMIT:
        raise DisagreementError(
            "The starting point of the search for Chernick's Carmichael numbers is too low."
        )
    while product(k) >= VALUE_LIMIT:
        k -= 1

    numbers = []
    while len(numbers) < count and k >= 1:
        factors = (6 * k + 1, 12 * k + 1, 18 * k + 1)
        if all(is_prime(factor) for factor in factors):
            number = product(k)
            if any((number - 1) % (factor - 1) for factor in factors):
                raise DisagreementError(f"{number} does not meet Korselt's criterion.")
            numbers.append(number)
        k -= 1
    if len(numbers) < count:
        raise DisagreementError(f"Found fewer than {count:,} Carmichael numbers of Chernick's form.")
    return numbers


def prime_square_values(sieve, primes_below_square_root_limit):
    """Return squares of the largest primes below 2^32 and of the primes below 1,000."""
    values = {p * p for p in primes_below_square_root_limit[:PRIME_SQUARE_LARGE_COUNT]}
    values.update(p * p for p in range(2, PRIME_SQUARE_SMALL_LIMIT) if sieve[p])
    return values


def random_integer_with_bits(rng, bits):
    """Return a pseudo-random integer whose binary form has exactly this many bits."""
    if bits == 1:
        return 1
    return (1 << (bits - 1)) | rng.getrandbits(bits - 1)


def random_prime_with_bits(rng, bits):
    """Return a pseudo-random prime whose binary form has exactly this many bits.

    Draws a random odd number of that size and takes the first prime at or
    above it. Draws again when that prime needs more bits.
    """
    while True:
        candidate = random_integer_with_bits(rng, bits) | 1
        prime = candidate if is_prime(candidate) else next_prime(candidate)
        if prime.bit_length() == bits:
            return prime


def consecutive_semiprime_values(primes_below_square_root_limit):
    """Return products of neighboring primes just below 2^32."""
    primes = primes_below_square_root_limit
    return {primes[i] * primes[i + 1] for i in range(SEMIPRIME_CONSECUTIVE_COUNT)}


def random_semiprime_values(rng):
    """Return pseudo-random products of two different primes.

    The first prime has 20 to 32 bits. The second is chosen so that the
    product has 60 to 64 bits, which keeps every product below 2^64.
    """
    values = set()
    while len(values) < SEMIPRIME_RANDOM_COUNT:
        factor_bits = rng.randrange(SEMIPRIME_FIRST_FACTOR_BITS[0], SEMIPRIME_FIRST_FACTOR_BITS[1] + 1)
        p = random_prime_with_bits(rng, factor_bits)
        product_bits = rng.randrange(SEMIPRIME_PRODUCT_BITS[0], SEMIPRIME_PRODUCT_BITS[1] + 1)
        # q must satisfy 2^(product_bits - 1) <= p * q < 2^product_bits.
        lowest = -(-(1 << (product_bits - 1)) // p)
        highest = ((1 << product_bits) - 1) // p
        start = rng.randrange(lowest, highest + 1)
        q = start if is_prime(start) else next_prime(start)
        if q > highest or q == p:
            continue
        values.add(p * q)
    return values


def mersenne_and_fermat_values():
    """Return the numbers 2^k - 1 and 2^(2^j) + 1 that fit in 64 bits."""
    values = {2**exponent - 1 for exponent in MERSENNE_EXPONENTS}
    values.update(2 ** (2**index) + 1 for index in FERMAT_INDEXES)
    return values


def random_prime_values(rng):
    """Return pseudo-random primes, the same number for each bit length."""
    values = set()
    for bits in RANDOM_PRIME_BIT_LENGTHS:
        primes = set()
        while len(primes) < RANDOM_PRIMES_PER_BIT_LENGTH:
            primes.add(random_prime_with_bits(rng, bits))
        values.update(primes)
    return values


def random_values(rng):
    """Return pseudo-random integers, the same number for each bit length.

    A bit length with too few different integers contributes all of them.
    """
    values = set()
    for bits in RANDOM_BIT_LENGTHS:
        available = 1 << (bits - 1)
        if available <= RANDOM_VALUES_PER_BIT_LENGTH:
            values.update(range(available, 2 * available))
            continue
        drawn = set()
        while len(drawn) < RANDOM_VALUES_PER_BIT_LENGTH:
            drawn.add(random_integer_with_bits(rng, bits))
        values.update(drawn)
    return values


### Expected Results and Their Confirmation ###


def assign_categories(values_by_category):
    """Give each value the first category that lists it.

    Parameters:
        values_by_category: a dict from category name to a set of values.

    Returns a list of (category, value), ordered by CATEGORY_ORDER and then by
    value. Raises DisagreementError when a value does not fit in 64 bits.
    """
    assigned = []
    seen = set()
    for category in CATEGORY_ORDER:
        for value in sorted(values_by_category[category]):
            if not 0 <= value < VALUE_LIMIT:
                raise DisagreementError(f"The value {value} in category {category} does not fit in 64 bits.")
            if value not in seen:
                seen.add(value)
                assigned.append((category, value))
    return assigned


def compute_rows(assigned):
    """Return (value, isprime, previous prime, next prime, category) for each value."""
    return [
        (value, 1 if is_prime(value) else 0, previous_prime(value), next_prime(value), category)
        for category, value in assigned
    ]


def confirm_rows_with_sieve(rows, sieve):
    """Check every expected answer that is below the sieve limit against the sieve.

    Returns the number of rows where the sieve confirmed at least one answer.
    """
    limit = len(sieve)
    confirmed = 0
    for value, flag, previous, following, _category in rows:
        touched = False
        if value < limit:
            touched = True
            if sieve[value] != flag:
                raise DisagreementError(f"The sieve disagrees about whether {value} is prime.")
        if previous is None:
            if sieve_has_prime_between(sieve, -1, value):
                raise DisagreementError(f"The sieve finds a prime below {value}, but none was reported.")
        elif previous < limit:
            touched = True
            if not sieve[previous] or sieve_has_prime_between(sieve, previous, value):
                raise DisagreementError(f"The sieve disagrees about the previous prime of {value}.")
        if following < limit:
            touched = True
            if not sieve[following] or sieve_has_prime_between(sieve, value, following):
                raise DisagreementError(f"The sieve disagrees about the next prime of {value}.")
        elif sieve_has_prime_between(sieve, value, limit):
            raise DisagreementError(f"The sieve disagrees about the next prime of {value}.")
        if touched:
            confirmed += 1
    return confirmed


def confirm_large_results(rows, sieve, trial_primes):
    """Confirm the answers at or above the sieve limit with two other methods.

    Every value below 2^64 must get the same answer from the Baillie-PSW test
    as from is_prime. Every reported prime must pass the strong Lucas test and
    must have a primality proof from prove_prime.

    Returns (number of values compared with Baillie-PSW, number of primes proven).
    """
    limit = len(sieve)
    large_values = 0
    large_primes = set()
    for value, flag, previous, following, _category in rows:
        if value >= limit:
            large_values += 1
            if is_baillie_psw_probable_prime(value) != bool(flag):
                raise DisagreementError(
                    f"The Baillie-PSW test and the Miller-Rabin test disagree about {value}."
                )
            if flag:
                large_primes.add(value)
        if previous is not None and previous >= limit:
            large_primes.add(previous)
        if following >= limit:
            large_primes.add(following)

    proven = set()
    for prime in sorted(large_primes):
        if not is_strong_lucas_probable_prime(prime):
            raise DisagreementError(
                f"The strong Lucas test and the Miller-Rabin test disagree about {prime}."
            )
        if not prove_prime(prime, sieve, trial_primes, proven):
            raise DisagreementError(
                f"The primality proof shows that {prime} is composite, but it was reported as prime."
            )
    return large_values, len(large_primes)


def format_csv(rows):
    """Return the file content as bytes: a header line, then one line per row."""
    lines = [",".join(CSV_HEADER)]
    for value, flag, previous, following, category in rows:
        previous_text = "" if previous is None else str(previous)
        lines.append(f"{value},{flag},{previous_text},{following},{category}")
    return ("\n".join(lines) + "\n").encode("ascii")


### Main Program ###


def build_test_vectors(skip_dataset_check):
    """Compute and confirm every row.

    Parameters:
        skip_dataset_check: True to leave out the comparison with
            data/prime-tests-small.csv, which is the only file this reads.

    Returns (file content as bytes, list of summary lines for the person
    running the script). Raises DisagreementError when two methods disagree,
    and InputError when the small dataset cannot be used.
    """
    started = time.monotonic()

    def progress(message):
        report_progress(f"[{time.monotonic() - started:6.1f} s] {message}")

    ### Validate Configuration ###
    # Each of these ranges is read from the sieve, so the sieve must cover it.
    ranges_inside_sieve = (
        EXHAUSTIVE_COMPARISON_LIMIT,
        LUCAS_SELF_CHECK_LIMIT,
        MAXIMAL_GAP_START_LIMIT,
        PSEUDOPRIME_SEARCH_LIMIT,
        CARMICHAEL_SEARCH_LIMIT,
        PRIME_SQUARE_SMALL_LIMIT,
        PROOF_TRIAL_DIVISION_LIMIT,
    )
    if max(ranges_inside_sieve) > SIEVE_LIMIT:
        raise DisagreementError("A limit in the configuration of this script is larger than the sieve limit.")

    ### Build the Sieve ###
    progress(f"Building the sieve of primes below {SIEVE_LIMIT:,}.")
    sieve = build_sieve(SIEVE_LIMIT)
    trial_primes = [p for p in range(2, PROOF_TRIAL_DIVISION_LIMIT) if sieve[p]]

    ### Check the Primality Tests ###
    progress(
        "Comparing the Miller-Rabin test with the sieve for every integer below "
        f"{EXHAUSTIVE_COMPARISON_LIMIT:,}."
    )
    compare_miller_rabin_with_sieve(sieve, EXHAUSTIVE_COMPARISON_LIMIT)

    dataset_count = 0
    if not skip_dataset_check:
        progress(f"Comparing results with {SMALL_DATASET_PATH}.")
        dataset_count = compare_with_small_dataset(SMALL_DATASET_PATH)

    progress(f"Searching for base-2 pseudoprimes below {PSEUDOPRIME_SEARCH_LIMIT:,}.")
    fermat_pseudoprimes, strong_pseudoprimes = find_base_2_pseudoprimes(sieve, PSEUDOPRIME_SEARCH_LIMIT)
    known_pseudoprimes = check_known_strong_pseudoprimes()

    progress("Checking the strong Lucas test.")
    check_strong_lucas_test(sieve, LUCAS_SELF_CHECK_LIMIT, strong_pseudoprimes + known_pseudoprimes)

    ### Collect the Values for Each Category ###
    progress(f"Searching for Carmichael numbers below {CARMICHAEL_SEARCH_LIMIT:,}.")
    carmichael_numbers = find_carmichael_numbers(sieve, CARMICHAEL_SEARCH_LIMIT)
    # Every Carmichael number passes the base-2 Fermat test, so each one must
    # already be in the list from the pseudoprime search.
    missing = set(carmichael_numbers) - set(fermat_pseudoprimes)
    if CARMICHAEL_SEARCH_LIMIT <= PSEUDOPRIME_SEARCH_LIMIT and missing:
        raise DisagreementError(
            f"The Carmichael number {min(missing)} was not found by the pseudoprime search."
        )
    chernick_numbers = find_chernick_carmichael_numbers(CHERNICK_CARMICHAEL_COUNT)

    progress(f"Searching for maximal gaps that start below {MAXIMAL_GAP_START_LIMIT:,}.")
    maximal_gaps = find_maximal_gaps(sieve, MAXIMAL_GAP_START_LIMIT)
    largest_gap = check_largest_gap()

    progress("Collecting the remaining values.")
    largest_primes = primes_below(VALUE_LIMIT, LARGEST_PRIME_COUNT)
    primes_below_square_root_limit = primes_below(
        SQUARE_ROOT_LIMIT, max(PRIME_SQUARE_LARGE_COUNT, SEMIPRIME_CONSECUTIVE_COUNT + 1)
    )
    # The pseudo-random categories draw from one generator in a fixed order,
    # so the same seed always gives the same file.
    rng = random.Random(RANDOM_SEED)
    values_by_category = {
        "edge": edge_values(),
        "table-limit": table_limit_values(),
        "largest-64-bit-primes": largest_prime_values(largest_primes),
        "maximal-gap": gap_values(maximal_gaps + [largest_gap]),
        "strong-pseudoprime-base-2": set(strong_pseudoprimes) | set(known_pseudoprimes),
        "carmichael": set(carmichael_numbers) | set(chernick_numbers),
        "prime-square": prime_square_values(sieve, primes_below_square_root_limit),
        "semiprime": (
            consecutive_semiprime_values(primes_below_square_root_limit) | random_semiprime_values(rng)
        ),
        "mersenne-and-fermat": mersenne_and_fermat_values(),
        "random-prime": random_prime_values(rng),
        "random": random_values(rng),
    }

    ### Compute the Expected Results ###
    assigned = assign_categories(values_by_category)
    progress(f"Computing expected results for {plural(len(assigned), 'value')}.")
    rows = compute_rows(assigned)

    ### Confirm the Expected Results ###
    progress("Confirming results below the sieve limit with the sieve.")
    sieve_confirmed = confirm_rows_with_sieve(rows, sieve)
    progress("Confirming larger results with the Baillie-PSW test and with primality proofs.")
    large_values, proven_primes = confirm_large_results(rows, sieve, trial_primes)
    progress("All checks passed.")

    ### Summarize ###
    first_prime_above = next_prime(VALUE_LIMIT - 1)
    counts = {category: 0 for category in CATEGORY_ORDER}
    for row in rows:
        counts[row[4]] += 1
    width = max(len(category) for category in CATEGORY_ORDER)
    summary = ["Rows in each category:"]
    summary += [f"  {category:<{width}}  {counts[category]:>6,}" for category in CATEGORY_ORDER]
    if skip_dataset_check:
        dataset_line = "  The comparison with data/prime-tests-small.csv was skipped."
    else:
        dataset_line = (
            "  All three operations matched data/prime-tests-small.csv for "
            f"{plural(dataset_count, 'integer')}."
        )
    summary += [
        f"  {'total':<{width}}  {len(rows):>6,}",
        "",
        "Checks that passed:",
        "  The Miller-Rabin test matched the sieve for every integer below "
        f"{EXHAUSTIVE_COMPARISON_LIMIT:,}.",
        dataset_line,
        f"  The sieve confirmed the results below its limit in {plural(sieve_confirmed, 'row')}.",
        f"  The Baillie-PSW test matched for {plural(large_values, 'value')} above the sieve limit.",
        "  The strong Lucas test and a primality proof confirmed "
        f"{plural(proven_primes, 'prime')} above the sieve limit.",
        "",
        f"Found {plural(len(maximal_gaps), 'maximal gap')}, "
        f"{plural(len(strong_pseudoprimes), 'base-2 strong pseudoprime')}, "
        f"and {plural(len(carmichael_numbers), 'Carmichael number')} in the searched ranges.",
        f"The largest prime below 2^64 is {largest_primes[0]}.",
        f"The first prime above 2^64 is {first_prime_above}.",
    ]
    return format_csv(rows), summary


def parse_arguments(arguments):
    """Read the command line. Invalid arguments end the program with exit code 2."""
    parser = argparse.ArgumentParser(
        description=(
            "Build the test vectors for the exact library. Each row holds an integer and the "
            "expected answers for is prime, previous prime, and next prime."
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
        help="Do not compare results with data/prime-tests-small.csv.",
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
    output_path = options.output if options.output is not None else DEFAULT_OUTPUT_PATH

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
        if not options.skip_dataset_check and not SMALL_DATASET_PATH.is_file():
            raise InputError(
                f"Cannot find {SMALL_DATASET_PATH}. Restore the file from the repository, "
                "or run again with --skip-dataset-check."
            )

        ### Build and Confirm the Test Vectors ###
        content, summary = build_test_vectors(options.skip_dataset_check)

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
                    "Run this script without --check to rebuild the file."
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
