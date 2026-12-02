/*
This file is part of Prime Capacitor
ecpp.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Placeholder for elliptic curve primality proving.
         prove_ecpp_unchecked answers unknown for every number, so the callers
         try another method.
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

#include "ecpp.hpp"

#include <vector>

namespace prime_capacitor::detail {

// This build has no ECPP prover, so no number is decided here.
EcppRun prove_ecpp_unchecked(const std::vector<Word>& /* n */, const EcppOptions& /* options */,
                             unsigned /* thread_count */, const EcppTestHooks* /* hooks */) {
    return EcppRun{};
}

} // namespace prime_capacitor::detail
