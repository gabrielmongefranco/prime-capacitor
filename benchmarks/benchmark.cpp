/*
This file is part of Prime Capacitor
benchmark.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-02
Summary: Benchmark program. It times is prime, next prime, and previous prime on
         fixed batches of 64-bit inputs and of large numbers up to 1,024 bits,
         proofs of 512-bit and 1,024-bit primes on one thread and on every
         processor, and Mersenne and Proth primes of up to 19,937 bits. It
         compares is prime with a textbook test, times prime counts, the
         n-th prime, arithmetic and factoring of large numbers of up to
         2,097,151 bits, and the primality proofs (the bounded-base test,
         APR-CL, ECPP and the certificate check) of 256 to 2,048 bits, and
         prints the timing tables that the documentation quotes.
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
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <limits>
#include <new>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

namespace {

using prime_capacitor::Mode;

// ### Configuration ###

// The seed of the input generator. Every run uses the same inputs, so two runs
// on the same computer differ only in their timings.
constexpr std::uint64_t input_seed = 0x5EEDC0FFEE123457u;

constexpr std::uint64_t two_to_32 = std::uint64_t{1} << 32;

// The upper bound of the inputs for the rows that use the built-in prime table.
constexpr std::uint64_t small_input_bound = 1000000;

/// The number of inputs in each kind of row and the number of times each row is
/// timed. The best of the timed passes is reported.
struct BatchSizes {
    std::size_t random_inputs;         // Is prime on random inputs, which are mostly composite.
    std::size_t prime_inputs;          // Is prime on prime inputs.
    std::size_t strict_prime_inputs;   // Is prime in strict mode on prime inputs.
    std::size_t search_inputs;         // Next prime and previous prime.
    std::size_t strict_search_inputs;  // Next prime in strict mode.
    int library_passes;
    int textbook_passes;
};

// Strict mode and the textbook test are many times slower than the library's
// standard mode, so their rows use fewer inputs and passes to keep a full run
// under about a minute.
constexpr BatchSizes full_batch_sizes{100000, 20000, 1000, 20000, 500, 5, 3};

// The quick sizes keep a whole run to about a second. Their timings are too
// noisy to quote.
constexpr BatchSizes quick_batch_sizes{5000, 1000, 50, 1000, 25, 2, 1};

/// The bit size of one large-number row and its number of inputs. A quick
/// count of 0 leaves the row out of a quick run.
struct LargeRowSize {
    std::size_t bits;  // A multiple of 64.
    std::size_t full_count;
    std::size_t quick_count;
};

// Is prime rejects a large composite input in microseconds, but proving a
// large input prime takes milliseconds at 128 bits and about 0.1 seconds at
// 512 bits with the IFMA kernels (about half a second without them). So the
// rows for primes and searches use few inputs and time a single pass, and a
// quick run leaves out the 512-bit ones.
constexpr LargeRowSize large_composite_rows[] = {{128, 2000, 200}, {256, 1000, 100}, {512, 100, 20}, {1024, 40, 10}};
constexpr LargeRowSize large_prime_rows[] = {{128, 100, 1}, {256, 10, 1}, {512, 3, 0}};
constexpr LargeRowSize large_search_rows[] = {{128, 100, 1}, {256, 10, 1}, {512, 3, 0}};

/// A prime 2^exponent - offset whose proof is timed with one call on one
/// thread and one call on every processor. Each is the largest prime below
/// its power of two, and each run checks that is prime calls it prime.
struct ThreadProofRow {
    std::size_t exponent;
    std::uint64_t offset;
    bool full_run_only;
};

// On one core the proof takes about 0.1 seconds at 512 bits and about 2
// seconds at 1,024 bits with the IFMA kernels, and about 5 times as long
// without them, so a quick run leaves out the 1,024-bit prime.
constexpr ThreadProofRow thread_proof_rows[] = {{512, 569, false}, {1024, 105, true}};

/// A known prime k * 2^exponent + sign, with sign 1 or -1, that is timed with
/// one call. Mersenne primes have k = 1 and sign -1. Proth primes have an odd
/// k below 2^exponent and sign 1.
struct SpecialFormRow {
    std::uint64_t k;
    std::size_t exponent;
    int sign;
    bool full_run_only;
};

// The Mersenne primes come from the published list of exponents (OEIS
// A000043) and the Proth prime from the list of n with 3 * 2^n + 1 prime
// (OEIS A002253). The Lucas-Lehmer test takes about 0.06 seconds for
// 2^9941 - 1, and its time grows with the cube of the exponent. A quick run
// keeps the smallest Mersenne prime above 4,096 bits and the Proth prime,
// which take milliseconds.
constexpr SpecialFormRow special_form_rows[] = {
    {1, 521, -1, true},   {1, 607, -1, true},    {1, 4423, -1, false},
    {1, 9941, -1, true},  {1, 19937, -1, true},  {3, 3189, 1, false},
};

/// True when every special-form row is a Mersenne number (k = 1, sign -1) or a
/// Proth number (odd k, sign 1), with an exponent of at least 64. Such an
/// exponent also makes every 64-bit k below 2^exponent.
constexpr bool special_form_rows_are_valid() {
    for (const SpecialFormRow& row : special_form_rows) {
        const bool mersenne = row.sign == -1 && row.k == 1;
        const bool proth = row.sign == 1 && row.k % 2 == 1;
        if (row.exponent < 64 || !(mersenne || proth)) {
            return false;
        }
    }
    return true;
}
static_assert(special_form_rows_are_valid(), "each special-form row must be a Mersenne or a Proth number");

/// One timed call of count_primes or nth_prime, with the published answer
/// that the call must return (OEIS A006880 and A006988).
struct PublishedPrimeCountRow {
    unsigned exponent;  // The input is 10^exponent.
    std::uint64_t answer;
    bool full_run_only;  // Each call takes a second or more.
};

constexpr PublishedPrimeCountRow prime_count_rows[] = {
    {9, 50847534u, false},          {10, 455052511u, false},       {11, 4118054813u, false},
    {12, 37607912018u, false},      {13, 346065536839u, true},
};
constexpr PublishedPrimeCountRow nth_prime_rows[] = {
    {9, 22801763489u, false},
    {10, 252097800623u, false},
    {11, 2760727302517u, true},
};

// The range counts start at 10^12, where the stored prime counts that the
// spacing table is about would be used.
constexpr std::uint64_t range_count_start = 1000000000000u;
constexpr std::uint64_t one_million = 1000000u;
constexpr std::uint64_t one_billion = 1000000000u;

// The block lengths of the spacing table, as powers of ten, and the number of
// times each block is counted. The best time is reported.
constexpr std::array<unsigned, 3> spacing_block_exponents = {{6, 7, 8}};
constexpr int spacing_full_passes = 3;
constexpr int spacing_quick_passes = 1;

// Each stored prime count takes this many bytes.
constexpr std::uint64_t bytes_per_stored_count = 8;

// Exit codes of the program.
constexpr int exit_success = 0;
constexpr int exit_failure = 1;      // A check failed or the program could not finish.
constexpr int exit_usage_error = 2;  // The command line was not understood.

// Column widths of the timing table.
constexpr int label_width = 58;
constexpr int calls_width = 8;
constexpr int time_width = 18;
constexpr int ratio_width = 8;
constexpr int checksum_width = 22;

// Column widths of the prime-count tables.
constexpr int count_label_width = 52;
constexpr int count_result_width = 18;
constexpr int spacing_column_width = 20;

// Column widths of the large-number table.
constexpr int large_label_width = 42;
constexpr int bits_width = 6;
constexpr int duration_width = 20;

// ### Input Generator ###

/// The splitmix64 generator by Sebastiano Vigna. It is written out here so that
/// every compiler and standard library produces the same inputs.
class SplitMix64 {
public:
    explicit SplitMix64(std::uint64_t seed) noexcept : state_(seed) {}

    std::uint64_t next() noexcept {
        state_ += 0x9E3779B97F4A7C15u;
        std::uint64_t value = state_;
        value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9u;
        value = (value ^ (value >> 27)) * 0x94D049BB133111EBu;
        return value ^ (value >> 31);
    }

    /// A value below bound, which must not be 0. The remainder favors small
    /// values very slightly, which does not matter for timing.
    std::uint64_t next_below(std::uint64_t bound) noexcept { return next() % bound; }

private:
    std::uint64_t state_;
};

// ### Textbook Test ###

// The seven bases that make the Miller-Rabin test exact below 2^64 (Jim
// Sinclair, 2011). The library's fixed-base test uses the same bases.
constexpr std::uint64_t textbook_bases[] = {2, 325, 9375, 28178, 450775, 9780504, 1795265022};

// The primes that the textbook test divides by first.
constexpr std::uint64_t textbook_trial_primes[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};

// A number below 41 * 41 with no prime factor up to 37 is prime.
constexpr std::uint64_t textbook_trial_division_limit = 41 * 41;

#if defined(__SIZEOF_INT128__)

// The 128-bit integer type is a compiler extension. Marking the declaration
// keeps compilers that are set to warn about extensions quiet.
__extension__ typedef unsigned __int128 TextbookUnsigned128;

constexpr const char* textbook_multiplication_name = "the compiler's 128-bit integer type";

/// (a * b) mod modulus, with the 128-bit product divided by the modulus.
std::uint64_t textbook_multiply_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    return static_cast<std::uint64_t>(static_cast<TextbookUnsigned128>(a) * b % modulus);
}

#else

constexpr const char* textbook_multiplication_name = "shift-and-add";

/// (a + b) mod modulus for a and b below the modulus, without overflow.
std::uint64_t textbook_add_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    const std::uint64_t room = modulus - b;
    return a >= room ? a - room : a + b;
}

/// (a * b) mod modulus for a and b below the modulus. It adds a doubled copy of
/// a for every set bit of b, so no intermediate value needs more than 64 bits.
std::uint64_t textbook_multiply_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    std::uint64_t result = 0;
    while (b != 0) {
        if ((b & 1u) != 0) {
            result = textbook_add_modulo(result, a, modulus);
        }
        a = textbook_add_modulo(a, a, modulus);
        b >>= 1;
    }
    return result;
}

#endif

/// (base ^ exponent) mod modulus by repeated squaring. base must be below the modulus.
std::uint64_t textbook_power_modulo(std::uint64_t base, std::uint64_t exponent, std::uint64_t modulus) noexcept {
    std::uint64_t result = 1;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result = textbook_multiply_modulo(result, base, modulus);
        }
        base = textbook_multiply_modulo(base, base, modulus);
        exponent >>= 1;
    }
    return result;
}

/// The baseline that the library is compared with: trial division by a few
/// primes, then the Miller-Rabin test with seven bases, written the way a
/// textbook presents it. The answer is exact for every 64-bit n.
bool textbook_is_prime(std::uint64_t n) noexcept {
    if (n < 2) {
        return false;
    }
    for (const std::uint64_t prime : textbook_trial_primes) {
        if (n % prime == 0) {
            return n == prime;
        }
    }
    if (n < textbook_trial_division_limit) {
        return true;
    }

    // Write n - 1 as odd_part * 2^twos.
    std::uint64_t odd_part = n - 1;
    int twos = 0;
    while ((odd_part & 1u) == 0) {
        odd_part >>= 1;
        ++twos;
    }

    for (const std::uint64_t base : textbook_bases) {
        const std::uint64_t reduced_base = base % n;
        if (reduced_base == 0) {
            continue;  // A base that is a multiple of n says nothing about n.
        }
        std::uint64_t power = textbook_power_modulo(reduced_base, odd_part, n);
        if (power == 1 || power == n - 1) {
            continue;
        }
        bool found_minus_one = false;
        for (int round = 1; round < twos; ++round) {
            power = textbook_multiply_modulo(power, power, n);
            if (power == n - 1) {
                found_minus_one = true;
                break;
            }
        }
        if (!found_minus_one) {
            return false;
        }
    }
    return true;
}

// ### Timing ###

using Clock = std::chrono::steady_clock;

/// The outcome of timing one operation on one batch of inputs.
struct Measurement {
    double best_nanoseconds_per_call = 0.0;
    std::uint64_t checksum = 0;  // The sum of the results, wrapped at 2^64.
};

/// Calls operation on every input, passes times, and reports the fastest pass.
/// operation takes one input and returns a 64-bit result. The results are added
/// up and the sum is printed later, which stops the compiler from removing the
/// calls. inputs must not be empty.
template <typename Input, typename Operation>
Measurement measure(const std::vector<Input>& inputs, int passes, Operation operation) {
    Measurement measurement;
    measurement.best_nanoseconds_per_call = std::numeric_limits<double>::infinity();
    for (int pass = 0; pass < passes; ++pass) {
        std::uint64_t sum = 0;
        const Clock::time_point start = Clock::now();
        for (const Input& input : inputs) {
            sum += operation(input);
        }
        const Clock::time_point end = Clock::now();
        const double nanoseconds = std::chrono::duration<double, std::nano>(end - start).count();
        const double per_call = nanoseconds / static_cast<double>(inputs.size());
        if (per_call < measurement.best_nanoseconds_per_call) {
            measurement.best_nanoseconds_per_call = per_call;
        }
        measurement.checksum = sum;
    }
    return measurement;
}

/// Thrown when two implementations give different answers for the same input.
class DisagreementError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Checks that the library and the textbook test agree on every input. This
/// runs outside the timed passes, and it also loads the inputs and the code
/// into the processor caches before the timing starts.
void check_against_textbook(const std::vector<std::uint64_t>& inputs, Mode mode, const std::string& label) {
    for (const std::uint64_t input : inputs) {
        const bool library_answer = prime_capacitor::is_prime(input, mode);
        const bool textbook_answer = textbook_is_prime(input);
        if (library_answer != textbook_answer) {
            std::ostringstream message;
            message << "The library and the textbook test disagree about " << input << " in the row \"" << label
                    << "\". The library says it is " << (library_answer ? "prime" : "not prime")
                    << " and the textbook test says it is " << (textbook_answer ? "prime" : "not prime")
                    << ". One of the two has a defect. Please report this message.";
            throw DisagreementError(message.str());
        }
    }
}

// ### Output ###

std::string format_time(double nanoseconds) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(2) << nanoseconds;
    return text.str();
}

void print_table_header() {
    std::cout << std::left << std::setw(label_width) << "Operation" << std::right << std::setw(calls_width) << "Calls"
              << std::setw(time_width) << "Library ns/call" << std::setw(time_width) << "Textbook ns/call"
              << std::setw(ratio_width) << "Ratio" << std::setw(checksum_width) << "Checksum" << '\n';
    std::cout << std::string(static_cast<std::size_t>(label_width + calls_width + 2 * time_width + ratio_width + checksum_width), '-')
              << '\n';
}

/// Prints one row. The ratio is the textbook time divided by the library time.
/// Rows that have no textbook time show a hyphen in both columns.
void print_row(const std::string& label, std::size_t calls, const Measurement& library,
               const std::optional<Measurement>& textbook) {
    std::string textbook_time = "-";
    std::string ratio = "-";
    if (textbook) {
        textbook_time = format_time(textbook->best_nanoseconds_per_call);
        std::ostringstream ratio_text;
        ratio_text << std::fixed << std::setprecision(1)
                   << textbook->best_nanoseconds_per_call / library.best_nanoseconds_per_call << 'x';
        ratio = ratio_text.str();
    }
    std::cout << std::left << std::setw(label_width) << label << std::right << std::setw(calls_width) << calls
              << std::setw(time_width) << format_time(library.best_nanoseconds_per_call) << std::setw(time_width)
              << textbook_time << std::setw(ratio_width) << ratio << std::setw(checksum_width) << library.checksum
              << std::endl;  // Flushed so that each row appears as soon as it is measured.
}

/// Writes a time in the largest unit that keeps the number at 1 or more, such
/// as "721 ns", "2.74 microseconds", "5.84 ms", or "1.33 s", with three
/// significant digits.
std::string format_duration(double nanoseconds) {
    struct Unit {
        double nanoseconds;
        const char* name;
    };
    constexpr Unit units[] = {{1.0e9, "s"}, {1.0e6, "ms"}, {1.0e3, "microseconds"}, {1.0, "ns"}};
    Unit unit = units[3];
    for (const Unit& candidate : units) {
        if (nanoseconds >= candidate.nanoseconds) {
            unit = candidate;
            break;
        }
    }
    const double value = nanoseconds / unit.nanoseconds;
    std::ostringstream text;
    text << std::fixed << std::setprecision(value < 10.0 ? 2 : value < 100.0 ? 1 : 0) << value << ' ' << unit.name;
    return text.str();
}

void print_large_table_header() {
    std::cout << std::left << std::setw(large_label_width) << "Operation" << std::right << std::setw(bits_width)
              << "Bits" << std::setw(calls_width) << "Calls" << std::setw(duration_width) << "Time per call"
              << std::setw(checksum_width) << "Checksum" << '\n';
    std::cout << std::string(static_cast<std::size_t>(large_label_width + bits_width + calls_width + duration_width +
                                                      checksum_width),
                             '-')
              << '\n';
}

void print_large_row(const std::string& label, std::size_t bits, std::size_t calls, const Measurement& measurement) {
    std::cout << std::left << std::setw(large_label_width) << label << std::right << std::setw(bits_width) << bits
              << std::setw(calls_width) << calls << std::setw(duration_width)
              << format_duration(measurement.best_nanoseconds_per_call) << std::setw(checksum_width)
              << measurement.checksum << std::endl;  // Flushed so that each row appears as soon as it is measured.
}

std::string compiler_description() {
    std::ostringstream text;
#if defined(__clang__)
    text << "Clang " << __clang_major__ << '.' << __clang_minor__ << '.' << __clang_patchlevel__;
#elif defined(__GNUC__)
    text << "GCC " << __GNUC__ << '.' << __GNUC_MINOR__ << '.' << __GNUC_PATCHLEVEL__;
#elif defined(_MSC_FULL_VER)
    text << "Microsoft Visual C++ " << _MSC_FULL_VER;
#else
    text << "unknown";
#endif
    return text.str();
}

bool portable_multiplication_is_forced() {
#if defined(PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY)
    return true;
#else
    return false;
#endif
}

void print_help() {
    std::cout << "Prime Capacitor benchmark\n"
                 "\n"
                 "Times is prime, next prime, and previous prime on fixed batches of inputs and\n"
                 "prints a table of the best time per call in nanoseconds. The \"textbook\" column\n"
                 "times a plain Miller-Rabin test on the same inputs for comparison. The program\n"
                 "also checks that the library and the textbook test give the same answers.\n"
                 "\n"
                 "A second table times large numbers of 128 to 1,024 bits: random composites,\n"
                 "primes, and searches from random starts. It also times the proofs of the\n"
                 "primes 2^512 - 569 and 2^1024 - 105 on one thread and on every processor, and\n"
                 "the Mersenne primes 2^521 - 1 to 2^19937 - 1 and the Proth prime\n"
                 "3 * 2^3189 + 1, which use their own exact tests. Proving a large number prime\n"
                 "takes milliseconds to seconds.\n"
                 "\n"
                 "A third table times count_primes from 10^9 to 10^13, count_primes_between on\n"
                 "ranges from 10^12 and near 2^64, and nth_prime from 10^9 to 10^11, with one call\n"
                 "each. A short table after it compares the time of counting one block of 10^6,\n"
                 "10^7, or 10^8 numbers with the memory of a list of prime counts stored every\n"
                 "block. Two more tables time factoring and the helpers modulo a prime for 64-bit\n"
                 "numbers, and arithmetic and factoring of large numbers of up to 2,097,151 bits.\n"
                 "The last table times the primality proofs: the bounded-base test, APR-CL, ECPP and\n"
                 "the certificate check, on primes and on a composite number of 256 to 2,048 bits, on\n"
                 "one thread and on every processor.\n"
                 "\n"
                 "The run without the proofs takes about a minute, and needs about 400 MB of memory\n"
                 "for the range near 2^64. The proofs up to 2,048 bits add about 15 minutes with the\n"
                 "AVX-512 IFMA instructions and about 45 minutes without them, most of it in the\n"
                 "bounded-base test.\n"
                 "\n"
                 "Usage: prime-capacitor-benchmark [--quick] [--table-limit N] [--maximum-proof-bits N]\n"
                 "                                 [--help]\n"
                 "\n"
                 "Options:\n"
                 "  --quick          Use small batches. The run takes a few seconds, and its\n"
                 "                   timings are too noisy to quote. It times a single call for\n"
                 "                   each large prime and search row, and leaves out the 512-bit\n"
                 "                   primes and searches from random starts, the 1,024-bit\n"
                 "                   proofs, all Mersenne primes but 2^4423 - 1, and the prime\n"
                 "                   counts that take a second or more.\n"
                 "  --table-limit N  Also build a larger prime table for the integers below N and\n"
                 "                   time it. N is a whole number from 1 to "
              << prime_capacitor::maximum_table_limit
              << ".\n"
                 "                   The table uses one byte of memory for every 30 integers, which\n"
                 "                   is about 143 MB for N = 4294967296.\n"
                 "  --maximum-proof-bits N\n"
                 "                   Time the proofs only up to N bits, from 0 to 4096. The default\n"
                 "                   is 2048, and 0 leaves the proofs out. --quick times them at\n"
                 "                   256 and 512 bits only.\n"
                 "  --help           Show this text.\n"
                 "\n"
                 "The program exits with 0 when it finishes, 1 when a check fails, and 2 when it\n"
                 "does not understand the command line.\n";
}

// ### Command Line ###

struct Options {
    bool show_help = false;
    bool quick = false;
    std::optional<std::uint64_t> table_limit;
    /// The largest size of the proof section, in bits; 0 leaves it out.
    std::size_t maximum_proof_bits = 2048;
};

/// Thrown when the command line is not understood. The message is shown to the person.
class UsageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Reads a table limit written in decimal digits. Only the digits 0 to 9 are
/// accepted, so signs, spaces, and other number formats are rejected.
std::uint64_t parse_table_limit(std::string_view text) {
    const std::uint64_t maximum = prime_capacitor::maximum_table_limit;
    if (text.empty()) {
        throw UsageError("The option --table-limit needs a number after it, such as --table-limit 1000000000.");
    }
    std::uint64_t value = 0;
    bool above_maximum = false;
    for (const char character : text) {
        if (character < '0' || character > '9') {
            throw UsageError("The table limit \"" + std::string(text) +
                             "\" is not a whole number. Use digits only, such as --table-limit 1000000000.");
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(character - '0');
        // Once the value passes the maximum it stops growing, so it cannot overflow.
        if (above_maximum || value > (maximum - digit) / 10) {
            above_maximum = true;
        } else {
            value = value * 10 + digit;
        }
    }
    if (above_maximum) {
        throw UsageError("The table limit " + std::string(text) + " is above the maximum of " + std::to_string(maximum) +
                         ". Use a smaller limit.");
    }
    if (value == 0) {
        throw UsageError("The table limit must be at least 1. Use a larger limit, such as --table-limit 1000000000.");
    }
    return value;
}

/// Reads the largest size of the proof section: 0, or a whole number of bits
/// up to 4,096.
std::size_t parse_maximum_proof_bits(std::string_view text) {
    constexpr std::size_t maximum = 4096;
    std::size_t value = 0;
    if (text.empty()) {
        throw UsageError("The option --maximum-proof-bits needs a number after it, such as --maximum-proof-bits 1024.");
    }
    for (const char character : text) {
        if (character < '0' || character > '9') {
            throw UsageError("The size \"" + std::string(text) +
                             "\" is not a whole number. Use digits only, such as --maximum-proof-bits 1024.");
        }
        value = value * 10 + static_cast<std::size_t>(character - '0');
        if (value > maximum) {
            throw UsageError("The size " + std::string(text) + " is above the maximum of 4096 bits. Use a smaller "
                             "size, or 0 to leave out the proofs.");
        }
    }
    return value;
}

Options parse_options(int argument_count, char** arguments) {
    Options options;
    const std::string_view table_limit_prefix = "--table-limit=";
    for (int index = 1; index < argument_count; ++index) {
        const std::string_view argument = arguments[index];
        if (argument == "--help" || argument == "-h") {
            options.show_help = true;
        } else if (argument == "--quick") {
            options.quick = true;
        } else if (argument == "--table-limit") {
            if (index + 1 >= argument_count) {
                throw UsageError("The option --table-limit needs a number after it, such as --table-limit 1000000000.");
            }
            ++index;
            options.table_limit = parse_table_limit(arguments[index]);
        } else if (argument.substr(0, table_limit_prefix.size()) == table_limit_prefix) {
            options.table_limit = parse_table_limit(argument.substr(table_limit_prefix.size()));
        } else if (argument == "--maximum-proof-bits") {
            if (index + 1 >= argument_count) {
                throw UsageError("The option --maximum-proof-bits needs a number after it, such as "
                                 "--maximum-proof-bits 1024.");
            }
            ++index;
            options.maximum_proof_bits = parse_maximum_proof_bits(arguments[index]);
        } else {
            throw UsageError("The option \"" + std::string(argument) +
                             "\" is not known. Run the program with --help to see the options.");
        }
    }
    return options;
}

// ### Benchmark Inputs ###

std::vector<std::uint64_t> random_inputs_below(SplitMix64& generator, std::size_t count, std::uint64_t bound) {
    std::vector<std::uint64_t> inputs(count);
    for (std::uint64_t& input : inputs) {
        input = generator.next_below(bound);
    }
    return inputs;
}

std::vector<std::uint64_t> random_64_bit_inputs(SplitMix64& generator, std::size_t count, bool odd_only) {
    std::vector<std::uint64_t> inputs(count);
    for (std::uint64_t& input : inputs) {
        input = generator.next() | (odd_only ? 1u : 0u);
    }
    return inputs;
}

/// Primes between the built-in table limit and 2^32: the next prime after each
/// of count random starting points in that range.
std::vector<std::uint64_t> primes_below_2_to_32(SplitMix64& generator, std::size_t count) {
    const std::uint64_t largest_prime_below_2_to_32 = prime_capacitor::previous_prime(two_to_32).value();
    const std::uint64_t first = prime_capacitor::built_in_table_limit;
    std::vector<std::uint64_t> primes(count);
    for (std::uint64_t& prime : primes) {
        const std::uint64_t start = first + generator.next_below(largest_prime_below_2_to_32 - first);
        prime = prime_capacitor::next_prime(start).value();
    }
    return primes;
}

/// Primes spread over the whole 64-bit range: the next prime after each of
/// count random 64-bit starting points.
std::vector<std::uint64_t> primes_spread_over_64_bits(SplitMix64& generator, std::size_t count) {
    std::vector<std::uint64_t> primes(count);
    for (std::uint64_t& prime : primes) {
        // No next prime exists only for the last 59 starting points below 2^64.
        prime = prime_capacitor::next_prime(generator.next()).value_or(prime_capacitor::largest_64_bit_prime);
    }
    return primes;
}

/// The count largest primes below 2^64, largest first.
std::vector<std::uint64_t> primes_just_below_2_to_64(std::size_t count) {
    std::vector<std::uint64_t> primes(count);
    std::uint64_t prime = prime_capacitor::largest_64_bit_prime;
    for (std::uint64_t& entry : primes) {
        entry = prime;
        prime = prime_capacitor::previous_prime(prime).value();
    }
    return primes;
}

/// The first count inputs of a batch, for the rows that use a smaller batch.
std::vector<std::uint64_t> first_inputs(const std::vector<std::uint64_t>& inputs, std::size_t count) {
    return std::vector<std::uint64_t>(inputs.begin(), inputs.begin() + static_cast<std::ptrdiff_t>(count));
}

// ### Benchmark Rows ###

std::uint64_t as_count(bool answer) noexcept {
    return answer ? 1u : 0u;
}

/// Checks and times is prime on one batch and prints the row. The checksum is
/// the number of primes in the batch. with_textbook adds the textbook timing.
void run_is_prime_row(const std::string& label, const std::vector<std::uint64_t>& inputs, Mode mode, bool with_textbook,
                      const BatchSizes& sizes) {
    check_against_textbook(inputs, mode, label);
    const Measurement library = measure(inputs, sizes.library_passes, [mode](std::uint64_t n) {
        return as_count(prime_capacitor::is_prime(n, mode));
    });
    std::optional<Measurement> textbook;
    if (with_textbook) {
        textbook = measure(inputs, sizes.textbook_passes, [](std::uint64_t n) { return as_count(textbook_is_prime(n)); });
    }
    print_row(label, inputs.size(), library, textbook);
}

/// Times next prime on one batch and prints the row. The checksum is the sum
/// of the primes found, wrapped at 2^64. An input with no next prime adds 0.
void run_next_prime_row(const std::string& label, const std::vector<std::uint64_t>& inputs, Mode mode,
                        const BatchSizes& sizes) {
    const Measurement library = measure(inputs, sizes.library_passes, [mode](std::uint64_t n) {
        return prime_capacitor::next_prime(n, mode).value_or(0);
    });
    print_row(label, inputs.size(), library, std::nullopt);
}

/// Times previous prime on one batch and prints the row, as run_next_prime_row.
void run_previous_prime_row(const std::string& label, const std::vector<std::uint64_t>& inputs, Mode mode,
                            const BatchSizes& sizes) {
    const Measurement library = measure(inputs, sizes.library_passes, [mode](std::uint64_t n) {
        return prime_capacitor::previous_prime(n, mode).value_or(0);
    });
    print_row(label, inputs.size(), library, std::nullopt);
}

void run_main_rows(const BatchSizes& sizes) {
    // ### Generate Inputs ###

    SplitMix64 generator(input_seed);
    const std::vector<std::uint64_t> small_inputs = random_inputs_below(generator, sizes.random_inputs, small_input_bound);
    const std::vector<std::uint64_t> inputs_below_2_to_32 = random_inputs_below(generator, sizes.random_inputs, two_to_32);
    const std::vector<std::uint64_t> small_primes = primes_below_2_to_32(generator, sizes.prime_inputs);
    const std::vector<std::uint64_t> odd_inputs = random_64_bit_inputs(generator, sizes.random_inputs, true);
    const std::vector<std::uint64_t> any_inputs = random_64_bit_inputs(generator, sizes.random_inputs, false);
    const std::vector<std::uint64_t> spread_primes = primes_spread_over_64_bits(generator, sizes.prime_inputs);
    const std::vector<std::uint64_t> top_primes = primes_just_below_2_to_64(sizes.prime_inputs);

    const std::vector<std::uint64_t> small_search_inputs = first_inputs(small_inputs, sizes.search_inputs);
    const std::vector<std::uint64_t> search_inputs_below_2_to_32 = first_inputs(inputs_below_2_to_32, sizes.search_inputs);
    const std::vector<std::uint64_t> search_inputs = first_inputs(any_inputs, sizes.search_inputs);

    // ### Time Is Prime ###

    print_table_header();
    run_is_prime_row("Is prime, built-in table, inputs below 10^6", small_inputs, Mode::standard, false, sizes);
    run_is_prime_row("Is prime, random inputs below 2^32", inputs_below_2_to_32, Mode::standard, true, sizes);
    run_is_prime_row("Is prime, primes below 2^32 above the table", small_primes, Mode::standard, true, sizes);
    run_is_prime_row("Is prime, random odd 64-bit inputs", odd_inputs, Mode::standard, true, sizes);
    run_is_prime_row("Is prime, random 64-bit inputs", any_inputs, Mode::standard, true, sizes);
    run_is_prime_row("Is prime, 64-bit primes spread over the range", spread_primes, Mode::standard, true, sizes);
    run_is_prime_row("Is prime, primes just below 2^64", top_primes, Mode::standard, true, sizes);

    // ### Time Is Prime In Strict Mode ###

    run_is_prime_row("Is prime strict mode, primes below 2^32 above the table",
                     first_inputs(small_primes, sizes.strict_prime_inputs), Mode::strict, false, sizes);
    run_is_prime_row("Is prime strict mode, 64-bit primes spread over the range",
                     first_inputs(spread_primes, sizes.strict_prime_inputs), Mode::strict, false, sizes);
    run_is_prime_row("Is prime strict mode, primes just below 2^64", first_inputs(top_primes, sizes.strict_prime_inputs),
                     Mode::strict, false, sizes);

    // ### Time The Searches ###

    run_next_prime_row("Next prime, built-in table, inputs below 10^6", small_search_inputs, Mode::standard, sizes);
    run_next_prime_row("Next prime, random inputs below 2^32", search_inputs_below_2_to_32, Mode::standard, sizes);
    run_next_prime_row("Next prime, random 64-bit inputs", search_inputs, Mode::standard, sizes);
    run_previous_prime_row("Previous prime, random 64-bit inputs", search_inputs, Mode::standard, sizes);
    run_next_prime_row("Next prime strict mode, random 64-bit inputs",
                       first_inputs(search_inputs, sizes.strict_search_inputs), Mode::strict, sizes);
}

// ### Larger Prime Table ###

/// Builds a prime table with the requested limit, reports its build time and
/// memory, and times is prime and next prime with it. Each operation is also
/// timed on the same inputs without the larger table, and the answers of the
/// two are compared.
void run_table_section(std::uint64_t requested_limit, const BatchSizes& sizes) {
    // ### Build The Table ###

    std::cout << "\nLarger prime table\n";
    std::cout << "Table limit requested: " << requested_limit << '\n';
    std::cout << "Building the prime table. This can take a while for a large limit." << std::endl;

    const Clock::time_point start = Clock::now();
    const prime_capacitor::PrimeTable table(requested_limit);
    const double build_seconds = std::chrono::duration<double>(Clock::now() - start).count();

    std::cout << "Table limit in use: " << table.limit() << '\n';
    std::cout << "Time to build the table: " << std::fixed << std::setprecision(3) << build_seconds << " seconds\n";
    std::cout << "Memory used by the table: " << table.size_in_bytes() << " bytes (" << std::setprecision(1)
              << static_cast<double>(table.size_in_bytes()) / 1.0e6 << " MB)\n\n";

    // ### Check The Table Against The Library Without It ###

    SplitMix64 generator(input_seed ^ requested_limit);
    const std::vector<std::uint64_t> inputs = random_inputs_below(generator, sizes.random_inputs, table.limit());
    const std::vector<std::uint64_t> search_inputs = first_inputs(inputs, sizes.search_inputs);

    for (const std::uint64_t input : inputs) {
        if (table.is_prime(input) != prime_capacitor::is_prime(input)) {
            throw DisagreementError("Is prime gives a different answer for " + std::to_string(input) +
                                    " with the larger prime table than without it. This is a defect in the library. "
                                    "Please report this message.");
        }
    }
    for (const std::uint64_t input : search_inputs) {
        if (table.next_prime(input) != prime_capacitor::next_prime(input)) {
            throw DisagreementError("Next prime gives a different answer for " + std::to_string(input) +
                                    " with the larger prime table than without it. This is a defect in the library. "
                                    "Please report this message.");
        }
    }

    // ### Time The Table ###

    print_table_header();
    print_row("Is prime, larger table, random inputs below the limit", inputs.size(),
              measure(inputs, sizes.library_passes, [&table](std::uint64_t n) { return as_count(table.is_prime(n)); }),
              std::nullopt);
    print_row("Is prime, no larger table, same inputs", inputs.size(),
              measure(inputs, sizes.library_passes, [](std::uint64_t n) { return as_count(prime_capacitor::is_prime(n)); }),
              std::nullopt);
    print_row("Next prime, larger table, random inputs below the limit", search_inputs.size(),
              measure(search_inputs, sizes.library_passes, [&table](std::uint64_t n) { return table.next_prime(n).value_or(0); }),
              std::nullopt);
    print_row("Next prime, no larger table, same inputs", search_inputs.size(),
              measure(search_inputs, sizes.library_passes,
                      [](std::uint64_t n) { return prime_capacitor::next_prime(n).value_or(0); }),
              std::nullopt);
}

// ### Large Numbers ###

using prime_capacitor::BigInteger;

/// The kinds of large-number row. Each kind has its own input generator.
enum class LargeRowKind : std::uint64_t { composites = 1, primes = 2, searches = 3 };

/// The seed for the inputs of one large-number row. Each row has its own
/// generator, so a quick run uses the first inputs of the full batch.
std::uint64_t large_row_seed(LargeRowKind kind, std::size_t bits) noexcept {
    return input_seed ^ (static_cast<std::uint64_t>(kind) << 32) ^ static_cast<std::uint64_t>(bits);
}

/// A random odd number with exactly bits bits, made from 64-bit words of the
/// generator. bits must be a positive multiple of 64.
BigInteger random_odd_number(SplitMix64& generator, std::size_t bits) {
    std::vector<std::uint64_t> words(bits / 64);
    for (std::uint64_t& word : words) {
        word = generator.next();
    }
    words.back() |= std::uint64_t{1} << 63;
    words.front() |= 1u;
    return BigInteger::from_words(std::move(words));
}

/// count random odd composite numbers with exactly bits bits. A random odd
/// number that is prime is left out. Finding that out takes a full proof, so
/// each prime among the candidates adds more than a second at 512 bits and
/// tens of seconds at 1,024 bits, which is why the large composite batches
/// stay small.
std::vector<BigInteger> random_odd_composites(std::size_t bits, std::size_t count) {
    SplitMix64 generator(large_row_seed(LargeRowKind::composites, bits));
    std::vector<BigInteger> composites;
    composites.reserve(count);
    while (composites.size() < count) {
        BigInteger candidate = random_odd_number(generator, bits);
        if (!prime_capacitor::is_prime(candidate)) {
            composites.push_back(std::move(candidate));
        }
    }
    return composites;
}

/// count random starting points with exactly bits bits for one kind of row.
std::vector<BigInteger> random_starts(LargeRowKind kind, std::size_t bits, std::size_t count) {
    SplitMix64 generator(large_row_seed(kind, bits));
    std::vector<BigInteger> starts;
    starts.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        starts.push_back(random_odd_number(generator, bits));
    }
    return starts;
}

/// The lowest 64 bits of a value. The search rows add these up as their checksum.
std::uint64_t lowest_word(const BigInteger& value) noexcept {
    return value.words().empty() ? 0 : value.words().front();
}

/// Throws DisagreementError for a large-number answer that cannot be right.
[[noreturn]] void report_large_number_defect(const std::string& description) {
    throw DisagreementError(description + " This is a defect in the library. Please report this message.");
}

/// Times is prime on a batch of large numbers. The checksum is the number of
/// inputs called prime.
Measurement measure_large_is_prime(const std::vector<BigInteger>& inputs, int passes) {
    return measure(inputs, passes, [](const BigInteger& n) { return as_count(prime_capacitor::is_prime(n)); });
}

/// Times next prime on a batch of large starting points with one pass, prints
/// the row, and checks that every result is above its start. The checksum is
/// the sum of the lowest 64 bits of the results, wrapped at 2^64.
void run_large_next_prime_row(std::size_t bits, const std::vector<BigInteger>& starts) {
    const std::string label = "Next prime, random starts";
    bool every_result_above = true;
    const Measurement measurement = measure(starts, 1, [&every_result_above](const BigInteger& n) {
        const BigInteger prime = prime_capacitor::next_prime(n);
        every_result_above = every_result_above && prime > n;
        return lowest_word(prime);
    });
    print_large_row(label, bits, starts.size(), measurement);
    if (!every_result_above) {
        report_large_number_defect("Next prime returned a value that is not above its start in the row \"" + label +
                                   "\" at " + std::to_string(bits) + " bits.");
    }
}

/// Times previous prime as run_large_next_prime_row does, and checks that
/// every result is below its start.
void run_large_previous_prime_row(std::size_t bits, const std::vector<BigInteger>& starts) {
    const std::string label = "Previous prime, random starts";
    bool every_result_below = true;
    const Measurement measurement = measure(starts, 1, [&every_result_below](const BigInteger& n) {
        const std::optional<BigInteger> prime = prime_capacitor::previous_prime(n);
        every_result_below = every_result_below && prime && *prime < n;
        return prime ? lowest_word(*prime) : 0;
    });
    print_large_row(label, bits, starts.size(), measurement);
    if (!every_result_below) {
        report_large_number_defect("Previous prime returned no value or a value that is not below its start in the "
                                   "row \"" +
                                   label + "\" at " + std::to_string(bits) + " bits.");
    }
}

/// The number of threads that all_processors asks for, worked out as the
/// library does: one for each processor that the system reports, at most
/// maximum_thread_count, and 1 when the system reports no count or the library
/// was built without thread support.
unsigned threads_for_all_processors() {
    if (!pc_threads_supported()) {
        return 1;
    }
    const unsigned reported = std::thread::hardware_concurrency();
    return reported == 0 ? 1 : std::min(reported, prime_capacitor::maximum_thread_count);
}

/// Writes a thread count with the right noun, such as "1 thread" or "4 threads".
std::string thread_text(unsigned count) {
    return std::to_string(count) + (count == 1 ? " thread" : " threads");
}

/// k * 2^exponent + 1, built from its 64-bit words. exponent must be at least 1.
BigInteger proth_number(std::uint64_t k, std::size_t exponent) {
    std::vector<std::uint64_t> words(exponent / 64 + 2, 0);
    const unsigned shift = static_cast<unsigned>(exponent % 64);
    words[exponent / 64] = k << shift;
    // A shift of 0 leaves no bits for the next word, and shifting by 64 is undefined.
    words[exponent / 64 + 1] = shift == 0 ? 0 : k >> (64 - shift);
    words[0] |= 1u;  // Bit 0 of k * 2^exponent is 0, so setting it adds 1.
    return BigInteger::from_words(std::move(words));
}

/// The value and label of one special-form row, such as "2^4423 - 1".
std::pair<BigInteger, std::string> special_form_value(const SpecialFormRow& row) {
    const std::string power = "2^" + std::to_string(row.exponent);
    if (row.sign < 0) {
        // The rows with sign -1 have k = 1, as special_form_rows_are_valid checks.
        return {BigInteger::power_of_two(row.exponent).minus(1), power + " - 1"};
    }
    return {proth_number(row.k, row.exponent), std::to_string(row.k) + " * " + power + " + 1"};
}

/// Times the proofs of the thread rows on one thread and on every processor,
/// and checks that each call returns prime.
void run_thread_proof_rows(bool quick) {
    const unsigned all_threads = threads_for_all_processors();
    for (const ThreadProofRow& row : thread_proof_rows) {
        if (quick && row.full_run_only) {
            continue;
        }
        const std::string name = "2^" + std::to_string(row.exponent) + " - " + std::to_string(row.offset);
        const std::vector<BigInteger> inputs{BigInteger::power_of_two(row.exponent).minus(row.offset)};
        for (const unsigned requested : {1u, prime_capacitor::all_processors}) {
            const unsigned used = requested == 1u ? 1u : all_threads;
            const std::string label =
                "Is prime, " + name + ", " + thread_text(used) + (requested == 1u ? "" : " (all)");
            const Measurement measurement = measure(inputs, 1, [requested](const BigInteger& n) {
                return as_count(prime_capacitor::is_prime(n, Mode::standard, requested));
            });
            print_large_row(label, row.exponent, inputs.size(), measurement);
            if (measurement.checksum != 1) {
                report_large_number_defect("Is prime called " + name + " composite with " + thread_text(used) +
                                           ", but it is prime.");
            }
        }
    }
}

/// Times the special-form rows with one call each and checks that each call
/// returns prime.
void run_special_form_rows(bool quick) {
    for (const SpecialFormRow& row : special_form_rows) {
        if (quick && row.full_run_only) {
            continue;
        }
        const auto [value, name] = special_form_value(row);
        const std::size_t bits = value.bit_length();
        const std::vector<BigInteger> inputs{value};
        const char* const form = row.sign < 0 ? "Mersenne" : "Proth";
        const Measurement measurement = measure_large_is_prime(inputs, 1);
        print_large_row("Is prime, " + name + " (a " + form + " prime)", bits, inputs.size(), measurement);
        if (measurement.checksum != 1) {
            report_large_number_defect("Is prime called " + name + " composite, but it is a known " + form +
                                       " prime.");
        }
    }
}

/// Times the large-number rows and prints their table.
void run_large_number_section(bool quick, const BatchSizes& sizes) {
    const auto count_for = [quick](const LargeRowSize& row) { return quick ? row.quick_count : row.full_count; };

    // ### Describe The Rows ###

    std::cout << "\nLarge numbers\n";
    std::cout << "Inputs of 2^64 and above use the bounded-base test below 768 bits and APR-CL from 768 to 4,096\n"
                 "bits, except Mersenne and Proth numbers, which use their own exact tests. Each composite row\n"
                 "is the best of "
              << sizes.library_passes << (sizes.library_passes == 1 ? " pass" : " passes")
              << ".\nThe other rows time a single pass, because proving a number prime takes milliseconds to seconds.\n"
                 "The rows that name a thread count spread the test over that many threads, and\n"
                 "the rows marked (all) ask for one thread for each processor. The other rows use one thread.\n"
                 "Checksum is the number of primes found for is prime, and the sum of the lowest 64 bits of\n"
                 "the results for the searches, wrapped at 2^64.\n";
    if (!pc_threads_supported()) {
        std::cout << "This library was built without thread support, so the rows marked (all) use one thread.\n";
    }
    if (quick) {
        std::cout << "This quick run times a single call for each prime and search row. It leaves out the 512-bit\n"
                     "primes and searches from random starts, the 1,024-bit proofs, and every Mersenne prime but\n"
                     "2^4423 - 1, so that the run stays short.\n";
    }
    std::cout << '\n';
    print_large_table_header();

    // ### Time Is Prime On Composites ###

    for (const LargeRowSize& row : large_composite_rows) {
        const std::size_t count = count_for(row);
        if (count == 0) {
            continue;
        }
        const std::string label = "Is prime, random odd composites";
        const std::vector<BigInteger> composites = random_odd_composites(row.bits, count);
        const Measurement measurement = measure_large_is_prime(composites, sizes.library_passes);
        print_large_row(label, row.bits, count, measurement);
        if (measurement.checksum != 0) {
            report_large_number_defect("Is prime called " + std::to_string(measurement.checksum) + " of the " +
                                       std::to_string(count) + " inputs in the row \"" + label + "\" at " +
                                       std::to_string(row.bits) +
                                       " bits prime, although it called each of them composite when the inputs "
                                       "were chosen.");
        }
    }

    // ### Time Is Prime On Primes ###

    for (const LargeRowSize& row : large_prime_rows) {
        const std::size_t count = count_for(row);
        if (count == 0) {
            continue;
        }
        // The primes are found before the timing starts.
        const std::string label = "Is prime, primes from random starts";
        std::vector<BigInteger> primes = random_starts(LargeRowKind::primes, row.bits, count);
        for (BigInteger& value : primes) {
            value = prime_capacitor::next_prime(value);
        }
        const Measurement measurement = measure_large_is_prime(primes, 1);
        print_large_row(label, row.bits, count, measurement);
        if (measurement.checksum != count) {
            report_large_number_defect("Is prime called " + std::to_string(count - measurement.checksum) + " of the " +
                                       std::to_string(count) + " inputs in the row \"" + label + "\" at " +
                                       std::to_string(row.bits) +
                                       " bits composite, although next prime returned each of them as prime.");
        }
    }

    // ### Time The Searches ###

    for (const LargeRowSize& row : large_search_rows) {
        if (count_for(row) != 0) {
            run_large_next_prime_row(row.bits, random_starts(LargeRowKind::searches, row.bits, count_for(row)));
        }
    }
    for (const LargeRowSize& row : large_search_rows) {
        if (count_for(row) != 0) {
            run_large_previous_prime_row(row.bits, random_starts(LargeRowKind::searches, row.bits, count_for(row)));
        }
    }

    // ### Time The Proofs With Threads ###

    run_thread_proof_rows(quick);

    // ### Time The Special Forms ###

    run_special_form_rows(quick);
}

// ### Primality Proofs ###

/// A composite number of one size of the proof section. It passes the strong
/// test to base 2, so it reaches the proofs instead of failing at once. Each
/// is a product p * (2p - 1), taken from data/test-vectors-proofs.csv, where
/// tools/generate-big-test-vectors.py builds it.
struct ProofComposite {
    std::size_t bits;
    const char* digits;
};

constexpr ProofComposite proof_composites[] = {
    {256,
     "64842435892198323063880992941025080628805660152286397459450439464963333856901"
    },
    {512,
     "890208273030164439016402097120236304656694160857525223965690641898214818442781021904351408920672"
     "9567030520459783040266548778584948333246259187584653646221"
    },
    {768,
     "153731023610290616957142724526933136484074246175562342811002494313843839645304971828599164489537"
     "450821207884985956864231232466234890992118705091750352073849028258847917374037402309409484344793"
     "9807411765387827768318629813277180243253"
    },
    {1024,
     "104812400646646199404437410937422125030230309150905254968065532619218155641590909573472175805499"
     "868460405218055402673453384408684578829735055609303930291219070111049513165672130109711778846307"
     "132547532586488524155213832972544664773386200696503506437524929789724696053037268413633156900064"
     "025234786967667246653"
    },
    {1536,
     "163367179742333130125909405782051931719397007633965451589357532672630544537579957485365248756742"
     "803168429492493211515354979472488466426595041584906181680567077409644444347405443984096511295117"
     "451435926916611712735584680690325882687868500252672396319586242720561463551491512284232309399254"
     "889571303477579687972360753003977489999116669513675411719046830790730078712879031853859103222426"
     "0737637317366894430795404103475168347224456121778270211101756872467128622676653"
    },
    {2048,
     "221520069422500315644392683420609515847757832932529139286660686370055953417905651341949566401496"
     "207093223725806758616601164249426822806549659213738084069037607063134041239836132201930490196346"
     "494972181931596969625075355935648407544455597993638605555626152252911603837184233010401049525042"
     "535473854529536662836298553629086842279048611943008415435143306943714405721806683327579267009683"
     "164010824322332889511721192439056314577510721455509823903279712572528424720693960121431609346921"
     "988665574474923488006583171453168119876982311992127890957935419910799273152925173618469545801577"
     "37823643733227802390702967100124888513181"
    }
};

/// The sizes of the proof section, in bits. The full run measures every size
/// up to --maximum-proof-bits, and --quick only the first two.
constexpr std::size_t proof_sizes[] = {256, 512, 768, 1024, 1536, 2048};
constexpr std::size_t quick_proof_size_count = 2;

/// Up to this size each time is the best of proof_repeats runs; above it one
/// run is timed, because one run takes seconds to minutes.
constexpr std::size_t proof_repeat_maximum_bits = 1024;
constexpr int proof_repeats = 3;

/// The number of primes from random starts at each size, after the prime
/// below 2^bits.
constexpr std::size_t proof_random_prime_count = 3;

/// The odd primes below 1,000 that the candidate search divides by.
std::vector<std::uint64_t> small_odd_primes() {
    std::vector<std::uint64_t> primes;
    for (std::uint64_t value = 3; value < 1000; value += 2) {
        if (prime_capacitor::is_prime(value)) {
            primes.push_back(value);
        }
    }
    return primes;
}

/// The first odd number from start, upward or downward, that has no prime
/// factor below 1,000 and passes the Fermat test to base 2. The proofs that
/// the section times then decide it; it is a prime in every measured case,
/// and the section checks that every method agrees. Searching this way takes
/// a fraction of a second, where a proven next_prime would take as long as
/// the proofs being timed.
BigInteger proof_candidate(BigInteger start, bool upward) {
    static const std::vector<std::uint64_t> divisors = small_odd_primes();
    if (start.is_even()) {
        start = upward ? start.plus(1) : start.minus(1);
    }
    for (;;) {
        bool has_small_factor = false;
        for (const std::uint64_t divisor : divisors) {
            if (start.modulo(BigInteger(divisor)).bit_length() == 0) {
                has_small_factor = true;
                break;
            }
        }
        if (!has_small_factor &&
            prime_capacitor::power_modulo(BigInteger(2), start.minus(1), start) == BigInteger(1)) {
            return start;
        }
        start = upward ? start.plus(2) : start.minus(2);
    }
}

/// The best time of repeats calls of operation, in nanoseconds, and the result
/// of the last call.
template <typename Result, typename Operation>
std::pair<double, Result> best_time(int repeats, Operation operation) {
    double best = std::numeric_limits<double>::infinity();
    Result result{};
    for (int repeat = 0; repeat < repeats; ++repeat) {
        const Clock::time_point start = Clock::now();
        result = operation();
        const Clock::time_point end = Clock::now();
        best = std::min(best, std::chrono::duration<double, std::nano>(end - start).count());
    }
    return {best, result};
}

const char* proof_result_text(prime_capacitor::ProofResult result) noexcept {
    switch (result) {
    case prime_capacitor::ProofResult::prime:
        return "prime";
    case prime_capacitor::ProofResult::composite:
        return "composite";
    case prime_capacitor::ProofResult::unknown:
        break;
    }
    return "unknown";
}

/// The number of step lines in a certificate.
std::size_t certificate_step_count(const std::string& certificate) {
    std::size_t count = 0;
    for (std::size_t place = certificate.find("\nstep "); place != std::string::npos;
         place = certificate.find("\nstep ", place + 1)) {
        ++count;
    }
    return count;
}

/// The times of one input of the proof section, in nanoseconds.
struct ProofTimes {
    double bounded_base = 0.0;
    double apr_cl = 0.0;
    double ecpp = 0.0;
    double check = 0.0;  // 0 when ECPP gave no certificate.
    bool ecpp_proved = false;
};

constexpr int proof_label_width = 26;
constexpr int proof_column_width = 18;
constexpr int proof_count_width = 8;
constexpr int proof_bytes_width = 10;

void print_proof_table_header(const char* first_column) {
    std::cout << std::left << std::setw(proof_label_width) << first_column << std::right << std::setw(bits_width)
              << "Bits" << std::setw(proof_column_width) << "Bounded-base" << std::setw(proof_column_width)
              << "APR-CL" << std::setw(proof_column_width) << "ECPP" << std::setw(proof_column_width) << "ECPP result"
              << std::setw(proof_count_width) << "Steps" << std::setw(proof_bytes_width) << "Bytes"
              << std::setw(proof_column_width) << "Check" << '\n';
    std::cout << std::string(static_cast<std::size_t>(proof_label_width + bits_width + 5 * proof_column_width +
                                                      proof_count_width + proof_bytes_width),
                             '-')
              << '\n';
}

/// Times the three methods and the certificate check on one input, prints its
/// row, and checks that APR-CL, ECPP and the bounded-base test agree. ECPP may
/// answer unknown; it must never contradict the others.
ProofTimes run_proof_row(const std::string& label, const BigInteger& n, unsigned thread_count, int repeats) {
    ProofTimes times;
    const std::pair<double, bool> bounded_run =
        best_time<bool>(repeats, [&] { return prime_capacitor::is_prime_bounded_base(n, thread_count); });
    times.bounded_base = bounded_run.first;
    const bool bounded_answer = bounded_run.second;
    const std::pair<double, prime_capacitor::ProofResult> apr_cl_run = best_time<prime_capacitor::ProofResult>(
        repeats, [&] { return prime_capacitor::prove_prime_apr_cl(n, thread_count); });
    times.apr_cl = apr_cl_run.first;
    const prime_capacitor::ProofResult apr_cl_answer = apr_cl_run.second;
    prime_capacitor::EcppOptions options;
    options.thread_count = thread_count;
    const std::pair<double, prime_capacitor::EcppProof> ecpp_run = best_time<prime_capacitor::EcppProof>(
        repeats, [&] { return prime_capacitor::prove_prime_ecpp(n, options); });
    times.ecpp = ecpp_run.first;
    const prime_capacitor::EcppProof& proof = ecpp_run.second;

    const prime_capacitor::ProofResult expected =
        bounded_answer ? prime_capacitor::ProofResult::prime : prime_capacitor::ProofResult::composite;
    if (apr_cl_answer != expected ||
        (proof.result != expected && proof.result != prime_capacitor::ProofResult::unknown)) {
        report_large_number_defect("The bounded-base test, APR-CL and ECPP disagree about the " +
                                   std::to_string(n.bit_length()) + "-bit input \"" + label + "\".");
    }

    std::string steps = "-";
    std::string bytes = "-";
    std::string check = "-";
    if (proof.result == prime_capacitor::ProofResult::prime) {
        const std::pair<double, bool> check_run = best_time<bool>(
            repeats, [&] { return prime_capacitor::check_primality_certificate(proof.certificate, n).valid; });
        const double check_time = check_run.first;
        if (!check_run.second) {
            report_large_number_defect("The checker rejected the certificate of the " +
                                       std::to_string(n.bit_length()) + "-bit input \"" + label + "\".");
        }
        times.check = check_time;
        times.ecpp_proved = true;
        steps = std::to_string(certificate_step_count(proof.certificate));
        bytes = std::to_string(proof.certificate.size());
        check = format_duration(check_time);
    }
    std::cout << std::left << std::setw(proof_label_width) << label << std::right << std::setw(bits_width)
              << n.bit_length() << std::setw(proof_column_width) << format_duration(times.bounded_base)
              << std::setw(proof_column_width) << format_duration(times.apr_cl) << std::setw(proof_column_width)
              << format_duration(times.ecpp) << std::setw(proof_column_width) << proof_result_text(proof.result)
              << std::setw(proof_count_width) << steps << std::setw(proof_bytes_width) << bytes
              << std::setw(proof_column_width) << check << std::endl;
    return times;
}

/// The inputs of one size: the largest prime below 2^bits, primes from
/// seeded random starts, and the composite that passes base 2.
std::vector<std::pair<std::string, BigInteger>> proof_inputs(std::size_t bits, std::size_t random_count) {
    std::vector<std::pair<std::string, BigInteger>> inputs;
    inputs.emplace_back("Prime below 2^" + std::to_string(bits),
                        proof_candidate(BigInteger::power_of_two(bits).minus(1), false));
    SplitMix64 generator(input_seed ^ 0x50524F4F46u ^ static_cast<std::uint64_t>(bits));
    while (inputs.size() < 1 + random_count) {
        const BigInteger prime = proof_candidate(random_odd_number(generator, bits), true);
        if (prime.bit_length() == bits) {
            inputs.emplace_back("Prime from random start " + std::to_string(inputs.size()), prime);
        }
    }
    for (const ProofComposite& composite : proof_composites) {
        if (composite.bits == bits) {
            inputs.emplace_back("Composite, passes base 2", BigInteger::from_decimal(composite.digits, bits));
        }
    }
    return inputs;
}

/// Times the bounded-base test, APR-CL, ECPP and the certificate check on
/// primes and on a composite number of each size, on one thread and on every
/// processor, and prints the mean times of the primes and their ratios.
void run_proof_section(bool quick, std::size_t maximum_proof_bits) {
    if (maximum_proof_bits < proof_sizes[0]) {
        return;
    }
    const unsigned all_threads = threads_for_all_processors();
    std::cout << "\nPrimality proofs\n";
    std::cout << "Each input is timed with the bounded-base test (is_prime_bounded_base), APR-CL\n"
                 "(prove_prime_apr_cl), and ECPP (prove_prime_ecpp, which includes the check of its own\n"
                 "certificate). Check is a second check of that certificate with check_primality_certificate,\n"
                 "Steps the number of steps of the certificate, and Bytes its size. Up to "
              << proof_repeat_maximum_bits << " bits each time is the\nbest of " << proof_repeats
              << " runs; above it one run is timed. The composite input of each size passes the strong\n"
                 "test to base 2, so it reaches the proofs.\n";
    if (quick) {
        std::cout << "This quick run times one prime and the composite number at 256 and 512 bits, once\n"
                     "each, on one thread.\n";
    }

    for (const unsigned thread_count : {1u, prime_capacitor::all_processors}) {
        if (quick && thread_count != 1u) {
            break;
        }
        const unsigned used = thread_count == 1u ? 1u : all_threads;
        std::cout << '\n' << "On " << thread_text(used) << (thread_count == 1u ? "" : " (all processors)") << ":\n";
        print_proof_table_header("Input");
        std::vector<std::string> summaries;
        std::size_t size_index = 0;
        for (const std::size_t bits : proof_sizes) {
            if (bits > maximum_proof_bits || (quick && size_index >= quick_proof_size_count)) {
                break;
            }
            ++size_index;
            const int repeats = quick || bits > proof_repeat_maximum_bits ? 1 : proof_repeats;
            // The ECPP mean and ratio count only the primes that ECPP proved.
            ProofTimes sum;
            double bounded_base_of_proved = 0.0;
            std::size_t prime_count = 0;
            std::size_t proved_count = 0;
            for (const auto& [label, n] : proof_inputs(bits, quick ? 0 : proof_random_prime_count)) {
                const ProofTimes times = run_proof_row(label, n, thread_count, repeats);
                if (label.rfind("Prime", 0) == 0) {
                    sum.bounded_base += times.bounded_base;
                    sum.apr_cl += times.apr_cl;
                    ++prime_count;
                    if (times.ecpp_proved) {
                        sum.ecpp += times.ecpp;
                        bounded_base_of_proved += times.bounded_base;
                        ++proved_count;
                    }
                }
            }
            const double count = static_cast<double>(prime_count);
            std::ostringstream summary;
            summary << std::fixed << std::setprecision(1) << "  " << bits << " bits: bounded-base "
                    << format_duration(sum.bounded_base / count) << ", APR-CL " << format_duration(sum.apr_cl / count)
                    << " (bounded-base / APR-CL " << sum.bounded_base / sum.apr_cl << "); ECPP proved "
                    << proved_count << " of " << prime_count;
            if (proved_count != 0) {
                summary << ", mean " << format_duration(sum.ecpp / static_cast<double>(proved_count))
                        << " (bounded-base / ECPP " << bounded_base_of_proved / sum.ecpp << ")";
            }
            summary << '.';
            summaries.push_back(summary.str());
        }
        std::cout << "Mean times of the primes:\n";
        for (const std::string& summary : summaries) {
            std::cout << summary << '\n';
        }
    }
    std::cout << "\nAPR-CL and ECPP agreed with the bounded-base test on every proof input, and every\n"
                 "certificate passed the second check.\n";
}

// ### Prime Counts ###

/// 10^exponent, for exponent up to 19.
std::uint64_t power_of_ten(unsigned exponent) noexcept {
    std::uint64_t value = 1;
    for (unsigned step = 0; step < exponent; ++step) {
        value *= 10;
    }
    return value;
}

/// Writes a number of bytes with a decimal unit, such as "80 kB" or "8.0 MB".
std::string format_bytes(std::uint64_t bytes) {
    struct Unit {
        double bytes;
        const char* name;
    };
    constexpr Unit units[] = {{1.0e9, "GB"}, {1.0e6, "MB"}, {1.0e3, "kB"}, {1.0, "bytes"}};
    Unit unit = units[3];
    for (const Unit& candidate : units) {
        if (static_cast<double>(bytes) >= candidate.bytes) {
            unit = candidate;
            break;
        }
    }
    const double value = static_cast<double>(bytes) / unit.bytes;
    std::ostringstream text;
    text << std::fixed << std::setprecision(value < 10.0 ? 1 : 0) << value << ' ' << unit.name;
    return text.str();
}

/// The time of one call of operation in nanoseconds, and its result.
template <typename Operation>
std::pair<double, std::uint64_t> time_one_call(Operation operation) {
    const Clock::time_point start = Clock::now();
    const std::uint64_t result = operation();
    const double nanoseconds = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
    return {nanoseconds, result};
}

void print_count_table_header() {
    std::cout << std::left << std::setw(count_label_width) << "Operation" << std::right << std::setw(duration_width)
              << "Time per call" << std::setw(count_result_width) << "Result" << '\n';
    std::cout << std::string(static_cast<std::size_t>(count_label_width + duration_width + count_result_width), '-')
              << '\n';
}

void print_count_row(const std::string& label, double nanoseconds, std::uint64_t result) {
    std::cout << std::left << std::setw(count_label_width) << label << std::right << std::setw(duration_width)
              << format_duration(nanoseconds) << std::setw(count_result_width) << result
              << std::endl;  // Flushed so that each row appears as soon as it is measured.
}

/// Throws DisagreementError when a prime-count result differs from the answer
/// it must have.
void check_count_result(const std::string& label, std::uint64_t result, std::uint64_t expected,
                        const std::string& source) {
    if (result != expected) {
        throw DisagreementError("The row \"" + label + "\" gave " + std::to_string(result) + ", but " + source +
                                " gives " + std::to_string(expected) +
                                ". This is a defect in the library. Please report this message.");
    }
}

/// The number of primes from low to high, both included, found by calling
/// is_prime on every integer. The loop stops at high, so high may be 2^64 - 1.
std::uint64_t count_by_is_prime(std::uint64_t low, std::uint64_t high) {
    std::uint64_t count = 0;
    for (std::uint64_t n = low;; ++n) {
        count += as_count(prime_capacitor::is_prime(n));
        if (n == high) {
            return count;
        }
    }
}

/// Times one range count and prints its row. When check_with_is_prime is
/// true, the result is also compared with is_prime on every integer of the
/// range, outside the timing.
void run_range_count_row(const std::string& label, std::uint64_t low, std::uint64_t high, bool check_with_is_prime) {
    const std::pair<double, std::uint64_t> timed =
        time_one_call([low, high] { return prime_capacitor::count_primes_between(low, high); });
    print_count_row(label, timed.first, timed.second);
    if (check_with_is_prime) {
        check_count_result(label, timed.second, count_by_is_prime(low, high), "is_prime on every integer of the range");
    }
}

/// Times count_primes, count_primes_between, and nth_prime with one call each,
/// and prints a table that compares the time of a range count with the memory
/// that a list of stored prime counts needs.
void run_prime_count_section(bool quick) {
    // ### Describe The Rows ###

    std::cout << "\nPrime counts\n";
    std::cout << "Each row times a single call. Result is the count or the prime that the call returned.\n"
                 "The rows for count_primes and nth_prime are checked against published values, and the\n"
                 "ranges of 10^6 numbers against is_prime on every number in them.\n";
    if (quick) {
        std::cout << "This quick run leaves out count_primes at 10^13, nth_prime at 10^11, the range of 10^9\n"
                     "numbers, and the range near 2^64, because each of them takes a second or more.\n";
    }
    std::cout << '\n';
    print_count_table_header();

    // ### Time count_primes ###

    for (const PublishedPrimeCountRow& row : prime_count_rows) {
        if (quick && row.full_run_only) {
            continue;
        }
        const std::uint64_t x = power_of_ten(row.exponent);
        const std::string label = "count_primes(10^" + std::to_string(row.exponent) + ")";
        const std::pair<double, std::uint64_t> timed = time_one_call([x] { return prime_capacitor::count_primes(x); });
        print_count_row(label, timed.first, timed.second);
        check_count_result(label, timed.second, row.answer, "the published table");
    }

    // ### Time count_primes_between ###

    run_range_count_row("count_primes_between, 10^6 numbers from 10^12", range_count_start,
                        range_count_start + one_million - 1, true);
    if (!quick) {
        run_range_count_row("count_primes_between, 10^9 numbers from 10^12", range_count_start,
                            range_count_start + one_billion - 1, false);
        run_range_count_row("count_primes_between, last 10^6 numbers below 2^64",
                            std::numeric_limits<std::uint64_t>::max() - one_million + 1,
                            std::numeric_limits<std::uint64_t>::max(), true);
    }

    // ### Time nth_prime ###

    for (const PublishedPrimeCountRow& row : nth_prime_rows) {
        if (quick && row.full_run_only) {
            continue;
        }
        const std::uint64_t n = power_of_ten(row.exponent);
        const std::string label = "nth_prime(10^" + std::to_string(row.exponent) + ")";
        const std::pair<double, std::uint64_t> timed = time_one_call([n] { return prime_capacitor::nth_prime(n); });
        print_count_row(label, timed.first, timed.second);
        check_count_result(label, timed.second, row.answer, "the published table");
    }

    // ### Compare Range Counts With Stored Counts ###

    const int passes = quick ? spacing_quick_passes : spacing_full_passes;
    std::cout << "\nSpacing of stored prime counts\n";
    std::cout << "A list of the prime counts at every multiple of a block length answers count_primes for any\n"
                 "x up to 10^12 with one stored count and one range count of at most one block. Storage is\n"
                 "the size of that list at "
              << bytes_per_stored_count << " bytes per count. Time is "
              << (passes == 1 ? std::string("one call") : "the best of " + std::to_string(passes) + " calls")
              << " of\ncount_primes_between on one block that starts at 10^12.\n\n";
    std::cout << std::left << std::setw(spacing_column_width) << "Block length" << std::right
              << std::setw(spacing_column_width) << "Counts stored" << std::setw(spacing_column_width) << "Storage"
              << std::setw(spacing_column_width) << "Time per block" << '\n';
    std::cout << std::string(static_cast<std::size_t>(4 * spacing_column_width), '-') << '\n';
    for (const unsigned exponent : spacing_block_exponents) {
        const std::uint64_t block_length = power_of_ten(exponent);
        const std::uint64_t stored_counts = range_count_start / block_length;
        double best_nanoseconds = std::numeric_limits<double>::infinity();
        for (int pass = 0; pass < passes; ++pass) {
            const std::pair<double, std::uint64_t> timed = time_one_call([block_length] {
                return prime_capacitor::count_primes_between(range_count_start, range_count_start + block_length - 1);
            });
            best_nanoseconds = std::min(best_nanoseconds, timed.first);
        }
        std::cout << std::left << std::setw(spacing_column_width) << ("10^" + std::to_string(exponent)) << std::right
                  << std::setw(spacing_column_width) << stored_counts << std::setw(spacing_column_width)
                  << format_bytes(stored_counts * bytes_per_stored_count) << std::setw(spacing_column_width)
                  << format_duration(best_nanoseconds) << std::endl;
    }
}

// ### Factoring And Helpers ###

/// The sum of the exponents of a factorization: the number of prime factors
/// counted with multiplicity. It serves as a checksum for the factoring rows.
std::uint64_t exponent_sum(const std::vector<prime_capacitor::PrimeFactor>& factors) noexcept {
    std::uint64_t sum = 0;
    for (const prime_capacitor::PrimeFactor& found : factors) {
        sum += found.exponent;
    }
    return sum;
}

/// Times factor on every number from first to last and then factor_range on
/// the same numbers, prints the time per number for each, and checks that
/// both give the same checksum.
void run_factor_rows(const std::string& description, std::uint64_t first, std::uint64_t last) {
    const double numbers = static_cast<double>(last - first + 1);
    const std::pair<double, std::uint64_t> single = time_one_call([first, last] {
        std::uint64_t checksum = 0;
        for (std::uint64_t n = first;; ++n) {
            checksum += exponent_sum(prime_capacitor::factor(n));
            if (n == last) {
                break;
            }
        }
        return checksum;
    });
    print_count_row("factor, " + description, single.first / numbers, single.second);
    const std::pair<double, std::uint64_t> range = time_one_call([first, last] {
        std::uint64_t checksum = 0;
        prime_capacitor::factor_range(first, last, [&checksum](std::uint64_t, const auto& factors) {
            checksum += exponent_sum(factors);
            return true;
        });
        return checksum;
    });
    const std::string range_label = "factor_range, " + description;
    print_count_row(range_label, range.first / numbers, range.second);
    check_count_result(range_label, range.second, single.second, "factor on the same numbers");
}

/// The helper rows show the sum of their answers modulo this number, which
/// keeps the column narrow.
constexpr std::uint64_t helper_checksum_modulus = 1000000;

/// Times an operation over a list of inputs and prints the time per input.
/// The result column is the last six digits of the sum of the results.
template <typename Operation>
void run_helper_row(const std::string& label, const std::vector<std::uint64_t>& inputs, Operation operation) {
    const std::pair<double, std::uint64_t> timed = time_one_call([&inputs, &operation] {
        std::uint64_t checksum = 0;
        for (const std::uint64_t input : inputs) {
            checksum = (checksum + operation(input) % helper_checksum_modulus) % helper_checksum_modulus;
        }
        return checksum;
    });
    print_count_row(label, timed.first / static_cast<double>(inputs.size()), timed.second);
}

void run_factoring_section(bool quick) {
    // ### Describe The Rows ###

    std::cout << "\nFactoring and helpers modulo a prime\n";
    std::cout << "Each row gives the average time per number. Result is a checksum: the number of prime\n"
                 "factors counted with multiplicity for the factoring rows, and the last six digits of the\n"
                 "sum of the answers for the others. Each factor_range row must give the same checksum as\n"
                 "the factor row above it.\n\n";
    print_count_table_header();

    // ### Time factor And factor_range ###

    const std::uint64_t range_length = quick ? 10000 : 100000;
    const std::uint64_t ten_to_12 = 1000000000000u;
    run_factor_rows(std::to_string(range_length) + " numbers from 10^12", ten_to_12 + 1, ten_to_12 + range_length);
    const std::uint64_t high_length = quick ? 1000 : 10000;
    const std::uint64_t two_to_63 = std::uint64_t{1} << 63;
    run_factor_rows(std::to_string(high_length) + " numbers from 2^63", two_to_63, two_to_63 + high_length - 1);

    SplitMix64 generator(input_seed);
    std::vector<std::uint64_t> hard_products;
    for (int index = 0; index < (quick ? 4 : 40); ++index) {
        const std::uint64_t p = *prime_capacitor::previous_prime((generator.next() >> 32) | (std::uint64_t{1} << 31));
        const std::uint64_t q = *prime_capacitor::previous_prime((generator.next() >> 32) | (std::uint64_t{1} << 31));
        hard_products.push_back(p * q);
    }
    run_helper_row("factor, products of two primes near 2^32", hard_products,
                   [](std::uint64_t n) { return exponent_sum(prime_capacitor::factor(n)); });

    // ### Time The Helpers ###

    std::vector<std::uint64_t> large_primes;
    for (int index = 0; index < (quick ? 100 : 2000); ++index) {
        large_primes.push_back(*prime_capacitor::previous_prime(generator.next()));
    }
    run_helper_row("smallest_nonresidue, 64-bit primes", large_primes,
                   [](std::uint64_t p) { return prime_capacitor::smallest_nonresidue(p); });
    run_helper_row("sqrt_mod_prime(2, p), 64-bit primes", large_primes,
                   [](std::uint64_t p) { return prime_capacitor::sqrt_mod_prime(2, p).value_or(0); });
    run_helper_row("kth_root_mod_prime(2, 6, p), 64-bit primes", large_primes,
                   [](std::uint64_t p) { return prime_capacitor::kth_root_mod_prime(2, 6, p).value_or(0); });
    run_helper_row("primitive_root, 64-bit primes", large_primes,
                   [](std::uint64_t p) { return prime_capacitor::primitive_root(p); });
    run_helper_row("two_squares, 64-bit primes", large_primes, [](std::uint64_t p) {
        const auto found = prime_capacitor::two_squares(p);
        return found ? found->first : 0;
    });
    std::vector<std::uint64_t> random_values;
    for (int index = 0; index < (quick ? 100 : 2000); ++index) {
        random_values.push_back(generator.next());
    }
    run_helper_row("four_squares, random 64-bit numbers", random_values,
                   [](std::uint64_t n) { return prime_capacitor::four_squares(n)[0]; });
    run_helper_row("prime_count_bounds, random 64-bit numbers", random_values,
                   [](std::uint64_t x) { return prime_capacitor::prime_count_bounds(x).upper; });
    run_helper_row("nth_prime_bounds, random positions", random_values, [](std::uint64_t n) {
        return prime_capacitor::nth_prime_bounds(1 + n % prime_capacitor::primes_below_2_to_64).upper;
    });
}

/// A pseudo-random odd BigInteger with exactly bits bits.
BigInteger random_big_odd(SplitMix64& generator, std::size_t bits) {
    std::vector<std::uint64_t> words((bits + 63) / 64);
    for (std::uint64_t& word : words) {
        word = generator.next();
    }
    const std::size_t top_bits = bits - 64 * (words.size() - 1);
    if (top_bits < 64) {
        words.back() &= (std::uint64_t{1} << top_bits) - 1;
    }
    words.back() |= std::uint64_t{1} << (top_bits - 1);
    words.front() |= 1u;
    return BigInteger::from_words(words);
}

/// Times repetitions calls of operation and prints the time per call. The
/// result column is the last result.
template <typename Operation>
void run_repeated_row(const std::string& label, int repetitions, Operation operation) {
    const std::pair<double, std::uint64_t> timed = time_one_call([repetitions, &operation] {
        std::uint64_t result = 0;
        for (int repetition = 0; repetition < repetitions; ++repetition) {
            result = operation();
        }
        return result;
    });
    print_count_row(label, timed.first / repetitions, timed.second);
}

void run_large_factoring_section(bool quick) {
    // ### Describe The Rows ###

    std::cout << "\nArithmetic and factoring of large numbers\n";
    std::cout << "Each row gives the time per call. The arithmetic rows and factor_with_bound use random\n"
                 "odd inputs, except the even modulus, which is a random odd number times 8. The curve\n"
                 "rows use a product of two random 256-bit primes, and the factor rows the numbers named.\n"
                 "Result is the bit length of the answer for the arithmetic rows, the number of factors or\n"
                 "parts found for factor_with_bound and factor, the exponent found for the perfect power,\n"
                 "1 if the curve found a factor and 0 if not, and 1 once the SmallPrimeProducts tree is\n"
                 "built.\n\n";
    print_count_table_header();

    // ### Time The Arithmetic ###

    SplitMix64 generator(input_seed);
    const int repetitions = quick ? 10 : 200;
    const BigInteger a = random_big_odd(generator, 4096);
    const BigInteger b = random_big_odd(generator, 4096);
    const BigInteger c = random_big_odd(generator, 2048);
    run_repeated_row("product, 4,096 by 4,096 bits", repetitions, [&] { return (a * b).bit_length(); });
    const BigInteger product = a * b;
    run_repeated_row("quotient, 8,192 by 4,096 bits", repetitions, [&] { return (product / b).bit_length(); });
    run_repeated_row("gcd, 4,096 and 2,048 bits", repetitions,
                     [&] { return prime_capacitor::gcd(a, c).bit_length(); });
    run_repeated_row("integer_square_root, 8,192 bits", repetitions,
                     [&] { return prime_capacitor::integer_square_root(product).bit_length(); });

    // ### Time The Factoring ###

    const BigInteger n1024 = random_big_odd(generator, 1024);
    run_repeated_row("factor_with_bound, 1,024 bits, bound 2^20", quick ? 2 : 20, [&] {
        return prime_capacitor::factor_with_bound(n1024, std::uint64_t{1} << 20).factors.size();
    });
    run_repeated_row("SmallPrimeProducts, building for bound 2^20", quick ? 1 : 5, [] {
        return prime_capacitor::SmallPrimeProducts(std::uint64_t{1} << 20).bound() > 0 ? 1u : 0u;
    });
    // A product of two 256-bit primes, so that no curve finds a factor and
    // each call runs both stages in full.
    const BigInteger n512 = prime_capacitor::next_prime(random_big_odd(generator, 256)) *
                            prime_capacitor::next_prime(random_big_odd(generator, 256));
    run_repeated_row("find_factor_ecm, one curve, B1 11,000, 512 bits", quick ? 1 : 5, [&] {
        return prime_capacitor::find_factor_ecm(n512, 11000, 1900000, 1, 6) ? 1u : 0u;
    });
    if (!quick) {
        run_repeated_row("factor, 2^256 - 1", 1,
                         [] { return prime_capacitor::factor(BigInteger::power_of_two(256) - 1).size(); });
        run_repeated_row("factor, 2^128 + 1", 1,
                         [] { return prime_capacitor::factor(BigInteger::power_of_two(128) + 1).size(); });
    }

    // ### Time The Paths For Numbers Near The Capacity ###

    // These inputs are drawn after every input above, so the rows above get
    // the same inputs whatever rows follow them.
    const BigInteger huge = random_big_odd(generator, 2097151);
    const BigInteger half_huge = random_big_odd(generator, 1048576);
    run_repeated_row("quotient, 2,097,151 by 1,048,576 bits", quick ? 1 : 5,
                     [&] { return (huge / half_huge).bit_length(); });
    const BigInteger odd_modulus = random_big_odd(generator, 131072);
    const BigInteger even_modulus = random_big_odd(generator, 131069) << 3;
    const BigInteger base = random_big_odd(generator, 131000);
    const BigInteger exponent_64_bits(0xFFFFFFFFFFFFFFC5u);
    run_repeated_row("power_modulo, 64-bit exponent, odd 131,072 bits", quick ? 1 : 3, [&] {
        return prime_capacitor::power_modulo(base, exponent_64_bits, odd_modulus).bit_length();
    });
    run_repeated_row("power_modulo, 64-bit exponent, even 131,072 bits", quick ? 1 : 3, [&] {
        return prime_capacitor::power_modulo(base, exponent_64_bits, even_modulus).bit_length();
    });
    run_repeated_row("inverse_modulo, odd modulus of 131,072 bits", quick ? 1 : 5, [&] {
        return prime_capacitor::inverse_modulo(base, odd_modulus).value_or(BigInteger(0)).bit_length();
    });
    // (2^127 - 1)^1033 has 131,191 bits, so factor finds its root with the
    // perfect-power check that covers every size up to the capacity.
    BigInteger mersenne_power(1);
    for (int factor_count = 0; factor_count < 1033; ++factor_count) {
        mersenne_power = mersenne_power * (BigInteger::power_of_two(127) - 1);
    }
    run_repeated_row("factor, (2^127 - 1)^1033, 131,191 bits", 1,
                     [&] { return prime_capacitor::factor(mersenne_power).front().exponent; });
    if (!quick) {
        // The bounds of the 30-digit row of the GMP-ECM table, whose second
        // stage uses the polynomial arithmetic.
        run_repeated_row("find_factor_ecm, one curve, B1 250,000, 512 bits", 1, [&] {
            return prime_capacitor::find_factor_ecm(n512, 250000, 130000000, 1, 6) ? 1u : 0u;
        });
    }
}

int run(const Options& options) {
    const BatchSizes& sizes = options.quick ? quick_batch_sizes : full_batch_sizes;

    // ### Describe The Build ###

    std::cout << "Prime Capacitor benchmark\n";
    std::cout << "Library version: " << pc_version_string() << '\n';
    std::cout << "Compiler: " << compiler_description() << '\n';
    std::cout << "Portable multiplication forced: " << (portable_multiplication_is_forced() ? "yes" : "no") << '\n';
    std::cout << "Textbook multiplication: " << textbook_multiplication_name << '\n';
    std::cout << "Batch sizes: " << (options.quick ? "quick (timings are too noisy to quote)" : "full") << '\n';
    std::cout << "Each time is the best of " << sizes.library_passes << " passes for the library and of "
              << sizes.textbook_passes << (sizes.textbook_passes == 1 ? " pass" : " passes")
              << " for the textbook test, in nanoseconds (ns) per call.\n";
    std::cout << "Ratio is the textbook time divided by the library time. Checksum is the number of\n"
                 "primes found for is prime, and the sum of the results for the searches.\n\n";

    // ### Run The Rows ###

    run_main_rows(sizes);
    run_large_number_section(options.quick, sizes);
    run_prime_count_section(options.quick);
    run_factoring_section(options.quick);
    run_large_factoring_section(options.quick);
    run_proof_section(options.quick, options.maximum_proof_bits);
    if (options.table_limit) {
        run_table_section(*options.table_limit, sizes);
    }

    std::cout << "\nThe library and the textbook test agreed on every is prime input.\n";
    std::cout << "Every large composite was called composite, every large prime was called prime, and every\n"
                 "search result was on the correct side of its start.\n";
    std::cout << "Every prime count and n-th prime matched its published value or is_prime.\n";
    std::cout << "Every factor_range row gave the same checksum as factor on the same numbers.\n";
    std::cout << "Times vary with the processor and with the other work the computer is doing.\n";
    return exit_success;
}

} // namespace

int main(int argument_count, char** arguments) {
    // ### Read The Command Line ###

    Options options;
    try {
        options = parse_options(argument_count, arguments);
    } catch (const UsageError& error) {
        std::cerr << error.what() << '\n';
        return exit_usage_error;
    }
    if (options.show_help) {
        print_help();
        return exit_success;
    }

    // ### Run The Benchmark ###

    try {
        return run(options);
    } catch (const DisagreementError& error) {
        std::cerr << error.what() << '\n';
    } catch (const std::bad_alloc&) {
        std::cerr << "The computer does not have enough free memory for this run. "
                     "Use a smaller --table-limit, or close other programs and try again.\n";
    } catch (const std::length_error& error) {
        std::cerr << error.what() << '\n';
    } catch (const prime_capacitor::InternalError& error) {
        std::cerr << error.what() << '\n';
    } catch (const std::exception& error) {
        std::cerr << "The benchmark stopped because of an unexpected error: " << error.what()
                  << " Please report this message.\n";
    }
    return exit_failure;
}
