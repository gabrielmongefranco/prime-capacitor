# This file is part of Prime Capacitor
# packaging/build-folder.sh
# Author(s): Gabriel Mongefranco
# Created: 2026-12-07
# Last Modified: 2026-12-07
# Summary: Resolves a folder a caller named and checks that it is safe to
#          empty, for the packaging scripts that delete their build folder
#          before they build in it. Sourced by those scripts; running this file
#          on its own does nothing.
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

### Refuse A Name That Is Not A Plain Name ###

# A name that reaches a build folder path has to be a name and nothing else.
# A slash or a pair of dots in it would move the folder somewhere the caller
# never meant, and that folder is deleted.
#
# Arguments: the name, what it names, which appears in the message, and an
# example of a name that is accepted, which appears there too.
prime_capacitor_require_plain_name() {
    case "$1" in
        ""|-*|*[!a-zA-Z0-9.+_-]*|*..*)
            echo "Error: \"$1\" is not a $2 this script accepts." >&2
            echo "Use a plain name of letters, digits, dots, plus signs, underscores and" >&2
            echo "hyphens, such as $3." >&2
            return 2
            ;;
    esac
}

### Resolve A Folder The Caller Named ###

# A relative folder name is read against the folder the caller is in, and the
# rest of a script needs one absolute path. CDPATH is unset for the move,
# because a search path makes cd look for a relative name in the folders it
# lists, move to the first match it finds there, and print where it went. That
# would resolve a folder the caller never named, and add a second line to the
# answer. The name is passed as an operand, so a leading hyphen stays part of
# it instead of reading as an option.
#
# Argument: the folder, which has to exist already. It prints the folder,
# resolved through any symbolic link, and returns 2 when it cannot.
prime_capacitor_resolve_directory() {
    # An empty name would send cd to the home folder.
    if [ -z "$1" ]; then
        return 2
    fi
    (unset CDPATH; cd -- "$1" && pwd -P) || return 2
}

### Record A Folder As A Build Folder ###

# The marker says what the folder is for, in words, because it is the one file
# that tells these scripts they may empty the folder. It names the folder it
# was written for, so that a copy of it somewhere else means nothing.
#
# Argument: the folder, already resolved.
prime_capacitor_write_build_marker() {
    cat > "$1/.prime-capacitor-build" <<MARKER
This folder is a build folder of the Prime Capacitor packaging scripts.
They empty it completely before every build. Delete this file, or the folder,
if you want to keep anything in it.
folder: $1
MARKER
}

### Claim A Folder That May Be Emptied ###

# Everything in a build folder is deleted before a build starts, so the folder
# has to be one that can be thrown away. This refuses a folder that is the
# repository or holds it, a folder whose contents cannot be read, and a folder
# holding files these scripts did not create. A folder it accepts is left with
# an empty marker file, which is how a later run knows the folder is its own,
# and that marker is written before anything is deleted, so a delete stopped
# halfway still leaves a folder a later run accepts.
#
# Arguments: the repository folder, the folder to claim, and a folder to
# suggest in a message. It prints the claimed folder, resolved through any
# symbolic link, and returns 2 without printing anything when it refuses.
prime_capacitor_claim_build_folder() {
    local repository_directory="$1"
    local build_directory="$2"
    local suggestion="$3"
    local was_created="no"
    local as_given="$2"
    local marker_file ancestor parent contents

    # The folder has to exist before its path can be resolved, so one that
    # does not is created here and removed again if a check below refuses it.
    if [ ! -d "${build_directory}" ]; then
        mkdir -p -- "${build_directory}" || return 2
        was_created="yes"
    fi
    # A symbolic link is followed to the folder it names, so that a link to the
    # repository is recognized as the repository, and so that the delete empties
    # the folder rather than removing the link and leaving the folder behind
    # under a name nothing points to.
    build_directory="$(prime_capacitor_resolve_directory "${build_directory}")" || return 2
    marker_file="${build_directory}/.prime-capacitor-build"

    # The repository and each folder above it are compared by what they are
    # rather than by how they are spelled, because one folder can have several
    # names: a symbolic link, a mounted copy, or a path through either of those.
    ancestor="$(prime_capacitor_resolve_directory "${repository_directory}")" || return 2
    while : ; do
        if [ "${build_directory}" -ef "${ancestor}" ]; then
            if [ "${as_given}" = "${build_directory}" ]; then
                echo "Error: ${build_directory} is the repository itself, or a folder that holds it." >&2
            else
                echo "Error: ${as_given} leads to ${build_directory}, which is the" >&2
                echo "repository itself, or a folder that holds it." >&2
            fi
            echo "The build folder is deleted before each build. Name a folder of its own," >&2
            echo "such as ${suggestion}." >&2
            if [ "${was_created}" = "yes" ]; then
                rmdir "${build_directory}" 2>/dev/null || true
            fi
            return 2
        fi
        parent="$(dirname "${ancestor}")"
        if [ "${parent}" = "${ancestor}" ]; then
            break
        fi
        ancestor="${parent}"
    done

    # A folder whose contents cannot be read counts as a folder holding
    # something, because the alternative is deleting what could not be seen.
    if ! contents="$(ls -A "${build_directory}" 2>/dev/null)"; then
        echo "Error: ${build_directory} cannot be read, so there is no telling what is in it." >&2
        echo "The build folder is deleted before each build. Name a folder you can read," >&2
        echo "such as ${suggestion}." >&2
        if [ "${was_created}" = "yes" ]; then
            rmdir "${build_directory}" 2>/dev/null || true
        fi
        return 2
    fi
    # Only the marker file counts as permission to delete the folder. A CMake
    # cache is not enough, because a folder holding somebody's own build of
    # this library has one too, and that build is the folder the project's own
    # instructions tell a reader to create. The marker names the folder it was
    # written for, so a copy of it that arrives with restored or unpacked files
    # does not hand over a different folder.
    if [ -n "${contents}" ] && ! grep -qxF "folder: ${build_directory}" "${marker_file}" 2>/dev/null; then
        echo "Error: ${build_directory} holds files that these scripts did not create." >&2
        echo "The whole build folder is deleted before each build, so only an empty folder" >&2
        echo "or one these scripts have used before is accepted. Name a folder of its own," >&2
        echo "such as ${suggestion}, or empty this one yourself first." >&2
        return 2
    fi
    prime_capacitor_write_build_marker "${build_directory}" || return 2
    echo "${build_directory}"
}
