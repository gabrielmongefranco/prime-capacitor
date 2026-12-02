/*
This file is part of Prime Capacitor
ecpp.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Internal interface of elliptic curve primality proving (ECPP): the
         prover that finds the chain of curves, before its certificate is
         written and checked.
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

#ifndef PRIME_CAPACITOR_ECPP_HPP
#define PRIME_CAPACITOR_ECPP_HPP

#include <cstdint>
#include <vector>

#include "prime-capacitor/primality-proof.hpp"

#include "big-arithmetic.hpp"
#include "certificate-writer.hpp"

namespace prime_capacitor::detail {

/// Settings that only the tests use. Defined by the ECPP code; a null
/// pointer means none.
struct EcppTestHooks;

/// The outcome of the prover before its certificate is checked.
struct EcppRun {
    ProofResult result = ProofResult::unknown;
    /// When result is prime: the steps from n down to one small step.
    std::vector<CertificateStep> steps;
    /// When result is composite and a factor was found: f with 1 < f < n.
    std::vector<Word> factor;
    /// When result is composite and no factor was found: a base from 2 to
    /// n - 2 to which n fails the strong test.
    std::uint64_t witness_base = 0;
};

/// Runs ECPP on n. n is odd, has a nonzero top word, is at least 2^64 and
/// has already passed the strong test to base 2. thread_count is from 1 to
/// maximum_thread_count. Never lets std::invalid_argument escape. Throws
/// InternalError when a self-check fails and std::bad_alloc when memory runs
/// out.
EcppRun prove_ecpp_unchecked(const std::vector<Word>& n, const EcppOptions& options, unsigned thread_count,
                             const EcppTestHooks* hooks);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_ECPP_HPP
