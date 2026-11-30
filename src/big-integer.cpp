/*
This file is part of Prime Capacitor
big-integer.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-30
Summary: The BigInteger class: reading and writing decimal text, and the
         arithmetic of natural numbers of up to 2,097,152 bits, built on the
         word arithmetic in big-number-arithmetic.hpp.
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

#include "prime-capacitor/big-integer.hpp"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "big-arithmetic.hpp"
#include "big-number-arithmetic.hpp"

namespace prime_capacitor {
namespace {

using detail::Word;
using detail::Words;

// ### Limits ###

static_assert(big_integer_capacity_bits % 64 == 0, "the capacity must be a whole number of words");
static_assert(maximum_big_integer_bits <= big_integer_capacity_bits,
              "the primality functions must not accept more bits than a BigInteger holds");

// The decimal text is read and written in pieces of this many digits.
// 10^9 is below 2^32, which the 32-bit remainder routine needs.
constexpr std::size_t digits_per_piece = 9;
constexpr std::uint32_t piece_base = 1000000000u;

/// An upper bound on the decimal digits of a number with this many bits.
/// log10(2) = 0.30102999..., and the fraction 30103 / 100000 is slightly
/// larger, so the bound is never too small. The product is formed in 64 bits
/// because bits * 30103 passes 2^32 above 142,676 bits, which would wrap a
/// 32-bit std::size_t. The result is below bits, so it fits in std::size_t.
constexpr std::size_t maximum_digits_for_bits(std::size_t bits) noexcept {
    return static_cast<std::size_t>(std::uint64_t{bits} * 30103u / 100000u + 1u);
}

/// The exact number of decimal digits of 2^bits - 1, for bits from 1 to a
/// few million: floor(bits * log10(2)) + 1. The two fractions below enclose
/// log10(2) = 0.301029995663981..., and both give the same floor for the
/// sizes this file checks, which the static assertions confirm.
constexpr std::uint64_t digits_of_all_ones(std::uint64_t bits) noexcept {
    return bits * 30102999566u / 100000000000u + 1;
}
constexpr bool digit_count_is_certain(std::uint64_t bits) noexcept {
    return bits * 30102999566u / 100000000000u == bits * 30102999567u / 100000000000u;
}

// A buffer of PC_DECIMAL_BUFFER_SIZE characters must hold the digits of the
// largest input of the primality functions and a closing null character, and
// a buffer of PC_CAPACITY_DECIMAL_BUFFER_SIZE characters those of the largest
// BigInteger. Both sizes are exact, with no spare characters.
static_assert(PC_DECIMAL_BUFFER_SIZE >= maximum_digits_for_bits(maximum_big_integer_bits) + 1,
              "PC_DECIMAL_BUFFER_SIZE is too small for the largest value");
static_assert(digit_count_is_certain(maximum_big_integer_bits) &&
                  PC_DECIMAL_BUFFER_SIZE == digits_of_all_ones(maximum_big_integer_bits) + 1,
              "PC_DECIMAL_BUFFER_SIZE must be the digits of 2^PC_BIG_INTEGER_MAX_BITS - 1 plus 1");
static_assert(digit_count_is_certain(big_integer_capacity_bits) &&
                  PC_CAPACITY_DECIMAL_BUFFER_SIZE == digits_of_all_ones(big_integer_capacity_bits) + 1,
              "PC_CAPACITY_DECIMAL_BUFFER_SIZE must be the digits of 2^PC_BIG_INTEGER_CAPACITY_BITS - 1 plus 1");

// BigInteger::from_decimal refuses text with more digits than this bound, so
// the bound must admit every value up to the capacity, on 32-bit builds too.
static_assert(maximum_digits_for_bits(big_integer_capacity_bits) >= digits_of_all_ones(big_integer_capacity_bits),
              "maximum_digits_for_bits must not be below the digits of the largest BigInteger");

// ### Conversion Thresholds ###

// Short values are converted piece by piece, which takes time that grows with
// the square of the length. Longer values are split in two at a power of
// 10^9, and the halves are converted separately, so most of the work is in a
// few large multiplications or divisions.
//
// Measured on 2026-11-30 on an Intel Xeon processor, built with GCC 13.3 at
// -O3, on random values of 2,048 to 32,768 words (best of 3 runs). Writing
// 32,768 words (the capacity) in decimal took 7.7 seconds piece by piece and
// 0.59 seconds split; reading the text back took 0.71 and 0.049 seconds.
// For writing, thresholds of 16 and 32 words were within 7 percent of the
// best time at every size, while 64 words was 18 percent slower at 2,048
// words. For reading, thresholds from 288 to 1,152 digits were within 2
// percent of each other at every size.

/// Values of at most this many words are written piece by piece.
constexpr std::size_t piecewise_output_words = 32;

/// Texts of at most this many digits are read piece by piece. 576 digits are
/// about 30 words.
constexpr std::size_t piecewise_input_digits = 576;

// ### Helpers ###

/// Removes zero words from the top, so that every value has one form.
void remove_leading_zeros(std::vector<Word>& words) noexcept {
    while (!words.empty() && words.back() == 0) {
        words.pop_back();
    }
}

/// A count written with commas between groups of three digits, such as
/// "131,072", to match the way numbers appear in the rest of the messages.
std::string with_commas(std::size_t count) {
    std::string digits = std::to_string(count);
    for (std::size_t position = digits.size(); position > 3; position -= 3) {
        digits.insert(position - 3, 1, ',');
    }
    return digits;
}

[[noreturn]] void throw_too_large(std::size_t bits, std::size_t maximum_bits) {
    throw std::length_error("The number has " + with_commas(bits) + " bits, which is more than the maximum of " +
                            with_commas(maximum_bits) + " bits. Use a smaller number.");
}

[[noreturn]] void throw_division_by_zero() {
    throw std::domain_error("The divisor is zero, and division by zero has no result. Use a divisor of 1 or more.");
}

[[noreturn]] void throw_zero_modulus() {
    throw std::domain_error("The modulus is zero, and nothing can be reduced modulo zero. Use a modulus of 1 or more.");
}

[[noreturn]] void throw_negative_difference() {
    throw std::domain_error("The result of the subtraction would be negative. Subtract a smaller value.");
}

/// words = words * factor + addend, with factor and addend below 2^64.
void multiply_and_add(std::vector<Word>& words, Word factor, Word addend) {
    Word carry = addend;
    for (Word& word : words) {
        word = detail::multiply_add(word, factor, carry, 0, carry);
    }
    if (carry != 0) {
        words.push_back(carry);
    }
}

/// Divides words by divisor in place, where divisor is below 2^32, and returns
/// the remainder. The value is read 32 bits at a time, so every intermediate
/// number fits in 64 bits.
std::uint32_t divide_in_place(std::vector<Word>& words, std::uint32_t divisor) noexcept {
    const Word low_mask = 0xFFFFFFFFu;
    Word remainder = 0;
    for (std::size_t i = words.size(); i-- > 0;) {
        const Word high_part = (remainder << 32) | (words[i] >> 32);
        const Word high_quotient = high_part / divisor;
        remainder = high_part % divisor;
        const Word low_part = (remainder << 32) | (words[i] & low_mask);
        const Word low_quotient = low_part / divisor;
        remainder = low_part % divisor;
        words[i] = (high_quotient << 32) | low_quotient;
    }
    remove_leading_zeros(words);
    return static_cast<std::uint32_t>(remainder);
}

// ### Powers Of Ten For Conversions ###

/// powers[k] = 10^(9 * 2^k), the split points of the conversions. Each power
/// is the square of the one before, and only as many are built as a
/// conversion needs.
class PiecePowers {
public:
    /// The power with index, which is built along with any before it.
    const Words& power(std::size_t index) {
        if (powers_.empty()) {
            powers_.push_back(Words{piece_base});
        }
        while (powers_.size() <= index) {
            powers_.push_back(detail::square(powers_.back()));
        }
        return powers_[index];
    }

    /// The number of digits in the low part of a split at power(index).
    static std::size_t digits_below(std::size_t index) noexcept { return digits_per_piece << index; }

private:
    std::vector<Words> powers_;
};

// ### Reading Decimal Text ###

/// The value of digits, which hold only 0 to 9, piece by piece. The first
/// piece takes the leftover digits, so the rest have 9 each.
Words read_piecewise(std::string_view digits) {
    Words words;
    std::size_t position = 0;
    std::size_t piece_length = digits.size() % digits_per_piece;
    if (piece_length == 0) {
        piece_length = digits_per_piece;
    }
    while (position < digits.size()) {
        Word piece = 0;
        Word factor = 1;
        for (std::size_t i = 0; i < piece_length; ++i) {
            piece = piece * 10 + static_cast<Word>(digits[position + i] - '0');
            factor *= 10;
        }
        multiply_and_add(words, factor, piece);
        position += piece_length;
        piece_length = digits_per_piece;
    }
    remove_leading_zeros(words);
    return words;
}

/// The value of digits, split as high * 10^d + low, where low is the last d
/// digits and d = 9 * 2^k is at least half of the length. The parts are read
/// the same way, and the product uses the Karatsuba method.
Words read_decimal(std::string_view digits, PiecePowers& powers) {
    if (digits.size() <= piecewise_input_digits) {
        return read_piecewise(digits);
    }
    std::size_t index = 0;
    while (2 * PiecePowers::digits_below(index) < digits.size()) {
        ++index;
    }
    // digits_below(index) is at least half of the length and, since the
    // length is above piecewise_input_digits, less than the whole length.
    const std::size_t low_length = PiecePowers::digits_below(index);
    const Words high = read_decimal(digits.substr(0, digits.size() - low_length), powers);
    const Words low = read_decimal(digits.substr(digits.size() - low_length), powers);
    return detail::add(detail::multiply(high, powers.power(index)), low);
}

// ### Writing Decimal Text ###

/// Appends the digits of value to text piece by piece. With width 0 the
/// digits have no leading zeros, and zero writes nothing; otherwise exactly
/// width digits are written, with leading zeros. value must be below
/// 10^width when width is not 0.
void write_piecewise(Words value, std::size_t width, std::string& text) {
    std::string reversed;
    while (!value.empty()) {
        std::uint32_t piece = divide_in_place(value, piece_base);
        // Every piece except the most significant one has exactly 9 digits.
        for (std::size_t i = 0; i < digits_per_piece && (piece != 0 || !value.empty()); ++i) {
            reversed.push_back(static_cast<char>('0' + piece % 10));
            piece /= 10;
        }
    }
    if (reversed.size() < width) {
        reversed.append(width - reversed.size(), '0');
    }
    text.append(reversed.rbegin(), reversed.rend());
}

/// Appends the digits of value to text as write_piecewise does. A long value
/// is divided by a power 10^d with about half as many words, d = 9 * 2^k;
/// the quotient is written first and the remainder after it with exactly d
/// digits.
void write_decimal(const Words& value, std::size_t width, std::string& text, PiecePowers& powers) {
    if (value.size() <= piecewise_output_words) {
        write_piecewise(value, width, text);
        return;
    }
    std::size_t index = 0;
    while (powers.power(index + 1).size() * 2 <= value.size() + 1) {
        ++index;
    }
    // power(index) has at most about half the words of value, which has more
    // than piecewise_output_words words, so the quotient is not zero.
    const detail::DivisionResult parts = detail::divide(value, powers.power(index));
    const std::size_t low_width = PiecePowers::digits_below(index);
    write_decimal(parts.quotient, width == 0 ? 0 : width - low_width, text, powers);
    write_decimal(parts.remainder, low_width, text, powers);
}

} // namespace

// ### Construction ###

BigInteger::BigInteger() noexcept = default;

BigInteger::BigInteger(std::uint64_t value) {
    if (value != 0) {
        words_.push_back(value);
    }
}

BigInteger BigInteger::from_words(std::vector<std::uint64_t> words) {
    remove_leading_zeros(words);
    const std::size_t bits = detail::bit_length_of_words(words.data(), words.size());
    if (bits > big_integer_capacity_bits) {
        throw_too_large(bits, big_integer_capacity_bits);
    }
    BigInteger result;
    result.words_ = std::move(words);
    return result;
}

BigInteger BigInteger::from_decimal(std::string_view text, std::size_t maximum_bits) {
    // ### Validate Inputs ###
    if (maximum_bits == 0 || maximum_bits > big_integer_capacity_bits) {
        throw std::invalid_argument("The maximum number of bits must be from 1 to " +
                                    with_commas(big_integer_capacity_bits) + ". Pass a maximum in that range.");
    }
    if (text.empty()) {
        throw InvalidNumberError("The number is empty. Give at least one digit from 0 to 9.");
    }
    for (std::size_t position = 0; position < text.size(); ++position) {
        if (text[position] < '0' || text[position] > '9') {
            throw InvalidNumberError("Character " + std::to_string(position + 1) +
                                     " of the number is not a digit. Use only the digits 0 to 9, with no sign, "
                                     "spaces, or separators.");
        }
    }
    std::size_t first_digit = 0;
    while (first_digit + 1 < text.size() && text[first_digit] == '0') {
        ++first_digit;
    }
    const std::string_view digits = text.substr(first_digit);
    if (digits.size() > maximum_digits_for_bits(maximum_bits)) {
        throw std::length_error("The number has " + with_commas(digits.size()) +
                                " digits, which is more than a number of at most " + with_commas(maximum_bits) +
                                " bits can have. Use a smaller number.");
    }

    // ### Convert The Digits ###
    PiecePowers powers;
    Words words = read_decimal(digits, powers);

    const std::size_t bits = detail::bit_length_of_words(words.data(), words.size());
    if (bits > maximum_bits) {
        throw_too_large(bits, maximum_bits);
    }
    BigInteger result;
    result.words_ = std::move(words);
    return result;
}

BigInteger BigInteger::power_of_two(std::size_t exponent) {
    if (exponent >= big_integer_capacity_bits) {
        // The exponent is not echoed back, because adding 1 to it to count
        // the bits could overflow.
        throw std::length_error("A power of two with that exponent has more than " +
                                with_commas(big_integer_capacity_bits) + " bits. Use an exponent below " +
                                with_commas(big_integer_capacity_bits) + ".");
    }
    std::vector<Word> words(exponent / 64 + 1, 0);
    words.back() = Word{1} << (exponent % 64);
    BigInteger result;
    result.words_ = std::move(words);
    return result;
}

// ### Conversion ###

std::string BigInteger::to_decimal() const {
    if (words_.empty()) {
        return "0";
    }
    std::string text;
    text.reserve(maximum_digits_for_bits(bit_length()));
    PiecePowers powers;
    write_decimal(words_, 0, text, powers);
    return text;
}

std::size_t BigInteger::bit_length() const noexcept {
    return detail::bit_length_of_words(words_.data(), words_.size());
}

std::optional<std::uint64_t> BigInteger::to_uint64() const noexcept {
    if (words_.size() > 1) {
        return std::nullopt;
    }
    return words_.empty() ? 0 : words_[0];
}

// ### Addition And Subtraction ###

BigInteger BigInteger::plus(std::uint64_t value) const {
    std::vector<Word> words = words_;
    Word carry = value;
    for (std::size_t i = 0; i < words.size() && carry != 0; ++i) {
        words[i] += carry;
        carry = static_cast<Word>(words[i] < carry);
    }
    if (carry != 0) {
        words.push_back(carry);
    }
    return from_words(std::move(words));
}

BigInteger BigInteger::plus(const BigInteger& other) const {
    return from_words(detail::add(words_, other.words_));
}

BigInteger BigInteger::minus(std::uint64_t value) const {
    if (compare(BigInteger(value)) < 0) {
        throw_negative_difference();
    }
    std::vector<Word> words = words_;
    Word borrow = value;
    for (std::size_t i = 0; i < words.size() && borrow != 0; ++i) {
        const Word before = words[i];
        words[i] = before - borrow;
        borrow = static_cast<Word>(before < borrow);
    }
    remove_leading_zeros(words);
    BigInteger result;
    result.words_ = std::move(words);
    return result;
}

BigInteger BigInteger::minus(const BigInteger& other) const {
    if (compare(other) < 0) {
        throw_negative_difference();
    }
    BigInteger result;
    result.words_ = detail::subtract(words_, other.words_);
    return result;
}

// ### Multiplication ###

BigInteger BigInteger::times(std::uint64_t factor) const {
    return times(BigInteger(factor));
}

BigInteger BigInteger::times(const BigInteger& other) const {
    if (is_zero() || other.is_zero()) {
        return BigInteger();
    }
    // A product of numbers of a and b bits has a + b - 1 or a + b bits. A
    // product that surely has too many is refused before any arithmetic, so
    // a mistaken call does not spend time and memory on it.
    const std::size_t lowest_bits = bit_length() + other.bit_length() - 1;
    if (lowest_bits > big_integer_capacity_bits) {
        throw std::length_error("The product has at least " + with_commas(lowest_bits) +
                                " bits, which is more than the maximum of " + with_commas(big_integer_capacity_bits) +
                                " bits. Multiply smaller numbers.");
    }
    return from_words(detail::multiply(words_, other.words_));
}

// ### Division ###

BigInteger::DivisionResult BigInteger::divide(const BigInteger& divisor) const {
    if (divisor.is_zero()) {
        throw_division_by_zero();
    }
    detail::DivisionResult parts = detail::divide(words_, divisor.words_);
    DivisionResult result;
    result.quotient.words_ = std::move(parts.quotient);
    result.remainder.words_ = std::move(parts.remainder);
    return result;
}

BigInteger BigInteger::divided_by(const BigInteger& divisor) const {
    return divide(divisor).quotient;
}

BigInteger BigInteger::modulo(const BigInteger& divisor) const {
    return divide(divisor).remainder;
}

// ### Shifts ###

BigInteger BigInteger::shifted_left(std::size_t bits) const {
    if (is_zero()) {
        return BigInteger();
    }
    // bit_length() is at most the capacity, so the subtraction cannot wrap,
    // and comparing this way cannot overflow for any count.
    if (bits > big_integer_capacity_bits - bit_length()) {
        throw std::length_error("The shifted number would have more than " + with_commas(big_integer_capacity_bits) +
                                " bits, which is the maximum. Use a smaller shift or a smaller number.");
    }
    BigInteger result;
    result.words_ = detail::shift_left(words_, bits);
    return result;
}

BigInteger BigInteger::shifted_right(std::size_t bits) const {
    BigInteger result;
    result.words_ = detail::shift_right(words_, bits);
    return result;
}

int BigInteger::compare(const BigInteger& other) const noexcept {
    if (words_.size() != other.words_.size()) {
        return words_.size() < other.words_.size() ? -1 : 1;
    }
    return detail::compare_words(words_.data(), other.words_.data(), words_.size());
}

// ### Number Theory ###

BigInteger gcd(const BigInteger& a, const BigInteger& b) {
    return BigInteger::from_words(detail::gcd(a.words(), b.words()));
}

std::optional<BigInteger> inverse_modulo(const BigInteger& a, const BigInteger& modulus) {
    if (modulus.is_zero()) {
        throw_zero_modulus();
    }
    std::optional<Words> inverse = detail::inverse_modulo(a.words(), modulus.words());
    if (!inverse) {
        return std::nullopt;
    }
    return BigInteger::from_words(std::move(*inverse));
}

BigInteger integer_square_root(const BigInteger& a) {
    return BigInteger::from_words(detail::integer_square_root(a.words()));
}

BigInteger power_modulo(const BigInteger& base, const BigInteger& exponent, const BigInteger& modulus) {
    if (modulus.is_zero()) {
        throw_zero_modulus();
    }
    return BigInteger::from_words(detail::power_modulo(base.words(), exponent.words(), modulus.words()));
}

} // namespace prime_capacitor
