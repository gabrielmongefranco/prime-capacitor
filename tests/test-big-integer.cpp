/*
This file is part of Prime Capacitor
test-big-integer.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-06
Summary: Tests the BigInteger class: reading and writing decimal text, building
         values from 64-bit words and powers of two, comparing, the arithmetic
         (addition, subtraction, multiplication, division, shifts, greatest
         common divisors, inverses and powers modulo a number, and integer
         square roots) against slow reference arithmetic on 32-bit pieces,
         values at the capacity of 2,097,152 bits, and the exact exception for
         every input that is malformed or too large, including very long text.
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
using prime_capacitor::big_integer_capacity_bits;
using prime_capacitor::maximum_big_integer_bits;
using test_support::ReferenceWords;
using test_support::TierValue;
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

// The number of decimal digits in 2^131072 - 1, the largest input of the
// primality functions.
constexpr std::size_t primality_limit_digit_count = PC_DECIMAL_BUFFER_SIZE - 1;

// The number of decimal digits in 2^2097152 - 1, the largest BigInteger.
constexpr std::size_t capacity_digit_count = PC_CAPACITY_DECIMAL_BUFFER_SIZE - 1;

// The first and last digits of 2^2097152 - 1, computed separately with the
// integers of Python 3, which share no code with the library.
const char* const capacity_leading_digits = "454429701916";
const char* const capacity_trailing_digits = "5826312131885036518506495";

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
/// largest power of ten of at most 131,072 bits, 10^39456.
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

    // 10^39456 is below 2^131072, so it fits in 131,072 bits; 10^39457 and
    // the largest 39,457-digit number do not.
    const std::string largest_power = "1" + std::string(primality_limit_digit_count - 1, '0');
    const BigInteger largest_power_value = BigInteger::from_decimal(largest_power, maximum_big_integer_bits);
    const ReferenceWords largest_power_words = test_support::reference_words_from_decimal(largest_power);
    CHECK(largest_power_value.words() == largest_power_words);
    CHECK_EQUAL(largest_power_value.to_decimal(), largest_power);
    CHECK_EQUAL(largest_power_value.bit_length(), test_support::bit_length_of_words(largest_power_words));
    CHECK_EQUAL(exception_thrown_by([] {
                    BigInteger::from_decimal("1" + std::string(primality_limit_digit_count, '0'), maximum_big_integer_bits);
                }),
                length_error);
    CHECK_EQUAL(exception_thrown_by([] {
                    BigInteger::from_decimal(std::string(primality_limit_digit_count, '9'), maximum_big_integer_bits);
                }),
                length_error);
}

/// 2^131072 - 1, the largest input of the primality functions, worked out
/// three ways.
void test_value_at_primality_limit() {
    const std::string power_text = reference_power_of_two_decimal(maximum_big_integer_bits);
    // 2^131072 ends in the digit 6, so subtracting 1 changes only the last digit.
    CHECK_EQUAL(power_text.back(), '6');
    std::string largest_text = power_text;
    largest_text.back() = '5';
    CHECK_EQUAL(largest_text.size(), primality_limit_digit_count);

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

    // The value fits exactly in a maximum of 131,072 bits and not one bit
    // below it, and 2^131072 is one bit over.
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
        CHECK_EQUAL_AT(expected_text, BigInteger::from_decimal(expected_text, big_integer_capacity_bits), value);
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
            big_integer_capacity_bits) {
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

/// Values long enough that the conversions split them several times, against
/// the reference conversions. Values of up to about 2,000 bits are converted
/// piece by piece, so these sizes start just below that and cover the split.
void test_long_conversions() {
    const TierValue<std::size_t> largest_bits{262144, big_integer_capacity_bits};
    test_support::RandomGenerator random(random_seed + 6);
    std::vector<std::size_t> sizes = {2047, 2048, 2049, 2112, 2113, 4096, 4097, 9999, 30000, 65536, 100003};
    for (std::size_t bits = 131072; bits <= largest_bits.value(); bits *= 2) {
        sizes.push_back(bits - 1);
    }
    for (const std::size_t bits : sizes) {
        const ReferenceWords words = random_words_with_bits(random, bits);
        const BigInteger value = BigInteger::from_words(words);
        const std::string expected_text = test_support::reference_decimal_from_words(words);
        const std::string label = std::to_string(bits) + " bits";
        CHECK_AT(label, value.to_decimal() == expected_text);
        CHECK_AT(label, BigInteger::from_decimal(expected_text, big_integer_capacity_bits) == value);

        // A power of ten, which has long runs of zero digits in each half of
        // the split, and the number just below it, which has long runs of nines.
        const std::size_t digit_count = expected_text.size();
        const std::string power_text = "1" + std::string(digit_count - 1, '0');
        const BigInteger power = BigInteger::from_decimal(power_text, big_integer_capacity_bits);
        CHECK_AT(label, power.to_decimal() == power_text);
        CHECK_AT(label, power.minus(1).to_decimal() == std::string(digit_count - 1, '9'));
        if (bits <= 100003) {
            CHECK_AT(label, power.words() == test_support::reference_words_from_decimal(power_text));
        }
    }
}

// ### Words And Powers Of Two ###

void test_words_interface() {
    CHECK(BigInteger::from_words({}).words().empty());
    CHECK(BigInteger::from_words({0, 0, 0}).words().empty());
    CHECK_EQUAL(BigInteger::from_words({0, 0, 0}), BigInteger());
    CHECK(BigInteger::from_words({5, 0}).words() == ReferenceWords{5});
    CHECK(BigInteger::from_words({0, 7, 0, 0}).words() == (ReferenceWords{0, 7}));

    // 32,768 words is the most a value can have. Zero words above them are removed.
    const ReferenceWords largest_words = all_bits_set(big_integer_capacity_bits / 64);
    CHECK(BigInteger::from_words(largest_words).words() == largest_words);
    ReferenceWords padded = largest_words;
    padded.push_back(0);
    CHECK(BigInteger::from_words(padded).words() == largest_words);
    ReferenceWords too_large(big_integer_capacity_bits / 64, 0);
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

    // Powers of two near 2^131072, each against the reference conversion.
    for (std::size_t exponent = maximum_big_integer_bits - 65; exponent < maximum_big_integer_bits + 65; exponent += 16) {
        const BigInteger power = BigInteger::power_of_two(exponent);
        CHECK_EQUAL_AT(exponent, power.bit_length(), exponent + 1);
        CHECK_EQUAL_AT(exponent, power.to_decimal(), reference_power_of_two_decimal(exponent));
    }

    // The largest powers of two. The reference conversion is too slow at
    // this size, so the words are checked instead.
    for (std::size_t exponent = big_integer_capacity_bits - 65; exponent < big_integer_capacity_bits; exponent += 16) {
        const BigInteger power = BigInteger::power_of_two(exponent);
        ReferenceWords expected_words(exponent / 64 + 1, 0);
        expected_words.back() = std::uint64_t{1} << (exponent % 64);
        CHECK_AT(exponent, power.words() == expected_words);
        CHECK_EQUAL_AT(exponent, power.bit_length(), exponent + 1);
    }

    // 2^2097152 has 2,097,153 bits, one more than the capacity.
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::power_of_two(big_integer_capacity_bits); }), length_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::power_of_two(big_integer_capacity_bits + 1); }), length_error);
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

    // Results above 2,097,152 bits are refused, and so are negative results.
    const BigInteger largest = BigInteger::from_words(all_bits_set(big_integer_capacity_bits / 64));
    CHECK_EQUAL(largest.minus(4).plus(4), largest);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(1); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.minus(4).plus(5); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(UINT64_MAX); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(0); }), no_exception);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger(5).minus(6); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger().minus(1); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger(UINT64_MAX - 1).minus(UINT64_MAX); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([] { BigInteger::from_words({0, 1}).minus(UINT64_MAX); }), no_exception);

    // The largest primality input, 2^131,072 - 1, stays below the arithmetic
    // limit, so adding one does not overflow.
    const BigInteger primality_limit = BigInteger::from_words(all_bits_set(maximum_big_integer_bits / 64));
    CHECK_EQUAL(primality_limit.plus(1), BigInteger::power_of_two(maximum_big_integer_bits));
    CHECK_EQUAL(primality_limit.plus(1).minus(1), primality_limit);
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
        BigInteger::power_of_two(maximum_big_integer_bits),
        BigInteger::power_of_two(big_integer_capacity_bits - 1),
        BigInteger::from_words(all_bits_set(big_integer_capacity_bits / 64)),
    };
    // The failure messages name the values by their places in the list,
    // because the largest have about 631,000 decimal digits.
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

// ### Value At The Capacity ###

/// The last 19 digits of 2^bits - 1, from a power of 2 modulo 10^19 by the
/// slow reference arithmetic of the test support code.
std::string last_19_digits_of_all_ones(std::size_t bits) {
    constexpr std::uint64_t ten_to_19 = 10000000000000000000u;
    const std::uint64_t power = test_support::power_modulo(2, bits, ten_to_19);
    const std::uint64_t below = power == 0 ? ten_to_19 - 1 : power - 1;
    const std::string digits = std::to_string(below);
    return std::string(19 - digits.size(), '0') + digits;
}

/// 2^2097152 - 1, the largest BigInteger, written and read back, and every
/// way of going one bit over it.
void test_value_at_capacity() {
    const BigInteger largest = BigInteger::from_words(all_bits_set(big_integer_capacity_bits / 64));
    CHECK_EQUAL(largest.bit_length(), big_integer_capacity_bits);

    // ### Decimal Text ###
    const std::string text = largest.to_decimal();
    CHECK_EQUAL(text.size(), capacity_digit_count);
    CHECK_EQUAL(text.size(), static_cast<std::size_t>(631306));
    CHECK_EQUAL(text.substr(0, std::string(capacity_leading_digits).size()), std::string(capacity_leading_digits));
    const std::string trailing = capacity_trailing_digits;
    CHECK_EQUAL(text.substr(text.size() - trailing.size()), trailing);
    CHECK_EQUAL(text.substr(text.size() - 19), last_19_digits_of_all_ones(big_integer_capacity_bits));
    if (test_support::long_tier()) {
        // The reference conversion takes several seconds at this size.
        CHECK(text == test_support::reference_decimal_from_words(largest.words()));
    }
    CHECK_EQUAL(BigInteger::from_decimal(text, big_integer_capacity_bits), largest);
    CHECK_EQUAL(BigInteger::from_decimal("000" + text, big_integer_capacity_bits), largest);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(text, big_integer_capacity_bits - 1); }),
                length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(text); }), length_error);

    // 2^2097152 - 1 ends in the digit 5, so 2^2097152 is the same text ending in 6.
    CHECK_EQUAL(text.back(), '5');
    std::string power_text = text;
    power_text.back() = '6';
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(power_text, big_integer_capacity_bits); }),
                length_error);

    // ### Arithmetic At The Capacity ###
    const BigInteger half = BigInteger::power_of_two(big_integer_capacity_bits / 2);
    CHECK_EQUAL(half.minus(1).times(half.plus(1)), largest);
    CHECK_EQUAL(half * half.shifted_right(1), BigInteger::power_of_two(big_integer_capacity_bits - 1));
    CHECK_EQUAL(largest.shifted_right(1).shifted_left(1).plus(1), largest);
    CHECK_EQUAL(largest.minus(largest), BigInteger());
    CHECK_EQUAL(largest.divided_by(half.minus(1)), half.plus(1));
    CHECK_EQUAL(largest.modulo(half), half.minus(1));
    CHECK_EQUAL(largest.plus(0), largest);
    CHECK_EQUAL(largest.times(1), largest);
    CHECK_EQUAL(largest.shifted_left(0), largest);

    // ### One Bit More Is Refused ###
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(1); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.plus(BigInteger(1)); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { static_cast<void>(largest + largest); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.times(2); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { largest.shifted_left(1); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger(1).shifted_left(big_integer_capacity_bits); }), length_error);
    CHECK_EQUAL(BigInteger(1).shifted_left(big_integer_capacity_bits - 1),
                BigInteger::power_of_two(big_integer_capacity_bits - 1));
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger(1).shifted_left(std::numeric_limits<std::size_t>::max()); }),
                length_error);
    // A product of numbers of a and b bits has a + b - 1 or a + b bits.
    // half * half has at least 2,097,153 bits, so it is refused before any
    // arithmetic; the product of the two below has 2,097,152 bits as its
    // lowest possible length and 2,097,153 as its real one, so it is refused
    // after the product is computed.
    CHECK_EQUAL(exception_thrown_by([&] { half.times(half); }), length_error);
    const BigInteger long_factor = BigInteger::power_of_two(big_integer_capacity_bits / 2 + 1).minus(1);
    CHECK_EQUAL(long_factor.bit_length() + half.minus(1).bit_length(), big_integer_capacity_bits + 1);
    CHECK_EQUAL(exception_thrown_by([&] { long_factor.times(half.minus(1)); }), length_error);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::power_of_two(big_integer_capacity_bits - 1).times(2); }),
                length_error);
    CHECK_EQUAL(BigInteger::power_of_two(big_integer_capacity_bits - 2).times(2),
                BigInteger::power_of_two(big_integer_capacity_bits - 1));

    if (test_support::long_tier()) {
        // The square root of 2^(2k) - 1 is 2^k - 1. About a second at this size.
        CHECK_EQUAL(prime_capacitor::integer_square_root(largest), half.minus(1));
    }
}

// ### Reference Arithmetic On 32-Bit Pieces ###

// Natural numbers as 32-bit pieces, lowest first, with no zero piece at the
// top. The methods are the slow ones taught in school, and division works one
// bit at a time, so they share neither code nor method with the library.

using Pieces = std::vector<std::uint32_t>;

void trim(Pieces& value) {
    while (!value.empty() && value.back() == 0) {
        value.pop_back();
    }
}

Pieces pieces_of(const ReferenceWords& words) {
    Pieces pieces;
    for (const std::uint64_t word : words) {
        pieces.push_back(static_cast<std::uint32_t>(word & 0xFFFFFFFFu));
        pieces.push_back(static_cast<std::uint32_t>(word >> 32));
    }
    trim(pieces);
    return pieces;
}

BigInteger big_of(const Pieces& pieces) {
    ReferenceWords words((pieces.size() + 1) / 2, 0);
    for (std::size_t index = 0; index < pieces.size(); ++index) {
        words[index / 2] |= std::uint64_t{pieces[index]} << (32 * (index % 2));
    }
    return BigInteger::from_words(words);
}

std::size_t reference_bit_length(const Pieces& value) {
    if (value.empty()) {
        return 0;
    }
    std::size_t bits = 32 * (value.size() - 1);
    for (std::uint32_t top = value.back(); top != 0; top >>= 1) {
        ++bits;
    }
    return bits;
}

bool reference_bit(const Pieces& value, std::size_t position) {
    return position / 32 < value.size() && ((value[position / 32] >> (position % 32)) & 1u) != 0;
}

int reference_compare(const Pieces& a, const Pieces& b) {
    if (a.size() != b.size()) {
        return a.size() < b.size() ? -1 : 1;
    }
    for (std::size_t index = a.size(); index-- > 0;) {
        if (a[index] != b[index]) {
            return a[index] < b[index] ? -1 : 1;
        }
    }
    return 0;
}

Pieces reference_add(const Pieces& a, const Pieces& b) {
    Pieces sum;
    std::uint64_t carry = 0;
    for (std::size_t index = 0; index < a.size() || index < b.size() || carry != 0; ++index) {
        std::uint64_t total = carry;
        total += index < a.size() ? a[index] : 0u;
        total += index < b.size() ? b[index] : 0u;
        sum.push_back(static_cast<std::uint32_t>(total & 0xFFFFFFFFu));
        carry = total >> 32;
    }
    trim(sum);
    return sum;
}

/// a - b in place, for a at least b.
void reference_subtract_in_place(Pieces& a, const Pieces& b) {
    std::uint32_t borrow = 0;
    for (std::size_t index = 0; index < a.size(); ++index) {
        const std::uint64_t subtrahend = std::uint64_t{index < b.size() ? b[index] : 0u} + borrow;
        borrow = std::uint64_t{a[index]} < subtrahend ? 1u : 0u;
        a[index] = static_cast<std::uint32_t>((std::uint64_t{a[index]} + (std::uint64_t{borrow} << 32)) - subtrahend);
    }
    trim(a);
}

Pieces reference_subtract(Pieces a, const Pieces& b) {
    reference_subtract_in_place(a, b);
    return a;
}

Pieces reference_multiply(const Pieces& a, const Pieces& b) {
    if (a.empty() || b.empty()) {
        return Pieces();
    }
    Pieces product(a.size() + b.size(), 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        std::uint64_t carry = 0;
        for (std::size_t j = 0; j < b.size(); ++j) {
            // Below (2^32 - 1)^2 + 2 * (2^32 - 1), which is below 2^64.
            const std::uint64_t total = std::uint64_t{a[i]} * b[j] + product[i + j] + carry;
            product[i + j] = static_cast<std::uint32_t>(total & 0xFFFFFFFFu);
            carry = total >> 32;
        }
        product[i + b.size()] = static_cast<std::uint32_t>(carry);
    }
    trim(product);
    return product;
}

Pieces reference_shift_left(const Pieces& a, std::size_t bits) {
    if (a.empty()) {
        return Pieces();
    }
    const unsigned bit_shift = static_cast<unsigned>(bits % 32);
    Pieces result(bits / 32, 0);
    std::uint32_t carry = 0;
    for (const std::uint32_t piece : a) {
        const std::uint64_t shifted = (std::uint64_t{piece} << bit_shift) | carry;
        result.push_back(static_cast<std::uint32_t>(shifted & 0xFFFFFFFFu));
        carry = static_cast<std::uint32_t>(shifted >> 32);
    }
    result.push_back(carry);
    trim(result);
    return result;
}

Pieces reference_shift_right(const Pieces& a, std::size_t bits) {
    const std::size_t piece_shift = bits / 32;
    if (piece_shift >= a.size()) {
        return Pieces();
    }
    const unsigned bit_shift = static_cast<unsigned>(bits % 32);
    Pieces result;
    for (std::size_t index = piece_shift; index < a.size(); ++index) {
        const std::uint64_t pair =
            (std::uint64_t{index + 1 < a.size() ? a[index + 1] : 0u} << 32) | std::uint64_t{a[index]};
        result.push_back(static_cast<std::uint32_t>((pair >> bit_shift) & 0xFFFFFFFFu));
    }
    trim(result);
    return result;
}

/// Doubles value and adds bit, in place.
void double_and_add(Pieces& value, bool bit) {
    std::uint32_t carry = bit ? 1u : 0u;
    for (std::uint32_t& piece : value) {
        const std::uint32_t next_carry = piece >> 31;
        piece = (piece << 1) | carry;
        carry = next_carry;
    }
    if (carry != 0) {
        value.push_back(carry);
    }
}

struct ReferenceDivision {
    Pieces quotient;
    Pieces remainder;
};

/// a divided by b, which is not zero, one bit of the quotient at a time.
ReferenceDivision reference_divide(const Pieces& a, const Pieces& b) {
    ReferenceDivision result;
    const std::size_t length = reference_bit_length(a);
    result.quotient.assign((length + 31) / 32, 0);
    for (std::size_t position = length; position-- > 0;) {
        double_and_add(result.remainder, reference_bit(a, position));
        if (reference_compare(result.remainder, b) >= 0) {
            reference_subtract_in_place(result.remainder, b);
            result.quotient[position / 32] |= std::uint32_t{1} << (position % 32);
        }
    }
    trim(result.quotient);
    return result;
}

std::size_t trailing_zero_bits(const Pieces& value) {
    std::size_t position = 0;
    while (!reference_bit(value, position)) {
        ++position;
    }
    return position;
}

/// The greatest common divisor by the binary method, which needs only
/// shifts and subtractions.
Pieces reference_gcd(Pieces a, Pieces b) {
    if (a.empty()) {
        return b;
    }
    if (b.empty()) {
        return a;
    }
    const std::size_t a_zeros = trailing_zero_bits(a);
    const std::size_t b_zeros = trailing_zero_bits(b);
    const std::size_t common_zeros = a_zeros < b_zeros ? a_zeros : b_zeros;
    a = reference_shift_right(a, a_zeros);
    b = reference_shift_right(b, b_zeros);
    // Both are odd here, and stay odd at the top of the loop.
    for (;;) {
        const int order = reference_compare(a, b);
        if (order == 0) {
            return reference_shift_left(a, common_zeros);
        }
        if (order > 0) {
            std::swap(a, b);
        }
        reference_subtract_in_place(b, a);
        b = reference_shift_right(b, trailing_zero_bits(b));
    }
}

/// base^exponent modulo modulus, which is not zero, by square and multiply.
Pieces reference_power_modulo(const Pieces& base, const Pieces& exponent, const Pieces& modulus) {
    Pieces result = reference_divide(Pieces{1}, modulus).remainder;
    const Pieces reduced_base = reference_divide(base, modulus).remainder;
    for (std::size_t position = reference_bit_length(exponent); position-- > 0;) {
        result = reference_divide(reference_multiply(result, result), modulus).remainder;
        if (reference_bit(exponent, position)) {
            result = reference_divide(reference_multiply(result, reduced_base), modulus).remainder;
        }
    }
    return result;
}

/// The reference arithmetic against values worked out by hand, so that a
/// defect in it cannot hide one in the library.
void test_reference_arithmetic() {
    const Pieces two_to_32 = {0, 1};
    CHECK(reference_add(Pieces{0xFFFFFFFFu}, Pieces{1}) == two_to_32);
    CHECK(reference_subtract(two_to_32, Pieces{1}) == Pieces{0xFFFFFFFFu});
    CHECK(reference_multiply(Pieces{0xFFFFFFFFu}, Pieces{0xFFFFFFFFu}) == (Pieces{1, 0xFFFFFFFEu}));
    CHECK(reference_shift_left(Pieces{3}, 31) == (Pieces{0x80000000u, 1}));
    CHECK(reference_shift_right(Pieces{0x80000000u, 1}, 31) == Pieces{3});
    const ReferenceDivision division = reference_divide(Pieces{100}, Pieces{7});
    CHECK(division.quotient == Pieces{14});
    CHECK(division.remainder == Pieces{2});
    CHECK(reference_gcd(Pieces{84}, Pieces{36}) == Pieces{12});
    CHECK(reference_gcd(Pieces{}, Pieces{5}) == Pieces{5});
    CHECK(reference_power_modulo(Pieces{3}, Pieces{200}, Pieces{1000}) == Pieces{1}); // 3^100 = 1 mod 1000.
    CHECK(reference_power_modulo(Pieces{2}, Pieces{10}, Pieces{1000}) == Pieces{24});
    CHECK(reference_power_modulo(Pieces{5}, Pieces{}, Pieces{1}).empty());
}

// ### Arithmetic Against The Reference ###

/// A pseudo-random value of up to maximum_bits bits. Most values are like
/// random_words_with_bits, and some have special shapes: zero, a power of
/// two, 2^k - 1, or a single word.
Pieces random_value(test_support::RandomGenerator& random, std::size_t maximum_bits) {
    const std::size_t bits = 1 + static_cast<std::size_t>(random.next_below(maximum_bits));
    switch (random.next_below(10)) {
    case 0:
        return Pieces();
    case 1:
        return reference_shift_left(Pieces{1}, bits - 1);
    case 2:
        return reference_subtract(reference_shift_left(Pieces{1}, bits), Pieces{1});
    case 3:
        return pieces_of({random.next()});
    default:
        return pieces_of(random_words_with_bits(random, bits));
    }
}

/// Checks every operation of two numbers against the reference.
void check_pair(const Pieces& a_pieces, const Pieces& b_pieces) {
    const BigInteger a = big_of(a_pieces);
    const BigInteger b = big_of(b_pieces);
    const std::string label = "a = " + a.to_decimal() + ", b = " + b.to_decimal();

    CHECK_EQUAL_AT(label, sign_of(a.compare(b)), reference_compare(a_pieces, b_pieces));
    CHECK_EQUAL_AT(label, a.is_zero(), a_pieces.empty());
    CHECK_EQUAL_AT(label, a.is_even(), !reference_bit(a_pieces, 0));

    const BigInteger sum = big_of(reference_add(a_pieces, b_pieces));
    CHECK_EQUAL_AT(label, a.plus(b), sum);
    CHECK_EQUAL_AT(label, b.plus(a), sum);
    CHECK_EQUAL_AT(label, a + b, sum);

    if (reference_compare(a_pieces, b_pieces) >= 0) {
        const BigInteger difference = big_of(reference_subtract(a_pieces, b_pieces));
        CHECK_EQUAL_AT(label, a.minus(b), difference);
        CHECK_EQUAL_AT(label, a - b, difference);
    } else {
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { a.minus(b); }), domain_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { static_cast<void>(a - b); }), domain_error);
    }

    const BigInteger product = big_of(reference_multiply(a_pieces, b_pieces));
    CHECK_EQUAL_AT(label, a.times(b), product);
    CHECK_EQUAL_AT(label, b.times(a), product);
    CHECK_EQUAL_AT(label, a * b, product);
    if (const std::optional<std::uint64_t> small = b.to_uint64()) {
        CHECK_EQUAL_AT(label, a.times(*small), product);
        CHECK_EQUAL_AT(label, a * *small, product);
        CHECK_EQUAL_AT(label, a + *small, sum);
    }

    if (b_pieces.empty()) {
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { a.divide(b); }), domain_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { a.divided_by(b); }), domain_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { a.modulo(b); }), domain_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { static_cast<void>(a / b); }), domain_error);
        CHECK_EQUAL_AT(label, exception_thrown_by([&] { static_cast<void>(a % b); }), domain_error);
    } else {
        const ReferenceDivision expected = reference_divide(a_pieces, b_pieces);
        const BigInteger::DivisionResult division = a.divide(b);
        CHECK_EQUAL_AT(label, division.quotient, big_of(expected.quotient));
        CHECK_EQUAL_AT(label, division.remainder, big_of(expected.remainder));
        CHECK_EQUAL_AT(label, a.divided_by(b), division.quotient);
        CHECK_EQUAL_AT(label, a.modulo(b), division.remainder);
        CHECK_EQUAL_AT(label, a / b, division.quotient);
        CHECK_EQUAL_AT(label, a % b, division.remainder);
    }

    const Pieces expected_gcd = reference_gcd(a_pieces, b_pieces);
    CHECK_EQUAL_AT(label, prime_capacitor::gcd(a, b), big_of(expected_gcd));
    CHECK_EQUAL_AT(label, prime_capacitor::gcd(b, a), big_of(expected_gcd));
}

void test_arithmetic_against_reference() {
    test_support::RandomGenerator random(random_seed + 1);

    // ### Small And Medium Values ###
    for (std::size_t count = 0; count < 400; ++count) {
        const std::size_t maximum_bits = count % 4 == 0 ? 3000 : 200;
        check_pair(random_value(random, maximum_bits), random_value(random, maximum_bits));
    }

    // ### Values With A Common Factor ###
    for (std::size_t count = 0; count < 40; ++count) {
        const Pieces common = random_value(random, 600);
        const Pieces a = reference_multiply(common, random_value(random, 900));
        const Pieces b = reference_multiply(common, random_value(random, 900));
        check_pair(a, b);
    }

    // ### Long Products ###
    // The library multiplies factors of 32 words and more by the Karatsuba
    // method, so these sizes go through several levels of it, with factors
    // of equal and of different lengths.
    const std::size_t long_sizes[] = {2048, 4096, 8192, 12345, 20000};
    for (const std::size_t a_bits : long_sizes) {
        for (const std::size_t b_bits : long_sizes) {
            const Pieces a = pieces_of(random_words_with_bits(random, a_bits));
            const Pieces b = pieces_of(random_words_with_bits(random, b_bits));
            const std::string label = std::to_string(a_bits) + " by " + std::to_string(b_bits) + " bits";
            const Pieces product = reference_multiply(a, b);
            CHECK_EQUAL_AT(label, big_of(a).times(big_of(b)), big_of(product));
            // The product divided by either factor gives the other back.
            const BigInteger::DivisionResult division = big_of(product).divide(big_of(b));
            CHECK_EQUAL_AT(label, division.quotient, big_of(a));
            CHECK(division.remainder.is_zero());
        }
    }
    const Pieces all_ones = pieces_of(all_bits_set(300));
    CHECK_EQUAL(big_of(all_ones).times(big_of(all_ones)), big_of(reference_multiply(all_ones, all_ones)));

    // ### Long Divisions ###
    for (std::size_t count = 0; count < 12; ++count) {
        const std::size_t a_bits = 4000 + static_cast<std::size_t>(random.next_below(8000));
        const std::size_t b_bits = 64 + static_cast<std::size_t>(random.next_below(a_bits));
        check_pair(pieces_of(random_words_with_bits(random, a_bits)), pieces_of(random_words_with_bits(random, b_bits)));
    }
}

void test_shifts() {
    test_support::RandomGenerator random(random_seed + 2);
    for (std::size_t count = 0; count < 300; ++count) {
        const Pieces value_pieces = random_value(random, 2000);
        const std::size_t bits = static_cast<std::size_t>(random.next_below(count % 3 == 0 ? 3000 : 130));
        const BigInteger value = big_of(value_pieces);
        const std::string label = value.to_decimal() + " shifted by " + std::to_string(bits);
        const BigInteger left = big_of(reference_shift_left(value_pieces, bits));
        const BigInteger right = big_of(reference_shift_right(value_pieces, bits));
        CHECK_EQUAL_AT(label, value.shifted_left(bits), left);
        CHECK_EQUAL_AT(label, value << bits, left);
        CHECK_EQUAL_AT(label, value.shifted_right(bits), right);
        CHECK_EQUAL_AT(label, value >> bits, right);
        CHECK_EQUAL_AT(label, value.shifted_left(bits).shifted_right(bits), value);
        // A shift left by k is a product with 2^k.
        CHECK_EQUAL_AT(label, value.times(BigInteger::power_of_two(bits)), left);
    }
    const std::size_t largest_count = std::numeric_limits<std::size_t>::max();
    CHECK_EQUAL(BigInteger().shifted_left(largest_count), BigInteger());
    CHECK_EQUAL(BigInteger().shifted_right(largest_count), BigInteger());
    CHECK_EQUAL(BigInteger(UINT64_MAX).shifted_right(largest_count), BigInteger());
    CHECK_EQUAL(BigInteger(UINT64_MAX).shifted_right(64), BigInteger());
    CHECK_EQUAL(BigInteger(UINT64_MAX).shifted_right(63), BigInteger(1));
    CHECK_EQUAL(BigInteger(1).shifted_left(64), BigInteger::from_words({0, 1}));
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger(1).shifted_left(largest_count); }), length_error);
}

void test_small_operations() {
    // ### Zero And One ###
    const BigInteger zero;
    const BigInteger one(1);
    CHECK(zero.is_zero());
    CHECK(zero.is_even());
    CHECK(!one.is_zero());
    CHECK(!one.is_even());
    CHECK(BigInteger::from_words({0, 1}).is_even());
    CHECK(!BigInteger::from_words({1, 1}).is_zero());
    CHECK_EQUAL(zero.plus(zero), zero);
    CHECK_EQUAL(zero.times(one), zero);
    CHECK_EQUAL(one.times(zero), zero);
    CHECK_EQUAL(BigInteger(UINT64_MAX).times(0), zero);
    CHECK_EQUAL(zero.divided_by(one), zero);
    CHECK_EQUAL(zero.modulo(BigInteger(7)), zero);
    CHECK_EQUAL(BigInteger(7).divided_by(BigInteger(9)), zero);
    CHECK_EQUAL(BigInteger(7).modulo(BigInteger(9)), BigInteger(7));
    CHECK_EQUAL(BigInteger(UINT64_MAX).times(UINT64_MAX), BigInteger::from_words({1, UINT64_MAX - 1}));
    CHECK_EQUAL(BigInteger(UINT64_MAX) - BigInteger(UINT64_MAX), zero);
    CHECK_EQUAL(BigInteger(10) - 3, BigInteger(7));

    // ### Division By Zero And A Zero Modulus ###
    CHECK_EQUAL(exception_thrown_by([&] { zero.divide(zero); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([&] { one.modulo(zero); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::inverse_modulo(one, zero); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::power_modulo(one, one, zero); }), domain_error);
    CHECK_EQUAL(exception_thrown_by([&] { static_cast<void>(BigInteger(3) - BigInteger(4)); }), domain_error);

    // ### Greatest Common Divisors ###
    CHECK_EQUAL(prime_capacitor::gcd(zero, zero), zero);
    CHECK_EQUAL(prime_capacitor::gcd(BigInteger(12), zero), BigInteger(12));
    CHECK_EQUAL(prime_capacitor::gcd(zero, BigInteger(12)), BigInteger(12));
    CHECK_EQUAL(prime_capacitor::gcd(BigInteger(84), BigInteger(36)), BigInteger(12));
    // Consecutive Fibonacci numbers are coprime and take the most steps of
    // Euclid's algorithm for their size.
    BigInteger previous(0);
    BigInteger current(1);
    for (int step = 0; step < 3000; ++step) {
        const BigInteger next = previous + current;
        previous = current;
        current = next;
    }
    CHECK_EQUAL(prime_capacitor::gcd(current, previous), one);
    CHECK_EQUAL(prime_capacitor::gcd(current * BigInteger(1001), previous * BigInteger(77)), BigInteger(77));
}

void test_inverses() {
    // ### Known Values ###
    using prime_capacitor::inverse_modulo;
    CHECK_EQUAL(inverse_modulo(BigInteger(3), BigInteger(7)), std::optional<BigInteger>(BigInteger(5)));
    CHECK_EQUAL(inverse_modulo(BigInteger(10), BigInteger(7)), std::optional<BigInteger>(BigInteger(5)));
    CHECK_EQUAL(inverse_modulo(BigInteger(1), BigInteger(2)), std::optional<BigInteger>(BigInteger(1)));
    CHECK_EQUAL(inverse_modulo(BigInteger(6), BigInteger(9)), std::optional<BigInteger>());
    CHECK_EQUAL(inverse_modulo(BigInteger(0), BigInteger(9)), std::optional<BigInteger>());
    CHECK_EQUAL(inverse_modulo(BigInteger(0), BigInteger(1)), std::optional<BigInteger>(BigInteger(0)));
    CHECK_EQUAL(inverse_modulo(BigInteger(5), BigInteger(1)), std::optional<BigInteger>(BigInteger(0)));

    // ### Random Values ###
    test_support::RandomGenerator random(random_seed + 3);
    for (std::size_t count = 0; count < 200; ++count) {
        const Pieces a = random_value(random, count % 4 == 0 ? 1500 : 300);
        Pieces modulus = random_value(random, count % 4 == 0 ? 1500 : 300);
        if (modulus.empty()) {
            modulus = Pieces{1};
        }
        const std::string label = big_of(a).to_decimal() + " modulo " + big_of(modulus).to_decimal();
        const std::optional<BigInteger> inverse = inverse_modulo(big_of(a), big_of(modulus));
        const Pieces common = reference_gcd(reference_divide(a, modulus).remainder, modulus);
        const bool coprime = common == Pieces{1};
        CHECK_EQUAL_AT(label, inverse.has_value(), coprime);
        if (inverse) {
            const Pieces x = pieces_of(inverse->words());
            CHECK_AT(label, reference_compare(x, modulus) < 0);
            const Pieces one_modulo = reference_divide(Pieces{1}, modulus).remainder;
            CHECK_AT(label, reference_divide(reference_multiply(a, x), modulus).remainder == one_modulo);
        }
    }

    // A prime modulus: every value from 1 to p - 1 has an inverse. 2^521 - 1
    // is a Mersenne prime.
    const BigInteger prime = BigInteger::power_of_two(521).minus(1);
    for (std::size_t count = 0; count < 20; ++count) {
        const BigInteger value = big_of(random_value(random, 520)).plus(1);
        const std::optional<BigInteger> inverse = inverse_modulo(value, prime);
        CHECK_AT(value, inverse.has_value());
        if (inverse) {
            CHECK_EQUAL_AT(value, (value * *inverse) % prime, BigInteger(1));
        }
    }
}

void test_square_roots() {
    using prime_capacitor::integer_square_root;
    CHECK_EQUAL(integer_square_root(BigInteger()), BigInteger());
    CHECK_EQUAL(integer_square_root(BigInteger(1)), BigInteger(1));
    CHECK_EQUAL(integer_square_root(BigInteger(3)), BigInteger(1));
    CHECK_EQUAL(integer_square_root(BigInteger(4)), BigInteger(2));
    CHECK_EQUAL(integer_square_root(BigInteger(UINT64_MAX)), BigInteger(0xFFFFFFFFu));
    CHECK_EQUAL(integer_square_root(BigInteger::power_of_two(4000)), BigInteger::power_of_two(2000));

    test_support::RandomGenerator random(random_seed + 4);
    for (std::size_t count = 0; count < 200; ++count) {
        const Pieces value = random_value(random, count % 4 == 0 ? 8000 : 400);
        const BigInteger root = integer_square_root(big_of(value));
        const Pieces root_pieces = pieces_of(root.words());
        const Pieces next = reference_add(root_pieces, Pieces{1});
        const std::string label = big_of(value).to_decimal();
        CHECK_AT(label, reference_compare(reference_multiply(root_pieces, root_pieces), value) <= 0);
        CHECK_AT(label, reference_compare(reference_multiply(next, next), value) > 0);

        // A perfect square and its neighbours.
        const Pieces square = reference_multiply(value, value);
        CHECK_EQUAL_AT(label, integer_square_root(big_of(square)), big_of(value));
        if (!value.empty()) {
            CHECK_EQUAL_AT(label, integer_square_root(big_of(reference_subtract(square, Pieces{1}))),
                           big_of(reference_subtract(value, Pieces{1})));
            CHECK_EQUAL_AT(label, integer_square_root(big_of(reference_add(square, value))), big_of(value));
        }
    }
}

void test_powers_modulo() {
    using prime_capacitor::power_modulo;
    // ### Known Values ###
    CHECK_EQUAL(power_modulo(BigInteger(2), BigInteger(10), BigInteger(1000)), BigInteger(24));
    CHECK_EQUAL(power_modulo(BigInteger(0), BigInteger(0), BigInteger(7)), BigInteger(1));
    CHECK_EQUAL(power_modulo(BigInteger(5), BigInteger(0), BigInteger(1)), BigInteger(0));
    CHECK_EQUAL(power_modulo(BigInteger(0), BigInteger(5), BigInteger(7)), BigInteger(0));
    CHECK_EQUAL(power_modulo(BigInteger(9), BigInteger(1), BigInteger(7)), BigInteger(2));

    // ### Random Values ###
    test_support::RandomGenerator random(random_seed + 5);
    for (std::size_t count = 0; count < 150; ++count) {
        const Pieces base = random_value(random, 300);
        const Pieces exponent = random_value(random, 80);
        Pieces modulus = random_value(random, 200);
        if (modulus.empty()) {
            modulus = Pieces{1};
        }
        // Both odd and even moduli, since odd ones use Montgomery multiplication.
        if (count % 2 == 0 && reference_bit(modulus, 0)) {
            modulus = reference_add(modulus, Pieces{1});
        }
        const std::string label = big_of(base).to_decimal() + " ^ " + big_of(exponent).to_decimal() + " mod " +
                                  big_of(modulus).to_decimal();
        CHECK_EQUAL_AT(label, power_modulo(big_of(base), big_of(exponent), big_of(modulus)),
                       big_of(reference_power_modulo(base, exponent, modulus)));
    }

    // ### Fermat's Little Theorem ###
    // For a prime p and a not divisible by p, a^(p - 1) = 1 modulo p. 2^607 - 1
    // is a Mersenne prime.
    const BigInteger prime = BigInteger::power_of_two(607).minus(1);
    for (const std::uint64_t base : {2u, 3u, 5u, 123456789u}) {
        CHECK_EQUAL_AT(base, power_modulo(BigInteger(base), prime.minus(1), prime), BigInteger(1));
    }
    // A base that is a multiple of the modulus gives 0 for any exponent above 0.
    CHECK_EQUAL(power_modulo(prime.times(3), BigInteger(5), prime), BigInteger());

    // ### Large Odd Moduli With Short Exponents ###
    // An exponent of 1 or 2 needs only a few Montgomery multiplications, so
    // it must agree with the plain remainder and product. At the full
    // capacity this takes a few seconds in an optimized build; finding the
    // Montgomery constants by repeated doubling would take about 25 seconds.
    const TierValue<std::size_t> largest_modulus_bits{262144, big_integer_capacity_bits};
    test_support::RandomGenerator large_random(random_seed + 7);
    for (const std::size_t modulus_bits : {std::size_t{131072}, largest_modulus_bits.value()}) {
        ReferenceWords modulus_words = random_words_with_bits(large_random, modulus_bits);
        modulus_words[0] |= 1;
        const BigInteger modulus = BigInteger::from_words(modulus_words);
        const BigInteger base = BigInteger::from_words(random_words_with_bits(large_random, modulus_bits / 2));
        const std::string label = std::to_string(modulus_bits) + "-bit odd modulus";
        CHECK_EQUAL_AT(label, power_modulo(base, BigInteger(1), modulus), base);
        CHECK_EQUAL_AT(label, power_modulo(base, BigInteger(2), modulus), base.times(base).modulo(modulus));
        CHECK_EQUAL_AT(label, power_modulo(modulus.minus(1), BigInteger(2), modulus), BigInteger(1));
    }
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
    CHECK_EQUAL(big_integer_capacity_bits, 2097152u);
    CHECK_EQUAL(big_integer_capacity_bits, static_cast<std::size_t>(PC_BIG_INTEGER_CAPACITY_BITS));

    // A maximum outside 1 to 2,097,152 is a mistake by the caller, not in the text.
    const std::size_t invalid_maximums[] = {0, big_integer_capacity_bits + 1, 10000000,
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

    // Maximums above the limit of the primality functions are allowed.
    CHECK_EQUAL(BigInteger::from_decimal("5", maximum_big_integer_bits + 1), BigInteger(5));
    CHECK_EQUAL(BigInteger::from_decimal("5", big_integer_capacity_bits), BigInteger(5));
}

/// For each maximum m, 2^m - 1 must be accepted and 2^m refused.
void test_values_at_the_maximum() {
    const std::size_t maximums[] = {1, 2, 3, 8, 9, 10, 63, 64, 65, 100, 127, 128, 129, 255, 256, 257,
                                    1000, 1023, 1024, 1025, 2048, 4095, 4096, 4097, 65536, 131071, 131072, 131073};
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
        [&] { outcome = exception_thrown_by([&] { BigInteger::from_decimal(nines, big_integer_capacity_bits); }); });
    CHECK_EQUAL(outcome, length_error);
    CHECK_AT("ten million nines, " + std::to_string(elapsed) + " ms", elapsed < maximum_long_text_milliseconds);
    CHECK_EQUAL(exception_thrown_by([&] { BigInteger::from_decimal(nines); }), length_error);

    // A letter at the end makes the text malformed, whatever its length.
    std::string nines_and_letter = nines;
    nines_and_letter.back() = 'x';
    elapsed = milliseconds_taken([&] {
        outcome = exception_thrown_by([&] { BigInteger::from_decimal(nines_and_letter, big_integer_capacity_bits); });
    });
    CHECK_EQUAL(outcome, invalid_number_error);
    CHECK_AT("ten million characters ending in a letter, " + std::to_string(elapsed) + " ms",
             elapsed < maximum_long_text_milliseconds);

    // A million zeros before a 7 are a valid way to write 7.
    const std::string zeros_then_seven = std::string(long_zero_count, '0') + "7";
    BigInteger seven;
    elapsed = milliseconds_taken([&] { seven = BigInteger::from_decimal(zeros_then_seven, big_integer_capacity_bits); });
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
    test_value_at_primality_limit();
    test_value_at_capacity();
    test_random_values();
    test_long_conversions();
    test_words_interface();
    test_powers_of_two();
    test_addition_and_subtraction();
    test_comparisons();
    test_reference_arithmetic();
    test_small_operations();
    test_arithmetic_against_reference();
    test_shifts();
    test_inverses();
    test_square_roots();
    test_powers_modulo();
    test_malformed_text();
    test_maximum_bits_argument();
    test_values_at_the_maximum();
    test_very_long_text();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-big-integer", argument_count, arguments, run_tests);
}
