#!/usr/bin/env python3
"""
Summary: Writes the primality certificates in data/certificates/ that the
tests of the certificate checker read: the synthetic example, a forged
certificate for a composite number that the checker must reject, and a
seeded set of generated certificates. The generated set has elliptic curve
chains of 65 to 200 bits that use only the curves y^2 = x^3 + ax (D = -4)
and y^2 = x^3 + b (D = -3), Pocklington chains of 65 to 256 bits, chains
that mix both kinds of step, and certificates of a single small step.

This file is part of Prime Capacitor
generate-test-certificates.py

Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Notes: See README file for documentation and full license information.

Usage:
    python3 tools/generate-test-certificates.py
    python3 tools/generate-test-certificates.py --output DIRECTORY
    python3 tools/generate-test-certificates.py --check DIRECTORY

Output files:
    One certificate of version 1 per file, in the format of
    docs/certificate-format.md: ASCII text with LF line endings. Each file
    carries its license as comment lines directly after the number line.
        example.txt                 One elliptic curve step, then one small step.
        forged-composite.txt        Every check passes except the point
                                    arithmetic, which fails because the
                                    number is composite.
        generated-ecpp-NN.txt       Elliptic curve chains, NN from 01 to 20.
        generated-pocklington-NN.txt  Pocklington chains, NN from 01 to 07.
        generated-mixed-NN.txt      Chains of both kinds, NN from 01 to 03.
        generated-small-NN.txt      One small step each, for 2, 3, 5 and
                                    2^64 - 59.

    The numbers of the generated chains pass the strong test to the first
    twelve prime bases. This script does not claim that they are prime: the
    certificates prove it, and the C++ test of the checker checks every file.

Exit codes:
    0  The files were written, or --check found no difference.
    1  A file could not be read or written, or --check found a difference.
    2  The command-line arguments were not valid.
    3  A certificate that this script built failed its own checks. No file
       was written.

This script needs only the Python 3 standard library and shares no code with
the C++ library. It uses a fixed seed, so every run writes the same files. It
takes about one second on one processor core.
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
import math
import random
import sys
from pathlib import Path

### Configuration ###

REPOSITORY_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT_DIRECTORY = REPOSITORY_ROOT / "data" / "certificates"

EXIT_OK = 0
EXIT_FAILURE = 1
EXIT_SELF_CHECK_FAILED = 3

# The seed of every random choice, so that each run writes the same files.
RANDOM_SEED = 20261202

TITLE_LINE = "Prime Capacitor primality certificate"
VERSION_LINE = "version 1"

# The license of the data files, as comment lines. The format allows only
# printable ASCII, so "(C)" stands for the copyright sign.
LICENSE_LINES = (
    "# This file is part of Prime Capacitor.",
    "# Copyright (C) 2026 Gabriel Mongefranco. Licensed under the GNU Free Documentation License v1.3 or later.",
    "# See <https://www.gnu.org/licenses/fdl-1.3.html> and the README file for full license information.",
)

# The bit lengths of the top numbers of the elliptic curve chains: 20 values
# from 65 to 200.
ECPP_TOP_BITS = tuple(65 + round(index * (200 - 65) / 19) for index in range(20))

# The bit lengths of the top numbers of the Pocklington chains.
POCKLINGTON_TOP_BITS = (65, 80, 96, 128, 160, 200, 256)

# The bit lengths of the top numbers of the chains that mix both kinds.
MIXED_TOP_BITS = (100, 150, 200)

# The numbers of the certificates with one small step.
SMALL_STEP_NUMBERS = (2, 3, 5, 2**64 - 59)

# The bases of the strong test that the generated numbers must pass. For a
# number below STRONG_TEST_PROOF_LIMIT, passing all of them shows that it is
# prime, which covers every number of a small step and both forged factors.
# Above that limit, passing them only selects candidates, and the C++ test
# checks every step of every written certificate.
STRONG_TEST_BASES = (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37)

# The smallest composite number that passes the strong test to every base in
# STRONG_TEST_BASES: 318665857834031151167461 = 399165290221 * 798330580441,
# about 3.19 * 10^23. tests/test-tricky-composites.cpp lists the same number.
STRONG_TEST_PROOF_LIMIT = 318665857834031151167461

# Curve orders are searched for a large prime cofactor q after removing the
# prime factors below this bound.
TRIAL_DIVISION_BOUND = 100_000

# Every step except a small step needs a number of at least 2^64.
SMALL_STEP_LIMIT = 2**64

# The most curve and point choices tried for one elliptic curve step, and the
# most chain steps tried for one top number before another is chosen.
MAXIMUM_POINT_ATTEMPTS = 2000
MAXIMUM_DESCENT_NODES = 400

# The synthetic example: one elliptic curve step for D = -4, then a small
# step. It was found with a seeded search of the same kind as this script's.
EXAMPLE_STEP = {
    "n": 77482862946038708833,
    "a": 68229687828960331792,
    "b": 0,
    "m": 77482862942051566610,
    "q": 45847847894705069,
    "x": 47796118116459351577,
    "y": 63916104924829601451,
}

# A forged certificate. Its number is 59617 * 3940428556838161, so it is
# composite. Every cheap check passes, and the small step for q is valid on
# its own, but the point arithmetic needs an inverse modulo n that does not
# exist, so the checker must reject it with point_arithmetic_failed on its x
# line.
FORGED_STEP = {
    "n": 234916529273020644337,
    "a": 9396652068997780999,
    "b": 186284853164636173238,
    "m": 234916529254686986029,
    "q": 3940428556530637,
    "x": 82622860872188986596,
    "y": 197718772963607473264,
}
FORGED_FACTORS = (59617, 3940428556838161)

ECPP_KEYS = ("n", "a", "b", "m", "q", "x", "y")
POCKLINGTON_KEYS = ("n", "q", "a")


class InputError(Exception):
    """A problem with the command line, a path or a file."""


class SelfCheckError(Exception):
    """A certificate built by this script failed one of its own checks."""


### Number Theory ###


def passes_strong_test(n, base):
    """Return True when the odd number n > 2 passes the strong test to base."""
    odd_part = n - 1
    two_power = 0
    while odd_part % 2 == 0:
        odd_part //= 2
        two_power += 1
    power = pow(base % n, odd_part, n)
    if power in (1, n - 1) or base % n == 0:
        return True
    for _ in range(two_power - 1):
        power = power * power % n
        if power == n - 1:
            return True
    return False


def passes_strong_tests(n):
    """Return True when n passes trial division by the bases and the strong
    test to each of them. Below STRONG_TEST_PROOF_LIMIT this shows that n is
    prime. At or above it, a composite n can pass, so the result only selects
    a candidate."""
    if n < 2:
        return False
    for base in STRONG_TEST_BASES:
        if n % base == 0:
            return n == base
    return all(passes_strong_test(n, base) for base in STRONG_TEST_BASES)


def primes_below(bound):
    """Return the primes below bound, from a sieve of Eratosthenes."""
    sieve = bytearray([1]) * bound
    sieve[0:2] = b"\x00\x00"
    for value in range(2, math.isqrt(bound - 1) + 1):
        if sieve[value]:
            sieve[value * value :: value] = bytearray(len(range(value * value, bound, value)))
    return [value for value in range(bound) if sieve[value]]


SMALL_PRIME_PRODUCT = math.prod(primes_below(TRIAL_DIVISION_BOUND))


def remove_small_factors(value):
    """Return value divided by all of its prime factors below
    TRIAL_DIVISION_BOUND, found with greatest common divisors."""
    common = math.gcd(value, SMALL_PRIME_PRODUCT)
    while common > 1:
        while value % common == 0:
            value //= common
        common = math.gcd(value, common)
    return value


def square_root_modulo(value, p):
    """Return a square root of value modulo the odd prime p, or None when
    value is not a square. Uses the Tonelli-Shanks method."""
    value %= p
    if value == 0:
        return 0
    if pow(value, (p - 1) // 2, p) != 1:
        return None
    odd_part, two_power = p - 1, 0
    while odd_part % 2 == 0:
        odd_part //= 2
        two_power += 1
    non_residue = 2
    while pow(non_residue, (p - 1) // 2, p) != p - 1:
        non_residue += 1
    order_bits = two_power
    generator = pow(non_residue, odd_part, p)
    error = pow(value, odd_part, p)
    root = pow(value, (odd_part + 1) // 2, p)
    while error != 1:
        steps, power = 0, error
        while power != 1:
            power = power * power % p
            steps += 1
        if steps == order_bits:
            return None
        factor = pow(generator, 1 << (order_bits - steps - 1), p)
        order_bits = steps
        generator = factor * factor % p
        error = error * generator % p
        root = root * factor % p
    return root


def solve_norm_equation(discriminant_size, p):
    """Return (u, v) with u^2 + discriminant_size * v^2 = 4p, for
    discriminant_size 3 or 4 and an odd prime p, or None when none exists.
    This is the modified algorithm of Cornacchia."""
    root = square_root_modulo(-discriminant_size, p)
    if root is None:
        return None
    # The root must have the parity of the discriminant -discriminant_size.
    if root % 2 != discriminant_size % 2:
        root = p - root
    larger, smaller = 2 * p, root
    limit = math.isqrt(4 * p)
    while smaller > limit:
        larger, smaller = smaller, larger % smaller
    remainder = 4 * p - smaller * smaller
    if remainder % discriminant_size != 0:
        return None
    v_squared = remainder // discriminant_size
    v = math.isqrt(v_squared)
    if v * v != v_squared:
        return None
    return smaller, v


def curve_orders(discriminant_size, p):
    """Return the possible orders of the curves with complex multiplication
    by the discriminant -discriminant_size modulo p: the orders of
    y^2 = x^3 + ax for 4 and of y^2 = x^3 + b for 3."""
    solution = solve_norm_equation(discriminant_size, p)
    if solution is None:
        return []
    u, v = solution
    if discriminant_size == 4:
        traces = (u, -u, 2 * v, -2 * v)
    else:
        traces = (u, -u, (u + 3 * v) // 2, -(u + 3 * v) // 2, (u - 3 * v) // 2, -(u - 3 * v) // 2)
    return sorted({p + 1 - trace for trace in traces})


def q_is_large_enough(q, n):
    """Return True when q > (n^(1/4) + 1)^2, in integers only."""
    square = (q - 1) * (q - 1)
    return square > n and (square - n) ** 2 > 16 * n * q


### Point Arithmetic ###


class ArithmeticFailure(Exception):
    """An inverse modulo n does not exist, or two points cannot be added."""


INFINITY = None


def add_points(first, second, a, n):
    """Return first + second on y^2 = x^3 + ax + b modulo n by the exact
    affine rules of the certificate format, or raise ArithmeticFailure."""
    if first is INFINITY:
        return second
    if second is INFINITY:
        return first
    x1, y1 = first
    x2, y2 = second
    if x1 != x2:
        difference = (x2 - x1) % n
        if math.gcd(difference, n) != 1:
            raise ArithmeticFailure()
        slope = (y2 - y1) * pow(difference, -1, n) % n
    elif (y1 + y2) % n == 0:
        return INFINITY
    elif y1 == y2:
        if math.gcd(2 * y1 % n, n) != 1:
            raise ArithmeticFailure()
        slope = (3 * x1 * x1 + a) * pow(2 * y1, -1, n) % n
    else:
        raise ArithmeticFailure()
    x3 = (slope * slope - x1 - x2) % n
    return x3, (slope * (x1 - x3) - y1) % n


def multiply_point(k, point, a, n):
    """Return k * point by doubling and adding from the most significant bit."""
    result = INFINITY
    for bit in bin(k)[2:]:
        result = add_points(result, result, a, n)
        if bit == "1":
            result = add_points(result, point, a, n)
    return result


### Steps ###


def find_curve_point(n, discriminant_size, m, q, rng):
    """Return (a, b, x, y) for a curve of the given kind and a point on it
    with (m/q)P not O and qR = O, or None when the search fails."""
    for _ in range(MAXIMUM_POINT_ATTEMPTS):
        coefficient = rng.randrange(1, n)
        a, b = (coefficient, 0) if discriminant_size == 4 else (0, coefficient)
        if math.gcd((4 * a**3 + 27 * b * b) % n, n) != 1:
            continue
        x = rng.randrange(1, n)
        y = square_root_modulo(x**3 + a * x + b, n)
        if not y:
            continue
        try:
            cofactor_point = multiply_point(m // q, (x, y), a, n)
            if cofactor_point is INFINITY:
                continue
            if multiply_point(q, cofactor_point, a, n) is not INFINITY:
                continue
        except ArithmeticFailure:
            return None
        return a, b, x, y
    return None


def ecpp_options(n):
    """Return (discriminant size, m, q) for every curve order of n with a
    usable cofactor q, smallest q first."""
    options = []
    for discriminant_size in (4, 3):
        for m in curve_orders(discriminant_size, n):
            q = remove_small_factors(m)
            if q < m and q_is_large_enough(q, n) and m >= 2 * q and passes_strong_tests(q):
                options.append((q, discriminant_size, m))
    return [(size, m, q) for q, size, m in sorted(options)]


def pocklington_options(n):
    """Return q for a Pocklington step from n when n - 1 has a usable large
    factor q after its small factors are removed."""
    q = remove_small_factors(n - 1)
    if q < n - 1 and 2 * q <= n - 1 and (q + 1) ** 2 > n and passes_strong_tests(q):
        return [q]
    return []


def find_pocklington_base(n, q, rng):
    """Return a base a from 2 to n - 2 that passes the Pocklington check for
    n and q, or None."""
    for _ in range(MAXIMUM_POINT_ATTEMPTS):
        a = rng.randrange(2, n - 1)
        if pow(a, n - 1, n) == 1 and math.gcd((pow(a, (n - 1) // q, n) - 1) % n, n) == 1:
            return a
    return None


def descend(n, kinds, rng, budget):
    """Return the steps of a chain from n down to a small step, or None.
    kinds is the tuple of step kinds that may be used, tried in its order.
    budget is a one-element list that counts the remaining tries."""
    if n < SMALL_STEP_LIMIT:
        return [("small", {"n": n})]
    budget[0] -= 1
    if budget[0] < 0:
        return None
    for kind in kinds:
        if kind == "ecpp":
            for discriminant_size, m, q in ecpp_options(n):
                rest = descend(q, kinds, rng, budget)
                if rest is None:
                    continue
                curve = find_curve_point(n, discriminant_size, m, q, rng)
                if curve is None:
                    continue
                a, b, x, y = curve
                return [("ecpp", {"n": n, "a": a, "b": b, "m": m, "q": q, "x": x, "y": y})] + rest
        else:
            for q in pocklington_options(n):
                rest = descend(q, kinds, rng, budget)
                if rest is None:
                    continue
                a = find_pocklington_base(n, q, rng)
                if a is None:
                    continue
                return [("pocklington", {"n": n, "q": q, "a": a})] + rest
    return None


def random_candidate(bits, rng):
    """Return a random number of exactly this many bits that passes the
    strong tests."""
    while True:
        candidate = rng.getrandbits(bits) | (1 << (bits - 1)) | 1
        if passes_strong_tests(candidate):
            return candidate


def build_descent_chain(bits, kinds, rng):
    """Return the steps of a chain whose top number has exactly this many bits."""
    while True:
        n = random_candidate(bits, rng)
        steps = descend(n, kinds, rng, [MAXIMUM_DESCENT_NODES])
        if steps is not None:
            return steps


def build_pocklington_chain(bits, rng):
    """Return the steps of a Pocklington chain built from the bottom up. Each
    number is h * q + 1 for the number q below it and an even h below q, so
    that (q + 1)^2 > n holds."""
    sizes = [bits]
    while sizes[-1] >= 65:
        sizes.append(sizes[-1] // 2 + 8)
    q = random_candidate(sizes[-1], rng)
    steps = [("small", {"n": q})]
    for size in reversed(sizes[:-1]):
        while True:
            low = ((1 << (size - 1)) + q - 1) // q
            high = ((1 << size) - 2) // q
            h = rng.randrange(low, high + 1) & ~1
            n = h * q + 1
            if h < 2 or n.bit_length() != size or not passes_strong_tests(n):
                continue
            a = find_pocklington_base(n, q, rng)
            if a is not None:
                break
        steps.insert(0, ("pocklington", {"n": n, "q": q, "a": a}))
        q = n
    return steps


### Self-Checks ###


def check_chain(steps):
    """Check the arithmetic of every step and the links between steps. Raise
    SelfCheckError when a check fails."""
    for index, (kind, values) in enumerate(steps):
        n = values["n"]
        if index + 1 < len(steps) and steps[index + 1][1]["n"] != values.get("q"):
            raise SelfCheckError(f"Step {index + 1} does not link to the step after it.")
        if kind == "small":
            if index != len(steps) - 1 or not (2 <= n < SMALL_STEP_LIMIT and passes_strong_tests(n)):
                raise SelfCheckError(f"The small step for a number of {n.bit_length()} bits is not valid.")
            continue
        if n < SMALL_STEP_LIMIT or n % 2 == 0:
            raise SelfCheckError(f"Step {index + 1} has a number out of range.")
        q = values["q"]
        if kind == "pocklington":
            a = values["a"]
            valid = (
                (n - 1) % q == 0
                and 2 * q <= n - 1
                and (q + 1) ** 2 > n
                and 2 <= a <= n - 2
                and pow(a, n - 1, n) == 1
                and math.gcd((pow(a, (n - 1) // q, n) - 1) % n, n) == 1
            )
        else:
            a, b, m, x, y = (values[key] for key in ("a", "b", "m", "x", "y"))
            valid = (
                n % 6 in (1, 5)
                and all(0 <= value < n for value in (a, b, x, y))
                and 2 <= q < n
                and math.gcd((4 * a**3 + 27 * b * b) % n, n) == 1
                and (y * y - x**3 - a * x - b) % n == 0
                and (n + 1 - m) ** 2 <= 4 * n
                and m % q == 0
                and m >= 2 * q
                and q_is_large_enough(q, n)
            )
            if valid:
                try:
                    cofactor_point = multiply_point(m // q, (x, y), a, n)
                    valid = cofactor_point is not INFINITY and multiply_point(q, cofactor_point, a, n) is INFINITY
                except ArithmeticFailure:
                    valid = False
        if not valid:
            raise SelfCheckError(f"Step {index + 1}, a {kind} step for {n.bit_length()} bits, failed its checks.")


def check_forged_certificate():
    """Check that the forged step passes every cheap check and fails only in
    the point arithmetic, and that its number is the product of its factors."""
    values = FORGED_STEP
    n, a, b, m, q, x, y = (values[key] for key in ECPP_KEYS)
    if math.prod(FORGED_FACTORS) != n or not all(
        factor < STRONG_TEST_PROOF_LIMIT and passes_strong_tests(factor) for factor in FORGED_FACTORS
    ):
        raise SelfCheckError("The number of the forged certificate is not the product of its two prime factors.")
    cheap_checks_pass = (
        n % 6 in (1, 5)
        and all(0 <= value < n for value in (a, b, x, y))
        and math.gcd((4 * a**3 + 27 * b * b) % n, n) == 1
        and (y * y - x**3 - a * x - b) % n == 0
        and (n + 1 - m) ** 2 <= 4 * n
        and m % q == 0
        and m >= 2 * q
        and q_is_large_enough(q, n)
        and passes_strong_tests(q)
    )
    if not cheap_checks_pass:
        raise SelfCheckError("The forged certificate fails a check before its point arithmetic.")
    try:
        multiply_point(q, multiply_point(m // q, (x, y), a, n), a, n)
    except ArithmeticFailure:
        return
    raise SelfCheckError("The point arithmetic of the forged certificate does not fail.")


### Certificate Text ###


def certificate_text(steps, comment_lines):
    """Return the text of a certificate of version 1 for these steps."""
    lines = [TITLE_LINE, VERSION_LINE, f"n {steps[0][1]['n']}", *LICENSE_LINES, *comment_lines]
    for kind, values in steps:
        lines.append(f"step {kind}")
        keys = {"ecpp": ECPP_KEYS, "pocklington": POCKLINGTON_KEYS, "small": ("n",)}[kind]
        lines.extend(f"{key} {values[key]}" for key in keys)
    lines.append("end")
    return ("\n".join(lines) + "\n").encode("ascii")


def describe(steps):
    """Return a comment line that describes a generated chain."""
    counts = {}
    for kind, _ in steps:
        counts[kind] = counts.get(kind, 0) + 1
    parts = []
    for kind in ("ecpp", "pocklington", "small"):
        if kind in counts:
            word = "step" if counts[kind] == 1 else "steps"
            parts.append(f"{counts[kind]} {kind} {word}")
    bits = steps[0][1]["n"].bit_length()
    return f"# Generated test certificate for a number of {bits} bits: {', '.join(parts)}."


def build_certificates():
    """Return a dictionary from file name to file content for every
    certificate, after the self-checks of each."""
    rng = random.Random(RANDOM_SEED)
    files = {}

    example_steps = [("ecpp", dict(EXAMPLE_STEP)), ("small", {"n": EXAMPLE_STEP["q"]})]
    check_chain(example_steps)
    files["example.txt"] = certificate_text(
        example_steps, ["# Synthetic example: one elliptic curve step, then one small step."]
    )

    check_forged_certificate()
    files["forged-composite.txt"] = certificate_text(
        [("ecpp", dict(FORGED_STEP)), ("small", {"n": FORGED_STEP["q"]})], []
    )

    groups = (
        ("ecpp", ECPP_TOP_BITS, lambda bits: build_descent_chain(bits, ("ecpp",), rng)),
        ("pocklington", POCKLINGTON_TOP_BITS, lambda bits: build_pocklington_chain(bits, rng)),
        ("mixed", MIXED_TOP_BITS, lambda bits: build_descent_chain(bits, ("pocklington", "ecpp"), rng)),
    )
    for name, sizes, build in groups:
        for index, bits in enumerate(sizes, start=1):
            steps = build(bits)
            check_chain(steps)
            if name == "mixed" and len({kind for kind, _ in steps}) < 3:
                # A mixed chain must use both kinds of step above its small step.
                steps = None
                while steps is None:
                    candidate = build(bits)
                    check_chain(candidate)
                    if len({kind for kind, _ in candidate}) == 3:
                        steps = candidate
            files[f"generated-{name}-{index:02d}.txt"] = certificate_text(steps, [describe(steps)])

    for index, n in enumerate(SMALL_STEP_NUMBERS, start=1):
        steps = [("small", {"n": n})]
        check_chain(steps)
        files[f"generated-small-{index:02d}.txt"] = certificate_text(steps, [describe(steps)])
    return files


### Command Line ###


def parse_arguments(arguments):
    """Read the command line. Invalid arguments end the program with exit code 2."""
    parser = argparse.ArgumentParser(
        description="Write the primality certificates that the tests of the certificate checker read."
    )
    action = parser.add_mutually_exclusive_group()
    action.add_argument(
        "--output",
        metavar="DIRECTORY",
        type=Path,
        help=f"Write the certificates to DIRECTORY. The default is {DEFAULT_OUTPUT_DIRECTORY}.",
    )
    action.add_argument(
        "--check",
        metavar="DIRECTORY",
        type=Path,
        help=(
            "Write nothing. Build the certificates in memory, compare them with the files in DIRECTORY, "
            "and report any difference, including generated files that this script does not write."
        ),
    )
    return parser.parse_args(arguments)


def main(arguments=None):
    """Run the program and return its exit code."""
    ### Load Configuration ###
    options = parse_arguments(arguments)
    directory = options.check if options.check is not None else options.output or DEFAULT_OUTPUT_DIRECTORY

    try:
        ### Validate Inputs ###
        if options.check is not None and not directory.is_dir():
            raise InputError(f"Cannot check {directory} because it is not a folder. Correct the path and run again.")
        if options.check is None and not directory.is_dir():
            raise InputError(
                f"Cannot write to {directory} because the folder does not exist. Create the folder and run again."
            )

        ### Build the Certificates ###
        files = build_certificates()

        ### Compare or Save Results ###
        if options.check is not None:
            differences = []
            for name, content in sorted(files.items()):
                path = directory / name
                try:
                    existing = path.read_bytes()
                except OSError as error:
                    differences.append(f"{name} could not be read ({error.strerror or 'no reason given'}).")
                    continue
                if existing != content:
                    differences.append(f"{name} differs from the certificate this script builds.")
            for path in sorted(directory.glob("generated-*.txt")):
                if path.name not in files:
                    differences.append(f"{path.name} is not a certificate that this script builds.")
            if differences:
                raise InputError(
                    " ".join(differences) + " Run this script without --check to write the certificates again."
                )
            print(f"All {len(files)} certificates in {directory} match the ones this script builds.")
        else:
            for name, content in sorted(files.items()):
                try:
                    (directory / name).write_bytes(content)
                except OSError as error:
                    raise InputError(f"Could not write {directory / name} ({error.strerror}).") from None
            print(f"Wrote {len(files)} certificates to {directory}.")
    except InputError as error:
        print(f"Error: {error}", file=sys.stderr)
        return EXIT_FAILURE
    except SelfCheckError as error:
        print(
            f"Error: {error} No file was written. Report this message to the project maintainers.",
            file=sys.stderr,
        )
        return EXIT_SELF_CHECK_FAILED
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
