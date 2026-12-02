/*
This file is part of Prime Capacitor
apr-cl.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Placeholder for the APR-CL test. prove_apr_cl answers unknown for
         every number, so the callers try another method.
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

#include "apr-cl.hpp"

#include <vector>

namespace prime_capacitor::detail {

// This build has no APR-CL test, so no number is decided here.
ProofResult prove_apr_cl(const std::vector<Word>& /* n */, unsigned /* thread_count */,
                         const AprClTestHooks* /* hooks */) {
    return ProofResult::unknown;
}

} // namespace prime_capacitor::detail
