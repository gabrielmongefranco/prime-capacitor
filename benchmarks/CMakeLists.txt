# This file is part of Prime Capacitor
# benchmarks/CMakeLists.txt
# Author(s): Gabriel Mongefranco
# Created: 2026-11-28
# Last Modified: 2026-11-29
# Summary: Builds the benchmark program and registers a short run of it as a test.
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

### Benchmark Program ###

add_executable(prime-capacitor-benchmark benchmark.cpp)
target_link_libraries(prime-capacitor-benchmark PRIVATE prime-capacitor prime-capacitor-build-settings)
set_target_properties(prime-capacitor-benchmark PROPERTIES CXX_EXTENSIONS OFF)

### Smoke Test ###

# CMAKE_TESTING_ENABLED is set by enable_testing(), so the test is registered
# only in builds that have tests. The quick run uses small batches. It checks
# that the program runs, that the library agrees with the textbook test, and
# that the large-number rows give the expected answers; its timings are too
# short to quote.
if(CMAKE_TESTING_ENABLED)
    add_test(NAME prime-capacitor-benchmark-smoke COMMAND prime-capacitor-benchmark --quick)
    set_tests_properties(prime-capacitor-benchmark-smoke PROPERTIES TIMEOUT 120 LABELS "benchmark")
endif()
