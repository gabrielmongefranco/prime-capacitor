/*
This file is part of Prime Capacitor
fuzz-certificate.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Placeholder for the fuzz target of the certificate checker, and its
         standalone program. Both accept every input and check nothing,
         because this build has no certificate checker.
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

#include <cstddef>
#include <cstdint>
#include <cstdio>

#if !defined(PRIME_CAPACITOR_FUZZ_STANDALONE)

// ### Fuzzing Engine Entry Point ###

/// Called by libFuzzer once for each input it generates. Returns 0 because
/// every input is acceptable.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* /* data */, std::size_t /* size */) {
    return 0;
}

#else

// ### Standalone Entry Point ###

/// Reports that nothing was checked and returns 0. Any arguments are ignored.
int main() {
    std::printf("This build of Prime Capacitor has no certificate checker, so no certificates were checked.\n");
    return 0;
}

#endif
