# This file is part of Prime Capacitor
# tests/check-certificate-includes.cmake
# Author(s): Gabriel Mongefranco
# Created: 2026-12-02
# Last Modified: 2026-12-07
# Summary: Checks that the certificate checker in src/certificate-check.cpp,
#          and src/certificate-check.hpp when it exists, include only the
#          allowed headers and call nothing from the prover, so that the checker
#          reaches its verdict without the code that writes certificates. Run it
#          with cmake -DSOURCE_DIRECTORY=<the src folder> -P on this file.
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

### Load Configuration ###

if(NOT DEFINED SOURCE_DIRECTORY)
    message(FATAL_ERROR "SOURCE_DIRECTORY is not set. Run this script with "
        "-DSOURCE_DIRECTORY=<the src folder of the repository>.")
endif()

# Every header that the checker may include, written as in the include line.
# No internal header of the library is allowed, so no internal code is
# reachable from the checker.
set(ALLOWED_INCLUDES
    "\"prime-capacitor/big-integer.hpp\""
    "\"prime-capacitor/primality-proof.hpp\""
    "\"prime-capacitor/prime-capacitor.hpp\""
    "\"certificate-check.hpp\""
    "<algorithm>"
    "<array>"
    "<cstddef>"
    "<cstdint>"
    "<limits>"
    "<new>"
    "<optional>"
    "<stdexcept>"
    "<string>"
    "<string_view>"
    "<utility>"
    "<vector>")

# Text that may not appear anywhere in the checker, comments included: the
# names of the public tests and provers, and of the internal namespace.
set(FORBIDDEN_TEXTS
    "is_prime"
    "next_prime"
    "previous_prime"
    "prove_prime"
    "sqrt_mod_prime"
    "factor("
    "detail::"
    "write_certificate")

### Validate Inputs ###

set(CHECKED_FILES "${SOURCE_DIRECTORY}/certificate-check.cpp")
if(NOT EXISTS "${SOURCE_DIRECTORY}/certificate-check.cpp")
    message(FATAL_ERROR "The file ${SOURCE_DIRECTORY}/certificate-check.cpp does not exist. "
        "Check the value of SOURCE_DIRECTORY.")
endif()
if(EXISTS "${SOURCE_DIRECTORY}/certificate-check.hpp")
    list(APPEND CHECKED_FILES "${SOURCE_DIRECTORY}/certificate-check.hpp")
endif()

### Check Each File ###

set(INCLUDE_COUNT 0)
foreach(CHECKED_FILE IN LISTS CHECKED_FILES)
    file(STRINGS "${CHECKED_FILE}" INCLUDE_LINES REGEX "^[ \t]*#[ \t]*include")
    foreach(INCLUDE_LINE IN LISTS INCLUDE_LINES)
        # The header name comes right after the directive. Only spaces, a
        # carriage return, or a comment may follow it.
        string(REGEX REPLACE "^[ \t]*#[ \t]*include[ \t]*" "" INCLUDE_REST "${INCLUDE_LINE}")
        string(REGEX MATCH "^(<[^>]+>|\"[^\"]+\")" HEADER_NAME "${INCLUDE_REST}")
        string(LENGTH "${HEADER_NAME}" HEADER_NAME_LENGTH)
        string(SUBSTRING "${INCLUDE_REST}" ${HEADER_NAME_LENGTH} -1 AFTER_HEADER_NAME)
        set(ALLOWED_INDEX -1)
        if(NOT HEADER_NAME STREQUAL "" AND AFTER_HEADER_NAME MATCHES "^[ \t\r]*(//.*)?$")
            list(FIND ALLOWED_INCLUDES "${HEADER_NAME}" ALLOWED_INDEX)
        endif()
        if(ALLOWED_INDEX EQUAL -1)
            message(FATAL_ERROR "${CHECKED_FILE} has the include line \"${INCLUDE_LINE}\", which the "
                "certificate checker may not use. Use only the headers listed in "
                "tests/check-certificate-includes.cmake.")
        endif()
        math(EXPR INCLUDE_COUNT "${INCLUDE_COUNT} + 1")
    endforeach()

    file(READ "${CHECKED_FILE}" FILE_CONTENT)
    foreach(FORBIDDEN_TEXT IN LISTS FORBIDDEN_TEXTS)
        string(FIND "${FILE_CONTENT}" "${FORBIDDEN_TEXT}" FORBIDDEN_POSITION)
        if(NOT FORBIDDEN_POSITION EQUAL -1)
            message(FATAL_ERROR "${CHECKED_FILE} contains the text \"${FORBIDDEN_TEXT}\", which the "
                "certificate checker may not contain, so that it calls nothing from the prover. "
                "Remove it, also from comments.")
        endif()
    endforeach()
endforeach()

### Report ###

list(LENGTH CHECKED_FILES FILE_COUNT)
if(FILE_COUNT EQUAL 1)
    set(FILE_WORD "file")
else()
    set(FILE_WORD "files")
endif()
message(STATUS "The certificate checker passed: all ${INCLUDE_COUNT} include lines in ${FILE_COUNT} ${FILE_WORD} "
    "are allowed, and no forbidden text was found.")
