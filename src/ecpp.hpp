/*
This file is part of Prime Capacitor
ecpp.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-07
Summary: Internal interface of elliptic curve primality proving (ECPP): the
         prover that finds the chain of curves, before its certificate is
         written and checked, and the checks of the prover's answers that
         the public prove_prime_ecpp applies.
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

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "prime-capacitor/primality-proof.hpp"

#include "big-arithmetic.hpp"
#include "certificate-writer.hpp"

namespace prime_capacitor::detail {

/// Counts of the work that one run of the prover did, for the tests and for
/// measurements.
struct EcppStatistics {
    /// The steps of the chain that the prover returned, the small step
    /// included.
    std::uint64_t steps = 0;
    /// The times the prover went back to the down-run: when it gave up on a
    /// number and went back to the number before it, and when a step of the
    /// up-run failed.
    std::uint64_t backtracks = 0;
    /// The discriminants for which a square root was looked for.
    std::uint64_t discriminants_tried = 0;
    /// The square roots of prime discriminants computed modulo some number.
    std::uint64_t square_roots = 0;
    /// The candidate cofactors that got the strong test to base 2.
    std::uint64_t strong_tests = 0;
    /// The steps of the up-run that failed and sent the prover back to the
    /// down-run.
    std::uint64_t up_run_failures = 0;
    /// The work counted against the budget, in the units of
    /// default_ecpp_work_budget.
    std::uint64_t work = 0;
};

/// The work, in units of one 64-bit word product, that the down-run may
/// spend before the prover answers unknown. A modular exponentiation with an
/// exponent of b bits modulo a number of k words counts as b * k^2 units, a
/// square root of a prime discriminant as three of them, and the removal of
/// small primes from a curve order as half of one. One such exponentiation
/// took 0.8 seconds at 16,384 bits (k = 256) on the reference machine, so
/// the budget of 2^40 units stands for about 15 minutes of exponentiations
/// there; a 2,048-bit proof uses about 2^33 units.
inline constexpr std::uint64_t default_ecpp_work_budget = std::uint64_t{1} << 40;

/// Settings that only the tests use. Defined by the ECPP code; a null
/// pointer means none.
struct EcppTestHooks {
    /// Called for each cofactor q that passes every test of the down-run,
    /// with the index of its step (0 for the step of n). Returning true makes
    /// the prover treat q as unusable, as if a later test had shown it
    /// composite. Called on the thread that called the prover.
    std::function<bool(std::size_t step, const std::vector<Word>& q)> reject_cofactor;
    /// Called for each step of the up-run with its index, its number and its
    /// q. Returning true makes the step fail, as a step for a composite
    /// number can. May be called on several threads at once, so it must
    /// depend only on its arguments.
    std::function<bool(std::size_t step, const std::vector<Word>& n, const std::vector<Word>& q)> fail_up_run_step;
    /// Replaces default_ecpp_work_budget when not zero.
    std::uint64_t work_budget = 0;
    /// Receives the counts of the run when not null.
    EcppStatistics* statistics = nullptr;
};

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

/// Writes the certificate for n with these steps and checks it with the
/// library's certificate checker. A certificate that passes gives prime,
/// with the certificate text. A check that cannot finish within its work limit gives
/// unknown, because the proof could not be confirmed. Any other rejection
/// means that the prover and the checker disagree, which is a defect, so it
/// throws InternalError. Defined in primality-proof.cpp, which uses it for
/// every prime answer of prove_prime_ecpp.
EcppProof checked_ecpp_certificate(const BigInteger& n, const std::vector<CertificateStep>& steps);

/// Confirms a composite answer of the prover with arithmetic of its own: a
/// proper divisor of n in run.factor, or else a base run.witness_base from 2
/// to n - 2 to which n fails the strong test. n is odd and at least 5.
/// Returns a composite answer when the evidence holds, and throws
/// InternalError when it does not, which is a defect. Defined in
/// primality-proof.cpp, which uses it for every composite answer of the
/// prover.
EcppProof confirmed_ecpp_composite(const BigInteger& n, const EcppRun& run);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_ECPP_HPP
