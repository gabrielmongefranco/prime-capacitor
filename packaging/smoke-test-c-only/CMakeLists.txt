# This file is part of Prime Capacitor
# packaging/smoke-test-c-only/CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-12-06
# Last Modified: 2026-12-06
# Summary: A consumer project written only in C, which links the installed
#          package and runs the C interface checks. It exists because a
#          project that has no C++ of its own cannot name the C++ runtime that
#          the static library needs, so the package has to name it instead.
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

# C is the only language on purpose. Adding C++ here would hide the very
# problem this project is meant to catch.
project(prime-capacitor-smoke-test-c-only LANGUAGES C)

### Find The Installed Package ###

find_package(PrimeCapacitor REQUIRED CONFIG)

set(PRIME_CAPACITOR_EXPECTED_VERSION "" CACHE STRING "Version the package is expected to report")
if(PRIME_CAPACITOR_EXPECTED_VERSION AND NOT PrimeCapacitor_VERSION STREQUAL PRIME_CAPACITOR_EXPECTED_VERSION)
    message(FATAL_ERROR
        "The package reports version ${PrimeCapacitor_VERSION}, "
        "but ${PRIME_CAPACITOR_EXPECTED_VERSION} was expected.")
endif()

### Build And Register The Check ###

add_executable(smoke-test-c-only
    "${CMAKE_CURRENT_SOURCE_DIR}/../smoke-test/smoke-test-c-interface.c")
target_compile_definitions(smoke-test-c-only
    PRIVATE PRIME_CAPACITOR_EXPECTED_VERSION="${PrimeCapacitor_VERSION}")
set_target_properties(smoke-test-c-only PROPERTIES C_EXTENSIONS OFF)
target_link_libraries(smoke-test-c-only PRIVATE PrimeCapacitor::prime-capacitor)

enable_testing()
add_test(NAME smoke-test-c-only COMMAND smoke-test-c-only)
