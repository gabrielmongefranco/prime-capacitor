# This file is part of Prime Capacitor
# packaging/smoke-test/CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-12-06
# Last Modified: 2026-12-06
# Summary: Builds the two smoke-test programs against an installed copy of the
#          library, the way another project would, so that a release package
#          is checked before it is published.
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

cmake_minimum_required(VERSION 3.16)

project(PrimeCapacitorSmokeTest LANGUAGES C CXX)

# The package has to be found the same way a stranger would find it, through
# the CMake package file in the unpacked folder.
find_package(PrimeCapacitor REQUIRED CONFIG)

set(PRIME_CAPACITOR_EXPECTED_VERSION "" CACHE STRING "Version the package is expected to report")
if(PRIME_CAPACITOR_EXPECTED_VERSION AND NOT PrimeCapacitor_VERSION STREQUAL PRIME_CAPACITOR_EXPECTED_VERSION)
    message(FATAL_ERROR "The package reports version ${PrimeCapacitor_VERSION}, but ${PRIME_CAPACITOR_EXPECTED_VERSION} was expected.")
endif()

message(STATUS "Found Prime Capacitor ${PrimeCapacitor_VERSION}, built as a ${PrimeCapacitor_LIBRARY_KIND} library")

# The C program checks that a C caller can link the library without naming the
# C++ runtime itself.
add_executable(smoke-test-c-interface smoke-test-c-interface.c)
target_link_libraries(smoke-test-c-interface PRIVATE PrimeCapacitor::prime-capacitor)

add_executable(smoke-test smoke-test.cpp)
target_link_libraries(smoke-test PRIVATE PrimeCapacitor::prime-capacitor)

foreach(SMOKE_TEST_TARGET smoke-test smoke-test-c-interface)
    target_compile_definitions(${SMOKE_TEST_TARGET} PRIVATE
        PRIME_CAPACITOR_EXPECTED_VERSION="${PrimeCapacitor_VERSION}")
    set_target_properties(${SMOKE_TEST_TARGET} PROPERTIES C_EXTENSIONS OFF CXX_EXTENSIONS OFF)
endforeach()

enable_testing()
add_test(NAME smoke-test COMMAND smoke-test)
add_test(NAME smoke-test-c-interface COMMAND smoke-test-c-interface)
