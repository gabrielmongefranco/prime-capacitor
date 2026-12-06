# This file is part of Prime Capacitor
# packaging/toolchains/linux-aarch64.cmake
# Author(s): Gabriel Mongefranco
# Created: 2026-12-06
# Last Modified: 2026-12-06
# Summary: CMake toolchain file for building 64-bit ARM Linux programs on an
#          x86-64 Linux computer, and running them under the QEMU emulator.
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

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(PRIME_CAPACITOR_TARGET_TRIPLE aarch64-linux-gnu)
set(CMAKE_C_COMPILER ${PRIME_CAPACITOR_TARGET_TRIPLE}-gcc)
set(CMAKE_CXX_COMPILER ${PRIME_CAPACITOR_TARGET_TRIPLE}-g++)

# Look for libraries and headers in the cross-compiler's own folders, and for
# programs on the host, so that CMake does not pick up host libraries.
set(CMAKE_FIND_ROOT_PATH /usr/${PRIME_CAPACITOR_TARGET_TRIPLE})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
# A package that was staged for this target sits outside the cross-compiler's
# folders, so find_package looks in both places.
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)

# CTest and CMake's own test compilations run the emulator instead of the
# program, so the tests work on an x86-64 computer. QEMU_LD_PREFIX has to name
# the folder that holds the target's C library.
find_program(PRIME_CAPACITOR_QEMU NAMES qemu-aarch64-static qemu-aarch64)
if(PRIME_CAPACITOR_QEMU)
    set(CMAKE_CROSSCOMPILING_EMULATOR ${PRIME_CAPACITOR_QEMU} -L ${CMAKE_FIND_ROOT_PATH})
endif()
