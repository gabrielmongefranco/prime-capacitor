/*
This file is part of Prime Capacitor
c-interface.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-27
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

#include <array>
#include <cstring>
#include <new>
#include <string>
#include <string_view>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

// The handle that C callers hold. It is defined outside any namespace because
// the C header declares it that way.
struct pc_table {
    prime_capacitor::PrimeTable table;
};

// The list of certified orders that C callers build and pass in
// pc_factor_options. It holds the C++ claims directly, so the claims the
// factoring driver checks are the ones a C++ caller would have passed.
struct pc_certified_orders {
    std::vector<prime_capacitor::CertifiedOrder> claims;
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
///
/// When invalid_is_argument is true, std::invalid_argument from the search
/// becomes PC_INVALID_ARGUMENT, for calls whose arguments the C++ function
/// checks itself.
template <typename Search>
pc_status run_search(std::uint64_t* result, Search&& search, bool invalid_is_argument = false) noexcept {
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
    } catch (const std::invalid_argument&) {
        return invalid_is_argument ? PC_INVALID_ARGUMENT : PC_INTERNAL_ERROR;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

/// Runs a call that stores its own results and reports its outcome as a
/// status. The call returns PC_OK or PC_NO_RESULT. No exception leaves this
/// function, because an exception must never cross into C code.
template <typename Call>
pc_status run_call(Call&& call) noexcept {
    try {
        return std::forward<Call>(call)();
    } catch (const std::invalid_argument&) {
        return PC_INVALID_ARGUMENT;
    } catch (const std::length_error&) {
        return PC_NUMBER_TOO_LARGE;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

/// Copies C++ factors into the C type.
pc_prime_factor to_c_factor(const prime_capacitor::PrimeFactor& factor) noexcept {
    return pc_prime_factor{factor.prime, static_cast<uint32_t>(factor.exponent)};
}

/// Reads the input of a function for large numbers, or returns the status
/// that explains why it cannot be read.
pc_status read_decimal(const char* text, std::size_t text_length, std::size_t maximum_bits,
                       prime_capacitor::BigInteger& value,
                       std::size_t largest_maximum_bits = PC_BIG_INTEGER_MAX_BITS) noexcept {
    if (text == nullptr || maximum_bits == 0 || maximum_bits > largest_maximum_bits) {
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
    } catch (const prime_capacitor::ProofNotFoundError&) {
        return PC_NO_PROOF;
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

// The C limit on a certified-order list must be the C++ one, because the list
// built here is handed to the C++ driver, which checks it against its own.
static_assert(PC_MAX_CERTIFIED_ORDERS == prime_capacitor::maximum_certified_orders,
              "the C and C++ limits on certified orders must agree");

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
    case PC_NO_PROOF:
        return "No proof that strict mode allows could decide whether the number is prime. Strict mode proves "
               "most numbers of up to 4,096 bits with APR-CL and tries ECPP up to 16,384 bits, which usually "
               "fails above about 3,000 bits. Use standard mode for this number, or a number of a special form.";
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

pc_status pc_is_prime_strict_decimal(const char* text, size_t text_length, size_t maximum_bits,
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
        *result = prime_capacitor::is_prime(input, prime_capacitor::Mode::strict, thread_count);
        return PC_OK;
    } catch (const prime_capacitor::ProofNotFoundError&) {
        return PC_NO_PROOF;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

pc_status pc_next_prime_strict_decimal(const char* text, size_t text_length, size_t maximum_bits,
                                       unsigned thread_count, char* buffer, size_t buffer_size) {
    if (thread_count > PC_MAX_THREAD_COUNT) {
        return PC_INVALID_ARGUMENT;
    }
    return run_decimal_search(text, text_length, maximum_bits, buffer, buffer_size, [thread_count](const auto& input) {
        return std::optional<prime_capacitor::BigInteger>(
            prime_capacitor::next_prime(input, prime_capacitor::Mode::strict, thread_count));
    });
}

pc_status pc_prev_prime_strict_decimal(const char* text, size_t text_length, size_t maximum_bits,
                                       unsigned thread_count, char* buffer, size_t buffer_size) {
    if (thread_count > PC_MAX_THREAD_COUNT) {
        return PC_INVALID_ARGUMENT;
    }
    return run_decimal_search(text, text_length, maximum_bits, buffer, buffer_size, [thread_count](const auto& input) {
        return prime_capacitor::previous_prime(input, prime_capacitor::Mode::strict, thread_count);
    });
}

pc_status pc_prove_prime_apr_cl_decimal(const char* text, size_t text_length, size_t maximum_bits,
                                        unsigned thread_count, pc_proof_result* result) {
    if (result == nullptr || thread_count > PC_MAX_THREAD_COUNT) {
        return PC_INVALID_ARGUMENT;
    }
    prime_capacitor::BigInteger input;
    const pc_status read_status = read_decimal(text, text_length, maximum_bits, input, PC_APR_CL_MAX_BITS);
    if (read_status != PC_OK) {
        return read_status;
    }
    return run_call([&]() {
        const prime_capacitor::ProofResult answer = prime_capacitor::prove_prime_apr_cl(input, thread_count);
        *result = static_cast<pc_proof_result>(answer);
        return PC_OK;
    });
}

pc_status pc_prove_prime_ecpp_decimal(const char* text, size_t text_length, size_t maximum_bits,
                                      unsigned thread_count, uint64_t seed, pc_text_visitor write_certificate,
                                      void* user_data, pc_proof_result* result) {
    if (result == nullptr || thread_count > PC_MAX_THREAD_COUNT) {
        return PC_INVALID_ARGUMENT;
    }
    prime_capacitor::BigInteger input;
    const pc_status read_status = read_decimal(text, text_length, maximum_bits, input, PC_CERTIFICATE_MAX_BITS);
    if (read_status != PC_OK) {
        return read_status;
    }
    return run_call([&]() {
        prime_capacitor::EcppOptions options;
        options.thread_count = thread_count;
        options.seed = seed;
        const prime_capacitor::EcppProof proof = prime_capacitor::prove_prime_ecpp(input, options);
        if (proof.result == prime_capacitor::ProofResult::prime && write_certificate != nullptr) {
            write_certificate(proof.certificate.data(), proof.certificate.size(), user_data);
        }
        *result = static_cast<pc_proof_result>(proof.result);
        return PC_OK;
    });
}

pc_status pc_construct_prime_decimal(size_t bits, uint64_t seed, pc_text_visitor write_certificate,
                                     void* user_data, char* buffer, size_t buffer_size) {
    if (buffer == nullptr || bits < PC_CONSTRUCTED_PRIME_MIN_BITS || bits > PC_CERTIFICATE_MAX_BITS) {
        return PC_INVALID_ARGUMENT;
    }
    return run_call([&]() {
        const prime_capacitor::ConstructedPrime made = prime_capacitor::construct_prime(bits, seed);
        const std::string digits = made.prime.to_decimal();
        if (digits.size() + 1 > buffer_size) {
            return PC_BUFFER_TOO_SMALL;
        }
        if (write_certificate != nullptr) {
            write_certificate(made.certificate.data(), made.certificate.size(), user_data);
        }
        std::char_traits<char>::copy(buffer, digits.data(), digits.size());
        buffer[digits.size()] = '\0';
        return PC_OK;
    });
}

pc_status pc_check_certificate(const char* certificate, size_t certificate_length, const char* text,
                               size_t text_length, size_t maximum_bits, bool* valid, pc_certificate_problem* problem,
                               uint64_t* line) {
    if (certificate == nullptr || valid == nullptr || problem == nullptr || line == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    prime_capacitor::BigInteger number;
    const pc_status read_status = read_decimal(text, text_length, maximum_bits, number, PC_CERTIFICATE_MAX_BITS);
    if (read_status != PC_OK) {
        return read_status;
    }
    return run_call([&]() {
        const prime_capacitor::CertificateCheck check =
            prime_capacitor::check_primality_certificate(std::string_view(certificate, certificate_length), number);
        *valid = check.valid;
        *problem = static_cast<pc_certificate_problem>(check.problem);
        *line = check.line;
        return PC_OK;
    });
}

const char* pc_certificate_problem_message(pc_certificate_problem problem) {
    return prime_capacitor::certificate_problem_message(static_cast<prime_capacitor::CertificateProblem>(problem));
}

const char* pc_certificate_problem_name(pc_certificate_problem problem) {
    return prime_capacitor::certificate_problem_name(static_cast<prime_capacitor::CertificateProblem>(problem));
}

bool pc_threads_supported(void) {
#if defined(PRIME_CAPACITOR_THREADS)
    return true;
#else
    return false;
#endif
}

// ### Factoring ###

pc_status pc_factor_u64(uint64_t n, pc_prime_factor* factors, size_t capacity, size_t* count) {
    if (n == 0 || count == nullptr || (factors == nullptr && capacity > 0)) {
        return PC_INVALID_ARGUMENT;
    }
    return run_call([&] {
        const std::vector<prime_capacitor::PrimeFactor> found = prime_capacitor::factor(n);
        *count = found.size();
        if (found.size() > capacity) {
            return PC_BUFFER_TOO_SMALL;
        }
        for (std::size_t index = 0; index < found.size(); ++index) {
            factors[index] = to_c_factor(found[index]);
        }
        return PC_OK;
    });
}

pc_status pc_factor_range_u64(uint64_t first, uint64_t last, pc_factor_visitor visit, void* user_data) {
    if (first == 0 || first > last || visit == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    return run_call([&] {
        pc_prime_factor converted[PC_MAX_PRIME_FACTORS_U64];
        prime_capacitor::factor_range(first, last, [&](std::uint64_t n, const std::vector<prime_capacitor::PrimeFactor>& found) {
            for (std::size_t index = 0; index < found.size(); ++index) {
                converted[index] = to_c_factor(found[index]);
            }
            return visit(n, converted, found.size(), user_data) == 0;
        });
        return PC_OK;
    });
}

pc_status pc_certified_orders_create(pc_certified_orders** orders) {
    if (orders == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    try {
        *orders = new pc_certified_orders();
        return PC_OK;
    } catch (const std::bad_alloc&) {
        return PC_OUT_OF_MEMORY;
    } catch (...) {
        return PC_INTERNAL_ERROR;
    }
}

void pc_certified_orders_destroy(pc_certified_orders* orders) {
    delete orders;
}

size_t pc_certified_orders_count(const pc_certified_orders* orders) {
    return orders == nullptr ? 0 : orders->claims.size();
}

pc_status pc_certified_orders_add(pc_certified_orders* orders, const char* base, size_t base_length,
                                  const char* order, size_t order_length, const char* const* order_primes,
                                  const size_t* order_prime_lengths, size_t order_prime_count) {
    if (orders == nullptr || order_primes == nullptr || order_prime_count == 0) {
        return PC_INVALID_ARGUMENT;
    }
    if (orders->claims.size() >= PC_MAX_CERTIFIED_ORDERS) {
        return PC_INVALID_ARGUMENT;
    }
    // A number has fewer distinct prime divisors than it has bits, so a
    // longer list cannot be the one this claim needs. Refusing it here stops
    // a count that does not match the array from being walked.
    if (order_prime_count > PC_BIG_INTEGER_MAX_BITS) {
        return PC_INVALID_ARGUMENT;
    }
    prime_capacitor::CertifiedOrder claim;
    const pc_status base_status = read_decimal(base, base_length, PC_BIG_INTEGER_MAX_BITS, claim.base);
    if (base_status != PC_OK) {
        return base_status;
    }
    const pc_status order_status = read_decimal(order, order_length, PC_BIG_INTEGER_MAX_BITS, claim.order);
    if (order_status != PC_OK) {
        return order_status;
    }
    // The claim is built whole before the list grows, so a bad entry anywhere
    // in the list of prime divisors leaves the caller's list as it was.
    return run_call([&] {
        claim.order_primes.reserve(order_prime_count);
        for (size_t index = 0; index < order_prime_count; ++index) {
            const char* const text = order_primes[index];
            const size_t length = order_prime_lengths == nullptr
                                      ? (text == nullptr ? 0 : std::strlen(text))
                                      : order_prime_lengths[index];
            prime_capacitor::BigInteger prime;
            const pc_status prime_status = read_decimal(text, length, PC_BIG_INTEGER_MAX_BITS, prime);
            if (prime_status != PC_OK) {
                return prime_status;
            }
            claim.order_primes.push_back(std::move(prime));
        }
        orders->claims.push_back(std::move(claim));
        return PC_OK;
    });
}

void pc_factor_options_default(pc_factor_options* options) {
    if (options == nullptr) {
        return;
    }
    const prime_capacitor::FactorOptions defaults;
    options->struct_size = sizeof *options;
    options->trial_division_bound = defaults.trial_division_bound;
    options->search_digits = defaults.search_digits;
    options->maximum_proof_bits = static_cast<uint32_t>(defaults.maximum_proof_bits);
    options->thread_count = defaults.thread_count;
    options->certified_orders = nullptr;
}

pc_status pc_factor_decimal(const char* text, size_t text_length, size_t maximum_bits,
                            const pc_factor_options* options, pc_factor_part_visitor visit, void* user_data) {
    if (visit == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    prime_capacitor::BigInteger input;
    const pc_status read_status = read_decimal(text, text_length, maximum_bits, input, PC_BIG_INTEGER_CAPACITY_BITS);
    if (read_status != PC_OK) {
        return read_status;
    }
    prime_capacitor::FactorOptions converted;
    if (options != nullptr) {
        // Only the layout this build knows is accepted. A program built
        // against another version of the header is refused here rather than
        // read as if its struct were this one.
        if (options->struct_size != sizeof *options) {
            return PC_INVALID_ARGUMENT;
        }
        converted.trial_division_bound = options->trial_division_bound;
        converted.search_digits = options->search_digits;
        converted.maximum_proof_bits = options->maximum_proof_bits;
        converted.thread_count = options->thread_count;
    }
    return run_call([&] {
        if (options != nullptr && options->certified_orders != nullptr) {
            converted.certified_orders = options->certified_orders->claims;
        }
        const std::vector<prime_capacitor::FactorPart> parts = prime_capacitor::factor(input, converted);
        for (const prime_capacitor::FactorPart& part : parts) {
            const std::string digits = part.value.to_decimal();
            if (visit(digits.c_str(), digits.size(), static_cast<uint32_t>(part.exponent),
                      static_cast<pc_part_status>(part.status), user_data) != 0) {
                break;
            }
        }
        return PC_OK;
    });
}

pc_status pc_prime_power_u64(uint64_t n, uint64_t* prime, uint32_t* exponent) {
    if (prime == nullptr || exponent == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    const std::optional<prime_capacitor::PrimeFactor> found = prime_capacitor::prime_power(n);
    if (!found) {
        return PC_NO_RESULT;
    }
    *prime = found->prime;
    *exponent = static_cast<uint32_t>(found->exponent);
    return PC_OK;
}

// ### Helpers Modulo A Prime ###

pc_status pc_smallest_nonresidue_u64(uint64_t p, uint64_t* result) {
    return run_search(result, [p] { return std::optional<std::uint64_t>(prime_capacitor::smallest_nonresidue(p)); },
                      true);
}

pc_status pc_sqrt_mod_prime_u64(uint64_t a, uint64_t p, uint64_t* result) {
    return run_search(result, [a, p] { return prime_capacitor::sqrt_mod_prime(a, p); }, true);
}

pc_status pc_kth_root_mod_prime_u64(uint64_t a, uint64_t k, uint64_t p, uint64_t* result) {
    return run_search(result, [a, k, p] { return prime_capacitor::kth_root_mod_prime(a, k, p); }, true);
}

pc_status pc_primitive_root_u64(uint64_t p, uint64_t* result) {
    return run_search(result, [p] { return std::optional<std::uint64_t>(prime_capacitor::primitive_root(p)); },
                      true);
}

// ### Sums Of Squares ###

pc_status pc_two_squares_u64(uint64_t n, uint64_t* x, uint64_t* y) {
    if (x == nullptr || y == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    return run_call([&] {
        const auto found = prime_capacitor::two_squares(n);
        if (!found) {
            return PC_NO_RESULT;
        }
        *x = found->first;
        *y = found->second;
        return PC_OK;
    });
}

pc_status pc_four_squares_u64(uint64_t n, uint64_t squares[4]) {
    if (squares == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    return run_call([&] {
        const std::array<std::uint64_t, 4> found = prime_capacitor::four_squares(n);
        for (std::size_t index = 0; index < found.size(); ++index) {
            squares[index] = found[index];
        }
        return PC_OK;
    });
}

// ### Primes In A Progression ###

pc_status pc_least_prime_in_progression_u64(uint64_t a, uint64_t q, uint64_t* result) {
    return run_search(result, [a, q] { return prime_capacitor::least_prime_in_progression(a, q); }, true);
}

pc_status pc_next_prime_in_progression_u64(uint64_t n, uint64_t a, uint64_t q, uint64_t* result) {
    return run_search(result, [n, a, q] { return prime_capacitor::next_prime_in_progression(n, a, q); }, true);
}

// ### Proven Bounds ###

pc_status pc_prime_count_bounds_u64(uint64_t x, uint64_t* lower, uint64_t* upper) {
    if (lower == nullptr || upper == nullptr) {
        return PC_INVALID_ARGUMENT;
    }
    const prime_capacitor::ProvenBounds bounds = prime_capacitor::prime_count_bounds(x);
    *lower = bounds.lower;
    *upper = bounds.upper;
    return PC_OK;
}

pc_status pc_nth_prime_bounds_u64(uint64_t n, uint64_t* lower, uint64_t* upper) {
    if (lower == nullptr || upper == nullptr || n == 0) {
        return PC_INVALID_ARGUMENT;
    }
    return run_call([&] {
        const prime_capacitor::ProvenBounds bounds = prime_capacitor::nth_prime_bounds(n);
        *lower = bounds.lower;
        *upper = bounds.upper;
        return PC_OK;
    });
}

} // extern "C"
