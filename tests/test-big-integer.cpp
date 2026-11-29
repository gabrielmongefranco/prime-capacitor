/*
This file is part of Prime Capacitor
test-big-integer.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Tests the BigInteger class: reading and writing decimal text, building
         values from 64-bit words and powers of two, adding and subtracting,
         comparing, and the exact exception for every input that is malformed
         or too large, including very long text.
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
#include <cstdio>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::maximum_big_integer_bits;
using test_support::ReferenceWords;
using OptionalNumber = std::optional<std::uint64_t>;

// ### Test Configuration ###

// The pseudo-random values come from this seed, so every run tests the same values.
constexpr std::uint64_t random_seed = 20261129;

// The number of pseudo-random values in the round-trip and arithmetic tests.
constexpr std::size_t random_value_count = 300;

// The length of the longest texts: ten million characters.
constexpr std::size_t very_long_text_length = 10000000;

// The number of leading zeros in the test of a long valid text.
constexpr std::size_t long_zero_count = 1000000;

// Rejecting or reading a very long text must take less than this. The text is
// checked before any arithmetic, so an optimized build needs about 10
// milliseconds for ten million characters, while converting ten million
// digits would take minutes. The limit leaves room for sanitizer builds and
// slow computers.
constexpr double maximum_long_text_milliseconds = 1000.0;

// The number of decimal digits in 2^131072 - 1, the largest value.
constexpr std::size_t largest_value_digit_count = PC_DECIMAL_BUFFER_SIZE - 1;

// The tests that try every power of two or of ten, and the pseudo-random
// values, stay at or below this many bits. Each step of those tests costs time
// in proportion to the size of the number or more, so going up to the maximum
// would take hours. The values at the maximum are tested on their own.
constexpr std::size_t exhaustive_check_bits = 4096;

// The number of decimal digits in 2^4096 - 1.
constexpr std::size_t exhaustive_check_digit_count = 1234;

// The names that exception_thrown_by reports.
const char* const no_exception = "no exception";
const char* const invalid_number_error = "InvalidNumberError";
const char* const invalid_argument_error = "std::invalid_argument";
const char* const length_error = "std::length_error";
const char* const domain_error = "std::domain_error";

static_assert(std::is_base_of_v<std::invalid_argument, prime_capacitor::InvalidNumberError>,
              "callers that catch std::invalid_argument must also catch InvalidNumberError");

// ### Helpers ###

/// Runs an operation and names the exception it throws, or "no exception".
/// The more specific types are caught first, so InvalidNumberError is not
/// reported as std::invalid_argument. Every message of the library must be a
/// sentence that says what to do, so it must not be empty and must end with a
/// period.
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    std::string kind;
    std::string message;
    try {
        operation();
        return no_exception;
    } catch (const prime_capacitor::InvalidNumberError& error) {
        kind = invalid_number_error;
        message = error.what();
    } catch (const std::invalid_argument& error) {
        kind = invalid_argument_error;
        message = error.what();
    } catch (const std::length_error& error) {
        kind = length_error;
        message = error.what();
    } catch (const std::domain_error& error) {
        kind = domain_error;
        message = error.what();
    } catch (const std::exception& error) {
        kind = std::string("another exception: ") + error.what();
        message = error.what();
    } catch (...) {
        return "an exception of an unknown type";
    }
    CHECK_AT(kind, !message.empty() && message.back() == '.');
    return kind;
}

/// The time an operation takes, in milliseconds.
template <typename Operation>
double milliseconds_taken(Operation&& operation) {
    const auto start = std::chrono::steady_clock::now();
    operation();
    const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
    return elapsed.count();
}

/// Text for a failure message that shows every byte: printable ASCII as it
/// is and every other byte as \xNN. A long text is shortened.
std::string printable(std::string_view text) {
    constexpr std::size_t shown_length = 40;
    std::string shown;
    for (std::size_t index = 0; index < text.size() && index < shown_length; ++index) {
        const unsigned char byte = static_cast<unsigned char>(text[index]);
        if (byte >= 0x20 && byte < 0x7F) {
            shown.push_back(static_cast<char>(byte));
        } else {
            char escaped[8];
            std::snprintf(escaped, sizeof(escaped), "\\x%02X", static_cast<unsigned>(byte));
            shown += escaped;
        }
    }
    if (text.size() > shown_length) {
        shown += "... (" + std::to_string(text.size()) + " characters)";
    }
    return shown;
}

/// A value of count words that all have every bit set: 2^(64 * count) - 1.
ReferenceWords all_bits_set(std::size_t count) {
    return ReferenceWords(count, UINT64_MAX);
}

/// A pseudo-random value with exactly this many bits. Some words below the
/// top one are set to zero or to all ones, because those words are easy to
/// mishandle in a conversion.
ReferenceWords random_words_with_bits(test_support::RandomGenerator& random, std::size_t bits) {
    ReferenceWords words((bits + 63) / 64);
    for (std::uint64_t& word : words) {
        const std::uint64_t choice = random.next_below(8);
        word = choice == 0 ? 0 : choice == 1 ? UINT64_MAX : random.next();
    }
    words.back() = random.next_with_bits(static_cast<unsigned>((bits - 1) % 64 + 1));
    return words;
}

// ### Reference Decimal Arithmetic ###

// Decimal text is a different representation from the words that the
// library uses, so these give independent expected values.

/// Removes leading zeros and keeps at least one digit.
std::string without_leading_zeros(const std::string& text) {
    const std::size_t first = text.find_first_not_of('0');
    return first == std::string::npos ? std::string("0") : text.substr(first);
}

/// a + b, for decimal text with no leading zeros.
std::string decimal_add(const std::string& a, const std::string& b) {
    std::string reversed;
    int carry = 0;
    for (std::size_t index = 0; index < a.size() || index < b.size() || carry != 0; ++index) {
        int digit = carry;
        if (index < a.size()) {
            digit += a[a.size() - 1 - index] - '0';
        }
        if (index < b.size()) {
            digit += b[b.size() - 1 - index] - '0';
        }
        reversed.push_back(static_cast<char>('0' + digit % 10));
        carry = digit / 10;
    }
    return without_leading_zeros(std::string(reversed.rbegin(), reversed.rend()));
}

/// a - b, for decimal text with no leading zeros and a at least b.
std::string decimal_subtract(const std::string& a, const std::string& b) {
    std::string reversed;
    int borrow = 0;
    for (std::size_t index = 0; index < a.size(); ++index) {
        int digit = (a[a.size() - 1 - index] - '0') - borrow;
        if (index < b.size()) {
            digit -= b[b.size() - 1 - index] - '0';
        }
        borrow = digit < 0 ? 1 : 0;
        reversed.push_back(static_cast<char>('0' + (digit < 0 ? digit + 10 : digit)));
    }
    return without_leading_zeros(std::string(reversed.rbegin(), reversed.rend()));
}

/// Compares decimal text with no leading zeros: -1, 0, or 1.
int decimal_compare(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) {
        return a.size() < b.size() ? -1 : 1;
    }
    return a < b ? -1 : (a == b ? 0 : 1);
}

/// 2^exponent in decimal. The value is kept in pieces of nine decimal
/// digits, lowest piece first, and multiplied by 2^29 or a smaller power of
/// two until the exponent is used up. A piece times 2^29 plus a carry stays
/// below 2^64.
std::string reference_power_of_two_decimal(std::size_t exponent) {
    constexpr std::uint64_t piece_base = 1000000000u;
    std::vector<std::uint64_t> pieces = {1};
    for (std::size_t remaining = exponent; remaining > 0;) {
        const unsigned shift = static_cast<unsigned>(remaining < 29 ? remaining : 29);
        std::uint64_t carry = 0;
        for (std::uint64_t& piece : pieces) {
            const std::uint64_t value = (piece << shift) + carry;
            piece = value % piece_base;
            carry = value / piece_base;
        }
        while (carry != 0) {
            pieces.push_back(carry % piece_base);
            carry /= piece_base;
        }
        remaining -= shift;
    }
    std::string text = std::to_string(pieces.back());
    for (std::size_t index = pieces.size() - 1; index-- > 0;) {
        const std::string piece_text = std::to_string(pieces[index]);
        text += std::string(9 - piece_text.size(), '0') + piece_text;
    }
    return text;
}

/// -1, 0, or 1 for a negative, zero, or positive comparison result.
int sign_of(int comparison) {
    return comparison < 0 ? -1 : (comparison > 0 ? 1 : 0);
}

// ### Construction And Small Values ###

void test_small_values() {
    const BigInteger zero;
    CHECK(zero.words().empty());
    CHECK_EQUAL(zero.bit_length(), 0u);
    CHECK_EQUAL(zero.to_decimal(), "0");
    CHECK_EQUAL(zero.to_uint64(), 0u);
    CHECK_EQUAL(BigInteger(0), zero);
    CHECK(BigInteger(0).words().empty());

    const std::uint64_t values[] = {1, 2, 3, 7, 8, 255, 256, 4294967295u, 4294967296u, std::uint64_t{1} << 63,
                                    UINT64_MAX - 1, UINT64_MAX};
    for (const std::uint64_t value : values) {
        const BigInteger number(value);
        CHECK_AT(value, number.words() == ReferenceWords{value});
        CHECK_EQUAL_AT(value, number.bit_length(), test_support::bit_length_of_words({value}));
        CHECK_EQUAL_AT(value, number.to_decimal(), std::to_string(value));
        CHECK_EQUAL_AT(value, number.to_uint64(), value);
        CHECK_EQUAL_AT(value, BigInteger::from_decimal(std::to_string(value)), number);
    }
    CHECK_EQUAL(BigInteger(UINT64_MAX).bit_length(), 64u);
    CHECK_EQUAL(BigInteger(UINT64_MAX).to_decimal(), "18446744073709551615");
}

// ### Decimal Text ###

/// A decimal text and the words of its value, worked out by hand.
struct KnownValue {
    const char* text;
    ReferenceWords words;
};

void test_known_decimal_values() {
    const KnownValue known_values[] = {
        {"0", {}},
        {"1", {1}},
        {"10", {10}},
        {"4294967296", {std::uint64_t{1} << 32}},
        {"18446744073709551615", {UINT64_MAX}},
        {"18446744073709551616", {0, 1}},
        {"18446744073709551629", {13, 1}}, // The smallest prime above 2^64.
        {"1000000000000000000000", {0x35C9ADC5DEA00000u, 0x36}}, // 10^21
        {"340282366920938463463374607431768211455", {UINT64_MAX, UINT64_MAX}},
        {"340282366920938463463374607431768211456", {0, 0, 1}},
        {"340282366920938463463374607431768211507", {51, 0, 1}}, // The smallest prime above 2^128.
    };
    for (const KnownValue& known : known_values) {
        const std::string text = known.text;
        const BigInteger parsed = BigInteger::from_decimal(text, maximum_big_integer_bits);

        // The reference conversions must agree with the hand-worked words first.
        CHECK_AT(text, test_support::reference_words_from_decimal(text) == known.words);
        CHECK_EQUAL_AT(text, test_support::reference_decimal_from_words(known.words), text);

        CHECK_AT(text, parsed.words() == known.words);
        CHECK_EQUAL_AT(text, parsed.to_decimal(), text);
        CHECK_EQUAL_AT(text, BigInteger::from_words(known.words), parsed);
        CHECK_EQUAL_AT(text, BigInteger::from_decimal(text), parsed);
        CHECK_EQUAL_AT(text, parsed.bit_length(), test_support::bit_length_of_words(known.words));
        CHECK_EQUAL_AT(text, parsed.to_uint64().has_value(), known.words.size() <= 1);

        // Leading zeros are allowed and do not change the value.
        const BigInteger padded = BigInteger::from_decimal("000000000000000000000000" + text, maximum_big_integer_bits);
        CHECK_EQUAL_AT(text, padded, parsed);
        CHECK_EQUAL_AT(text, padded.to_decimal(), text);
    }
    CHECK_EQUAL(BigInteger::from_decimal("0000").to_decimal(), "0");
    CHECK(BigInteger::from_decimal("0000").words().empty());
    CHECK_EQUAL(BigInteger::from_decimal("0001").to_decimal(), "1");
}

/// Every power of ten up to 10^1233, the largest below 2^4096, and the
/// largest power of ten that fits, 10^39456.
void test_powers_of_ten() {
    std::string text = "1";
    for (std::size_t exponent = 0; text.size() <= exhaustive_check_digit_count; ++exponent) {
        const BigInteger parsed = BigInteger::from_decimal(text, maximum_big_integer_bits);
        CHECK_EQUAL_AT(text, parsed.to_decimal(), text);
        // The reference conversion is slow for long text, so only some
        // exponents compare words.
        if (exponent % 37 == 0 || exponent == 100 || text.size() == exhaustive_check_digit_count) {
            const ReferenceWords words = test_support::reference_words_from_decimal(text);
            CHECK_AT(text, parsed.words() == words);
            CHECK_EQUAL_AT(text, parsed.bit_length(), test_support::bit_length_of_words(words));
        }
        text += '0';
    }

    // 10^100 lies between 2^332 and 2^333.
    const BigInteger googol = BigInteger::from_decimal("1" + std::string(100, '0'), maximum_big_integer_bits);
    CHECK_EQUAL(googol.bit_length(), 333u);

    // 10^1233 is below 2^4096, so it fits in 4,096 bits; 10^1234 does not.
    const std::string power_below_4096_bits = "1" + std::string(exhaustive_check_digit_count - 1, '0');
    CHECK_EQUAL(BigInteger::from_decimal(power_below_4096_bits, 4096).bit_length(), 4096u);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(power_below_4096_bits + "0", 4096); }),
                length_error);

    // 10^39456 is below 2^131072, so it fits; 10^39457 and the largest
    // 39,457-digit number do not.
    const std::string largest_power = "1" + std::string(largest_value_digit_count - 1, '0');
    const BigInteger largest_power_value = BigInteger::from_decimal(largest_power, maximum_big_integer_bits);
    const ReferenceWords largest_power_words = test_support::reference_words_from_decimal(largest_power);
    CHECK(largest_power_value.words() == largest_power_words);
    CHECK_EQUAL(largest_power_value.to_decimal(), largest_power);
    CHECK_EQUAL(largest_power_value.bit_length(), test_support::bit_length_of_words(largest_power_words));
    CHECK_EQUAL(exception_thrown_by([] {
                    BigInteger::from_decimal("1" + std::string(largest_value_digit_count, '0'), maximum_big_integer_bits);
                }),
                length_error);
    CHECK_EQUAL(exception_thrown_by([] {
                    BigInteger::from_decimal(std::string(largest_value_digit_count, '9'), maximum_big_integer_bits);
                }),
                length_error);
}

/// 2^131072 - 1, the largest value, worked out three ways.
void test_largest_value() {
    const std::string power_text = reference_power_of_two_decimal(maximum_big_integer_bits);
    // 2^131072 ends in the digit 6, so subtracting 1 changes only the last digit.
    CHECK_EQUAL(power_text.back(), '6');
    std::string largest_text = power_text;
    largest_text.back() = '5';
    CHECK_EQUAL(largest_text.size(), largest_value_digit_count);

    const BigInteger largest = BigInteger::from_words(all_bits_set(maximum_big_integer_bits / 64));
    CHECK_EQUAL(largest.bit_length(), maximum_big_integer_bits);
    CHECK_EQUAL(largest.to_decimal(), largest_text);
    CHECK_EQUAL(test_support::reference_decimal_from_words(largest.words()), largest_text);
    CHECK_EQUAL(BigInteger::from_decimal(largest_text, maximum_big_integer_bits), largest);

    // 2^131072 - 1 = 2 * 2^131071 - 1, from the library's own 2^131071.
    const BigInteger half = BigInteger::power_of_two(maximum_big_integer_bits - 1);
    const std::string half_text = half.to_decimal();
    CHECK_EQUAL(half_text, reference_power_of_two_decimal(maximum_big_integer_bits - 1));
    CHECK_EQUAL(decimal_subtract(decimal_add(half_text, half_text), "1"), largest_text);

    // 2^131071 - 1 has every bit set except the top one.
    ReferenceWords below_half = all_bits_set(maximum_big_integer_bits / 64);
    below_half.back() = UINT64_MAX >> 1;
    CHECK(half.minus(1).words() == below_half);
    CHECK_EQUAL(half.minus(1).plus(1), half);

    // The value fits exactly at the maximum and not one bit below it, and
    // 2^131072 is one bit over.
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(largest_text, maximum_big_integer_bits - 1); }),
                length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(power_text, maximum_big_integer_bits); }),
                length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(largest_text); }), length_error);
}

/// Pseudo-random values built from words, against the reference conversions
/// and decimal arithmetic.
void test_random_values() {
    test_support::RandomGenerator random(random_seed);
    for (std::size_t count = 0; count < random_value_count; ++count) {
        // Half of the values have at most three words, because small values
        // are the most common in practice.
        const std::size_t bits = 1 + static_cast<std::size_t>(count % 2 == 0 ? random.next_below(192)
                                                                              : random.next_below(exhaustive_check_bits));
        const ReferenceWords words = random_words_with_bits(random, bits);
        const std::string expected_text = test_support::reference_decimal_from_words(words);
        const BigInteger value = BigInteger::from_words(words);

        // ### Conversions ###
        CHECK_AT(expected_text, value.words() == words);
        CHECK_EQUAL_AT(expected_text, value.bit_length(), bits);
        CHECK_EQUAL_AT(expected_text, value.to_decimal(), expected_text);
        CHECK_EQUAL_AT(expected_text, BigInteger::from_decimal(expected_text, maximum_big_integer_bits), value);
        CHECK_EQUAL_AT(expected_text, BigInteger::from_decimal("00" + expected_text, bits), value);
        CHECK_EQUAL_AT(expected_text, value.to_uint64().has_value(), bits <= 64);
        if (bits > 1) {
            CHECK_EQUAL_AT(expected_text, exception_thrown_by([&] { BigInteger::from_decimal(expected_text, bits - 1); }),
                           length_error);
        }
        ReferenceWords padded_words = words;
        padded_words.insert(padded_words.end(), {0, 0, 0});
        CHECK_EQUAL_AT(expected_text, BigInteger::from_words(padded_words), value);

        // ### Arithmetic ###
        const std::uint64_t small = random.next() >> random.next_below(64);
        const std::string small_text = std::to_string(small);
        const std::string sum_text = decimal_add(expected_text, small_text);
        if (test_support::bit_length_of_words(test_support::reference_words_from_decimal(sum_text)) <=
            maximum_big_integer_bits) {
            const BigInteger sum = value.plus(small);
            CHECK_EQUAL_AT(expected_text, sum.to_decimal(), sum_text);
            CHECK_EQUAL_AT(expected_text, sum.minus(small), value);
            CHECK_EQUAL_AT(expected_text, sign_of(sum.compare(value)), small == 0 ? 0 : 1);
        } else {
            CHECK_EQUAL_AT(expected_text, exception_thrown_by([&] { value.plus(small); }), length_error);
        }
        if (decimal_compare(expected_text, small_text) >= 0) {
            const BigInteger difference = value.minus(small);
            CHECK_EQUAL_AT(expected_text, difference.to_decimal(), decimal_subtract(expected_text, small_text));
            CHECK_EQUAL_AT(expected_text, difference.plus(small), value);
        } else {
            CHECK_EQUAL_AT(expected_text, exception_thrown_by([&] { value.minus(small); }), domain_error);
        }

        // ### Comparison With Another Value ###
        const ReferenceWords other_words = random_words_with_bits(random, bits);
        const BigInteger other = BigInteger::from_words(other_words);
        const int expected_order = decimal_compare(expected_text, test_support::reference_decimal_from_words(other_words));
        CHECK_EQUAL_AT(expected_text, sign_of(value.compare(other)), expected_order);
        CHECK_EQUAL_AT(expected_text, sign_of(other.compare(value)), -expected_order);
    }
}

// ### Words And Powers Of Two ###

void test_words_interface() {
    CHECK(BigInteger::from_words({}).words().empty());
    CHECK(BigInteger::from_words({0, 0, 0}).words().empty());
    CHECK_EQUAL(BigInteger::from_words({0, 0, 0}), BigInteger());
    CHECK(BigInteger::from_words({5, 0}).words() == ReferenceWords{5});
    CHECK(BigInteger::from_words({0, 7, 0, 0}).words() == (ReferenceWords{0, 7}));

    // 2,048 words is the most a value can have. Zero words above them are removed.
    const ReferenceWords largest_words = all_bits_set(maximum_big_integer_bits / 64);
    CHECK(BigInteger::from_words(largest_words).words() == largest_words);
    ReferenceWords padded = largest_words;
    padded.push_back(0);
    CHECK(BigInteger::from_words(padded).words() == largest_words);
    ReferenceWords too_large(maximum_big_integer_bits / 64, 0);
    too_large.push_back(1);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_words(too_large); }), length_error);
    CHECK(BigInteger::from_words(ReferenceWords(1000, 0)).words().empty());

    // Results never keep a zero word at the top.
    CHECK(BigInteger(UINT64_MAX).plus(1).words() == (ReferenceWords{0, 1}));
    CHECK(BigInteger::from_words({0, 1}).minus(1).words() == ReferenceWords{UINT64_MAX});
    CHECK(BigInteger(5).minus(5).words().empty());
    CHECK(BigInteger::from_words({0, 0, 1}).minus(1).words() == (ReferenceWords{UINT64_MAX, UINT64_MAX}));
}

void test_powers_of_two() {
    std::string expected_text = "1";
    for (std::size_t exponent = 0; exponent < exhaustive_check_bits; ++exponent) {
        const BigInteger power = BigInteger::power_of_two(exponent);
        ReferenceWords expected_words(exponent / 64 + 1, 0);
        expected_words.back() = std::uint64_t{1} << (exponent % 64);

        CHECK_AT(exponent, power.words() == expected_words);
        CHECK_EQUAL_AT(exponent, power.bit_length(), exponent + 1);
        CHECK_EQUAL_AT(exponent, power.to_decimal(), expected_text);
        CHECK_EQUAL_AT(exponent, power.minus(1).bit_length(), exponent);
        CHECK_EQUAL_AT(exponent, power.minus(1).plus(1), power);
        CHECK_EQUAL_AT(exponent, power.to_uint64().has_value(), exponent < 64);
        expected_text = decimal_add(expected_text, expected_text);
    }
    CHECK_EQUAL(BigInteger::power_of_two(0), BigInteger(1));
    CHECK_EQUAL(BigInteger::power_of_two(63).to_uint64(), std::uint64_t{1} << 63);
    CHECK(BigInteger::power_of_two(64).words() == (ReferenceWords{0, 1}));

    // The largest powers of two, each against the reference conversion.
    for (std::size_t exponent = maximum_big_integer_bits - 65; exponent < maximum_big_integer_bits; exponent += 16) {
        const BigInteger power = BigInteger::power_of_two(exponent);
        CHECK_EQUAL_AT(exponent, power.bit_length(), exponent + 1);
        CHECK_EQUAL_AT(exponent, power.to_decimal(), reference_power_of_two_decimal(exponent));
    }

    // 2^131072 has 131,073 bits, one more than the maximum.
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::power_of_two(maximum_big_integer_bits); }), length_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::power_of_two(maximum_big_integer_bits + 1); }), length_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::power_of_two(std::numeric_limits<std::size_t>::max()); }),
                length_error);
}

// ### Arithmetic ###

void test_addition_and_subtraction() {
    // A carry that runs through every word of the value.
    CHECK(BigInteger(UINT64_MAX).plus(1).words() == (ReferenceWords{0, 1}));
    CHECK(BigInteger::from_words({UINT64_MAX, UINT64_MAX}).plus(1).words() == (ReferenceWords{0, 0, 1}));
    CHECK(BigInteger::from_words({UINT64_MAX, UINT64_MAX, 5}).plus(1).words() == (ReferenceWords{0, 0, 6}));
    CHECK(BigInteger(UINT64_MAX).plus(UINT64_MAX).words() == (ReferenceWords{UINT64_MAX - 1, 1}));
    CHECK(BigInteger::from_words({UINT64_MAX - 2, 7}).plus(5).words() == (ReferenceWords{2, 8}));
    CHECK(BigInteger().plus(0).words().empty());
    CHECK_EQUAL(BigInteger().plus(9), BigInteger(9));

    // A borrow that runs through every word of the value.
    CHECK(BigInteger::from_words({0, 1}).minus(1).words() == ReferenceWords{UINT64_MAX});
    CHECK(BigInteger::from_words({0, 0, 1}).minus(UINT64_MAX).words() == (ReferenceWords{1, UINT64_MAX}));
    CHECK(BigInteger::from_words({3, 0, 0, 9}).minus(4).words() == (ReferenceWords{UINT64_MAX, UINT64_MAX, UINT64_MAX, 8}));
    CHECK(BigInteger::from_words({0, 1}).minus(1).to_uint64() == OptionalNumber(UINT64_MAX));
    CHECK_EQUAL(BigInteger(9).minus(0), BigInteger(9));
    CHECK_EQUAL(BigInteger().minus(0), BigInteger());
    CHECK_EQUAL(BigInteger(UINT64_MAX).minus(UINT64_MAX), BigInteger());

    // Results above 131,072 bits are refused, and so are negative results.
    const BigInteger largest = BigInteger::from_words(all_bits_set(maximum_big_integer_bits / 64));
    CHECK_EQUAL(largest.minus(4).plus(4), largest);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(1); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.minus(4).plus(5); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(UINT64_MAX); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(0); }), no_exception);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger(5).minus(6); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger().minus(1); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger(UINT64_MAX - 1).minus(UINT64_MAX); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::from_words({0, 1}).minus(UINT64_MAX); }), no_exception);
}

void test_comparisons() {
    // In ascending order, with values that differ only in a low word, only
    // in a high word, and only in their number of words.
    const std::vector<BigInteger> ascending = {
        BigInteger(),
        BigInteger(1),
        BigInteger(2),
        BigInteger(std::uint64_t{1} << 63),
        BigInteger(UINT64_MAX),
        BigInteger::from_words({0, 1}),
        BigInteger::from_words({1, 1}),
        BigInteger::from_words({UINT64_MAX, 1}),
        BigInteger::from_words({0, 2}),
        BigInteger::from_words({0, 0, 1}),
        BigInteger::from_words({0, 1, 1}),
        BigInteger::power_of_two(maximum_big_integer_bits - 1),
        BigInteger::from_words(all_bits_set(maximum_big_integer_bits / 64)),
    };
    // The failure messages name the values by their places in the list,
    // because the largest have about 39,000 decimal digits.
    for (std::size_t i = 0; i < ascending.size(); ++i) {
        for (std::size_t j = 0; j < ascending.size(); ++j) {
            const BigInteger& a = ascending[i];
            const BigInteger& b = ascending[j];
            const std::string pair =
                "values " + std::to_string(i) + " and " + std::to_string(j) + " of the ascending list";
            CHECK_EQUAL_AT(pair, sign_of(a.compare(b)), i < j ? -1 : (i == j ? 0 : 1));
            CHECK_EQUAL_AT(pair, a == b, i == j);
            CHECK_EQUAL_AT(pair, a != b, i != j);
            CHECK_EQUAL_AT(pair, a < b, i < j);
            CHECK_EQUAL_AT(pair, a <= b, i <= j);
            CHECK_EQUAL_AT(pair, a > b, i > j);
            CHECK_EQUAL_AT(pair, a >= b, i >= j);
        }
    }

    // Copies are equal and independent of the original.
    BigInteger copy = ascending[7];
    CHECK_EQUAL(copy, ascending[7]);
    copy = copy.plus(1);
    CHECK(copy != ascending[7]);
    CHECK_EQUAL(copy, ascending[8]);
}

// ### Malformed And Oversized Input ###

void test_malformed_text() {
    // '/' and ':' are the characters just before '0' and just after '9'.
    const std::vector<std::string> malformed_texts = {
        "",
        "+5",
        "-5",
        " 5",
        "5 ",
        "1_000",
        "1,000",
        "1.0",
        "1e3",
        "0x10",
        "12a",
        "five",
        "\t5",
        "5\n",
        "/",
        ":",
        "\xD9\xA1",     // The Arabic-Indic digit one, in UTF-8.
        "\xEF\xBC\x95", // The full-width digit five, in UTF-8.
        "5\xC2\xA0",    // 5 followed by a no-break space, in UTF-8.
        "\xFF",
        "\x80" "5",
        std::string("12\0" "34", 5),
        std::string("\0", 1),
        std::string("7\0", 2),
    };
    for (const std::string& text : malformed_texts) {
        const std::string label = printable(text);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { BigInteger::from_decimal(text, maximum_big_integer_bits); }),
                       invalid_number_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { BigInteger::from_decimal(text); }), invalid_number_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { BigInteger::from_decimal(text, 1); }), invalid_number_error);
    }

    // Only the characters inside the view are read, so a view of the start
    // of a longer text, or of an array with no closing null character, works.
    const std::string longer = "123456";
    CHECK_EQUAL(BigInteger::from_decimal(std::string_view(longer.data(), 3)), BigInteger(123));
    const char digits_without_null[3] = {'1', '0', '1'};
    CHECK_EQUAL(BigInteger::from_decimal(std::string_view(digits_without_null, sizeof(digits_without_null))),
                BigInteger(101));
    const char digits_before_letter[4] = {'4', '2', 'x', 'y'};
    CHECK_EQUAL(BigInteger::from_decimal(std::string_view(digits_before_letter, 2)), BigInteger(42));
}

void test_maximum_bits_argument() {
    CHECK_EQUAL(prime_capacitor::default_maximum_input_bits, 1024u);
    CHECK_EQUAL(maximum_big_integer_bits, 131072u);
    CHECK_EQUAL(maximum_big_integer_bits, static_cast<std::size_t>(PC_BIG_INTEGER_MAX_BITS));

    // A maximum outside 1 to 131,072 is a mistake by the caller, not in the text.
    const std::size_t invalid_maximums[] = {0, maximum_big_integer_bits + 1, 1000000,
                                            std::numeric_limits<std::size_t>::max()};
    for (const std::size_t maximum : invalid_maximums) {
        CHECK_EQUAL_AT(maximum, exception_thrown_by([&] { BigInteger::from_decimal("5", maximum); }),
                       invalid_argument_error);
    }

    CHECK_EQUAL(BigInteger::from_decimal("0", 1), BigInteger());
    CHECK_EQUAL(BigInteger::from_decimal("1", 1), BigInteger(1));
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::from_decimal("2", 1); }), length_error);
    CHECK_EQUAL(BigInteger::from_decimal("3", 2), BigInteger(3));
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::from_decimal("4", 2); }), length_error);
}

/// For each maximum m, 2^m - 1 must be accepted and 2^m refused.
void test_values_at_the_maximum() {
    const std::size_t maximums[] = {1, 2, 3, 8, 9, 10, 63, 64, 65, 100, 127, 128, 129, 255, 256, 257,
                                    1000, 1023, 1024, 1025, 2048, 4095, 4096, 4097, 65536, 131071, 131072};
    for (const std::size_t maximum : maximums) {
        ReferenceWords power_words(maximum / 64 + 1, 0);
        power_words.back() = std::uint64_t{1} << (maximum % 64);
        const std::string power_text = test_support::reference_decimal_from_words(power_words);
        const std::string below_text = decimal_subtract(power_text, "1");

        const BigInteger below = BigInteger::from_decimal(below_text, maximum);
        CHECK_EQUAL_AT(maximum, below.bit_length(), maximum);
        CHECK_EQUAL_AT(maximum, below.to_decimal(), below_text);
        CHECK_EQUAL_AT(maximum, exception_thrown_by([&] { BigInteger::from_decimal(power_text, maximum); }),
                       length_error);

        // Leading zeros do not count toward the size.
        const std::string zeros(200, '0');
        CHECK_EQUAL_AT(maximum, BigInteger::from_decimal(zeros + below_text, maximum), below);
        CHECK_EQUAL_AT(maximum, exception_thrown_by([&] { BigInteger::from_decimal(zeros + power_text, maximum); }),
                       length_error);

        // The default maximum is 1,024 bits.
        if (maximum == prime_capacitor::default_maximum_input_bits) {
            CHECK_EQUAL_AT(maximum, BigInteger::from_decimal(below_text), below);
            CHECK_EQUAL_AT(maximum, exception_thrown_by([&] { BigInteger::from_decimal(power_text); }), length_error);
        }
    }
}

void test_very_long_text() {
    // Ten million nines: far too large, and refused before any arithmetic.
    const std::string nines(very_long_text_length, '9');
    std::string outcome;
    double elapsed = milliseconds_taken(
        [&] { outcome = exception_thrown_by([&] { BigInteger::from_decimal(nines, maximum_big_integer_bits); }); });
    CHECK_EQUAL(outcome, length_error);
    CHECK_AT("ten million nines, " + std::to_string(elapsed) + " ms", elapsed < maximum_long_text_milliseconds);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(nines); }), length_error);

    // A letter at the end makes the text malformed, whatever its length.
    std::string nines_and_letter = nines;
    nines_and_letter.back() = 'x';
    elapsed = milliseconds_taken([&] {
        outcome = exception_thrown_by([&] { BigInteger::from_decimal(nines_and_letter, maximum_big_integer_bits); });
    });
    CHECK_EQUAL(outcome, invalid_number_error);
    CHECK_AT("ten million characters ending in a letter, " + std::to_string(elapsed) + " ms",
             elapsed < maximum_long_text_milliseconds);

    // A million zeros before a 7 are a valid way to write 7.
    const std::string zeros_then_seven = std::string(long_zero_count, '0') + "7";
    BigInteger seven;
    elapsed = milliseconds_taken([&] { seven = BigInteger::from_decimal(zeros_then_seven, maximum_big_integer_bits); });
    CHECK_EQUAL(seven, BigInteger(7));
    CHECK_EQUAL(seven.to_decimal(), "7");
    CHECK_AT("a million zeros and a 7, " + std::to_string(elapsed) + " ms", elapsed < maximum_long_text_milliseconds);
    CHECK_EQUAL(BigInteger::from_decimal(zeros_then_seven, 3), BigInteger(7));

    // Ten million zeros are 0.
    const std::string zeros(very_long_text_length, '0');
    CHECK_EQUAL(BigInteger::from_decimal(zeros, 1), BigInteger());
    CHECK_EQUAL(BigInteger::from_decimal(zeros, 1).to_decimal(), "0");

    // Leading zeros before the largest value do not count toward its size.
    const BigInteger largest = BigInteger::from_words(all_bits_set(maximum_big_integer_bits / 64));
    CHECK_EQUAL(BigInteger::from_decimal(std::string(long_zero_count, '0') + largest.to_decimal(), maximum_big_integer_bits),
                largest);
}

void run_tests() {
    test_small_values();
    test_known_decimal_values();
    test_powers_of_ten();
    test_largest_value();
    test_random_values();
    test_words_interface();
    test_powers_of_two();
    test_addition_and_subtraction();
    test_comparisons();
    test_malformed_text();
    test_maximum_bits_argument();
    test_values_at_the_maximum();
    test_very_long_text();
}

} // namespace

int main() {
    return test_support::run("test-big-integer", run_tests);
}
