/*
This file is part of Prime Capacitor
big-integer.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: The BigInteger class: reading and writing decimal text, and the few
         arithmetic operations that callers need to build inputs.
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
#include <utility>

#include "big-arithmetic.hpp"

namespace prime_capacitor {
namespace {

using detail::Word;

// ### Limits ###

static_assert(maximum_big_integer_bits % 64 == 0, "the maximum must be a whole number of words");

// The decimal text is read and written in pieces of this many digits.
// 10^9 is below 2^32, which the 32-bit remainder routine needs.
constexpr std::size_t digits_per_piece = 9;
constexpr std::uint32_t piece_base = 1000000000u;

/// An upper bound on the decimal digits of a number with this many bits.
/// log10(2) = 0.30102999..., and the fraction 30103 / 100000 is slightly
/// larger, so the bound is never too small.
constexpr std::size_t maximum_digits_for_bits(std::size_t bits) noexcept {
    return bits * 30103 / 100000 + 1;
}

// A buffer of PC_DECIMAL_BUFFER_SIZE characters must hold the digits of the
// largest value and a closing null character.
static_assert(PC_DECIMAL_BUFFER_SIZE >= maximum_digits_for_bits(maximum_big_integer_bits) + 1,
              "PC_DECIMAL_BUFFER_SIZE is too small for the largest value");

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
    if (bits > maximum_big_integer_bits) {
        throw_too_large(bits, maximum_big_integer_bits);
    }
    BigInteger result;
    result.words_ = std::move(words);
    return result;
}

BigInteger BigInteger::from_decimal(std::string_view text, std::size_t maximum_bits) {
    // ### Validate Inputs ###
    if (maximum_bits == 0 || maximum_bits > maximum_big_integer_bits) {
        throw std::invalid_argument("The maximum number of bits must be from 1 to " +
                                    with_commas(maximum_big_integer_bits) + ". Pass a maximum in that range.");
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
    std::vector<Word> words;
    std::size_t position = 0;
    // The first piece takes the leftover digits, so the rest have 9 each.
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

    const std::size_t bits = detail::bit_length_of_words(words.data(), words.size());
    if (bits > maximum_bits) {
        throw_too_large(bits, maximum_bits);
    }
    BigInteger result;
    result.words_ = std::move(words);
    return result;
}

BigInteger BigInteger::power_of_two(std::size_t exponent) {
    if (exponent >= maximum_big_integer_bits) {
        // The exponent is not echoed back, because adding 1 to it to count
        // the bits could overflow.
        throw std::length_error("A power of two with that exponent has more than " +
                                with_commas(maximum_big_integer_bits) + " bits. Use an exponent below " +
                                with_commas(maximum_big_integer_bits) + ".");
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
    std::vector<Word> remaining = words_;
    std::string reversed;
    while (!remaining.empty()) {
        std::uint32_t piece = divide_in_place(remaining, piece_base);
        // Every piece except the most significant one has exactly 9 digits.
        for (std::size_t i = 0; i < digits_per_piece && (piece != 0 || !remaining.empty()); ++i) {
            reversed.push_back(static_cast<char>('0' + piece % 10));
            piece /= 10;
        }
    }
    return std::string(reversed.rbegin(), reversed.rend());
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

// ### Arithmetic ###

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

BigInteger BigInteger::minus(std::uint64_t value) const {
    if (compare(BigInteger(value)) < 0) {
        throw std::domain_error("The result of the subtraction would be negative. Subtract a smaller value.");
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

int BigInteger::compare(const BigInteger& other) const noexcept {
    if (words_.size() != other.words_.size()) {
        return words_.size() < other.words_.size() ? -1 : 1;
    }
    return detail::compare_words(words_.data(), other.words_.data(), words_.size());
}

} // namespace prime_capacitor
