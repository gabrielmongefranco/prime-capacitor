/*
This file is part of Prime Capacitor
big-integer.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: C++17 interface for integers of up to 4,096 bits: the BigInteger class
         and is prime, next prime, and previous prime for it.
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

#ifndef PRIME_CAPACITOR_BIG_INTEGER_HPP
#define PRIME_CAPACITOR_BIG_INTEGER_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "prime-capacitor.h"

namespace prime_capacitor {

enum class Mode;

/// The largest number of bits that a BigInteger can hold: 4,096. A number of
/// this size has up to 1,234 decimal digits.
inline constexpr std::size_t maximum_big_integer_bits = PC_BIG_INTEGER_MAX_BITS;

/// The input size that BigInteger::from_decimal accepts when the caller does
/// not choose one: 1,024 bits, or 309 decimal digits.
///
/// The time to prove that a number is prime grows quickly with its size, so a
/// program that reads numbers from untrusted users should keep a limit. The
/// usage page lists measured times for each size.
inline constexpr std::size_t default_maximum_input_bits = 1024;

/// Thrown when text that should hold a decimal integer does not, such as an
/// empty string, a sign, a space, or any character other than 0 to 9.
class PRIME_CAPACITOR_TYPE_API InvalidNumberError : public std::invalid_argument {
public:
    using std::invalid_argument::invalid_argument;
};

/// A non-negative integer of up to maximum_big_integer_bits bits.
///
/// The class exists to pass large numbers to the library and to read the
/// answers back. It offers only the arithmetic that callers need to build
/// inputs: adding and subtracting 64-bit values and powers of two.
///
/// Every operation that would produce a value above the maximum throws
/// std::length_error. Objects are values: they can be copied, moved, and
/// compared, and a const object can be used by several threads at once.
class BigInteger {
public:
    /// Zero.
    PRIME_CAPACITOR_API BigInteger() noexcept;

    /// The value of a 64-bit integer.
    PRIME_CAPACITOR_API explicit BigInteger(std::uint64_t value);

    /// Reads a decimal integer, such as "340282366920938463463374607431768211507".
    ///
    /// The text must hold only the digits 0 to 9, with no sign, spaces, or
    /// separators. Leading zeros are allowed. The value must have at most
    /// maximum_bits bits, and maximum_bits must be from 1 to
    /// maximum_big_integer_bits.
    ///
    /// Throws InvalidNumberError when the text is not a decimal integer,
    /// std::length_error when the value has more than maximum_bits bits, and
    /// std::invalid_argument when maximum_bits is outside its range. The text
    /// is checked before any arithmetic, so a very long text is rejected
    /// quickly.
    PRIME_CAPACITOR_API static BigInteger from_decimal(std::string_view text,
                                                       std::size_t maximum_bits = default_maximum_input_bits);

    /// 2 raised to exponent. Throws std::length_error when exponent is
    /// maximum_big_integer_bits or more.
    PRIME_CAPACITOR_API static BigInteger power_of_two(std::size_t exponent);

    /// The value in decimal, with no leading zeros. Zero is "0".
    PRIME_CAPACITOR_API std::string to_decimal() const;

    /// The number of bits needed to write the value in binary. Zero needs 0 bits.
    PRIME_CAPACITOR_API std::size_t bit_length() const noexcept;

    /// The value as a 64-bit integer, or no value when it does not fit.
    PRIME_CAPACITOR_API std::optional<std::uint64_t> to_uint64() const noexcept;

    /// The value plus a 64-bit integer. Throws std::length_error when the sum
    /// has more than maximum_big_integer_bits bits.
    PRIME_CAPACITOR_API BigInteger plus(std::uint64_t value) const;

    /// The value minus a 64-bit integer. Throws std::domain_error when the
    /// result would be negative.
    PRIME_CAPACITOR_API BigInteger minus(std::uint64_t value) const;

    /// Compares two values: negative when this one is smaller, 0 when they are
    /// equal, and positive when this one is larger.
    PRIME_CAPACITOR_API int compare(const BigInteger& other) const noexcept;

    /// The 64-bit words of the value, lowest word first, with no zero word at
    /// the end. Zero has no words.
    const std::vector<std::uint64_t>& words() const noexcept { return words_; }

    /// Builds a value from 64-bit words, lowest word first. Zero words at the
    /// end are allowed and removed. Throws std::length_error when the value
    /// has more than maximum_big_integer_bits bits.
    PRIME_CAPACITOR_API static BigInteger from_words(std::vector<std::uint64_t> words);

private:
    std::vector<std::uint64_t> words_;
};

inline bool operator==(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) == 0; }
inline bool operator!=(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) != 0; }
inline bool operator<(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) < 0; }
inline bool operator<=(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) <= 0; }
inline bool operator>(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) > 0; }
inline bool operator>=(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) >= 0; }

/// Is prime for a BigInteger. Returns true when n is prime. The answer is
/// exact for every n.
///
/// Inputs below 2^64 are answered exactly as by the 64-bit function, including
/// the choice of test by mode. Inputs of 2^64 and above always use the
/// bounded-base test, because the fixed-base test is proven only below 2^64,
/// so both modes give the same result there. A composite input is usually
/// rejected after one Miller-Rabin test. A prime input needs every base up to
/// 2 * ln(n)^2, so the time for a prime grows quickly with its size.
///
/// Throws std::bad_alloc when memory runs out. Safe to use from several
/// threads at once. It does not run in constant time.
PRIME_CAPACITOR_API bool is_prime(const BigInteger& n, Mode mode);
PRIME_CAPACITOR_API bool is_prime(const BigInteger& n);

/// Next prime for a BigInteger: the smallest prime greater than n. The search
/// is strict, so the next prime after 7 is 11. For n below 2 the result is 2.
///
/// Every number between n and the result is proven composite, by a small
/// factor or by a failed Miller-Rabin test, and the result is proven prime as
/// by is_prime. Throws std::length_error when the result would have more than
/// maximum_big_integer_bits bits, and std::bad_alloc when memory runs out.
PRIME_CAPACITOR_API BigInteger next_prime(const BigInteger& n, Mode mode);
PRIME_CAPACITOR_API BigInteger next_prime(const BigInteger& n);

/// Previous prime for a BigInteger: the largest prime less than n, or no value
/// when n is 2 or less. The search is strict and proves its answer as
/// next_prime does. Throws std::bad_alloc when memory runs out.
PRIME_CAPACITOR_API std::optional<BigInteger> previous_prime(const BigInteger& n, Mode mode);
PRIME_CAPACITOR_API std::optional<BigInteger> previous_prime(const BigInteger& n);

/// Runs the bounded-base test on n with no prime table and no trial division:
/// Miller-Rabin with every prime base up to 2 * ln(n)^2, computed from the bit
/// length of n as for 64-bit inputs. Returns true when n is prime. The answer
/// is exact for every n. Throws std::bad_alloc when memory runs out.
PRIME_CAPACITOR_API bool is_prime_bounded_base(const BigInteger& n);

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_BIG_INTEGER_HPP
