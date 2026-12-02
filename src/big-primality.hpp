/*
This file is part of Prime Capacitor
big-primality.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-02
Summary: Internal interface of the bounded-base test for large numbers, so
         that the tests can run it with a small number of bases at a time,
         and the check of a caller's thread count that every test for large
         numbers shares.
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
#include <vector>

#include "big-arithmetic.hpp"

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
/// nonzero top word. A false answer proves n composite; a true answer leaves
/// n very likely prime but not proven. It takes one modular squaring of n
/// per bit of n, so its time grows with the cube of the length of n.
bool passes_strong_test_to_base_2(const std::vector<Word>& n);

/// Checks a thread count from a caller and returns the number of threads to
/// use, from 1 to maximum_thread_count: all_processors (0) becomes the
/// processor count, and every count becomes 1 without thread support.
/// Throws std::invalid_argument when thread_count is above
/// maximum_thread_count.
unsigned threads_to_use(unsigned thread_count);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIG_PRIMALITY_HPP
