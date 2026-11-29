# This file is part of Prime Capacitor
# tools/CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-11-28
# Last Modified: 2026-11-29
# Summary: Builds the full verification tool, which runs the long checks of the
#          library, and registers a short run of it as a test.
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

### Smoke Test ###

# CMAKE_TESTING_ENABLED is set by enable_testing(), so the test is registered
# only in builds that have tests. The short run uses small limits. It checks
# that the tool runs and that its checks pass on a small range; the full checks
# take minutes and are run by hand. --count applies to random, big-small, and
# big-random. Values of up to 128 bits, Mersenne numbers up to 2^1279 - 1, and
# Proth numbers k * 2^m + 1 with m up to 200 keep the large-number checks to a
# few seconds in a Release build. The counts
# check covers powers of ten up to 10^10 and two ranges: the last 100,000
# integers below 2^64 and a range that starts at a pseudo-random 63-bit value.
# Together they take a few seconds.
if(CMAKE_TESTING_ENABLED)
    add_test(NAME prime-capacitor-verify-smoke
        COMMAND prime-capacitor-verify random bounded exhaustive big-small big-random mersenne proth counts
            --limit 1000000 --count 100000 --bits 128 --maximum-exponent 1279 --maximum-proth-exponent 200
            --maximum-power 10 --ranges 2)
    set_tests_properties(prime-capacitor-verify-smoke PROPERTIES TIMEOUT 300 LABELS "verify")
endif()
