/*
This file is part of Prime Capacitor
test-key-audit.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-06
Summary: Tests of the public key audit: the reader for moduli in text, the
         reciprocal and Barrett remainder of the batch greatest common
         divisor, batch_gcd against direct products, the ROCA fingerprint
         against the published masks and a separate implementation of the
         detection tool, the search for close primes, and the whole audit on
         a set of keys built with one example of each weakness.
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

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/key-audit.hpp"

#include "batch-gcd.hpp"
#include "big-number-arithmetic.hpp"
#include "test-support.hpp"

namespace prime_capacitor::detail {

/// The exponent window of find_close_prime_factor alone, defined in
/// src/key-audit.cpp. candidate_checks receives the number of candidate sums
/// it checked.
std::optional<BigInteger> exponent_window_search_counted(const BigInteger& n, unsigned window_bits,
                                                         std::uint64_t& candidate_checks);

} // namespace prime_capacitor::detail

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::KeyAuditOptions;
using prime_capacitor::KeyCheck;
using prime_capacitor::KeyFinding;
using prime_capacitor::ModulusAudit;
using prime_capacitor::ModulusList;
using prime_capacitor::detail::Words;
using test_support::RandomGenerator;
using test_support::TierValue;

// ### Helpers ###

/// Runs body and reports whether it threw an exception of type Error.
template <typename Error, typename Body>
bool throws(Body&& body) {
    try {
        body();
    } catch (const Error&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

/// Runs body, which must throw Error, and returns the message, or an empty
/// text when it did not throw.
template <typename Error, typename Body>
std::string message_of(Body&& body) {
    try {
        body();
    } catch (const Error& error) {
        return error.what();
    } catch (...) {
        return std::string();
    }
    return std::string();
}

double seconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

std::vector<std::uint64_t> random_words(RandomGenerator& random, std::size_t count) {
    std::vector<std::uint64_t> words(count);
    for (std::uint64_t& word : words) {
        word = random.next();
    }
    if (!words.empty() && words.back() == 0) {
        words.back() = 1;
    }
    return words;
}

/// A random odd number of 64 * word_count bits with its top two bits set.
BigInteger random_odd_top_two(RandomGenerator& random, std::size_t word_count) {
    std::vector<std::uint64_t> words = random_words(random, word_count);
    words.back() |= std::uint64_t{3} << 62;
    words.front() |= 1u;
    return BigInteger::from_words(std::move(words));
}

/// A prime of 256 bits at least 1.5 * 2^255, so that the product of two of
/// them has exactly 512 bits.
BigInteger random_prime_256(RandomGenerator& random) {
    for (;;) {
        BigInteger prime = prime_capacitor::next_prime(random_odd_top_two(random, 4));
        if (prime.bit_length() == 256) {
            return prime;
        }
    }
}

/// The product of the primes from 2 to 167.
BigInteger roca_primorial() {
    BigInteger product{1};
    for (std::uint64_t p = 2; p <= 167; ++p) {
        if (test_support::is_prime_by_trial_division(p)) {
            product = product * p;
        }
    }
    return product;
}

/// A value from hexadecimal or decimal text, built digit by digit with
/// BigInteger arithmetic, so that it shares no code with the parser.
std::optional<BigInteger> reference_value(const std::string& body) {
    std::uint64_t base = 10;
    std::size_t position = 0;
    if (body.size() >= 2 && body[0] == '0' && (body[1] == 'x' || body[1] == 'X')) {
        base = 16;
        position = 2;
    }
    if (position == body.size()) {
        return std::nullopt;
    }
    BigInteger value;
    for (; position < body.size(); ++position) {
        const char character = body[position];
        std::uint64_t digit = 0;
        if (character >= '0' && character <= '9') {
            digit = static_cast<std::uint64_t>(character - '0');
        } else if (base == 16 && character >= 'a' && character <= 'f') {
            digit = static_cast<std::uint64_t>(character - 'a') + 10;
        } else if (base == 16 && character >= 'A' && character <= 'F') {
            digit = static_cast<std::uint64_t>(character - 'A') + 10;
        } else {
            return std::nullopt;
        }
        value = value * base + digit;
    }
    return value;
}

/// The value of hexadecimal text such as "0x1f", for constants in this file.
BigInteger from_hex(const std::string& text) {
    const std::optional<BigInteger> value = reference_value(text);
    CHECK_AT(text, value.has_value());
    return value.value_or(BigInteger());
}

std::string to_hex(const BigInteger& value) {
    constexpr char digits[] = "0123456789abcdef";
    if (value.is_zero()) {
        return "0x0";
    }
    std::string text;
    const std::vector<std::uint64_t>& words = value.words();
    for (std::size_t i = words.size(); i-- > 0;) {
        for (int shift = 60; shift >= 0; shift -= 4) {
            text += digits[(words[i] >> shift) & 0xFu];
        }
    }
    text.erase(0, std::min(text.find_first_not_of('0'), text.size() - 1));
    return "0x" + text;
}

/// What read_moduli must do with one line, worked out independently.
struct ReferenceLine {
    enum class Kind { skipped, parsed, failed } kind = Kind::skipped;
    BigInteger value;
};

ReferenceLine reference_parse(std::string line) {
    ReferenceLine result;
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    if (line.size() > prime_capacitor::maximum_audit_line_length) {
        result.kind = ReferenceLine::Kind::failed;
        return result;
    }
    const std::size_t first = line.find_first_not_of(" \t");
    if (first == std::string::npos || line[first] == '#') {
        return result;
    }
    const std::size_t last = line.find_last_not_of(" \t");
    const std::optional<BigInteger> value = reference_value(line.substr(first, last - first + 1));
    if (!value || *value < BigInteger(3) || value->bit_length() > prime_capacitor::maximum_audit_modulus_bits) {
        result.kind = ReferenceLine::Kind::failed;
        return result;
    }
    result.kind = ReferenceLine::Kind::parsed;
    result.value = *value;
    return result;
}

/// True when every byte of text is printable ASCII.
bool is_printable_ascii(const std::string& text) {
    return std::all_of(text.begin(), text.end(), [](char c) { return c >= 0x20 && c <= 0x7E; });
}

// ### Parser ###

void test_parse_modulus() {
    using prime_capacitor::parse_modulus;
    CHECK_EQUAL(parse_modulus("12345"), BigInteger(12345));
    CHECK_EQUAL(parse_modulus("0x3039"), BigInteger(12345));
    CHECK_EQUAL(parse_modulus("0X3039"), BigInteger(12345));
    CHECK_EQUAL(parse_modulus("0xAbCdEf"), BigInteger(0xABCDEF));
    CHECK_EQUAL(parse_modulus("0xabcdef"), parse_modulus("11259375"));
    CHECK_EQUAL(parse_modulus("000123"), BigInteger(123));
    CHECK_EQUAL(parse_modulus("0x0000ff"), BigInteger(255));
    CHECK_EQUAL(parse_modulus(" \t 123 \t "), BigInteger(123));
    CHECK_EQUAL(parse_modulus("3"), BigInteger(3));
    CHECK_EQUAL(parse_modulus("0x3"), BigInteger(3));
    // A value that fills a 64-bit word exactly, and one just above it.
    CHECK_EQUAL(parse_modulus("0xffffffffffffffff"), BigInteger(~std::uint64_t{0}));
    CHECK_EQUAL(parse_modulus("0x10000000000000000"), BigInteger::power_of_two(64));
    CHECK_EQUAL(parse_modulus("18446744073709551616"), BigInteger::power_of_two(64));

    // ### The Largest Modulus, With And Without Leading Zeros ###
    const BigInteger largest = BigInteger::power_of_two(16384) - 1;
    const std::string largest_hex = to_hex(largest);
    const std::string largest_decimal = largest.to_decimal();
    CHECK_EQUAL(parse_modulus(largest_hex), largest);
    CHECK_EQUAL(parse_modulus(largest_decimal), largest);
    const std::size_t limit = prime_capacitor::maximum_audit_line_length;
    const std::string padded_hex = "0x" + std::string(limit - largest_hex.size(), '0') + largest_hex.substr(2);
    CHECK_EQUAL(padded_hex.size(), limit);
    CHECK_EQUAL(parse_modulus(padded_hex), largest);
    const std::string padded_decimal = std::string(limit - largest_decimal.size(), '0') + largest_decimal;
    CHECK_EQUAL(parse_modulus(padded_decimal), largest);
    CHECK(throws<std::length_error>([&] { parse_modulus(padded_decimal + "0"); }));
    CHECK(throws<std::length_error>([&] { parse_modulus(" " + padded_decimal); }));

    // ### Rejected Values ###
    using prime_capacitor::InvalidNumberError;
    CHECK(throws<InvalidNumberError>([] { parse_modulus(""); }));
    CHECK(throws<InvalidNumberError>([] { parse_modulus(" \t "); }));
    CHECK(throws<InvalidNumberError>([] { parse_modulus("0"); }));
    CHECK(throws<InvalidNumberError>([] { parse_modulus("1"); }));
    CHECK(throws<InvalidNumberError>([] { parse_modulus("2"); }));
    CHECK(throws<InvalidNumberError>([] { parse_modulus("0x2"); }));
    CHECK(throws<InvalidNumberError>([] { parse_modulus("0x"); }));
    CHECK(throws<std::length_error>([] { parse_modulus(to_hex(BigInteger::power_of_two(16384))); }));
    CHECK(throws<std::length_error>([] { parse_modulus(BigInteger::power_of_two(16384).to_decimal()); }));
    // Both length errors happen before the value is built, and a rejected
    // byte names its position and value.
    const std::string message = message_of<InvalidNumberError>([] { parse_modulus("  12-5"); });
    CHECK_AT(message, message.find("Byte 5 ") != std::string::npos);
    CHECK_AT(message, message.find("0x2D") != std::string::npos);
}

void test_read_moduli() {
    using prime_capacitor::read_moduli;

    // ### Line Endings, Blank Lines, And Comments ###
    const std::string text = "# comment with bytes \xC3\xA9 \x01 \xFF\r\n"
                             "\r\n"
                             "  \t \n"
                             "123\r\n"
                             "0x7B\n"
                             "  # an indented comment\n"
                             "\t0X7b \r\n"
                             "125";
    const ModulusList list = read_moduli(text);
    CHECK_EQUAL(list.error_count, std::size_t{0});
    CHECK_EQUAL(list.moduli.size(), std::size_t{4});
    if (list.moduli.size() == 4) {
        CHECK_EQUAL(list.moduli[0].line_number, std::size_t{4});
        CHECK_EQUAL(list.moduli[1].line_number, std::size_t{5});
        CHECK_EQUAL(list.moduli[2].line_number, std::size_t{7});
        CHECK_EQUAL(list.moduli[3].line_number, std::size_t{8});
        CHECK_EQUAL(list.moduli[0].modulus, BigInteger(123));
        CHECK_EQUAL(list.moduli[1].modulus, list.moduli[0].modulus);
        CHECK_EQUAL(list.moduli[2].modulus, list.moduli[0].modulus);
        CHECK_EQUAL(list.moduli[3].modulus, BigInteger(125));
    }
    CHECK_EQUAL(read_moduli("").moduli.size(), std::size_t{0});
    CHECK_EQUAL(read_moduli("\n\n").error_count, std::size_t{0});

    // ### Rejected Lines ###
    // Each line holds the marker where it can, so the test can check that
    // no message repeats any part of a line.
    const std::string marker = "MARKER";
    const std::vector<std::string> bad_lines = {
        "-5" + marker,
        "+5" + marker,
        "1 2" + marker,
        "0x",
        "0xG1" + marker,
        "0b101" + marker,
        "1e5" + marker,
        "1_000" + marker,
        "Modulus=ABCD" + marker,
        std::string("12\0", 3) + marker,
        "12\x1B" + marker,
        "12\r34" + marker,
        "\xC3\xA9" + marker,
        "0",
        "1",
        "2",
        to_hex(BigInteger::power_of_two(16384)),
        marker + std::string(prime_capacitor::maximum_audit_line_length + 1 - marker.size(), '7'),
        "# " + marker + std::string(prime_capacitor::maximum_audit_line_length, 'x'),
    };
    std::string bad_text = "11\n";
    for (const std::string& line : bad_lines) {
        bad_text += line + "\n";
    }
    bad_text += "13";
    const ModulusList bad = read_moduli(bad_text);
    CHECK_EQUAL(bad.error_count, bad_lines.size());
    CHECK_EQUAL(bad.errors.size(), bad_lines.size());
    for (std::size_t i = 0; i < bad.errors.size(); ++i) {
        const std::string& error = bad.errors[i].message;
        CHECK_EQUAL_AT(error, bad.errors[i].line_number, i + 2);
        CHECK_AT(error, error.rfind("line " + std::to_string(i + 2) + ": ", 0) == 0);
        CHECK_AT(error, error.find(marker) == std::string::npos);
        CHECK_AT(error, is_printable_ascii(error));
    }
    CHECK_EQUAL(bad.moduli.size(), std::size_t{2});
    if (bad.moduli.size() == 2) {
        CHECK_EQUAL(bad.moduli[1].line_number, bad_lines.size() + 2);
    }

    // ### Error Storage Stops At 100 Messages ###
    std::string many_errors;
    for (int i = 0; i < 150; ++i) {
        many_errors += "x\n";
    }
    const ModulusList many = read_moduli(many_errors);
    CHECK_EQUAL(many.error_count, std::size_t{150});
    CHECK_EQUAL(many.errors.size(), prime_capacitor::maximum_audit_stored_errors);

    // ### Too Many Moduli ###
    std::string too_many;
    too_many.reserve(2 * (prime_capacitor::maximum_audit_modulus_count + 2));
    for (std::size_t i = 0; i < prime_capacitor::maximum_audit_modulus_count + 2; ++i) {
        too_many += "3\n";
    }
    const ModulusList over = read_moduli(too_many);
    CHECK_EQUAL(over.moduli.size(), prime_capacitor::maximum_audit_modulus_count);
    CHECK_EQUAL(over.error_count, std::size_t{1});
    if (!over.errors.empty()) {
        CHECK_EQUAL(over.errors[0].line_number, prime_capacitor::maximum_audit_modulus_count + 1);
        CHECK_EQUAL(over.errors[0].message,
                    "line 1048577: the input has more than 1,048,576 moduli; split it into smaller files");
    }
}

/// Random lines through read_moduli, compared line by line with the
/// reference parser of this file.
void test_random_lines(std::uint64_t seed, std::size_t line_count) {
    RandomGenerator random(seed);
    const std::string hex_letters = "abcdefABCDEF";
    std::vector<std::string> lines;
    for (std::size_t i = 0; i < line_count; ++i) {
        std::string line;
        const std::uint64_t shape = random.next_below(10);
        if (shape < 3) {
            // A clean number, sometimes with blanks around it.
            if (random.next_below(2) == 0) {
                line = random.next_below(2) == 0 ? "0x" : "0X";
                for (std::uint64_t d = 0, count = 1 + random.next_below(30); d < count; ++d) {
                    line += "0123456789abcdefABCDEF"[random.next_below(22)];
                }
            } else {
                for (std::uint64_t d = 0, count = 1 + random.next_below(40); d < count; ++d) {
                    line += static_cast<char>('0' + random.next_below(10));
                }
            }
            if (random.next_below(3) == 0) {
                line = " \t"[random.next_below(2)] + line + " \t"[random.next_below(2)];
            }
        } else {
            const std::uint64_t length = random.next_below(101);
            for (std::uint64_t b = 0; b < length; ++b) {
                const std::uint64_t kind = random.next_below(100);
                char byte = 0;
                if (kind < 40) {
                    byte = static_cast<char>('0' + random.next_below(10));
                } else if (kind < 55) {
                    byte = hex_letters[static_cast<std::size_t>(random.next_below(hex_letters.size()))];
                } else if (kind < 60) {
                    byte = random.next_below(2) == 0 ? 'x' : 'X';
                } else if (kind < 70) {
                    byte = random.next_below(2) == 0 ? ' ' : '\t';
                } else if (kind < 73) {
                    byte = '#';
                } else if (kind < 75) {
                    byte = '\r';
                } else {
                    do {
                        byte = static_cast<char>(static_cast<unsigned char>(random.next_below(256)));
                    } while (byte == '\n');
                }
                line += byte;
            }
        }
        lines.push_back(std::move(line));
    }
    std::string text;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        text += lines[i];
        if (i + 1 < lines.size() || random.next_below(2) == 0) {
            text += '\n';
        }
    }

    // ### Compare With The Reference ###
    std::vector<std::size_t> expected_parsed;
    std::vector<BigInteger> expected_values;
    std::set<std::size_t> expected_failed;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const ReferenceLine reference = reference_parse(lines[i]);
        if (reference.kind == ReferenceLine::Kind::parsed) {
            expected_parsed.push_back(i + 1);
            expected_values.push_back(reference.value);
        } else if (reference.kind == ReferenceLine::Kind::failed) {
            expected_failed.insert(i + 1);
        }
    }
    ModulusList list;
    const bool threw = throws<std::exception>([&] { list = prime_capacitor::read_moduli(text); });
    CHECK(!threw);
    CHECK_EQUAL(list.moduli.size(), expected_parsed.size());
    CHECK_EQUAL(list.error_count, expected_failed.size());
    // Every line is parsed, skipped, or reported once, never two of these.
    CHECK(expected_parsed.size() + expected_failed.size() <= lines.size());
    for (std::size_t i = 0; i < std::min(list.moduli.size(), expected_parsed.size()); ++i) {
        CHECK_EQUAL_AT(i, list.moduli[i].line_number, expected_parsed[i]);
        CHECK_EQUAL_AT(i, list.moduli[i].modulus, expected_values[i]);
    }
    for (const prime_capacitor::ModulusInputError& error : list.errors) {
        CHECK_AT(error.line_number, expected_failed.count(error.line_number) == 1);
        CHECK_AT(error.line_number, is_printable_ascii(error.message));
    }
    std::cout << "  " << line_count << " random lines: " << expected_parsed.size() << " parsed, "
              << expected_failed.size() << " rejected.\n";
}

// ### Reciprocal And Barrett Remainder ###

/// Checks reciprocal_of(d) by d * R <= 2^(2k) < d * (R + 1), and the
/// remainder of x = q * d + r for an r below d, built so that the expected
/// answer needs no division.
void check_reciprocal_and_remainder(RandomGenerator& random, const Words& d, std::size_t threshold,
                                    bool compare_with_divide) {
    namespace detail = prime_capacitor::detail;
    // Words have no capacity limit, so the bit length is found from the top word.
    const std::size_t k = 64 * (d.size() - 1) + static_cast<std::size_t>(BigInteger(d.back()).bit_length());
    const Words reciprocal = detail::reciprocal_of(d, threshold);
    const Words limit = detail::shift_left(Words{1}, 2 * k);
    const Words low = detail::multiply(d, reciprocal);
    CHECK_AT(k, detail::compare(low, limit) <= 0);
    CHECK_AT(k, detail::compare(detail::add(low, d), limit) > 0);

    // x below 2^(2k), then x of up to 5k bits, which is reduced from the top.
    for (const std::size_t quotient_bits : {k - std::min<std::size_t>(k, 1), k / 2 + 1, 4 * k}) {
        const std::size_t quotient_words = std::max<std::size_t>(1, (quotient_bits + 63) / 64);
        Words quotient = random_words(random, quotient_words);
        quotient = detail::shift_right(quotient, 64 * quotient_words - std::max<std::size_t>(quotient_bits, 1));
        // A remainder of at most k - 1 bits, so below d.
        const Words remainder = detail::shift_right(random_words(random, d.size()), 64 * d.size() - k + 1);
        const Words x = detail::add(detail::multiply(quotient, d), remainder);
        const Words found = detail::remainder_by_reciprocal(x, d, reciprocal, threshold);
        CHECK_AT(k, detail::compare(found, remainder) == 0);
        if (compare_with_divide) {
            CHECK_AT(k, detail::compare(found, detail::divide(x, d).remainder) == 0);
        }
    }
}

void test_reciprocal(const std::vector<std::size_t>& sizes, bool compare_with_divide) {
    namespace detail = prime_capacitor::detail;
    RandomGenerator random(0x7265636970726F63u);
    for (const std::size_t size : sizes) {
        std::vector<Words> divisors;
        divisors.push_back(random_words(random, size));
        // A power of two, whose reciprocal has k + 1 bits, and 2^k - 1.
        divisors.push_back(detail::shift_left(Words{1}, 64 * size - 1));
        divisors.push_back(Words(size, ~std::uint64_t{0}));
        divisors.push_back(detail::shift_right(Words(size, ~std::uint64_t{0}), 37));
        for (const Words& d : divisors) {
            if (d.empty()) {
                continue;
            }
            // The library threshold, and a threshold of 2, which takes
            // Newton's and Barrett's methods down to two-word numbers.
            check_reciprocal_and_remainder(random, d, prime_capacitor::detail::reciprocal_threshold_words,
                                           compare_with_divide);
            if (size <= 300) {
                check_reciprocal_and_remainder(random, d, 2, compare_with_divide);
            }
        }
    }
    CHECK(throws<std::domain_error>([] { prime_capacitor::detail::reciprocal_of(Words()); }));
    CHECK(throws<std::domain_error>(
        [] { prime_capacitor::detail::remainder_by_reciprocal(Words{5}, Words(), Words()); }));
}

// ### Batch Greatest Common Divisors ###

/// gcd(numbers[i], product of the others) by direct products.
std::vector<BigInteger> direct_batch_gcd(const std::vector<BigInteger>& numbers) {
    std::vector<BigInteger> answers;
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        BigInteger product{1};
        for (std::size_t j = 0; j < numbers.size(); ++j) {
            if (j != i) {
                product = product * numbers[j];
            }
        }
        answers.push_back(prime_capacitor::gcd(numbers[i], product));
    }
    return answers;
}

void test_batch_gcd(std::vector<BigInteger>& prime_pool, RandomGenerator& random) {
    using prime_capacitor::batch_gcd;
    // ### A List Of 60 Moduli Of 512 Bits ###
    // 4 pairs share a prime, one modulus shares each of its primes with a
    // different modulus, one modulus appears twice, and one is even.
    std::vector<BigInteger> moduli;
    std::size_t next_prime_index = 0;
    const auto take = [&]() -> BigInteger {
        while (next_prime_index >= prime_pool.size()) {
            prime_pool.push_back(random_prime_256(random));
        }
        return prime_pool[next_prime_index++];
    };
    for (int pair = 0; pair < 4; ++pair) {
        const BigInteger shared = take();
        moduli.push_back(shared * take());
        moduli.push_back(shared * take());
    }
    const BigInteger a = take();
    const BigInteger b = take();
    moduli.push_back(a * b);
    moduli.push_back(a * take());
    moduli.push_back(b * take());
    moduli.push_back(take() * take());
    moduli.push_back(moduli.back());
    moduli.push_back(take() * 2u);
    while (moduli.size() < 60) {
        moduli.push_back(take() * take());
    }
    for (const BigInteger& modulus : moduli) {
        CHECK_AT(modulus.bit_length(), modulus.bit_length() == 512 || modulus.bit_length() == 257);
    }
    const auto start = std::chrono::steady_clock::now();
    const std::vector<BigInteger> answers = batch_gcd(moduli);
    const double elapsed = seconds_since(start);
    const std::vector<BigInteger> expected = direct_batch_gcd(moduli);
    CHECK_EQUAL(answers.size(), expected.size());
    for (std::size_t i = 0; i < std::min(answers.size(), expected.size()); ++i) {
        CHECK_EQUAL_AT(i, answers[i], expected[i]);
    }
    // The modulus whose two primes are both shared gives itself.
    CHECK_EQUAL(answers[8], moduli[8]);
    // The two copies give each other.
    CHECK_EQUAL(answers[11], moduli[11]);
    CHECK_EQUAL(answers[13], BigInteger(1));
    std::cout << "  batch_gcd of 60 moduli of 512 bits: " << elapsed << " seconds.\n";

    // ### Edge Cases ###
    CHECK(batch_gcd({}).empty());
    const std::vector<BigInteger> single = batch_gcd({moduli[0]});
    CHECK_EQUAL(single.size(), std::size_t{1});
    CHECK_EQUAL(single.front(), BigInteger(1));
    CHECK_EQUAL(batch_gcd({BigInteger(1), BigInteger(1)}).front(), BigInteger(1));
    CHECK_EQUAL(batch_gcd({BigInteger(6), BigInteger(10), BigInteger(15)}).back(), BigInteger(15));

    // Numbers of very different sizes: a 64-bit prime next to numbers of
    // 16,384 bits, one of which it divides. The small node's remainder is
    // far above the square of the node, so it takes the reduction from the
    // top.
    const BigInteger small_prime{18446744073709551557u};
    const BigInteger huge = BigInteger::from_words(random_words(random, 255)) * small_prime;
    std::vector<BigInteger> mixed = {small_prime, BigInteger::from_words(random_words(random, 256)), huge,
                                     BigInteger::from_words(random_words(random, 5)), BigInteger(3),
                                     BigInteger::from_words(random_words(random, 256))};
    const std::vector<BigInteger> mixed_answers = batch_gcd(mixed);
    const std::vector<BigInteger> mixed_expected = direct_batch_gcd(mixed);
    for (std::size_t i = 0; i < mixed.size(); ++i) {
        CHECK_EQUAL_AT(i, mixed_answers[i], mixed_expected[i]);
    }

    // ### Rejected Lists ###
    CHECK(throws<std::invalid_argument>([] { batch_gcd({BigInteger(5), BigInteger()}); }));
    CHECK(throws<std::invalid_argument>([] { prime_capacitor::detail::batch_gcd_words({Words{5}, Words()}); }));
    CHECK(throws<std::length_error>([] { batch_gcd({BigInteger::power_of_two(16384)}); }));
    CHECK(throws<std::length_error>([] {
        batch_gcd(std::vector<BigInteger>(prime_capacitor::maximum_audit_modulus_count + 1, BigInteger(3)));
    }));
    // 16,385 numbers of 16,384 bits pass 2^28 bits by one number.
    CHECK(throws<std::length_error>([] {
        batch_gcd(std::vector<BigInteger>(16385, BigInteger::power_of_two(16383)));
    }));
}

/// The long-tier list of 4,096 moduli of 1,024 bits with 40 shared pairs.
/// Each half of a modulus is a product of eight distinct 64-bit primes, so
/// the expected answers are known exactly from the construction.
void test_batch_gcd_large() {
    RandomGenerator random(4096);
    std::set<std::uint64_t> used;
    const auto half = [&]() {
        BigInteger product{1};
        for (int i = 0; i < 8; ++i) {
            for (;;) {
                const std::uint64_t prime =
                    prime_capacitor::next_prime(random.next() | (std::uint64_t{1} << 63)).value_or(0);
                if (prime != 0 && used.insert(prime).second) {
                    product = product * prime;
                    break;
                }
            }
        }
        return product;
    };
    const std::size_t count = 4096;
    std::vector<BigInteger> moduli(count);
    std::vector<BigInteger> expected(count, BigInteger(1));
    for (std::size_t i = 0; i < count; ++i) {
        moduli[i] = half() * half();
    }
    for (std::size_t pair = 0; pair < 40; ++pair) {
        const std::size_t first = pair * 50 + 1;
        const std::size_t second = count / 2 + pair * 50 + 7;
        const BigInteger shared = half();
        moduli[first] = shared * half();
        moduli[second] = shared * half();
        expected[first] = shared;
        expected[second] = shared;
    }
    const auto start = std::chrono::steady_clock::now();
    const std::vector<BigInteger> answers = prime_capacitor::batch_gcd(moduli);
    const double elapsed = seconds_since(start);
    for (std::size_t i = 0; i < count; ++i) {
        CHECK_EQUAL_AT(i, answers[i], expected[i]);
    }
    std::cout << "  batch_gcd of 4,096 moduli of 1,024 bits with 40 shared pairs: " << elapsed << " seconds.\n";
}

// ### ROCA Fingerprint ###

/// The masks of RocaFingerprinter.prints in roca/detect.py of the ROCA
/// authors (https://github.com/crocs-muni/roca, commit
/// df6071d502f68701427f8b1d409cab22055ad1b7), one for each prime from 3 to
/// 167: bit r is set when the detection tool accepts a modulus that leaves
/// remainder r. Copied as text from that file.
const char* const published_roca_masks[38] = {
    "6",
    "30",
    "126",
    "1026",
    "5658",
    "107286",
    "199410",
    "8388606",
    "536870910",
    "2147483646",
    "67109890",
    "2199023255550",
    "8796093022206",
    "140737488355326",
    "5310023542746834",
    "576460752303423486",
    "1455791217086302986",
    "147573952589676412926",
    "20052041432995567486",
    "6041388139249378920330",
    "207530445072488465666",
    "9671406556917033397649406",
    "618970019642690137449562110",
    "79228162521181866724264247298",
    "2535301200456458802993406410750",
    "1760368345969468176824550810518",
    "50079290986288516948354744811034",
    "473022961816146413042658758988474",
    "10384593717069655257060992658440190",
    "144390480366845522447407333004847678774",
    "2722258935367507707706996859454145691646",
    "174224571863520493293247799005065324265470",
    "696898287454081973172991196020261297061886",
    "713623846352979940529142984724747568191373310",
    "1800793591454480341970779146165214289059119882",
    "126304807362733370595828809000324029340048915994",
    "11692013098647223345629478661730264157247460343806",
    "187072209578355573530071658587684226515959365500926",
};

/// Moduli and the answers of DlogFprint.fprint for them, from a separate
/// Python implementation of that method written for this test
/// (Pohlig-Hellman with a search in each prime-power subgroup, as in
/// DlogFprint.discrete_log; detect.py itself was not run). The first 40 are
/// random odd 512-bit numbers, the next 10 are products of two numbers of
/// the form k * M + (65537^a mod M), then two numbers that are 2 modulo 3
/// and 1 modulo every other prime up to 167, which the older mask test
/// accepts, and two numbers of the form 1 + k * M.
struct RocaCase {
    const char* hex;
    bool expected;
};
const RocaCase python_roca_cases[] = {
    {"0xa83c546dbc4d13dcd6c93f01a9f18630b9c48cb01720800e4ca82984fcb042d95966eb44e0c6774455113dc30e9a8df5f768064f958507ad239eed24c2c063ff", false},
    {"0xbc19c840d9f9bacda62d2465be71c2d9e66c0e9819428e8a34c6049fa999811800633256e25fe71d4fe2c4e12b5eadadace970fccddba416a3966023df2d5c05", false},
    {"0x868c193bf65cc9029f777337923fe54e83de0b93946a0998d6567964cfbaa4dd12f034c143d2ba1160a8a1e2fdbc4be2e7f137f5a11b5c7df5a6b47b57a73cab", false},
    {"0xc223d05b17b98c28ca927d725879f224333931383701003ff7453614dba5561710cc80422fb71eac33ba20d253c80a75c85ad6ff6546e4be3379782e12806dcd", false},
    {"0x9fdcc21c11570c3ffdd471d22152b5cf90bc4c1046597fc84f9e9d91d95996e3b40a5b86968a2fa3cd191c7ccf4d7c58c67e2041df70b032f3ddcd46e156ceb3", false},
    {"0x8dbb2fb35db2a391bbd8fc43e311fbce0ac770b548b3d8cc20180b2af99ec5e0d67050fa52d6abd489b894ba72dcd5a246004dbfaad384b6e1b75b47fb165945", false},
    {"0xbb57457b6ac15379d665c9a11a6a4509ab7c9c6ab8934931264e3cd3821ddb24e08260732e991a6eb5c6b35d6a5e335733e3fb178dc99b6f768cd6608cac8fa1", false},
    {"0xb62f38084363de1125f3032da1fe7d909f5c066a7a206c4d66aba91dc51d8ac7ba0d6ec3102d37b3ca48209df90a7533fd9f7c9bb3dbc11e0101a47c13ffdb21", false},
    {"0xd332143b0d9b34cc2ee68902335fca4ec1a54922e27c24214989926f84b8b5fc1089aa733219cfe1a2e862d8d31892f6559ed7e9f1f95e3b762a77709b98e199", false},
    {"0xbda4e63cd002f23d471565c1b21e12e50697acafeb32f85845d90e18e1263f186e97bb2e0542fb3f5cb306f43e225b3c5dbbcf7c225d10503c828906c03dd4d3", false},
    {"0x94e0ee9f6781afe97b7cc97d5d8d14b8a36e7c507fc2249bfc77100f749623a7af6ad2bc6ea76491c2e2be1d73a4dddca7cb440da07c0f716ec5b43f7dc919c5", false},
    {"0x810e1d9790ae02336dac79d4e560679e5294589662855e828e0956ef6b541d45acf8a385ccc77ecc6cc20a40ac1457a14e92fb018ff539577d53f76de40dc6c9", false},
    {"0xa79a942387fe4804eab168de5bbb635cd3e030227a5f7e571751394850fe3092815907978c2af0b17e526760c97ce0574ac99b91552f54cd92b47a9271995c61", false},
    {"0x9c8ed450453d184a21e0114a4fd257cf87fd4d76bb9f24a1537384d14f7d655a087ae4963308d5b359f3b4479b83749d767b2cbe32f441e7c60aa4fe584bd68f", false},
    {"0xb11700890fe0c4127d05846fe698957a356c7e25eef2c5d7acd114f0372bee8d30e60b391444c0d4d1a9e257c4d92e7cf5a4c6c7d2358c47bab6995f97767273", false},
    {"0xef9a641a329870847c285c9f91a47b6ea14338fb0a6f58293a8c7c252f4d1622fda0107605c789ae32c8e06e75031b24ff6918e48170c17a10a0ee82523641bd", false},
    {"0xe40f2d6f8ad61ccd3b9c97b2edc1863a6a8cd78cfe1c82ffcf651f5b7ec25b0440981264b71d00cadd7f5aafb4684d506a0eece990ac861d782cf4ee6e50ce1d", false},
    {"0xeb31065ba31374f57fbc4772eef465fbd666335c8ef93fcb4ffb8153890e9ec955806b046685d8c68f58dc4fc8bf8d493e445f36d39e0c34082ec2449a2e5bef", false},
    {"0xaad1ca58b43436ab2df5ccbf4985dbb918acd514edd1bb7d5c165f42c5fb8d29d2b50a45632610f1f064a99551a87fc7912fe2d72eb287736d382c6f0453e807", false},
    {"0xe195aad37fbd841ad846167c0b5e16f41de892456cba5fb4d098a80d5dd58ab9054dec454cc23d4ba54b4bc7313a297a0b5780bedd288afc86198f9a335fc107", false},
    {"0xe7dacf6b86514e364a739c63c92c2359d6e25e9bfeaa052801fdcfbc92e248cedbf8de8346265f335675f23e8159a8859b07132756740a5ea5223ff5969fa5fd", false},
    {"0xbdae20f3825e360b7bc05cae4423b3a660e7174cb21897bafb14afbc02128f515862ec6c267320b53dea45cdd76ad28016afcc42a99e4002c4ee8abc7c0d5c87", false},
    {"0xc4b8e24e38f46188f9138c6730d8ab80ad4a58044a8a44d1cce5fcdf107a510acce9a4da455367e9289e55784c07b9ad350f1fa4a59600a1a2a42f712a38d9df", false},
    {"0xf37e65230ce63f00f393e56008b5c56520a4ff18222f4c602c691f4c0d85a8c1f587fca7ceb23bb5b5ef8de6e772053f78baf07a39977321320192b9a7ccaf37", false},
    {"0xb1d48287032f3d8be4a2278952aae400276bb1f17585ee4fd08aba3816f47c888e3ac41c2d689077ce2cbac5b75a9ba477ee1a1376aada68f7e5cd2ca3cce23b", false},
    {"0xe628560c6024ea97aa66d24b4d4081cd15106a7bfefc8795d8cd1aa7d7e18027397deab42798a75df86d3b6449dda1d44828a0f7c0890d080e4eec7e41e99e0f", false},
    {"0xbd59a1660b8f741dabd9f0651beeec33ec743622e0393b78938ea2ed0753ec82b7e8becbef11d5759ee080a656bf5d087bbadf6495477c1587383d4ad149f951", false},
    {"0xcf034019213f8b9586bbc3171ce452bc0670508d600e650a00a67f053a0d27cf4fd93b060308230e2e3d83c2a1f46062d9e9b7656c2401cf04727029381940a3", false},
    {"0x989af9c78274ccd8e03e0f10b2ac3227954d942ba014cf1020238efb11c8e339922c4fe21a178f4ce4fe9580a8d7c9735024ef818cc2e40e5a20561906c41055", false},
    {"0xb698f253b1f0d1f48a9c61ecca4737d35d3888b9a94546542bdf6e3066b7147179f8efbd7fb08427e369bda9fb00db649332ce014d447f85050e55824f8aeacb", false},
    {"0xe0fc85da9e2c13333aba5d4093fd7fc7104312a2fce1212ad2e9923b41e7aca5806840281214fce4faa24c61a62adf5ac6dcf70e5178e9bc1924070871addcf7", false},
    {"0xc41e74838f0fa8adfb16dc90bc2a4892748a5b92ca05edcac88503c5a3a0739b4bf637aabe0257fe624a5b64505c7a39d2285c13ab30b6120b195dd8e79e232d", false},
    {"0xec0ca6c0538594abb2bd8d408d09f6485bceac567b58bb336eee995d572e2b21b97dbeb6534e897556a09f9ef8a17ca5553890383a7ec7b91d0eaad1ac3f20df", false},
    {"0xd74c7037fa1eaa9d855334ffc1682a004776db8ca92dd0463d798b4972cb9bf32752e2fbcdc7508510f4ea19c86a1abb05a276543efca43a922e5bfbbef13b2d", false},
    {"0x8511908436304e181c95ed80eae66ffb1a13e579406eb97c6becc88cd2c02df9e41a883ba7ffd96a017a6d615d2ad3de08cedb442825098a0e0be07bd2c190b3", false},
    {"0xb7201477e9408afff32e76db940b564b6110f2a6019e3d7842d6ea96a69082cd9aee16d0203de09ff279ae3dc2ad0ccd9191e197cfa30fd04d8205f1e6e8b635", false},
    {"0xeebd163f42abbf21e4b5817b9ede0c8b7b389b05626be0be9ece4c9cd9059d2e30f2be157355c5d46cd21c7019b02f8c79e8171cb1529d6d8a08108990c3358f", false},
    {"0xe0cdb7250ed227c411ccaf5f824301dafefc12c34f5f59748c1fcdb37ce78f76fbea4bd1526bc74bd69c074b46e1bdc702c4352cbe39808595d2eb5086300f11", false},
    {"0xe60c6447bcba6b090d5c033a36a4d423ca757c8754d8eca33b51a3f7bb554cea49b0fc423b11eaf577e9f06f5014c19f5be6af6a7693647e8c2bf1b982579581", false},
    {"0x85b557972dcb96b5e1b10fe130c7a93cd73a4737de0847006ace5222404221b8ea253fd937ab7190e6f28b250732aeebcf52ce49e547cf29234b40bd12bd382f", false},
    {"0x109fe8a7935852a6df1c03674b606f46ac30ef07dd5bbcd971608ed90d35ebe2ca7e35d53170578e51716c6919569b780a5c026766b0e77b0bc6b13f19e58d435", true},
    {"0xf58336977a8ed6b744ce5129c35f0592ff33e2285f4565f0dfd30ebcd9017b4155454d5f98596a563120fe4188f4405332c389f1f6dfdc12ca890ac415bebb13", true},
    {"0xa2fc83f2ef7bd414b5aaf4fc7181daab7ee0a723ac79942fd8ad065339b227d2fe7d4cec92fc29fb2f336ed12f960aac285c2b92cfddb92aa92453690abffc43", true},
    {"0xd4904b3b661a21f6844826e467a68183c492965b56d60e0b326c34fb2ee9161bc6a84008cbf9e05a32731d0d7a0a575d5d2b522317e16f03513abfd275f2df67", true},
    {"0xc74d2026391bbe29ca98d6c203a7f4b5c6b5be518fcf763d2e3f3a47e56817d5c61b2f16dcc099a399b3b6b55b55d884ee975bc10cce501b4dd74fa1b2ae3869", true},
    {"0x1007a387f6a81d8b3cccbc48aba386db20e8ffad515d4d5c8a13ada221e36d3c48bcf736b9349b597b8c7a6ab3b98f058af657266cca68a123d1946a74aa2001b", true},
    {"0xe3142485eb5d5f3b10e33a31a72ed7f064e33cd814faf4867f1fa4a552814d5173d07eef5dc1d3914d9c55af3193dc9d1e9b5761b4a2f712a1b14a984253c76d", true},
    {"0x11a2d9c522c6f415a845b8e68a42e15c6c462144d25fa930fe088de4944b2abcdb02f0fc24af2c79d2fd303c92f8dd332b089d15d83a7b6dd630a9aeb7da0ebb1", true},
    {"0xbea9af044c9c3f080363c1404eae7ab99c808509ccd6ef81c1ce93ccf8f2a241e798fa20d66488ff66552421c40d416a503691eef348ab600881559ed09d047f", true},
    {"0x89e79b6eaaf156a3f2c4cac0df0e2b2d636fc4d3a5dc4d917f2b94dcc8c770b2e48b50bf2af4cd9302869e855dbae469ff6788eafbc954f58288a83d64968657", true},
    {"0x30c43e23a334a8ad6c67fe441c3184a596148ac19d98ea04f47c943", false},
    {"0x924cba6ae99dfa084537facc54948df0c23da044d8cabe0edd75bc60000000000000000000030c43e23a334a8ad6c67fe441c3184a596148ac19d98ea04f47c943", false},
    {"0x1b8ef6098d9ba30e38d1e87d275aafb0bf06cdc597fa48c71ad56288f17", true},
    {"0x24932e9aba677e82114dfeb31525237c308f68113632af83b75d6f1800000000000000004001918ec6351d639e487db96500fe1954faf61e1ed8b32680e3826b", true},
};

/// A prime k * M + (65537^a mod M) with a random a below 2^62 and a random k
/// of 37 bits, as section 2.1 of the ROCA paper describes for 512-bit keys.
BigInteger roca_style_prime(RandomGenerator& random, const BigInteger& primorial) {
    for (;;) {
        const BigInteger exponent{random.next() >> 2};
        const BigInteger k{random.next_with_bits(37)};
        const BigInteger candidate =
            k * primorial + prime_capacitor::power_modulo(BigInteger(65537), exponent, primorial);
        if (prime_capacitor::is_prime(candidate)) {
            return candidate;
        }
    }
}

void test_roca(const std::vector<BigInteger>& prime_pool, RandomGenerator& random) {
    using prime_capacitor::has_roca_fingerprint;
    const BigInteger primorial = roca_primorial();

    // ### Published Masks And Order ###
    // The masks are derived here from 65537 alone and compared with the
    // published ones, and the order of 65537 modulo M is the least common
    // multiple of its orders modulo each prime.
    std::uint64_t order_lcm = 1;
    std::size_t mask_index = 0;
    for (std::uint64_t p = 2; p <= 167; ++p) {
        if (!test_support::is_prime_by_trial_division(p)) {
            continue;
        }
        BigInteger mask;
        std::uint64_t power = 1;
        std::uint64_t order = 0;
        do {
            mask = mask + BigInteger::power_of_two(static_cast<std::size_t>(power));
            power = power * (65537 % p) % p;
            ++order;
        } while (power != 1);
        order_lcm = order_lcm / std::gcd(order_lcm, order) * order;
        if (p != 2) {
            CHECK_EQUAL_AT(p, mask, BigInteger::from_decimal(published_roca_masks[mask_index]));
            ++mask_index;
        }
    }
    CHECK_EQUAL(mask_index, std::size_t{38});
    CHECK_EQUAL(order_lcm, std::uint64_t{2454106387091158800u});
    CHECK_EQUAL(order_lcm, std::uint64_t{16} * 81 * 25 * 7 * 11 * 13 * 17 * 23 * 29 * 37 * 41 * 53 * 83);

    // ### Keys Built Like The Affected Library's Keys ###
    std::vector<BigInteger> roca_moduli;
    while (roca_moduli.size() < 4) {
        const BigInteger modulus = roca_style_prime(random, primorial) * roca_style_prime(random, primorial);
        if (modulus.bit_length() == 512) {
            roca_moduli.push_back(modulus);
        }
    }
    for (const BigInteger& modulus : roca_moduli) {
        CHECK_AT(modulus, has_roca_fingerprint(modulus));
        // A multiple by a prime up to 167 has no fingerprint.
        CHECK_AT(modulus, !has_roca_fingerprint(modulus * 3u));
        CHECK_AT(modulus, !has_roca_fingerprint(modulus * 167u));
    }

    // ### Ordinary Keys ###
    for (std::size_t i = 0; i + 1 < prime_pool.size() && i < 40; i += 2) {
        CHECK_AT(i, !has_roca_fingerprint(prime_pool[i] * prime_pool[i + 1]));
    }

    // ### Constructed Values ###
    CHECK(has_roca_fingerprint(primorial * 12345u + 1));
    CHECK(has_roca_fingerprint(primorial + 1));
    // N = 2 (mod 3) needs an odd exponent, since 65537 = 2 (mod 3), and
    // N = 1 (mod 5) needs a multiple of 4, since 65537 = 2 (mod 5) has order
    // 4, so no exponent fits both, although the older mask test accepts N.
    const BigInteger rest = primorial / BigInteger(3);
    BigInteger crt = rest + 1;
    if (crt % BigInteger(3) != BigInteger(2)) {
        crt = rest * 2u + 1;
    }
    CHECK_EQUAL(crt % BigInteger(3), BigInteger(2));
    CHECK_EQUAL(crt % BigInteger(5), BigInteger(1));
    CHECK(!has_roca_fingerprint(crt));
    CHECK(!has_roca_fingerprint(crt + primorial * 1000u));
    for (std::uint64_t p = 3; p <= 167; p += 2) {
        if (test_support::is_prime_by_trial_division(p)) {
            CHECK_AT(p, !has_roca_fingerprint(BigInteger(p)));
            CHECK_AT(p, !has_roca_fingerprint((primorial + 1) * p));
        }
    }
    CHECK(!has_roca_fingerprint((primorial + 1) * 2u));

    // ### Answers Of The Python Implementation ###
    for (const RocaCase& entry : python_roca_cases) {
        CHECK_EQUAL_AT(entry.hex, has_roca_fingerprint(from_hex(entry.hex)), entry.expected);
    }

    // ### Small Values ###
    CHECK(!has_roca_fingerprint(BigInteger(1)));
    CHECK(!has_roca_fingerprint(BigInteger(2)));
    CHECK(throws<std::invalid_argument>([] { has_roca_fingerprint(BigInteger()); }));
}

void test_roca_random_negatives(std::size_t count) {
    RandomGenerator random(0x526F6361u);
    std::size_t fingerprinted = 0;
    for (std::size_t i = 0; i < count; ++i) {
        // The paper puts the chance of a random modulus at 2^-154.
        if (prime_capacitor::has_roca_fingerprint(random_odd_top_two(random, 8))) {
            ++fingerprinted;
        }
    }
    CHECK_EQUAL(fingerprinted, std::size_t{0});
}

// ### Close Primes ###

void test_close_primes(std::vector<BigInteger>& prime_pool, RandomGenerator& random) {
    using prime_capacitor::find_close_prime_factor;
    const BigInteger p = random_prime_256(random);

    // q - p near 2^20: found by Fermat's method in the first step.
    const BigInteger close = prime_capacitor::next_prime(p + BigInteger::power_of_two(20));
    CHECK_EQUAL(find_close_prime_factor(p * close, 1024, 0), std::optional<BigInteger>(p));
    CHECK_EQUAL(find_close_prime_factor(p * close, 0, 8), std::optional<BigInteger>(p));

    // A square.
    CHECK_EQUAL(find_close_prime_factor(p * p, 1, 0), std::optional<BigInteger>(p));
    CHECK_EQUAL(find_close_prime_factor(p * p, 0, 2), std::optional<BigInteger>(p));
    CHECK_EQUAL(find_close_prime_factor(BigInteger(9), 1, 0), std::optional<BigInteger>(BigInteger(3)));

    // q - p near 2^139: Fermat needs about (q - p)^2 / (8 sqrt(n)) = 2^19
    // steps, so 1,024 steps miss it, while the exponent window has
    // s - isqrt(4n) near (q - p)^2 / (4 sqrt(n)), about 2^20, below 2^24.
    const BigInteger far = prime_capacitor::next_prime(p + BigInteger::power_of_two(139));
    const BigInteger n = p * far;
    CHECK(!find_close_prime_factor(n, 1024, 0));
    const auto start = std::chrono::steady_clock::now();
    CHECK_EQUAL(find_close_prime_factor(n, 0, 24), std::optional<BigInteger>(p));
    std::cout << "  exponent window of 24 bits on a 512-bit modulus: " << seconds_since(start) << " seconds.\n";
    CHECK(!find_close_prime_factor(n, 0, 16));

    // Random primes are far apart.
    for (std::size_t i = 0; i + 1 < prime_pool.size() && i < 6; i += 2) {
        CHECK_AT(i, !find_close_prime_factor(prime_pool[i] * prime_pool[i + 1], 1024, 16));
    }
    // A prime gives nothing.
    CHECK(!find_close_prime_factor(p, 4096, 16));
    CHECK(!find_close_prime_factor(BigInteger(3), 4096, 16));

    // 2 has order 61 modulo 2^61 - 1 and order 64 modulo 2^64 - 1, so the
    // window stops at its baby steps instead of checking about 2^20
    // candidates at each giant step.
    const auto small_order_start = std::chrono::steady_clock::now();
    CHECK(!find_close_prime_factor(BigInteger::power_of_two(61) - 1, 0, 40));
    CHECK(!find_close_prime_factor(BigInteger::power_of_two(64) - 1, 0, 40));
    CHECK(!find_close_prime_factor((BigInteger::power_of_two(32) + 1) * (BigInteger::power_of_two(31) - 1), 0, 40));
    CHECK(seconds_since(small_order_start) < 5.0);

    // Both methods off.
    CHECK(!find_close_prime_factor(p * close, 0, 0));

    // ### Rejected Arguments ###
    CHECK(throws<std::invalid_argument>([&] { find_close_prime_factor(p * 2u, 10, 0); }));
    CHECK(throws<std::invalid_argument>([] { find_close_prime_factor(BigInteger(1), 10, 0); }));
    CHECK(throws<std::invalid_argument>([] { find_close_prime_factor(BigInteger(), 10, 0); }));
    CHECK(throws<std::invalid_argument>([&] {
        find_close_prime_factor(p * close, prime_capacitor::maximum_fermat_steps + 1, 0);
    }));
    CHECK(throws<std::invalid_argument>([&] { find_close_prime_factor(p * close, 0, 41); }));
    CHECK(throws<std::length_error>([] {
        find_close_prime_factor(BigInteger::power_of_two(16384) + 1, 1, 0);
    }));
}

/// The exponent window checks at most m = 2^ceil(W / 2) candidate sums. For
/// n near a power of 2, most powers of 2 modulo n have the same low 64 bits,
/// so a lookup by those bits alone would give about m^2 candidates: about 16
/// million at 24 bits for 2^4097 - 1, which take about 110 seconds in a
/// Release build.
void test_exponent_window_candidates(const std::vector<BigInteger>& prime_pool, RandomGenerator& random) {
    using prime_capacitor::detail::exponent_window_search_counted;
    constexpr unsigned window_bits = 24;
    constexpr std::uint64_t step_count = std::uint64_t{1} << ((window_bits + 1) / 2);

    // 2 has order 4,097 modulo 2^4097 - 1, 8,192 modulo 2^4096 + 1, and
    // 4,099 modulo 2^4099 - 1, all above the 4,096 stored powers, so the
    // window runs in full.
    const std::vector<std::pair<const char*, BigInteger>> near_powers = {
        {"2^4097 - 1", BigInteger::power_of_two(4097) - 1},
        {"2^4096 + 1", BigInteger::power_of_two(4096) + 1},
        {"2^4099 - 1", BigInteger::power_of_two(4099) - 1},
    };
    for (const auto& [name, n] : near_powers) {
        std::uint64_t candidate_checks = 0;
        const auto start = std::chrono::steady_clock::now();
        const std::optional<BigInteger> factor = exponent_window_search_counted(n, window_bits, candidate_checks);
        std::cout << "  exponent window of 24 bits on " << name << ": " << candidate_checks << " candidates, "
                  << seconds_since(start) << " seconds.\n";
        CHECK_AT(name, !factor);
        CHECK_AT(name, candidate_checks <= step_count);
        CHECK_AT(name, candidate_checks > 0);
        CHECK_AT(name, factor == prime_capacitor::find_close_prime_factor(n, 0, window_bits));
    }

    // A modulus whose primes the window finds: q - p near 2^139 for 256-bit
    // primes, as in test_close_primes.
    const BigInteger p = random_prime_256(random);
    const BigInteger n = p * prime_capacitor::next_prime(p + BigInteger::power_of_two(139));
    std::uint64_t found_checks = 0;
    CHECK_EQUAL(exponent_window_search_counted(n, window_bits, found_checks), std::optional<BigInteger>(p));
    CHECK(found_checks >= 1 && found_checks <= step_count);

    // Random primes far apart: 2 has a large order, so a candidate is
    // checked only when the giant step equals a stored power, which almost
    // never happens.
    for (std::size_t i = 0; i + 1 < prime_pool.size() && i < 6; i += 2) {
        std::uint64_t random_checks = 0;
        CHECK_AT(i, !exponent_window_search_counted(prime_pool[i] * prime_pool[i + 1], 16, random_checks));
        CHECK_AT(i, random_checks == 0);
    }
}

// ### Whole Audit ###

/// A prime p with p - 1 = 2 * (distinct primes below 1,000) when plus_one is
/// false, or p + 1 = 4 * (distinct odd primes below 1,000) when it is true,
/// of about 128 bits.
BigInteger smooth_prime(RandomGenerator& random, bool plus_one) {
    std::vector<std::uint64_t> small_primes;
    for (std::uint64_t q = 3; q < 1000; q += 2) {
        if (test_support::is_prime_by_trial_division(q)) {
            small_primes.push_back(q);
        }
    }
    for (;;) {
        std::vector<std::uint64_t> pool = small_primes;
        BigInteger product{plus_one ? 4u : 2u};
        while (product.bit_length() < 126) {
            const std::size_t pick = static_cast<std::size_t>(random.next_below(pool.size()));
            product = product * pool[pick];
            pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(pick));
        }
        const BigInteger candidate = plus_one ? product - 1 : product + 1;
        if (prime_capacitor::is_prime(candidate)) {
            return candidate;
        }
    }
}

/// The finding of one check in an audit, or an empty finding, with a failed
/// check, when there is none.
KeyFinding find(const ModulusAudit& audit, KeyCheck check) {
    for (const KeyFinding& finding : audit.findings) {
        if (finding.check == check) {
            return finding;
        }
    }
    CHECK_AT(audit.index, false);
    return KeyFinding();
}

/// Checks that an audit has exactly the expected checks, in KeyCheck order,
/// and that every factor properly divides the modulus.
void check_findings(const std::vector<BigInteger>& moduli, const std::vector<ModulusAudit>& audits, std::size_t index,
                    const std::vector<KeyCheck>& expected) {
    const ModulusAudit& audit = audits[index];
    CHECK_EQUAL_AT(index, audit.index, index);
    CHECK_EQUAL_AT(index, audit.findings.size(), expected.size());
    for (std::size_t i = 0; i < std::min(audit.findings.size(), expected.size()); ++i) {
        CHECK_EQUAL_AT(index, audit.findings[i].check, expected[i]);
    }
    for (const KeyFinding& finding : audit.findings) {
        if (finding.factor) {
            CHECK_AT(index, *finding.factor > BigInteger(1) && *finding.factor < moduli[index]);
            CHECK_AT(index, (moduli[index] % *finding.factor).is_zero());
        }
    }
}

void test_audit(std::vector<BigInteger>& prime_pool, RandomGenerator& random) {
    using prime_capacitor::audit_moduli;
    std::size_t next_prime_index = 0;
    const auto take = [&]() -> BigInteger {
        while (next_prime_index >= prime_pool.size()) {
            prime_pool.push_back(random_prime_256(random));
        }
        return prime_pool[next_prime_index++];
    };
    const BigInteger primorial = roca_primorial();

    // ### One Example Of Each Weakness ###
    std::vector<BigInteger> moduli;
    moduli.push_back(take() * take());                      // 0: plain, repeated at 7
    moduli.push_back(take() * take());                      // 1: plain
    moduli.push_back(take() * take());                      // 2: plain
    const BigInteger shared = take();
    moduli.push_back(shared * take());                      // 3: shares a prime with 4
    moduli.push_back(shared * take());                      // 4
    const BigInteger close_low = take();
    moduli.push_back(close_low * prime_capacitor::next_prime(close_low + BigInteger::power_of_two(20))); // 5
    BigInteger roca;
    do {
        roca = roca_style_prime(random, primorial) * roca_style_prime(random, primorial);
    } while (roca.bit_length() != 512);
    moduli.push_back(roca);                                 // 6: ROCA
    moduli.push_back(moduli[0]);                            // 7: copy of 0
    moduli.push_back(take() * 3u);                          // 8: small factor 3
    moduli.push_back(take() * 2u);                          // 9: even
    const BigInteger lone_prime = take();
    moduli.push_back(lone_prime);                           // 10: a 256-bit prime
    moduli.push_back(BigInteger(prime_capacitor::largest_64_bit_prime)); // 11: a prime below 2^64
    const BigInteger minus_smooth = smooth_prime(random, false);
    moduli.push_back(minus_smooth * take());                // 12: p - 1 smooth
    const BigInteger plus_smooth = smooth_prime(random, true);
    moduli.push_back(plus_smooth * take());                 // 13: p + 1 smooth
    moduli.push_back(BigInteger(1000003) * 1000033u);       // 14: composite below 2^64
    const BigInteger first = take();
    const BigInteger second = take();
    moduli.push_back(first * second);                       // 15: both primes shared
    moduli.push_back(first * take());                       // 16: shares with 15
    moduli.push_back(second * take());                      // 17: shares with 15
    const BigInteger triple = take();
    moduli.push_back(triple * take());                      // 18: shares with 19 and 20
    moduli.push_back(triple * take());                      // 19
    moduli.push_back(triple * take());                      // 20

    KeyAuditOptions options;
    options.p_minus_1_b1 = 1000;
    options.p_plus_1_b1 = 1000;
    options.p_plus_1_seeds = 3;
    std::vector<std::size_t> progress_calls(9, 0);
    options.progress = [&progress_calls](KeyCheck check, std::size_t done, std::size_t total) {
        CHECK(done <= total);
        ++progress_calls.at(static_cast<std::size_t>(check));
    };
    const auto start = std::chrono::steady_clock::now();
    const std::vector<ModulusAudit> audits = audit_moduli(moduli, options);
    std::cout << "  audit of " << moduli.size() << " moduli: " << seconds_since(start) << " seconds.\n";
    CHECK_EQUAL(audits.size(), moduli.size());
    if (audits.size() != moduli.size()) {
        return;
    }

    check_findings(moduli, audits, 0, {KeyCheck::duplicate_modulus});
    CHECK(find(audits[0], KeyCheck::duplicate_modulus).related_moduli == std::vector<std::size_t>{7});
    check_findings(moduli, audits, 7, {KeyCheck::duplicate_modulus});
    CHECK(find(audits[7], KeyCheck::duplicate_modulus).related_moduli == std::vector<std::size_t>{0});
    check_findings(moduli, audits, 1, {});
    check_findings(moduli, audits, 2, {});
    check_findings(moduli, audits, 3, {KeyCheck::shared_prime});
    check_findings(moduli, audits, 4, {KeyCheck::shared_prime});
    CHECK(find(audits[3], KeyCheck::shared_prime).related_moduli == std::vector<std::size_t>{4});
    CHECK(find(audits[4], KeyCheck::shared_prime).related_moduli == std::vector<std::size_t>{3});
    CHECK_EQUAL(find(audits[3], KeyCheck::shared_prime).factor, std::optional<BigInteger>(shared));
    check_findings(moduli, audits, 5, {KeyCheck::close_primes});
    CHECK_EQUAL(find(audits[5], KeyCheck::close_primes).factor, std::optional<BigInteger>(close_low));
    check_findings(moduli, audits, 6, {KeyCheck::roca_fingerprint});
    CHECK(!find(audits[6], KeyCheck::roca_fingerprint).factor);
    check_findings(moduli, audits, 8, {KeyCheck::small_factor});
    CHECK_EQUAL(find(audits[8], KeyCheck::small_factor).factor, std::optional<BigInteger>(BigInteger(3)));
    check_findings(moduli, audits, 9, {KeyCheck::small_factor});
    CHECK_EQUAL(find(audits[9], KeyCheck::small_factor).factor, std::optional<BigInteger>(BigInteger(2)));
    check_findings(moduli, audits, 10, {KeyCheck::not_proven_composite});
    check_findings(moduli, audits, 11, {KeyCheck::not_proven_composite});
    check_findings(moduli, audits, 12, {KeyCheck::p_minus_1});
    CHECK_EQUAL(find(audits[12], KeyCheck::p_minus_1).factor, std::optional<BigInteger>(minus_smooth));
    check_findings(moduli, audits, 13, {KeyCheck::p_plus_1});
    CHECK_EQUAL(find(audits[13], KeyCheck::p_plus_1).factor, std::optional<BigInteger>(plus_smooth));
    // Below 2^64 the trial division factors completely, and the two primes
    // are close enough for Fermat's method.
    check_findings(moduli, audits, 14, {KeyCheck::small_factor, KeyCheck::close_primes});
    CHECK_EQUAL(find(audits[14], KeyCheck::small_factor).factor, std::optional<BigInteger>(BigInteger(1000003)));
    check_findings(moduli, audits, 15, {KeyCheck::shared_prime});
    CHECK(find(audits[15], KeyCheck::shared_prime).related_moduli == (std::vector<std::size_t>{16, 17}));
    CHECK_EQUAL(find(audits[15], KeyCheck::shared_prime).factor, std::optional<BigInteger>(first));
    CHECK(find(audits[16], KeyCheck::shared_prime).related_moduli == std::vector<std::size_t>{15});
    CHECK(find(audits[17], KeyCheck::shared_prime).related_moduli == std::vector<std::size_t>{15});
    CHECK_EQUAL(find(audits[17], KeyCheck::shared_prime).factor, std::optional<BigInteger>(second));
    for (std::size_t i = 18; i <= 20; ++i) {
        check_findings(moduli, audits, i, {KeyCheck::shared_prime});
        CHECK_EQUAL_AT(i, find(audits[i], KeyCheck::shared_prime).factor, std::optional<BigInteger>(triple));
        CHECK_EQUAL_AT(i, find(audits[i], KeyCheck::shared_prime).related_moduli.size(), std::size_t{2});
    }

    // ### Progress ###
    // Each per-modulus step runs over the 20 distinct moduli; the duplicate
    // check and the batch report once each.
    CHECK_EQUAL(progress_calls[static_cast<std::size_t>(KeyCheck::duplicate_modulus)], std::size_t{1});
    CHECK_EQUAL(progress_calls[static_cast<std::size_t>(KeyCheck::shared_prime)], std::size_t{1});
    for (const KeyCheck check : {KeyCheck::small_factor, KeyCheck::not_proven_composite, KeyCheck::close_primes,
                                 KeyCheck::p_minus_1, KeyCheck::p_plus_1, KeyCheck::roca_fingerprint}) {
        CHECK_EQUAL_AT(static_cast<int>(check), progress_calls[static_cast<std::size_t>(check)], std::size_t{20});
    }
    CHECK_EQUAL(progress_calls[static_cast<std::size_t>(KeyCheck::ecm)], std::size_t{0});
    KeyAuditOptions stopping;
    stopping.progress = [](KeyCheck, std::size_t, std::size_t) { throw std::runtime_error("stopped by the test"); };
    CHECK(message_of<std::runtime_error>([&] { audit_moduli({moduli[1]}, stopping); }) == "stopped by the test");

    // ### Elliptic Curve Method Alone ###
    // A 40-bit prime times a 256-bit prime, with only ECM on. The curves come
    // in a fixed order, so the answer is the same on every run.
    const std::uint64_t forty_bit = prime_capacitor::next_prime(std::uint64_t{0xB3C1D2E3F5u}).value_or(0);
    const BigInteger ecm_modulus = take() * forty_bit;
    KeyAuditOptions ecm_only;
    ecm_only.small_factor_bound = 0;
    ecm_only.primality_check = false;
    ecm_only.shared_prime_check = false;
    ecm_only.roca_check = false;
    ecm_only.fermat_steps = 0;
    ecm_only.exponent_window_bits = 0;
    ecm_only.ecm_b1 = 2000;
    ecm_only.ecm_b2 = 200000;
    ecm_only.ecm_curves = 30;
    ecm_only.ecm_first_sigma = 6;
    const std::vector<ModulusAudit> ecm_audit = audit_moduli({ecm_modulus}, ecm_only);
    check_findings({ecm_modulus}, ecm_audit, 0, {KeyCheck::ecm});
    CHECK_EQUAL(find(ecm_audit[0], KeyCheck::ecm).factor, std::optional<BigInteger>(BigInteger(forty_bit)));

    // ### Defaults And Names ###
    const std::vector<ModulusAudit> plain = audit_moduli({moduli[1], moduli[2]});
    CHECK(plain.size() == 2 && plain[0].findings.empty() && plain[1].findings.empty());
    CHECK_EQUAL(std::string(prime_capacitor::key_check_name(KeyCheck::shared_prime)), std::string("shared_prime"));
    CHECK_EQUAL(std::string(prime_capacitor::key_check_name(KeyCheck::roca_fingerprint)),
                std::string("roca_fingerprint"));
    CHECK_EQUAL(std::string(prime_capacitor::key_check_name(static_cast<KeyCheck>(99))), std::string("unknown"));

    // ### Rejected Options And Lists ###
    const std::vector<BigInteger> one = {moduli[1]};
    const auto rejects = [&one](void (*change)(KeyAuditOptions&)) {
        KeyAuditOptions changed;
        change(changed);
        return throws<std::invalid_argument>([&] { audit_moduli(one, changed); });
    };
    CHECK(rejects([](KeyAuditOptions& o) { o.small_factor_bound = 1; }));
    CHECK(rejects([](KeyAuditOptions& o) { o.small_factor_bound = prime_capacitor::maximum_factor_bound + 1; }));
    CHECK(rejects([](KeyAuditOptions& o) { o.fermat_steps = prime_capacitor::maximum_fermat_steps + 1; }));
    CHECK(rejects([](KeyAuditOptions& o) { o.exponent_window_bits = 41; }));
    CHECK(rejects([](KeyAuditOptions& o) { o.p_minus_1_b1 = 1; }));
    CHECK(rejects([](KeyAuditOptions& o) { o.p_minus_1_b1 = prime_capacitor::maximum_search_bound; }));
    CHECK(rejects([](KeyAuditOptions& o) {
        o.p_minus_1_b1 = 100;
        o.p_minus_1_b2 = prime_capacitor::maximum_search_bound;
    }));
    CHECK(rejects([](KeyAuditOptions& o) {
        o.p_plus_1_b1 = 100;
        o.p_plus_1_seeds = 0;
    }));
    CHECK(rejects([](KeyAuditOptions& o) {
        o.p_plus_1_b1 = 100;
        o.p_plus_1_seeds = 11;
    }));
    CHECK(rejects([](KeyAuditOptions& o) { o.ecm_b1 = 100; }));
    CHECK(rejects([](KeyAuditOptions& o) {
        o.ecm_b1 = 100;
        o.ecm_curves = 1;
        o.ecm_first_sigma = 5;
    }));
    CHECK(rejects([](KeyAuditOptions& o) {
        o.ecm_b1 = 100;
        o.ecm_curves = 2;
        o.ecm_first_sigma = (std::uint64_t{1} << 63) - 2;
    }));
    const std::string option_message = message_of<std::invalid_argument>([&] {
        KeyAuditOptions changed;
        changed.exponent_window_bits = 41;
        audit_moduli(one, changed);
    });
    CHECK_AT(option_message, option_message.find("exponent_window_bits") != std::string::npos);
    // Options are checked before the moduli, and before any work.
    CHECK(rejects([](KeyAuditOptions& o) { o.fermat_steps = ~std::uint64_t{0}; }));
    CHECK(throws<std::invalid_argument>([] { audit_moduli({BigInteger(2)}); }));
    CHECK(throws<std::invalid_argument>([] { audit_moduli({BigInteger()}); }));
    CHECK(throws<std::length_error>([] { audit_moduli({BigInteger::power_of_two(16384)}); }));
    CHECK(throws<std::length_error>([] {
        audit_moduli(std::vector<BigInteger>(prime_capacitor::maximum_audit_modulus_count + 1, BigInteger(3)));
    }));
    CHECK(throws<std::length_error>([] {
        audit_moduli(std::vector<BigInteger>(16385, BigInteger::power_of_two(16383) + 1));
    }));
    CHECK(audit_moduli({}).empty());
}

// ### Related Lists And Shared Primes ###

/// Options that run only the duplicate and shared-prime checks.
KeyAuditOptions shared_only_options() {
    KeyAuditOptions options;
    options.small_factor_bound = 0;
    options.primality_check = false;
    options.roca_check = false;
    options.fermat_steps = 0;
    options.exponent_window_bits = 0;
    return options;
}

/// The 64-bit primes from the first one after start, in ascending order.
std::vector<std::uint64_t> consecutive_primes(std::uint64_t start, std::size_t count) {
    std::vector<std::uint64_t> primes;
    std::uint64_t candidate = start;
    while (primes.size() < count) {
        const std::uint64_t prime = prime_capacitor::next_prime(candidate).value_or(0);
        CHECK(prime != 0);
        if (prime == 0) {
            break;
        }
        primes.push_back(prime);
        candidate = prime + 1;
    }
    return primes;
}

/// A modulus repeated many times, and many moduli that share one prime, list
/// at most maximum_audit_related_moduli related positions each, so memory
/// and output grow in proportion to the list and not with its square.
void test_related_limits(std::vector<BigInteger>& prime_pool, RandomGenerator& random) {
    using prime_capacitor::audit_moduli;
    using prime_capacitor::maximum_audit_related_moduli;
    while (prime_pool.size() < 3) {
        prime_pool.push_back(random_prime_256(random));
    }
    const std::size_t copy_count = TierValue<std::size_t>{2000, 20000}.value();
    const std::size_t star_count = TierValue<std::size_t>{300, 3000}.value();

    // ### Many Copies ###
    // Positions 0 to copy_count - 1 hold one modulus. Then 11 copies of a
    // second one, which have exactly 10 other copies each.
    std::vector<BigInteger> moduli(copy_count, prime_pool[0] * prime_pool[1]);
    const std::size_t small_group_start = moduli.size();
    for (std::size_t i = 0; i < maximum_audit_related_moduli + 1; ++i) {
        moduli.push_back(prime_pool[0] * prime_pool[2]);
    }
    const auto start = std::chrono::steady_clock::now();
    std::vector<ModulusAudit> audits = audit_moduli(moduli, shared_only_options());
    std::cout << "  audit of " << copy_count << " copies of one modulus: " << seconds_since(start) << " seconds.\n";
    CHECK_EQUAL(audits.size(), moduli.size());
    for (std::size_t i = 0; i < std::min(copy_count, audits.size()); ++i) {
        const KeyFinding duplicate = find(audits[i], KeyCheck::duplicate_modulus);
        CHECK_EQUAL_AT(i, duplicate.related_moduli.size(), maximum_audit_related_moduli);
        CHECK_AT(i, duplicate.more_related_moduli);
        // The first copies other than this one, in ascending order.
        std::vector<std::size_t> expected;
        for (std::size_t j = 0; expected.size() < maximum_audit_related_moduli; ++j) {
            if (j != i) {
                expected.push_back(j);
            }
        }
        CHECK_AT(i, duplicate.related_moduli == expected);
        // The two groups share prime_pool[0], and the batch answer is that
        // prime, below each modulus.
        const KeyFinding shared = find(audits[i], KeyCheck::shared_prime);
        CHECK_EQUAL_AT(i, shared.related_moduli.size(), maximum_audit_related_moduli);
        CHECK_AT(i, shared.more_related_moduli);
        CHECK_EQUAL_AT(i, shared.factor, std::optional<BigInteger>(prime_pool[0]));
    }
    for (std::size_t i = small_group_start; i < audits.size(); ++i) {
        const KeyFinding duplicate = find(audits[i], KeyCheck::duplicate_modulus);
        CHECK_EQUAL_AT(i, duplicate.related_moduli.size(), maximum_audit_related_moduli);
        CHECK_AT(i, !duplicate.more_related_moduli);
        CHECK_AT(i, std::find(duplicate.related_moduli.begin(), duplicate.related_moduli.end(), i) ==
                        duplicate.related_moduli.end());
        CHECK_AT(i, std::all_of(duplicate.related_moduli.begin(), duplicate.related_moduli.end(),
                                [small_group_start](std::size_t j) { return j >= small_group_start; }));
    }

    // ### Many Moduli Sharing One Prime ###
    const std::vector<std::uint64_t> small_primes = consecutive_primes(random.next() >> 1, star_count);
    moduli.clear();
    for (const std::uint64_t prime : small_primes) {
        moduli.push_back(prime_pool[1] * prime);
    }
    audits = audit_moduli(moduli, shared_only_options());
    CHECK_EQUAL(audits.size(), moduli.size());
    for (std::size_t i = 0; i < audits.size(); ++i) {
        CHECK_EQUAL_AT(i, audits[i].findings.size(), std::size_t{1});
        const KeyFinding shared = find(audits[i], KeyCheck::shared_prime);
        CHECK_EQUAL_AT(i, shared.related_moduli.size(), maximum_audit_related_moduli);
        CHECK_AT(i, shared.more_related_moduli);
        CHECK_AT(i, std::is_sorted(shared.related_moduli.begin(), shared.related_moduli.end()));
        CHECK_AT(i, std::find(shared.related_moduli.begin(), shared.related_moduli.end(), i) ==
                        shared.related_moduli.end());
        CHECK_EQUAL_AT(i, shared.factor, std::optional<BigInteger>(prime_pool[1]));
    }
}

/// A chain of moduli p_k * p_(k + 1), placed in the list in a shuffled order.
/// Every modulus but the two ends shares both of its primes, so each batch
/// answer is the modulus itself, and the answers differ.
void test_shared_prime_chain(RandomGenerator& random) {
    using prime_capacitor::audit_moduli;
    const std::size_t link_count = TierValue<std::size_t>{3000, 30000}.value();
    const std::vector<std::uint64_t> primes = consecutive_primes(random.next() >> 1, link_count + 1);
    if (primes.size() != link_count + 1) {
        return;
    }
    std::vector<std::size_t> position_of(link_count);
    std::iota(position_of.begin(), position_of.end(), std::size_t{0});
    for (std::size_t i = link_count - 1; i > 0; --i) {
        std::swap(position_of[i], position_of[static_cast<std::size_t>(random.next_below(i + 1))]);
    }
    std::vector<BigInteger> moduli(link_count);
    for (std::size_t k = 0; k < link_count; ++k) {
        moduli[position_of[k]] = BigInteger(primes[k]) * primes[k + 1];
    }

    const auto start = std::chrono::steady_clock::now();
    const std::vector<ModulusAudit> audits = audit_moduli(moduli, shared_only_options());
    std::cout << "  audit of a chain of " << link_count << " moduli: " << seconds_since(start) << " seconds.\n";
    CHECK_EQUAL(audits.size(), moduli.size());
    if (audits.size() != moduli.size()) {
        return;
    }
    for (std::size_t k = 0; k < link_count; ++k) {
        const std::size_t i = position_of[k];
        check_findings(moduli, audits, i, {KeyCheck::shared_prime});
        const KeyFinding shared = find(audits[i], KeyCheck::shared_prime);
        std::vector<std::size_t> expected;
        if (k > 0) {
            expected.push_back(position_of[k - 1]);
        }
        if (k + 1 < link_count) {
            expected.push_back(position_of[k + 1]);
        }
        std::sort(expected.begin(), expected.end());
        CHECK_AT(k, shared.related_moduli == expected);
        CHECK_AT(k, !shared.more_related_moduli);
        // The first modulus shares only p_1, and the last only p_k. Every
        // other one splits into the coprime parts p_k and p_(k + 1), and the
        // smaller one, p_k, is its factor.
        const std::uint64_t expected_factor = k == 0 ? primes[1] : primes[k];
        CHECK_EQUAL_AT(k, shared.factor, std::optional<BigInteger>(BigInteger(expected_factor)));
    }
}

/// Random lists of moduli built from a small pool of 64-bit primes, with
/// squares and copies, checked against greatest common divisors of every
/// pair: each modulus that shares a prime gets a finding, the related
/// moduli all share a prime with it, the list is full or complete, and a
/// modulus that some pair splits gets a factor.
void test_shared_prime_random(RandomGenerator& random, std::size_t modulus_count, std::size_t pool_size) {
    using prime_capacitor::audit_moduli;
    using prime_capacitor::maximum_audit_related_moduli;
    const std::vector<std::uint64_t> pool = consecutive_primes(random.next() >> 2, pool_size);
    const std::vector<std::uint64_t> fresh = consecutive_primes((random.next() >> 2) | (std::uint64_t{1} << 62),
                                                                modulus_count);
    if (pool.size() != pool_size || fresh.size() != modulus_count) {
        return;
    }
    std::vector<BigInteger> moduli;
    for (std::size_t i = 0; i < modulus_count; ++i) {
        if (i > 0 && random.next_below(20) == 0) {
            moduli.push_back(moduli[static_cast<std::size_t>(random.next_below(i))]);
            continue;
        }
        BigInteger modulus(1);
        const std::uint64_t factor_count = 1 + random.next_below(3);
        for (std::uint64_t f = 0; f < factor_count; ++f) {
            const std::uint64_t prime = pool[static_cast<std::size_t>(random.next_below(pool.size()))];
            modulus = modulus * prime;
            if (random.next_below(4) == 0) {
                modulus = modulus * prime;
            }
        }
        if (random.next_below(2) == 0) {
            modulus = modulus * fresh[i];
        }
        moduli.push_back(modulus < BigInteger(3) ? BigInteger(3) : modulus);
    }

    const std::vector<ModulusAudit> audits = audit_moduli(moduli, shared_only_options());
    CHECK_EQUAL(audits.size(), moduli.size());
    if (audits.size() != moduli.size()) {
        return;
    }
    for (std::size_t i = 0; i < moduli.size(); ++i) {
        std::vector<std::size_t> partners;
        bool split_by_a_pair = false;
        for (std::size_t j = 0; j < moduli.size(); ++j) {
            if (moduli[j] == moduli[i]) {
                continue;
            }
            const BigInteger common = prime_capacitor::gcd(moduli[i], moduli[j]);
            if (common > BigInteger(1)) {
                partners.push_back(j);
                split_by_a_pair = split_by_a_pair || common < moduli[i];
            }
        }
        const bool has_finding = std::any_of(audits[i].findings.begin(), audits[i].findings.end(),
                                             [](const KeyFinding& f) { return f.check == KeyCheck::shared_prime; });
        CHECK_EQUAL_AT(i, has_finding, !partners.empty());
        if (!has_finding || partners.empty()) {
            continue;
        }
        const KeyFinding shared = find(audits[i], KeyCheck::shared_prime);
        CHECK_AT(i, std::is_sorted(shared.related_moduli.begin(), shared.related_moduli.end()));
        CHECK_AT(i, std::includes(partners.begin(), partners.end(), shared.related_moduli.begin(),
                                  shared.related_moduli.end()));
        CHECK_EQUAL_AT(i, shared.related_moduli.size(), std::min(partners.size(), maximum_audit_related_moduli));
        CHECK_EQUAL_AT(i, shared.more_related_moduli, partners.size() > maximum_audit_related_moduli);
        if (split_by_a_pair) {
            CHECK_AT(i, shared.factor.has_value());
        }
        if (shared.factor) {
            CHECK_AT(i, *shared.factor > BigInteger(1) && *shared.factor < moduli[i]);
            CHECK_AT(i, (moduli[i] % *shared.factor).is_zero());
        }
    }
}

/// A product of two primes can pass the strong probable-prime test to base
/// 2, so not_proven_composite can mark a valid public modulus, as the
/// documentation of KeyCheck says. Both factors were checked with 40 random
/// Miller-Rabin bases in Python; the modulus passes base 2.
void test_base_2_pseudoprime_modulus() {
    const BigInteger p(769602407941u);
    const BigInteger q(1539204815881u);
    const BigInteger modulus = p * q;
    CHECK(modulus.to_decimal() == "1184575732616401157311021");
    CHECK(modulus.bit_length() > 64);
    const std::vector<ModulusAudit> audits = prime_capacitor::audit_moduli({modulus});
    CHECK_EQUAL(audits.size(), std::size_t{1});
    if (audits.size() == 1) {
        check_findings({modulus}, audits, 0, {KeyCheck::not_proven_composite});
    }
}

void run_tests() {
    RandomGenerator random(0x6B657961756469u);
    std::vector<BigInteger> prime_pool;
    const auto pool_start = std::chrono::steady_clock::now();
    while (prime_pool.size() < 40) {
        prime_pool.push_back(random_prime_256(random));
    }
    std::cout << "  40 primes of 256 bits: " << seconds_since(pool_start) << " seconds.\n";

    test_parse_modulus();
    test_read_moduli();
    test_random_lines(1, 20000);
    test_reciprocal({1, 2, 3, 7, 64, 127, 128, 129, 200, 500, 1000, 3000}, true);
    test_batch_gcd(prime_pool, random);
    test_roca(prime_pool, random);
    test_close_primes(prime_pool, random);
    test_exponent_window_candidates(prime_pool, random);
    test_audit(prime_pool, random);
    test_related_limits(prime_pool, random);
    test_shared_prime_chain(random);
    test_base_2_pseudoprime_modulus();
    for (std::size_t round = 0; round < 4; ++round) {
        test_shared_prime_random(random, 300, 40 + 40 * round);
    }

    if (test_support::long_tier()) {
        test_shared_prime_random(random, 3000, 400);
        test_batch_gcd_large();
        test_reciprocal({10000, 50000, 200000}, false);
        test_random_lines(2, 10000);
        test_roca_random_negatives(1000);
    } else {
        test_roca_random_negatives(50);
    }
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-key-audit", argument_count, arguments, run_tests);
}
