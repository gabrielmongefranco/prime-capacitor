/*
This file is part of Prime Capacitor
big-primality.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-26
Summary: Internal interface of the primality tests for large numbers: the
         bounded-base test, so that the tests can run it with a small number
         of bases at a time; the strong test to base 2, which can also report
         a divisor of a number it rejects; the check of a caller's thread
         count that every test for large numbers shares; and the routing of
         strict mode, with the settings that let the tests reach its rare
         outcomes.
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

#ifndef PRIME_CAPACITOR_BIG_PRIMALITY_HPP
#define PRIME_CAPACITOR_BIG_PRIMALITY_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "big-arithmetic.hpp"
#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {

/// The most prime bases that the bounded-base test for large numbers lists and
/// tests at a time: 2^16 primes, which take 512 KB. It holds a whole number of
/// groups of four or eight bases, so every group but the last one is full.
inline constexpr std::size_t bounded_base_chunk_size = std::size_t{1} << 16;

/// The bounded-base test of n, without trial division: base 2 first, then
/// every other prime base up to the bound, listed chunk_size bases at a time.
/// n must be odd and at least 2^64, given as words with a nonzero top word.
/// thread_count is the number of threads to use, from 1 to
/// maximum_thread_count; without thread support every base runs on the
/// calling thread.
///
/// The library always uses bounded_base_chunk_size. The tests pass a small
/// chunk_size, so that numbers of a few hundred bits reach the code for later
/// chunks. Any chunk_size of 1 or more gives the same answer. Throws
/// std::invalid_argument when chunk_size is 0.
bool passes_bounded_base_test(const std::vector<Word>& n, unsigned thread_count,
                              std::size_t chunk_size = bounded_base_chunk_size);

/// The strong probable-prime test of n to base 2 alone, the first step of
/// the bounded-base test. n must be odd and at least 3, given as words with a
/// nonzero top word. A false answer proves n composite; a true answer proves
/// nothing, and another test must decide n. It takes one modular squaring of
/// n per bit of n, so its time grows with the cube of the length of n.
///
/// divisor asks for the divisor of n that a failing test sometimes exposes.
/// A null pointer means no divisor is wanted; the test then does no extra
/// work and takes no extra memory. With a pointer, the vector is cleared
/// first and is left empty unless the test's own sequence of squares reaches
/// 1 from a square root of 1 other than 1 and -1, which splits n. Any value
/// written is above 1, below n, and has been checked by dividing it into n.
/// A true answer never writes a divisor, because a number that passes the
/// test exposes no such square root. Throws InternalError when a divisor
/// fails the library's own check.
bool passes_strong_test_to_base_2(const std::vector<Word>& n, std::vector<Word>* divisor = nullptr);

/// Checks a thread count from a caller and returns the number of threads to
/// use, from 1 to maximum_thread_count: all_processors (0) becomes the
/// processor count, and every count becomes 1 without thread support.
/// Throws std::invalid_argument when thread_count is above
/// maximum_thread_count.
unsigned threads_to_use(unsigned thread_count);

/// Settings that only the tests use to reach the rare outcomes of strict
/// mode for numbers of 2^64 and above, which natural inputs reach only after
/// minutes of work. The routing writes the counters, so it takes a pointer
/// to a non-const value; a null pointer means none.
struct StrictRoutingHooks {
    /// When true, APR-CL is not run, and the routing treats its answer as
    /// unknown.
    bool force_apr_cl_unknown = false;
    /// When true, ECPP is not run, and the routing treats its answer as
    /// unknown.
    bool force_ecpp_unknown = false;
    /// How many times the routing reached APR-CL and ECPP, counted whether or
    /// not the method was forced to unknown.
    std::uint64_t apr_cl_calls = 0;
    std::uint64_t ecpp_calls = 0;
};

/// Decides n in strict mode with proofs that do not depend on the
/// generalized Riemann hypothesis: trial division by the primes below 1,024,
/// the tests for Mersenne and Proth numbers, the strong test to base 2,
/// APR-CL up to maximum_apr_cl_bits, and ECPP with a checked certificate up
/// to maximum_certificate_bits. n is at least 2^64 and has at most
/// maximum_big_integer_bits bits, given as words with a nonzero top word.
/// thread_count is from 1 to maximum_thread_count. Throws
/// ProofNotFoundError, naming the methods tried, when none of them decides
/// n, std::bad_alloc when memory runs out, and InternalError when a
/// self-check fails.
bool is_prime_strict(const std::vector<Word>& n, unsigned thread_count, StrictRoutingHooks* hooks);

/// next_prime and previous_prime for a BigInteger, with the hooks of
/// is_prime_strict for each candidate in strict mode. The public functions
/// call these with a null pointer. thread_count is as for the public
/// functions, and is checked here.
BigInteger next_prime_routed(const BigInteger& n, Mode mode, unsigned thread_count, StrictRoutingHooks* hooks);
std::optional<BigInteger> previous_prime_routed(const BigInteger& n, Mode mode, unsigned thread_count,
                                                StrictRoutingHooks* hooks);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIG_PRIMALITY_HPP
