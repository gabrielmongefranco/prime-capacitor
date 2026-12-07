#!/usr/bin/env bash
# This file is part of Prime Capacitor
# packaging/build-package.sh
# Author(s): Gabriel Mongefranco
# Created: 2026-12-06
# Last Modified: 2026-12-07
# Summary: Empties a build folder that it is allowed to delete, builds the
#          library for one target in it, installs the result into a staging
#          folder, checks that with a consumer smoke test, and writes a release
#          archive with a checksum beside it.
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

REPOSITORY_DIRECTORY="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

### Read The Arguments ###

TARGET_NAME=""
LINK_KIND="static"
TOOLCHAIN_FILE=""
BUILD_DIRECTORY=""
OUTPUT_DIRECTORY="${REPOSITORY_DIRECTORY}/packages"
RUN_SMOKE_TEST="yes"
EMULATOR_COMMAND=""
EXTRA_CMAKE_ARGUMENTS=()

usage() {
    cat <<'USAGE'
Usage: packaging/build-package.sh --target NAME [options]

Options:
  --target NAME             Name of the target, used in the archive name, such
                            as linux-x86_64. Required.
  --link static|shared      Kind of library to build. The default is static.
  --toolchain FILE          CMake toolchain file, for a cross build.
  --emulator COMMAND        Command that runs a program built for the target,
                            such as qemu-aarch64-static, for a cross build.
  --cmake-argument ARG      One more argument for the configure step. Repeatable.
  --build-directory DIR     Where to build. The default is under build/. This
                            folder is deleted before every build, so name a
                            folder of its own, not one holding anything you
                            want to keep.
  --output-directory DIR    Where to write the archive. The default is packages/.
  --skip-smoke-test         Build and archive without running the smoke test.
  --help                    Print this message.
USAGE
}

while [ "$#" -gt 0 ]; do
    # An option whose value is missing would otherwise reach the checks below
    # as an empty string, or take the next option as its value.
    case "$1" in
        --target|--link|--toolchain|--emulator|--cmake-argument|--build-directory|--output-directory)
            if [ "$#" -lt 2 ]; then
                echo "Error: $1 needs a value." >&2
                usage >&2
                exit 2
            fi
            ;;
    esac
    # A value of its own that begins with two dashes is almost certainly the
    # next option. --cmake-argument is left out, because a CMake option can
    # legitimately look like that.
    case "$1" in
        --target|--link|--toolchain|--emulator|--build-directory|--output-directory)
            case "$2" in
                --*)
                    echo "Error: $1 needs a value, and $2 looks like another option." >&2
                    usage >&2
                    exit 2
                    ;;
            esac
            ;;
    esac
    case "$1" in
        --target) TARGET_NAME="$2"; shift 2 ;;
        --link) LINK_KIND="$2"; shift 2 ;;
        --toolchain) TOOLCHAIN_FILE="$2"; shift 2 ;;
        --emulator) EMULATOR_COMMAND="$2"; shift 2 ;;
        --cmake-argument) EXTRA_CMAKE_ARGUMENTS+=("$2"); shift 2 ;;
        --build-directory) BUILD_DIRECTORY="$2"; shift 2 ;;
        --output-directory) OUTPUT_DIRECTORY="$2"; shift 2 ;;
        --skip-smoke-test) RUN_SMOKE_TEST="no"; shift ;;
        --help) usage; exit 0 ;;
        *) echo "Error: unknown argument $1" >&2; usage >&2; exit 2 ;;
    esac
done

if [ -z "${TARGET_NAME}" ]; then
    echo "Error: --target is required." >&2
    usage >&2
    exit 2
fi
if [ "${LINK_KIND}" != "static" ] && [ "${LINK_KIND}" != "shared" ]; then
    echo "Error: --link takes static or shared, not ${LINK_KIND}." >&2
    exit 2
fi
if [ -n "${TOOLCHAIN_FILE}" ]; then
    # CMake reads a relative toolchain path against the build folder, and each
    # build here has its own, so the path becomes absolute once.
    if [ ! -f "${TOOLCHAIN_FILE}" ]; then
        echo "Error: no toolchain file at ${TOOLCHAIN_FILE}." >&2
        exit 2
    fi
    TOOLCHAIN_FILE="$(cd "$(dirname "${TOOLCHAIN_FILE}")" && pwd)/$(basename "${TOOLCHAIN_FILE}")"
fi

PACKAGE_SUFFIX="${TARGET_NAME}-${LINK_KIND}"
if [ -z "${BUILD_DIRECTORY}" ]; then
    BUILD_DIRECTORY="${REPOSITORY_DIRECTORY}/build/package-${PACKAGE_SUFFIX}"
fi
# The consumer projects are configured from their own source folders, so a
# relative build path would point somewhere else by the time they read it. The
# folder has to exist before its path can be resolved, so one that does not is
# created here and removed again if a check below refuses it.
BUILD_DIRECTORY_WAS_CREATED="no"
if [ ! -d "${BUILD_DIRECTORY}" ]; then
    mkdir -p "${BUILD_DIRECTORY}"
    BUILD_DIRECTORY_WAS_CREATED="yes"
fi
# Everything in the build folder is deleted before the build starts, so the
# folder has to be one that can be thrown away. The two checks below refuse a
# folder that holds the repository, which would take the checkout with it, and
# a folder holding files this script did not create.
#
# A symbolic link is followed to the folder it names, so that a link to the
# repository is recognized as the repository, and so that the delete below
# empties the folder rather than removing the link and leaving the folder
# behind under a name nothing points to.
BUILD_DIRECTORY_AS_GIVEN="${BUILD_DIRECTORY}"
BUILD_DIRECTORY="$(cd "${BUILD_DIRECTORY}" && pwd -P)"
BUILD_MARKER_FILE="${BUILD_DIRECTORY}/.prime-capacitor-build"

# A refused folder that this script created leaves nothing behind.
undo_created_build_directory() {
    if [ "${BUILD_DIRECTORY_WAS_CREATED}" = "yes" ]; then
        rmdir "${BUILD_DIRECTORY}" 2>/dev/null || true
    fi
}

# The repository and each folder above it are compared by what they are rather
# than by how they are spelled, because one folder can have several names: a
# symbolic link, a mounted copy, or a path through either of those.
REPOSITORY_ANCESTOR="$(cd "${REPOSITORY_DIRECTORY}" && pwd -P)"
while : ; do
    if [ "${BUILD_DIRECTORY}" -ef "${REPOSITORY_ANCESTOR}" ]; then
        if [ "${BUILD_DIRECTORY_AS_GIVEN}" = "${BUILD_DIRECTORY}" ]; then
            echo "Error: ${BUILD_DIRECTORY} is the repository itself, or a folder that holds it." >&2
        else
            echo "Error: ${BUILD_DIRECTORY_AS_GIVEN} leads to ${BUILD_DIRECTORY}, which is the" >&2
            echo "repository itself, or a folder that holds it." >&2
        fi
        echo "The build folder is deleted before each build. Name a folder of its own," >&2
        echo "such as build/package-${PACKAGE_SUFFIX}." >&2
        undo_created_build_directory
        exit 2
    fi
    REPOSITORY_PARENT="$(dirname "${REPOSITORY_ANCESTOR}")"
    if [ "${REPOSITORY_PARENT}" = "${REPOSITORY_ANCESTOR}" ]; then
        break
    fi
    REPOSITORY_ANCESTOR="${REPOSITORY_PARENT}"
done

# A folder whose contents cannot be read is treated as a folder holding
# something, because the alternative is deleting what could not be seen.
if ! BUILD_DIRECTORY_CONTENTS="$(ls -A "${BUILD_DIRECTORY}" 2>/dev/null)"; then
    echo "Error: ${BUILD_DIRECTORY} cannot be read, so there is no telling what is in it." >&2
    echo "The build folder is deleted before each build. Name a folder you can read," >&2
    echo "such as build/package-${PACKAGE_SUFFIX}." >&2
    undo_created_build_directory
    exit 2
fi
# Only the marker file this script leaves behind counts as permission to
# delete the folder. A CMake cache is not enough, because a folder holding
# somebody's own build of this library has one too, and that build is the
# folder the project's own instructions tell a reader to create.
if [ -n "${BUILD_DIRECTORY_CONTENTS}" ] && [ ! -f "${BUILD_MARKER_FILE}" ]; then
    echo "Error: ${BUILD_DIRECTORY} holds files that this script did not create." >&2
    echo "It deletes the whole build folder before each build, so it uses only an empty" >&2
    echo "folder or one it has used before. Name a folder of its own, such as" >&2
    echo "build/package-${PACKAGE_SUFFIX}, or empty this one yourself first." >&2
    exit 2
fi
# The folder is recorded as this script's own before anything is deleted, so
# that a delete stopped halfway still leaves a folder a later run accepts.
: > "${BUILD_MARKER_FILE}"
STAGING_DIRECTORY="${BUILD_DIRECTORY}/staging"
SMOKE_TEST_DIRECTORY="${BUILD_DIRECTORY}/smoke-test"
C_ONLY_TEST_DIRECTORY="${BUILD_DIRECTORY}/smoke-test-c-only"

# Windows has no tar.gz convention and no shared-library search path, so the
# archive format and the smoke-test run differ there.
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) HOST_IS_WINDOWS="yes" ;;
    *) HOST_IS_WINDOWS="no" ;;
esac

### Build And Install The Library ###

if [ "${LINK_KIND}" = "shared" ]; then
    SHARED_LIBRARIES="ON"
else
    SHARED_LIBRARIES="OFF"
fi

CONFIGURE_ARGUMENTS=(
    -S "${REPOSITORY_DIRECTORY}"
    -B "${BUILD_DIRECTORY}"
    -DCMAKE_BUILD_TYPE=Release
    -DBUILD_SHARED_LIBS="${SHARED_LIBRARIES}"
    -DCMAKE_INSTALL_PREFIX="${STAGING_DIRECTORY}"
    # A relocatable archive keeps one library folder on every system, rather
    # than the lib64 or lib/<triple> name a distribution would choose.
    -DCMAKE_INSTALL_LIBDIR=lib
    # Warnings stay warnings here. A release build has to finish on every
    # compiler a target needs, including ones whose own headers warn, and the
    # test workflow is where warnings are treated as errors.
    -DPRIME_CAPACITOR_INSTALL_TOOLS=ON
    # The release build ships the library and the two tools. The test and
    # benchmark programs stay out, because the test workflow covers them.
    -DPRIME_CAPACITOR_BUILD_TESTS=OFF
    -DPRIME_CAPACITOR_BUILD_BENCHMARKS=OFF
)
if [ -n "${TOOLCHAIN_FILE}" ]; then
    CONFIGURE_ARGUMENTS+=(-DCMAKE_TOOLCHAIN_FILE="${TOOLCHAIN_FILE}")
fi
if [ "${#EXTRA_CMAKE_ARGUMENTS[@]}" -gt 0 ]; then
    CONFIGURE_ARGUMENTS+=("${EXTRA_CMAKE_ARGUMENTS[@]}")
fi

rm -rf "${BUILD_DIRECTORY}"
mkdir -p "${BUILD_DIRECTORY}"
: > "${BUILD_MARKER_FILE}"

echo "==> Configuring ${PACKAGE_SUFFIX}"
cmake "${CONFIGURE_ARGUMENTS[@]}"

echo "==> Building ${PACKAGE_SUFFIX}"
cmake --build "${BUILD_DIRECTORY}" --config Release --parallel

echo "==> Installing into the staging folder"
cmake --install "${BUILD_DIRECTORY}" --config Release >/dev/null

PACKAGE_VERSION="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "${BUILD_DIRECTORY}/CMakeCache.txt")"
if [ -z "${PACKAGE_VERSION}" ]; then
    echo "Error: the build wrote no project version, so the archive cannot be named." >&2
    exit 1
fi
PACKAGE_NAME="prime-capacitor-${PACKAGE_VERSION}-${PACKAGE_SUFFIX}"
echo "==> Prime Capacitor ${PACKAGE_VERSION}, ${LINK_KIND} library for ${TARGET_NAME}"

### Check The Package With A Consumer Smoke Test ###

if [ "${RUN_SMOKE_TEST}" = "yes" ]; then
    # The programs in the package are the only files that have to find the
    # shared library on their own, so running one proves the package records
    # where the library sits.
    echo "==> Running a program from the package"
    # A program on Windows finds a shared library in its own folder or on the
    # PATH, and the staged copy is in neither until it is added here.
    if [ "${HOST_IS_WINDOWS}" = "yes" ]; then
        PATH="${STAGING_DIRECTORY}/bin:${PATH}"
        export PATH
    fi
    INSTALLED_TOOL="${STAGING_DIRECTORY}/bin/prime-capacitor-check-certificate"
    if [ ! -x "${INSTALLED_TOOL}" ] && [ -x "${INSTALLED_TOOL}.exe" ]; then
        INSTALLED_TOOL="${INSTALLED_TOOL}.exe"
    fi
    EXAMPLE_CERTIFICATE="${REPOSITORY_DIRECTORY}/data/certificates/example.txt"
    # EMULATOR_COMMAND is left unquoted so that it splits into separate arguments.
    if [ -n "${EMULATOR_COMMAND}" ]; then
        TOOL_OUTPUT="$(${EMULATOR_COMMAND} "${INSTALLED_TOOL}" "${EXAMPLE_CERTIFICATE}")"
    else
        TOOL_OUTPUT="$("${INSTALLED_TOOL}" "${EXAMPLE_CERTIFICATE}")"
    fi
    echo "${TOOL_OUTPUT}"
    case "${TOOL_OUTPUT}" in
        *result=valid*) ;;
        *) echo "Error: the installed certificate checker did not call the example valid." >&2
           exit 1 ;;
    esac

    echo "==> Building the smoke test against the staged package"
    SMOKE_TEST_ARGUMENTS=(
        -S "${REPOSITORY_DIRECTORY}/packaging/smoke-test"
        -B "${SMOKE_TEST_DIRECTORY}"
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_PREFIX_PATH="${STAGING_DIRECTORY}"
        -DPRIME_CAPACITOR_EXPECTED_VERSION="${PACKAGE_VERSION}"
    )
    if [ -n "${TOOLCHAIN_FILE}" ]; then
        SMOKE_TEST_ARGUMENTS+=(-DCMAKE_TOOLCHAIN_FILE="${TOOLCHAIN_FILE}")
    fi
    if [ "${#EXTRA_CMAKE_ARGUMENTS[@]}" -gt 0 ]; then
        SMOKE_TEST_ARGUMENTS+=("${EXTRA_CMAKE_ARGUMENTS[@]}")
    fi
    cmake "${SMOKE_TEST_ARGUMENTS[@]}"
    cmake --build "${SMOKE_TEST_DIRECTORY}" --config Release --parallel

    echo "==> Running the smoke test"
    # ctest --test-dir arrived in CMake 3.20, and this script also runs with
    # the older CMake that long-term distributions ship.
    (cd "${SMOKE_TEST_DIRECTORY}" && ctest --build-config Release --output-on-failure)

    # The project above builds C++ of its own, which is what lets CMake pick
    # the C++ runtime for it. This second project is written only in C, the way
    # a C program that calls the C interface would be, so it proves the package
    # names that runtime by itself.
    echo "==> Building the smoke test for a project written only in C"
    C_ONLY_ARGUMENTS=(
        -S "${REPOSITORY_DIRECTORY}/packaging/smoke-test-c-only"
        -B "${C_ONLY_TEST_DIRECTORY}"
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_PREFIX_PATH="${STAGING_DIRECTORY}"
        -DPRIME_CAPACITOR_EXPECTED_VERSION="${PACKAGE_VERSION}"
    )
    if [ -n "${TOOLCHAIN_FILE}" ]; then
        C_ONLY_ARGUMENTS+=(-DCMAKE_TOOLCHAIN_FILE="${TOOLCHAIN_FILE}")
    fi
    if [ "${#EXTRA_CMAKE_ARGUMENTS[@]}" -gt 0 ]; then
        C_ONLY_ARGUMENTS+=("${EXTRA_CMAKE_ARGUMENTS[@]}")
    fi
    cmake "${C_ONLY_ARGUMENTS[@]}"
    cmake --build "${C_ONLY_TEST_DIRECTORY}" --config Release --parallel

    echo "==> Running the smoke test for a project written only in C"
    (cd "${C_ONLY_TEST_DIRECTORY}" && ctest --build-config Release --output-on-failure)

    # The pkg-config file serves build systems that are not CMake. Checking it
    # needs a compiler for this computer, so a cross build skips the check, and
    # so does Windows, where the Microsoft compiler reads no pkg-config file.
    if [ -z "${TOOLCHAIN_FILE}" ] && [ "${HOST_IS_WINDOWS}" = "no" ] \
        && command -v pkg-config >/dev/null 2>&1 && command -v cc >/dev/null 2>&1; then
        echo "==> Checking the pkg-config file"
        PKG_CONFIG_PATH="${STAGING_DIRECTORY}/lib/pkgconfig" \
            pkg-config --exists prime-capacitor
        REPORTED_VERSION="$(PKG_CONFIG_PATH="${STAGING_DIRECTORY}/lib/pkgconfig" pkg-config --modversion prime-capacitor)"
        if [ "${REPORTED_VERSION}" != "${PACKAGE_VERSION}" ]; then
            echo "Error: pkg-config reports version ${REPORTED_VERSION}, not ${PACKAGE_VERSION}." >&2
            exit 1
        fi
        PKG_CONFIG_OUTPUT="$(PKG_CONFIG_PATH="${STAGING_DIRECTORY}/lib/pkgconfig" \
            pkg-config --cflags --libs --static prime-capacitor)"
        # The flags are read back as shell words below, which is the only way
        # to keep a space inside a path. Anything a shell would act on instead
        # of passing through is refused rather than evaluated.
        case "${PKG_CONFIG_OUTPUT}" in
            *'$'*|*'`'*|*';'*|*'&'*|*'|'*|*'<'*|*'>'*|*'('*|*')'*|*'*'*|*'?'*|*'['*)
                echo "Error: pkg-config reported flags holding characters a shell would act on." >&2
                echo "Build the package somewhere whose path has none of them." >&2
                exit 1
                ;;
        esac
        eval "PKG_CONFIG_FLAGS=( ${PKG_CONFIG_OUTPUT} )"
        # pkg-config drops an entry it cannot parse instead of failing, so the
        # library itself has to be there before the flags are trusted.
        case " ${PKG_CONFIG_FLAGS[*]} " in
            *" -lprime-capacitor "*) ;;
            *)
                echo "Error: pkg-config did not report the library itself for prime-capacitor." >&2
                exit 1
                ;;
        esac
        # The -rpath option records where the shared library sits, which is
        # what the install guide tells a reader to do and what a static build
        # simply ignores.
        cc -std=c99 -o "${SMOKE_TEST_DIRECTORY}/smoke-test-pkg-config" \
            "${REPOSITORY_DIRECTORY}/packaging/smoke-test/smoke-test-c-interface.c" \
            -DPRIME_CAPACITOR_EXPECTED_VERSION="\"${PACKAGE_VERSION}\"" \
            "${PKG_CONFIG_FLAGS[@]}" \
            -Wl,-rpath,"${STAGING_DIRECTORY}/lib"
        "${SMOKE_TEST_DIRECTORY}/smoke-test-pkg-config"
    fi
fi

### Write The Archive And Its Checksum ###

echo "==> Writing the archive"
mkdir -p "${OUTPUT_DIRECTORY}"
ARCHIVE_ROOT="${BUILD_DIRECTORY}/archive"
rm -rf "${ARCHIVE_ROOT}"
mkdir -p "${ARCHIVE_ROOT}"
cp -R "${STAGING_DIRECTORY}" "${ARCHIVE_ROOT}/${PACKAGE_NAME}"

# cmake -E tar makes the same archive on every platform, and keeps the
# symbolic links that a shared library on Linux and macOS relies on. The two
# calls are written out, rather than built from a list, because the version of
# bash that macOS ships refuses to expand an empty list.
if [ "${HOST_IS_WINDOWS}" = "yes" ]; then
    ARCHIVE_NAME="${PACKAGE_NAME}.zip"
    (cd "${ARCHIVE_ROOT}" && cmake -E tar cf "${ARCHIVE_NAME}" --format=zip "${PACKAGE_NAME}")
else
    ARCHIVE_NAME="${PACKAGE_NAME}.tar.gz"
    (cd "${ARCHIVE_ROOT}" && cmake -E tar czf "${ARCHIVE_NAME}" "${PACKAGE_NAME}")
fi
mv "${ARCHIVE_ROOT}/${ARCHIVE_NAME}" "${OUTPUT_DIRECTORY}/${ARCHIVE_NAME}"
(cd "${OUTPUT_DIRECTORY}" && cmake -E sha256sum "${ARCHIVE_NAME}" > "${ARCHIVE_NAME}.sha256")

echo "==> Wrote ${OUTPUT_DIRECTORY}/${ARCHIVE_NAME}"
cat "${OUTPUT_DIRECTORY}/${ARCHIVE_NAME}.sha256"
