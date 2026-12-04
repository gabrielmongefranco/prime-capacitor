#!/usr/bin/env python3
"""
Summary: Builds the project in optimized mode and runs the benchmarks: the
benchmark program, and optionally the storage measurement. Prints one plain-text
report with the computer's details, so that the tables in docs/benchmarks.md
can be updated from a single run.

This file is part of Prime Capacitor
run-benchmarks.py

Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-02
Notes: See README file for documentation and full license information.

Usage:
    python3 tools/run-benchmarks.py
    python3 tools/run-benchmarks.py --quick
    python3 tools/run-benchmarks.py --storage-limit 1000000000 --output report.txt
    python3 tools/run-benchmarks.py --build-folder build-benchmarks --compiler clang++
    python3 tools/run-benchmarks.py --maximum-proof-bits 1024

The full benchmark takes about 13 minutes on a processor with the AVX-512 IFMA
instructions and about 35 minutes without them, most of it in the section on
primality proofs up to 2,048 bits. --maximum-proof-bits limits that section,
and 0 leaves it out, so the rest takes about a minute. --quick runs short
batches whose times are too noisy to quote. --storage-limit adds the storage measurement for
the primes below that limit, which takes about two minutes for 10^9.

Exit codes:
    0  Every step finished and the report was written.
    1  A build step or a benchmark failed, or the report could not be written.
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
import datetime
import os
import platform
import subprocess
import sys
from pathlib import Path

__author__ = "Gabriel Mongefranco"
__copyright__ = "Copyright (C) 2026 Gabriel Mongefranco"
__license__ = "GPLv3 or later"
__date__ = "2026-11-29"


### Configuration ###

REPOSITORY_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BUILD_FOLDER = REPOSITORY_ROOT / "build-benchmarks"


def parse_arguments(arguments):
    """Read the command line. Exits with code 2 when it is not valid."""
    parser = argparse.ArgumentParser(description="Build the project and run the benchmarks.")
    parser.add_argument("--quick", action="store_true", help="Run short batches. The times are too noisy to quote.")
    parser.add_argument("--storage-limit", type=int, help="Also measure storage formats for the primes below this number.")
    parser.add_argument("--build-folder", type=Path, default=DEFAULT_BUILD_FOLDER,
                        help=f"Folder for the optimized build (default: {DEFAULT_BUILD_FOLDER}).")
    parser.add_argument("--compiler", help="C++ compiler to build with, such as g++ or clang++.")
    parser.add_argument("--output", type=Path, help="Also write the report to this file.")
    parser.add_argument("--maximum-proof-bits", type=int,
                        help="Time the primality proofs only up to this many bits, from 0 to 4096. "
                             "0 leaves them out. The benchmark's default is 2048.")
    options = parser.parse_args(arguments)
    if options.maximum_proof_bits is not None and not 0 <= options.maximum_proof_bits <= 4096:
        parser.error("the maximum proof size must be from 0 to 4,096 bits")
    if options.storage_limit is not None and not 30 <= options.storage_limit <= 100_000_000_000:
        parser.error("the storage limit must be from 30 to 100,000,000,000")
    return options


def run(command, description):
    """Run a command given as a list of arguments and return its output.

    Raises RuntimeError with the command's error text when it fails.
    """
    print(f"{description}...", file=sys.stderr)
    completed = subprocess.run(command, capture_output=True, text=True, check=False)
    if completed.returncode != 0:
        details = (completed.stderr or completed.stdout).strip().splitlines()[-20:]
        raise RuntimeError(f"{description} failed:\n" + "\n".join(details))
    return completed.stdout


def processor_name():
    """The processor model, where the operating system reports it."""
    cpu_information = Path("/proc/cpuinfo")
    if cpu_information.is_file():
        for line in cpu_information.read_text(errors="replace").splitlines():
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    return platform.processor() or "unknown"


def program_path(build_folder, name):
    """The path of a built program. Multi-configuration generators add a Release folder."""
    suffix = ".exe" if os.name == "nt" else ""
    for candidate in (build_folder / "bin" / f"{name}{suffix}", build_folder / "bin" / "Release" / f"{name}{suffix}"):
        if candidate.is_file():
            return candidate
    raise RuntimeError(f"Cannot find {name} in {build_folder / 'bin'}. Check the build output above.")


def main(arguments=None):
    """Build, run the benchmarks, and print the report. Returns the exit code."""
    options = parse_arguments(arguments)
    report = []
    try:
        ### Build ###
        configure = ["cmake", "-S", str(REPOSITORY_ROOT), "-B", str(options.build_folder),
                     "-DCMAKE_BUILD_TYPE=Release", "-DPRIME_CAPACITOR_BUILD_TESTS=OFF"]
        if options.compiler:
            configure.append(f"-DCMAKE_CXX_COMPILER={options.compiler}")
        run(configure, "Configuring an optimized build")
        run(["cmake", "--build", str(options.build_folder), "--config", "Release", "--parallel"], "Building")

        ### Run The Benchmarks ###
        report.append(f"Date (UTC): {datetime.datetime.now(datetime.timezone.utc):%Y-%m-%d %H:%M}")
        report.append(f"Processor: {processor_name()}")
        report.append(f"Operating system: {platform.system()} {platform.release()}")
        report.append("")
        benchmark = [str(program_path(options.build_folder, "prime-capacitor-benchmark"))]
        if options.quick:
            benchmark.append("--quick")
        if options.maximum_proof_bits is not None:
            benchmark += ["--maximum-proof-bits", str(options.maximum_proof_bits)]
        report.append(run(benchmark, "Running the benchmark program").rstrip())

        if options.storage_limit is not None:
            storage_program = program_path(options.build_folder, "prime-capacitor-storage")
            report.append("")
            report.append(run([sys.executable, str(REPOSITORY_ROOT / "tools" / "measure-storage.py"),
                               "--limit", str(options.storage_limit), "--program", str(storage_program)],
                              "Measuring storage formats").rstrip())
    except (OSError, RuntimeError) as error:
        print(error, file=sys.stderr)
        return 1

    ### Write The Report ###
    text = "\n".join(report) + "\n"
    print(text, end="")
    if options.output:
        try:
            options.output.write_text(text)
        except OSError as error:
            print(f"Could not write the report to {options.output}: {error}", file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
