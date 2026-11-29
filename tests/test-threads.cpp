/*
This file is part of Prime Capacitor
test-threads.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Tests that the functions for large numbers give the same answers for
         every thread count, on primes, composite numbers, and strong
         pseudoprimes of 78 to 700 bits, through the C++ and C interfaces.
         Also tests the checks of the thread count, the report of thread
         support, searches near 2^512 with four threads, and the
         bounded-base test with a few bases at a time, which reaches later
         chunks of bases and more threads than groups of bases. The quick
         tier uses smaller primes; --long adds the primes of 512 to 700 bits
         and the larger primes from the test vectors.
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

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
#  include <thread>
#endif

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#  include "big-primality.hpp"
#endif

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::Mode;
using prime_capacitor::all_processors;
using prime_capacitor::maximum_thread_count;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.
// Composite numbers and strong pseudoprimes of every size are in both tiers,
// because they fail after a few groups of bases. The quick tier uses fewer
// and smaller primes, which run every base.

// The thread counts that every check compares. 1 runs on the calling thread
// only, 3 shares the groups of bases unevenly, and all_processors (0) uses
// one thread for each processor that the computer reports.
constexpr unsigned thread_counts[] = {1, 2, 3, 4, all_processors};

// Thread counts above maximum_thread_count, which every function must refuse.
constexpr unsigned invalid_thread_counts[] = {maximum_thread_count + 1, 1000u, std::numeric_limits<unsigned>::max()};

// The rows of the big-integer test vectors from smallest_vector_bits to
// largest_vector_bits bits are checked as well as the chosen numbers.
const char* const vectors_file_name = "test-vectors-big.csv";
const char* const vectors_file_header = "value,isprime,previous-prime,next-prime,category";
constexpr std::size_t smallest_vector_bits = 78;
constexpr std::size_t largest_vector_bits = 700;

// Proving a prime takes the most time, so primes get fewer checks than
// composite numbers. A composite number runs every function with every thread
// count. A prime of up to this many bits runs is_prime and
// is_prime_bounded_base with every count, strict mode with 2 threads, and the C
// function with 4. A larger prime runs is_prime_bounded_base with 3 threads and
// is_prime with all_processors only.
constexpr TierValue<std::size_t> every_count_maximum_prime_bits{128, 256};

// Primes in the test vectors above this many bits are left out, because the
// chosen numbers already hold larger primes: 2^521 - 1 in both tiers, and
// primes of 512, 607, and 700 bits in the long tier.
constexpr TierValue<std::size_t> largest_vector_prime_bits{192, 400};

// The rows of the test vectors in range must number at least this many. The
// quick tier leaves out the primes above 192 bits.
constexpr TierValue<std::size_t> minimum_vector_number_count{150, 200};

// The small-chunk tests set the chunk size through an internal function, so
// these settings exist only in builds that test internal functions.
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
// The library lists 2^16 bases at a time, and only numbers of 1,308 bits or
// more have that many. These chunk sizes make numbers of a few hundred bits
// reach every chunk after the first. The bases run in groups of four with the
// scalar arithmetic and in groups of eight with the IFMA kernels. A chunk of 4
// or 5 bases holds one or two groups of four, or one short group of eight, so
// fewer groups remain than threads. With 8, the second chunk starts at base
// 29, so the strong pseudoprimes fail in a later chunk. With 12, each chunk
// leaves two or three groups of four for the threads, and with 20, two or
// three groups of eight.
constexpr std::size_t small_chunk_sizes[] = {4, 5, 8, 12, 20};

// The thread counts used with the small chunks, up to the largest allowed.
constexpr unsigned small_chunk_thread_counts[] = {1, 2, 3, maximum_thread_count};

// Small chunks start a new set of threads for each chunk, so primes, which
// run every chunk, are checked with them only up to this many bits.
constexpr TierValue<std::size_t> small_chunk_maximum_prime_bits{96, 160};
#endif

/// A number to check, with a name for failure messages and the right answer.
struct NamedNumber {
    std::string name;
    BigInteger value;
    bool is_prime;
};

// ### Helpers ###

/// 2^exponent - 1.
BigInteger mersenne_number(std::size_t exponent) {
    return BigInteger::power_of_two(exponent).minus(1);
}

/// a * b, with the slow reference multiplication of the test support code.
BigInteger product(const BigInteger& a, const BigInteger& b) {
    return BigInteger::from_words(test_support::multiply_words(a.words(), b.words()));
}

/// Returns true when operation throws std::invalid_argument.
template <typename Operation>
bool throws_invalid_argument(Operation&& operation) {
    try {
        operation();
    } catch (const std::invalid_argument&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

std::string with_count(const std::string& name, unsigned thread_count) {
    return name + " with thread count " + std::to_string(thread_count);
}

// ### Numbers To Check ###

/// Numbers chosen for the way they reach the threads. A strong pseudoprime to
/// many bases fails only in a later group of bases, which runs on the extra
/// threads, and a prime runs every group of bases.
std::vector<NamedNumber> chosen_numbers() {
    std::vector<NamedNumber> numbers;
    // Strong pseudoprimes to every prime base up to 37 and up to 41. They
    // fail at 41 and 43, in the third group of bases after base 2.
    numbers.push_back({"318665857834031151167461", BigInteger::from_decimal("318665857834031151167461"), false});
    numbers.push_back({"3317044064679887385961981", BigInteger::from_decimal("3317044064679887385961981"), false});

    // Mersenne primes. is_prime proves them with the Lucas-Lehmer test, and
    // is_prime_bounded_base with every base on the threads.
    for (const std::size_t exponent : {89u, 127u, 521u}) {
        numbers.push_back({"2^" + std::to_string(exponent) + " - 1", mersenne_number(exponent), true});
    }

    // 2^701 - 1 is composite although 701 is prime. Every such Mersenne
    // number passes the Miller-Rabin test with base 2, because 2^p = 1
    // modulo 2^p - 1 and p divides (2^p - 2) / 2.
    numbers.push_back({"2^701 - 1", mersenne_number(701), false});

    // The primes on each side of 2^512, the largest prime below 2^700, and
    // another Mersenne prime. Each takes up to a second without the IFMA
    // kernels, so only the long tier checks them here. The searches near
    // 2^512 prove the primes next to 2^512 in both tiers.
    if (test_support::long_tier()) {
        numbers.push_back({"2^512 - 569", BigInteger::power_of_two(512).minus(569), true});
        numbers.push_back({"2^512 + 75", BigInteger::power_of_two(512).plus(75), true});
        numbers.push_back({"2^700 - 1113", BigInteger::power_of_two(700).minus(1113), true});
        numbers.push_back({"2^607 - 1", mersenne_number(607), true});
    }

    // A 696-bit product of two Mersenne primes, with no factor below 2^89.
    numbers.push_back({"(2^89 - 1) * (2^607 - 1)", product(mersenne_number(89), mersenne_number(607)), false});

    // The Fermat number F9 = 2^512 + 1 is composite and passes base 2.
    numbers.push_back({"2^512 + 1", BigInteger::power_of_two(512).plus(1), false});
    return numbers;
}

/// The rows of the big-integer test vectors from smallest_vector_bits to
/// largest_vector_bits bits. A row that cannot be read records a failed check.
std::vector<NamedNumber> numbers_from_test_vectors() {
    std::vector<NamedNumber> numbers;
    test_support::CsvRows rows;
    if (!test_support::load_dataset(vectors_file_name, vectors_file_header, rows)) {
        return numbers;
    }
    std::size_t strong_pseudoprime_count = 0;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const std::vector<std::string>& fields = rows[index];
        const std::string row_label = std::string(vectors_file_name) + " row " + std::to_string(index + 1);
        BigInteger value;
        try {
            value = BigInteger::from_decimal(fields[0], prime_capacitor::maximum_big_integer_bits);
        } catch (const std::exception&) {
            test_support::report_failure(vectors_file_name, 0, row_label,
                                         "The value is not a whole number of up to 131,072 bits. "
                                         "Restore the file from the repository.");
            continue;
        }
        if (fields[1] != "0" && fields[1] != "1") {
            test_support::report_failure(vectors_file_name, 0, row_label,
                                         "The prime flag is \"" + fields[1] +
                                             "\", but it must be 0 or 1. Restore the file from the repository.");
            continue;
        }
        const std::size_t bits = value.bit_length();
        const bool is_prime = fields[1] == "1";
        if (bits < smallest_vector_bits || bits > largest_vector_bits ||
            (is_prime && bits > largest_vector_prime_bits.value())) {
            continue;
        }
        if (fields[4] == "strong-pseudoprime") {
            ++strong_pseudoprime_count;
        }
        numbers.push_back({fields[0] + " (" + fields[4] + ")", value, is_prime});
    }
    // The file holds strong pseudoprimes of 79, 82, 186, 261, and 331 bits.
    CHECK_AT(strong_pseudoprime_count, strong_pseudoprime_count >= 5);
    return numbers;
}

// ### Same Answers For Every Thread Count ###

/// Checks one number with the thread counts that its kind and size call for.
void check_number(const NamedNumber& number) {
    const BigInteger& n = number.value;
    const bool composite = !number.is_prime;
    const bool small_prime = number.is_prime && n.bit_length() <= every_count_maximum_prime_bits.value();
    const std::string text = n.to_decimal();
    for (const unsigned count : thread_counts) {
        const std::string label = with_count(number.name, count);
        if (composite || small_prime || count == 3) {
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime_bounded_base(n, count), number.is_prime);
        }
        if (composite || small_prime || count == all_processors) {
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::standard, count), number.is_prime);
        }
        if (composite || (small_prime && count == 2)) {
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::strict, count), number.is_prime);
        }
        if (composite || (small_prime && count == 4)) {
            bool c_result = !number.is_prime;
            CHECK_EQUAL_AT(label,
                           pc_is_prime_decimal_threads(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, count,
                                                       &c_result),
                           PC_OK);
            CHECK_EQUAL_AT(label, c_result, number.is_prime);
        }
    }
}

void test_same_answers() {
    for (const NamedNumber& number : chosen_numbers()) {
        check_number(number);
    }
    const std::vector<NamedNumber> vector_numbers = numbers_from_test_vectors();
    CHECK_AT(vector_numbers.size(), vector_numbers.size() >= minimum_vector_number_count.value());
    for (const NamedNumber& number : vector_numbers) {
        check_number(number);
    }
}

// ### Thread Count Checks ###

/// A thread count above the maximum is refused for every input, including
/// inputs below 2^64 that never use a thread, and the output of a C function
/// is left as it was.
void test_invalid_thread_counts() {
    const BigInteger inputs[] = {BigInteger(97), BigInteger::power_of_two(64).plus(13),
                                 BigInteger::from_decimal("3317044064679887385961981")};
    for (const unsigned count : invalid_thread_counts) {
        for (const BigInteger& n : inputs) {
            const std::string label = with_count(n.to_decimal(), count);
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::is_prime(n, Mode::standard, count); }));
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::is_prime(n, Mode::strict, count); }));
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::is_prime_bounded_base(n, count); }));
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::next_prime(n, Mode::standard, count); }));
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::next_prime(n, Mode::strict, count); }));
            CHECK_AT(label,
                     throws_invalid_argument([&] { prime_capacitor::previous_prime(n, Mode::standard, count); }));
            CHECK_AT(label, throws_invalid_argument([&] { prime_capacitor::previous_prime(n, Mode::strict, count); }));

            const std::string text = n.to_decimal();
            bool c_result = true;
            CHECK_EQUAL_AT(label,
                           pc_is_prime_decimal_threads(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, count,
                                                       &c_result),
                           PC_INVALID_ARGUMENT);
            CHECK_AT(label, c_result);
            char buffer[PC_DECIMAL_BUFFER_SIZE];
            buffer[0] = '#';
            buffer[1] = '\0';
            CHECK_EQUAL_AT(label,
                           pc_next_prime_decimal_threads(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, count,
                                                         buffer, sizeof(buffer)),
                           PC_INVALID_ARGUMENT);
            CHECK_EQUAL_AT(label,
                           pc_prev_prime_decimal_threads(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, count,
                                                         buffer, sizeof(buffer)),
                           PC_INVALID_ARGUMENT);
            CHECK_EQUAL_AT(label, std::string(buffer), "#");
        }
    }

    // The message names the accepted range, so a caller can fix the count.
    try {
        prime_capacitor::is_prime(BigInteger(97), Mode::standard, maximum_thread_count + 1);
        CHECK(false);
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        CHECK_AT(message, message.find("from 1 to 64") != std::string::npos);
    }

    // The largest count is accepted.
    const BigInteger strong_pseudoprime = BigInteger::from_decimal("318665857834031151167461");
    CHECK_EQUAL(prime_capacitor::is_prime(strong_pseudoprime, Mode::standard, maximum_thread_count), false);
    CHECK_EQUAL(prime_capacitor::is_prime_bounded_base(mersenne_number(127), maximum_thread_count), true);
    bool c_result = false;
    CHECK_EQUAL(pc_is_prime_decimal_threads("170141183460469231731687303715884105727", 39, PC_BIG_INTEGER_MAX_BITS,
                                            PC_MAX_THREAD_COUNT, &c_result),
                PC_OK);
    CHECK_EQUAL(c_result, true);
}

void test_thread_support_report() {
    // The build system tells this test whether the library was built with threads.
    CHECK_EQUAL(pc_threads_supported(), PRIME_CAPACITOR_TEST_THREADS_SUPPORTED != 0);
    CHECK_EQUAL(maximum_thread_count, 64u);
    CHECK_EQUAL(static_cast<unsigned>(PC_MAX_THREAD_COUNT), maximum_thread_count);
    CHECK_EQUAL(all_processors, 0u);
    CHECK_EQUAL(static_cast<unsigned>(PC_ALL_PROCESSORS), all_processors);
}

// ### Small Chunks Of Bases ###

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS

/// The bounded-base test gives the same answers when it lists only a few
/// bases at a time, for every thread count. Primes above
/// small_chunk_maximum_prime_bits are left out to keep the test short.
void test_small_chunks() {
    std::vector<NamedNumber> numbers = chosen_numbers();
    const std::vector<NamedNumber> vector_numbers = numbers_from_test_vectors();
    numbers.insert(numbers.end(), vector_numbers.begin(), vector_numbers.end());
    std::size_t checked_count = 0;
    for (const NamedNumber& number : numbers) {
        const BigInteger& n = number.value;
        // The internal test needs an odd number; the public functions reject
        // even numbers before they call it.
        if ((n.words()[0] & 1u) == 0 ||
            (number.is_prime && n.bit_length() > small_chunk_maximum_prime_bits.value())) {
            continue;
        }
        ++checked_count;
        for (const std::size_t chunk_size : small_chunk_sizes) {
            for (const unsigned count : small_chunk_thread_counts) {
                const std::string label = with_count(number.name, count) + " and chunks of " +
                                          std::to_string(chunk_size) + " bases";
                CHECK_EQUAL_AT(label, prime_capacitor::detail::passes_bounded_base_test(n.words(), count, chunk_size),
                               number.is_prime);
            }
        }
    }
    CHECK_AT(checked_count, checked_count >= 100);

    // A chunk size of 0 would list no bases, so it is refused.
    CHECK(throws_invalid_argument(
        [] { prime_capacitor::detail::passes_bounded_base_test(mersenne_number(89).words(), 1, 0); }));
}

#endif

// ### Searches With Four Threads ###

/// The searches near 2^512 with four threads. Each one proves one 512-bit
/// prime with the bounded-base test.
void test_searches_with_four_threads() {
    constexpr unsigned four_threads = 4;
    const BigInteger power = BigInteger::power_of_two(512);
    const BigInteger prime_above = power.plus(75);
    const BigInteger prime_below = power.minus(569);
    const BigInteger second_prime_above = power.plus(145);

    CHECK_EQUAL(prime_capacitor::next_prime(power, Mode::standard, four_threads), prime_above);
    CHECK_EQUAL(prime_capacitor::previous_prime(power, Mode::strict, four_threads),
                std::optional<BigInteger>(prime_below));

    // The C search writes the same prime that the C++ search returns.
    const std::string text = prime_above.to_decimal();
    char buffer[PC_DECIMAL_BUFFER_SIZE];
    buffer[0] = '\0';
    CHECK_EQUAL(pc_next_prime_decimal_threads(text.data(), text.size(), PC_BIG_INTEGER_MAX_BITS, four_threads, buffer,
                                              sizeof(buffer)),
                PC_OK);
    CHECK_EQUAL(std::string(buffer), second_prime_above.to_decimal());
}

// ### Several Callers At Once ###

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED

/// Two threads of this program each call the library with two threads of
/// its own, on the same numbers, and both get the right answers.
void test_several_callers() {
    const std::vector<NamedNumber> numbers = chosen_numbers();
    std::vector<int> wrong_answers(2, 0);
    const auto check_all = [&numbers](int& wrong_answer_count) {
        for (const NamedNumber& number : numbers) {
            if (number.value.bit_length() > every_count_maximum_prime_bits.value()) {
                continue;
            }
            if (prime_capacitor::is_prime_bounded_base(number.value, 2) != number.is_prime) {
                ++wrong_answer_count;
            }
        }
    };
    std::thread other_caller(check_all, std::ref(wrong_answers[1]));
    check_all(wrong_answers[0]);
    other_caller.join();
    CHECK_EQUAL(wrong_answers[0], 0);
    CHECK_EQUAL(wrong_answers[1], 0);
}

#endif

void run_tests() {
    test_thread_support_report();
    test_invalid_thread_counts();
    test_same_answers();
    test_searches_with_four_threads();
#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    test_small_chunks();
#endif
#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
    test_several_callers();
#endif
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-threads", argument_count, arguments, run_tests);
}
