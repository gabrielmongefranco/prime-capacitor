/*
This file is part of Prime Capacitor
fuzz-operations.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-29
Summary: Fuzz target that checks the three operations, the C interface, and a
         small prime table against each other on arbitrary input bytes,
         checks prime counts and the n-th prime on small values, and reads
         the same bytes as decimal text for the big-integer functions, with
         one thread and with several. It can also be built as a program that
         makes its own pseudo-random inputs.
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
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using prime_capacitor::BigInteger;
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

// One input in 32 also checks the prime counts: an input whose table-limit
// value has its lowest five bits clear. A count check takes up to about a
// millisecond, which would make every input many times slower. The table-limit
// bits above these five choose the length of the range that is counted.
constexpr std::uint64_t count_check_selector_mask = 0x1F;
constexpr unsigned count_check_selector_bits = 5;

// count_primes_between is checked on ranges of fewer than this many integers
// that start at the first value of the input, for starts below
// count_range_value_limit. Below it the range needs the primes up to 2^16
// only, so each call is quick.
constexpr std::uint64_t maximum_count_range_length = 1000;
constexpr std::uint64_t count_range_value_limit = std::uint64_t{1} << 32;

// nth_prime(count_primes(n)) is checked for a first value n below this limit.
// Each check takes up to about a millisecond there.
constexpr std::uint64_t nth_prime_check_value_limit = 10000000;

// A value the C interface never returns as a prime. It shows whether a call
// that reports no result left the caller's variable unchanged.
constexpr std::uint64_t untouched_result = 4;

// The whole input is also read as decimal text with this maximum size. A
// small maximum keeps every accepted value quick to test.
constexpr std::size_t text_maximum_bits = 256;

// 2^256 - 1 has 78 digits. Every number with at most 77 digits is below 10^77,
// which is below 2^256, so it must be accepted; every number with 79 digits
// or more is at least 10^78, which is above 2^256, so it must be refused.
constexpr std::size_t text_digits_always_accepted = 77;
constexpr std::size_t text_digits_always_refused = 79;

// The searches run on values of at most this many bits. Each value needs
// about five proofs that a number is prime, and one proof for 160 bits takes
// about 10 milliseconds in an optimized build.
constexpr std::size_t text_search_maximum_bits = 160;

// The C function for large numbers gets this maximum, so it gives an answer
// only for values below 2^64, which is quick, and reports every larger value
// as too large.
constexpr std::size_t c_text_maximum_bits = 64;

// The decimal text is also tested with a thread count from 0 to this value
// minus 1, chosen by the length of the input. 0 means one thread for each
// processor.
constexpr std::size_t text_thread_count_choices = 5;

// The longest part of a text input shown in a failure message.
constexpr std::size_t shown_text_length = 200;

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

/// Prints a failed check about a text input and stops the program. Every byte
/// that is not printable ASCII is shown as \xNN, so the input cannot change
/// the terminal, and a long input is shortened.
[[noreturn]] void report_text_failure(std::string_view text, const char* condition, const char* file, int line) {
    std::string shown;
    for (std::size_t index = 0; index < text.size() && index < shown_text_length; ++index) {
        const unsigned char byte = static_cast<unsigned char>(text[index]);
        if (byte >= 0x20 && byte < 0x7F && byte != '\\') {
            shown.push_back(static_cast<char>(byte));
        } else {
            char escaped[8];
            std::snprintf(escaped, sizeof(escaped), "\\x%02X", static_cast<unsigned>(byte));
            shown += escaped;
        }
    }
    if (text.size() > shown_text_length) {
        shown += "...";
    }
    std::fprintf(stderr,
                 "A check failed for the text input \"%s\" (%zu bytes). The check was: %s (%s, line %d). "
                 "This is a defect in the library or in the fuzz target. Please report it together with this input.\n",
                 shown.c_str(), text.size(), condition, file, line);
    std::abort();
}

// Stops the program when a condition about a text input does not hold.
#define PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, condition)                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            report_text_failure((text), #condition, __FILE__, __LINE__);    \
        }                                                                   \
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

/// Checks the prime counts for a small value n. A range of fewer than
/// maximum_count_range_length integers that starts at n must hold as many
/// primes as is_prime finds in it. For n of at least 2, the prime at position
/// count_primes(n) must be the largest prime at most n. The C functions must
/// give the same answers.
void check_prime_counts(std::uint64_t n, std::uint64_t range_selector) {
    if (n < count_range_value_limit) {
        const std::uint64_t high = n + range_selector % maximum_count_range_length;
        std::uint64_t expected = 0;
        for (std::uint64_t value = n; value <= high; ++value) {
            expected += prime_capacitor::is_prime(value) ? 1u : 0u;
        }
        PRIME_CAPACITOR_FUZZ_CHECK(n, prime_capacitor::count_primes_between(n, high) == expected);
        std::uint64_t c_result = untouched_result;
        PRIME_CAPACITOR_FUZZ_CHECK(n, pc_count_primes_between_u64(n, high, &c_result) == PC_OK);
        PRIME_CAPACITOR_FUZZ_CHECK(n, c_result == expected);
    }

    if (n >= nth_prime_check_value_limit) {
        return;
    }
    const std::uint64_t count = prime_capacitor::count_primes(n);
    std::uint64_t c_count = untouched_result;
    PRIME_CAPACITOR_FUZZ_CHECK(n, pc_count_primes_u64(n, &c_count) == PC_OK);
    PRIME_CAPACITOR_FUZZ_CHECK(n, c_count == count);
    if (n < 2) {
        PRIME_CAPACITOR_FUZZ_CHECK(n, count == 0);
        return;
    }
    const std::uint64_t largest_prime_up_to_n =
        prime_capacitor::is_prime(n) ? n : prime_capacitor::previous_prime(n).value_or(0);
    const std::uint64_t p = prime_capacitor::nth_prime(count);
    PRIME_CAPACITOR_FUZZ_CHECK(n, p == largest_prime_up_to_n);
    std::uint64_t c_prime = untouched_result;
    PRIME_CAPACITOR_FUZZ_CHECK(n, pc_nth_prime_u64(count, &c_prime) == PC_OK);
    PRIME_CAPACITOR_FUZZ_CHECK(n, c_prime == p);
}

// ### Check The Input As Decimal Text ###

/// Checks the next prime after a value of up to text_search_maximum_bits
/// bits: it is prime, it is above n, and searching back from it returns to n
/// or passes below it. A value below 2^64 must give the 64-bit answer.
void check_big_next_prime(std::string_view text, const BigInteger& n, bool n_is_prime) {
    const BigInteger next = prime_capacitor::next_prime(n);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, next > n);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, prime_capacitor::is_prime(next));

    const std::optional<BigInteger> back = prime_capacitor::previous_prime(next);
    if (back.has_value()) {
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, *back <= n);
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, !n_is_prime || *back == n);
    } else {
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, next == BigInteger(2));
    }

    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        const std::optional<std::uint64_t> next_64 = prime_capacitor::next_prime(*small);
        if (next_64.has_value()) {
            PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, next == BigInteger(*next_64));
        } else {
            // The next prime after the largest 64-bit prime is 2^64 + 13.
            PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, *small >= prime_capacitor::largest_64_bit_prime);
            PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, next == BigInteger(UINT64_MAX).plus(14));
        }
    }
}

/// Checks the previous prime before a value of up to
/// text_search_maximum_bits bits: it exists exactly when n is above 2, and it
/// is a prime below n. A value below 2^64 must give the 64-bit answer.
void check_big_previous_prime(std::string_view text, const BigInteger& n) {
    const std::optional<BigInteger> previous = prime_capacitor::previous_prime(n);
    if (n <= BigInteger(2)) {
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, !previous.has_value());
        return;
    }
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, previous.has_value());
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, *previous < n);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, prime_capacitor::is_prime(*previous));

    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        const std::optional<std::uint64_t> previous_64 = prime_capacitor::previous_prime(*small);
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, previous_64.has_value() && *previous == BigInteger(*previous_64));
    }
}

/// Reads the whole input as decimal text. The reader must refuse it with
/// InvalidNumberError when it holds anything but digits, refuse it with
/// std::length_error only when the value has more than text_maximum_bits
/// bits, and otherwise return the value that the text names. The C function
/// must give the matching status. Values of up to text_search_maximum_bits
/// bits then go through is prime and both searches.
void check_decimal_text(const std::uint8_t* data, std::size_t size) {
    // An empty input may come with a null pointer, which the C function
    // rightly refuses, so empty text is passed as "" instead.
    const char* const characters = size == 0 ? "" : reinterpret_cast<const char*>(data);
    const std::string_view text(characters, size);

    bool all_digits = !text.empty();
    for (const char character : text) {
        all_digits = all_digits && character >= '0' && character <= '9';
    }
    std::size_t first_significant = 0;
    while (all_digits && first_significant + 1 < text.size() && text[first_significant] == '0') {
        ++first_significant;
    }
    const std::string_view significant = all_digits ? text.substr(first_significant) : std::string_view();

    bool c_result = false;
    const pc_status c_status = pc_is_prime_decimal(characters, size, c_text_maximum_bits, &c_result);

    // The functions with a thread count must give the same status and answer.
    const unsigned thread_count = static_cast<unsigned>(size % text_thread_count_choices);
    bool c_threads_result = false;
    const pc_status c_threads_status =
        pc_is_prime_decimal_threads(characters, size, c_text_maximum_bits, thread_count, &c_threads_result);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, c_threads_status == c_status);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, c_status != PC_OK || c_threads_result == c_result);

    // ### Read The Text ###
    std::optional<BigInteger> parsed;
    try {
        parsed = BigInteger::from_decimal(text, text_maximum_bits);
    } catch (const prime_capacitor::InvalidNumberError&) {
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, !all_digits);
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, c_status == PC_INVALID_NUMBER);
        return;
    } catch (const std::length_error&) {
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, all_digits);
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, significant.size() > text_digits_always_accepted);
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, c_status == PC_NUMBER_TOO_LARGE);
        return;
    } catch (const std::exception&) {
        report_text_failure(text, "BigInteger::from_decimal threw an exception of an unexpected type", __FILE__, __LINE__);
    }
    const BigInteger& n = *parsed;
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, all_digits);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, significant.size() < text_digits_always_refused);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, n.bit_length() <= text_maximum_bits);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, n.to_decimal() == significant);

    // ### Is Prime ###
    if (n.bit_length() > c_text_maximum_bits) {
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, c_status == PC_NUMBER_TOO_LARGE);
    }
    if (n.bit_length() > text_search_maximum_bits) {
        return;
    }
    const bool n_is_prime = prime_capacitor::is_prime(n);
    PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, prime_capacitor::is_prime(n, Mode::standard, thread_count) == n_is_prime);
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, n_is_prime == prime_capacitor::is_prime(*small));
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, prime_capacitor::is_prime(n, Mode::strict) == n_is_prime);
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, c_status == PC_OK && c_result == n_is_prime);
    } else if (!n_is_prime) {
        // The bounded-base test rejects a composite number quickly, so it is
        // compared only for composite values.
        PRIME_CAPACITOR_FUZZ_TEXT_CHECK(text, !prime_capacitor::is_prime_bounded_base(n));
    }

    // ### Searches ###
    check_big_next_prime(text, n, n_is_prime);
    check_big_previous_prime(text, n);
}

// ### Check One Input ###

/// Runs every check on one input. Any sequence of bytes is a valid input.
void check_one_input(const std::uint8_t* data, std::size_t size) {
    check_decimal_text(data, size);

    const std::uint64_t table_limit_value = read_little_endian(data, size, table_limit_byte_count);
    const bool check_counts = (table_limit_value & count_check_selector_mask) == 0;
    const std::uint64_t requested_limit = table_limit_value % (largest_fuzz_table_limit + 1);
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
        if (check_counts && count == 0) {
            check_prime_counts(n, table_limit_value >> count_check_selector_bits);
        }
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

// One input in this many is decimal text instead of random bytes. Random
// bytes are almost never valid decimal text, so the text check would
// otherwise see only refusals. Text inputs with large values cost a few
// proofs that a number is prime each, which limits how common they can be.
constexpr std::uint64_t text_input_interval = 128;

// A text input has at most this many leading zeros and this many digits. The
// longest texts pass the 256-bit maximum, which has 78 digits.
constexpr std::size_t maximum_leading_zeros = 40;
constexpr std::size_t maximum_text_digits = 90;
constexpr std::size_t text_capacity = maximum_leading_zeros + maximum_text_digits;

// Random-digit texts for the searches have from 20 digits (65 bits or more)
// up to 49 digits, which reaches just past text_search_maximum_bits.
constexpr std::size_t search_text_shortest = 20;
constexpr std::size_t search_text_longest = 49;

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

/// Appends count pseudo-random decimal digits to buffer. The first digit is
/// not 0, so the text has exactly count significant digits.
void append_random_digits(std::uint64_t& state, std::uint8_t* buffer, std::size_t& size, std::size_t count) {
    for (std::size_t index = 0; index < count; ++index) {
        const std::uint64_t digit = index == 0 ? 1 + next_random(state) % 9 : next_random(state) % 10;
        buffer[size++] = static_cast<std::uint8_t>('0' + digit);
    }
}

/// Appends the decimal text of a value to buffer.
void append_text(const std::string& text, std::uint8_t* buffer, std::size_t& size) {
    for (const char character : text) {
        buffer[size++] = static_cast<std::uint8_t>(character);
    }
}

/// Fills buffer with one decimal text input and returns its size in bytes.
/// The texts cover 64-bit values, values just above 2^64, values with up to
/// 160 bits, values next to the 256-bit maximum, longer values, and texts
/// with a character that is not a digit.
std::size_t make_text_input(std::uint64_t& state, std::uint8_t* buffer) {
    std::size_t size = 0;
    // One text in four starts with leading zeros.
    if (next_random(state) % 4 == 0) {
        const std::size_t zeros = static_cast<std::size_t>(next_random(state) % (maximum_leading_zeros + 1));
        for (std::size_t index = 0; index < zeros; ++index) {
            buffer[size++] = '0';
        }
    }

    // The kinds are picked from 16 slots. A random-digit value for the
    // searches costs about 20 milliseconds, many times more than any other
    // kind, so it gets one slot only.
    switch (next_random(state) % 16) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
        append_text(std::to_string(make_value(state)), buffer, size);
        break;
    case 6:
    case 7:
        // 2^64 + 1 to 2^64 + 4,096, where the library changes from 64-bit to big-integer arithmetic.
        append_text(BigInteger(UINT64_MAX).plus(1 + next_random(state) % 4096).to_decimal(), buffer, size);
        break;
    case 8: {
        const std::uint64_t span = search_text_longest - search_text_shortest + 1;
        const std::size_t digits = search_text_shortest + static_cast<std::size_t>(next_random(state) % span);
        append_random_digits(state, buffer, size, digits);
        break;
    }
    case 9:
    case 10: {
        // Values next to 2^256, the largest size the text check accepts.
        const BigInteger power = BigInteger::power_of_two(text_maximum_bits);
        const std::uint64_t offset = next_random(state) % 1000;
        const BigInteger value = next_random(state) % 2 == 0 ? power.minus(1 + offset) : power.plus(offset);
        append_text(value.to_decimal(), buffer, size);
        break;
    }
    case 11:
    case 12: {
        const std::uint64_t span = maximum_text_digits - search_text_longest;
        const std::size_t digits = search_text_longest + 1 + static_cast<std::size_t>(next_random(state) % span);
        append_random_digits(state, buffer, size, digits);
        break;
    }
    case 13:
    case 14: {
        // A short number with one byte replaced by a byte that is not a digit.
        const std::size_t start = size;
        append_random_digits(state, buffer, size, 1 + static_cast<std::size_t>(next_random(state) % 30));
        std::uint8_t byte = static_cast<std::uint8_t>(next_random(state));
        if (byte >= '0' && byte <= '9') {
            byte = 'x';
        }
        buffer[start + static_cast<std::size_t>(next_random(state) % (size - start))] = byte;
        break;
    }
    default: {
        // Up to 20 random bytes, possibly none.
        const std::size_t count = static_cast<std::size_t>(next_random(state) % 21);
        for (std::size_t index = 0; index < count; ++index) {
            buffer[size++] = static_cast<std::uint8_t>(next_random(state));
        }
        break;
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
    std::uint8_t text_buffer[text_capacity];
    std::uint64_t text_input_count = 0;
    for (std::uint64_t index = 0; index < input_count; ++index) {
        if (next_random(state) % text_input_interval == 0) {
            const std::size_t size = make_text_input(state, text_buffer);
            check_one_input(text_buffer, size);
            ++text_input_count;
        } else {
            const std::size_t size = make_input(state, buffer);
            check_one_input(buffer, size);
        }
    }

    // ### Report ###
    if (input_count == 1) {
        std::printf("Every check passed for 1 pseudo-random input");
    } else {
        std::printf("Every check passed for %" PRIu64 " pseudo-random inputs", input_count);
    }
    if (text_input_count == 1) {
        std::printf(", of which 1 was decimal text.\n");
    } else {
        std::printf(", of which %" PRIu64 " were decimal text.\n", text_input_count);
    }
    return 0;
}

#endif
