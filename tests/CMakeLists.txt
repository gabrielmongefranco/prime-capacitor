# This file is part of Prime Capacitor
# tests/CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-11-28
# Last Modified: 2026-11-29
# Summary: Builds the test programs and registers each one with CTest.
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

### Configuration ###

# The tests read the datasets straight from the repository.
set(PRIME_CAPACITOR_TEST_DATA_DIRECTORY "${PROJECT_SOURCE_DIR}/data")

# A test that runs longer than this many seconds counts as failed. The whole
# suite takes about a minute in an optimized build on a computer with four
# processors. The longest tests are test-prime-count, test-big-vectors, and
# test-threads, which take 10 to 20 seconds each. The generous limit leaves
# room for sanitizer builds on slow computers.
set(PRIME_CAPACITOR_TEST_TIMEOUT_SECONDS 900)

# A shared library exports only the public functions. The checks of internal
# functions are then left out of the one test that links to them.
get_target_property(PRIME_CAPACITOR_TESTED_LIBRARY_TYPE prime-capacitor TYPE)
if(PRIME_CAPACITOR_TESTED_LIBRARY_TYPE STREQUAL "SHARED_LIBRARY")
    set(PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS 0)
else()
    set(PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS 1)
endif()

### Test Programs ###

# Builds one test program from one source file and registers it with CTest.
function(prime_capacitor_add_test TEST_NAME SOURCE_FILE)
    add_executable(${TEST_NAME} ${SOURCE_FILE})
    target_link_libraries(${TEST_NAME} PRIVATE prime-capacitor prime-capacitor-build-settings)
    # The tests of internal code include the headers in src/.
    target_include_directories(${TEST_NAME} PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_compile_definitions(${TEST_NAME} PRIVATE
        PRIME_CAPACITOR_TEST_DATA_DIRECTORY="${PRIME_CAPACITOR_TEST_DATA_DIRECTORY}"
        PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS=${PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS}
        PRIME_CAPACITOR_TEST_EXPECTED_VERSION="${PROJECT_VERSION}"
        PRIME_CAPACITOR_TEST_THREADS_SUPPORTED=$<BOOL:${PRIME_CAPACITOR_ENABLE_THREADS}>)
    set_target_properties(${TEST_NAME} PROPERTIES
        CXX_EXTENSIONS OFF
        C_EXTENSIONS OFF
        # The library is C++, so a program written in C still links as C++.
        LINKER_LANGUAGE CXX)
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    set_tests_properties(${TEST_NAME} PROPERTIES TIMEOUT ${PRIME_CAPACITOR_TEST_TIMEOUT_SECONDS})
endfunction()

prime_capacitor_add_test(test-arithmetic test-arithmetic.cpp)
prime_capacitor_add_test(test-datasets test-datasets.cpp)
prime_capacitor_add_test(test-vectors test-vectors.cpp)
prime_capacitor_add_test(test-edge-values test-edge-values.cpp)
prime_capacitor_add_test(test-prime-table test-prime-table.cpp)
prime_capacitor_add_test(test-cross-check test-cross-check.cpp)
prime_capacitor_add_test(test-mersenne test-mersenne.cpp)
prime_capacitor_add_test(test-c-interface test-c-interface.c)
prime_capacitor_add_test(test-big-integer test-big-integer.cpp)
prime_capacitor_add_test(test-big-vectors test-big-vectors.cpp)
prime_capacitor_add_test(test-tricky-composites test-tricky-composites.cpp)
prime_capacitor_add_test(test-prime-count test-prime-count.cpp)
prime_capacitor_add_test(test-special-forms test-special-forms.cpp)
prime_capacitor_add_test(test-threads test-threads.cpp)
prime_capacitor_add_test(test-size-limits test-size-limits.cpp)
