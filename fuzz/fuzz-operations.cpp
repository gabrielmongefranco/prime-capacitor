/*
This file is part of Prime Capacitor
fuzz-operations.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Fuzz target that checks the three operations, the C interface, and a
         small prime table against each other on arbitrary input bytes. It can
         also be built as a program that makes its own pseudo-random inputs.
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

#include "prime-capacitor/prime-capacitor.hpp"

#include <cerrno>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>

namespace {

using prime_capacitor::Mode;

// ### Configuration ###

// An input starts with this many bytes that choose the limit of the prime
// table, least significant byte first. Missing bytes count as zero.
constexpr std::size_t table_limit_byte_count = 3;

// The largest table limit an input can choose. Building a table of this size
// takes well under a millisecond, which keeps each input fast.
constexpr std::uint64_t largest_fuzz_table_limit = 200000;

// After the table limit, an input holds values of this many bytes each, least
// significant byte first. A shorter final value is padded with zero bytes.
constexpr std::size_t value_byte_count = 8;

// The number of values read from one input. Bytes after them are ignored.
constexpr std::size_t maximum_values_per_input = 4;

// The bounded-base test needs hundreds of modular exponentiations to confirm a
// large prime, so it runs for this many prime values in one input at most. It
// always runs for composite values, which it rejects quickly.
constexpr int maximum_bounded_base_primes_per_input = 1;

// A value the C interface never returns as a prime. It shows whether a call
// that reports no result left the caller's variable unchanged.
constexpr std::uint64_t untouched_result = 4;

// Stops the program when a condition about the value n does not hold. Both the
// fuzzing engine and the test runner treat the abort as a failure.
#define PRIME_CAPACITOR_FUZZ_CHECK(n, condition)                                                             \
    do {                                                                                                     \
        if (!(condition)) {                                                                                  \
            std::fprintf(stderr,                                                                             \
                         "A check failed for the value %" PRIu64 ". The check was: %s (%s, line %d). "       \
                         "This is a defect in the library or in the fuzz target. "                           \
                         "Please report it together with this value.\n",                                     \
                         static_cast<std::uint64_t>(n), #condition, __FILE__, __LINE__);                     \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)

// ### Read The Input ###

/// Reads up to byte_count bytes from data as one unsigned integer, least
/// significant byte first. Fewer than byte_count bytes may be available.
std::uint64_t read_little_endian(const std::uint8_t* data, std::size_t available, std::size_t byte_count) {
    std::uint64_t value = 0;
    for (std::size_t index = 0; index < byte_count && index < available; ++index) {
        value |= std::uint64_t{data[index]} << (8 * index);
    }
    return value;
}

// ### Check One Value ###

/// Checks that the primality tests agree on n. Returns the agreed answer.
/// bounded_base_budget is the number of prime values the bounded-base test may
/// still confirm for the current input.
bool check_primality_tests(std::uint64_t n, int& bounded_base_budget) {
    const bool prime = prime_capacitor::is_prime(n);
    PRIME_CAPACITOR_FUZZ_CHECK(n, prime_capacitor::is_prime_fixed_base(n) == prime);
    PRIME_CAPACITOR_FUZZ_CHECK(n, pc_is_prime_u64(n) == prime);

    if (!prime || bounded_base_budget > 0) {
        if (prime) {
            --bounded_base_budget;
        }
        PRIME_CAPACITOR_FUZZ_CHECK(n, prime_capacitor::is_prime_bounded_base(n) == prime);
        PRIME_CAPACITOR_FUZZ_CHECK(n, prime_capacitor::is_prime(n, Mode::strict) == prime);
        PRIME_CAPACITOR_FUZZ_CHECK(n, pc_is_prime_strict_u64(n) == prime);
    }
    return prime;
}

/// Checks the next prime after n: that it exists exactly when it fits in 64
/// bits, that it is the nearest prime above n, and that the C interface and
/// the previous-prime search agree with it.
void check_next_prime(std::uint64_t n, bool n_is_prime) {
    const std::optional<std::uint64_t> next = prime_capacitor::next_prime(n);
    std::uint64_t c_result = untouched_result;
    const pc_status c_status = pc_next_prime_u64(n, &c_result);
    PRIME_CAPACITOR_FUZZ_CHECK(n, pc_next_prime_u64(n, nullptr) == PC_INVALID_ARGUMENT);

    if (n >= prime_capacitor::largest_64_bit_prime) {
        PRIME_CAPACITOR_FUZZ_CHECK(n, !next.has_value());
        PRIME_CAPACITOR_FUZZ_CHECK(n, c_status == PC_NO_RESULT);
        PRIME_CAPACITOR_FUZZ_CHECK(n, c_result == untouched_result);
        return;
    }

    PRIME_CAPACITOR_FUZZ_CHECK(n, next.has_value());
    const std::uint64_t p = *next;
    PRIME_CAPACITOR_FUZZ_CHECK(n, p > n);
    PRIME_CAPACITOR_FUZZ_CHECK(n, p - n <= prime_capacitor::maximum_prime_gap);
    PRIME_CAPACITOR_FUZZ_CHECK(n, prime_capacitor::is_prime(p));
    PRIME_CAPACITOR_FUZZ_CHECK(n, c_status == PC_OK);
    PRIME_CAPACITOR_FUZZ_CHECK(n, c_result == p);

    // No prime may lie strictly between n and the result.
    for (std::uint64_t between = n + 1; between < p; ++between) {
        PRIME_CAPACITOR_FUZZ_CHECK(between, !prime_capacitor::is_prime_fixed_base(between));
    }

    // Searching back from the result must return to n or pass below it.
    const std::optional<std::uint64_t> back = prime_capacitor::previous_prime(p);
    if (back.has_value()) {
        PRIME_CAPACITOR_FUZZ_CHECK(n, *back <= n);
        PRIME_CAPACITOR_FUZZ_CHECK(n, !n_is_prime || *back == n);
    } else {
        PRIME_CAPACITOR_FUZZ_CHECK(n, p == 2);
    }
}

/// Checks the previous prime before n: that it exists exactly when n is above
/// 2, that it is the nearest prime below n, and that the C interface and the
/// next-prime search agree with it.
void check_previous_prime(std::uint64_t n, bool n_is_prime) {
    const std::optional<std::uint64_t> previous = prime_capacitor::previous_prime(n);
    std::uint64_t c_result = untouched_result;
    const pc_status c_status = pc_prev_prime_u64(n, &c_result);
    PRIME_CAPACITOR_FUZZ_CHECK(n, pc_prev_prime_u64(n, nullptr) == PC_INVALID_ARGUMENT);

    if (n <= 2) {
        PRIME_CAPACITOR_FUZZ_CHECK(n, !previous.has_value());
        PRIME_CAPACITOR_FUZZ_CHECK(n, c_status == PC_NO_RESULT);
        PRIME_CAPACITOR_FUZZ_CHECK(n, c_result == untouched_result);
        return;
    }

    PRIME_CAPACITOR_FUZZ_CHECK(n, previous.has_value());
    const std::uint64_t p = *previous;
    PRIME_CAPACITOR_FUZZ_CHECK(n, p < n);
    PRIME_CAPACITOR_FUZZ_CHECK(n, n - p <= prime_capacitor::maximum_prime_gap);
    PRIME_CAPACITOR_FUZZ_CHECK(n, prime_capacitor::is_prime(p));
    PRIME_CAPACITOR_FUZZ_CHECK(n, c_status == PC_OK);
    PRIME_CAPACITOR_FUZZ_CHECK(n, c_result == p);

    // No prime may lie strictly between the result and n.
    for (std::uint64_t between = p + 1; between < n; ++between) {
        PRIME_CAPACITOR_FUZZ_CHECK(between, !prime_capacitor::is_prime_fixed_base(between));
    }

    // Searching forward from the result must return to n or pass above it.
    // Above the largest 64-bit prime there is nothing to return to.
    const std::optional<std::uint64_t> forward = prime_capacitor::next_prime(p);
    if (forward.has_value()) {
        PRIME_CAPACITOR_FUZZ_CHECK(n, *forward >= n);
        PRIME_CAPACITOR_FUZZ_CHECK(n, !n_is_prime || *forward == n);
    } else {
        PRIME_CAPACITOR_FUZZ_CHECK(n, p == prime_capacitor::largest_64_bit_prime);
    }
}

/// Checks that a caller-owned table gives the same answers as the functions
/// without a table, both for n and for a value below the table limit.
void check_prime_table(const prime_capacitor::PrimeTable& table, std::uint64_t n) {
    PRIME_CAPACITOR_FUZZ_CHECK(n, table.is_prime(n) == prime_capacitor::is_prime(n));

    if (table.limit() == 0) {
        return;
    }
    const std::uint64_t inside = n % table.limit();
    PRIME_CAPACITOR_FUZZ_CHECK(inside, table.is_prime(inside) == prime_capacitor::is_prime(inside));
    PRIME_CAPACITOR_FUZZ_CHECK(inside, table.next_prime(inside) == prime_capacitor::next_prime(inside));
    PRIME_CAPACITOR_FUZZ_CHECK(inside, table.previous_prime(inside) == prime_capacitor::previous_prime(inside));
}

// ### Check One Input ###

/// Runs every check on one input. Any sequence of bytes is a valid input.
void check_one_input(const std::uint8_t* data, std::size_t size) {
    const std::uint64_t requested_limit =
        read_little_endian(data, size, table_limit_byte_count) % (largest_fuzz_table_limit + 1);
    const prime_capacitor::PrimeTable table(requested_limit);
    PRIME_CAPACITOR_FUZZ_CHECK(requested_limit, table.limit() >= requested_limit);
    PRIME_CAPACITOR_FUZZ_CHECK(requested_limit, table.limit() < requested_limit + 30);
    PRIME_CAPACITOR_FUZZ_CHECK(requested_limit, table.limit() % 30 == 0);

    int bounded_base_budget = maximum_bounded_base_primes_per_input;
    std::size_t offset = table_limit_byte_count;
    for (std::size_t count = 0; count < maximum_values_per_input && offset < size; ++count) {
        const std::uint64_t n = read_little_endian(data + offset, size - offset, value_byte_count);
        offset += value_byte_count;

        const bool n_is_prime = check_primality_tests(n, bounded_base_budget);
        check_next_prime(n, n_is_prime);
        check_previous_prime(n, n_is_prime);
        check_prime_table(table, n);
    }
}

} // namespace

#if !defined(PRIME_CAPACITOR_FUZZ_STANDALONE)

// ### Fuzzing Engine Entry Point ###

/// Called by libFuzzer once for each input it generates. Returns 0 because
/// every input is acceptable; a failed check aborts instead of returning.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    check_one_input(data, size);
    return 0;
}

#else

namespace {

// ### Standalone Configuration ###

// The number of inputs checked when the command line gives no count.
constexpr std::uint64_t default_input_count = 200000;

// The fixed seed makes every run check the same inputs, so a failure can be
// repeated by running the program again.
constexpr std::uint64_t random_seed = 0x5eed0f1ee7c0ffeeULL;

// Values where the library changes method or where an answer stops existing.
// The generator places a share of its values next to them.
constexpr std::uint64_t boundary_values[] = {
    0,
    prime_capacitor::built_in_table_limit,
    largest_fuzz_table_limit,
    4759123141ULL,  // Above this value the fixed-base test uses seven bases.
    1ULL << 32,
    1ULL << 63,
    prime_capacitor::largest_64_bit_prime,
    UINT64_MAX,
};
constexpr std::size_t boundary_value_count = sizeof(boundary_values) / sizeof(boundary_values[0]);

// A generated value near a boundary lies less than this far from it.
constexpr std::uint64_t boundary_spread = 64;

constexpr std::size_t input_capacity = table_limit_byte_count + maximum_values_per_input * value_byte_count;

// ### Pseudo-Random Inputs ###

/// The splitmix64 generator: returns the next value and advances the state.
std::uint64_t next_random(std::uint64_t& state) {
    state += 0x9e3779b97f4a7c15ULL;
    std::uint64_t mixed = state;
    mixed = (mixed ^ (mixed >> 30)) * 0xbf58476d1ce4e5b9ULL;
    mixed = (mixed ^ (mixed >> 27)) * 0x94d049bb133111ebULL;
    return mixed ^ (mixed >> 31);
}

/// Returns a value to test. One value in four lies next to a boundary value.
/// The others have a random bit length, so small and large values are equally
/// common.
std::uint64_t make_value(std::uint64_t& state) {
    const std::uint64_t choice = next_random(state);
    if (choice % 4 == 0) {
        const std::uint64_t boundary = boundary_values[(choice >> 8) % boundary_value_count];
        const std::uint64_t distance = next_random(state) % boundary_spread;
        // Unsigned arithmetic wraps around, which also gives values next to 0 and 2^64 - 1.
        return (choice >> 16) % 2 == 0 ? boundary + distance : boundary - distance;
    }
    return next_random(state) >> (choice >> 8) % 64;
}

/// Fills buffer with one input in the layout that check_one_input reads and
/// returns its size in bytes.
std::size_t make_input(std::uint64_t& state, std::uint8_t* buffer) {
    std::size_t size = 0;
    const std::uint64_t table_limit = next_random(state);
    for (std::size_t index = 0; index < table_limit_byte_count; ++index) {
        buffer[size++] = static_cast<std::uint8_t>(table_limit >> (8 * index));
    }
    const std::size_t value_count = 1 + static_cast<std::size_t>(next_random(state) % maximum_values_per_input);
    for (std::size_t count = 0; count < value_count; ++count) {
        const std::uint64_t value = make_value(state);
        for (std::size_t index = 0; index < value_byte_count; ++index) {
            buffer[size++] = static_cast<std::uint8_t>(value >> (8 * index));
        }
    }
    return size;
}

/// Reads the input count from its command-line text. Returns no value when the
/// text is not a whole number of 1 or more that fits in 64 bits.
std::optional<std::uint64_t> parse_input_count(const char* text) {
    if (text[0] < '0' || text[0] > '9') {
        return std::nullopt;
    }
    errno = 0;
    char* end = nullptr;
    const unsigned long long parsed = std::strtoull(text, &end, 10);
    if (errno != 0 || *end != '\0' || parsed == 0) {
        return std::nullopt;
    }
    return std::uint64_t{parsed};
}

} // namespace

// ### Standalone Entry Point ###

/// Checks a fixed sequence of pseudo-random inputs. The optional argument is
/// the number of inputs. Returns 0 when every check passed and 2 when the
/// argument is not usable; a failed check aborts the program.
int main(int argument_count, char** arguments) {
    // ### Validate Inputs ###
    std::uint64_t input_count = default_input_count;
    if (argument_count > 2) {
        std::fprintf(stderr, "Too many arguments were given. Give one number, the count of inputs to check, or nothing.\n");
        return 2;
    }
    if (argument_count == 2) {
        const std::optional<std::uint64_t> parsed = parse_input_count(arguments[1]);
        if (!parsed.has_value()) {
            std::fprintf(stderr,
                         "The count of inputs must be a whole number of 1 or more, written in digits only. "
                         "Run the program again with a number such as 200000.\n");
            return 2;
        }
        input_count = *parsed;
    }

    // ### Run The Checks ###
    std::uint64_t state = random_seed;
    std::uint8_t buffer[input_capacity];
    for (std::uint64_t index = 0; index < input_count; ++index) {
        const std::size_t size = make_input(state, buffer);
        check_one_input(buffer, size);
    }

    // ### Report ###
    if (input_count == 1) {
        std::printf("Every check passed for 1 pseudo-random input.\n");
    } else {
        std::printf("Every check passed for %" PRIu64 " pseudo-random inputs.\n", input_count);
    }
    return 0;
}

#endif
