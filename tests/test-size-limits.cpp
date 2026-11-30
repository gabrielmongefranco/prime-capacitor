/*
This file is part of Prime Capacitor
test-size-limits.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-30
Summary: Tests the size limits of large numbers through the C++ and C
         interfaces: the largest input of the primality functions, 131,072
         bits, is read, written, and tested, and one bit more is refused by
         those functions; a BigInteger holds up to 2,097,152 bits and refuses
         one bit more; the default input limit of BigInteger::from_decimal
         still refuses 1,025 bits; and the C buffer sizes hold the largest
         values written in decimal.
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
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
#  include "special-forms.hpp"
#endif

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::Mode;
using prime_capacitor::big_integer_capacity_bits;
using prime_capacitor::default_maximum_input_bits;
using prime_capacitor::maximum_big_integer_bits;
using test_support::ReferenceWords;

// ### Test Configuration ###

// The size limits as the documentation states them. The tests compare the
// constants with these values, so a change to a limit must also change the
// documentation.
constexpr std::size_t documented_maximum_bits = 131072;
constexpr std::size_t documented_buffer_size = 39458;
constexpr std::size_t documented_default_input_bits = 1024;
constexpr std::size_t documented_capacity_bits = 2097152;
constexpr std::size_t documented_capacity_buffer_size = 631307;

// 2^131072 - 1 has 39,457 decimal digits.
constexpr std::size_t largest_value_digit_count = 39457;

// 2^2097152 - 1 has 631,306 decimal digits, computed separately with the
// integers of Python 3.
constexpr std::size_t capacity_digit_count = 631306;

// The names that exception_thrown_by reports.
const char* const no_exception = "no exception";
const char* const length_error = "std::length_error";
const char* const invalid_argument = "std::invalid_argument";
const char* const other_exception = "another exception";

// ### Helpers ###

/// Runs operation and names the exception it throws. std::length_error and
/// std::invalid_argument are told apart, and InvalidNumberError, which is
/// derived from std::invalid_argument, counts as another exception here.
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
    } catch (const prime_capacitor::InvalidNumberError&) {
        return other_exception;
    } catch (const std::length_error&) {
        return length_error;
    } catch (const std::invalid_argument&) {
        return invalid_argument;
    } catch (...) {
        return other_exception;
    }
    return no_exception;
}

/// A value with every bit set in word_count words: 2^(64 * word_count) - 1.
ReferenceWords all_bits_set(std::size_t word_count) {
    return ReferenceWords(word_count, UINT64_MAX);
}

/// 2^bits - 1 in decimal, from the reference conversion of the test support
/// code, which shares no code with the library.
std::string reference_all_ones_decimal(std::size_t bits) {
    ReferenceWords words = all_bits_set(bits / 64 + 1);
    words.back() = bits % 64 == 0 ? 0 : (std::uint64_t{1} << (bits % 64)) - 1;
    test_support::remove_top_zero_words(words);
    return test_support::reference_decimal_from_words(words);
}

/// Adds 1 to a decimal number whose last digit is not 9.
std::string plus_one_without_carry(std::string text) {
    text.back() = static_cast<char>(text.back() + 1);
    return text;
}

// ### Constants ###

void test_constants() {
    CHECK_EQUAL(maximum_big_integer_bits, documented_maximum_bits);
    CHECK_EQUAL(static_cast<std::size_t>(PC_BIG_INTEGER_MAX_BITS), documented_maximum_bits);
    CHECK_EQUAL(static_cast<std::size_t>(PC_DECIMAL_BUFFER_SIZE), documented_buffer_size);
    CHECK_EQUAL(default_maximum_input_bits, documented_default_input_bits);
    CHECK_EQUAL(big_integer_capacity_bits, documented_capacity_bits);
    CHECK_EQUAL(static_cast<std::size_t>(PC_BIG_INTEGER_CAPACITY_BITS), documented_capacity_bits);
    CHECK_EQUAL(static_cast<std::size_t>(PC_CAPACITY_DECIMAL_BUFFER_SIZE), documented_capacity_buffer_size);

    // The status messages state the limits with the same numbers.
    const std::string too_large_message = pc_status_message(PC_NUMBER_TOO_LARGE);
    CHECK_AT(too_large_message, too_large_message.find("131,072 bits") != std::string::npos);
    const std::string buffer_message = pc_status_message(PC_BUFFER_TOO_SMALL);
    CHECK_AT(buffer_message, buffer_message.find("39,458") != std::string::npos);
}

// ### Largest Value ###

/// 2^131072 - 1 is read, written, and tested in C++ and C, and one bit more
/// is refused by the primality functions and the C interface.
void test_largest_value(const std::string& largest_text) {
    // ### The C Buffer Holds The Largest Value ###
    // The digits and the closing null character fill the buffer exactly.
    CHECK_EQUAL(largest_text.size(), largest_value_digit_count);
    CHECK_EQUAL(largest_text.size() + 1, static_cast<std::size_t>(PC_DECIMAL_BUFFER_SIZE));
    char buffer[PC_DECIMAL_BUFFER_SIZE];
    std::memcpy(buffer, largest_text.c_str(), largest_text.size() + 1);
    CHECK_EQUAL(std::strlen(buffer), largest_value_digit_count);

    // ### Read And Write In C++ ###
    const BigInteger largest = BigInteger::from_decimal(largest_text, maximum_big_integer_bits);
    CHECK_EQUAL(largest.bit_length(), maximum_big_integer_bits);
    CHECK(largest.words() == all_bits_set(maximum_big_integer_bits / 64));
    CHECK_EQUAL(largest.to_decimal(), largest_text);
    CHECK_EQUAL(BigInteger::from_decimal(std::string(buffer), maximum_big_integer_bits), largest);
    CHECK_EQUAL(BigInteger::from_decimal("000" + largest_text, maximum_big_integer_bits), largest);
    CHECK_EQUAL(BigInteger::from_words(all_bits_set(maximum_big_integer_bits / 64)), largest);
    CHECK_EQUAL(BigInteger::power_of_two(maximum_big_integer_bits - 1).minus(1).plus(1),
                BigInteger::power_of_two(maximum_big_integer_bits - 1));

    // ### One Bit More Is Refused As Input ###
    // 2^131072 - 1 ends in the digit 5, so 2^131072 is the same text ending in 6.
    CHECK_EQUAL(largest_text.back(), '5');
    const std::string power_text = plus_one_without_carry(largest_text);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(power_text, maximum_big_integer_bits); }),
                length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(largest_text, maximum_big_integer_bits - 1); }),
                length_error);

    // ### A BigInteger Holds One Bit More ###
    // The primality functions have a lower limit than the class.
    const BigInteger one_bit_more = largest.plus(1);
    CHECK_EQUAL(one_bit_more, BigInteger::power_of_two(maximum_big_integer_bits));
    CHECK_EQUAL(one_bit_more.bit_length(), maximum_big_integer_bits + 1);
    CHECK_EQUAL(BigInteger::from_decimal(power_text, maximum_big_integer_bits + 1), one_bit_more);
    CHECK_EQUAL(one_bit_more.to_decimal(), power_text);
    ReferenceWords one_more_word = all_bits_set(maximum_big_integer_bits / 64);
    one_more_word.push_back(1);
    CHECK_EQUAL(BigInteger::from_words(one_more_word).bit_length(), maximum_big_integer_bits + 1);

    // ### Read In C ###
    // 2^131072 - 1 is divisible by 3, so the test is quick.
    bool c_result = true;
    CHECK_EQUAL(pc_is_prime_decimal(buffer, largest_text.size(), PC_BIG_INTEGER_MAX_BITS, &c_result), PC_OK);
    CHECK_EQUAL(c_result, false);
    c_result = true;
    CHECK_EQUAL(pc_is_prime_decimal_threads(buffer, largest_text.size(), PC_BIG_INTEGER_MAX_BITS, 4, &c_result), PC_OK);
    CHECK_EQUAL(c_result, false);
    CHECK_EQUAL(pc_is_prime_decimal(buffer, largest_text.size(), PC_BIG_INTEGER_MAX_BITS - 1, &c_result),
                PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(pc_is_prime_decimal(power_text.data(), power_text.size(), PC_BIG_INTEGER_MAX_BITS, &c_result),
                PC_NUMBER_TOO_LARGE);
    CHECK_EQUAL(pc_is_prime_decimal(buffer, largest_text.size(), PC_BIG_INTEGER_MAX_BITS + 1, &c_result),
                PC_INVALID_ARGUMENT);

    // ### The Primality Functions Refuse One Bit More ###
    // Every overload refuses more than 131,072 bits, for even and odd values
    // from 131,073 bits up to the capacity of a BigInteger.
    const BigInteger odd_one_bit_more = one_bit_more.plus(1);
    const BigInteger beyond[] = {one_bit_more, odd_one_bit_more, largest.plus(largest),
                                 BigInteger::from_words(all_bits_set(big_integer_capacity_bits / 64))};
    for (const BigInteger& n : beyond) {
        const std::string label = std::to_string(n.bit_length()) + " bits";
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::is_prime(n); }), length_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::is_prime(n, Mode::strict); }), length_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::is_prime(n, Mode::standard, 4); }),
                       length_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::is_prime_bounded_base(n); }), length_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::is_prime_bounded_base(n, 2); }),
                       length_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::next_prime(n); }), length_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::next_prime(n, Mode::strict, 3); }),
                       length_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::previous_prime(n); }), length_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::previous_prime(n, Mode::standard, 2); }),
                       length_error);
        // The thread count is checked first, as for every other input.
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { prime_capacitor::is_prime(n, Mode::standard, 65); }),
                       invalid_argument);
    }

    // A maximum above the capacity is a mistake by the caller, not in the text.
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(largest_text, big_integer_capacity_bits + 1); }),
                invalid_argument);

    // ### Functions At The Limit ###
    CHECK_EQUAL(prime_capacitor::is_prime(largest), false);
    CHECK_EQUAL(prime_capacitor::is_prime(largest, Mode::strict, 4), false);
    CHECK_EQUAL(prime_capacitor::is_prime_bounded_base(BigInteger::power_of_two(maximum_big_integer_bits - 1)), false);
    // Every prime above 2^131072 - 3 has more than 131,072 bits. 2^131072 - 1
    // is divisible by 3, so the searches reach the limit after one candidate.
    const BigInteger below_largest = largest.minus(2);
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::next_prime(largest); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::next_prime(below_largest, Mode::standard, 4); }),
                length_error);
    const std::string below_largest_text = below_largest.to_decimal();
    CHECK_EQUAL(pc_next_prime_decimal_threads(below_largest_text.data(), below_largest_text.size(),
                                              PC_BIG_INTEGER_MAX_BITS, 2, buffer, sizeof(buffer)),
                PC_NUMBER_TOO_LARGE);

#if PRIME_CAPACITOR_TEST_INTERNAL_FUNCTIONS
    // 131,072 is not prime, so 2^131072 - 1 is decided without the
    // Lucas-Lehmer test, and it is not a Proth number.
    using prime_capacitor::detail::decide_mersenne_number;
    using prime_capacitor::detail::decide_proth_number;
    CHECK_EQUAL(decide_mersenne_number(largest.words().data(), largest.words().size()), std::optional<bool>(false));
    CHECK(!decide_proth_number(largest.words().data(), largest.words().size()).has_value());
#endif
}

// ### Capacity Of A BigInteger ###

/// 2^2097152 - 1 is held, written, and read back, and each operation that
/// would make a value of 2,097,153 bits or more refuses it.
void test_capacity() {
    const BigInteger largest = BigInteger::from_words(all_bits_set(big_integer_capacity_bits / 64));
    CHECK_EQUAL(largest.bit_length(), big_integer_capacity_bits);

    // ### The Buffer Holds The Largest Value ###
    const std::string text = largest.to_decimal();
    CHECK_EQUAL(text.size(), capacity_digit_count);
    CHECK_EQUAL(text.size() + 1, static_cast<std::size_t>(PC_CAPACITY_DECIMAL_BUFFER_SIZE));
    std::vector<char> buffer(PC_CAPACITY_DECIMAL_BUFFER_SIZE);
    std::memcpy(buffer.data(), text.c_str(), text.size() + 1);
    CHECK_EQUAL(std::strlen(buffer.data()), capacity_digit_count);
    CHECK_EQUAL(BigInteger::from_decimal(buffer.data(), big_integer_capacity_bits), largest);

    // ### One Bit More Is Refused ###
    // 2^2097152 - 1 ends in the digit 5, so 2^2097152 is the same text ending in 6.
    CHECK_EQUAL(text.back(), '5');
    const std::string power_text = plus_one_without_carry(text);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(power_text, big_integer_capacity_bits); }),
                length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(text, big_integer_capacity_bits - 1); }),
                length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::power_of_two(big_integer_capacity_bits); }), length_error);
    CHECK_EQUAL(BigInteger::power_of_two(big_integer_capacity_bits - 1).bit_length(), big_integer_capacity_bits);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(1); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(largest); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.times(2); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.times(BigInteger(3)); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.shifted_left(1); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger(1).shifted_left(big_integer_capacity_bits); }), length_error);
    ReferenceWords too_many_words = all_bits_set(big_integer_capacity_bits / 64);
    too_many_words.push_back(1);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_words(too_many_words); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(text, big_integer_capacity_bits + 1); }),
                invalid_argument);

    // ### Operations That Stay Within The Capacity ###
    CHECK_EQUAL(largest.minus(1).plus(1), largest);
    CHECK_EQUAL(largest.shifted_right(1).times(2).plus(1), largest);
    CHECK_EQUAL(BigInteger::power_of_two(big_integer_capacity_bits - 1).minus(1).shifted_left(1).plus(1), largest);
}

// ### Default Input Limit ###

/// BigInteger::from_decimal accepts 1,024 bits when no maximum is given, and
/// refuses 1,025 bits, even though the library holds far larger values.
void test_default_input_limit() {
    const std::string largest_default_text = reference_all_ones_decimal(default_maximum_input_bits);
    const BigInteger largest_default = BigInteger::from_decimal(largest_default_text);
    CHECK_EQUAL(largest_default.bit_length(), default_maximum_input_bits);
    CHECK_EQUAL(largest_default.to_decimal(), largest_default_text);

    // 2^1024 - 1 ends in the digit 5, so 2^1024 is the same text ending in 6.
    CHECK_EQUAL(largest_default_text.back(), '5');
    const std::string one_bit_more = plus_one_without_carry(largest_default_text);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(one_bit_more); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal("0" + one_bit_more); }), length_error);
    CHECK_EQUAL(BigInteger::from_decimal(one_bit_more, default_maximum_input_bits + 1).bit_length(),
                default_maximum_input_bits + 1);
    CHECK_EQUAL(BigInteger::from_decimal(one_bit_more, maximum_big_integer_bits),
                BigInteger::power_of_two(default_maximum_input_bits));

    // 2^1025 - 1, written by the library, is refused as text too.
    const std::string next_size_text = BigInteger::power_of_two(1025).minus(1).to_decimal();
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(next_size_text); }), length_error);
}

void run_tests() {
    test_constants();
    test_largest_value(reference_all_ones_decimal(maximum_big_integer_bits));
    test_capacity();
    test_default_input_limit();
}

} // namespace

int main() {
    return test_support::run("test-size-limits", run_tests);
}
