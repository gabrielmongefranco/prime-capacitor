#!/usr/bin/env python3
"""
Summary: Measures ways to store every prime below a limit and prints the
results as a Markdown table: decimal text, the Elias-Fano code, a bitmap, gaps
between primes, the bitmap and the gaps compressed with xz, and two coin-flip
estimates. It runs the prime-capacitor-storage program to build the bitmap and
compresses with Python's lzma module, which writes the xz format.

This file is part of Prime Capacitor
measure-storage.py

Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Notes: See README file for documentation and full license information.

Usage:
    python3 tools/measure-storage.py --limit 1000000000
    python3 tools/measure-storage.py --limit 10000000000 --program build/bin/prime-capacitor-storage

The coin-flip estimate is the smallest size possible if each bit of the bitmap
were an independent random bit with the same share of ones. Compression uses xz
preset 9, the same as "xz -9". A limit of 10^9 takes about a minute and 150 MB
of memory; 10^10 takes several minutes and about 1.5 GB.

Exit codes:
    0  The table was printed.
    1  The storage program failed or could not be found.
    2  The command-line arguments were not valid.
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
import lzma
import subprocess
import sys
import tempfile
from pathlib import Path

__author__ = "Gabriel Mongefranco"
__copyright__ = "Copyright (C) 2026 Gabriel Mongefranco"
__license__ = "GPLv3 or later"
__date__ = "2026-11-29"


### Configuration ###

REPOSITORY_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_PROGRAM = REPOSITORY_ROOT / "build" / "bin" / "prime-capacitor-storage"
XZ_PRESET = 9


def parse_arguments(arguments):
    """Read the command line. Exits with code 2 when it is not valid."""
    parser = argparse.ArgumentParser(description="Measure ways to store every prime below a limit.")
    parser.add_argument("--limit", type=int, required=True, help="Measure the primes below this number.")
    parser.add_argument(
        "--program",
        type=Path,
        default=DEFAULT_PROGRAM,
        help=f"Path of the prime-capacitor-storage program (default: {DEFAULT_PROGRAM}).",
    )
    options = parser.parse_args(arguments)
    if not 30 <= options.limit <= 100_000_000_000:
        parser.error("the limit must be from 30 to 100,000,000,000")
    return options


def run_storage_program(program, limit, folder):
    """Run the storage program and return its name=value results as integers."""
    completed = subprocess.run(
        [str(program), "--limit", str(limit), "--output-folder", str(folder)],
        capture_output=True,
        text=True,
        check=False,
    )
    if completed.returncode != 0:
        raise RuntimeError(completed.stderr.strip() or "The storage program stopped with an error.")
    results = {}
    for line in completed.stdout.splitlines():
        name, _, value = line.partition("=")
        results[name] = int(value)
    return results


def compressed_size(path):
    """The size in bytes of the file compressed with xz at XZ_PRESET."""
    return len(lzma.compress(path.read_bytes(), format=lzma.FORMAT_XZ, preset=XZ_PRESET))


def format_row(name, size_bytes, prime_count):
    """One Markdown table row with the size in MB and the bits per prime."""
    return f"| {name} | {size_bytes / 1e6:,.1f} MB | {8 * size_bytes / prime_count:.1f} |"


def main(arguments=None):
    """Measure, then print the table. Returns the exit code."""
    options = parse_arguments(arguments)
    if not options.program.is_file():
        print(
            f"Cannot find the storage program at {options.program}. Build the project first, "
            "or give its path with --program.",
            file=sys.stderr,
        )
        return 1

    ### Build The Bitmap And The Gaps ###
    with tempfile.TemporaryDirectory() as folder_name:
        folder = Path(folder_name)
        try:
            results = run_storage_program(options.program, options.limit, folder)
        except (OSError, RuntimeError) as error:
            print(f"The storage program failed: {error}", file=sys.stderr)
            return 1

        ### Compress ###
        print("Compressing the bitmap and the gaps. This can take a few minutes.", file=sys.stderr)
        bitmap_xz = compressed_size(folder / "bitmap.bin")
        gaps_xz = compressed_size(folder / "half-gaps.bin")

    ### Report ###
    count = results["prime_count"]
    rows = [
        ("Decimal text, one prime per line", results["decimal_text"]),
        ("Elias-Fano code, size taken from its formula", results["elias_fano_formula"]),
        ("Bitmap with one bit for each number not divisible by 2, 3, or 5", results["bitmap"]),
        ("Gaps between primes, half of each gap in one byte", results["half_gaps"]),
        ("Gaps between primes, half of each gap in one byte, compressed with xz", gaps_xz),
        ("The same bitmap, compressed with xz", bitmap_xz),
        ("Coin-flip estimate for that bitmap", results["coin_flip_bitmap"]),
        ("Coin-flip estimate after also removing multiples of 7, 11, 13, 17, and 19",
         results["coin_flip_without_7_to_19"]),
    ]
    rows.sort(key=lambda row: -row[1])
    print(f"Every prime below {options.limit:,}: {count:,} primes. The largest gap is {results['largest_gap']}.")
    print()
    print("| Encoding | Size | Bits per prime |")
    print("|---|---|---|")
    for name, size in rows:
        print(format_row(name, size, count))
    return 0


if __name__ == "__main__":
    sys.exit(main())
