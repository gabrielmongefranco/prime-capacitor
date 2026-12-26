# This file is part of Prime Capacitor
# tests/CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-11-28
# Last Modified: 2026-12-26
# Summary: Builds the test programs and registers each one with CTest, with
#          the quick tier of checks by default and the long tier when
#          PRIME_CAPACITOR_LONG_TESTS is ON.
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

# ### Quick And Long Tiers ###
#
# Each test runs its quick tier by default. The quick tier reaches every code
# path and keeps the known hard inputs: strong pseudoprimes, Carmichael
# numbers, values near 2^64, the edges of each table and chunk of bases, every
# thread count, and the special forms. It uses fewer or smaller inputs. On a
# computer with four processors and AVX-512 IFMA, with GCC 13, the whole suite
# took about 51 seconds one test at a time in an optimized build, or about
# 14 seconds with ctest -j4, and about 4.5 minutes one test at a
# time with the address and undefined-behavior sanitizers. The tests of the
# primality proofs took about 11 of those 51 seconds: test-ecpp 3.7,
# test-apr-cl 3.2, test-primality-proof 2.8 and test-primality-certificate
# 1.4. The checks of strict mode, APR-CL, ECPP and the certificate checker in
# test-c-interface took 2.2 seconds more.
#
# PRIME_CAPACITOR_LONG_TESTS (default OFF, set in the top-level CMakeLists.txt)
# makes the tests marked HAS_LONG_TIER below run with --long, which adds the
# large sweeps: prime counts up to 10^13, the range near 2^63, every check on
# the test vectors of up to 320 bits, primes of up to 700 bits through the
# bounded-base test on several threads, moduli up to 4,200 bits for the IFMA
# kernels, 1,000 primes through the polynomial second stage, and divisions,
# powers, and perfect powers near the capacity of 2,097,152 bits. Those
# tests carry the CTest label "long", and tools/CMakeLists.txt adds a long run
# of the verification tool. The tests of the primality proofs add primes of
# up to 2,048 bits through APR-CL and ECPP, every row of
# data/test-vectors-proofs.csv, and changes to the prover's certificates.
# With the long tier, the whole suite took about 13.5 minutes one test at a
# time in the same optimized build, where test-factor-finding alone took about
# 4 minutes, test-ecpp 64 seconds, test-primality-proof 58 seconds,
# test-apr-cl 55 seconds and test-primality-certificate 21 seconds. With the
# sanitizers it took about 63 minutes one test at a time. Run it with:
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPRIME_CAPACITOR_LONG_TESTS=ON
#   cmake --build build --config Release --parallel
#   cmake -E chdir build ctest -C Release --output-on-failure
#
# Adding -L long to the ctest command runs only the tests with the label
# "long".
#
# test-apr-cl, test-ecpp, test-primality-certificate and test-primality-proof
# also have an extended tier with the slowest proofs, such as APR-CL at 4,096
# bits and ECPP at 16,384 bits. CTest never runs it. Run a program by hand
# with --extended; docs/verification.md lists what each one adds and how long
# it took.

# A test that runs longer than this many seconds counts as failed. The limits
# leave room for sanitizer builds, which run 5 to 10 times slower, on slow
# computers.
set(PRIME_CAPACITOR_TEST_TIMEOUT_SECONDS 600)
set(PRIME_CAPACITOR_LONG_TEST_TIMEOUT_SECONDS 3600)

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
# HAS_LONG_TIER marks a program that accepts --long; it gets that argument and
# the label "long" when PRIME_CAPACITOR_LONG_TESTS is ON.
# A test marked USES_INTERNAL_CODE calls only internal functions, which a
# shared library does not export. With a shared library, such a test compiles
# its own copy of every library source instead of linking the library, as the
# storage tool in tools/ does. A partial copy is not enough on Windows, where
# a copied source that defines an exported function would clash with the
# import marking that the library's headers give that function.
get_target_property(PRIME_CAPACITOR_TEST_LIBRARY_SOURCES prime-capacitor SOURCES)
set(PRIME_CAPACITOR_TEST_LIBRARY_COPY "")
foreach(LIBRARY_SOURCE IN LISTS PRIME_CAPACITOR_TEST_LIBRARY_SOURCES)
    list(APPEND PRIME_CAPACITOR_TEST_LIBRARY_COPY "${PROJECT_SOURCE_DIR}/${LIBRARY_SOURCE}")
endforeach()

function(prime_capacitor_add_test TEST_NAME SOURCE_FILE)
    cmake_parse_arguments(PARSE_ARGV 2 TEST_OPTION "HAS_LONG_TIER;USES_INTERNAL_CODE" "" "")
    if(TEST_OPTION_USES_INTERNAL_CODE AND PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS EQUAL 0)
        add_executable(${TEST_NAME} ${SOURCE_FILE} ${PRIME_CAPACITOR_TEST_LIBRARY_COPY})
        target_link_libraries(${TEST_NAME} PRIVATE prime-capacitor-build-settings prime-capacitor-source-settings)
        target_include_directories(${TEST_NAME} PRIVATE "${PROJECT_SOURCE_DIR}/include")
    else()
        add_executable(${TEST_NAME} ${SOURCE_FILE})
        target_link_libraries(${TEST_NAME} PRIVATE prime-capacitor prime-capacitor-build-settings)
    endif()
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
    if(TEST_OPTION_HAS_LONG_TIER AND PRIME_CAPACITOR_LONG_TESTS)
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME} --long)
        set_tests_properties(${TEST_NAME} PROPERTIES
            TIMEOUT ${PRIME_CAPACITOR_LONG_TEST_TIMEOUT_SECONDS}
            LABELS "long")
    else()
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
        set_tests_properties(${TEST_NAME} PROPERTIES TIMEOUT ${PRIME_CAPACITOR_TEST_TIMEOUT_SECONDS})
    endif()
endfunction()

prime_capacitor_add_test(test-arithmetic test-arithmetic.cpp)
prime_capacitor_add_test(test-datasets test-datasets.cpp)
prime_capacitor_add_test(test-vectors test-vectors.cpp)
prime_capacitor_add_test(test-edge-values test-edge-values.cpp)
prime_capacitor_add_test(test-prime-table test-prime-table.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-cross-check test-cross-check.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-mersenne test-mersenne.cpp)
prime_capacitor_add_test(test-c-interface test-c-interface.c)
prime_capacitor_add_test(test-big-integer test-big-integer.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-big-vectors test-big-vectors.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-tricky-composites test-tricky-composites.cpp)
prime_capacitor_add_test(test-prime-count test-prime-count.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-special-forms test-special-forms.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-threads test-threads.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-ifma-arithmetic test-ifma-arithmetic.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-size-limits test-size-limits.cpp)
prime_capacitor_add_test(test-factor test-factor.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-modular test-modular.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-big-arithmetic test-big-arithmetic.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-large-numbers test-large-numbers.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-big-factor test-big-factor.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-big-number-theory test-big-number-theory.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-certified-order test-certified-order.cpp USES_INTERNAL_CODE)
prime_capacitor_add_test(test-factor-finding test-factor-finding.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-polynomial-arithmetic test-polynomial-arithmetic.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-big-modular test-big-modular.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-structured-numbers test-structured-numbers.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-valuations test-valuations.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-power-forms test-power-forms.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-key-audit test-key-audit.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-apr-cl test-apr-cl.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-ecpp test-ecpp.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-primality-certificate test-primality-certificate.cpp HAS_LONG_TIER)
prime_capacitor_add_test(test-primality-proof test-primality-proof.cpp HAS_LONG_TIER USES_INTERNAL_CODE)
prime_capacitor_add_test(test-prime-construction test-prime-construction.cpp HAS_LONG_TIER)

# The certificate checker may include only the headers that the script
# allows, and may not call the prover, so that it stays independent of it.
add_test(NAME test-certificate-check-includes
    COMMAND ${CMAKE_COMMAND}
        "-DSOURCE_DIRECTORY=${PROJECT_SOURCE_DIR}/src"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/check-certificate-includes.cmake")
set_tests_properties(test-certificate-check-includes PROPERTIES TIMEOUT 60)
