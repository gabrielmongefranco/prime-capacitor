/*
This file is part of Prime Capacitor
apr-cl.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Internal interface of the APR-CL test, the Jacobi sum test of Cohen
         and Lenstra, which proves a large number prime or composite.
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

#ifndef PRIME_CAPACITOR_APR_CL_HPP
#define PRIME_CAPACITOR_APR_CL_HPP

#include <vector>

#include "prime-capacitor/primality-proof.hpp"

#include "big-arithmetic.hpp"

namespace prime_capacitor::detail {

/// Settings that only the tests use: a forced t, faults to inject, and
/// counters of the branches taken. Defined by the APR-CL code; a null
/// pointer means none.
struct AprClTestHooks;

/// Proves n prime or composite with APR-CL. n is odd, has a nonzero top word,
/// and is at least 2^64; with hooks that force a small t, n may be smaller
/// but must be larger than every prime that divides t * e(t). n may then
/// equal a candidate of the extra-prime search, which skips that candidate.
/// thread_count is from 1 to maximum_thread_count. Throws InternalError when
/// a self-check fails and std::bad_alloc when memory runs out.
ProofResult prove_apr_cl(const std::vector<Word>& n, unsigned thread_count, const AprClTestHooks* hooks);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_APR_CL_HPP
