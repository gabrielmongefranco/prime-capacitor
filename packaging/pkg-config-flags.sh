# This file is part of Prime Capacitor
# packaging/pkg-config-flags.sh
# Author(s): Gabriel Mongefranco
# Created: 2026-12-07
# Last Modified: 2026-12-07
# Summary: Splits a line of pkg-config output into separate compiler
#          arguments, so that the packaging scripts can hand the flags to a
#          compiler without a shell reading them first. Sourced by those
#          scripts; running this file on its own does nothing.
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

### Split One Line Of pkg-config Output ###

# pkg-config writes the flags on a single line, separates them with
# whitespace, and writes a backslash before a character that belongs to a flag
# rather than separating two of them. That is the whole of its escaping, so
# reading the line back as shell words is both more than it needs and less
# than it is safe to do: a shell would also act on the brackets, parentheses,
# dollar signs and other characters an ordinary folder name is allowed to
# hold. The line is split here instead, and each flag reaches the compiler as
# one argument with its path intact.
#
# Argument: one line of pkg-config output. It fills the array
# PKG_CONFIG_FLAGS, replacing whatever that array held before.
prime_capacitor_split_pkg_config_flags() {
    local line="$1"
    local length="${#1}"
    local position=0
    local character
    local argument=""
    local started="no"

    PKG_CONFIG_FLAGS=()
    while [ "${position}" -lt "${length}" ]; do
        character="${line:position:1}"
        case "${character}" in
            "\\")
                # The character after a backslash is part of the flag. A
                # backslash at the very end of the line has nothing after it
                # to protect, so it stands for itself.
                if [ "$((position + 1))" -lt "${length}" ]; then
                    position=$((position + 1))
                    character="${line:position:1}"
                fi
                argument="${argument}${character}"
                started="yes"
                ;;
            [[:space:]])
                # Whitespace that no backslash protects ends the flag. A run of
                # it, and any at either end of the line, separates nothing.
                if [ "${started}" = "yes" ]; then
                    PKG_CONFIG_FLAGS+=("${argument}")
                    argument=""
                    started="no"
                fi
                ;;
            *)
                argument="${argument}${character}"
                started="yes"
                ;;
        esac
        position=$((position + 1))
    done
    if [ "${started}" = "yes" ]; then
        PKG_CONFIG_FLAGS+=("${argument}")
    fi
}
