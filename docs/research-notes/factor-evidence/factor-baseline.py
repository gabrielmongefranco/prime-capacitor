# This file is part of Prime Capacitor
# factor-baseline.py
# Author(s): Gabriel Mongefranco
# Created: 2026-12-07
# Last Modified: 2026-12-27
# Summary: Checks primality and factorization results for two synthetic inputs.
# Notes: See README file for documentation and full license information.
#
# Copyright © 2026 Gabriel Mongefranco
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or (at your
# option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along
# with this program. If not, see <https://www.gnu.org/licenses/>.

"""Check the two factor evidence examples against a local shared library."""

import argparse
import ctypes as c
import hashlib
import math
from pathlib import Path
import platform
import statistics
import time


PC_OK = 0
PC_PART_PRIME = 0
PC_PART_COMPOSITE = 1
PC_PART_UNKNOWN = 2
PART_NAMES = {
    PC_PART_PRIME: "prime",
    PC_PART_COMPOSITE: "composite",
    PC_PART_UNKNOWN: "unknown",
}


class FactorOptions(c.Structure):
    """Mirror pc_factor_options from the public C header.

    The layout must match the header of the library being loaded.
    pc_factor_options_default writes the whole struct, so a mirror that is
    too short would be written past its end. struct_size is what the library
    reads to tell one layout from another; it was added in version 0.6.0,
    together with the certified_orders field.
    """

    _fields_ = [
        ("struct_size", c.c_size_t),
        ("trial_division_bound", c.c_uint64),
        ("search_digits", c.c_uint32),
        ("maximum_proof_bits", c.c_uint32),
        ("thread_count", c.c_uint32),
        ("certified_orders", c.c_void_p),
    ]


FactorVisitor = c.CFUNCTYPE(c.c_int, c.c_void_p, c.c_size_t, c.c_uint32,
                          c.c_int, c.c_void_p)


def _load_library(path):
    library = c.CDLL(str(path))
    library.pc_version_string.argtypes = []
    library.pc_version_string.restype = c.c_char_p
    library.pc_is_prime_u64.argtypes = [c.c_uint64]
    library.pc_is_prime_u64.restype = c.c_bool
    library.pc_is_prime_decimal.argtypes = [
        c.c_char_p, c.c_size_t, c.c_size_t, c.POINTER(c.c_bool),
    ]
    library.pc_is_prime_decimal.restype = c.c_int
    library.pc_factor_options_default.argtypes = [c.POINTER(FactorOptions)]
    library.pc_factor_options_default.restype = None
    library.pc_factor_decimal.argtypes = [
        c.c_char_p, c.c_size_t, c.c_size_t, c.POINTER(FactorOptions),
        FactorVisitor, c.c_void_p,
    ]
    library.pc_factor_decimal.restype = c.c_int
    return library


def _require(condition, message):
    if not condition:
        raise RuntimeError(message)


def _timed_call(function, *arguments):
    wall_start = time.perf_counter()
    cpu_start = time.process_time()
    result = function(*arguments)
    return result, time.process_time() - cpu_start, time.perf_counter() - wall_start


def _is_prime(library, value):
    text = str(value).encode("ascii")
    result = c.c_bool()
    status, cpu, wall = _timed_call(library.pc_is_prime_decimal, text, len(text),
                                    value.bit_length(), c.byref(result))
    _require(status == PC_OK, f"pc_is_prime_decimal returned status {status}.")
    return result.value, cpu, wall


def _factor(library, value, options):
    text = str(value).encode("ascii")
    parts = []
    callback_failed = False

    @FactorVisitor
    def visit(digits, length, exponent, status, _user_data):
        nonlocal callback_failed
        if not digits or not 0 < length <= len(text):
            callback_failed = True
            return 1
        # Copy the text during the callback. The library owns the buffer.
        part_text = c.string_at(digits, length)
        if not part_text.isdigit() or not exponent or status not in PART_NAMES:
            callback_failed = True
            return 1
        parts.append((int(part_text), exponent, status))
        return 0

    status, cpu, wall = _timed_call(library.pc_factor_decimal, text, len(text),
                                    value.bit_length(), c.byref(options), visit, None)
    _require(status == PC_OK, f"pc_factor_decimal returned status {status}.")
    _require(not callback_failed, "The factor callback returned an invalid part.")
    product = 1
    for part, exponent, _status in parts:
        _require(exponent <= value.bit_length(), "The factor exponent exceeds the input size.")
        product *= part ** exponent
    _require(product == value, "The returned parts do not multiply to the input.")
    return parts, cpu, wall


def _print_parts(label, parts, cpu, wall, short_names):
    print(f"{label} CPU {cpu:.9f} s, wall {wall:.9f} s")
    for value, exponent, status in parts:
        name = short_names.get(value)
        print(f"  {name if name is not None else value}, exponent {exponent}, {PART_NAMES[status]}")


def _check_examples(library):
    # ### Check the Mersenne input ###
    mersenne_exponent = 9941
    mersenne = (1 << mersenne_exponent) - 1
    cpu_samples = []
    for sample in range(1, 4):
        prime, cpu, wall = _is_prime(library, mersenne)
        _require(prime, "The standalone primality test did not prove M9941 prime.")
        cpu_samples.append(cpu)
        print(f"M9941 is prime, sample {sample}. CPU {cpu:.9f} s, wall {wall:.9f} s")
    print(f"M9941 standalone median CPU {statistics.median(cpu_samples):.9f} s")

    options = FactorOptions()
    library.pc_factor_options_default(c.byref(options))
    options.maximum_proof_bits = mersenne_exponent
    print(f"Factor options for 3 * M9941. Trial bound {options.trial_division_bound}, "
          f"search digits {options.search_digits}, proof bits {options.maximum_proof_bits}, "
          f"threads {options.thread_count}.")
    parts, cpu, wall = _factor(library, 3 * mersenne, options)
    # The proof budget of 9,941 bits lets the Lucas-Lehmer test settle M9941,
    # even though the part is above the 8,192-bit screening limit. Libraries
    # built before that step reported the part as unknown here.
    _require(parts == [(3, 1, PC_PART_PRIME), (mersenne, 1, PC_PART_PRIME)],
             "The factor result for 3 * M9941 differs from the baseline.")
    _print_parts("Factor 3 * M9941.", parts, cpu, wall, {mersenne: "M9941"})

    # ### Check the composite input and its witness ###
    composite = ((1 << 122) - 1) // 3
    prime, cpu, wall = _is_prime(library, composite)
    _require(not prime, "The standalone primality test accepted the composite fixture.")
    print(f"The 121-bit fixture is composite. CPU {cpu:.9f} s, wall {wall:.9f} s")

    library.pc_factor_options_default(c.byref(options))
    options.search_digits = 0
    print(f"Factor options for the 121-bit fixture. Trial bound {options.trial_division_bound}, "
          f"search digits {options.search_digits}, proof bits {options.maximum_proof_bits}, "
          f"threads {options.thread_count}.")
    parts, cpu, wall = _factor(library, composite, options)
    _require(parts == [(composite, 1, PC_PART_COMPOSITE)],
             "The factor result for the 121-bit fixture differs from the baseline.")
    _print_parts("Factor the 121-bit fixture.", parts, cpu, wall, {})

    odd_part, remainder = divmod(composite - 1, 4)
    residue = pow(2, odd_part, composite)
    _require(remainder == 0 and odd_part % 2 == 1 and 1 < residue < composite - 1
             and pow(residue, 2, composite) == 1,
             "The base-2 residue is not a nontrivial square root of 1.")
    factors = math.gcd(residue - 1, composite), math.gcd(residue + 1, composite)
    _require(factors == (2305843009213693951, 768614336404564651)
             and factors[0] * factors[1] == composite
             and all(library.pc_is_prime_u64(value) for value in factors),
             "The two greatest common divisors did not yield the expected prime factors.")
    print(f"Base-2 residue before squaring to 1 modulo the fixture = {residue}")
    print(f"Exact factors from the residue = {factors[0]} * {factors[1]}")
    print("All result checks passed.")


def main():
    """Load the named shared library and report checked results and timings."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path,
                        help="path to a trusted Prime Capacitor shared library")
    arguments = parser.parse_args()
    try:
        path = arguments.library.resolve(strict=True)
        _require(path.is_file(), "Give the path to a Prime Capacitor shared library file.")
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        library = _load_library(path)
    except (AttributeError, OSError):
        parser.error("Could not load the shared library. Check the file path and its dependencies.")
    except RuntimeError as error:
        parser.error(str(error))

    print(f"Prime Capacitor {library.pc_version_string().decode('ascii')}")
    print(f"Library SHA-256 {digest}")
    print(f"Python {platform.python_version()} on {platform.system()} {platform.machine()}")
    try:
        _check_examples(library)
    except RuntimeError as error:
        parser.exit(1, f"Error. {error}\n")


if __name__ == "__main__":
    main()
