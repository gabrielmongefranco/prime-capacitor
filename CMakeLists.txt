# This file is part of Prime Capacitor
# CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-11-28
# Last Modified: 2026-11-28
# Summary: Build script for the exact library, its tests, its benchmarks, and
#          its verification tools.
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

### Read The Version ###

# The C header is the one place that states the version number.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/include/prime-capacitor/prime-capacitor.h" PRIME_CAPACITOR_HEADER_TEXT)
foreach(PART MAJOR MINOR PATCH)
    string(REGEX MATCH "#define PRIME_CAPACITOR_VERSION_${PART} ([0-9]+)" PRIME_CAPACITOR_VERSION_MATCH "${PRIME_CAPACITOR_HEADER_TEXT}")
    if(NOT PRIME_CAPACITOR_VERSION_MATCH)
        message(FATAL_ERROR "Could not read PRIME_CAPACITOR_VERSION_${PART} from prime-capacitor.h. Check that the header still defines it.")
    endif()
    set(PRIME_CAPACITOR_VERSION_${PART} "${CMAKE_MATCH_1}")
endforeach()

project(PrimeCapacitor
    VERSION "${PRIME_CAPACITOR_VERSION_MAJOR}.${PRIME_CAPACITOR_VERSION_MINOR}.${PRIME_CAPACITOR_VERSION_PATCH}"
    DESCRIPTION "Exact primality testing and neighboring-prime search for 64-bit integers"
    HOMEPAGE_URL "https://github.com/gabrielmongefranco/prime-capacitor"
    LANGUAGES C CXX)

### Options ###

# The extras are built by default only when this is the top-level project, so
# that a project that includes this one gets just the library.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(PRIME_CAPACITOR_IS_TOP_LEVEL ON)
else()
    set(PRIME_CAPACITOR_IS_TOP_LEVEL OFF)
endif()

option(PRIME_CAPACITOR_BUILD_TESTS "Build the test programs" ${PRIME_CAPACITOR_IS_TOP_LEVEL})
option(PRIME_CAPACITOR_BUILD_BENCHMARKS "Build the benchmark program" ${PRIME_CAPACITOR_IS_TOP_LEVEL})
option(PRIME_CAPACITOR_BUILD_TOOLS "Build the full verification tool" ${PRIME_CAPACITOR_IS_TOP_LEVEL})
option(PRIME_CAPACITOR_BUILD_FUZZERS "Build the fuzz target (needs Clang with libFuzzer)" OFF)
option(PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY "Use the portable 128-bit multiplication on every compiler" OFF)
option(PRIME_CAPACITOR_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(PRIME_CAPACITOR_SANITIZERS "" CACHE STRING "Sanitizers to build with, such as address,undefined (GCC and Clang)")

if(PRIME_CAPACITOR_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    # An unoptimized build is many times slower, so default to an optimized one.
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(PRIME_CAPACITOR_IS_TOP_LEVEL AND NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    # Put every program and the shared library in one folder. On Windows a
    # program finds a shared library only in its own folder or on the PATH.
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

### Compiler Settings ###

# Settings shared by the library and by every program in this repository.
add_library(prime-capacitor-build-settings INTERFACE)
target_compile_features(prime-capacitor-build-settings INTERFACE cxx_std_17 c_std_99)
if(MSVC)
    target_compile_options(prime-capacitor-build-settings INTERFACE /W4 /permissive- /utf-8)
    if(PRIME_CAPACITOR_WARNINGS_AS_ERRORS)
        target_compile_options(prime-capacitor-build-settings INTERFACE /WX)
    endif()
else()
    target_compile_options(prime-capacitor-build-settings INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    if(PRIME_CAPACITOR_WARNINGS_AS_ERRORS)
        target_compile_options(prime-capacitor-build-settings INTERFACE -Werror)
    endif()
endif()
if(PRIME_CAPACITOR_SANITIZERS)
    if(MSVC)
        message(FATAL_ERROR "PRIME_CAPACITOR_SANITIZERS works with GCC and Clang only. Clear the option to build with this compiler.")
    endif()
    target_compile_options(prime-capacitor-build-settings INTERFACE
        -fsanitize=${PRIME_CAPACITOR_SANITIZERS} -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(prime-capacitor-build-settings INTERFACE -fsanitize=${PRIME_CAPACITOR_SANITIZERS})
endif()
if(PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY)
    target_compile_definitions(prime-capacitor-build-settings INTERFACE PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY)
endif()

### Library ###

add_library(prime-capacitor
    src/c-interface.cpp
    src/primality-tests.cpp
    src/prime-table.cpp
    src/search.cpp)
add_library(PrimeCapacitor::prime-capacitor ALIAS prime-capacitor)

target_include_directories(prime-capacitor
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(prime-capacitor PUBLIC cxx_std_17)
target_link_libraries(prime-capacitor PRIVATE $<BUILD_INTERFACE:prime-capacitor-build-settings>)
set_target_properties(prime-capacitor PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

get_target_property(PRIME_CAPACITOR_LIBRARY_TYPE prime-capacitor TYPE)
if(PRIME_CAPACITOR_LIBRARY_TYPE STREQUAL "SHARED_LIBRARY")
    target_compile_definitions(prime-capacitor PUBLIC PRIME_CAPACITOR_SHARED PRIVATE PRIME_CAPACITOR_BUILDING)
endif()

### Install ###

include(GNUInstallDirs)
install(TARGETS prime-capacitor
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/prime-capacitor DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

### Tests, Benchmarks, And Tools ###

if(PRIME_CAPACITOR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(PRIME_CAPACITOR_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
if(PRIME_CAPACITOR_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
if(PRIME_CAPACITOR_BUILD_FUZZERS)
    add_subdirectory(fuzz)
endif()
