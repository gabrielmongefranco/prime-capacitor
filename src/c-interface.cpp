/*
This file is part of Prime Capacitor
c-interface.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-29
Summary: The C interface. Each function checks its arguments, calls the C++
         library, and turns every C++ exception into a status code.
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

#include "prime-capacitor/prime-capacitor.h"

#include <cstring>
#include <new>
#include <string>
#include <string_view>
#include <optional>
#include <stdexcept>
#include <utility>

#include "prime-capacitor/prime-capacitor.hpp"

// The handle that C callers hold. It is defined outside any namespace because
// the C header declares it that way.
struct pc_table {
    prime_capacitor::PrimeTable table;
};

namespace {

// The build system passes the version in. A build that does not pass it still
// works and reports the version as unknown.
#if !defined(PRIME_CAPACITOR_VERSION_TEXT)
#  define PRIME_CAPACITOR_VERSION_TEXT "unknown"
#endif

constexpr const char* version_text = PRIME_CAPACITOR_VERSION_TEXT;

/// Runs one search and reports its outcome as a status. No exception leaves
/// this function, because an exception must never cross into C code.
template <typename Search>
pc_status run_search(std::uint64_t* result, Search&& search) noexcept {
    if (result == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    try {
        const std::optional<std::uint64_t> found = std::forward<Search>(search)();
        if (!found) {
            return PC_NO_RESULT;
        }
        *result = *found;
        return PC_OK;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

/// Reads the input of a function for large numbers, or returns the status
/// that explains why it cannot be read.
pc_status read_decimal(const char* text, std::size_t text_length, std::size_t maximum_bits,
                       prime_capacitor::BigInteger& value) noexcept {
    if (text == nullptr || maximum_bits == 0 || maximum_bits > PC_BIG_INTEGER_MAX_BITS) {
        return PC_INVALID_ARGUMENT;
    }
    try {
        value = prime_capacitor::BigInteger::from_decimal(std::string_view(text, text_length), maximum_bits);
        return PC_OK;
    } catch (const prime_capacitor::InvalidNumberError&) {
        return PC_INVALID_NUMBER;
    } catch (const std::length_error&) {
        return PC_NUMBER_TOO_LARGE;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

/// Runs one search for large numbers and writes its result as decimal text.
/// No exception leaves this function.
template <typename Search>
pc_status run_decimal_search(const char* text, std::size_t text_length, std::size_t maximum_bits, char* buffer,
                             std::size_t buffer_size, Search&& search) noexcept {
    if (buffer == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    prime_capacitor::BigInteger input;
    const pc_status read_status = read_decimal(text, text_length, maximum_bits, input);
    if (read_status != PC_OK) {
        return read_status;
    }
    try {
        const std::optional<prime_capacitor::BigInteger> found = std::forward<Search>(search)(input);
        if (!found) {
            return PC_NO_RESULT;
        }
        const std::string digits = found->to_decimal();
        if (digits.size() + 1 > buffer_size) {
            return PC_BUFFER_TOO_SMALL;
        }
        std::memcpy(buffer, digits.c_str(), digits.size() + 1);
        return PC_OK;
    } catch (const std::length_error&) {
        return PC_NUMBER_TOO_LARGE;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

} // namespace

// The messages of pc_status_message state these two values.
static_assert(PC_BIG_INTEGER_MAX_BITS == 131072, "update the bit count in the PC_NUMBER_TOO_LARGE message");
static_assert(PC_DECIMAL_BUFFER_SIZE == 39458, "update the buffer size in the PC_BUFFER_TOO_SMALL message");

extern "C" {

const char* pc_version_string(void) {
    return version_text;
}

const char* pc_status_message(pc_status status) {
    switch (status) {
    case PC_OK:
        return "The call succeeded.";
    case PC_NO_RESULT:
        return "There is no answer that fits in 64 bits. No prime is below 2, and the next prime after "
               "18,446,744,073,709,551,557 needs more than 64 bits.";
    case PC_INVALID_ARGUMENT:
        return "A required pointer was null, or an argument was outside its range. Pass the address of a variable "
               "that can receive the result, and check the range of each argument in prime-capacitor.h.";
    case PC_LIMIT_TOO_LARGE:
        return "The table limit is too large. Use a limit of at most 1,099,511,627,776 (2^40). A 32-bit program "
               "needs a smaller limit, at most 128,849,018,850.";
    case PC_OUT_OF_MEMORY:
        return "There was not enough memory for the prime table. Use a smaller table limit, or free some memory "
               "and try again.";
    case PC_INVALID_NUMBER:
        return "The text is not a decimal integer. Use only the digits 0 to 9, with no sign, spaces, or separators.";
    case PC_NUMBER_TOO_LARGE:
        return "The number is too large. Use a number with no more bits than the maximum you passed, and at most "
               "131,072 bits.";
    case PC_BUFFER_TOO_SMALL:
        return "The result does not fit in the buffer. Pass a buffer of at least PC_DECIMAL_BUFFER_SIZE (39,458) "
               "characters.";
    case PC_INTERNAL_ERROR:
        return "Prime Capacitor found a defect in itself. Please report it at "
               "https://github.com/gabrielmongefranco/prime-capacitor/issues with the input that caused it.";
    }
    return "This status value is not one that Prime Capacitor uses. Check that the value came from a Prime "
           "Capacitor function.";
}

bool pc_is_prime_u64(uint64_t n) {
    return prime_capacitor::is_prime(n, prime_capacitor::Mode::standard);
}

pc_status pc_next_prime_u64(uint64_t n, uint64_t* result) {
    return run_search(result, [n] { return prime_capacitor::next_prime(n, prime_capacitor::Mode::standard); });
}

pc_status pc_prev_prime_u64(uint64_t n, uint64_t* result) {
    return run_search(result, [n] { return prime_capacitor::previous_prime(n, prime_capacitor::Mode::standard); });
}

bool pc_is_prime_strict_u64(uint64_t n) {
    return prime_capacitor::is_prime(n, prime_capacitor::Mode::strict);
}

pc_status pc_next_prime_strict_u64(uint64_t n, uint64_t* result) {
    return run_search(result, [n] { return prime_capacitor::next_prime(n, prime_capacitor::Mode::strict); });
}

pc_status pc_prev_prime_strict_u64(uint64_t n, uint64_t* result) {
    return run_search(result, [n] { return prime_capacitor::previous_prime(n, prime_capacitor::Mode::strict); });
}

pc_status pc_table_create(uint64_t limit, pc_table** table) {
    if (table == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    try {
        *table = new pc_table{prime_capacitor::PrimeTable(limit)};
        return PC_OK;
    } catch (const std::length_error&) {
        return PC_LIMIT_TOO_LARGE;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

void pc_table_destroy(pc_table* table) {
    delete table;
}

uint64_t pc_table_limit(const pc_table* table) {
    return table == nullptr ? 0 : table->table.limit();
}

bool pc_table_is_prime_u64(const pc_table* table, uint64_t n) {
    if (table == nullptr) {
        return pc_is_prime_u64(n);
    }
    return table->table.is_prime(n);
}

pc_status pc_table_next_prime_u64(const pc_table* table, uint64_t n, uint64_t* result) {
    if (table == nullptr) {
        return pc_next_prime_u64(n, result);
    }
    return run_search(result, [table, n] { return table->table.next_prime(n); });
}

pc_status pc_table_prev_prime_u64(const pc_table* table, uint64_t n, uint64_t* result) {
    if (table == nullptr) {
        return pc_prev_prime_u64(n, result);
    }
    return run_search(result, [table, n] { return table->table.previous_prime(n); });
}

pc_status pc_count_primes_u64(uint64_t x, uint64_t* result) {
    if (x > PC_COUNT_MAX_LIMIT) {
        return result == nullptr ? PC_INVALID_ARGUMENT : PC_NUMBER_TOO_LARGE;
    }
    return run_search(result, [x] { return std::optional<std::uint64_t>(prime_capacitor::count_primes(x)); });
}

pc_status pc_count_primes_between_u64(uint64_t low, uint64_t high, uint64_t* result) {
    if (low > high) {
        return PC_INVALID_ARGUMENT;
    }
    return run_search(result,
                      [low, high] { return std::optional<std::uint64_t>(prime_capacitor::count_primes_between(low, high)); });
}

pc_status pc_nth_prime_u64(uint64_t n, uint64_t* result) {
    if (n == 0) {
        return PC_INVALID_ARGUMENT;
    }
    if (n > PC_NTH_PRIME_MAX_INDEX) {
        return result == nullptr ? PC_INVALID_ARGUMENT : PC_NUMBER_TOO_LARGE;
    }
    return run_search(result, [n] { return std::optional<std::uint64_t>(prime_capacitor::nth_prime(n)); });
}

pc_status pc_is_prime_decimal(const char* text, size_t text_length, size_t maximum_bits, bool* result) {
    return pc_is_prime_decimal_threads(text, text_length, maximum_bits, 1, result);
}

pc_status pc_next_prime_decimal(const char* text, size_t text_length, size_t maximum_bits, char* buffer,
                                size_t buffer_size) {
    return pc_next_prime_decimal_threads(text, text_length, maximum_bits, 1, buffer, buffer_size);
}

pc_status pc_prev_prime_decimal(const char* text, size_t text_length, size_t maximum_bits, char* buffer,
                                size_t buffer_size) {
    return pc_prev_prime_decimal_threads(text, text_length, maximum_bits, 1, buffer, buffer_size);
}

pc_status pc_is_prime_decimal_threads(const char* text, size_t text_length, size_t maximum_bits,
                                      unsigned thread_count, bool* result) {
    if (result == nullptr || thread_count > PC_MAX_THREAD_COUNT) {
        return PC_INVALID_ARGUMENT;
    }
    prime_capacitor::BigInteger input;
    const pc_status read_status = read_decimal(text, text_length, maximum_bits, input);
    if (read_status != PC_OK) {
        return read_status;
    }
    try {
        *result = prime_capacitor::is_prime(input, prime_capacitor::Mode::standard, thread_count);
        return PC_OK;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

pc_status pc_next_prime_decimal_threads(const char* text, size_t text_length, size_t maximum_bits,
                                        unsigned thread_count, char* buffer, size_t buffer_size) {
    if (thread_count > PC_MAX_THREAD_COUNT) {
        return PC_INVALID_ARGUMENT;
    }
    return run_decimal_search(text, text_length, maximum_bits, buffer, buffer_size, [thread_count](const auto& input) {
        return std::optional<prime_capacitor::BigInteger>(
            prime_capacitor::next_prime(input, prime_capacitor::Mode::standard, thread_count));
    });
}

pc_status pc_prev_prime_decimal_threads(const char* text, size_t text_length, size_t maximum_bits,
                                        unsigned thread_count, char* buffer, size_t buffer_size) {
    if (thread_count > PC_MAX_THREAD_COUNT) {
        return PC_INVALID_ARGUMENT;
    }
    return run_decimal_search(text, text_length, maximum_bits, buffer, buffer_size, [thread_count](const auto& input) {
        return prime_capacitor::previous_prime(input, prime_capacitor::Mode::standard, thread_count);
    });
}

bool pc_threads_supported(void) {
#if defined(PRIME_CAPACITOR_THREADS)
    return true;
#else
    return false;
#endif
}

} // extern "C"
