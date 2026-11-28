/*
This file is part of Prime Capacitor
verify.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: The full verification tool. It runs the long checks of the library:
         every small input against a sieve, the two primality tests against
         each other, the published list of base-2 pseudoprimes, and the largest
         gap between 64-bit primes.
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

/// Returns input number index of the random check: a pseudo-random value with
/// exactly k bits, where k takes each bit length of the check in turn.
std::uint64_t random_check_input(std::uint64_t seed, std::uint64_t index) noexcept {
    const unsigned bit_length_count = random_largest_bit_length - random_smallest_bit_length + 1;
    const unsigned bit_length = random_smallest_bit_length + static_cast<unsigned>(index % bit_length_count);
    const std::uint64_t top_bits = splitmix64_value(seed, index) >> (64 - bit_length);
    return top_bits | (std::uint64_t{1} << (bit_length - 1));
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

// ### Command Line ###

/// What the command line asked for.
struct Options {
    bool run_exhaustive = false;
    bool run_bounded = false;
    bool run_random = false;
    bool run_pseudoprimes = false;
    bool run_gaps = false;
    bool show_help = false;

    std::optional<std::uint64_t> limit;
    std::optional<std::uint64_t> count;
    std::optional<std::uint64_t> seed;
    std::optional<std::uint64_t> threads;
    std::optional<std::string> file;

    bool any_check_named() const {
        return run_exhaustive || run_bounded || run_random || run_pseudoprimes || run_gaps;
    }
};

void print_help() {
    std::cout
        << "prime-capacitor-verify runs the long checks of the Prime Capacitor library.\n"
           "\n"
           "Usage:\n"
           "  prime-capacitor-verify [check ...] [options]\n"
           "\n"
           "With no check named, the tool runs gaps, random, bounded, and exhaustive, and\n"
           "also pseudoprimes when you give --file. The full run takes a minute or more,\n"
           "depending on the computer.\n"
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
           "\n"
           "Options:\n"
           "  --limit N     The limit for exhaustive and bounded, from 1 to 68,719,476,736.\n"
           "  --count C     The number of values for random. The default is 20,000,000.\n"
           "  --seed S      The seed for random. The default is 1.\n"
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
        if (name != "--limit" && name != "--count" && name != "--seed" && name != "--threads" && name != "--file") {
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
    if ((options.count || options.seed) && !options.run_random) {
        return report_usage_error("The options --count and --seed apply to the random check only.");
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
