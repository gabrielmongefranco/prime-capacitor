# This file is part of Prime Capacitor
# tests/run-tool-test.cmake
# Author(s): Gabriel Mongefranco
# Created: 2026-12-07
# Last Modified: 2026-12-07
# Summary: Runs one command-line tool of the project and checks its exit
#          status and its output. CTest's PASS_REGULAR_EXPRESSION ignores the
#          exit status, so the smoke tests in tools/CMakeLists.txt run this
#          script instead. Run it with cmake -DTOOL=<the program>
#          -DTOOL_ARGUMENTS=<the arguments> -DEXPECTED_STATUS=<the exit code>
#          -DEXPECTED_OUTPUT=<a regular expression> [-DFORBIDDEN_OUTPUT=<a
#          regular expression>] [-DTOOL_EMULATOR=<the emulator of a cross
#          build>] -P on this file.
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

foreach(SETTING_NAME IN ITEMS TOOL EXPECTED_STATUS EXPECTED_OUTPUT)
    if(NOT DEFINED ${SETTING_NAME})
        message(FATAL_ERROR "${SETTING_NAME} is not set. Run this script with -D${SETTING_NAME}=<value>.")
    endif()
endforeach()

### Run The Tool ###

# In a cross build the program is for another processor, so it runs under the
# emulator the toolchain names. The emulator is empty for an ordinary build.
set(RUN_COMMAND "")
if(DEFINED TOOL_EMULATOR AND NOT TOOL_EMULATOR STREQUAL "")
    list(APPEND RUN_COMMAND ${TOOL_EMULATOR})
endif()
list(APPEND RUN_COMMAND "${TOOL}" ${TOOL_ARGUMENTS})

# Standard output and standard error are kept apart so that the report below
# can name the one that holds a problem, and both are searched.
execute_process(
    COMMAND ${RUN_COMMAND}
    RESULT_VARIABLE RUN_STATUS
    OUTPUT_VARIABLE RUN_OUTPUT
    ERROR_VARIABLE RUN_ERRORS)
set(RUN_TEXT "${RUN_OUTPUT}${RUN_ERRORS}")

### Check The Exit Status And The Output ###

# RESULT_VARIABLE holds the exit code as text, or a sentence when the program
# could not run or was ended by a signal, so the two are compared as text.
set(PROBLEMS "")
if(NOT RUN_STATUS STREQUAL EXPECTED_STATUS)
    list(APPEND PROBLEMS "The tool ended with ${RUN_STATUS} instead of ${EXPECTED_STATUS}.")
endif()
if(NOT RUN_TEXT MATCHES "${EXPECTED_OUTPUT}")
    list(APPEND PROBLEMS "The output does not match the expected text ${EXPECTED_OUTPUT}.")
endif()
if(DEFINED FORBIDDEN_OUTPUT AND NOT FORBIDDEN_OUTPUT STREQUAL "" AND RUN_TEXT MATCHES "${FORBIDDEN_OUTPUT}")
    list(APPEND PROBLEMS "The output matches ${FORBIDDEN_OUTPUT}, which a correct run never prints.")
endif()

### Report ###

if(NOT PROBLEMS STREQUAL "")
    string(REPLACE ";" "\n  " PROBLEM_LINES "${PROBLEMS}")
    message(FATAL_ERROR
        "The run of ${TOOL} with the arguments ${TOOL_ARGUMENTS} failed:\n"
        "  ${PROBLEM_LINES}\n"
        "Standard output:\n${RUN_OUTPUT}\n"
        "Standard error:\n${RUN_ERRORS}")
endif()
message(STATUS "The tool ended with ${RUN_STATUS} and printed:\n${RUN_TEXT}")
