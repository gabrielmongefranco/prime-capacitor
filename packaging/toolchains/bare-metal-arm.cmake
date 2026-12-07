# This file is part of Prime Capacitor
# packaging/toolchains/bare-metal-arm.cmake
# Author(s): Gabriel Mongefranco
# Created: 2026-12-06
# Last Modified: 2026-12-06
# Summary: CMake toolchain file for compiling the library for an ARM
#          microcontroller with no operating system, which is what the
#          feasibility check for Arduino boards measures.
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

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_CXX_COMPILER arm-none-eabi-g++)

# A board needs its own startup code and linker script to make a program, so
# CMake checks the compiler by building a library rather than a program.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# The defaults describe the Cortex-M7 with hardware floating point, the
# processor in the largest Arduino boards. Override them for another board.
set(PRIME_CAPACITOR_EMBEDDED_CPU "cortex-m7" CACHE STRING "Processor to compile for")
set(PRIME_CAPACITOR_EMBEDDED_FPU "fpv5-d16" CACHE STRING "Floating-point unit to compile for")
set(PRIME_CAPACITOR_EMBEDDED_FLOAT_ABI "hard" CACHE STRING "Floating-point calling convention")

set(PRIME_CAPACITOR_EMBEDDED_FLAGS
    "-mcpu=${PRIME_CAPACITOR_EMBEDDED_CPU} -mthumb -mfpu=${PRIME_CAPACITOR_EMBEDDED_FPU} -mfloat-abi=${PRIME_CAPACITOR_EMBEDDED_FLOAT_ABI} -ffunction-sections -fdata-sections")
set(CMAKE_C_FLAGS_INIT "${PRIME_CAPACITOR_EMBEDDED_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${PRIME_CAPACITOR_EMBEDDED_FLAGS}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
