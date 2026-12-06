/*
This file is part of Prime Capacitor
prime-capacitor.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-06
Summary: C++17 interface of the exact library: is prime, next prime, and previous
         prime for unsigned 64-bit integers, plus the optional larger prime table.
         It also includes the interfaces for large numbers, factoring,
         combinatorial numbers, prime exponents, numbers of the form b^n + c,
         the public key audit, and the primality proofs with their certificates.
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

#ifndef PRIME_CAPACITOR_PRIME_CAPACITOR_HPP
#define PRIME_CAPACITOR_PRIME_CAPACITOR_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>

#include "prime-capacitor.h"

namespace prime_capacitor {

/// The largest prime that fits in 64 bits: 2^64 - 59.
inline constexpr std::uint64_t largest_64_bit_prime = PC_LARGEST_PRIME_U64;

/// The largest gap between consecutive primes below 2^64. It follows the prime
/// 18,361,375,334,787,046,697 and was established by an exhaustive search.
inline constexpr std::uint64_t maximum_prime_gap = 1550;

/// The built-in prime table has an entry for every integer below this limit.
/// It is 2^20 rounded up to a multiple of 30.
inline constexpr std::uint64_t built_in_table_limit = 1048590;

/// The largest table limit that PrimeTable accepts: 2^40.
inline constexpr std::uint64_t maximum_table_limit = PC_TABLE_MAX_LIMIT;

/// Chooses the primality test used above the prime table.
enum class Mode {
    /// Below 2^64, the fixed-base test: Miller-Rabin with seven fixed bases.
    /// Its correctness rests on a computed list of every base-2 pseudoprime
    /// below 2^64. For a BigInteger of 2^64 and above, the tests for special
    /// forms, then APR-CL from 768 to 4,096 bits and the bounded-base test at
    /// every other size, whichever was faster in the measurements.
    standard,
    /// Below 2^64, the bounded-base test: Miller-Rabin with every prime base
    /// up to ln(n)^2, or up to 2 * ln(n)^2 for n below 3,000. Its correctness
    /// rests on the theorem of Lamzouri, Li, and Soundararajan (Bach's theorem
    /// below 3,000) and the proof of the generalized Riemann hypothesis. It is
    /// much slower for prime inputs. For a BigInteger of 2^64 and above, only
    /// proofs that do not depend on that hypothesis: the tests for special
    /// forms, APR-CL up to 4,096 bits, and ECPP with a checked certificate up
    /// to 16,384 bits. When none of them decides, the functions for a
    /// BigInteger throw ProofNotFoundError.
    strict
};

/// Thrown when the library detects a defect in itself, such as a search that
/// passes the largest known gap between primes without finding a prime.
/// A correct build never throws it. Please report it if you see it.
class PRIME_CAPACITOR_TYPE_API InternalError : public std::logic_error {
public:
    using std::logic_error::logic_error;
};

/// Thrown by is_prime, next_prime and previous_prime for a BigInteger in
/// strict mode when no proof that strict mode allows could decide whether a
/// number of 2^64 or more is prime. Strict mode never falls back to a test
/// whose correctness depends on the generalized Riemann hypothesis there. The
/// message says which methods were tried; usage.md lists the sizes where this
/// happens.
class PRIME_CAPACITOR_TYPE_API ProofNotFoundError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Is prime. Returns true when n is prime. The answer is exact for every n.
///
/// 0 and 1 are not prime. Inputs below built_in_table_limit are looked up in
/// the built-in prime table, which is built in memory on first use. Larger
/// inputs use the test chosen by mode.
///
/// The call never throws, allocates no memory, and is safe to use from several
/// threads at once. It does not run in constant time, so do not use it on
/// values that must stay secret.
PRIME_CAPACITOR_API bool is_prime(std::uint64_t n, Mode mode = Mode::standard) noexcept;

/// Next prime. Returns the smallest prime greater than n. The search is
/// strict: the next prime after 7 is 11. For n below 2 the result is 2.
///
/// Returns no value when n is largest_64_bit_prime or more, because the next
/// prime does not fit in 64 bits. Throws InternalError only if the library
/// detects a defect in itself. Safe to use from several threads at once.
PRIME_CAPACITOR_API std::optional<std::uint64_t> next_prime(std::uint64_t n, Mode mode = Mode::standard);

/// Previous prime. Returns the largest prime less than n. The search is
/// strict: the previous prime before 7 is 5.
///
/// Returns no value when n is 2 or less, because no smaller prime exists.
/// Throws InternalError only if the library detects a defect in itself. Safe to
/// use from several threads at once.
PRIME_CAPACITOR_API std::optional<std::uint64_t> previous_prime(std::uint64_t n, Mode mode = Mode::standard);

/// The largest x that count_primes accepts: 10^14. Counting the primes up to
/// this value takes about 20 seconds and 120 MB of memory.
inline constexpr std::uint64_t maximum_count_limit = PC_COUNT_MAX_LIMIT;

/// The largest n that nth_prime accepts: the number of primes up to
/// maximum_count_limit, which is 3,204,941,750,802.
inline constexpr std::uint64_t maximum_nth_prime_index = PC_NTH_PRIME_MAX_INDEX;

/// Prime count. Returns the number of primes less than or equal to x, which
/// is written pi(x). For example, count_primes(100) is 25. The answer is exact.
///
/// Inputs below built_in_table_limit are counted in the built-in prime table.
/// Larger inputs use a combinatorial method that takes time in proportion to
/// about x^(3/4) and memory in proportion to sqrt(x): about 0.5 seconds for
/// 10^12 and 20 seconds for 10^14.
///
/// Throws std::length_error when x is above maximum_count_limit, and
/// std::bad_alloc when memory runs out. Safe to use from several threads at
/// once. Check a value that comes from an untrusted source before passing it in.
PRIME_CAPACITOR_API std::uint64_t count_primes(std::uint64_t x);

/// Prime count in a range. Returns the number of primes p with
/// low <= p <= high. The answer is exact for every 64-bit range.
///
/// The range is sieved, so the time grows with the length of the range and
/// with the number of primes up to sqrt(high). A range of one billion numbers
/// takes about 1.6 seconds near 10^12 and about 17 seconds near 2^64. Near
/// 2^64 the library first collects every prime below 2^32, which takes about
/// 4 seconds and 400 MB of memory.
///
/// Throws std::invalid_argument when low is greater than high, and
/// std::bad_alloc when memory runs out. Safe to use from several threads at once.
PRIME_CAPACITOR_API std::uint64_t count_primes_between(std::uint64_t low, std::uint64_t high);

/// The n-th prime: nth_prime(1) is 2, nth_prime(2) is 3, and nth_prime(25) is
/// 97. The answer is exact.
///
/// The library estimates the answer with the logarithmic integral li(x), counts
/// the primes up to a point that is proven to lie below the answer, and sieves
/// forward from there. The proven error limit for li(x), which follows from the
/// Riemann hypothesis, keeps the sieved range short. The time is close to that
/// of count_primes for the answer.
///
/// Throws std::invalid_argument when n is 0, std::length_error when n is above
/// maximum_nth_prime_index, and std::bad_alloc when memory runs out. Safe to
/// use from several threads at once.
PRIME_CAPACITOR_API std::uint64_t nth_prime(std::uint64_t n);

/// Runs the fixed-base test on n without using any prime table: trial division
/// by small primes, then Miller-Rabin with the bases 2, 325, 9375, 28178,
/// 450775, 9780504, and 1795265022. Inputs below 4,759,123,141 use the bases
/// 2, 7, and 61 instead, which are enough in that range. Returns true when n is
/// prime; the answer is exact for every n. Never throws.
PRIME_CAPACITOR_API bool is_prime_fixed_base(std::uint64_t n) noexcept;

/// Runs the bounded-base test on n without using any prime table and without
/// trial division: Miller-Rabin with every prime base up to ln(n)^2, or up to
/// 2 * ln(n)^2 for n below 3,000. The library uses bit_length(n) * ln(2) in
/// place of ln(n), which is never smaller, so it may try a few more bases than
/// the theorem needs. A 64-bit input uses at most 297 bases, the primes up to
/// 1,967. Returns true when n is prime; the answer is exact for every n. Never
/// throws.
PRIME_CAPACITOR_API bool is_prime_bounded_base(std::uint64_t n) noexcept;

/// A larger prime table that the caller creates. It holds one bit for each
/// integer below its limit that is not divisible by 2, 3, or 5, which takes one
/// byte for every 30 integers.
///
/// The table is read-only after construction, so several threads may use one
/// table at once. It can be moved but not copied.
///
/// A table whose limit is not above built_in_table_limit is still built, but
/// the lookups use the built-in table, which covers at least as much.
class PrimeTable {
public:
    /// Builds a table with an entry for every integer below limit. The limit is
    /// rounded up to a multiple of 30; limit() reports the value in use.
    /// Building takes time in proportion to the limit and allocates about
    /// limit / 30 bytes: 33 MB for 10^9 and 143 MB for 2^32.
    ///
    /// Throws std::length_error when limit is above maximum_table_limit or the
    /// table cannot be addressed on this platform, and std::bad_alloc when the
    /// memory cannot be allocated. Check a limit that comes from an untrusted
    /// source before passing it in.
    PRIME_CAPACITOR_API explicit PrimeTable(std::uint64_t limit);

    PRIME_CAPACITOR_API ~PrimeTable();
    PRIME_CAPACITOR_API PrimeTable(PrimeTable&& other) noexcept;
    PRIME_CAPACITOR_API PrimeTable& operator=(PrimeTable&& other) noexcept;
    PrimeTable(const PrimeTable&) = delete;
    PrimeTable& operator=(const PrimeTable&) = delete;

    /// The table limit in use: every integer below it has an entry.
    PRIME_CAPACITOR_API std::uint64_t limit() const noexcept;

    /// The memory the table data uses, in bytes.
    PRIME_CAPACITOR_API std::size_t size_in_bytes() const noexcept;

    /// Is prime. Inputs below limit() are looked up in a table. Other inputs
    /// are answered as by prime_capacitor::is_prime. The answers are the same
    /// either way. Never throws.
    PRIME_CAPACITOR_API bool is_prime(std::uint64_t n) const noexcept;

    /// Next prime, as prime_capacitor::next_prime, scanning this table while
    /// the search stays below limit().
    PRIME_CAPACITOR_API std::optional<std::uint64_t> next_prime(std::uint64_t n) const;

    /// Previous prime, as prime_capacitor::previous_prime, scanning this table
    /// while the search stays below limit().
    PRIME_CAPACITOR_API std::optional<std::uint64_t> previous_prime(std::uint64_t n) const;

private:
    std::unique_ptr<std::uint8_t[]> bytes_;
    std::size_t byte_count_ = 0;
};

} // namespace prime_capacitor

#include "big-integer.hpp"
#include "number-theory.hpp"
#include "structured-numbers.hpp"
#include "valuations.hpp"
#include "power-forms.hpp"
#include "key-audit.hpp"
#include "primality-proof.hpp"

#endif // PRIME_CAPACITOR_PRIME_CAPACITOR_HPP
