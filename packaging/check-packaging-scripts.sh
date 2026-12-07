#!/usr/bin/env bash
# This file is part of Prime Capacitor
# packaging/check-packaging-scripts.sh
# Author(s): Gabriel Mongefranco
# Created: 2026-12-07
# Last Modified: 2026-12-07
# Summary: Checks how the packaging scripts handle the names a caller gives
#          them: a build path holding spaces and parentheses, a path beginning
#          with a hyphen, a relative path while a folder search path is set,
#          and a target name that is not a name. It compiles one small C file
#          and builds no library, so it finishes in seconds.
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
. "${REPOSITORY_DIRECTORY}/packaging/build-folder.sh"
. "${REPOSITORY_DIRECTORY}/packaging/pkg-config-flags.sh"

### Set Up ###

WORK_DIRECTORY="$(mktemp -d)"
trap 'rm -rf "${WORK_DIRECTORY}"' EXIT

FAILURES=0

# Arguments: what was checked, the value that came out, and the value expected.
expect_equal() {
    if [ "$2" = "$3" ]; then
        echo "ok: $1"
    else
        echo "FAILED: $1" >&2
        echo "  expected: $3" >&2
        echo "  got:      $2" >&2
        FAILURES=$((FAILURES + 1))
    fi
}

### Check The Split Of pkg-config Flags ###

# A folder name is allowed to hold spaces and parentheses, and both reach the
# compiler through the flags pkg-config reports. pkg-config escapes the spaces
# and leaves the parentheses alone, so a shell reading the line back would
# split one path in two and then treat the parentheses as syntax.
echo "==> Checking the split of pkg-config flags"
AWKWARD_DIRECTORY="${WORK_DIRECTORY}/flags (check) one"
mkdir -p "${AWKWARD_DIRECTORY}/include" "${AWKWARD_DIRECTORY}/lib/pkgconfig"
cat > "${AWKWARD_DIRECTORY}/include/prime-capacitor-path-check.h" <<'HEADER'
/* Present only so that a compiler proves it received the folder name whole. */
#define PRIME_CAPACITOR_PATH_CHECK 1
HEADER
cat > "${AWKWARD_DIRECTORY}/lib/pkgconfig/prime-capacitor-path-check.pc" <<'PACKAGE_FILE'
prefix=${pcfiledir}/../..
includedir=${prefix}/include
Name: Prime Capacitor path check
Description: Reports an include folder whose name holds spaces and parentheses
Version: 0.0.0
Cflags: -I${includedir}
PACKAGE_FILE

prime_capacitor_split_pkg_config_flags "-Iexample/include -DEXAMPLE=1 -lprime-capacitor"
expect_equal "a plain line splits into three flags" "${#PKG_CONFIG_FLAGS[@]}" "3"
expect_equal "the last flag survives the end of the line" \
    "${PKG_CONFIG_FLAGS[2]}" "-lprime-capacitor"

prime_capacitor_split_pkg_config_flags 'a\ b  -Ic\(d\)e   '
expect_equal "an escaped line splits into two flags" "${#PKG_CONFIG_FLAGS[@]}" "2"
expect_equal "an escaped space stays inside its flag" "${PKG_CONFIG_FLAGS[0]}" "a b"
expect_equal "escaped parentheses stay inside their flag" \
    "${PKG_CONFIG_FLAGS[1]}" "-Ic(d)e"

if command -v pkg-config >/dev/null 2>&1 && command -v cc >/dev/null 2>&1; then
    # The round trip through pkg-config and a real compiler is the check that
    # matters: the header is found only if the folder name arrived whole.
    PATH_CHECK_OUTPUT="$(PKG_CONFIG_PATH="${AWKWARD_DIRECTORY}/lib/pkgconfig" \
        pkg-config --cflags prime-capacitor-path-check)"
    prime_capacitor_split_pkg_config_flags "${PATH_CHECK_OUTPUT}"
    expect_equal "pkg-config reports one include flag for the awkward folder" \
        "${#PKG_CONFIG_FLAGS[@]}" "1"
    cat > "${WORK_DIRECTORY}/path-check.c" <<'SOURCE'
#include <prime-capacitor-path-check.h>

int main(void)
{
    return PRIME_CAPACITOR_PATH_CHECK - 1;
}
SOURCE
    cc -std=c99 -o "${WORK_DIRECTORY}/path-check" "${WORK_DIRECTORY}/path-check.c" \
        "${PKG_CONFIG_FLAGS[@]}"
    "${WORK_DIRECTORY}/path-check"
    echo "ok: a compiler found the header through the reported flags"
else
    echo "skipped: pkg-config or cc is not on the path"
fi

### Check The Handling Of Build Folder Names ###

echo "==> Checking the handling of build folder names"

# A folder name that begins with a hyphen is a name, not an option, and every
# command that receives it has to read it as one. The name is passed bare and
# from inside the folder that holds it, because a hyphen only looks like an
# option when it is the first character of the argument.
mkdir -p "${WORK_DIRECTORY}/hyphen"
HYPHEN_DIRECTORY="$(cd "${WORK_DIRECTORY}/hyphen" \
    && prime_capacitor_claim_build_folder \
        "${REPOSITORY_DIRECTORY}" "-check-build" "build/example")"
expect_equal "a folder name beginning with a hyphen is claimed" \
    "${HYPHEN_DIRECTORY}" "$(cd "${WORK_DIRECTORY}/hyphen" && pwd -P)/-check-build"

# A search path for cd must not change which folder a relative name means.
mkdir -p "${WORK_DIRECTORY}/elsewhere/candidate" "${WORK_DIRECTORY}/here"
SEARCH_PATH_DIRECTORY="$(cd "${WORK_DIRECTORY}/here" \
    && CDPATH="${WORK_DIRECTORY}/elsewhere" prime_capacitor_claim_build_folder \
        "${REPOSITORY_DIRECTORY}" "candidate" "build/example")"
expect_equal "a relative folder name is read against the caller's folder" \
    "${SEARCH_PATH_DIRECTORY}" "$(cd "${WORK_DIRECTORY}/here" && pwd -P)/candidate"

### Check The Target Name ###

# The target name reaches a filesystem path, so the script has to refuse one
# that is a path rather than a name, and refuse it before it builds anything.
echo "==> Checking the target name"
TARGET_BUILD_DIRECTORY="${WORK_DIRECTORY}/target-name-check"
set +e
TARGET_MESSAGE="$(bash "${REPOSITORY_DIRECTORY}/packaging/build-package.sh" \
    --target linux/x86_64 --link static --skip-smoke-test \
    --build-directory "${TARGET_BUILD_DIRECTORY}" 2>&1)"
TARGET_STATUS="$?"
set -e
expect_equal "a target name holding a path separator is refused" "${TARGET_STATUS}" "2"
case "${TARGET_MESSAGE}" in
    *"is not a target name this script accepts"*)
        echo "ok: the refusal says what is wrong with the name"
        ;;
    *)
        echo "FAILED: the refusal did not name the problem" >&2
        echo "${TARGET_MESSAGE}" >&2
        FAILURES=$((FAILURES + 1))
        ;;
esac
if [ -d "${TARGET_BUILD_DIRECTORY}" ]; then
    echo "FAILED: the refused name created a build folder at ${TARGET_BUILD_DIRECTORY}" >&2
    FAILURES=$((FAILURES + 1))
else
    echo "ok: nothing was built or created for the refused name"
fi

# An accepted name still works, which keeps the check above from passing
# because the script refuses everything.
bash "${REPOSITORY_DIRECTORY}/packaging/build-package.sh" --help >/dev/null
prime_capacitor_require_plain_name "linux-x86_64" "target name" "linux-x86_64"
echo "ok: an ordinary target name is accepted"

### Report ###

echo
if [ "${FAILURES}" -gt 0 ]; then
    echo "${FAILURES} check(s) failed." >&2
    exit 1
fi
echo "Every check passed."
