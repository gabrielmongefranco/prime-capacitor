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

#include <cstdint>
#include <optional>
#include <vector>

#include "prime-capacitor/primality-proof.hpp"

#include "big-arithmetic.hpp"

namespace prime_capacitor::detail {

/// Settings that only the tests use: a forced t, faults to inject, and
/// counters of the branches taken. Defined by the APR-CL code; a null
/// pointer means none.
struct AprClTestHooks;

/// The number of times each branch of the APR-CL test ran. The names follow
/// the steps of H. Cohen and A. K. Lenstra, "Implementation of a new
/// primality test", Mathematics of Computation 48 (1987), (1.3), and of
/// H. Cohen and H. W. Lenstra, Jr., "Primality testing and Jacobi sums",
/// Mathematics of Computation 42 (1984), (12.1).
struct AprClBranchCounts {
    std::uint64_t odd_prime_test_values = 0;       // (i1a): p odd.
    std::uint64_t order_2_test_values = 0;         // (i1b): p^k = 2.
    std::uint64_t order_4_test_values_v1 = 0;      // (i1c): p^k = 4 and n = 1 (mod 4).
    std::uint64_t order_4_test_values_v3 = 0;      // (i1c): p^k = 4 and n = 3 (mod 4).
    std::uint64_t power_of_2_test_values = 0;      // (i1d): p = 2 and k >= 3.
    std::uint64_t condition_met_at_start = 0;      // (f): n^(p-1) is not 1 modulo p^2.
    std::uint64_t condition_met_by_pair = 0;       // (h2).
    std::uint64_t condition_met_by_extra_check = 0; // (h3): q^((n-1)/2) = -1 modulo n.
    std::uint64_t extra_search_odd_p = 0;          // Steps (i) and (j) for an odd p.
    std::uint64_t extra_search_2_n_1_mod_4 = 0;    // Steps (i) and (j) for p = 2, n = 1 (mod 4).
    std::uint64_t extra_search_2_n_3_mod_8 = 0;    // Steps (i) and (j) for p = 2, n = 3 (mod 8).
    std::uint64_t extra_search_2_n_7_mod_8 = 0;    // Steps (i) and (j) for p = 2, n = 7 (mod 8).
    std::uint64_t extra_search_skipped_n = 0;      // A candidate q equal to n, skipped.
    std::uint64_t extra_search_exhausted = 0;      // No candidate q found: the answer is unknown.
    std::uint64_t composite_by_common_factor = 0;  // A prime of t or s divides n.
    std::uint64_t composite_by_pair = 0;           // A Jacobi sum test failed.
    std::uint64_t composite_by_extra_check = 0;    // (h3): q^((n-1)/2) is not -1 modulo n.
    std::uint64_t composite_by_extra_pair = 0;     // (j): the test of an extra prime failed or gave p | h.
    std::uint64_t composite_by_extra_divisor = 0;  // (i): a candidate extra prime q divides n.
    std::uint64_t composite_by_final_division = 0; // Some r_i divides n.
    std::uint64_t prime_by_final_division = 0;     // Some r_i is 1 first.
};

/// Settings that only the tests use. Every setting off, which is the default,
/// gives the same work and answers as a null pointer, apart from the counts.
struct AprClTestHooks {
    /// When not zero, the test uses this even t instead of choosing one from
    /// the list, and then shrinks s and t from e(forced_t) as usual. n must
    /// be larger than every prime that divides t * e(t), and every prime
    /// power that divides t exactly must be at most 64, as for the listed t.
    /// Otherwise the test throws InternalError.
    std::uint64_t forced_t = 0;
    /// Adds 1 to the constant coefficient of the first Jacobi sum computed,
    /// before its norm is checked.
    bool corrupt_jacobi_sum = false;
    /// Skips the check that every Jacobi sum S has S * conj(S) = q.
    bool skip_norm_check = false;
    /// Skips the strong test to base 2, the Jacobi sum tests and condition
    /// L_p, so that the final trial division runs on any n that is not a
    /// perfect power and has no factor in common with t * s. Such an answer
    /// proves nothing when it is prime; the tests use it to reach the
    /// composite branch of the final trial division.
    bool skip_to_final_division = false;
    /// Uses q^2 in place of q in the check q^((n-1)/2) = -1 modulo n of step
    /// (h3). For a prime n, (q^2)^((n-1)/2) = q^(n-1) = 1 modulo n, so the
    /// check fails and the answer is composite. The tests use it to reach
    /// that branch, which none of the composite numbers they try reaches.
    bool square_extra_check_base = false;
    /// Makes the search for an extra prime q of condition L_p find none.
    bool exhaust_extra_search = false;
    /// Drops one more prime power from s after the shrinking, which breaks
    /// s^2 > n, so that the check of that condition throws InternalError.
    bool over_shrink_s = false;
    /// Counts of the branches taken. They are written only on the calling
    /// thread, and only when hooks are passed.
    mutable AprClBranchCounts counts;
};

/// Proves n prime or composite with APR-CL. n is odd, has a nonzero top word,
/// and is at least 2^64; with hooks that force a small t, n may be smaller
/// but must be larger than every prime that divides t * e(t). n may then
/// equal a candidate of the extra-prime search, which skips that candidate.
/// thread_count is from 1 to maximum_thread_count. Throws InternalError when
/// a self-check fails and std::bad_alloc when memory runs out.
ProofResult prove_apr_cl(const std::vector<Word>& n, unsigned thread_count, const AprClTestHooks* hooks);

/// The h of the Jacobi sum test of one pair, with eta = zeta^h in
/// Z[zeta_{p^k}]/(n), or no value when n fails the test of that pair, which
/// proves n composite. It runs the same code as prove_apr_cl does for the
/// pair: the Jacobi sums for the least primitive root g modulo q, the test
/// values of Cohen and A. K. Lenstra (1987), (1.3)(i1), and eta = j_0^u * j_v
/// with n = u * p^k + v. With reference true, every ring product uses the
/// reference arithmetic. Only the tests call it. n is odd, above q and p^k,
/// and has no factor in common with q; q is an odd prime below 2^32, and p^k
/// divides q - 1 and is at most 64. Throws std::invalid_argument when they
/// are not, and InternalError when a Jacobi sum fails its norm check.
std::optional<std::uint64_t> apr_cl_pair_exponent(const std::vector<Word>& n, std::uint64_t p, unsigned k,
                                                  std::uint64_t q, bool reference);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_APR_CL_HPP
