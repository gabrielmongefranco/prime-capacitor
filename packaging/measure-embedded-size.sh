#!/usr/bin/env bash
# This file is part of Prime Capacitor
# packaging/measure-embedded-size.sh
# Author(s): Gabriel Mongefranco
# Created: 2026-12-06
# Last Modified: 2026-12-07
# Summary: Compiles the library for an ARM microcontroller and prints how much
#          program memory and how much static memory it would need, which is
#          the measurement behind the guidance for Arduino boards.
# Notes: See README file for documentation and full license information.
#
# Copyright © 2026 Gabriel Mongefranco
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along
# with this program. If not, see <https://www.gnu.org/licenses/>.

set -euo pipefail

# CDPATH is unset for the move, because a search path would send cd to a
# folder of the same name elsewhere and print the path it chose.
REPOSITORY_DIRECTORY="$(unset CDPATH; cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
# The checks that keep a build folder safe to empty are shared with the
# packaging script, so they live in one file.
. "${REPOSITORY_DIRECTORY}/packaging/build-folder.sh"

PROCESSOR="${1:-cortex-m7}"
FLOATING_POINT_UNIT="${2:-fpv5-d16}"

### Check The Arguments ###

# The processor name becomes part of the build folder path, and that folder is
# deleted below, so a name holding a slash or a pair of dots would delete a
# folder somewhere else. Both names are also handed to the compiler, which
# takes a plain name and nothing more.
prime_capacitor_require_plain_name "${PROCESSOR}" "processor name" "cortex-m7"
prime_capacitor_require_plain_name "${FLOATING_POINT_UNIT}" "floating-point unit name" "fpv5-d16"

BUILD_DIRECTORY="$(prime_capacitor_claim_build_folder \
    "${REPOSITORY_DIRECTORY}" "${REPOSITORY_DIRECTORY}/build/embedded-${PROCESSOR}" \
    "build/embedded-cortex-m7")"

### Compile The Library For The Microcontroller ###

# Nothing links here. The measurement needs object code only, and a board
# supplies its own startup code and linker script.
rm -rf "${BUILD_DIRECTORY}"
mkdir -p "${BUILD_DIRECTORY}"
prime_capacitor_write_build_marker "${BUILD_DIRECTORY}"
cmake -S "${REPOSITORY_DIRECTORY}" -B "${BUILD_DIRECTORY}" \
    -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DCMAKE_TOOLCHAIN_FILE="${REPOSITORY_DIRECTORY}/packaging/toolchains/bare-metal-arm.cmake" \
    -DPRIME_CAPACITOR_EMBEDDED_CPU="${PROCESSOR}" \
    -DPRIME_CAPACITOR_EMBEDDED_FPU="${FLOATING_POINT_UNIT}" \
    -DPRIME_CAPACITOR_ENABLE_THREADS=OFF \
    -DPRIME_CAPACITOR_BUILD_TESTS=OFF \
    -DPRIME_CAPACITOR_BUILD_BENCHMARKS=OFF \
    -DPRIME_CAPACITOR_BUILD_TOOLS=OFF

cmake --build "${BUILD_DIRECTORY}" --target prime-capacitor --parallel

### Report The Memory It Would Need ###

LIBRARY_FILE="$(find "${BUILD_DIRECTORY}" -name 'libprime-capacitor.a' -print -quit)"
if [ -z "${LIBRARY_FILE}" ]; then
    echo "Error: the build produced no library file to measure." >&2
    exit 1
fi

echo
echo "Prime Capacitor compiled for ${PROCESSOR} with the ${FLOATING_POINT_UNIT} floating-point unit."
echo "Sizes are in bytes. Program memory is text plus data; static memory is data plus bss."
echo
echo "This totals every object file in the library archive, so it is an upper bound."
echo "A real program links only the parts it calls, and would come out smaller. It is"
echo "also a measure of the library alone: a board program adds its own startup code,"
echo "its linker script and the rest of its firmware on top."
echo
arm-none-eabi-size -t "${LIBRARY_FILE}" | sed -n '1p;$p'
