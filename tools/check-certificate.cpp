/*
This file is part of Prime Capacitor
check-certificate.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Placeholder for the command-line checker of primality certificates.
         It reports that this build has no certificate checker and exits with
         code 3.
Notes: See README file for documentation and full license information.

Copyright © 2026 Gabriel Mongefranco

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>.
*/

#include <iostream>

/// Reports that this build has no certificate checker. Exit code 3 is the
/// code the checker uses for an internal error, so a script that runs it
/// never takes the run for a verdict on a certificate.
int main() {
    std::cerr << "This build of Prime Capacitor has no certificate checker.\n";
    return 3;
}
