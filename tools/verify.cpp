/*
This file is part of Prime Capacitor
verify.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-06
Summary: The full verification tool. It runs the long checks of the library:
         every small input against a sieve, the two primality tests against
         each other, the published list of base-2 pseudoprimes, the largest
         gap between 64-bit primes, the BigInteger functions against the 64-bit
         ones, large numbers against independent Miller-Rabin,
         Lucas-Lehmer, and Proth tests, prime counts and n-th primes
         against published values and is_prime, and factoring against a
         sieve and multiplication.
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

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <new>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::Mode;

// ### Configuration ###

/// The exit codes of the program.
constexpr int exit_all_passed = 0;
constexpr int exit_check_failed = 1;
constexpr int exit_usage_error = 2;

/// Below this value the fixed-base test uses the bases 2, 7, and 61 only, so
/// the default exhaustive check covers every input that uses those three bases.
constexpr std::uint64_t default_exhaustive_limit = 4759123141u;

constexpr std::uint64_t default_bounded_limit = 100000000u;

/// The largest limit that the two table checks accept: 2^36. A table with this
/// limit takes about 2.3 GB of memory.
constexpr std::uint64_t maximum_check_limit = std::uint64_t{1} << 36;

constexpr std::uint64_t default_random_count = 20000000u;
constexpr std::uint64_t maximum_random_count = 1000000000000u;
constexpr std::uint64_t default_random_seed = 1;

/// The random check uses values with exactly this many bits, in turn.
constexpr unsigned random_smallest_bit_length = 21;
constexpr unsigned random_largest_bit_length = 64;

constexpr unsigned maximum_thread_count = 1024;

/// The number of integers that one thread takes at a time in the table checks.
constexpr std::uint64_t table_check_block_size = std::uint64_t{1} << 20;

/// The number of values that one thread takes at a time in the random check.
constexpr std::uint64_t random_check_block_size = 4096;

/// The time between two progress messages.
constexpr std::chrono::seconds progress_interval{5};

/// The number of failing inputs that a check prints as examples.
constexpr std::size_t sample_capacity = 5;

/// The published counts for the Feitsma and Galway list of base-2 Fermat
/// pseudoprimes below 2^64, and of the strong pseudoprimes among them.
constexpr std::uint64_t published_pseudoprime_count = 118968378u;
constexpr std::uint64_t published_strong_pseudoprime_count = 31894014u;

/// The pseudoprime file is read in pieces of this many bytes.
constexpr std::size_t file_chunk_size = std::size_t{8} << 20;

/// The longest valid line of the pseudoprime file: 2^64 - 1 has 20 digits.
constexpr std::size_t maximum_digit_count = 20;

/// The prime that the largest gap between 64-bit primes follows.
constexpr std::uint64_t largest_gap_start = 18361375334787046697u;

/// The number of primes that the gap check walks through below 2^64.
constexpr std::size_t gap_walk_prime_count = 100000;

constexpr std::uint64_t default_big_small_count = 2000000u;

/// The big-small check uses pseudo-random values with 2 to 64 bits. It also
/// checks every value below this count and the same number of values just
/// below 2^64, where next_prime crosses 2^64.
constexpr unsigned big_small_smallest_bit_length = 2;
constexpr std::uint64_t big_small_edge_count = 1024;

constexpr std::uint64_t default_big_random_count = 2000u;

/// The big-random check uses odd values of every bit length from 65 to its
/// largest bit length, in turn.
constexpr std::size_t big_random_smallest_bit_length = 65;
constexpr std::size_t default_big_random_largest_bit_length = 256;

/// The number of values that one thread takes at a time in the big-random
/// check. A prime value takes far longer than a composite one, so the blocks
/// are small.
constexpr std::uint64_t big_random_block_size = 16;

/// The largest bit length for big-random and the largest exponent for proth.
/// The library accepts larger numbers, but the independent checks here use
/// plain schoolbook arithmetic, and the bounded-base test of a prime above
/// this size takes hours. The pseudo-random values for a seed depend on this
/// value, so changing it changes the values that big-random tests.
constexpr std::size_t maximum_big_bit_length = 4096;
static_assert(maximum_big_bit_length <= prime_capacitor::maximum_big_integer_bits,
              "the checks must stay within the sizes that the library accepts");
constexpr std::size_t maximum_big_words = maximum_big_bit_length / 64;

/// The independent checks of large numbers divide by every prime below this
/// bound, as the library's trial division does.
constexpr std::uint32_t independent_trial_division_limit = 1024;

/// The bases of the independent Miller-Rabin test in the big-random check.
constexpr std::array<std::uint32_t, 3> independent_bases = {{2, 3, 5}};

/// The library proves Mersenne numbers with its own Lucas-Lehmer test, so the
/// time of the mersenne check is set by the independent Lucas-Lehmer test
/// here, whose time grows roughly with the fourth power of the largest
/// exponent. Up to 4,423 the check takes under 10 seconds on four threads, and
/// up to 19,937 about 400 times as long.
constexpr std::size_t default_maximum_exponent = 4423;
constexpr std::size_t maximum_mersenne_exponent = 19937;
static_assert(maximum_mersenne_exponent <= prime_capacitor::maximum_big_integer_bits,
              "the Mersenne numbers must stay within the sizes that the library accepts");

/// Every exponent p up to maximum_mersenne_exponent for which 2^p - 1 is
/// prime, from the published list of Mersenne prime exponents (OEIS A000043).
constexpr std::array<std::size_t, 24> known_mersenne_prime_exponents = {
    {2,    3,    5,    7,    13,   17,   19,   31,   61,   89,   107,  127,
     521,  607,  1279, 2203, 2281, 3217, 4253, 4423, 9689, 9941, 11213, 19937}};

/// The proth check covers k * 2^m + 1 for every odd k below this limit and
/// every m from 1 to its largest exponent with k < 2^m. With the default
/// largest exponent the check takes about a second on four threads, and its
/// time grows roughly with the fourth power of the largest exponent.
constexpr std::uint64_t proth_k_limit = 256;
constexpr std::size_t default_maximum_proth_exponent = 600;

/// The number of (k, m) pairs that one thread takes at a time in the proth check.
constexpr std::uint64_t proth_block_size = 64;

/// The proth check decides numbers of up to this many bits by trial division
/// alone, because every prime below 1,031 is among the trial primes and
/// 1,031^2 is above 2^20.
constexpr std::size_t proth_trial_division_bits = 20;

/// Every m up to maximum_big_bit_length for which 3 * 2^m + 1 is prime, from
/// the published list (OEIS A002253).
constexpr std::array<std::size_t, 24> known_three_proth_prime_exponents = {
    {1,   2,   5,   6,   8,   12,  18,  30,  36,   41,   66,   189,
     201, 209, 276, 353, 408, 438, 534, 2208, 2816, 3168, 3189, 3912}};

/// Every m up to maximum_big_bit_length for which 2^m + 1 is prime. These are
/// the Fermat primes 3, 5, 17, 257, and 65,537. For any other m, 2^m + 1 has a
/// factor 2^(m / q) + 1 for an odd prime q that divides m, or is one of the
/// Fermat numbers 2^(2^j) + 1 for j from 5 to 12, which are known composites.
constexpr std::array<std::size_t, 5> known_fermat_prime_exponents = {{1, 2, 4, 8, 16}};

/// A limit for which the number of primes below it is known.
struct KnownPrimeCount {
    std::uint64_t limit;
    std::uint64_t prime_count;
};

constexpr std::array<KnownPrimeCount, 5> known_prime_counts = {{
    {1000000u, 78498u},
    {10000000u, 664579u},
    {100000000u, 5761455u},
    {1000000000u, 50847534u},
    {std::uint64_t{1} << 32, 203280221u},
}};

/// pi(10^k), the number of primes up to 10^k, for k = 0 to 14 (OEIS A006880).
constexpr std::array<std::uint64_t, 15> published_prime_counts_at_powers_of_ten = {{
    0u, 4u, 25u, 168u, 1229u, 9592u, 78498u, 664579u, 5761455u, 50847534u, 455052511u, 4118054813u,
    37607912018u, 346065536839u, 3204941750802u,
}};

/// The 10^k-th prime for k = 0 to 12 (OEIS A006988).
constexpr std::array<std::uint64_t, 13> published_nth_primes_at_powers_of_ten = {{
    2u, 29u, 541u, 7919u, 104729u, 1299709u, 15485863u, 179424673u, 2038074743u, 22801763489u,
    252097800623u, 2760727302517u, 29996224275833u,
}};

/// The counts check covers pi(10^k) for k up to the maximum power, and the
/// 10^k-th prime for k up to the maximum power minus 2. The 10^12-th prime is
/// about 3 * 10^13, so the two parts take a similar time. pi(10^14) takes
/// about 20 seconds and the 10^12-th prime about 6 seconds.
constexpr unsigned smallest_maximum_power = 2;
constexpr unsigned default_maximum_power = 14;
constexpr unsigned nth_prime_power_offset = 2;

/// The counts check compares count_primes_between with is_prime on this many
/// ranges of counts_range_length integers.
constexpr std::uint64_t default_range_count = 100;
constexpr std::uint64_t maximum_range_count = 100000;
constexpr std::uint64_t counts_range_length = 100000;

/// A range near 2^64 first collects every prime below 2^32, which takes about
/// 4 seconds and 400 MB of memory. The counts check uses at most this many
/// threads, so it needs at most about 1.6 GB.
constexpr unsigned counts_maximum_thread_count = 4;

// ### Text Helpers ###

/// Writes a count with a comma between each group of three digits.
std::string format_count(std::uint64_t value) {
    const std::string digits = std::to_string(value);
    std::string text;
    for (std::size_t index = 0; index < digits.size(); ++index) {
        if (index != 0 && (digits.size() - index) % 3 == 0) {
            text += ',';
        }
        text += digits[index];
    }
    return text;
}

/// Writes a count and the right form of its noun, such as "1 mismatch" or
/// "3 mismatches".
std::string count_of(std::uint64_t count, std::string_view singular, std::string_view plural) {
    std::string text = format_count(count);
    text += ' ';
    text += count == 1 ? singular : plural;
    return text;
}

/// Measures the time since it was created.
class Stopwatch {
public:
    double seconds() const {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    }

private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

std::string format_seconds(double seconds) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(1) << seconds << " seconds";
    return text.str();
}

/// Prints the final line of a check to standard output and returns passed.
bool report_result(bool passed, std::string_view check_name, const std::string& details, const Stopwatch& stopwatch) {
    std::cout << (passed ? "PASS " : "FAIL ") << check_name << ": " << details << ' '
              << format_seconds(stopwatch.seconds()) << " elapsed." << std::endl;
    return passed;
}

/// Keeps the smallest few values that it is given, in ascending order. The
/// checks use it to print the first inputs that fail.
class SmallestValues {
public:
    void add(std::uint64_t value) noexcept {
        if (count_ == sample_capacity && value >= values_[count_ - 1]) {
            return;
        }
        std::size_t position = count_ < sample_capacity ? count_ : count_ - 1;
        while (position > 0 && values_[position - 1] > value) {
            values_[position] = values_[position - 1];
            --position;
        }
        values_[position] = value;
        if (count_ < sample_capacity) {
            ++count_;
        }
    }

    void add_all(const SmallestValues& other) noexcept {
        for (std::size_t index = 0; index < other.count_; ++index) {
            add(other.values_[index]);
        }
    }

    bool empty() const noexcept { return count_ == 0; }

    /// The values in ascending order.
    std::vector<std::uint64_t> values() const {
        return std::vector<std::uint64_t>(values_.begin(), values_.begin() + static_cast<std::ptrdiff_t>(count_));
    }

    /// The values as a list such as "9, 15, 21".
    std::string to_text() const {
        std::string text;
        for (std::size_t index = 0; index < count_; ++index) {
            if (index != 0) {
                text += ", ";
            }
            text += std::to_string(values_[index]);
        }
        return text;
    }

private:
    std::array<std::uint64_t, sample_capacity> values_{};
    std::size_t count_ = 0;
};

// ### Parallel Work ###

/// Runs worker(begin, end, thread_index) for every block of the range
/// 0 .. total on thread_count threads, and prints progress to standard error
/// every few seconds. Each thread takes the next free block when it finishes
/// one, so the threads stay busy when some blocks take longer than others.
///
/// The worker must not throw. unit_name names the items in the progress
/// messages, such as "integers".
void run_in_blocks(std::string_view check_name, std::string_view unit_name, std::uint64_t total,
                   std::uint64_t block_size, unsigned thread_count,
                   const std::function<void(std::uint64_t, std::uint64_t, unsigned)>& worker) {
    std::atomic<std::uint64_t> next_block{0};
    std::atomic<std::uint64_t> finished_items{0};
    std::mutex mutex;
    std::condition_variable finished_signal;
    unsigned finished_threads = 0;

    const auto run_thread = [&](unsigned thread_index) {
        for (;;) {
            const std::uint64_t block = next_block.fetch_add(1);
            // The division keeps the multiplication below from overflowing.
            if (block > total / block_size) {
                break;
            }
            const std::uint64_t begin = block * block_size;
            if (begin >= total) {
                break;
            }
            const std::uint64_t end = total - begin < block_size ? total : begin + block_size;
            worker(begin, end, thread_index);
            finished_items.fetch_add(end - begin);
        }
        const std::lock_guard<std::mutex> lock(mutex);
        ++finished_threads;
        finished_signal.notify_all();
    };

    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    unsigned started_threads = 0;
    try {
        for (; started_threads < thread_count; ++started_threads) {
            threads.emplace_back(run_thread, started_threads);
        }
    } catch (const std::system_error&) {
        // The computer refused to start another thread. The threads that did
        // start finish the work. With none, this thread does the work itself.
        if (started_threads == 0) {
            run_thread(0);
            return;
        }
    }

    const Stopwatch stopwatch;
    {
        std::unique_lock<std::mutex> lock(mutex);
        while (finished_threads < started_threads) {
            if (finished_signal.wait_for(lock, progress_interval) == std::cv_status::timeout) {
                const std::uint64_t finished = finished_items.load();
                std::cerr << check_name << ": checked " << format_count(finished) << " of " << format_count(total)
                          << ' ' << unit_name << " (" << std::fixed << std::setprecision(1)
                          << 100.0 * static_cast<double>(finished) / static_cast<double>(total) << "%) after "
                          << format_seconds(stopwatch.seconds()) << '.' << std::endl;
            }
        }
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
}

// ### Table Checks ###

/// The signature of the two primality tests that never use a prime table.
using PrimalityTest = bool (*)(std::uint64_t) noexcept;

/// The totals of one table check.
struct TableCheckTally {
    std::uint64_t table_primes = 0;
    std::uint64_t mismatches = 0;
    SmallestValues first_mismatches;
};

/// Compares a prime table with a primality test for every integer below limit.
/// The table comes from a sieve and the test never uses a table, so the two
/// answers are independent. Also compares the number of primes found with the
/// published value when one is known for this limit.
bool check_against_table(std::string_view check_name, std::string_view test_name, PrimalityTest test,
                         std::uint64_t limit, unsigned thread_count) {
    const Stopwatch stopwatch;
    std::cout << "Check " << check_name << ": compares the " << test_name
              << " test with a prime table from a sieve for every integer below " << format_count(limit) << ", on "
              << count_of(thread_count, "thread", "threads") << '.' << std::endl;

    // ### Build The Table ###

    std::optional<prime_capacitor::PrimeTable> table;
    try {
        std::cerr << check_name << ": building the prime table, which uses about "
                  << format_count(limit / 30 / 1000000 + 1) << " MB of memory." << std::endl;
        table.emplace(limit);
    } catch (const std::bad_alloc&) {
        return report_result(false, check_name,
                             "could not run because the computer does not have enough free memory for the prime "
                             "table. Close other programs or use a smaller --limit.",
                             stopwatch);
    } catch (const std::exception& error) {
        return report_result(false, check_name,
                             std::string("could not run because the prime table could not be built. ") + error.what(),
                             stopwatch);
    }
    std::cerr << check_name << ": built the prime table after " << format_seconds(stopwatch.seconds()) << '.'
              << std::endl;

    // ### Compare Every Integer ###

    std::vector<TableCheckTally> tallies(thread_count);
    const prime_capacitor::PrimeTable& built_table = *table;
    run_in_blocks(check_name, "integers", limit, table_check_block_size, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      TableCheckTally block_tally;
                      for (std::uint64_t n = begin; n < end; ++n) {
                          const bool in_table = built_table.is_prime(n);
                          block_tally.table_primes += in_table ? 1u : 0u;
                          if (test(n) != in_table) {
                              ++block_tally.mismatches;
                              block_tally.first_mismatches.add(n);
                          }
                      }
                      TableCheckTally& tally = tallies[thread_index];
                      tally.table_primes += block_tally.table_primes;
                      tally.mismatches += block_tally.mismatches;
                      tally.first_mismatches.add_all(block_tally.first_mismatches);
                  });

    // ### Report ###

    TableCheckTally total;
    for (const TableCheckTally& tally : tallies) {
        total.table_primes += tally.table_primes;
        total.mismatches += tally.mismatches;
        total.first_mismatches.add_all(tally.first_mismatches);
    }

    bool passed = total.mismatches == 0;
    std::string details = "compared " + count_of(limit, "integer", "integers") + " and found " +
                          count_of(total.mismatches, "mismatch", "mismatches") + ". The table holds " +
                          count_of(total.table_primes, "prime", "primes") + " below the limit";
    bool count_is_known = false;
    for (const KnownPrimeCount& known : known_prime_counts) {
        if (known.limit != limit) {
            continue;
        }
        count_is_known = true;
        if (known.prime_count == total.table_primes) {
            details += ", which matches the published count.";
        } else {
            passed = false;
            details += ", but the published count is " + format_count(known.prime_count) + ".";
        }
    }
    if (!count_is_known) {
        details += ", and this tool has no published count for this limit to compare it with.";
    }
    if (!total.first_mismatches.empty()) {
        details += " The smallest mismatching inputs are " + total.first_mismatches.to_text() +
                   ". Please report them, because a mismatch is a defect in the library.";
    }
    return report_result(passed, check_name, details, stopwatch);
}

// ### Random Check ###

/// Returns value number index of the splitmix64 generator that starts at seed.
/// The generator adds a fixed step to its state for each value, so any value
/// can be computed directly and the result does not depend on the thread count.
std::uint64_t splitmix64_value(std::uint64_t seed, std::uint64_t index) noexcept {
    std::uint64_t z = seed + (index + 1) * 0x9E3779B97F4A7C15u;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}

/// Returns value number index of a pseudo-random sequence: a value with exactly
/// k bits, where k takes each bit length from smallest to largest in turn.
/// smallest must be at least 1 and largest at most 64.
std::uint64_t value_with_cycling_bit_length(std::uint64_t seed, std::uint64_t index, unsigned smallest,
                                            unsigned largest) noexcept {
    const unsigned bit_length_count = largest - smallest + 1;
    const unsigned bit_length = smallest + static_cast<unsigned>(index % bit_length_count);
    const std::uint64_t top_bits = splitmix64_value(seed, index) >> (64 - bit_length);
    return top_bits | (std::uint64_t{1} << (bit_length - 1));
}

/// Returns input number index of the random check: a pseudo-random value with
/// exactly k bits, where k takes each bit length of the check in turn.
std::uint64_t random_check_input(std::uint64_t seed, std::uint64_t index) noexcept {
    return value_with_cycling_bit_length(seed, index, random_smallest_bit_length, random_largest_bit_length);
}

struct RandomCheckTally {
    std::uint64_t primes = 0;
    std::uint64_t mismatches = 0;
    SmallestValues first_mismatches;
};

/// Compares the fixed-base test with the bounded-base test on pseudo-random
/// values of every bit length from 21 to 64.
bool check_random(std::uint64_t count, std::uint64_t seed, unsigned thread_count) {
    const std::string_view check_name = "random";
    const Stopwatch stopwatch;
    std::cout << "Check random: compares the fixed-base test with the bounded-base test on "
              << count_of(count, "pseudo-random value", "pseudo-random values") << " with "
              << random_smallest_bit_length << " to " << random_largest_bit_length << " bits, from seed " << seed
              << ", on " << count_of(thread_count, "thread", "threads") << '.' << std::endl;

    std::vector<RandomCheckTally> tallies(thread_count);
    run_in_blocks(check_name, "values", count, random_check_block_size, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      RandomCheckTally block_tally;
                      for (std::uint64_t index = begin; index < end; ++index) {
                          const std::uint64_t n = random_check_input(seed, index);
                          const bool fixed_base = prime_capacitor::is_prime_fixed_base(n);
                          const bool bounded_base = prime_capacitor::is_prime_bounded_base(n);
                          if (fixed_base != bounded_base) {
                              ++block_tally.mismatches;
                              block_tally.first_mismatches.add(n);
                          } else if (fixed_base) {
                              ++block_tally.primes;
                          }
                      }
                      RandomCheckTally& tally = tallies[thread_index];
                      tally.primes += block_tally.primes;
                      tally.mismatches += block_tally.mismatches;
                      tally.first_mismatches.add_all(block_tally.first_mismatches);
                  });

    RandomCheckTally total;
    for (const RandomCheckTally& tally : tallies) {
        total.primes += tally.primes;
        total.mismatches += tally.mismatches;
        total.first_mismatches.add_all(tally.first_mismatches);
    }

    std::string details = "compared " + count_of(count, "value", "values") + " and found " +
                          count_of(total.mismatches, "mismatch", "mismatches") + ". Both tests called " +
                          count_of(total.primes, "value", "values") + " prime.";
    if (!total.first_mismatches.empty()) {
        details += " The smallest mismatching inputs are " + total.first_mismatches.to_text() +
                   ". Please report them, because a mismatch is a defect in the library.";
    }
    return report_result(total.mismatches == 0, check_name, details, stopwatch);
}

// ### Independent Base-2 Test ###

// The pseudoprime check classifies each number with the plain arithmetic below
// instead of the library's own modular arithmetic, so a defect in the library
// cannot hide itself.

#if defined(__SIZEOF_INT128__)

// The 128-bit integer type is a compiler extension. Marking the declaration
// keeps compilers that are set to warn about extensions quiet.
__extension__ typedef unsigned __int128 WideUnsigned;

/// Returns a * b modulo modulus.
std::uint64_t multiply_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    return static_cast<std::uint64_t>(static_cast<WideUnsigned>(a) * b % modulus);
}

#else

/// Returns a * b modulo modulus by adding a doubled copy of a for each set bit
/// of b. a and b must be below modulus. It is slow but needs no wide integers.
std::uint64_t multiply_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    std::uint64_t result = 0;
    while (b != 0) {
        if ((b & 1u) != 0) {
            result = result >= modulus - a ? result - (modulus - a) : result + a;
        }
        a = a >= modulus - a ? a - (modulus - a) : a + a;
        b >>= 1;
    }
    return result;
}

#endif

/// What the independent base-2 test found for one number.
struct BaseTwoClassification {
    /// 2^(n-1) is 1 modulo n, as for every prime and every base-2 Fermat pseudoprime.
    bool passes_fermat_test = false;
    /// n passes the base-2 strong probable prime test.
    bool passes_strong_test = false;
};

/// Runs the base-2 Fermat test and the base-2 strong probable prime test on n.
BaseTwoClassification classify_base_two(std::uint64_t n) noexcept {
    BaseTwoClassification result;
    if (n < 3 || (n & 1u) == 0) {
        return result;
    }

    // Write n - 1 as odd_part * 2^twos.
    std::uint64_t odd_part = n - 1;
    unsigned twos = 0;
    while ((odd_part & 1u) == 0) {
        odd_part >>= 1;
        ++twos;
    }

    // Compute 2^odd_part modulo n by squaring.
    std::uint64_t power = 1;
    std::uint64_t square = 2;
    for (std::uint64_t exponent = odd_part; exponent != 0; exponent >>= 1) {
        if ((exponent & 1u) != 0) {
            power = multiply_modulo(power, square, n);
        }
        square = multiply_modulo(square, square, n);
    }

    // n passes the strong test when 2^odd_part is 1, or when one of
    // 2^(odd_part * 2^r) for r below twos is n - 1.
    result.passes_strong_test = power == 1 || power == n - 1;
    for (unsigned r = 1; r <= twos; ++r) {
        power = multiply_modulo(power, power, n);
        if (r < twos && power == n - 1) {
            result.passes_strong_test = true;
        }
    }
    // After the last squaring, power is 2^(n-1).
    result.passes_fermat_test = power == 1;
    return result;
}

// ### Pseudoprime Check ###

/// The kinds of problem that stop the reading of the pseudoprime file.
enum class LineProblem { none, empty, not_a_number, too_large, not_ascending };

/// One piece of the pseudoprime file, made of whole lines, and what a worker
/// thread found in it.
struct FileChunk {
    std::vector<char> text;

    std::uint64_t line_count = 0;
    std::uint64_t first_value = 0;
    std::uint64_t last_value = 0;

    std::uint64_t strong_pseudoprimes = 0;
    std::uint64_t accepted_by_fixed_base = 0;
    std::uint64_t accepted_by_standard = 0;
    std::uint64_t fermat_failures = 0;
    SmallestValues first_accepted;
    SmallestValues first_fermat_failures;

    /// The first problem in this chunk and its line number within the chunk,
    /// counted from 1.
    LineProblem problem = LineProblem::none;
    std::uint64_t problem_line = 0;
};

/// Parses and checks every line of one chunk. Stops at the first line that is
/// not a number below 2^64 or that is not above the line before it.
void process_chunk(FileChunk& chunk) noexcept {
    const char* position = chunk.text.data();
    const char* const end = position + chunk.text.size();
    while (position < end) {
        // ### Parse One Line ###

        const char* line_end = position;
        while (line_end < end && *line_end != '\n') {
            ++line_end;
        }
        const char* const next_line = line_end < end ? line_end + 1 : end;
        // Accept the line endings of Windows text files.
        if (line_end > position && line_end[-1] == '\r') {
            --line_end;
        }
        ++chunk.line_count;

        LineProblem problem = LineProblem::none;
        std::uint64_t value = 0;
        if (line_end == position) {
            problem = LineProblem::empty;
        }
        std::size_t digit_count = 0;
        for (const char* cursor = position; cursor < line_end && problem == LineProblem::none; ++cursor) {
            if (*cursor < '0' || *cursor > '9') {
                problem = LineProblem::not_a_number;
                break;
            }
            const std::uint64_t digit = static_cast<std::uint64_t>(*cursor - '0');
            ++digit_count;
            if (digit_count > maximum_digit_count ||
                value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) {
                problem = LineProblem::too_large;
                break;
            }
            value = value * 10 + digit;
        }
        if (problem == LineProblem::none && chunk.line_count > 1 && value <= chunk.last_value) {
            problem = LineProblem::not_ascending;
        }
        if (problem != LineProblem::none) {
            chunk.problem = problem;
            chunk.problem_line = chunk.line_count;
            return;
        }
        if (chunk.line_count == 1) {
            chunk.first_value = value;
        }
        chunk.last_value = value;
        position = next_line;

        // ### Check One Number ###

        const bool fixed_base = prime_capacitor::is_prime_fixed_base(value);
        const bool standard = prime_capacitor::is_prime(value);
        if (fixed_base || standard) {
            chunk.accepted_by_fixed_base += fixed_base ? 1u : 0u;
            chunk.accepted_by_standard += standard ? 1u : 0u;
            chunk.first_accepted.add(value);
        }
        const BaseTwoClassification classification = classify_base_two(value);
        if (!classification.passes_fermat_test) {
            ++chunk.fermat_failures;
            chunk.first_fermat_failures.add(value);
        }
        chunk.strong_pseudoprimes += classification.passes_strong_test ? 1u : 0u;
    }
}

/// Hands chunks from the thread that reads the file to the worker threads.
/// It holds a limited number of waiting chunks, so the reader cannot fill the
/// memory when it is faster than the workers.
class ChunkQueue {
public:
    explicit ChunkQueue(std::size_t capacity) : capacity_(capacity) {}

    /// Adds a chunk, waiting while the queue is full.
    void push(FileChunk* chunk) {
        std::unique_lock<std::mutex> lock(mutex_);
        space_signal_.wait(lock, [this] { return waiting_.size() < capacity_; });
        waiting_.push_back(chunk);
        chunk_signal_.notify_one();
    }

    /// Tells the workers that no more chunks will arrive.
    void close() noexcept {
        const std::lock_guard<std::mutex> lock(mutex_);
        closed_ = true;
        chunk_signal_.notify_all();
    }

    /// Returns the next chunk, or a null pointer when the queue is closed and empty.
    FileChunk* pop() {
        std::unique_lock<std::mutex> lock(mutex_);
        chunk_signal_.wait(lock, [this] { return closed_ || !waiting_.empty(); });
        if (waiting_.empty()) {
            return nullptr;
        }
        FileChunk* const chunk = waiting_.front();
        waiting_.pop_front();
        space_signal_.notify_one();
        return chunk;
    }

private:
    std::mutex mutex_;
    std::condition_variable chunk_signal_;
    std::condition_variable space_signal_;
    std::deque<FileChunk*> waiting_;
    std::size_t capacity_;
    bool closed_ = false;
};

/// The worker threads of the pseudoprime check. Closing the queue and joining
/// the threads in the destructor keeps a failure in the reader from leaving
/// threads running.
class ChunkWorkers {
public:
    ChunkWorkers(ChunkQueue& queue, std::atomic<bool>& problem_found) : queue_(queue), problem_found_(problem_found) {}
    ChunkWorkers(const ChunkWorkers&) = delete;
    ChunkWorkers& operator=(const ChunkWorkers&) = delete;
    ~ChunkWorkers() { finish(); }

    void start(unsigned thread_count) {
        threads_.reserve(thread_count);
        for (unsigned index = 0; index < thread_count; ++index) {
            threads_.emplace_back([this] {
                while (FileChunk* const chunk = queue_.pop()) {
                    process_chunk(*chunk);
                    if (chunk->problem != LineProblem::none) {
                        problem_found_.store(true);
                    }
                    // The text is no longer needed, and freeing it here keeps
                    // the memory use small for a file of any size.
                    std::vector<char>().swap(chunk->text);
                }
            });
        }
    }

    void finish() noexcept {
        queue_.close();
        for (std::thread& thread : threads_) {
            if (thread.joinable()) {
                thread.join();
            }
        }
    }

private:
    ChunkQueue& queue_;
    std::atomic<bool>& problem_found_;
    std::vector<std::thread> threads_;
};

/// Describes a line problem as the end of a sentence that starts with
/// "Line N of the file".
std::string_view describe_line_problem(LineProblem problem) {
    switch (problem) {
    case LineProblem::empty:
        return "is empty";
    case LineProblem::not_a_number:
        return "contains a character that is not a digit";
    case LineProblem::too_large:
        return "holds a number that is 2^64 or more";
    case LineProblem::not_ascending:
        return "is not larger than the line before it";
    case LineProblem::none:
        break;
    }
    return "has no problem";
}

/// Checks the library against the Feitsma and Galway list of base-2 Fermat
/// pseudoprimes below 2^64: the library must call every number composite, and
/// the counts must match the published ones.
///
/// The path comes from the command line and is opened for reading only.
bool check_pseudoprimes(const std::string& path, unsigned thread_count) {
    const std::string_view check_name = "pseudoprimes";
    const Stopwatch stopwatch;
    std::cout << "Check pseudoprimes: reads the list of base-2 pseudoprimes below 2^64 from \"" << path
              << "\" and checks that the fixed-base test and is_prime call every number composite, on "
              << count_of(thread_count, "thread", "threads") << '.' << std::endl;

    // ### Open The File ###

    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file) {
        return report_result(false, check_name,
                             "could not run because the file could not be opened. Check that the path is correct "
                             "and that you are allowed to read the file.",
                             stopwatch);
    }
    std::uint64_t file_size = 0;
    file.seekg(0, std::ios::end);
    if (file && file.tellg() > 0) {
        file_size = static_cast<std::uint64_t>(file.tellg());
    }
    file.clear();
    file.seekg(0, std::ios::beg);

    // ### Read And Check The Numbers ###

    // A deque keeps every chunk at a fixed address while more are added, so
    // the worker threads can keep pointers to the chunks they work on.
    std::deque<FileChunk> chunks;
    std::atomic<bool> problem_found{false};
    bool read_failed = false;
    try {
        ChunkQueue queue(std::size_t{thread_count} * 2);
        ChunkWorkers workers(queue, problem_found);
        workers.start(thread_count);

        std::vector<char> leftover;
        std::uint64_t bytes_read = 0;
        double last_progress = 0.0;
        bool at_end = false;
        while (!at_end && !problem_found.load()) {
            // Start with the unfinished line from the piece before, then cut
            // this piece after its last complete line.
            std::vector<char> text(leftover.size() + file_chunk_size);
            std::copy(leftover.begin(), leftover.end(), text.begin());
            file.read(text.data() + leftover.size(), static_cast<std::streamsize>(file_chunk_size));
            const std::size_t received = static_cast<std::size_t>(file.gcount());
            if (file.bad() || (received == 0 && !file.eof())) {
                read_failed = true;
                break;
            }
            bytes_read += received;
            at_end = received < file_chunk_size;
            text.resize(leftover.size() + received);
            leftover.clear();
            if (!at_end) {
                std::size_t cut = text.size();
                while (cut > 0 && text[cut - 1] != '\n') {
                    --cut;
                }
                // A piece with no line end at all is one over-long line. It is
                // passed on whole so that the worker reports it as malformed.
                if (cut > 0) {
                    leftover.assign(text.begin() + static_cast<std::ptrdiff_t>(cut), text.end());
                    text.resize(cut);
                }
            }
            if (!text.empty()) {
                chunks.emplace_back();
                chunks.back().text = std::move(text);
                queue.push(&chunks.back());
            }

            if (stopwatch.seconds() - last_progress >= static_cast<double>(progress_interval.count())) {
                last_progress = stopwatch.seconds();
                std::cerr << check_name << ": read " << format_count(bytes_read / 1000000) << " MB";
                if (file_size != 0) {
                    std::cerr << " of " << format_count(file_size / 1000000) << " MB";
                }
                std::cerr << " after " << format_seconds(stopwatch.seconds()) << '.' << std::endl;
            }
        }
        workers.finish();
    } catch (const std::bad_alloc&) {
        return report_result(false, check_name,
                             "could not run because the computer does not have enough free memory to read the file. "
                             "Close other programs or use fewer threads with --threads.",
                             stopwatch);
    } catch (const std::system_error&) {
        return report_result(false, check_name,
                             "could not run because the computer could not start the worker threads. "
                             "Use fewer threads with --threads.",
                             stopwatch);
    }
    if (read_failed) {
        return report_result(false, check_name,
                             "could not run because reading the file failed. Check that the path names a text file "
                             "and that the disk is working.",
                             stopwatch);
    }

    // ### Combine The Chunks ###

    std::uint64_t line_count = 0;
    std::uint64_t strong_pseudoprimes = 0;
    std::uint64_t accepted_by_fixed_base = 0;
    std::uint64_t accepted_by_standard = 0;
    std::uint64_t fermat_failures = 0;
    SmallestValues first_accepted;
    SmallestValues first_fermat_failures;
    std::uint64_t previous_value = 0;
    for (const FileChunk& chunk : chunks) {
        LineProblem problem = chunk.problem;
        std::uint64_t problem_line = chunk.problem_line;
        // The first number of a chunk must also be above the last number of
        // the chunk before it. The worker could not see that number.
        const bool has_first_value = chunk.line_count > 1 || chunk.problem == LineProblem::none;
        if (line_count > 0 && has_first_value && chunk.line_count > 0 && chunk.first_value <= previous_value) {
            problem = LineProblem::not_ascending;
            problem_line = 1;
        }
        if (problem != LineProblem::none) {
            return report_result(false, check_name,
                                 "stopped because line " + format_count(line_count + problem_line) + " of the file " +
                                     std::string(describe_line_problem(problem)) +
                                     ". The file must hold one whole number per line in ascending order. "
                                     "Download and uncompress it again.",
                                 stopwatch);
        }
        line_count += chunk.line_count;
        previous_value = chunk.last_value;
        strong_pseudoprimes += chunk.strong_pseudoprimes;
        accepted_by_fixed_base += chunk.accepted_by_fixed_base;
        accepted_by_standard += chunk.accepted_by_standard;
        fermat_failures += chunk.fermat_failures;
        first_accepted.add_all(chunk.first_accepted);
        first_fermat_failures.add_all(chunk.first_fermat_failures);
    }

    // ### Report ###

    bool passed = accepted_by_fixed_base == 0 && accepted_by_standard == 0 && fermat_failures == 0;
    std::string details = "read " + count_of(line_count, "number", "numbers") + ". The fixed-base test called " +
                          format_count(accepted_by_fixed_base) + " of them prime and is_prime called " +
                          format_count(accepted_by_standard) + " of them prime. " +
                          count_of(strong_pseudoprimes, "number is a base-2 strong pseudoprime",
                                   "numbers are base-2 strong pseudoprimes") +
                          ".";
    if (!first_accepted.empty()) {
        details += " The smallest numbers that the library called prime are " + first_accepted.to_text() +
                   ". Either the file is wrong or the library has a defect, so please report them.";
    }
    if (fermat_failures != 0) {
        details += " " +
                   count_of(fermat_failures, "number is not a base-2 Fermat pseudoprime",
                            "numbers are not base-2 Fermat pseudoprimes") +
                   ", starting with " + first_fermat_failures.to_text() +
                   ", so this is not the published list. Download it again.";
    }
    if (line_count != published_pseudoprime_count || strong_pseudoprimes != published_strong_pseudoprime_count) {
        passed = false;
        details += " The published list has " + format_count(published_pseudoprime_count) + " numbers, of which " +
                   format_count(published_strong_pseudoprime_count) +
                   " are strong pseudoprimes, so the file may be incomplete. Download and uncompress it again.";
    } else {
        details += " Both counts match the published list.";
    }
    return report_result(passed, check_name, details, stopwatch);
}

// ### Gap Check ###

/// Checks the largest gap between 64-bit primes and the gaps between the
/// largest 64-bit primes.
bool check_gaps(unsigned thread_count) {
    const std::string_view check_name = "gaps";
    const Stopwatch stopwatch;
    const std::uint64_t gap = prime_capacitor::maximum_prime_gap;
    const std::uint64_t gap_end = largest_gap_start + gap;
    std::cout << "Check gaps: checks the gap of " << format_count(gap) << " after "
              << format_count(largest_gap_start) << " and walks down through the "
              << format_count(gap_walk_prime_count) << " largest primes below 2^64, on "
              << count_of(thread_count, "thread", "threads") << '.' << std::endl;

    std::uint64_t problems = 0;
    std::string first_problem;
    const auto note_problem = [&](const std::string& text) {
        if (problems == 0) {
            first_problem = text;
        }
        ++problems;
    };

    std::vector<std::uint64_t> walk_primes;
    try {
        // ### Largest Gap ###

        for (const Mode mode : {Mode::standard, Mode::strict}) {
            const std::string mode_name = mode == Mode::standard ? "standard" : "strict";
            if (prime_capacitor::next_prime(largest_gap_start, mode) != gap_end) {
                note_problem("next_prime in " + mode_name + " mode did not return " + std::to_string(gap_end) +
                             " for the start of the largest gap.");
            }
            if (prime_capacitor::previous_prime(gap_end, mode) != largest_gap_start) {
                note_problem("previous_prime in " + mode_name + " mode did not return " +
                             std::to_string(largest_gap_start) + " for the end of the largest gap.");
            }
        }
        for (std::uint64_t n = largest_gap_start; n <= gap_end; ++n) {
            const bool expected = n == largest_gap_start || n == gap_end;
            if (prime_capacitor::is_prime_fixed_base(n) != expected) {
                note_problem("The fixed-base test gave the wrong answer for " + std::to_string(n) + ".");
            }
            if (prime_capacitor::is_prime_bounded_base(n) != expected) {
                note_problem("The bounded-base test gave the wrong answer for " + std::to_string(n) + ".");
            }
        }

        // ### Walk Down From 2^64 ###

        walk_primes.reserve(gap_walk_prime_count);
        std::uint64_t upper = std::numeric_limits<std::uint64_t>::max();
        for (std::size_t index = 0; index < gap_walk_prime_count; ++index) {
            const std::optional<std::uint64_t> prime = prime_capacitor::previous_prime(upper);
            if (!prime) {
                note_problem("previous_prime returned no value for " + std::to_string(upper) + ".");
                break;
            }
            if (*prime >= upper || upper - *prime > gap) {
                note_problem("previous_prime returned " + std::to_string(*prime) + " for " + std::to_string(upper) +
                             ", which is not within the largest gap below it.");
                break;
            }
            if (index == 0 && *prime != prime_capacitor::largest_64_bit_prime) {
                note_problem("previous_prime did not return the largest 64-bit prime for " + std::to_string(upper) +
                             ".");
            }
            walk_primes.push_back(*prime);
            upper = *prime;
        }
    } catch (const prime_capacitor::InternalError& error) {
        note_problem(std::string("The library reported a defect in itself: ") + error.what());
    } catch (const std::bad_alloc&) {
        return report_result(false, check_name,
                             "could not run because the computer does not have enough free memory. "
                             "Close other programs and run it again.",
                             stopwatch);
    }

    // ### Check The Walk ###

    // Each returned value must pass the bounded-base test, and the fixed-base
    // test must call every number between two neighbors composite. The two
    // tests do not share their bases, so this does not repeat the search.
    struct WalkTally {
        std::uint64_t not_prime = 0;
        std::uint64_t skipped_primes = 0;
        std::uint64_t largest_gap = 0;
        SmallestValues first_failures;
    };
    std::vector<WalkTally> tallies(thread_count);
    run_in_blocks(check_name, "primes", walk_primes.size(), 256, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      WalkTally& tally = tallies[thread_index];
                      for (std::uint64_t index = begin; index < end; ++index) {
                          const std::uint64_t prime = walk_primes[static_cast<std::size_t>(index)];
                          const std::uint64_t upper = index == 0 ? std::numeric_limits<std::uint64_t>::max()
                                                                 : walk_primes[static_cast<std::size_t>(index - 1)];
                          if (!prime_capacitor::is_prime_bounded_base(prime)) {
                              ++tally.not_prime;
                              tally.first_failures.add(prime);
                          }
                          // The value 2^64 - 1 is not a prime that the walk
                          // returned, so the first range includes it.
                          const std::uint64_t last = index == 0 ? upper : upper - 1;
                          for (std::uint64_t n = prime + 1; n > prime && n <= last; ++n) {
                              if (prime_capacitor::is_prime_fixed_base(n)) {
                                  ++tally.skipped_primes;
                                  tally.first_failures.add(n);
                              }
                          }
                          if (index != 0 && upper - prime > tally.largest_gap) {
                              tally.largest_gap = upper - prime;
                          }
                      }
                  });

    WalkTally total;
    for (const WalkTally& tally : tallies) {
        total.not_prime += tally.not_prime;
        total.skipped_primes += tally.skipped_primes;
        total.largest_gap = std::max(total.largest_gap, tally.largest_gap);
        total.first_failures.add_all(tally.first_failures);
    }
    if (total.not_prime != 0) {
        note_problem("The bounded-base test called " + count_of(total.not_prime, "value", "values") +
                     " from previous_prime composite, starting with " + total.first_failures.to_text() + ".");
    }
    if (total.skipped_primes != 0) {
        note_problem("previous_prime skipped " + count_of(total.skipped_primes, "prime", "primes") +
                     " that the fixed-base test found, starting with " + total.first_failures.to_text() + ".");
    }

    // ### Report ###

    std::string details = "checked the gap of " + format_count(gap) + " with both tests and both modes, and walked " +
                          count_of(walk_primes.size(), "prime", "primes") + " down from 2^64";
    if (!walk_primes.empty()) {
        details += " to " + format_count(walk_primes.back()) + ". The largest gap in the walk is " +
                   format_count(total.largest_gap);
    }
    details += ". Found " + count_of(problems, "problem", "problems") + ".";
    if (problems != 0) {
        details += " The first problem: " + first_problem + " Please report it, because it is a defect in the library.";
    }
    return report_result(problems == 0 && walk_primes.size() == gap_walk_prime_count, check_name, details, stopwatch);
}

// ### Big-Small Check ###

/// Returns input number index of the big-small check. The first inputs are
/// every value below big_small_edge_count and then the same number of values
/// just below 2^64, from the top down. The rest are pseudo-random values with
/// 2 to 64 bits.
std::uint64_t big_small_input(std::uint64_t seed, std::uint64_t index) noexcept {
    if (index < big_small_edge_count) {
        return index;
    }
    if (index < 2 * big_small_edge_count) {
        return std::numeric_limits<std::uint64_t>::max() - (index - big_small_edge_count);
    }
    return value_with_cycling_bit_length(seed, index - 2 * big_small_edge_count, big_small_smallest_bit_length, 64);
}

/// What the big-small check found for one input.
enum class BigSmallResult { mismatch, composite, prime };

/// Compares is_prime, next_prime, and previous_prime for BigInteger with the
/// 64-bit functions for n. For n from largest_64_bit_prime up, the 64-bit
/// next_prime has no answer and the BigInteger one must return
/// prime_above_2_to_64.
BigSmallResult compare_big_with_small(std::uint64_t n, const BigInteger& prime_above_2_to_64) {
    const BigInteger big(n);
    const bool small_is_prime = prime_capacitor::is_prime(n);
    if (prime_capacitor::is_prime(big) != small_is_prime) {
        return BigSmallResult::mismatch;
    }

    const std::optional<std::uint64_t> small_next = prime_capacitor::next_prime(n);
    const BigInteger big_next = prime_capacitor::next_prime(big);
    if (n >= prime_capacitor::largest_64_bit_prime) {
        if (small_next || big_next != prime_above_2_to_64) {
            return BigSmallResult::mismatch;
        }
    } else if (!small_next || big_next != BigInteger(*small_next)) {
        return BigSmallResult::mismatch;
    }

    const std::optional<std::uint64_t> small_previous = prime_capacitor::previous_prime(n);
    const std::optional<BigInteger> big_previous = prime_capacitor::previous_prime(big);
    if (small_previous.has_value() != big_previous.has_value() ||
        (small_previous && *big_previous != BigInteger(*small_previous))) {
        return BigSmallResult::mismatch;
    }
    return small_is_prime ? BigSmallResult::prime : BigSmallResult::composite;
}

/// Checks that is_prime, next_prime, and previous_prime give the same answers
/// for a BigInteger below 2^64 as for the same 64-bit value.
bool check_big_small(std::uint64_t count, std::uint64_t seed, unsigned thread_count) {
    const std::string_view check_name = "big-small";
    const Stopwatch stopwatch;
    std::cout << "Check big-small: compares is_prime, next_prime, and previous_prime for BigInteger with the 64-bit "
                 "functions on every value below "
              << format_count(big_small_edge_count) << ", the " << format_count(big_small_edge_count)
              << " values just below 2^64, and " << count_of(count, "pseudo-random value", "pseudo-random values")
              << " with " << big_small_smallest_bit_length << " to 64 bits from seed " << seed << ", on "
              << count_of(thread_count, "thread", "threads") << '.' << std::endl;

    // 2^64 + 13 is the smallest prime above 2^64.
    const BigInteger prime_above_2_to_64 = BigInteger::power_of_two(64).plus(13);
    const std::uint64_t total = count + 2 * big_small_edge_count;
    std::vector<RandomCheckTally> tallies(thread_count);
    run_in_blocks(check_name, "values", total, random_check_block_size, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      RandomCheckTally block_tally;
                      for (std::uint64_t index = begin; index < end; ++index) {
                          const std::uint64_t n = big_small_input(seed, index);
                          BigSmallResult result = BigSmallResult::mismatch;
                          try {
                              result = compare_big_with_small(n, prime_above_2_to_64);
                          } catch (const std::exception&) {
                              // An exception for a value below 2^64 is a defect, so it counts as a mismatch.
                              result = BigSmallResult::mismatch;
                          }
                          if (result == BigSmallResult::mismatch) {
                              ++block_tally.mismatches;
                              block_tally.first_mismatches.add(n);
                          } else if (result == BigSmallResult::prime) {
                              ++block_tally.primes;
                          }
                      }
                      RandomCheckTally& tally = tallies[thread_index];
                      tally.primes += block_tally.primes;
                      tally.mismatches += block_tally.mismatches;
                      tally.first_mismatches.add_all(block_tally.first_mismatches);
                  });

    RandomCheckTally total_tally;
    for (const RandomCheckTally& tally : tallies) {
        total_tally.primes += tally.primes;
        total_tally.mismatches += tally.mismatches;
        total_tally.first_mismatches.add_all(tally.first_mismatches);
    }

    std::string details = "compared " + count_of(total, "value", "values") + " and found " +
                          count_of(total_tally.mismatches, "mismatch", "mismatches") + ". Both versions called " +
                          count_of(total_tally.primes, "value", "values") + " prime.";
    if (!total_tally.first_mismatches.empty()) {
        details += " A mismatch is a different answer from any of the three functions, or an exception. The smallest "
                   "mismatching inputs are " +
                   total_tally.first_mismatches.to_text() +
                   ". Please report them, because a mismatch is a defect in the library.";
    }
    return report_result(total_tally.mismatches == 0, check_name, details, stopwatch);
}

// ### Independent Arithmetic For Large Numbers ###

// The big-random and mersenne checks compute with the plain schoolbook methods
// below instead of the library's own arithmetic, so a defect in the library
// cannot hide itself. A number is a list of 32-bit digits, lowest digit first,
// with no zero digit at the top, and zero is the empty list. A product of two
// digits plus two more digits fits in 64 bits, so no wider type is needed.

using Digits = std::vector<std::uint32_t>;

constexpr unsigned digit_bits = 32;
constexpr std::uint64_t digit_mask = 0xFFFFFFFFu;

void remove_top_zero_digits(Digits& value) {
    while (!value.empty() && value.back() == 0) {
        value.pop_back();
    }
}

/// The number of zero bits above the highest set bit of value, which must not be 0.
unsigned leading_zero_bits(std::uint32_t value) noexcept {
    unsigned count = 0;
    while ((value & 0x80000000u) == 0) {
        value <<= 1;
        ++count;
    }
    return count;
}

/// Converts the 64-bit words of a BigInteger, lowest word first, to digits.
Digits digits_from_words(const std::vector<std::uint64_t>& words) {
    Digits digits;
    digits.reserve(words.size() * 2);
    for (const std::uint64_t word : words) {
        digits.push_back(static_cast<std::uint32_t>(word & digit_mask));
        digits.push_back(static_cast<std::uint32_t>(word >> digit_bits));
    }
    remove_top_zero_digits(digits);
    return digits;
}

/// Compares two numbers: negative when a is smaller, 0 when they are equal,
/// and positive when a is larger.
int compare_digits(const Digits& a, const Digits& b) noexcept {
    if (a.size() != b.size()) {
        return a.size() < b.size() ? -1 : 1;
    }
    for (std::size_t index = a.size(); index-- > 0;) {
        if (a[index] != b[index]) {
            return a[index] < b[index] ? -1 : 1;
        }
    }
    return 0;
}

std::size_t bit_length_of(const Digits& value) noexcept {
    if (value.empty()) {
        return 0;
    }
    return (value.size() - 1) * digit_bits + (digit_bits - leading_zero_bits(value.back()));
}

bool bit_is_set(const Digits& value, std::size_t bit) noexcept {
    const std::size_t index = bit / digit_bits;
    return index < value.size() && ((value[index] >> (bit % digit_bits)) & 1u) != 0;
}

/// Returns value - amount. value must be at least amount.
Digits subtract_digit(const Digits& value, std::uint32_t amount) {
    Digits result = value;
    std::uint64_t borrow = amount;
    for (std::size_t index = 0; index < result.size() && borrow != 0; ++index) {
        const std::uint64_t current = result[index];
        result[index] = static_cast<std::uint32_t>((current - borrow) & digit_mask);
        borrow = current < borrow ? 1 : 0;
    }
    remove_top_zero_digits(result);
    return result;
}

/// Returns a * b by schoolbook multiplication.
Digits multiply_digits(const Digits& a, const Digits& b) {
    if (a.empty() || b.empty()) {
        return {};
    }
    Digits product(a.size() + b.size(), 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        std::uint64_t carry = 0;
        for (std::size_t j = 0; j < b.size(); ++j) {
            // At most (2^32 - 1)^2 + 2 * (2^32 - 1), which is 2^64 - 1.
            const std::uint64_t sum = std::uint64_t{a[i]} * b[j] + product[i + j] + carry;
            product[i + j] = static_cast<std::uint32_t>(sum & digit_mask);
            carry = sum >> digit_bits;
        }
        product[i + b.size()] = static_cast<std::uint32_t>(carry);
    }
    remove_top_zero_digits(product);
    return product;
}

/// Returns value modulo divisor, which must be from 1 to 2^32 - 1.
std::uint32_t remainder_of_digit(const Digits& value, std::uint32_t divisor) noexcept {
    std::uint64_t remainder = 0;
    for (std::size_t index = value.size(); index-- > 0;) {
        remainder = ((remainder << digit_bits) | value[index]) % divisor;
    }
    return static_cast<std::uint32_t>(remainder);
}

/// Returns dividend modulo divisor by long division, which is Algorithm D in
/// section 4.3.1 of Knuth's The Art of Computer Programming, volume 2. The
/// divisor must not be zero.
Digits remainder_of(const Digits& dividend, const Digits& divisor) {
    if (compare_digits(dividend, divisor) < 0) {
        return dividend;
    }
    if (divisor.size() == 1) {
        const std::uint32_t remainder = remainder_of_digit(dividend, divisor[0]);
        return remainder == 0 ? Digits{} : Digits{remainder};
    }

    // ### Normalize ###

    // Both numbers are shifted left until the top digit of the divisor has its
    // highest bit set. Then a quotient digit estimated from the top digits is
    // at most 2 too large. The dividend gains one digit at the top.
    const std::size_t n = divisor.size();
    const std::size_t m = dividend.size() - n;
    const unsigned shift = leading_zero_bits(divisor.back());
    const auto shifted_digit = [shift](const Digits& value, std::size_t index) {
        const std::uint64_t high = index < value.size() ? std::uint64_t{value[index]} << shift : 0;
        // A 64-bit shift by 32 gives 0, so a shift of 0 needs no special case.
        const std::uint64_t low = index > 0 ? std::uint64_t{value[index - 1]} >> (digit_bits - shift) : 0;
        return static_cast<std::uint32_t>((high | low) & digit_mask);
    };
    Digits v(n);
    for (std::size_t index = 0; index < n; ++index) {
        v[index] = shifted_digit(divisor, index);
    }
    Digits u(m + n + 1);
    for (std::size_t index = 0; index <= m + n; ++index) {
        u[index] = shifted_digit(dividend, index);
    }

    // ### Divide ###

    const std::uint64_t top = v[n - 1];
    const std::uint64_t second = v[n - 2];
    for (std::size_t j = m + 1; j-- > 0;) {
        // Estimate the quotient digit from the top two digits of the current
        // remainder, then lower it while the next digit shows it is too large.
        const std::uint64_t numerator = (std::uint64_t{u[j + n]} << digit_bits) | u[j + n - 1];
        std::uint64_t estimate = numerator / top;
        std::uint64_t estimate_remainder = numerator % top;
        while (estimate > digit_mask || estimate * second > ((estimate_remainder << digit_bits) | u[j + n - 2])) {
            --estimate;
            estimate_remainder += top;
            if (estimate_remainder > digit_mask) {
                break;
            }
        }

        // Subtract estimate * v from the digits u[j] to u[j + n].
        std::uint64_t carry = 0;
        std::uint64_t borrow = 0;
        for (std::size_t index = 0; index < n; ++index) {
            const std::uint64_t product = estimate * v[index] + carry;
            carry = product >> digit_bits;
            const std::uint64_t subtrahend = (product & digit_mask) + borrow;
            const std::uint64_t current = u[index + j];
            u[index + j] = static_cast<std::uint32_t>((current - subtrahend) & digit_mask);
            borrow = current < subtrahend ? 1 : 0;
        }
        const std::uint64_t subtrahend = carry + borrow;
        const std::uint64_t current = u[j + n];
        u[j + n] = static_cast<std::uint32_t>((current - subtrahend) & digit_mask);

        // In rare cases the estimate is still 1 too large and the result went
        // below zero. Adding the divisor back once corrects it.
        if (current < subtrahend) {
            std::uint64_t sum_carry = 0;
            for (std::size_t index = 0; index < n; ++index) {
                const std::uint64_t sum = std::uint64_t{u[index + j]} + v[index] + sum_carry;
                u[index + j] = static_cast<std::uint32_t>(sum & digit_mask);
                sum_carry = sum >> digit_bits;
            }
            u[j + n] = static_cast<std::uint32_t>((u[j + n] + sum_carry) & digit_mask);
        }
    }

    // ### Undo The Shift ###

    // The remainder is in u[0] to u[n - 1], still shifted left.
    Digits remainder(n);
    for (std::size_t index = 0; index < n; ++index) {
        const std::uint64_t low = std::uint64_t{u[index]} >> shift;
        const std::uint64_t high = (std::uint64_t{u[index + 1]} << (digit_bits - shift)) & digit_mask;
        remainder[index] = static_cast<std::uint32_t>(low | high);
    }
    remove_top_zero_digits(remainder);
    return remainder;
}

/// Every prime below limit, found with a plain sieve.
std::vector<std::uint32_t> primes_below(std::uint32_t limit) {
    std::vector<std::uint8_t> is_composite(limit, 0);
    std::vector<std::uint32_t> primes;
    for (std::uint32_t candidate = 2; candidate < limit; ++candidate) {
        if (is_composite[candidate] != 0) {
            continue;
        }
        primes.push_back(candidate);
        for (std::uint64_t multiple = std::uint64_t{candidate} * candidate; multiple < limit; multiple += candidate) {
            is_composite[static_cast<std::size_t>(multiple)] = 1;
        }
    }
    return primes;
}

/// Returns true when one of the primes divides n. n must be larger than every
/// one of them, so that a divisor proves n composite.
bool has_factor_among(const Digits& n, const std::vector<std::uint32_t>& primes) noexcept {
    for (const std::uint32_t prime : primes) {
        if (remainder_of_digit(n, prime) == 0) {
            return true;
        }
    }
    return false;
}

/// Returns true when n passes the Miller-Rabin test for base. A prime passes
/// for every base, so a failure proves that n is composite. n must be odd and
/// larger than base + 1.
bool passes_independent_miller_rabin(const Digits& n, std::uint32_t base) {
    // Write n - 1 as odd_part * 2^twos.
    const Digits n_minus_one = subtract_digit(n, 1);
    std::size_t twos = 0;
    while (!bit_is_set(n_minus_one, twos)) {
        ++twos;
    }

    // value = base^odd_part modulo n. The exponent bits of odd_part are the
    // bits of n - 1 from position twos up, read from the top down.
    const Digits base_digits{base};
    Digits value{1};
    for (std::size_t bit = bit_length_of(n_minus_one); bit-- > twos;) {
        value = remainder_of(multiply_digits(value, value), n);
        if (bit_is_set(n_minus_one, bit)) {
            value = remainder_of(multiply_digits(value, base_digits), n);
        }
    }

    // n passes when base^odd_part is 1 or n - 1, or when squaring it up to
    // twos - 1 times reaches n - 1.
    if (value == Digits{1} || value == n_minus_one) {
        return true;
    }
    for (std::size_t round = 1; round < twos; ++round) {
        value = remainder_of(multiply_digits(value, value), n);
        if (value == n_minus_one) {
            return true;
        }
    }
    return false;
}

// ### Big-Random Check ###

/// Returns the 64-bit words of input number index of the big-random check: a
/// pseudo-random odd value with exactly k bits, where k takes each bit length
/// from 65 to largest_bit_length in turn.
std::vector<std::uint64_t> big_random_input(std::uint64_t seed, std::uint64_t index, std::size_t largest_bit_length) {
    const std::size_t bit_length_count = largest_bit_length - big_random_smallest_bit_length + 1;
    const std::size_t bit_length = big_random_smallest_bit_length + static_cast<std::size_t>(index % bit_length_count);
    const std::size_t word_count = (bit_length + 63) / 64;
    std::vector<std::uint64_t> words(word_count);
    for (std::size_t word = 0; word < word_count; ++word) {
        // Each value reads its own stretch of the generator, so no two values share a word.
        words[word] = splitmix64_value(seed, index * maximum_big_words + word);
    }
    const std::size_t top_word_bits = bit_length - (word_count - 1) * 64;
    if (top_word_bits < 64) {
        words.back() &= (std::uint64_t{1} << top_word_bits) - 1;
    }
    words.back() |= std::uint64_t{1} << (top_word_bits - 1);
    words.front() |= 1u;
    return words;
}

struct BigRandomTally {
    std::uint64_t called_prime = 0;
    std::uint64_t composite_by_factor = 0;
    std::uint64_t composite_by_failed_test = 0;
    std::uint64_t mismatches = 0;
    SmallestValues first_mismatch_indexes;
};

/// Checks one big-random value and adds the outcome to the tally.
void check_big_random_value(const std::vector<std::uint64_t>& words, const std::vector<std::uint32_t>& trial_primes,
                            BigRandomTally& tally) {
    const bool called_prime = prime_capacitor::is_prime(BigInteger::from_words(words));
    const Digits n = digits_from_words(words);
    const bool has_small_factor = has_factor_among(n, trial_primes);
    bool passes_every_base = true;
    for (const std::uint32_t base : independent_bases) {
        if (!passes_independent_miller_rabin(n, base)) {
            passes_every_base = false;
            break;
        }
    }

    if (called_prime) {
        if (has_small_factor || !passes_every_base) {
            ++tally.mismatches;
            return;
        }
        ++tally.called_prime;
    } else if (has_small_factor) {
        ++tally.composite_by_factor;
    } else if (!passes_every_base) {
        ++tally.composite_by_failed_test;
    } else {
        ++tally.mismatches;
    }
}

/// Checks is_prime for BigInteger on pseudo-random odd values of 65 bits or
/// more with the independent arithmetic. A composite answer is confirmed by a
/// factor below 1,024 or by a failed Miller-Rabin test. A prime answer can only
/// be confirmed in part, by passing the Miller-Rabin test for bases 2, 3, and 5.
bool check_big_random(std::uint64_t count, std::uint64_t seed, std::size_t largest_bit_length, unsigned thread_count) {
    const std::string_view check_name = "big-random";
    const Stopwatch stopwatch;
    std::cout << "Check big-random: checks is_prime for BigInteger on "
              << count_of(count, "pseudo-random odd value", "pseudo-random odd values") << " with "
              << big_random_smallest_bit_length << " to " << format_count(largest_bit_length) << " bits from seed "
              << seed << ", on " << count_of(thread_count, "thread", "threads")
              << ", with arithmetic written separately from the library. It confirms each composite answer fully, by "
                 "a factor below "
              << format_count(independent_trial_division_limit)
              << " or a failed Miller-Rabin test, and each prime answer only in part, by the Miller-Rabin test for "
                 "bases 2, 3, and 5."
              << std::endl;

    const std::vector<std::uint32_t> trial_primes = primes_below(independent_trial_division_limit);
    std::vector<BigRandomTally> tallies(thread_count);
    run_in_blocks(check_name, "values", count, big_random_block_size, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      BigRandomTally& tally = tallies[thread_index];
                      for (std::uint64_t index = begin; index < end; ++index) {
                          const std::uint64_t mismatches_before = tally.mismatches;
                          try {
                              check_big_random_value(big_random_input(seed, index, largest_bit_length), trial_primes,
                                                     tally);
                          } catch (const std::exception&) {
                              // The values are far below the size limit, so an exception is a defect.
                              ++tally.mismatches;
                          }
                          if (tally.mismatches != mismatches_before) {
                              tally.first_mismatch_indexes.add(index);
                          }
                      }
                  });

    BigRandomTally total;
    for (const BigRandomTally& tally : tallies) {
        total.called_prime += tally.called_prime;
        total.composite_by_factor += tally.composite_by_factor;
        total.composite_by_failed_test += tally.composite_by_failed_test;
        total.mismatches += tally.mismatches;
        total.first_mismatch_indexes.add_all(tally.first_mismatch_indexes);
    }

    const std::uint64_t called_composite = total.composite_by_factor + total.composite_by_failed_test;
    std::string details = "checked " + count_of(count, "value", "values") + " and found " +
                          count_of(total.mismatches, "mismatch", "mismatches") + ". is_prime called " +
                          format_count(total.called_prime) + " of them prime, and each of those passes the "
                          "Miller-Rabin test for bases 2, 3, and 5. It called " +
                          format_count(called_composite) + " of them composite, and the independent arithmetic "
                          "confirmed " +
                          format_count(total.composite_by_factor) + " of those by a factor and " +
                          format_count(total.composite_by_failed_test) +
                          " by a failed Miller-Rabin test. Passing three bases does not prove a number prime, so the "
                          "prime answers are checked only in part.";
    if (total.mismatches != 0) {
        details += " A mismatch is a value called prime that has a small factor or fails the test, a value called "
                   "composite that has no small factor and passes the test for all three bases, or an exception. The "
                   "first mismatching values are:";
        for (const std::uint64_t index : total.first_mismatch_indexes.values()) {
            details += " " + BigInteger::from_words(big_random_input(seed, index, largest_bit_length)).to_decimal() +
                       " (value " + format_count(index) + ")";
        }
        details += ". Please report them, because a mismatch is a defect in the library or in this tool.";
    }
    return report_result(total.mismatches == 0, check_name, details, stopwatch);
}

// ### Mersenne Check ###

/// 2^exponent - 1 in the digits of the independent arithmetic.
Digits mersenne_digits(std::size_t exponent) {
    Digits digits(exponent / digit_bits, 0xFFFFFFFFu);
    const std::size_t top_bits = exponent % digit_bits;
    if (top_bits != 0) {
        digits.push_back((std::uint32_t{1} << top_bits) - 1u);
    }
    return digits;
}

/// The Lucas-Lehmer test with the independent arithmetic. For an odd prime
/// exponent p, 2^p - 1 is prime exactly when s reaches 0 modulo 2^p - 1, where
/// s starts at 4 and each of p - 2 steps replaces s with s^2 - 2.
bool lucas_lehmer_says_prime(std::size_t exponent) {
    if (exponent == 2) {
        return true; // The test needs an odd exponent. 2^2 - 1 = 3, which is prime.
    }
    const Digits modulus = mersenne_digits(exponent);
    const Digits two{2};
    Digits s{4};
    for (std::size_t step = 0; step + 2 < exponent; ++step) {
        s = remainder_of(multiply_digits(s, s), modulus);
        // s is below the modulus, so s - 2 modulo it is s + modulus - 2 when s is 0 or 1.
        s = compare_digits(s, two) >= 0 ? subtract_digit(s, 2) : subtract_digit(modulus, s.empty() ? 2u : 1u);
    }
    return s.empty();
}

/// Compares is_prime(2^p - 1) with the Lucas-Lehmer test for every prime p
/// from 2 to maximum_exponent, and the Lucas-Lehmer results with the published
/// list of Mersenne prime exponents.
bool check_mersenne(std::size_t maximum_exponent, unsigned thread_count) {
    const std::string_view check_name = "mersenne";
    const Stopwatch stopwatch;
    const std::vector<std::uint32_t> exponents = primes_below(static_cast<std::uint32_t>(maximum_exponent + 1));
    std::cout << "Check mersenne: compares is_prime(2^p - 1) with an independent Lucas-Lehmer test for each of the "
              << count_of(exponents.size(), "prime exponent", "prime exponents") << " p from 2 to "
              << format_count(maximum_exponent) << ", on " << count_of(thread_count, "thread", "threads")
              << ". The largest exponents go first, because they take the longest. The time grows roughly with "
                 "the fourth power of the largest exponent.";
    if (maximum_exponent > default_maximum_exponent) {
        std::cout << " Exponents above " << format_count(default_maximum_exponent)
                  << " can take many minutes, and up to " << format_count(maximum_mersenne_exponent)
                  << " about 400 times as long as up to " << format_count(default_maximum_exponent) << '.';
    }
    std::cout << std::endl;

    // ### Test Every Exponent ###

    // Each thread writes only the entries of the exponents it takes.
    std::vector<std::uint8_t> library_says_prime(exponents.size(), 0);
    std::vector<std::uint8_t> test_says_prime(exponents.size(), 0);
    std::vector<std::uint8_t> failed_to_run(exponents.size(), 0);
    run_in_blocks(check_name, "exponents", exponents.size(), 1, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned) {
                      for (std::uint64_t position = begin; position < end; ++position) {
                          const std::size_t index = exponents.size() - 1 - static_cast<std::size_t>(position);
                          const std::size_t exponent = exponents[index];
                          try {
                              const BigInteger mersenne = BigInteger::power_of_two(exponent).minus(1);
                              library_says_prime[index] = prime_capacitor::is_prime(mersenne) ? 1 : 0;
                              test_says_prime[index] = lucas_lehmer_says_prime(exponent) ? 1 : 0;
                          } catch (const std::exception&) {
                              failed_to_run[index] = 1;
                          }
                      }
                  });

    // ### Compare The Answers ###

    std::vector<std::size_t> mismatches;
    std::vector<std::size_t> list_disagreements;
    std::vector<std::size_t> mersenne_primes;
    for (std::size_t index = 0; index < exponents.size(); ++index) {
        const std::size_t exponent = exponents[index];
        if (failed_to_run[index] != 0 || library_says_prime[index] != test_says_prime[index]) {
            mismatches.push_back(exponent);
            continue;
        }
        const bool published = std::find(known_mersenne_prime_exponents.begin(), known_mersenne_prime_exponents.end(),
                                         exponent) != known_mersenne_prime_exponents.end();
        if ((test_says_prime[index] != 0) != published) {
            list_disagreements.push_back(exponent);
        }
        if (test_says_prime[index] != 0) {
            mersenne_primes.push_back(exponent);
        }
    }
    const auto list_text = [](const std::vector<std::size_t>& values) {
        std::string text;
        for (std::size_t index = 0; index < values.size(); ++index) {
            if (index != 0) {
                text += values.size() == 2 ? " and " : index + 1 == values.size() ? ", and " : ", ";
            }
            text += format_count(values[index]);
        }
        return text;
    };

    // ### Report ###

    std::string details = "checked " + count_of(exponents.size(), "prime exponent", "prime exponents") +
                          " and found " + count_of(mismatches.size(), "mismatch", "mismatches") + ". Both tests found " +
                          count_of(mersenne_primes.size(), "Mersenne prime", "Mersenne primes");
    if (!mersenne_primes.empty()) {
        details += mersenne_primes.size() == 1 ? ", with the exponent " : ", with the exponents ";
        details += list_text(mersenne_primes);
    }
    details += list_disagreements.empty() ? ", which matches the published list." : ".";
    if (!mismatches.empty()) {
        details += " is_prime and the Lucas-Lehmer test disagree, or one of them failed to run, for the exponents " +
                   list_text(mismatches) + ". Please report them, because a mismatch is a defect in the library.";
    }
    if (!list_disagreements.empty()) {
        details += " The Lucas-Lehmer test disagrees with the published list of Mersenne prime exponents for " +
                   list_text(list_disagreements) + ". Please report this, because it is a defect in this tool.";
    }
    return report_result(mismatches.empty() && list_disagreements.empty(), check_name, details, stopwatch);
}

// ### Proth Check ###

/// One number k * 2^m + 1 of the proth check.
struct ProthPair {
    std::uint64_t k;
    std::size_t m;
};

/// Every pair of an odd k below proth_k_limit and an m from 1 to
/// maximum_exponent with k < 2^m. The largest m come first, because they take
/// the longest, so the threads finish at about the same time.
std::vector<ProthPair> proth_pairs(std::size_t maximum_exponent) {
    std::vector<ProthPair> pairs;
    for (std::size_t m = maximum_exponent; m >= 1; --m) {
        for (std::uint64_t k = 1; k < proth_k_limit; k += 2) {
            // Every k here is below 2^m when m is 64 or more, and the shift would be undefined there.
            if (m >= 64 || k < (std::uint64_t{1} << m)) {
                pairs.push_back({k, m});
            }
        }
    }
    return pairs;
}

/// The 64-bit words of k * 2^m + 1, lowest word first.
std::vector<std::uint64_t> proth_words(const ProthPair& pair) {
    std::vector<std::uint64_t> words(pair.m / 64 + 2, 0);
    const unsigned shift = static_cast<unsigned>(pair.m % 64);
    words[pair.m / 64] = pair.k << shift;
    // A shift of 0 leaves no bits for the next word, and shifting by 64 is undefined.
    words[pair.m / 64 + 1] = shift == 0 ? 0 : pair.k >> (64 - shift);
    words[0] |= 1u; // m is at least 1, so bit 0 of k * 2^m is 0 and setting it adds 1.
    while (words.back() == 0) {
        words.pop_back();
    }
    return words;
}

/// The Jacobi symbol (top / bottom) for an odd bottom, by the usual binary
/// method that removes factors of 2 and applies quadratic reciprocity.
/// Returns 1, -1, or 0 when the two numbers share a factor.
int jacobi_symbol(std::uint64_t top, std::uint64_t bottom) noexcept {
    top %= bottom;
    int result = 1;
    while (top != 0) {
        while (top % 2 == 0) {
            top /= 2;
            // (2 / bottom) is -1 exactly when bottom is 3 or 5 modulo 8.
            if (bottom % 8 == 3 || bottom % 8 == 5) {
                result = -result;
            }
        }
        // Quadratic reciprocity: swapping two odd numbers changes the sign
        // exactly when both are 3 modulo 4.
        std::swap(top, bottom);
        if (top % 4 == 3 && bottom % 4 == 3) {
            result = -result;
        }
        top %= bottom;
    }
    return bottom == 1 ? result : 0;
}

/// How the proth check decided one number without the library.
enum class ProthVerdict {
    prime_by_trial_division,
    prime_by_proth_theorem,
    composite_by_factor,
    composite_by_euler_criterion,
    undecided
};

/// Decides n = k * 2^m + 1 with the independent arithmetic. Below 2^20, trial
/// division decides. Above it, a factor below 1,024 proves n composite.
/// Otherwise the first odd prime a with Jacobi symbol (a / n) = -1 decides by
/// Proth's theorem: when k < 2^m, n is prime exactly when
/// a^((n - 1) / 2) = -1 modulo n. A prime n always gives -1 for such an a,
/// by Euler's criterion, so any other value proves n composite.
ProthVerdict independent_proth_verdict(const ProthPair& pair, const Digits& n,
                                       const std::vector<std::uint32_t>& trial_primes) {
    // ### Decide Small Numbers By Trial Division ###

    if (bit_length_of(n) <= proth_trial_division_bits) {
        const std::uint32_t value = n.empty() ? 0 : n[0];
        for (const std::uint32_t prime : trial_primes) {
            if (std::uint64_t{prime} * prime > value) {
                break;
            }
            if (value % prime == 0) {
                return ProthVerdict::composite_by_factor;
            }
        }
        return ProthVerdict::prime_by_trial_division;
    }
    if (has_factor_among(n, trial_primes)) {
        return ProthVerdict::composite_by_factor;
    }

    // ### Find A Base With Jacobi Symbol -1 ###

    const Digits n_minus_one = subtract_digit(n, 1);
    const std::uint32_t n_modulo_four = n[0] % 4;
    for (const std::uint32_t base : trial_primes) {
        if (base == 2) {
            continue;
        }
        // (base / n) = (n / base) times -1 when base and n are both 3 modulo 4.
        int symbol = jacobi_symbol(remainder_of_digit(n, base), base);
        if (base % 4 == 3 && n_modulo_four == 3) {
            symbol = -symbol;
        }
        if (symbol != -1) {
            continue;
        }

        // ### Apply Proth's Theorem ###

        // (n - 1) / 2 = k * 2^(m - 1), so raise base to k, then square m - 1 times.
        const Digits base_digits{base};
        Digits value{1};
        for (unsigned bit = 64; bit-- > 0;) {
            value = remainder_of(multiply_digits(value, value), n);
            if (((pair.k >> bit) & 1u) != 0) {
                value = remainder_of(multiply_digits(value, base_digits), n);
            }
        }
        for (std::size_t step = 1; step < pair.m; ++step) {
            value = remainder_of(multiply_digits(value, value), n);
        }
        return value == n_minus_one ? ProthVerdict::prime_by_proth_theorem
                                    : ProthVerdict::composite_by_euler_criterion;
    }
    return ProthVerdict::undecided;
}

bool verdict_is_prime(ProthVerdict verdict) noexcept {
    return verdict == ProthVerdict::prime_by_trial_division || verdict == ProthVerdict::prime_by_proth_theorem;
}

struct ProthTally {
    std::uint64_t prime_by_trial_division = 0;
    std::uint64_t prime_by_proth_theorem = 0;
    std::uint64_t composite_by_factor = 0;
    std::uint64_t composite_by_euler_criterion = 0;
    std::uint64_t mismatches = 0;
    std::uint64_t list_disagreements = 0;
    SmallestValues first_mismatch_indexes;
    SmallestValues first_list_disagreement_indexes;
};

/// True when the published lists say that k * 2^m + 1 is prime. Only k = 1
/// and k = 3 have a list; other values of k give no value.
std::optional<bool> published_proth_answer(const ProthPair& pair) {
    const auto contains = [&pair](const auto& list) {
        return std::find(list.begin(), list.end(), pair.m) != list.end();
    };
    if (pair.k == 1) {
        return contains(known_fermat_prime_exponents);
    }
    if (pair.k == 3) {
        return contains(known_three_proth_prime_exponents);
    }
    return std::nullopt;
}

/// Checks one pair against the library and the published lists, and adds the
/// outcome to the tally. index is the position of the pair in the check.
void check_proth_pair(const ProthPair& pair, std::uint64_t index, const std::vector<std::uint32_t>& trial_primes,
                      ProthTally& tally) {
    const std::vector<std::uint64_t> words = proth_words(pair);
    const ProthVerdict verdict = independent_proth_verdict(pair, digits_from_words(words), trial_primes);
    const std::optional<bool> published = published_proth_answer(pair);
    if (published && verdict != ProthVerdict::undecided && *published != verdict_is_prime(verdict)) {
        ++tally.list_disagreements;
        tally.first_list_disagreement_indexes.add(index);
    }

    bool called_prime = false;
    try {
        called_prime = prime_capacitor::is_prime(BigInteger::from_words(words));
    } catch (const std::exception&) {
        // The values are far below the size limit, so an exception is a defect.
        ++tally.mismatches;
        tally.first_mismatch_indexes.add(index);
        return;
    }
    if (verdict == ProthVerdict::undecided || called_prime != verdict_is_prime(verdict)) {
        ++tally.mismatches;
        tally.first_mismatch_indexes.add(index);
        return;
    }
    switch (verdict) {
    case ProthVerdict::prime_by_trial_division:
        ++tally.prime_by_trial_division;
        break;
    case ProthVerdict::prime_by_proth_theorem:
        ++tally.prime_by_proth_theorem;
        break;
    case ProthVerdict::composite_by_factor:
        ++tally.composite_by_factor;
        break;
    case ProthVerdict::composite_by_euler_criterion:
        ++tally.composite_by_euler_criterion;
        break;
    case ProthVerdict::undecided:
        break;
    }
}

/// Writes a pair as text, such as "3 * 2^189 + 1".
std::string proth_text(const ProthPair& pair) {
    return std::to_string(pair.k) + " * 2^" + std::to_string(pair.m) + " + 1";
}

/// Compares is_prime(k * 2^m + 1) with an independent Proth test for every odd
/// k below proth_k_limit and every m from 1 to maximum_exponent with k < 2^m,
/// and the independent results for k = 1 and k = 3 with the published lists.
bool check_proth(std::size_t maximum_exponent, unsigned thread_count) {
    const std::string_view check_name = "proth";
    const Stopwatch stopwatch;
    const std::vector<ProthPair> pairs = proth_pairs(maximum_exponent);
    std::cout << "Check proth: compares is_prime(k * 2^m + 1) for every odd k below " << proth_k_limit
              << " and every m from 1 to " << format_count(maximum_exponent) << " with k < 2^m, "
              << count_of(pairs.size(), "number", "numbers") << " in all, on "
              << count_of(thread_count, "thread", "threads")
              << ", with arithmetic written separately from the library. It proves each answer: a prime by trial "
                 "division below 2^20 or by Proth's theorem with a base whose Jacobi symbol is -1, and a composite "
                 "by a factor below "
              << format_count(independent_trial_division_limit) << " or by Euler's criterion for that base."
              << std::endl;

    // ### Test Every Pair ###

    const std::vector<std::uint32_t> trial_primes = primes_below(independent_trial_division_limit);
    std::vector<ProthTally> tallies(thread_count);
    run_in_blocks(check_name, "numbers", pairs.size(), proth_block_size, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      for (std::uint64_t index = begin; index < end; ++index) {
                          check_proth_pair(pairs[static_cast<std::size_t>(index)], index, trial_primes,
                                           tallies[thread_index]);
                      }
                  });

    ProthTally total;
    for (const ProthTally& tally : tallies) {
        total.prime_by_trial_division += tally.prime_by_trial_division;
        total.prime_by_proth_theorem += tally.prime_by_proth_theorem;
        total.composite_by_factor += tally.composite_by_factor;
        total.composite_by_euler_criterion += tally.composite_by_euler_criterion;
        total.mismatches += tally.mismatches;
        total.list_disagreements += tally.list_disagreements;
        total.first_mismatch_indexes.add_all(tally.first_mismatch_indexes);
        total.first_list_disagreement_indexes.add_all(tally.first_list_disagreement_indexes);
    }
    const auto pairs_text = [&pairs](const SmallestValues& indexes) {
        const std::vector<std::uint64_t> values = indexes.values();
        std::string text;
        for (std::size_t position = 0; position < values.size(); ++position) {
            if (position != 0) {
                text += values.size() == 2 ? " and " : position + 1 == values.size() ? ", and " : ", ";
            }
            text += proth_text(pairs[static_cast<std::size_t>(values[position])]);
        }
        return text;
    };

    // ### Report ###

    const std::uint64_t primes = total.prime_by_trial_division + total.prime_by_proth_theorem;
    const std::uint64_t composites = total.composite_by_factor + total.composite_by_euler_criterion;
    std::string details = "checked " + count_of(pairs.size(), "number", "numbers") + " and found " +
                          count_of(total.mismatches, "mismatch", "mismatches") + ". Both found " +
                          count_of(primes, "prime", "primes") + ", " + format_count(total.prime_by_proth_theorem) +
                          " of them proven by Proth's theorem and " + format_count(total.prime_by_trial_division) +
                          " by trial division, and " + count_of(composites, "composite", "composites") + ", " +
                          format_count(total.composite_by_factor) + " of them proven by a factor and " +
                          format_count(total.composite_by_euler_criterion) + " by Euler's criterion.";
    if (total.list_disagreements == 0) {
        details += " The answers for k = 1 and k = 3 match the published lists.";
    }
    if (total.mismatches != 0) {
        details += " A mismatch is a number that is_prime and the independent test answer differently, that the "
                   "independent test could not decide, or that made is_prime throw an exception. ";
        details += total.mismatches == 1 ? "The mismatching number is " : "The first mismatching numbers are ";
        details += pairs_text(total.first_mismatch_indexes);
        details += total.mismatches == 1 ? ". Please report it" : ". Please report them";
        details += ", because a mismatch is a defect in the library or in this tool.";
    }
    if (total.list_disagreements != 0) {
        details += " The independent test disagrees with the published lists for ";
        details += total.list_disagreements == 1
                       ? "the number "
                       : count_of(total.list_disagreements, "number", "numbers") + ", including ";
        details += pairs_text(total.first_list_disagreement_indexes);
        details += ". Please report this, because it is a defect in this tool.";
    }
    return report_result(total.mismatches == 0 && total.list_disagreements == 0, check_name, details, stopwatch);
}

// ### Counts Check ###

/// 10^exponent, for exponent up to 19.
std::uint64_t power_of_ten(unsigned exponent) noexcept {
    std::uint64_t value = 1;
    for (unsigned step = 0; step < exponent; ++step) {
        value *= 10;
    }
    return value;
}

/// Returns the first integer of range number index of the counts check. Range
/// 0 is the last counts_range_length integers below 2^64. Range i starts at a
/// pseudo-random value with 64 - (i mod 64) bits, so the ranges cover every
/// size of number, and the slow ones near 2^64 come first.
std::uint64_t counts_range_start(std::uint64_t seed, std::uint64_t index) noexcept {
    const std::uint64_t last_start = std::numeric_limits<std::uint64_t>::max() - (counts_range_length - 1);
    if (index == 0) {
        return last_start;
    }
    const unsigned bit_length = 64 - static_cast<unsigned>(index % 64);
    const std::uint64_t value =
        (splitmix64_value(seed, index) >> (64 - bit_length)) | (std::uint64_t{1} << (bit_length - 1));
    return std::min(value, last_start);
}

/// One piece of work of the counts check.
struct CountsTask {
    enum class Kind { prime_count, nth_prime, range } kind;
    std::uint64_t argument;  // The power of ten, or the range index.
};

/// The outcome of one piece of work. Each task writes only its own entry.
struct CountsTaskResult {
    bool passed = false;
    std::uint64_t range_primes = 0;
    std::string problem;
};

/// Runs one piece of work and describes any problem in a sentence.
CountsTaskResult run_counts_task(const CountsTask& task, std::uint64_t seed) {
    CountsTaskResult result;
    try {
        if (task.kind == CountsTask::Kind::prime_count) {
            const unsigned exponent = static_cast<unsigned>(task.argument);
            const std::uint64_t expected = published_prime_counts_at_powers_of_ten[exponent];
            const std::uint64_t count = prime_capacitor::count_primes(power_of_ten(exponent));
            result.passed = count == expected;
            if (!result.passed) {
                result.problem = "count_primes(10^" + std::to_string(exponent) + ") returned " + format_count(count) +
                                 ", but the published value is " + format_count(expected) + ".";
            }
        } else if (task.kind == CountsTask::Kind::nth_prime) {
            const unsigned exponent = static_cast<unsigned>(task.argument);
            const std::uint64_t expected = published_nth_primes_at_powers_of_ten[exponent];
            const std::uint64_t prime = prime_capacitor::nth_prime(power_of_ten(exponent));
            result.passed = prime == expected;
            if (!result.passed) {
                result.problem = "nth_prime(10^" + std::to_string(exponent) + ") returned " + format_count(prime) +
                                 ", but the published value is " + format_count(expected) + ".";
            }
        } else {
            const std::uint64_t low = counts_range_start(seed, task.argument);
            const std::uint64_t high = low + (counts_range_length - 1);
            const std::uint64_t count = prime_capacitor::count_primes_between(low, high);
            std::uint64_t expected = 0;
            for (std::uint64_t n = low;; ++n) {
                expected += prime_capacitor::is_prime(n) ? 1u : 0u;
                if (n == high) {
                    break;
                }
            }
            result.range_primes = expected;
            result.passed = count == expected;
            if (!result.passed) {
                result.problem = "count_primes_between(" + std::to_string(low) + ", " + std::to_string(high) +
                                 ") returned " + format_count(count) + ", but is_prime finds " +
                                 format_count(expected) + " primes in that range.";
            }
        }
    } catch (const std::bad_alloc&) {
        result.problem = "The computer ran out of memory. Close other programs or use fewer --threads.";
    } catch (const std::exception& error) {
        result.problem = std::string("The library threw an exception: ") + error.what();
    }
    return result;
}

/// Compares count_primes and nth_prime at powers of ten with published values,
/// and count_primes_between with is_prime on pseudo-random ranges.
bool check_counts(unsigned maximum_power, std::uint64_t range_count, std::uint64_t seed, unsigned thread_count) {
    const std::string_view check_name = "counts";
    const Stopwatch stopwatch;
    const unsigned largest_nth_prime_power = maximum_power - nth_prime_power_offset;
    const unsigned used_threads = std::min(thread_count, counts_maximum_thread_count);
    std::cout << "Check counts: compares count_primes(10^k) for k = 0 to " << maximum_power
              << " and nth_prime(10^k) for k = 0 to " << largest_nth_prime_power
              << " with published values, and count_primes_between with is_prime on "
              << count_of(range_count, "range", "ranges") << " of " << format_count(counts_range_length)
              << " integers from seed " << seed << ", on " << count_of(used_threads, "thread", "threads") << '.'
              << std::endl;

    // ### Plan The Work ###

    // The slowest tasks go first, so that no thread is left with a long one at
    // the end: the two largest prime counts and n-th primes, then the ranges,
    // then the smaller powers of ten.
    std::vector<CountsTask> tasks;
    for (unsigned exponent = maximum_power + 1; exponent-- > 0;) {
        tasks.push_back({CountsTask::Kind::prime_count, exponent});
        if (exponent >= nth_prime_power_offset) {
            tasks.push_back({CountsTask::Kind::nth_prime, exponent - nth_prime_power_offset});
        }
        if (exponent + 1 == maximum_power) {
            for (std::uint64_t index = 0; index < range_count; ++index) {
                tasks.push_back({CountsTask::Kind::range, index});
            }
        }
    }

    // ### Run The Work ###

    std::vector<CountsTaskResult> results(tasks.size());
    run_in_blocks(check_name, "calculations", tasks.size(), 1, used_threads,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned) {
                      for (std::uint64_t index = begin; index < end; ++index) {
                          results[static_cast<std::size_t>(index)] =
                              run_counts_task(tasks[static_cast<std::size_t>(index)], seed);
                      }
                  });

    // ### Report ###

    std::uint64_t failures = 0;
    std::uint64_t range_primes = 0;
    std::string first_problems;
    for (const CountsTaskResult& result : results) {
        range_primes += result.range_primes;
        if (result.passed) {
            continue;
        }
        if (failures < sample_capacity) {
            first_problems += ' ' + result.problem;
        }
        ++failures;
    }
    std::string details = "checked " + count_of(maximum_power + 1, "prime count", "prime counts") + ", " +
                          count_of(largest_nth_prime_power + 1, "n-th prime", "n-th primes") + ", and " +
                          count_of(range_count, "range", "ranges") + " holding " +
                          count_of(range_primes, "prime", "primes") + " in all, and found " +
                          count_of(failures, "problem", "problems") + '.';
    if (failures != 0) {
        details += " The first problems:" + first_problems + " Please report them, because a wrong count is a defect "
                   "in the library.";
    }
    return report_result(failures == 0, check_name, details, stopwatch);
}

// ### Factor Check ###

/// The factor check compares factor_range with a smallest-factor sieve for
/// every integer up to this limit. The sieve takes 4 bytes per integer.
constexpr std::uint32_t factor_sieve_limit = 10000000;
constexpr std::uint64_t factor_sieve_block = 1000000;

/// It also compares factor_range with factor on this many ranges of this
/// many integers. The first range is the last one below 2^64, and the others
/// start at pseudo-random values of every size from 21 to 64 bits.
constexpr std::uint64_t factor_range_count = 40;
constexpr std::uint64_t factor_range_length = 20000;

/// True when the primes ascend, each passes the bounded-base test, which the
/// factoring code does not use, and their powers multiply to exactly n.
bool factorization_is_confirmed(std::uint64_t n, const std::vector<prime_capacitor::PrimeFactor>& factors) {
    std::uint64_t product = 1;
    std::uint64_t previous = 1;
    for (const prime_capacitor::PrimeFactor& found : factors) {
        if (found.prime <= previous || found.exponent == 0 || !prime_capacitor::is_prime_bounded_base(found.prime)) {
            return false;
        }
        previous = found.prime;
        for (unsigned step = 0; step < found.exponent; ++step) {
            if (product > std::numeric_limits<std::uint64_t>::max() / found.prime) {
                return false;
            }
            product *= found.prime;
        }
    }
    return product == n;
}

struct FactorCheckTally {
    std::uint64_t checked = 0;
    std::uint64_t mismatches = 0;
    SmallestValues first_mismatches;
};

/// Compares factor_range with a sieve for every integer up to
/// factor_sieve_limit, and with factor on pseudo-random ranges, confirming
/// every factorization by multiplication and the bounded-base test.
bool check_factor(std::uint64_t seed, unsigned thread_count) {
    const std::string_view check_name = "factor";
    const Stopwatch stopwatch;
    std::cout << "Check factor: compares factor_range with a smallest-factor sieve for every integer up to "
              << format_count(factor_sieve_limit) << ", and with factor on "
              << count_of(factor_range_count, "range", "ranges") << " of " << format_count(factor_range_length)
              << " integers from seed " << seed << ", on " << count_of(thread_count, "thread", "threads") << '.'
              << std::endl;

    // ### Build The Reference Sieve ###
    std::vector<std::uint32_t> smallest(std::size_t{factor_sieve_limit} + 1, 0);
    for (std::uint32_t n = 2; n <= factor_sieve_limit; ++n) {
        if (smallest[n] != 0) {
            continue;
        }
        for (std::uint64_t multiple = n; multiple <= factor_sieve_limit; multiple += n) {
            if (smallest[static_cast<std::size_t>(multiple)] == 0) {
                smallest[static_cast<std::size_t>(multiple)] = n;
            }
        }
    }

    std::vector<FactorCheckTally> tallies(thread_count);
    const auto record = [](FactorCheckTally& tally, std::uint64_t n, bool matches) {
        ++tally.checked;
        if (!matches) {
            ++tally.mismatches;
            tally.first_mismatches.add(n);
        }
    };

    // ### Every Integer Up To The Limit ###
    run_in_blocks(check_name, "integers", factor_sieve_limit, factor_sieve_block, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      FactorCheckTally block_tally;
                      try {
                          prime_capacitor::factor_range(
                              begin + 1, end, [&](std::uint64_t n, const std::vector<prime_capacitor::PrimeFactor>& f) {
                                  std::vector<prime_capacitor::PrimeFactor> expected;
                                  std::uint32_t rest = static_cast<std::uint32_t>(n);
                                  while (rest > 1) {
                                      const std::uint32_t prime = smallest[rest];
                                      unsigned exponent = 0;
                                      while (rest % prime == 0) {
                                          rest /= prime;
                                          ++exponent;
                                      }
                                      expected.push_back(prime_capacitor::PrimeFactor{prime, exponent});
                                  }
                                  record(block_tally, n, f == expected);
                                  return true;
                              });
                      } catch (const std::exception&) {
                          record(block_tally, begin + 1, false);
                      }
                      FactorCheckTally& tally = tallies[thread_index];
                      tally.checked += block_tally.checked;
                      tally.mismatches += block_tally.mismatches;
                      tally.first_mismatches.add_all(block_tally.first_mismatches);
                  });

    // ### Pseudo-Random Ranges ###
    const std::uint64_t last_start = std::numeric_limits<std::uint64_t>::max() - (factor_range_length - 1);
    run_in_blocks(check_name, "ranges", factor_range_count, 1, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      FactorCheckTally block_tally;
                      for (std::uint64_t index = begin; index < end; ++index) {
                          const std::uint64_t low =
                              index == 0 ? last_start
                                         : std::min(value_with_cycling_bit_length(seed, index, 21, 64), last_start);
                          try {
                              prime_capacitor::factor_range(
                                  low, low + (factor_range_length - 1),
                                  [&](std::uint64_t n, const std::vector<prime_capacitor::PrimeFactor>& f) {
                                      record(block_tally, n,
                                             f == prime_capacitor::factor(n) && factorization_is_confirmed(n, f));
                                      return true;
                                  });
                          } catch (const std::exception&) {
                              record(block_tally, low, false);
                          }
                      }
                      FactorCheckTally& tally = tallies[thread_index];
                      tally.checked += block_tally.checked;
                      tally.mismatches += block_tally.mismatches;
                      tally.first_mismatches.add_all(block_tally.first_mismatches);
                  });

    FactorCheckTally total;
    for (const FactorCheckTally& tally : tallies) {
        total.checked += tally.checked;
        total.mismatches += tally.mismatches;
        total.first_mismatches.add_all(tally.first_mismatches);
    }
    std::string details = "checked the factors of " + count_of(total.checked, "integer", "integers") + " and found " +
                          count_of(total.mismatches, "mismatch", "mismatches") + ".";
    if (!total.first_mismatches.empty()) {
        details += " The smallest mismatching inputs are " + total.first_mismatches.to_text() +
                   ". Please report them, because a mismatch is a defect in the library.";
    }
    return report_result(total.mismatches == 0, check_name, details, stopwatch);
}

// ### Large-Number Arithmetic And Factoring ###

/// The number of pairs of values for the arithmetic part of the big-factor
/// check, and the largest bit length of each value.
constexpr std::uint64_t big_arithmetic_pair_count = 20000;
constexpr std::size_t big_arithmetic_largest_bits = 4096;

/// The number of numbers for the factoring part of the big-factor check.
constexpr std::uint64_t big_factor_count = 200;

/// The seed offsets keep the two parts of big-factor from reading the same
/// pseudo-random values as each other or as the other checks.
constexpr std::uint64_t big_arithmetic_seed_offset = 0x6269672d61726974u;
constexpr std::uint64_t big_factor_seed_offset = 0x6269672d66616374u;

Digits add_digits(const Digits& a, const Digits& b) {
    Digits sum(std::max(a.size(), b.size()) + 1, 0);
    std::uint64_t carry = 0;
    for (std::size_t index = 0; index + 1 < sum.size(); ++index) {
        const std::uint64_t total = (index < a.size() ? std::uint64_t{a[index]} : 0) +
                                    (index < b.size() ? std::uint64_t{b[index]} : 0) + carry;
        sum[index] = static_cast<std::uint32_t>(total & digit_mask);
        carry = total >> digit_bits;
    }
    sum.back() = static_cast<std::uint32_t>(carry);
    remove_top_zero_digits(sum);
    return sum;
}

std::vector<std::uint64_t> words_from_digits(const Digits& digits) {
    std::vector<std::uint64_t> words((digits.size() + 1) / 2, 0);
    for (std::size_t index = 0; index < digits.size(); ++index) {
        words[index / 2] |= std::uint64_t{digits[index]} << (32 * (index % 2));
    }
    return words;
}

/// A pseudo-random value with 1 to largest_bits bits, read from its own
/// stretch of the generator.
std::vector<std::uint64_t> random_words(std::uint64_t seed, std::uint64_t index, std::size_t largest_bits) {
    const std::size_t bits = 1 + static_cast<std::size_t>(splitmix64_value(seed, index * 1024) % largest_bits);
    const std::size_t word_count = (bits + 63) / 64;
    std::vector<std::uint64_t> words(word_count);
    for (std::size_t word = 0; word < word_count; ++word) {
        words[word] = splitmix64_value(seed, index * 1024 + 1 + word);
    }
    const std::size_t top_bits = bits - (word_count - 1) * 64;
    if (top_bits < 64) {
        words.back() &= (std::uint64_t{1} << top_bits) - 1;
    }
    words.back() |= std::uint64_t{1} << (top_bits - 1);
    return words;
}

/// True when the library's product, quotient, and remainder of a and b
/// match the independent arithmetic: a * b equals the schoolbook product, and
/// a = q * b + r with r below b and equal to the schoolbook remainder.
bool arithmetic_matches(const std::vector<std::uint64_t>& a_words, const std::vector<std::uint64_t>& b_words) {
    const BigInteger a = BigInteger::from_words(a_words);
    const BigInteger b = BigInteger::from_words(b_words);
    const Digits a_digits = digits_from_words(a_words);
    const Digits b_digits = digits_from_words(b_words);
    if (digits_from_words((a * b).words()) != multiply_digits(a_digits, b_digits)) {
        return false;
    }
    const BigInteger::DivisionResult division = a.divide(b);
    const Digits quotient = digits_from_words(division.quotient.words());
    const Digits remainder = digits_from_words(division.remainder.words());
    return compare_digits(remainder, b_digits) < 0 && remainder == remainder_of(a_digits, b_digits) &&
           add_digits(multiply_digits(quotient, b_digits), remainder) == a_digits;
}

/// One factoring input of big-factor with the answer it was built from: one
/// to three primes of 20 to 60 bits, each squared at random, and on most
/// inputs a prime of 80 to 200 bits. Every prime comes from the library's
/// next_prime and is confirmed with independent Miller-Rabin tests by the
/// check.
struct BuiltFactorization {
    std::vector<std::pair<BigInteger, unsigned>> parts;
};

BuiltFactorization build_factoring_input(std::uint64_t seed, std::uint64_t index) {
    std::uint64_t draw = index * 64;
    const auto next = [&] { return splitmix64_value(seed, draw++); };
    BuiltFactorization built;
    const std::uint64_t small_count = 1 + next() % 3;
    for (std::uint64_t count = 0; count < small_count; ++count) {
        const unsigned bits = 20 + static_cast<unsigned>(next() % 41);
        const std::uint64_t start = (next() >> (64 - bits)) | (std::uint64_t{1} << (bits - 1));
        const std::uint64_t prime = *prime_capacitor::next_prime(start);
        built.parts.emplace_back(BigInteger(prime), 1 + static_cast<unsigned>(next() % 2));
    }
    if (next() % 4 != 0) {
        const std::size_t bits = 80 + static_cast<std::size_t>(next() % 121);
        std::vector<std::uint64_t> words((bits + 63) / 64);
        for (std::uint64_t& word : words) {
            word = next();
        }
        const std::size_t top_bits = bits - (words.size() - 1) * 64;
        if (top_bits < 64) {
            words.back() &= (std::uint64_t{1} << top_bits) - 1;
        }
        words.back() |= std::uint64_t{1} << (top_bits - 1);
        built.parts.emplace_back(prime_capacitor::next_prime(BigInteger::from_words(words)), 1);
    }
    std::sort(built.parts.begin(), built.parts.end());
    // Two equal primes become one part with the exponents added.
    std::vector<std::pair<BigInteger, unsigned>> merged;
    for (const auto& part : built.parts) {
        if (!merged.empty() && merged.back().first == part.first) {
            merged.back().second += part.second;
        } else {
            merged.push_back(part);
        }
    }
    built.parts = merged;
    return built;
}

/// True when the answer of factor is correct for the parts that n was built
/// from, and every built prime passes the independent Miller-Rabin test for
/// bases 2, 3, and 5. A correct answer lists each built prime p with its
/// exponent k either alone, as p^k with the status prime, or inside a part
/// with the status composite that the search did not split. Such a part,
/// raised to its exponent e, holds p^k for each built prime it contains, so
/// e divides k and p appears k / e times in the part. complete is set to true
/// when every part is prime.
bool factoring_matches(const BuiltFactorization& built, bool& complete) {
    Digits product{1};
    for (const auto& [prime, exponent] : built.parts) {
        const Digits prime_digits = digits_from_words(prime.words());
        for (const std::uint32_t base : independent_bases) {
            if (!passes_independent_miller_rabin(prime_digits, base)) {
                return false;
            }
        }
        for (unsigned step = 0; step < exponent; ++step) {
            product = multiply_digits(product, prime_digits);
        }
    }
    const std::vector<std::uint64_t> words = words_from_digits(product);
    const std::vector<prime_capacitor::FactorPart> found = prime_capacitor::factor(BigInteger::from_words(words));

    std::vector<bool> used(built.parts.size(), false);
    complete = true;
    for (const prime_capacitor::FactorPart& part : found) {
        if (part.status != prime_capacitor::PartStatus::prime &&
            part.status != prime_capacitor::PartStatus::composite) {
            return false;
        }
        complete = complete && part.status == prime_capacitor::PartStatus::prime;
        Digits rest = digits_from_words(part.value.words());
        unsigned primes_inside = 0;
        unsigned prime_factors_inside = 0;
        for (std::size_t index = 0; index < built.parts.size(); ++index) {
            const Digits prime_digits = digits_from_words(built.parts[index].first.words());
            if (used[index] || !remainder_of(rest, prime_digits).empty()) {
                continue;
            }
            if (built.parts[index].second % part.exponent != 0) {
                return false;
            }
            used[index] = true;
            ++primes_inside;
            for (unsigned copy = 0; copy < built.parts[index].second / part.exponent; ++copy) {
                // The library divides, and the schoolbook product confirms
                // the quotient.
                const BigInteger library_quotient =
                    BigInteger::from_words(words_from_digits(rest)) / built.parts[index].first;
                const Digits quotient = digits_from_words(library_quotient.words());
                if (multiply_digits(quotient, prime_digits) != rest) {
                    return false;
                }
                rest = quotient;
                ++prime_factors_inside;
            }
        }
        if (rest != Digits{1} || primes_inside == 0) {
            return false;
        }
        if ((part.status == prime_capacitor::PartStatus::prime) != (prime_factors_inside == 1)) {
            return false;
        }
    }
    return std::find(used.begin(), used.end(), false) == used.end();
}

/// Compares BigInteger products, quotients, and remainders with independent
/// arithmetic. Checks that the reported prime and unsplit composite parts
/// account for the expected prime factors and their exponents.
bool check_big_factor(std::uint64_t seed, unsigned thread_count) {
    const std::string_view check_name = "big-factor";
    const Stopwatch stopwatch;
    std::cout << "Check big-factor: compares BigInteger products and divisions with independent arithmetic on "
              << format_count(big_arithmetic_pair_count) << " pairs of up to " << big_arithmetic_largest_bits
              << " bits, and factors " << format_count(big_factor_count)
              << " numbers built from known primes, from seed " << seed << ", on "
              << count_of(thread_count, "thread", "threads") << '.' << std::endl;

    std::vector<FactorCheckTally> tallies(thread_count);
    std::atomic<std::uint64_t> incomplete{0};
    const auto merge = [&tallies](unsigned thread_index, const FactorCheckTally& block_tally) {
        FactorCheckTally& tally = tallies[thread_index];
        tally.checked += block_tally.checked;
        tally.mismatches += block_tally.mismatches;
        tally.first_mismatches.add_all(block_tally.first_mismatches);
    };
    const auto record = [](FactorCheckTally& tally, std::uint64_t index, bool matches) {
        ++tally.checked;
        if (!matches) {
            ++tally.mismatches;
            tally.first_mismatches.add(index);
        }
    };

    // ### Arithmetic ###
    const std::uint64_t arithmetic_seed = seed ^ big_arithmetic_seed_offset;
    run_in_blocks(check_name, "pairs", big_arithmetic_pair_count, 100, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      FactorCheckTally block_tally;
                      for (std::uint64_t index = begin; index < end; ++index) {
                          bool matches = false;
                          try {
                              matches = arithmetic_matches(
                                  random_words(arithmetic_seed, 2 * index, big_arithmetic_largest_bits),
                                  random_words(arithmetic_seed, 2 * index + 1, big_arithmetic_largest_bits / 2));
                          } catch (const std::exception&) {
                              matches = false;
                          }
                          record(block_tally, index, matches);
                      }
                      merge(thread_index, block_tally);
                  });

    // ### Factoring ###
    // A factoring index is reported after the arithmetic indexes, so the two
    // kinds of mismatch can be told apart.
    const std::uint64_t factoring_seed = seed ^ big_factor_seed_offset;
    run_in_blocks(check_name, "numbers", big_factor_count, 1, thread_count,
                  [&](std::uint64_t begin, std::uint64_t end, unsigned thread_index) {
                      FactorCheckTally block_tally;
                      for (std::uint64_t index = begin; index < end; ++index) {
                          bool matches = false;
                          bool complete = false;
                          try {
                              matches = factoring_matches(build_factoring_input(factoring_seed, index), complete);
                          } catch (const std::exception&) {
                              matches = false;
                          }
                          if (matches && !complete) {
                              ++incomplete;
                          }
                          record(block_tally, big_arithmetic_pair_count + index, matches);
                      }
                      merge(thread_index, block_tally);
                  });

    FactorCheckTally total;
    for (const FactorCheckTally& tally : tallies) {
        total.checked += tally.checked;
        total.mismatches += tally.mismatches;
        total.first_mismatches.add_all(tally.first_mismatches);
    }
    std::string details = "checked " + count_of(total.checked, "case", "cases") + " and found " +
                          count_of(total.mismatches, "mismatch", "mismatches") + ". The search left " +
                          count_of(incomplete.load(), "factoring input", "factoring inputs") +
                          " with a correct part labeled composite, which is allowed, because the search finds "
                          "factors with high odds rather than certainty.";
    if (!total.first_mismatches.empty()) {
        details += " The smallest mismatching case numbers are " + total.first_mismatches.to_text() +
                   ". Numbers below " + format_count(big_arithmetic_pair_count) +
                   " are arithmetic pairs and the rest are factoring inputs. Please report them, because a mismatch "
                   "is a defect in the library.";
    }
    return report_result(total.mismatches == 0, check_name, details, stopwatch);
}

// ### Command Line ###

/// What the command line asked for.
struct Options {
    bool run_exhaustive = false;
    bool run_bounded = false;
    bool run_random = false;
    bool run_pseudoprimes = false;
    bool run_gaps = false;
    bool run_big_small = false;
    bool run_big_random = false;
    bool run_mersenne = false;
    bool run_proth = false;
    bool run_counts = false;
    bool run_factor = false;
    bool run_big_factor = false;
    bool show_help = false;

    std::optional<std::uint64_t> limit;
    std::optional<std::uint64_t> count;
    std::optional<std::uint64_t> seed;
    std::optional<std::uint64_t> threads;
    std::optional<std::uint64_t> bits;
    std::optional<std::uint64_t> maximum_exponent;
    std::optional<std::uint64_t> maximum_proth_exponent;
    std::optional<std::uint64_t> maximum_power;
    std::optional<std::uint64_t> ranges;
    std::optional<std::string> file;

    bool any_check_named() const {
        return run_exhaustive || run_bounded || run_random || run_pseudoprimes || run_gaps || run_big_small ||
               run_big_random || run_mersenne || run_proth || run_counts || run_factor || run_big_factor;
    }

    /// True when a check that uses --count and --seed is named.
    bool any_counted_check_named() const { return run_random || run_big_small || run_big_random; }
};

void print_help() {
    std::cout
        << "prime-capacitor-verify runs the long checks of the Prime Capacitor library.\n"
           "\n"
           "Usage:\n"
           "  prime-capacitor-verify [check ...] [options]\n"
           "\n"
           "With no check named, the tool runs gaps, random, bounded, exhaustive,\n"
           "big-small, big-random, mersenne, proth, counts, factor, and big-factor,\n"
           "and also pseudoprimes when you give --file. The full run takes a few\n"
           "minutes, depending on the computer.\n"
           "\n"
           "Checks:\n"
           "  exhaustive    Compares the fixed-base test with a prime table from a sieve\n"
           "                for every integer below the limit. The default limit is\n"
           "                4,759,123,141, which needs about 160 MB of memory.\n"
           "  bounded       Compares the bounded-base test with the prime table for every\n"
           "                integer below the limit. The default limit is 100,000,000.\n"
           "  random        Compares the fixed-base test with the bounded-base test on\n"
           "                pseudo-random values with 21 to 64 bits.\n"
           "  pseudoprimes  Checks that the library calls every base-2 pseudoprime below\n"
           "                2^64 composite. Needs --file.\n"
           "  gaps          Checks the largest gap between 64-bit primes, which is 1,550,\n"
           "                and the gaps between the 100,000 largest 64-bit primes.\n"
           "  big-small     Compares is_prime, next_prime, and previous_prime for\n"
           "                BigInteger with the 64-bit functions on pseudo-random values\n"
           "                below 2^64 and on the values at both ends of that range.\n"
           "  big-random    Checks is_prime for BigInteger on pseudo-random odd values of\n"
           "                65 bits or more, with arithmetic written separately from the\n"
           "                library. It confirms each composite answer fully and each\n"
           "                prime answer only in part.\n"
           "  mersenne      Compares is_prime(2^p - 1) with a Lucas-Lehmer test for every\n"
           "                prime exponent p up to the maximum, and that test with the\n"
           "                published list of Mersenne primes. Up to 4,423 it takes under\n"
           "                10 seconds on four threads. The time grows roughly with the\n"
           "                fourth power of the maximum.\n"
           "  proth         Compares is_prime(k * 2^m + 1) with a Proth test for every odd\n"
           "                k below 256 and every m up to the maximum with k < 2^m, and\n"
           "                that test with the published lists for k = 1 and k = 3. The\n"
           "                Proth test uses arithmetic written separately from the library,\n"
           "                and every answer is proven. It takes about a second on four\n"
           "                threads.\n"
           "  counts        Compares count_primes(10^k) for k up to 14 and nth_prime(10^k)\n"
           "                for k up to 12 with published values, and count_primes_between\n"
           "                with is_prime on 100 ranges of 100,000 integers. The first range\n"
           "                is the last 100,000 integers below 2^64, and the others start at\n"
           "                pseudo-random values of every size. It takes about half a minute\n"
           "                on four threads, uses at most four threads, and needs up to about\n"
           "                1.6 GB of memory.\n"
           "  factor        Compares factor_range with a smallest-factor sieve for every\n"
           "                integer up to 10,000,000, and with factor on 40 ranges of\n"
           "                20,000 integers: the last below 2^64 and 39 that start at\n"
           "                pseudo-random values. Each factorization is confirmed by\n"
           "                multiplying it out and by the bounded-base test, which the\n"
           "                factoring code does not use. It takes a few seconds on four\n"
           "                threads.\n"
           "  big-factor    Compares BigInteger products, quotients, and remainders with\n"
           "                arithmetic written separately from the library on 20,000 pairs\n"
           "                of up to 4,096 bits. It checks that the prime and unsplit\n"
           "                composite parts returned by factor account for the known prime\n"
           "                factors and their exponents in 200 numbers. It takes under\n"
           "                10 seconds on four threads.\n"
           "\n"
           "Options:\n"
           "  --limit N     The limit for exhaustive and bounded, from 1 to 68,719,476,736.\n"
           "  --count C     The number of values for random (default 20,000,000), big-small\n"
           "                (default 2,000,000), and big-random (default 2,000).\n"
           "  --seed S      The seed for random, big-small, big-random, counts, factor,\n"
           "                and big-factor. The default is 1.\n"
           "  --bits B      The largest bit length for big-random, from 65 to 4,096. The\n"
           "                values take every bit length from 65 to B in turn. The\n"
           "                default is 256.\n"
           "  --maximum-exponent P\n"
           "                The largest exponent for mersenne, from 2 to 19,937. The\n"
           "                default is 4,423.\n"
           "  --maximum-proth-exponent M\n"
           "                The largest m for proth, from 1 to 4,096. The default is 600.\n"
           "  --maximum-power K\n"
           "                The largest power of ten for counts, from 2 to 14. The check\n"
           "                covers count_primes(10^k) for k up to K and nth_prime(10^k)\n"
           "                for k up to K - 2. The default is 14.\n"
           "  --ranges R    The number of ranges for counts, from 1 to 100,000. The\n"
           "                default is 100.\n"
           "  --file PATH   The uncompressed file psps-below-2-to-64.txt from\n"
           "                https://www.cecm.sfu.ca/Pseudoprimes/ (2.35 GB). The tool only\n"
           "                reads it.\n"
           "  --threads T   The number of threads. The default is one for each processor\n"
           "                core.\n"
           "  --help        Shows this text.\n"
           "\n"
           "Each check prints one line that starts with PASS or FAIL. Progress messages go\n"
           "to standard error. The exit code is 0 when every check passed, 1 when a check\n"
           "failed or could not run, and 2 when the command line is not valid.\n"
           "\n"
           "Example:\n"
           "  prime-capacitor-verify exhaustive --limit 4294967296 --threads 4\n";
}

/// Prints a command-line error and returns the exit code for it.
int report_usage_error(const std::string& message) {
    std::cerr << "Error: " << message << " Run prime-capacitor-verify --help to see the checks and options."
              << std::endl;
    return exit_usage_error;
}

/// Reads a whole number in decimal digits. Returns no value for any other
/// text and for a number that does not fit in 64 bits.
std::optional<std::uint64_t> parse_number(std::string_view text) {
    if (text.empty() || text.size() > maximum_digit_count) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (const char character : text) {
        if (character < '0' || character > '9') {
            return std::nullopt;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(character - '0');
        if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) {
            return std::nullopt;
        }
        value = value * 10 + digit;
    }
    return value;
}

/// Reads the command line into options. Returns an exit code when the command
/// line is not valid, and no value when it is.
std::optional<int> parse_command_line(int argument_count, char** arguments, Options& options) {
    // ### Read The Arguments ###

    for (int index = 1; index < argument_count; ++index) {
        const std::string_view argument = arguments[index];
        if (argument == "--help" || argument == "-h") {
            options.show_help = true;
            continue;
        }
        if (argument == "exhaustive") {
            options.run_exhaustive = true;
            continue;
        }
        if (argument == "bounded") {
            options.run_bounded = true;
            continue;
        }
        if (argument == "random") {
            options.run_random = true;
            continue;
        }
        if (argument == "pseudoprimes") {
            options.run_pseudoprimes = true;
            continue;
        }
        if (argument == "gaps") {
            options.run_gaps = true;
            continue;
        }
        if (argument == "big-small") {
            options.run_big_small = true;
            continue;
        }
        if (argument == "big-random") {
            options.run_big_random = true;
            continue;
        }
        if (argument == "mersenne") {
            options.run_mersenne = true;
            continue;
        }
        if (argument == "proth") {
            options.run_proth = true;
            continue;
        }
        if (argument == "counts") {
            options.run_counts = true;
            continue;
        }
        if (argument == "factor") {
            options.run_factor = true;
            continue;
        }
        if (argument == "big-factor") {
            options.run_big_factor = true;
            continue;
        }
        if (argument.substr(0, 2) != "--") {
            return report_usage_error("\"" + std::string(argument) + "\" is not a check that this tool knows.");
        }

        // An option takes its value from the next argument, or from the text
        // after an equals sign.
        std::string_view name = argument;
        std::optional<std::string_view> value;
        const std::size_t equals = argument.find('=');
        if (equals != std::string_view::npos) {
            name = argument.substr(0, equals);
            value = argument.substr(equals + 1);
        }
        if (name != "--limit" && name != "--count" && name != "--seed" && name != "--threads" && name != "--file" &&
            name != "--bits" && name != "--maximum-exponent" && name != "--maximum-proth-exponent" &&
            name != "--maximum-power" && name != "--ranges") {
            return report_usage_error("\"" + std::string(name) + "\" is not an option that this tool knows.");
        }
        if (!value) {
            if (index + 1 >= argument_count) {
                return report_usage_error("The option " + std::string(name) + " needs a value after it.");
            }
            ++index;
            value = arguments[index];
        }

        if (name == "--file") {
            if (value->empty()) {
                return report_usage_error("The option --file needs the path of a file.");
            }
            options.file = std::string(*value);
            continue;
        }

        std::uint64_t smallest = 0;
        std::uint64_t largest = std::numeric_limits<std::uint64_t>::max();
        std::optional<std::uint64_t>* target = &options.seed;
        if (name == "--limit") {
            smallest = 1;
            largest = maximum_check_limit;
            target = &options.limit;
        } else if (name == "--count") {
            smallest = 1;
            largest = maximum_random_count;
            target = &options.count;
        } else if (name == "--threads") {
            smallest = 1;
            largest = maximum_thread_count;
            target = &options.threads;
        } else if (name == "--bits") {
            smallest = big_random_smallest_bit_length;
            largest = maximum_big_bit_length;
            target = &options.bits;
        } else if (name == "--maximum-exponent") {
            smallest = 2;
            largest = maximum_mersenne_exponent;
            target = &options.maximum_exponent;
        } else if (name == "--maximum-proth-exponent") {
            smallest = 1;
            largest = maximum_big_bit_length;
            target = &options.maximum_proth_exponent;
        } else if (name == "--maximum-power") {
            smallest = smallest_maximum_power;
            largest = published_prime_counts_at_powers_of_ten.size() - 1;
            target = &options.maximum_power;
        } else if (name == "--ranges") {
            smallest = 1;
            largest = maximum_range_count;
            target = &options.ranges;
        }
        const std::optional<std::uint64_t> number = parse_number(*value);
        if (!number || *number < smallest || *number > largest) {
            return report_usage_error("The value \"" + std::string(*value) + "\" for " + std::string(name) +
                                      " is not valid. Give a whole number from " + format_count(smallest) + " to " +
                                      format_count(largest) + ", written in digits only.");
        }
        *target = *number;
    }

    // ### Check That The Options Fit The Checks ###

    if (options.show_help || !options.any_check_named()) {
        return std::nullopt;
    }
    if (options.run_pseudoprimes && !options.file) {
        return report_usage_error("The pseudoprimes check needs the option --file with the path of the uncompressed "
                                  "file psps-below-2-to-64.txt.");
    }
    if (options.limit && !options.run_exhaustive && !options.run_bounded) {
        return report_usage_error("The option --limit applies to the exhaustive and bounded checks only.");
    }
    if (options.count && !options.any_counted_check_named()) {
        return report_usage_error("The option --count applies to the random, big-small, and big-random checks only.");
    }
    if (options.seed && !options.any_counted_check_named() && !options.run_counts && !options.run_factor &&
        !options.run_big_factor) {
        return report_usage_error("The option --seed applies to the random, big-small, big-random, counts, factor, "
                                  "and big-factor checks only.");
    }
    if ((options.maximum_power || options.ranges) && !options.run_counts) {
        return report_usage_error("The options --maximum-power and --ranges apply to the counts check only.");
    }
    if (options.bits && !options.run_big_random) {
        return report_usage_error("The option --bits applies to the big-random check only.");
    }
    if (options.maximum_exponent && !options.run_mersenne) {
        return report_usage_error("The option --maximum-exponent applies to the mersenne check only.");
    }
    if (options.maximum_proth_exponent && !options.run_proth) {
        return report_usage_error("The option --maximum-proth-exponent applies to the proth check only.");
    }
    if (options.file && !options.run_pseudoprimes) {
        return report_usage_error("The option --file applies to the pseudoprimes check only.");
    }
    return std::nullopt;
}

/// Runs the checks that the options select and returns the exit code.
int run_checks(const Options& options) {
    // ### Load Configuration ###

    const bool run_all = !options.any_check_named();
    unsigned thread_count = std::thread::hardware_concurrency();
    if (options.threads) {
        thread_count = static_cast<unsigned>(*options.threads);
    }
    thread_count = std::max(thread_count, 1u);

    // ### Run The Checks ###

    unsigned checks_run = 0;
    unsigned checks_failed = 0;
    const auto record = [&](bool passed) {
        ++checks_run;
        checks_failed += passed ? 0u : 1u;
    };

    if (run_all || options.run_gaps) {
        record(check_gaps(thread_count));
    }
    if (run_all || options.run_random) {
        record(check_random(options.count.value_or(default_random_count), options.seed.value_or(default_random_seed),
                            thread_count));
    }
    if (run_all || options.run_bounded) {
        record(check_against_table("bounded", "bounded-base", prime_capacitor::is_prime_bounded_base,
                                   options.limit.value_or(default_bounded_limit), thread_count));
    }
    if (run_all || options.run_exhaustive) {
        record(check_against_table("exhaustive", "fixed-base", prime_capacitor::is_prime_fixed_base,
                                   options.limit.value_or(default_exhaustive_limit), thread_count));
    }
    const std::uint64_t seed = options.seed.value_or(default_random_seed);
    if (run_all || options.run_big_small) {
        record(check_big_small(options.count.value_or(default_big_small_count), seed, thread_count));
    }
    if (run_all || options.run_big_random) {
        record(check_big_random(options.count.value_or(default_big_random_count), seed,
                                static_cast<std::size_t>(options.bits.value_or(default_big_random_largest_bit_length)),
                                thread_count));
    }
    if (run_all || options.run_mersenne) {
        record(check_mersenne(static_cast<std::size_t>(options.maximum_exponent.value_or(default_maximum_exponent)),
                              thread_count));
    }
    if (run_all || options.run_proth) {
        record(check_proth(
            static_cast<std::size_t>(options.maximum_proth_exponent.value_or(default_maximum_proth_exponent)),
            thread_count));
    }
    if (run_all || options.run_counts) {
        record(check_counts(static_cast<unsigned>(options.maximum_power.value_or(default_maximum_power)),
                            options.ranges.value_or(default_range_count), seed, thread_count));
    }
    if (run_all || options.run_factor) {
        record(check_factor(seed, thread_count));
    }
    if (run_all || options.run_big_factor) {
        record(check_big_factor(seed, thread_count));
    }
    if (options.file) {
        record(check_pseudoprimes(*options.file, thread_count));
    } else if (run_all) {
        std::cout << "Skipped the pseudoprimes check because no file was given. To run it, download and uncompress "
                     "psps-below-2-to-64.txt from https://www.cecm.sfu.ca/Pseudoprimes/ and give its path with --file."
                  << std::endl;
    }

    // ### Report ###

    if (checks_failed == 0) {
        std::cout << "Result: " << (checks_run == 1 ? "the check passed." : "all " + std::to_string(checks_run) +
                                                                                  " checks passed.")
                  << std::endl;
        return exit_all_passed;
    }
    std::cout << "Result: " << checks_failed << " of " << count_of(checks_run, "check", "checks")
              << " failed or could not run. Read the FAIL lines above for the details." << std::endl;
    return exit_check_failed;
}

} // namespace

int main(int argument_count, char** arguments) {
    try {
        Options options;
        if (const std::optional<int> exit_code = parse_command_line(argument_count, arguments, options)) {
            return *exit_code;
        }
        if (options.show_help) {
            print_help();
            return exit_all_passed;
        }
        return run_checks(options);
    } catch (const std::bad_alloc&) {
        std::cerr << "Error: the computer does not have enough free memory to finish. Close other programs or use a "
                     "smaller --limit, then run the tool again."
                  << std::endl;
    } catch (const std::exception& error) {
        std::cerr << "Error: the tool stopped because of an unexpected problem: " << error.what()
                  << " Please report it." << std::endl;
    }
    return exit_check_failed;
}
