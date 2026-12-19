/*
This file is part of Prime Capacitor
big-integer.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-19
Summary: C++17 interface for integers of up to 2,097,152 bits: the BigInteger
         class with its arithmetic, and is prime, next prime, and previous
         prime for numbers of up to 131,072 bits.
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

/// The largest number of bits that a BigInteger can hold: 2,097,152 (2^21).
/// A number of this size has up to 631,306 decimal digits. Every operation
/// that would produce a larger value throws std::length_error.
inline constexpr std::size_t big_integer_capacity_bits = PC_BIG_INTEGER_CAPACITY_BITS;

/// The largest number of bits that is prime, next prime, previous prime, and
/// is_prime_bounded_base accept for a BigInteger: 131,072 (2^17). A number of
/// this size has up to 39,457 decimal digits. Those functions throw
/// std::length_error for a larger input, and next prime also when its result
/// would be larger.
inline constexpr std::size_t maximum_big_integer_bits = PC_BIG_INTEGER_MAX_BITS;

/// The input size that BigInteger::from_decimal accepts when the caller does
/// not choose one: 1,024 bits, or 309 decimal digits.
///
/// The time to prove that a number is prime grows quickly with its size, so a
/// program that reads numbers from untrusted users should keep a limit. The
/// usage page lists measured times for each size.
inline constexpr std::size_t default_maximum_input_bits = 1024;

/// The largest thread count that the functions for large numbers accept: 64.
inline constexpr unsigned maximum_thread_count = PC_MAX_THREAD_COUNT;

/// The thread count that asks for one thread for each processor, as reported
/// by std::thread::hardware_concurrency, and at most maximum_thread_count.
/// When the system reports no count, the test uses one thread.
inline constexpr unsigned all_processors = PC_ALL_PROCESSORS;

/// Thrown when text that should hold a decimal integer does not, such as an
/// empty string, a sign, a space, or any character other than 0 to 9.
class PRIME_CAPACITOR_TYPE_API InvalidNumberError : public std::invalid_argument {
public:
    using std::invalid_argument::invalid_argument;
};

/// A non-negative integer of up to big_integer_capacity_bits bits.
///
/// The class passes large numbers to the library and reads the answers back,
/// and it has the arithmetic of the natural numbers: addition, subtraction,
/// multiplication, division with remainder, shifts, and, as free functions,
/// the greatest common divisor, inverses and powers modulo a number, and the
/// integer square root. Every result is exact.
///
/// Every operation that would produce a value above the capacity throws
/// std::length_error, and every operation that would produce a negative
/// value or divide by zero throws std::domain_error. Every operation that
/// builds a value throws std::bad_alloc when memory runs out. Objects are
/// values: they can be copied, moved, and compared, and a const object can be
/// used by several threads at once. The operations do not run in constant
/// time, so they are not suited to secret values in cryptography.
class BigInteger {
public:
    struct DivisionResult;

    /// Zero.
    PRIME_CAPACITOR_API BigInteger() noexcept;

    /// The value of a 64-bit integer.
    PRIME_CAPACITOR_API explicit BigInteger(std::uint64_t value);

    /// Reads a decimal integer, such as "340282366920938463463374607431768211507".
    ///
    /// The text must hold only the digits 0 to 9, with no sign, spaces, or
    /// separators. Leading zeros are allowed. The value must have at most
    /// maximum_bits bits, and maximum_bits must be from 1 to
    /// big_integer_capacity_bits.
    ///
    /// Throws InvalidNumberError when the text is not a decimal integer,
    /// std::length_error when the value has more than maximum_bits bits, and
    /// std::invalid_argument when maximum_bits is outside its range. The text
    /// is checked before any arithmetic, so a very long text is rejected
    /// quickly.
    PRIME_CAPACITOR_API static BigInteger from_decimal(std::string_view text,
                                                       std::size_t maximum_bits = default_maximum_input_bits);

    /// 2 raised to exponent. Throws std::length_error when exponent is
    /// big_integer_capacity_bits or more.
    PRIME_CAPACITOR_API static BigInteger power_of_two(std::size_t exponent);

    /// The value in decimal, with no leading zeros. Zero is "0". Measured on
    /// one core of a 2026 Intel Xeon processor, a number of the full capacity
    /// takes about 0.11 seconds to write, and from_decimal, given
    /// big_integer_capacity_bits as maximum_bits, reads it back in about 0.05
    /// seconds. With the default maximum_bits, from_decimal refuses any text
    /// of more than 1,024 bits.
    PRIME_CAPACITOR_API std::string to_decimal() const;

    /// The number of bits needed to write the value in binary. Zero needs 0 bits.
    PRIME_CAPACITOR_API std::size_t bit_length() const noexcept;

    /// The value as a 64-bit integer, or no value when it does not fit.
    PRIME_CAPACITOR_API std::optional<std::uint64_t> to_uint64() const noexcept;

    /// True when the value is zero.
    bool is_zero() const noexcept { return words_.empty(); }

    /// True when the value is even. Zero is even.
    bool is_even() const noexcept { return words_.empty() || (words_[0] & 1u) == 0; }

    /// The value plus a 64-bit integer. Throws std::length_error when the sum
    /// has more than big_integer_capacity_bits bits.
    PRIME_CAPACITOR_API BigInteger plus(std::uint64_t value) const;

    /// The value plus other. Throws std::length_error when the sum has more
    /// than big_integer_capacity_bits bits.
    PRIME_CAPACITOR_API BigInteger plus(const BigInteger& other) const;

    /// The value minus a 64-bit integer. Throws std::domain_error when the
    /// result would be negative.
    PRIME_CAPACITOR_API BigInteger minus(std::uint64_t value) const;

    /// The value minus other. Throws std::domain_error when other is larger,
    /// since the result would be negative.
    PRIME_CAPACITOR_API BigInteger minus(const BigInteger& other) const;

    /// The value times a 64-bit integer. Throws std::length_error when the
    /// product has more than big_integer_capacity_bits bits.
    PRIME_CAPACITOR_API BigInteger times(std::uint64_t factor) const;

    /// The value times other. Throws std::length_error when the product has
    /// more than big_integer_capacity_bits bits. A product that is surely
    /// too large is refused before any arithmetic. Large products use the
    /// Karatsuba method, so the time grows with about the 1.6th power of
    /// the size.
    PRIME_CAPACITOR_API BigInteger times(const BigInteger& other) const;

    /// The quotient and the remainder of the value divided by divisor: the
    /// quotient is the value divided by divisor and rounded down, and the
    /// remainder is the value minus quotient times divisor, which is below
    /// divisor. When the divisor or the quotient has fewer than 48 words
    /// (3,072 bits), the time grows with the size of the divisor times the
    /// size of the quotient. Larger divisions use a divide-and-conquer method
    /// built on the Karatsuba products, which takes about as long as two or
    /// three products: on one core of a 2026 Intel Xeon processor, dividing
    /// a number of 2,097,151 bits by one of 1,048,576 bits took about 0.026
    /// seconds. A quotient longer than the divisor is found one block of
    /// divisor length at a time, so for a fixed divisor the time grows in
    /// proportion to the length of the value: dividing a number of 2,097,151
    /// bits by one of 3,072 bits took about 0.0023 seconds. Throws
    /// std::domain_error when divisor is zero.
    PRIME_CAPACITOR_API DivisionResult divide(const BigInteger& divisor) const;

    /// The quotient of divide: the value divided by divisor, rounded down.
    /// Throws std::domain_error when divisor is zero.
    PRIME_CAPACITOR_API BigInteger divided_by(const BigInteger& divisor) const;

    /// The remainder of divide, from 0 to divisor - 1. Throws
    /// std::domain_error when divisor is zero.
    PRIME_CAPACITOR_API BigInteger modulo(const BigInteger& divisor) const;

    /// The value times 2^bits. Zero shifted by any count is zero. Throws
    /// std::length_error when the result has more than
    /// big_integer_capacity_bits bits.
    PRIME_CAPACITOR_API BigInteger shifted_left(std::size_t bits) const;

    /// The value divided by 2^bits, rounded down. A count of bit_length() or
    /// more gives zero.
    PRIME_CAPACITOR_API BigInteger shifted_right(std::size_t bits) const;

    /// Compares two values: negative when this one is smaller, 0 when they are
    /// equal, and positive when this one is larger.
    PRIME_CAPACITOR_API int compare(const BigInteger& other) const noexcept;

    /// The 64-bit words of the value, lowest word first, with no zero word at
    /// the end. Zero has no words.
    const std::vector<std::uint64_t>& words() const noexcept { return words_; }

    /// Builds a value from 64-bit words, lowest word first. Zero words at the
    /// end are allowed and removed. Throws std::length_error when the value
    /// has more than big_integer_capacity_bits bits.
    PRIME_CAPACITOR_API static BigInteger from_words(std::vector<std::uint64_t> words);

private:
    std::vector<std::uint64_t> words_;
};

/// The result of BigInteger::divide: quotient * divisor + remainder equals
/// the value that was divided, and remainder is below divisor.
struct BigInteger::DivisionResult {
    BigInteger quotient;
    BigInteger remainder;
};

inline bool operator==(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) == 0; }
inline bool operator!=(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) != 0; }
inline bool operator<(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) < 0; }
inline bool operator<=(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) <= 0; }
inline bool operator>(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) > 0; }
inline bool operator>=(const BigInteger& a, const BigInteger& b) noexcept { return a.compare(b) >= 0; }

// The arithmetic operators call the member functions above and throw as
// they do.

inline BigInteger operator+(const BigInteger& a, const BigInteger& b) { return a.plus(b); }
inline BigInteger operator+(const BigInteger& a, std::uint64_t b) { return a.plus(b); }
inline BigInteger operator-(const BigInteger& a, const BigInteger& b) { return a.minus(b); }
inline BigInteger operator-(const BigInteger& a, std::uint64_t b) { return a.minus(b); }
inline BigInteger operator*(const BigInteger& a, const BigInteger& b) { return a.times(b); }
inline BigInteger operator*(const BigInteger& a, std::uint64_t b) { return a.times(b); }
inline BigInteger operator/(const BigInteger& a, const BigInteger& b) { return a.divided_by(b); }
inline BigInteger operator%(const BigInteger& a, const BigInteger& b) { return a.modulo(b); }
inline BigInteger operator<<(const BigInteger& a, std::size_t bits) { return a.shifted_left(bits); }
inline BigInteger operator>>(const BigInteger& a, std::size_t bits) { return a.shifted_right(bits); }

/// The greatest common divisor of a and b: the largest number that divides
/// both. gcd(a, 0) is a, so gcd(0, 0) is 0. Uses Lehmer's method, whose time
/// grows with the square of the size: on one core of a 2026 Intel Xeon
/// processor, two random numbers took about 0.013 seconds at 131,072 bits
/// and 3.2 seconds at 2,097,151 bits. Throws std::bad_alloc when memory
/// runs out.
PRIME_CAPACITOR_API BigInteger gcd(const BigInteger& a, const BigInteger& b);

/// The inverse of a modulo modulus: the x from 0 to modulus - 1 for which
/// a * x leaves the remainder 1 when divided by modulus. Returns no value
/// when a and modulus have a common factor above 1, since no inverse exists
/// then. Every number has the inverse 0 modulo 1. Throws std::domain_error
/// when modulus is zero.
///
/// A modulus that is a power of 2 uses Newton's iteration, which takes
/// about as long as a few products: 0.04 seconds at 1,048,576 bits on one
/// core of a 2026 Intel Xeon processor. Any other modulus uses Lehmer's
/// method on its odd part, whose time grows with the square of the size:
/// 0.027 seconds for an odd modulus of 131,072 bits and 6.7 seconds for one
/// of 2,097,151 bits.
PRIME_CAPACITOR_API std::optional<BigInteger> inverse_modulo(const BigInteger& a, const BigInteger& modulus);

/// The integer square root of a: the largest x with x * x at most a. Uses
/// Newton's method, whose last steps each take one division: on one core of
/// a 2026 Intel Xeon processor, a number of 2,097,151 bits took about 0.1
/// seconds. Throws std::bad_alloc when memory runs out.
PRIME_CAPACITOR_API BigInteger integer_square_root(const BigInteger& a);

/// base raised to exponent, modulo modulus: a value from 0 to modulus - 1.
/// 0 raised to 0 is 1, so an exponent of 0 gives 1 modulo modulus, which is 0
/// when modulus is 1. Odd moduli use Montgomery multiplication, with
/// Karatsuba products from 192 words (12,288 bits) on. An even modulus is
/// split into a power of 2 and an odd part, whose results are joined, so it
/// costs about as much as its odd part. The time grows with the bit length
/// of exponent times the time of one product of numbers the size of
/// modulus. On one core of a 2026 Intel Xeon processor, a 64-bit exponent
/// took about 0.11 seconds for a modulus of 131,072 bits, 3.0 seconds at
/// 1,048,576 bits, and 8.9 seconds at 2,097,151 bits, for odd and even
/// moduli alike. Throws std::domain_error when modulus is zero.
PRIME_CAPACITOR_API BigInteger power_modulo(const BigInteger& base, const BigInteger& exponent,
                                            const BigInteger& modulus);

/// Is prime for a BigInteger. Returns true when n is prime. The answer is
/// exact for every n.
///
/// Inputs below 2^64 are answered exactly as by the 64-bit function, including
/// the choice of test by mode. Inputs of 2^64 and above that have no small
/// factor are checked for two special forms, each with its own exact test, in
/// both modes:
///
/// - Mersenne numbers 2^p - 1 use the Lucas-Lehmer test.
/// - Proth numbers k * 2^m + 1, with k odd and k < 2^m, use Proth's theorem.
///   The Fermat numbers 2^(2^j) + 1 are Proth numbers. The same single power
///   also decides numbers of that shape with k up to 2^(2m), where it leaves
///   one possible factorization and a check on k settles it.
///
/// Each costs about as much as one Miller-Rabin test or less. On one core,
/// 2^9941 - 1 takes about 0.06 seconds, 2^44497 - 1 about 5 seconds, and
/// 2^86243 - 1 about 35 seconds. These tests are the practical way to prove
/// that a number of more than about 4,096 bits is prime.
///
/// Every other input of 2^64 and above first gets the strong test to base 2,
/// which rejects nearly every composite number. Then:
///
/// - In standard mode, a number of 768 to maximum_apr_cl_bits (4,096) bits is
///   proven with APR-CL, which was faster there, and every other size with the
///   bounded-base test, which needs every prime base up to ln(n)^2. On one
///   core of a processor with the AVX-512 IFMA instructions a prime takes
///   about 0.1 seconds at 512 bits, 0.4 seconds at 768 bits and 1.3 seconds at
///   1,024 bits. Without IFMA the bounded-base test takes about 5 times as
///   long, and APR-CL the same. Above 4,096 bits a prime takes from many
///   minutes to many hours.
/// - In strict mode, the number is proven with APR-CL up to 4,096 bits and
///   then with ECPP and a checked certificate up to maximum_certificate_bits
///   (16,384), so the answer does not depend on the generalized Riemann
///   hypothesis. Strict mode never uses the bounded-base test there. When
///   neither proof decides, it throws ProofNotFoundError. Up to 4,096 bits
///   APR-CL decides; above that ECPP usually ends without an answer, after
///   seconds to a few minutes, and above 16,384 bits no proof is tried.
///   usage.md gives the measured times.
///
/// Throws std::length_error when n has more than maximum_big_integer_bits
/// bits, ProofNotFoundError as above in strict mode, and std::bad_alloc when
/// memory runs out. Safe to use from several threads at once. It does not
/// run in constant time.
PRIME_CAPACITOR_API bool is_prime(const BigInteger& n, Mode mode);
PRIME_CAPACITOR_API bool is_prime(const BigInteger& n);

/// Is prime for a BigInteger, with the bounded-base test, APR-CL or ECPP
/// spread over several threads. The answer is exactly the same as from
/// is_prime(n, mode) for every thread count; only the time differs.
///
/// thread_count is the number of threads to use, counting the calling thread.
/// 1 runs everything on the calling thread, as the overload without a count
/// does. all_processors (0) uses one thread for each processor. Inputs below
/// 2^64 always run on the calling thread, because they are fast, and so do
/// the tests for Mersenne and Proth numbers. In the bounded-base test only the
/// prime bases after base 2 and the first group of bases run on the extra
/// threads, so a composite number that fails one of those early bases, which
/// is nearly every composite number, never starts a thread. APR-CL and ECPP
/// share their work among the threads after the strong test to base 2. The
/// extra threads are started for the call and joined before it returns.
///
/// If the system cannot start a thread, the test runs on the threads that did
/// start, so the call still succeeds. A library built without thread support
/// (pc_threads_supported() returns false) runs every count on the calling
/// thread.
///
/// Throws std::invalid_argument when thread_count is above
/// maximum_thread_count, std::length_error when n has more than
/// maximum_big_integer_bits bits, ProofNotFoundError in strict mode as
/// described above, and std::bad_alloc when memory runs out. The thread count
/// is checked for every input, including small ones, and before the size of
/// n.
PRIME_CAPACITOR_API bool is_prime(const BigInteger& n, Mode mode, unsigned thread_count);

/// Next prime for a BigInteger: the smallest prime greater than n. The search
/// is strict, so the next prime after 7 is 11. For n below 2 the result is 2.
///
/// Every number between n and the result is proven composite, by a small
/// factor or by a failed Miller-Rabin test or proof, and the result is proven
/// prime by the test that is_prime uses in the same mode for its size, except
/// that the search in standard mode skips the tests for Mersenne and Proth
/// numbers. In strict mode every candidate that survives the sieve goes
/// through the steps of strict mode, and the search throws
/// ProofNotFoundError when no proof decides a candidate, because skipping it
/// could skip the answer. Throws std::length_error when n or the result would
/// have more than maximum_big_integer_bits bits, and std::bad_alloc when
/// memory runs out.
PRIME_CAPACITOR_API BigInteger next_prime(const BigInteger& n, Mode mode);
PRIME_CAPACITOR_API BigInteger next_prime(const BigInteger& n);

/// Next prime for a BigInteger, with the test of each candidate spread over
/// thread_count threads as described for is_prime. The result is the same
/// for every thread count. Throws std::invalid_argument when
/// thread_count is above maximum_thread_count, and otherwise throws as the
/// overload without a count does.
PRIME_CAPACITOR_API BigInteger next_prime(const BigInteger& n, Mode mode, unsigned thread_count);

/// Previous prime for a BigInteger: the largest prime less than n, or no value
/// when n is 2 or less. The search is strict and proves its answer as
/// next_prime does, and in strict mode it throws ProofNotFoundError as
/// next_prime does. Throws std::length_error when n has more than
/// maximum_big_integer_bits bits, and std::bad_alloc when memory runs out.
PRIME_CAPACITOR_API std::optional<BigInteger> previous_prime(const BigInteger& n, Mode mode);
PRIME_CAPACITOR_API std::optional<BigInteger> previous_prime(const BigInteger& n);

/// Previous prime for a BigInteger, with the test of each candidate spread
/// over thread_count threads as described for is_prime. The result is the
/// same for every thread count. Throws std::invalid_argument
/// when thread_count is above maximum_thread_count, and otherwise throws as
/// the overload without a count does.
PRIME_CAPACITOR_API std::optional<BigInteger> previous_prime(const BigInteger& n, Mode mode, unsigned thread_count);

/// Runs the bounded-base test on n with no prime table, no trial division, and
/// no test for special forms: Miller-Rabin with every prime base up to
/// ln(n)^2, computed from the bit length of n as for 64-bit inputs. Returns
/// true when n is prime. The answer is exact for every n. A prime above about
/// 4,096 bits takes hours. Throws std::length_error when n has more than
/// maximum_big_integer_bits bits, and std::bad_alloc when memory runs out.
PRIME_CAPACITOR_API bool is_prime_bounded_base(const BigInteger& n);

/// The bounded-base test as above, spread over thread_count threads as
/// described for is_prime. Inputs below 2^64 always run on the calling thread.
/// Throws std::invalid_argument when thread_count is above
/// maximum_thread_count, std::length_error when n has more than
/// maximum_big_integer_bits bits, and std::bad_alloc when memory runs out.
PRIME_CAPACITOR_API bool is_prime_bounded_base(const BigInteger& n, unsigned thread_count);

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_BIG_INTEGER_HPP
