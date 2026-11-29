/*
This file is part of Prime Capacitor
c-interface.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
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

#include <new>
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

#define PRIME_CAPACITOR_STRINGIFY_VALUE(value) #value
#define PRIME_CAPACITOR_STRINGIFY(value) PRIME_CAPACITOR_STRINGIFY_VALUE(value)

constexpr const char* version_text = PRIME_CAPACITOR_STRINGIFY(PRIME_CAPACITOR_VERSION_MAJOR) "." PRIME_CAPACITOR_STRINGIFY(
    PRIME_CAPACITOR_VERSION_MINOR) "." PRIME_CAPACITOR_STRINGIFY(PRIME_CAPACITOR_VERSION_PATCH);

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

} // namespace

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
        return "A required pointer was null. Pass the address of a variable that can receive the result.";
    case PC_LIMIT_TOO_LARGE:
        return "The table limit is too large. Use a limit of at most 1,099,511,627,776 (2^40). A 32-bit program "
               "needs a smaller limit, at most 128,849,018,850.";
    case PC_OUT_OF_MEMORY:
        return "There was not enough memory for the prime table. Use a smaller table limit, or free some memory "
               "and try again.";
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

} // extern "C"
