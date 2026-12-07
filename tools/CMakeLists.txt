# This file is part of Prime Capacitor
# tools/CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-11-28
# Last Modified: 2026-12-06
# Summary: Builds the full verification tool, which runs the long checks of the
#          library, and registers a short run of it as a test, and a longer
#          run when PRIME_CAPACITOR_LONG_TESTS is ON. Also builds the key
#          audit tool and registers three short runs of it as tests, and
#          builds the certificate checker with three runs of it as tests, and
#          installs those two tools when the build asks for them.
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

### Verification Tool ###

# The tool splits its work across threads, whether or not the library was
# built with thread support.
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_executable(prime-capacitor-verify verify.cpp)
target_link_libraries(prime-capacitor-verify PRIVATE prime-capacitor prime-capacitor-build-settings Threads::Threads)
set_target_properties(prime-capacitor-verify PROPERTIES CXX_EXTENSIONS OFF)

### Storage Measurement ###

# Builds the prime bitmap with the library's internal sieve, which a shared
# library does not export. The program therefore compiles its own copy of the
# library sources instead of linking the library. tools/measure-storage.py runs it.
get_target_property(PRIME_CAPACITOR_STORAGE_LIBRARY_SOURCES prime-capacitor SOURCES)
set(PRIME_CAPACITOR_STORAGE_SOURCES storage.cpp)
foreach(LIBRARY_SOURCE IN LISTS PRIME_CAPACITOR_STORAGE_LIBRARY_SOURCES)
    list(APPEND PRIME_CAPACITOR_STORAGE_SOURCES "${PROJECT_SOURCE_DIR}/${LIBRARY_SOURCE}")
endforeach()
add_executable(prime-capacitor-storage ${PRIME_CAPACITOR_STORAGE_SOURCES})
target_link_libraries(prime-capacitor-storage PRIVATE prime-capacitor-build-settings prime-capacitor-source-settings)
target_include_directories(prime-capacitor-storage PRIVATE "${PROJECT_SOURCE_DIR}/include" "${PROJECT_SOURCE_DIR}/src")
set_target_properties(prime-capacitor-storage PROPERTIES CXX_EXTENSIONS OFF)

### Key Audit Tool ###

# The command-line tool for the public key audit. It uses only the public
# interface of the library. The example run reads synthetic moduli that have
# weak keys, so the tool exits with code 1; PASS_REGULAR_EXPRESSION makes
# CTest check the summary line instead of the exit code. The run on invalid
# input checks that the first bad line is reported with its line number.
# PASS_REGULAR_EXPRESSION alone would let a run pass even when a sanitizer
# reports an error, so FAIL_REGULAR_EXPRESSION fails each run that prints a
# sanitizer report.
add_executable(prime-capacitor-audit-keys audit-keys.cpp)
target_link_libraries(prime-capacitor-audit-keys PRIVATE prime-capacitor prime-capacitor-build-settings)
set_target_properties(prime-capacitor-audit-keys PROPERTIES CXX_EXTENSIONS OFF)
if(CMAKE_TESTING_ENABLED)
    set(PRIME_CAPACITOR_SANITIZER_REPORT
        "AddressSanitizer|LeakSanitizer|UndefinedBehaviorSanitizer|ThreadSanitizer|runtime error")
    add_test(NAME prime-capacitor-audit-keys-example
        COMMAND prime-capacitor-audit-keys "${CMAKE_CURRENT_SOURCE_DIR}/audit-keys-example.txt")
    set_tests_properties(prime-capacitor-audit-keys-example PROPERTIES
        PASS_REGULAR_EXPRESSION "summary moduli=8 weak=4 findings=6"
        FAIL_REGULAR_EXPRESSION "${PRIME_CAPACITOR_SANITIZER_REPORT}"
        TIMEOUT 300
        LABELS "audit")
    add_test(NAME prime-capacitor-audit-keys-invalid
        COMMAND prime-capacitor-audit-keys "${PROJECT_SOURCE_DIR}/tests/audit-keys-invalid-input.txt")
    set_tests_properties(prime-capacitor-audit-keys-invalid PROPERTIES
        PASS_REGULAR_EXPRESSION "Error: line 29: Byte 1 of the line has the value 0x2D,"
        FAIL_REGULAR_EXPRESSION "${PRIME_CAPACITOR_SANITIZER_REPORT}"
        TIMEOUT 300
        LABELS "audit")
    add_test(NAME prime-capacitor-audit-keys-repeated
        COMMAND prime-capacitor-audit-keys "${PROJECT_SOURCE_DIR}/tests/audit-keys-repeated-input.txt")
    set_tests_properties(prime-capacitor-audit-keys-repeated PROPERTIES
        PASS_REGULAR_EXPRESSION "finding line=38 check=duplicate_modulus related_lines=27,28,29,30,31,32,33,34,35,36 more_related_lines=yes"
        FAIL_REGULAR_EXPRESSION "${PRIME_CAPACITOR_SANITIZER_REPORT}"
        TIMEOUT 300
        LABELS "audit")
endif()

### Certificate Checker ###

# The command-line checker for primality certificates. It calls only the
# public checker of the library, which does not use the prover. Each run
# prints a line that starts with "result=", which the tests below match, and
# a run that prints a sanitizer report fails.
add_executable(prime-capacitor-check-certificate check-certificate.cpp)
target_link_libraries(prime-capacitor-check-certificate PRIVATE prime-capacitor prime-capacitor-build-settings)
set_target_properties(prime-capacitor-check-certificate PROPERTIES CXX_EXTENSIONS OFF)
if(CMAKE_TESTING_ENABLED)
    add_test(NAME prime-capacitor-check-certificate-example
        COMMAND prime-capacitor-check-certificate "${PROJECT_SOURCE_DIR}/data/certificates/example.txt")
    set_tests_properties(prime-capacitor-check-certificate-example PROPERTIES
        PASS_REGULAR_EXPRESSION "result=valid"
        FAIL_REGULAR_EXPRESSION "${PRIME_CAPACITOR_SANITIZER_REPORT}"
        TIMEOUT 60
        LABELS "certificate")
    add_test(NAME prime-capacitor-check-certificate-forged
        COMMAND prime-capacitor-check-certificate "${PROJECT_SOURCE_DIR}/data/certificates/forged-composite.txt")
    set_tests_properties(prime-capacitor-check-certificate-forged PROPERTIES
        PASS_REGULAR_EXPRESSION "result=invalid problem=point_arithmetic_failed line=13"
        FAIL_REGULAR_EXPRESSION "${PRIME_CAPACITOR_SANITIZER_REPORT}"
        TIMEOUT 60
        LABELS "certificate")
    add_test(NAME prime-capacitor-check-certificate-number
        COMMAND prime-capacitor-check-certificate --number 77482862946038708831
            "${PROJECT_SOURCE_DIR}/data/certificates/example.txt")
    set_tests_properties(prime-capacitor-check-certificate-number PROPERTIES
        PASS_REGULAR_EXPRESSION "result=invalid problem=wrong_number line=3"
        FAIL_REGULAR_EXPRESSION "${PRIME_CAPACITOR_SANITIZER_REPORT}"
        TIMEOUT 60
        LABELS "certificate")
endif()

### Install ###

# The release packages ship the two tools that read a file a user supplies: the
# certificate checker and the key audit. The verification tool and the storage
# program measure this repository itself, so they stay out of an install.
if(PRIME_CAPACITOR_INSTALL_TOOLS)
    # An installed program loses the library path its build folder gave it, so
    # a shared build needs one recorded relative to the program itself.
    # Windows needs none, because the library sits in the same folder.
    if(APPLE)
        set(PRIME_CAPACITOR_TOOL_LIBRARY_PATH "@loader_path/../${CMAKE_INSTALL_LIBDIR}")
    elseif(UNIX)
        set(PRIME_CAPACITOR_TOOL_LIBRARY_PATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
    else()
        set(PRIME_CAPACITOR_TOOL_LIBRARY_PATH "")
    endif()
    set_target_properties(prime-capacitor-check-certificate prime-capacitor-audit-keys
        PROPERTIES INSTALL_RPATH "${PRIME_CAPACITOR_TOOL_LIBRARY_PATH}")
    install(TARGETS prime-capacitor-check-certificate prime-capacitor-audit-keys
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

### Smoke Test ###

# CMAKE_TESTING_ENABLED is set by enable_testing(), so the tests are
# registered only in builds that have tests. The smoke test belongs to the
# quick tier, which runs on every commit. It uses small limits to check that
# the tool runs and that its checks pass on a small range, in under a second
# in a Release build. --count applies to random, big-small, and big-random.
# Values of up to 128 bits, Mersenne numbers up to 2^1279 - 1, and Proth
# numbers k * 2^m + 1 with m up to 200 keep the large-number checks short.
# The counts check is left out, because its first range, the last 100,000
# integers below 2^64, takes about 4 seconds; test-prime-count covers those
# integers in the quick tier.
if(CMAKE_TESTING_ENABLED)
    add_test(NAME prime-capacitor-verify-smoke
        COMMAND prime-capacitor-verify random bounded exhaustive big-small big-random mersenne proth
            --limit 1000000 --count 20000 --bits 128 --maximum-exponent 1279 --maximum-proth-exponent 200)
    set_tests_properties(prime-capacitor-verify-smoke PROPERTIES TIMEOUT 300 LABELS "verify")
endif()

### Long Run ###

# PRIME_CAPACITOR_LONG_TESTS adds a longer run to the long tier. It runs every
# check that needs no download, with larger limits: the counts check covers
# pi(10^k) up to 10^12, the 10^k-th prime up to 10^10, and 8 ranges of 100,000
# integers, the first of them at the top of the 64-bit range. The factor and
# big-factor checks run with their default sizes. It takes about 23 seconds in
# a Release build on four processors, and the counts check can use up to about
# 1.6 GB of memory. The full checks, with the default limits,
# take minutes and are run by hand.
if(CMAKE_TESTING_ENABLED AND PRIME_CAPACITOR_LONG_TESTS)
    add_test(NAME prime-capacitor-verify-long
        COMMAND prime-capacitor-verify gaps random bounded exhaustive big-small big-random mersenne proth counts
            factor big-factor --limit 100000000 --count 200000 --bits 256 --maximum-exponent 2281 --maximum-proth-exponent 400
            --maximum-power 12 --ranges 8)
    set_tests_properties(prime-capacitor-verify-long PROPERTIES TIMEOUT 3600 LABELS "verify;long")
endif()
