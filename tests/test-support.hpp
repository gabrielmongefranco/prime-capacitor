/*
This file is part of Prime Capacitor
test-support.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-02
Summary: Shared helpers for the C++ test programs: check macros that count
         failures, the choice between the quick, the long, and the extended tier
         of checks, a
         pseudo-random number generator that gives the same values on every
         platform, slow reference arithmetic on one or several 64-bit words,
         decimal conversions, and a reader for the CSV datasets.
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

#ifndef PRIME_CAPACITOR_TEST_SUPPORT_HPP
#define PRIME_CAPACITOR_TEST_SUPPORT_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <istream>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace test_support {

// ### Checks ###

/// The number of checks that a test program has run and how many failed.
struct Counters {
    std::uint64_t checks = 0;
    std::uint64_t failures = 0;
};

inline Counters& counters() noexcept {
    static Counters instance;
    return instance;
}

/// A defect in a loop can fail millions of checks. Only the first failures are
/// printed, so that the first message stays easy to find.
inline constexpr std::uint64_t maximum_reported_failures = 25;

/// True for a type with a to_decimal() member that returns text, such as
/// prime_capacitor::BigInteger.
template <typename Value, typename = void>
struct has_to_decimal : std::false_type {};

template <typename Value>
struct has_to_decimal<Value, std::void_t<decltype(std::string(std::declval<const Value&>().to_decimal()))>>
    : std::true_type {};

/// Turns a value into text for a failure message.
template <typename Value>
std::string to_text(const Value& value) {
    if constexpr (std::is_same_v<Value, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_enum_v<Value>) {
        return std::to_string(static_cast<long long>(value));
    } else if constexpr (std::is_arithmetic_v<Value>) {
        return std::to_string(value);
    } else if constexpr (std::is_convertible_v<Value, std::string>) {
        return "\"" + std::string(value) + "\"";
    } else if constexpr (has_to_decimal<Value>::value) {
        return value.to_decimal();
    } else {
        return "a value that cannot be shown as text";
    }
}

template <typename Value>
std::string to_text(const std::optional<Value>& value) {
    return value ? to_text(*value) : std::string("no result");
}

/// Counts one failed check and prints where it happened. The input text names
/// the value being tested and is empty when the check has no single input.
/// A line of 0 means that the failure belongs to a whole file or program.
inline void report_failure(const char* file, int line, const std::string& input, const std::string& message) {
    Counters& totals = counters();
    ++totals.failures;
    if (totals.failures > maximum_reported_failures) {
        return;
    }
    std::cerr << file;
    if (line > 0) {
        std::cerr << ":" << line;
    }
    std::cerr << ": Check failed";
    if (!input.empty()) {
        std::cerr << " for input " << input;
    }
    std::cerr << ": " << message << "\n";
    if (totals.failures == maximum_reported_failures) {
        std::cerr << "More failed checks are counted but not printed.\n";
    }
}

inline void check_true(bool condition, const char* expression, const std::string& input, const char* file, int line) {
    ++counters().checks;
    if (!condition) {
        report_failure(file, line, input, std::string(expression) + " is false, but it must be true.");
    }
}

/// Compares a result with its expected value. The expected value is converted
/// to the type of the result, so a plain number can be compared with an
/// optional result.
template <typename Value>
void check_equal(const Value& actual, const std::common_type_t<Value>& expected, const char* expression,
                 const std::string& input, const char* file, int line) {
    ++counters().checks;
    if (!(actual == expected)) {
        report_failure(file, line, input,
                       std::string(expression) + " gave " + to_text(actual) + ", but the expected value is " +
                           to_text(expected) + ".");
    }
}

/// Prints the totals and returns the exit code for main: 0 when every check
/// passed and 1 otherwise.
inline int finish(const char* test_name) {
    const Counters& totals = counters();
    if (totals.failures != 0) {
        std::cerr << test_name << ": " << totals.failures << " of " << totals.checks
                  << " checks failed. Read the messages above to find the first one.\n";
        return 1;
    }
    if (totals.checks == 0) {
        std::cerr << test_name << ": The test ran no checks, so it proves nothing. Check that the test data is in place.\n";
        return 1;
    }
    std::cout << test_name << ": all " << totals.checks << " checks passed.\n";
    return 0;
}

/// Runs the body of a test program and turns an exception into a failure, so
/// that the program always ends with a message and an exit code.
template <typename Body>
int run(const char* test_name, Body&& body) {
    try {
        body();
    } catch (const std::exception& error) {
        report_failure(test_name, 0, "", std::string("The test stopped because of an exception: ") + error.what());
    } catch (...) {
        report_failure(test_name, 0, "", "The test stopped because of an exception of an unknown type.");
    }
    return finish(test_name);
}

// ### Quick And Long Tiers ###

// Every test program has a quick tier, which runs on every commit and reaches
// every code path with small inputs. Some programs also have a long tier,
// chosen with the command-line argument --long, which adds the large sweeps
// and the slowest inputs. CMake passes --long when PRIME_CAPACITOR_LONG_TESTS
// is ON; see tests/CMakeLists.txt. The argument --extended selects the
// extended tier: every check of the long tier plus the slowest proofs, which
// take too long for continuous integration and are run by hand.

/// The command-line argument that selects the long tier.
inline constexpr const char* long_tier_argument = "--long";

/// The command-line argument that selects the extended tier: the long tier
/// plus the slowest proofs, which take too long for continuous integration
/// and are run by hand. CTest never passes it; docs/verification.md lists
/// the programs that have extended checks and their times.
inline constexpr const char* extended_tier_argument = "--extended";

/// True while the program runs its long tier.
inline bool& long_tier_flag() noexcept {
    static bool flag = false;
    return flag;
}

inline bool long_tier() noexcept {
    return long_tier_flag();
}

/// True while the program runs its extended tier, which includes the long tier.
inline bool& extended_tier_flag() noexcept {
    static bool flag = false;
    return flag;
}

inline bool extended_tier() noexcept {
    return extended_tier_flag();
}

/// A setting with one value for the quick tier and one for the long tier.
template <typename Value>
struct TierValue {
    Value quick;
    Value full;

    Value value() const noexcept {
        return long_tier() ? full : quick;
    }
};

/// Runs the body of a test program that has a long tier. With no argument it
/// runs the quick tier, with --long the long tier, and with --extended the
/// extended tier, which also counts as the long tier. Any other argument
/// stops the program with exit code 2 before a check runs.
template <typename Body>
int run(const char* test_name, int argument_count, char** arguments, Body&& body) {
    for (int index = 1; index < argument_count; ++index) {
        const std::string argument = arguments[index];
        if (argument == extended_tier_argument) {
            extended_tier_flag() = true;
        } else if (argument != long_tier_argument) {
            std::cerr << test_name << ": The argument \"" << argument
                      << "\" is not known. Run the program with no argument for the quick checks, or with "
                      << long_tier_argument << " for the full checks, or with " << extended_tier_argument
                      << " for the full checks and the slowest proofs.\n";
            return 2;
        }
        long_tier_flag() = true;
    }
    std::cout << test_name << ": running the "
              << (extended_tier() ? "extended" : (long_tier() ? "long" : "quick")) << " tier of checks.\n";
    return run(test_name, std::forward<Body>(body));
}

} // namespace test_support

/// Fails when the condition is false.
#define CHECK(condition) ::test_support::check_true(static_cast<bool>(condition), #condition, std::string(), __FILE__, __LINE__)

/// Fails when the condition is false, and names the input being tested.
#define CHECK_AT(input, condition) \
    ::test_support::check_true(static_cast<bool>(condition), #condition, ::test_support::to_text(input), __FILE__, __LINE__)

/// Fails when actual differs from expected, and prints both values.
#define CHECK_EQUAL(actual, expected) \
    ::test_support::check_equal((actual), (expected), #actual, std::string(), __FILE__, __LINE__)

/// Fails when actual differs from expected, and names the input being tested.
#define CHECK_EQUAL_AT(input, actual, expected) \
    ::test_support::check_equal((actual), (expected), #actual, ::test_support::to_text(input), __FILE__, __LINE__)

namespace test_support {

// ### Pseudo-Random Numbers ###

/// The SplitMix64 generator. It uses only 64-bit arithmetic that wraps, so one
/// seed gives the same sequence on every platform and compiler.
class RandomGenerator {
public:
    explicit constexpr RandomGenerator(std::uint64_t seed) noexcept : state_(seed) {}

    constexpr std::uint64_t next() noexcept {
        state_ += 0x9E3779B97F4A7C15u;
        std::uint64_t value = state_;
        value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9u;
        value = (value ^ (value >> 27)) * 0x94D049BB133111EBu;
        return value ^ (value >> 31);
    }

    /// A value with exactly this many bits: its highest set bit is bit
    /// bits - 1. bits must be from 1 through 64.
    constexpr std::uint64_t next_with_bits(unsigned bits) noexcept {
        const std::uint64_t top_bit = std::uint64_t{1} << (bits - 1);
        return top_bit | (next() & (top_bit - 1));
    }

    /// A value below bound, which must not be 0. Small bounds are close to
    /// evenly covered, which is all the tests need.
    constexpr std::uint64_t next_below(std::uint64_t bound) noexcept { return next() % bound; }

private:
    std::uint64_t state_;
};

// ### Slow Reference Arithmetic ###

// The functions below are written for clarity and share no code with the
// library. They use no 128-bit type and no multiplication that can overflow.

/// (a + b) mod modulus, for a and b below modulus.
constexpr std::uint64_t add_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    // a + b can pass 2^64, so compare a with the distance from b to the modulus.
    const std::uint64_t room = modulus - b;
    return a >= room ? a - room : a + b;
}

/// (a * b) mod modulus by shift-and-add, for a and b below modulus.
constexpr std::uint64_t multiply_modulo(std::uint64_t a, std::uint64_t b, std::uint64_t modulus) noexcept {
    std::uint64_t result = 0;
    while (b != 0) {
        if ((b & 1u) != 0) {
            result = add_modulo(result, a, modulus);
        }
        a = add_modulo(a, a, modulus);
        b >>= 1;
    }
    return result;
}

/// (base ^ exponent) mod modulus, for base below modulus and modulus above 1.
constexpr std::uint64_t power_modulo(std::uint64_t base, std::uint64_t exponent, std::uint64_t modulus) noexcept {
    std::uint64_t result = 1;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result = multiply_modulo(result, base, modulus);
        }
        base = multiply_modulo(base, base, modulus);
        exponent >>= 1;
    }
    return result;
}

/// Primality by trial division. The time grows with the square root of n, so
/// use it only for n below about 2^40.
constexpr bool is_prime_by_trial_division(std::uint64_t n) noexcept {
    if (n < 2) {
        return false;
    }
    if (n % 2 == 0) {
        return n == 2;
    }
    for (std::uint64_t divisor = 3; divisor <= n / divisor; divisor += 2) {
        if (n % divisor == 0) {
            return false;
        }
    }
    return true;
}

/// An independent Miller-Rabin test with the first 12 primes as bases, which
/// is exact for every n below 2^64.
inline bool is_prime_by_reference_test(std::uint64_t n) noexcept {
    constexpr std::uint64_t bases[12] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
    if (n < 2) {
        return false;
    }
    for (const std::uint64_t base : bases) {
        if (n == base) {
            return true;
        }
        if (n % base == 0) {
            return false;
        }
    }
    // A composite number below 41 * 41 has a prime factor of at most 37.
    if (n < 41 * 41) {
        return true;
    }

    std::uint64_t odd_part = n - 1;
    unsigned twos = 0;
    while (odd_part % 2 == 0) {
        odd_part /= 2;
        ++twos;
    }
    for (const std::uint64_t base : bases) {
        std::uint64_t value = power_modulo(base, odd_part, n);
        if (value == 1 || value == n - 1) {
            continue;
        }
        bool reached_minus_one = false;
        for (unsigned round = 1; round < twos && !reached_minus_one; ++round) {
            value = multiply_modulo(value, value, n);
            reached_minus_one = value == n - 1;
        }
        if (!reached_minus_one) {
            return false;
        }
    }
    return true;
}

/// A sieve of Eratosthenes with one flag for each integer below limit.
inline std::vector<bool> sieve_below(std::uint64_t limit) {
    std::vector<bool> is_prime(static_cast<std::size_t>(limit), true);
    for (std::size_t n = 0; n < is_prime.size() && n < 2; ++n) {
        is_prime[n] = false;
    }
    for (std::size_t n = 2; n * n < is_prime.size(); ++n) {
        if (!is_prime[n]) {
            continue;
        }
        for (std::size_t multiple = n * n; multiple < is_prime.size(); multiple += n) {
            is_prime[multiple] = false;
        }
    }
    return is_prime;
}

// ### Slow Reference Arithmetic On Several Words ###

// A number of any size is held as 64-bit words, lowest word first, with no
// zero word at the top, so zero has no words. The functions below share no
// code with the library and use no 128-bit type: each product of two words is
// built from four products of 32-bit halves.

using ReferenceWords = std::vector<std::uint64_t>;

/// Removes zero words from the top, so that every value has one form.
inline void remove_top_zero_words(ReferenceWords& words) noexcept {
    while (!words.empty() && words.back() == 0) {
        words.pop_back();
    }
}

/// The number of bits needed to write the value in binary. Zero needs 0 bits.
inline std::size_t bit_length_of_words(const ReferenceWords& words) noexcept {
    for (std::size_t index = words.size(); index-- > 0;) {
        if (words[index] != 0) {
            std::size_t bits = 0;
            for (std::uint64_t word = words[index]; word != 0; word >>= 1) {
                ++bits;
            }
            return index * 64 + bits;
        }
    }
    return 0;
}

/// Adds value to words, starting at the word with this index and carrying
/// upward. words must have room for the carry.
inline void add_at_word(ReferenceWords& words, std::size_t index, std::uint64_t value) noexcept {
    while (value != 0) {
        words[index] += value;
        value = words[index] < value ? 1 : 0;
        ++index;
    }
}

/// a + b.
inline ReferenceWords add_words(const ReferenceWords& a, const ReferenceWords& b) {
    ReferenceWords sum(std::max(a.size(), b.size()) + 1, 0);
    for (std::size_t index = 0; index < a.size(); ++index) {
        add_at_word(sum, index, a[index]);
    }
    for (std::size_t index = 0; index < b.size(); ++index) {
        add_at_word(sum, index, b[index]);
    }
    remove_top_zero_words(sum);
    return sum;
}

/// The full 128-bit product of two words, as a low and a high word.
inline void multiply_two_words(std::uint64_t a, std::uint64_t b, std::uint64_t& low, std::uint64_t& high) noexcept {
    const std::uint64_t mask = 0xFFFFFFFFu;
    const std::uint64_t a_low = a & mask;
    const std::uint64_t a_high = a >> 32;
    const std::uint64_t b_low = b & mask;
    const std::uint64_t b_high = b >> 32;
    // Each partial product is below 2^64, and so is each sum below.
    const std::uint64_t low_low = a_low * b_low;
    const std::uint64_t low_high = a_low * b_high;
    const std::uint64_t high_low = a_high * b_low;
    const std::uint64_t high_high = a_high * b_high;
    const std::uint64_t middle = (low_low >> 32) + (low_high & mask) + (high_low & mask);
    low = (middle << 32) | (low_low & mask);
    high = high_high + (low_high >> 32) + (high_low >> 32) + (middle >> 32);
}

/// a * b, by the method taught in school.
inline ReferenceWords multiply_words(const ReferenceWords& a, const ReferenceWords& b) {
    ReferenceWords product(a.size() + b.size() + 1, 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        for (std::size_t j = 0; j < b.size(); ++j) {
            std::uint64_t low = 0;
            std::uint64_t high = 0;
            multiply_two_words(a[i], b[j], low, high);
            add_at_word(product, i + j, low);
            add_at_word(product, i + j + 1, high);
        }
    }
    remove_top_zero_words(product);
    return product;
}

// ### Reference Decimal Conversions ###

// These work on 32-bit pieces and pieces of nine decimal digits, so every
// intermediate value fits in 64 bits.

/// Writes the value of words in decimal, with no leading zeros. The decimal
/// number is held in pieces of nine digits; for each 32 bits of the value,
/// from the top, it is multiplied by 2^32 and the 32 bits are added.
inline std::string reference_decimal_from_words(const ReferenceWords& words) {
    constexpr std::uint64_t piece_base = 1000000000u;
    std::vector<std::uint64_t> pieces; // Lowest piece first.
    for (std::size_t index = words.size(); index-- > 0;) {
        for (const unsigned shift : {32u, 0u}) {
            std::uint64_t carry = (words[index] >> shift) & 0xFFFFFFFFu;
            for (std::uint64_t& piece : pieces) {
                // piece is below 10^9 and carry below 2^33, so this stays below 2^63.
                const std::uint64_t value = (piece << 32) + carry;
                piece = value % piece_base;
                carry = value / piece_base;
            }
            while (carry != 0) {
                pieces.push_back(carry % piece_base);
                carry /= piece_base;
            }
        }
    }
    if (pieces.empty()) {
        return "0";
    }
    std::string text = std::to_string(pieces.back());
    for (std::size_t index = pieces.size() - 1; index-- > 0;) {
        const std::string digits = std::to_string(pieces[index]);
        text += std::string(9 - digits.size(), '0') + digits;
    }
    return text;
}

/// Reads text of the digits 0 through 9 into words, by multiplying by 10 and
/// adding each digit. The text must hold digits only.
inline ReferenceWords reference_words_from_decimal(const std::string& digits) {
    std::vector<std::uint32_t> pieces; // Lowest 32 bits first.
    for (const char character : digits) {
        std::uint64_t carry = static_cast<std::uint64_t>(character - '0');
        for (std::uint32_t& piece : pieces) {
            const std::uint64_t value = std::uint64_t{piece} * 10 + carry;
            piece = static_cast<std::uint32_t>(value & 0xFFFFFFFFu);
            carry = value >> 32;
        }
        if (carry != 0) {
            pieces.push_back(static_cast<std::uint32_t>(carry));
        }
    }
    ReferenceWords words((pieces.size() + 1) / 2, 0);
    for (std::size_t index = 0; index < pieces.size(); ++index) {
        words[index / 2] |= std::uint64_t{pieces[index]} << (32 * (index % 2));
    }
    remove_top_zero_words(words);
    return words;
}

// ### Dataset Files ###

enum class ParseOutcome {
    ok,        // The text is a whole number that fits in 64 bits.
    empty,     // The text has no characters.
    malformed, // The text holds a character that is not a digit.
    too_large  // The text is a whole number of 2^64 or more.
};

/// Reads a whole number written with the digits 0 through 9 only. No sign, no
/// spaces, and no separators are accepted. value is set only for ok.
inline ParseOutcome parse_unsigned_64(const std::string& text, std::uint64_t& value) noexcept {
    if (text.empty()) {
        return ParseOutcome::empty;
    }
    for (const char character : text) {
        if (character < '0' || character > '9') {
            return ParseOutcome::malformed;
        }
    }
    std::uint64_t result = 0;
    for (const char character : text) {
        const std::uint64_t digit = static_cast<std::uint64_t>(character - '0');
        if (result > (UINT64_MAX - digit) / 10) {
            return ParseOutcome::too_large;
        }
        result = result * 10 + digit;
    }
    value = result;
    return ParseOutcome::ok;
}

/// Splits one line at every comma. The datasets use no quoting.
inline std::vector<std::string> split_at_commas(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (;;) {
        const std::size_t comma = line.find(',', start);
        if (comma == std::string::npos) {
            fields.push_back(line.substr(start));
            return fields;
        }
        fields.push_back(line.substr(start, comma - start));
        start = comma + 1;
    }
}

using CsvRows = std::vector<std::vector<std::string>>;

/// Reads a CSV dataset. The first line must equal expected_header, and every
/// other line must have as many fields as the header. Returns an empty text on
/// success and a sentence that describes the problem otherwise.
inline std::string read_csv(std::istream& input, const std::string& expected_header, CsvRows& rows) {
    const auto strip_carriage_return = [](std::string& line) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
    };

    std::string line;
    if (!std::getline(input, line)) {
        return "The file is empty or cannot be read.";
    }
    strip_carriage_return(line);
    if (line != expected_header) {
        return "The first line is \"" + line + "\", but it must be \"" + expected_header + "\".";
    }
    const std::size_t column_count = split_at_commas(expected_header).size();

    std::size_t line_number = 1;
    while (std::getline(input, line)) {
        ++line_number;
        strip_carriage_return(line);
        std::vector<std::string> fields = split_at_commas(line);
        if (fields.size() != column_count) {
            return "Line " + std::to_string(line_number) + " has " + std::to_string(fields.size()) +
                   (fields.size() == 1 ? " field" : " fields") + ", but it must have " + std::to_string(column_count) + ".";
        }
        rows.push_back(std::move(fields));
    }
    if (input.bad()) {
        return "Reading stopped with an error after line " + std::to_string(line_number) + ".";
    }
    return std::string();
}

/// Reads one dataset from the data directory of the repository. On failure it
/// records a failed check that names the file, and returns false.
inline bool load_dataset(const std::string& file_name, const std::string& expected_header, CsvRows& rows) {
    const std::string path = std::string(PRIME_CAPACITOR_TEST_DATA_DIRECTORY) + "/" + file_name;
    std::ifstream input(path);
    std::string problem;
    if (!input) {
        problem = "The file cannot be opened.";
    } else {
        problem = read_csv(input, expected_header, rows);
    }
    if (!problem.empty()) {
        report_failure(path.c_str(), 0, "",
                       problem + " Restore the file from the repository and run the test again.");
        return false;
    }
    return true;
}

/// Reads one number field of a dataset row into value. A blank field gives no
/// value and is accepted only when blanks are allowed. Returns false when the
/// field is not usable: blank where a number is required, not a whole number,
/// or 2^64 or more.
inline bool parse_number_field(const std::string& text, bool blank_allowed, std::optional<std::uint64_t>& value) noexcept {
    value.reset();
    std::uint64_t number = 0;
    const ParseOutcome outcome = parse_unsigned_64(text, number);
    if (outcome == ParseOutcome::ok) {
        value = number;
        return true;
    }
    return outcome == ParseOutcome::empty && blank_allowed;
}

/// Reads one number field as parse_number_field does. A field that is not
/// usable records a failed check that names the row, and sets row_is_valid to
/// false.
inline std::optional<std::uint64_t> read_number_field(const std::string& text, bool blank_allowed,
                                                      const std::string& file_name, std::size_t row_number,
                                                      bool& row_is_valid) {
    std::optional<std::uint64_t> value;
    if (!parse_number_field(text, blank_allowed, value)) {
        row_is_valid = false;
        report_failure(file_name.c_str(), 0, "",
                       "Data row " + std::to_string(row_number) + " holds \"" + text +
                           "\" where a whole number below 2^64 is needed. Restore the file from the repository.");
    }
    return value;
}

} // namespace test_support

#endif // PRIME_CAPACITOR_TEST_SUPPORT_HPP
