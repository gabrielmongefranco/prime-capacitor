# This file is part of Prime Capacitor
# fuzz/CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-11-28
# Last Modified: 2026-12-07
# Summary: Builds two fuzz targets for libFuzzer, one for the library's
#          operations and one for the certificate checker, and for each a
#          standalone program that runs the same checks with any compiler.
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

# The number of pseudo-random inputs the standalone program checks when CTest
# runs it. It takes about 10 seconds in an optimized build.
set(PRIME_CAPACITOR_FUZZ_STANDALONE_INPUT_COUNT 200000)

# The standalone test counts as failed after this many seconds. The generous
# limit leaves room for sanitizer builds on slow computers.
set(PRIME_CAPACITOR_FUZZ_STANDALONE_TIMEOUT_SECONDS 900)

### Standalone Program ###

# Runs the checks of the fuzz target on a fixed sequence of pseudo-random
# inputs. It needs no fuzzing engine, so every compiler can build it.
add_executable(prime-capacitor-fuzz-standalone fuzz-operations.cpp)
target_compile_definitions(prime-capacitor-fuzz-standalone PRIVATE PRIME_CAPACITOR_FUZZ_STANDALONE)
target_link_libraries(prime-capacitor-fuzz-standalone PRIVATE prime-capacitor prime-capacitor-build-settings)
set_target_properties(prime-capacitor-fuzz-standalone PROPERTIES CXX_EXTENSIONS OFF)

# CMAKE_TESTING_ENABLED is set by enable_testing(), so the test is registered
# only in builds that have tests.
if(CMAKE_TESTING_ENABLED)
    add_test(NAME prime-capacitor-fuzz-standalone
        COMMAND prime-capacitor-fuzz-standalone ${PRIME_CAPACITOR_FUZZ_STANDALONE_INPUT_COUNT})
    set_tests_properties(prime-capacitor-fuzz-standalone PROPERTIES
        TIMEOUT ${PRIME_CAPACITOR_FUZZ_STANDALONE_TIMEOUT_SECONDS}
        LABELS "fuzz")
endif()

### Standalone Certificate Program ###

# Runs the checks of the certificate fuzz target on a fixed sequence of
# changed copies of a valid certificate. It needs no fuzzing engine.
set(PRIME_CAPACITOR_FUZZ_CERTIFICATE_INPUT_COUNT 20000)
add_executable(prime-capacitor-fuzz-certificate-standalone fuzz-certificate.cpp)
target_compile_definitions(prime-capacitor-fuzz-certificate-standalone PRIVATE PRIME_CAPACITOR_FUZZ_STANDALONE)
target_link_libraries(prime-capacitor-fuzz-certificate-standalone PRIVATE prime-capacitor
    prime-capacitor-build-settings)
set_target_properties(prime-capacitor-fuzz-certificate-standalone PROPERTIES CXX_EXTENSIONS OFF)
if(CMAKE_TESTING_ENABLED)
    add_test(NAME prime-capacitor-fuzz-certificate-standalone
        COMMAND prime-capacitor-fuzz-certificate-standalone ${PRIME_CAPACITOR_FUZZ_CERTIFICATE_INPUT_COUNT})
    set_tests_properties(prime-capacitor-fuzz-certificate-standalone PROPERTIES
        TIMEOUT ${PRIME_CAPACITOR_FUZZ_STANDALONE_TIMEOUT_SECONDS}
        LABELS "fuzz")
endif()

### Fuzz Target ###

# libFuzzer ships with Clang only. Apple's Clang and the Clang that imitates
# the Microsoft compiler do not include it.
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR MSVC)
    message(WARNING
        "The fuzz targets prime-capacitor-fuzz and prime-capacitor-fuzz-certificate were left out because "
        "they need Clang with libFuzzer, and this build uses ${CMAKE_CXX_COMPILER_ID}. The standalone "
        "programs prime-capacitor-fuzz-standalone and prime-capacitor-fuzz-certificate-standalone are still "
        "built, and they run the same checks on fixed inputs. To build the fuzz targets as well, configure "
        "again with -DCMAKE_CXX_COMPILER=clang++.")
    return()
endif()

# libFuzzer steers its search by the code paths an input reaches, so the
# library code must be compiled with coverage instrumentation. The fuzz target
# gets its own instrumented copy of the library sources. The copy keeps the
# instrumentation out of the library that the other programs link.
get_target_property(PRIME_CAPACITOR_FUZZ_LIBRARY_SOURCES prime-capacitor SOURCES)
get_target_property(PRIME_CAPACITOR_FUZZ_LIBRARY_SOURCE_DIRECTORY prime-capacitor SOURCE_DIR)
set(PRIME_CAPACITOR_FUZZ_SOURCES fuzz-operations.cpp)
foreach(LIBRARY_SOURCE IN LISTS PRIME_CAPACITOR_FUZZ_LIBRARY_SOURCES)
    get_filename_component(LIBRARY_SOURCE_PATH "${LIBRARY_SOURCE}" ABSOLUTE
        BASE_DIR "${PRIME_CAPACITOR_FUZZ_LIBRARY_SOURCE_DIRECTORY}")
    list(APPEND PRIME_CAPACITOR_FUZZ_SOURCES "${LIBRARY_SOURCE_PATH}")
endforeach()

add_executable(prime-capacitor-fuzz ${PRIME_CAPACITOR_FUZZ_SOURCES})
target_include_directories(prime-capacitor-fuzz PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src")
# prime-capacitor-source-settings gives the copy the same thread support as
# the library, so the checks with several threads run on several threads.
target_link_libraries(prime-capacitor-fuzz PRIVATE prime-capacitor-build-settings prime-capacitor-source-settings)
# -fsanitize=fuzzer instruments the code and links the fuzzing engine, which
# provides main(). The sanitizers named in PRIME_CAPACITOR_SANITIZERS are added
# by prime-capacitor-build-settings.
target_compile_options(prime-capacitor-fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(prime-capacitor-fuzz PRIVATE -fsanitize=fuzzer)
set_target_properties(prime-capacitor-fuzz PROPERTIES CXX_EXTENSIONS OFF)

# The certificate fuzz target gets its own instrumented copy of the library
# sources in the same way.
set(PRIME_CAPACITOR_FUZZ_CERTIFICATE_SOURCES ${PRIME_CAPACITOR_FUZZ_SOURCES})
list(REMOVE_ITEM PRIME_CAPACITOR_FUZZ_CERTIFICATE_SOURCES fuzz-operations.cpp)
list(INSERT PRIME_CAPACITOR_FUZZ_CERTIFICATE_SOURCES 0 fuzz-certificate.cpp)
add_executable(prime-capacitor-fuzz-certificate ${PRIME_CAPACITOR_FUZZ_CERTIFICATE_SOURCES})
target_include_directories(prime-capacitor-fuzz-certificate PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(prime-capacitor-fuzz-certificate PRIVATE prime-capacitor-build-settings
    prime-capacitor-source-settings)
target_compile_options(prime-capacitor-fuzz-certificate PRIVATE -fsanitize=fuzzer)
target_link_options(prime-capacitor-fuzz-certificate PRIVATE -fsanitize=fuzzer)
set_target_properties(prime-capacitor-fuzz-certificate PROPERTIES CXX_EXTENSIONS OFF)
