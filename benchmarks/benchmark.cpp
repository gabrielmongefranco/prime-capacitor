/*
This file is part of Prime Capacitor
benchmark.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Benchmark program. It times is prime, next prime, and previous prime on
         fixed batches of inputs, compares is prime with a textbook test, and
         prints the timing table that the documentation quotes.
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

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <iostream>
#include <limits>
#include <new>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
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
template <typename Operation>
Measurement measure(const std::vector<std::uint64_t>& inputs, int passes, Operation operation) {
    Measurement measurement;
    measurement.best_nanoseconds_per_call = std::numeric_limits<double>::infinity();
    for (int pass = 0; pass < passes; ++pass) {
        std::uint64_t sum = 0;
        const Clock::time_point start = Clock::now();
        for (const std::uint64_t input : inputs) {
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
                 "Usage: prime-capacitor-benchmark [--quick] [--table-limit N] [--help]\n"
                 "\n"
                 "Options:\n"
                 "  --quick          Use small batches. The run takes about a second, and its\n"
                 "                   timings are too noisy to quote.\n"
                 "  --table-limit N  Also build a larger prime table for the integers below N and\n"
                 "                   time it. N is a whole number from 1 to "
              << prime_capacitor::maximum_table_limit
              << ".\n"
                 "                   The table uses one byte of memory for every 30 integers, which\n"
                 "                   is about 143 MB for N = 4294967296.\n"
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
    if (options.table_limit) {
        run_table_section(*options.table_limit, sizes);
    }

    std::cout << "\nThe library and the textbook test agreed on every is prime input.\n";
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
