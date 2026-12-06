/*
This file is part of Prime Capacitor
key-audit.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-06
Summary: The public key audit: reading public moduli from text, batch greatest
         common divisors, the ROCA fingerprint, Fermat's method and the
         exponent window for primes that are too close together, and the
         audit that runs every check on a list of moduli.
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
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/key-audit.hpp"

#include "batch-gcd.hpp"
#include "big-arithmetic.hpp"
#include "big-number-arithmetic.hpp"
#include "big-primality.hpp"

namespace prime_capacitor {
namespace {

using detail::Word;
using detail::Words;

// ### Configuration ###

/// The number of hexadecimal digits in one 64-bit word.
constexpr std::size_t hex_digits_per_word = 16;

/// The primes from 2 to 167, whose product M is the modulus of the ROCA
/// fingerprint: M = 2 * 3 * ... * 167 is the P_39# of section 2.1 of Nemec,
/// Sys, Svenda, Klinec, and Matyas, "The Return of Coppersmith's Attack:
/// Practical Factorization of Widely Used RSA Moduli", ACM CCS 2017
/// (https://crocs.fi.muni.cz/_media/public/papers/nemec_roca_ccs17_preprint.pdf),
/// which section 3.1 uses to fingerprint keys of every length. The same list
/// is self.primes in DlogFprint.__init__ in roca/detect.py of the authors'
/// detection tool, https://github.com/crocs-muni/roca at commit
/// df6071d502f68701427f8b1d409cab22055ad1b7.
constexpr std::array<std::uint32_t, 39> roca_primes = {2,  3,  5,  7,  11, 13, 17, 19, 23, 29, 31, 37, 41,
                                                       43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97, 101,
                                                       103, 107, 109, 113, 127, 131, 137, 139, 149, 151, 157, 163, 167};
static_assert(roca_primes.size() == 39, "the ROCA modulus is the product of the first 39 primes");

/// The largest prime of the ROCA modulus, which sizes the tables below.
constexpr std::uint32_t roca_largest_prime = 167;

/// The generator of the primes of the affected library (section 2.1,
/// equation (1), of the ROCA paper).
constexpr std::uint64_t roca_generator = 65537;

/// The order of 65537 modulo 2 * 3 * ... * 167, which section 2.2.1 of the
/// ROCA paper gives as 2^4 * 3^4 * 5^2 * 7 * 11 * 13 * 17 * 23 * 29 * 37 *
/// 41 * 53 * 83. The tables are checked against it when they are built.
constexpr std::uint64_t roca_generator_order = 2454106387091158800u;
static_assert(roca_generator_order ==
                  std::uint64_t{16} * 81 * 25 * 7 * 11 * 13 * 17 * 23 * 29 * 37 * 41 * 53 * 83,
              "the order must equal the factorization in section 2.2.1 of the ROCA paper");

/// Fermat's method tests a^2 - n modulo these numbers before taking a square
/// root. Squares fill 12 of the 64 residues modulo 64, 16 of 63, 21 of 65,
/// and 6 of 11, so about 1 step in 120 needs the root.
constexpr std::uint32_t fermat_filter_64 = 64;
constexpr std::uint32_t fermat_filter_63 = 63;
constexpr std::uint32_t fermat_filter_65 = 65;
constexpr std::uint32_t fermat_filter_11 = 11;

/// The checks that audit_moduli runs after the duplicate check, in the order
/// of KeyCheck, which is the order of the findings it returns.
constexpr std::array<KeyCheck, 8> finding_order = {
    KeyCheck::small_factor, KeyCheck::not_proven_composite, KeyCheck::shared_prime, KeyCheck::close_primes,
    KeyCheck::p_minus_1,    KeyCheck::p_plus_1,             KeyCheck::ecm,          KeyCheck::roca_fingerprint};

const BigInteger big_one{1};
const BigInteger big_three{3};

// ### Messages ###

/// A count written with commas between groups of three digits, such as
/// "1,048,576", to match the way numbers appear in the rest of the messages.
std::string with_commas(std::uint64_t count) {
    std::string digits = std::to_string(count);
    for (std::size_t position = digits.size(); position > 3; position -= 3) {
        digits.insert(position - 3, 1, ',');
    }
    return digits;
}

[[noreturn]] void report_defect(const std::string& what) {
    throw InternalError("The key audit found a defect in the library: " + what + " Please report this as a bug.");
}

const std::string& number_format_advice() {
    static const std::string advice =
        "Write each modulus as decimal digits, or as 0x followed by hexadecimal digits, with nothing else on the "
        "line.";
    return advice;
}

/// The message for a byte that is not allowed. It gives the position and the
/// value of the byte in hexadecimal, never the byte itself, so that no part
/// of the input reaches the output.
std::string forbidden_byte_message(std::size_t position, unsigned char byte) {
    constexpr char hex_digits[] = "0123456789ABCDEF";
    std::string value = "0x";
    value += hex_digits[byte >> 4];
    value += hex_digits[byte & 0x0F];
    return "Byte " + std::to_string(position) + " of the line has the value " + value +
           ", which is not allowed in a modulus. " + number_format_advice();
}

std::string too_long_message() {
    return "The line is longer than " + with_commas(maximum_audit_line_length) +
           " bytes, the most the audit accepts. Put one modulus on each line.";
}

std::string too_large_message() {
    return "The modulus has more than " + with_commas(maximum_audit_modulus_bits) +
           " bits, the largest size the audit accepts.";
}

// ### Parsing ###

bool is_blank(char character) noexcept {
    return character == ' ' || character == '\t';
}

bool is_decimal_digit(char character) noexcept {
    return character >= '0' && character <= '9';
}

/// The value of each byte as a hexadecimal digit, or 16 for a byte that is
/// not one.
constexpr std::array<std::uint8_t, 256> make_hex_digit_table() {
    std::array<std::uint8_t, 256> table{};
    for (std::size_t byte = 0; byte < table.size(); ++byte) {
        table[byte] = 16;
    }
    for (std::uint8_t digit = 0; digit < 10; ++digit) {
        table[static_cast<std::size_t>('0' + digit)] = digit;
    }
    for (std::uint8_t digit = 0; digit < 6; ++digit) {
        table[static_cast<std::size_t>('a' + digit)] = static_cast<std::uint8_t>(10 + digit);
        table[static_cast<std::size_t>('A' + digit)] = static_cast<std::uint8_t>(10 + digit);
    }
    return table;
}

/// The digits of a modulus are random, so comparisons that sort them into
/// ranges are mispredicted about half of the time. On a 128 MiB file of
/// 2,048-bit moduli, read_moduli read hexadecimal at 136 MB per second with
/// comparisons and at 1,080 MB per second with this table, on the processor
/// described in key-audit.hpp.
constexpr std::array<std::uint8_t, 256> hex_digit_table = make_hex_digit_table();

/// The value of a hexadecimal digit, or 16 for any other byte.
unsigned hex_digit_value(char character) noexcept {
    return hex_digit_table[static_cast<unsigned char>(character)];
}

/// The number of bits of a value of 1 to 15.
std::size_t bits_of_digit(unsigned digit) noexcept {
    std::size_t bits = 0;
    while (digit != 0) {
        ++bits;
        digit >>= 1;
    }
    return bits;
}

/// Builds the value of hexadecimal digits that were already checked. The size
/// is checked from the digits before any memory is allocated for the value.
BigInteger value_of_hex_digits(std::string_view digits) {
    std::size_t first = 0;
    while (first < digits.size() && digits[first] == '0') {
        ++first;
    }
    const std::string_view significant = digits.substr(first);
    if (significant.empty()) {
        return BigInteger();
    }
    const std::size_t bits = 4 * (significant.size() - 1) + bits_of_digit(hex_digit_value(significant.front()));
    if (bits > maximum_audit_modulus_bits) {
        throw std::length_error(too_large_message());
    }
    // Each word takes 16 digits, counted from the end of the text.
    std::vector<std::uint64_t> words((significant.size() + hex_digits_per_word - 1) / hex_digits_per_word, 0);
    std::size_t end = significant.size();
    for (std::uint64_t& word : words) {
        const std::size_t begin = end >= hex_digits_per_word ? end - hex_digits_per_word : 0;
        for (std::size_t i = begin; i < end; ++i) {
            word = (word << 4) | hex_digit_value(significant[i]);
        }
        end = begin;
    }
    return BigInteger::from_words(std::move(words));
}

BigInteger value_of_decimal_digits(std::string_view digits) {
    try {
        return BigInteger::from_decimal(digits, maximum_audit_modulus_bits);
    } catch (const std::length_error&) {
        throw std::length_error(too_large_message());
    }
}

// ### ROCA Tables ###

/// For each prime p of the ROCA modulus: the order of 65537 modulo p, and
/// for each residue r modulo p the exponent t with 65537^t = r (mod p), or
/// -1 when no power of 65537 equals r.
struct RocaTables {
    std::array<std::uint32_t, roca_primes.size()> orders{};
    std::array<std::array<std::int32_t, roca_largest_prime>, roca_primes.size()> logarithms{};
};

RocaTables build_roca_tables() {
    RocaTables tables;
    std::uint64_t order_lcm = 1;
    for (std::size_t i = 0; i < roca_primes.size(); ++i) {
        const std::uint32_t p = roca_primes[i];
        tables.logarithms[i].fill(-1);
        const std::uint32_t generator = static_cast<std::uint32_t>(roca_generator % p);
        std::uint32_t power = 1;
        std::int32_t exponent = 0;
        do {
            tables.logarithms[i][power] = exponent;
            power = power * generator % p;
            ++exponent;
        } while (power != 1);
        tables.orders[i] = static_cast<std::uint32_t>(exponent);
        // The running least common multiple divides the final one, which
        // fits in 64 bits when the tables are right; a larger value stops
        // here instead of wrapping.
        const std::uint64_t step = tables.orders[i] / std::gcd(order_lcm, std::uint64_t{tables.orders[i]});
        if (order_lcm > roca_generator_order / step) {
            report_defect("the order of 65537 modulo the ROCA primes is larger than the published value.");
        }
        order_lcm *= step;
    }
    if (order_lcm != roca_generator_order) {
        report_defect("the order of 65537 modulo the ROCA primes does not match the published value.");
    }
    return tables;
}

const RocaTables& roca_tables() {
    // C++ builds a function-local static once, even with several threads.
    static const RocaTables tables = build_roca_tables();
    return tables;
}

/// value mod divisor, for a divisor below 2^32.
std::uint32_t remainder_by_small(const BigInteger& value, std::uint32_t divisor) noexcept {
    std::uint64_t remainder = 0;
    const std::vector<std::uint64_t>& words = value.words();
    for (std::size_t i = words.size(); i-- > 0;) {
        remainder = ((remainder << 32) | (words[i] >> 32)) % divisor;
        remainder = ((remainder << 32) | (words[i] & 0xFFFFFFFFu)) % divisor;
    }
    return static_cast<std::uint32_t>(remainder);
}

// ### Close Primes ###

/// True when the BigInteger is a perfect square; sets root to its square root.
bool is_square(const BigInteger& value, BigInteger& root) {
    root = integer_square_root(value);
    return root * root == value;
}

/// The squares modulo modulus, as a table of flags.
std::vector<bool> squares_modulo(std::uint32_t modulus) {
    std::vector<bool> squares(modulus, false);
    for (std::uint32_t x = 0; x < modulus; ++x) {
        squares[x * x % modulus] = true;
    }
    return squares;
}

/// Fermat's method from a0 = isqrt(n) + 1 for steps values of a.
std::optional<BigInteger> fermat_search(const BigInteger& n, const BigInteger& root, std::uint64_t steps) {
    static const std::vector<bool> squares_64 = squares_modulo(fermat_filter_64);
    static const std::vector<bool> squares_63 = squares_modulo(fermat_filter_63);
    static const std::vector<bool> squares_65 = squares_modulo(fermat_filter_65);
    static const std::vector<bool> squares_11 = squares_modulo(fermat_filter_11);

    const BigInteger start = root + 1;
    const BigInteger start_remainder = start * start - n;
    // a and a^2 - n are followed modulo each filter. From a to a + 1,
    // a^2 - n grows by 2a + 1.
    std::uint32_t a_64 = remainder_by_small(start, fermat_filter_64);
    std::uint32_t a_63 = remainder_by_small(start, fermat_filter_63);
    std::uint32_t a_65 = remainder_by_small(start, fermat_filter_65);
    std::uint32_t a_11 = remainder_by_small(start, fermat_filter_11);
    std::uint32_t r_64 = remainder_by_small(start_remainder, fermat_filter_64);
    std::uint32_t r_63 = remainder_by_small(start_remainder, fermat_filter_63);
    std::uint32_t r_65 = remainder_by_small(start_remainder, fermat_filter_65);
    std::uint32_t r_11 = remainder_by_small(start_remainder, fermat_filter_11);
    const BigInteger twice_start = start + start;
    BigInteger b;
    for (std::uint64_t t = 0; t < steps; ++t) {
        if (squares_64[r_64] && squares_63[r_63] && squares_65[r_65] && squares_11[r_11]) {
            const BigInteger offset{t};
            const BigInteger remainder = start_remainder + offset * (twice_start + offset);
            if (is_square(remainder, b)) {
                const BigInteger a = start + offset;
                const BigInteger d = a - b;
                if (d > big_one) {
                    if (!(n % d).is_zero()) {
                        report_defect("Fermat's method gave a number that does not divide n.");
                    }
                    return d;
                }
            }
        }
        r_64 = (r_64 + 2 * a_64 + 1) % fermat_filter_64;
        r_63 = (r_63 + 2 * a_63 + 1) % fermat_filter_63;
        r_65 = (r_65 + 2 * a_65 + 1) % fermat_filter_65;
        r_11 = (r_11 + 2 * a_11 + 1) % fermat_filter_11;
        a_64 = (a_64 + 1) % fermat_filter_64;
        a_63 = (a_63 + 1) % fermat_filter_63;
        a_65 = (a_65 + 1) % fermat_filter_65;
        a_11 = (a_11 + 1) % fermat_filter_11;
    }
    return std::nullopt;
}

/// The smaller factor (s - r) / 2 of n when s is p + q for a split n = p * q,
/// or no value.
std::optional<BigInteger> factor_from_sum(const BigInteger& n, const BigInteger& four_n, const BigInteger& sum) {
    const BigInteger square_sum = sum * sum;
    if (square_sum < four_n) {
        return std::nullopt;
    }
    BigInteger r;
    if (!is_square(square_sum - four_n, r) || r > sum) {
        return std::nullopt;
    }
    const BigInteger twice_d = sum - r;
    if (!twice_d.is_even()) {
        return std::nullopt;
    }
    const BigInteger d = twice_d >> 1;
    if (d <= big_one || !(n % d).is_zero()) {
        return std::nullopt;
    }
    return d;
}

/// A fingerprint of all k words of a value, which the exponent window uses
/// to look up stored powers. Each word, offset by a multiple of its
/// position, passes through the mixing function of SplitMix64 (Steele, Lea,
/// and Flood, "Fast Splittable Pseudorandom Number Generators", OOPSLA 2014),
/// and the results are added, so values that differ in any word almost
/// always get different fingerprints. The words are mixed independently of
/// each other, which lets the processor work on several at once. A low word
/// alone would not do: for n near a power of 2, such as 2^4097 - 1, most
/// powers of 2 modulo n have a low word of 0.
Word value_fingerprint(const Word* words, std::size_t count) noexcept {
    constexpr std::uint64_t golden_gamma = 0x9E3779B97F4A7C15u;
    std::uint64_t fingerprint = 0;
    std::uint64_t position_offset = golden_gamma;
    for (std::size_t i = 0; i < count; ++i) {
        std::uint64_t z = words[i] + position_offset;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
        fingerprint += z ^ (z >> 31);
        position_offset += golden_gamma;
    }
    return fingerprint;
}

/// One stored power of 2 for the exponent window: the fingerprint of 2^j in
/// Montgomery form, and j. It takes 16 bytes.
struct BabyStep {
    Word key;
    std::uint32_t exponent;
};

/// The exponent window: baby steps and giant steps for s = p + q with
/// 2^(n + 1 - s) = 1 (mod n), from isqrt(4n) up to isqrt(4n) + m^2.
/// candidate_checks counts the values of s passed to factor_from_sum, which
/// is at most m.
std::optional<BigInteger> exponent_window_search(const BigInteger& n, unsigned window_bits,
                                                 std::uint64_t& candidate_checks) {
    candidate_checks = 0;
    const Words& modulus_words = n.words();
    const std::size_t k = modulus_words.size();
    const detail::BigMontgomery montgomery(modulus_words.data(), k);
    const std::uint32_t step_count = std::uint32_t{1} << ((window_bits + 1) / 2);

    // ### Baby Steps ###
    // 2^j for j = 0 .. m - 1, by doubling. Values in Montgomery form are
    // compared directly, since the form maps each value to one form.
    std::vector<BabyStep> baby_steps;
    baby_steps.reserve(step_count);
    Words power = montgomery.one();
    for (std::uint32_t j = 0; j < step_count; ++j) {
        if (j != 0 && power == montgomery.one()) {
            // 2 has order j modulo n, so every giant step would match about
            // m / j stored powers, and the matches would not tell p + q apart.
            return std::nullopt;
        }
        baby_steps.push_back(BabyStep{value_fingerprint(power.data(), k), j});
        detail::add_modulo(montgomery, power.data(), power.data(), power.data());
    }
    std::sort(baby_steps.begin(), baby_steps.end(), [](const BabyStep& a, const BabyStep& b) {
        return a.key != b.key ? a.key < b.key : a.exponent < b.exponent;
    });

    // ### Giant Steps ###
    const BigInteger four_n = n << 2;
    const BigInteger low = integer_square_root(four_n);
    const BigInteger first_power = power_modulo(BigInteger(2), n + 1 - low, n);
    Words current = detail::to_montgomery(montgomery, first_power.words());
    // power holds 2^m in Montgomery form; the giant step multiplies by 2^-m.
    const Words plain_step = detail::from_montgomery(montgomery, power.data());
    const std::optional<Words> plain_inverse = detail::inverse_modulo(plain_step, modulus_words);
    if (!plain_inverse) {
        report_defect("a power of 2 has no inverse modulo an odd number.");
    }
    const Words inverse_step = detail::to_montgomery(montgomery, *plain_inverse);
    const BigInteger two{2};
    for (std::uint32_t i = 0; i < step_count; ++i) {
        const BabyStep probe{value_fingerprint(current.data(), k), 0};
        const auto range = std::equal_range(baby_steps.begin(), baby_steps.end(), probe,
                                            [](const BabyStep& a, const BabyStep& b) { return a.key < b.key; });
        for (auto match = range.first; match != range.second; ++match) {
            // A fingerprint can match by chance, so 2^j is rebuilt and
            // compared in full. The stored powers all differ, so at most one
            // of them equals the giant step, and the search checks at most m
            // candidates in all.
            const BigInteger plain_stored = power_modulo(two, BigInteger(match->exponent), n);
            if (detail::to_montgomery(montgomery, plain_stored.words()) != current) {
                continue;
            }
            ++candidate_checks;
            const std::uint64_t offset = std::uint64_t{i} * step_count + match->exponent;
            if (std::optional<BigInteger> d = factor_from_sum(n, four_n, low + offset)) {
                return d;
            }
            break;
        }
        montgomery.multiply(current.data(), inverse_step.data(), current.data());
    }
    return std::nullopt;
}

// ### Audit Steps ###

void check_option(bool valid, const std::string& message) {
    if (!valid) {
        throw std::invalid_argument(message);
    }
}

void check_search_bounds(const char* name, std::uint64_t b1, std::uint64_t b2) {
    const std::string bound = with_commas(maximum_search_bound);
    check_option(b1 >= 2 && b1 < maximum_search_bound,
                 std::string("KeyAuditOptions::") + name + "_b1 is outside its range. Use 0 to turn the method off, "
                 "or a bound from 2 to below " + bound + ".");
    check_option(b2 < maximum_search_bound, std::string("KeyAuditOptions::") + name +
                                                "_b2 is outside its range. Use a bound below " + bound + ".");
}

void check_options(const KeyAuditOptions& options) {
    check_option(options.small_factor_bound == 0 ||
                     (options.small_factor_bound >= 2 && options.small_factor_bound <= maximum_factor_bound),
                 "KeyAuditOptions::small_factor_bound is outside its range. Use 0 to turn the check off, or a bound "
                 "from 2 to " + with_commas(maximum_factor_bound) + ".");
    check_option(options.fermat_steps <= maximum_fermat_steps,
                 "KeyAuditOptions::fermat_steps is outside its range. Use a count from 0 to " +
                     with_commas(maximum_fermat_steps) + ".");
    check_option(options.exponent_window_bits <= maximum_exponent_window_bits,
                 "KeyAuditOptions::exponent_window_bits is outside its range. Use a count from 0 to " +
                     std::to_string(maximum_exponent_window_bits) + ".");
    if (options.p_minus_1_b1 != 0) {
        check_search_bounds("p_minus_1", options.p_minus_1_b1, options.p_minus_1_b2);
    }
    if (options.p_plus_1_b1 != 0) {
        check_search_bounds("p_plus_1", options.p_plus_1_b1, options.p_plus_1_b2);
        check_option(options.p_plus_1_seeds >= 1 && options.p_plus_1_seeds <= 10,
                     "KeyAuditOptions::p_plus_1_seeds is outside its range. Use a count from 1 to 10.");
    }
    if (options.ecm_b1 != 0) {
        check_search_bounds("ecm", options.ecm_b1, options.ecm_b2);
        check_option(options.ecm_curves >= 1,
                     "KeyAuditOptions::ecm_curves is 0. Use 1 or more curves, or set ecm_b1 to 0 to turn the "
                     "method off.");
        constexpr std::uint64_t sigma_limit = std::uint64_t{1} << 63;
        check_option(options.ecm_first_sigma >= 6 && options.ecm_first_sigma < sigma_limit - options.ecm_curves,
                     "KeyAuditOptions::ecm_first_sigma is outside its range. Use a value of 6 or more, with "
                     "ecm_first_sigma + ecm_curves below 2^63.");
    }
}

/// Checks the size limits shared by batch_gcd and audit_moduli.
void check_list_limits(const std::vector<BigInteger>& numbers, const char* function_name) {
    if (numbers.size() > maximum_audit_modulus_count) {
        throw std::length_error(std::string(function_name) + " was given " + with_commas(numbers.size()) +
                                " numbers, more than the limit of " + with_commas(maximum_audit_modulus_count) +
                                ". Split the list into smaller lists.");
    }
    std::uint64_t total_bits = 0;
    for (const BigInteger& number : numbers) {
        const std::size_t bits = number.bit_length();
        if (bits > maximum_audit_modulus_bits) {
            throw std::length_error(std::string(function_name) + " was given a number of more than " +
                                    with_commas(maximum_audit_modulus_bits) + " bits, the largest size it accepts.");
        }
        // Each term is at most 2^14 and there are at most 2^20, so the sum
        // cannot wrap.
        total_bits += bits;
    }
    if (total_bits > maximum_audit_total_bits) {
        throw std::length_error(std::string(function_name) + " was given numbers of " + with_commas(total_bits) +
                                " bits in all, more than the limit of " + with_commas(maximum_audit_total_bits) +
                                ". Split the list into smaller lists.");
    }
}

/// A finding with a factor that is checked to lie strictly between 1 and n
/// and to divide n.
KeyFinding finding_with_factor(KeyCheck check, const BigInteger& n, BigInteger factor) {
    if (factor <= big_one || factor >= n || !(n % factor).is_zero()) {
        report_defect(std::string("the check ") + key_check_name(check) +
                      " gave a factor that does not properly divide the modulus.");
    }
    KeyFinding finding;
    finding.check = check;
    finding.factor = std::move(factor);
    return finding;
}

KeyFinding finding_without_factor(KeyCheck check) {
    KeyFinding finding;
    finding.check = check;
    return finding;
}

void report_progress(const KeyAuditOptions& options, KeyCheck check, std::size_t done, std::size_t total) {
    if (options.progress) {
        options.progress(check, done, total);
    }
}

/// What the audit knows about one distinct modulus while it runs.
struct DistinctModulus {
    BigInteger value;
    std::vector<std::size_t> copies; // Positions in the list, ascending.
    std::vector<KeyFinding> findings;
    bool has_factor = false;                       // A finding with a factor exists.
    bool proven_composite = false;                 // Step 2 found a prime below the modulus.
    std::optional<CofactorKind> untouched_kind;    // Step 2 found no prime; what it knows of the modulus.

    void add(KeyFinding finding) {
        has_factor = has_factor || finding.factor.has_value();
        findings.push_back(std::move(finding));
    }
};

// ### Coprime Parts Of Shared Answers ###

bool is_above_one(const Words& value) {
    return detail::compare(value, Words{1}) > 0;
}

/// a / b for a b that divides a.
Words exact_quotient(const Words& a, const Words& b) {
    detail::DivisionResult result = detail::divide(a, b);
    if (!result.remainder.empty()) {
        report_defect("a number that should divide another one does not.");
    }
    return std::move(result.quotient);
}

/// Sorts values and removes repeats and values of 1 or less.
void sort_without_repeats(std::vector<Words>& values) {
    values.erase(std::remove_if(values.begin(), values.end(), [](const Words& value) { return !is_above_one(value); }),
                 values.end());
    std::sort(values.begin(), values.end(),
              [](const Words& a, const Words& b) { return detail::compare(a, b) < 0; });
    values.erase(std::unique(values.begin(), values.end(),
                             [](const Words& a, const Words& b) { return detail::compare(a, b) == 0; }),
                 values.end());
}

/// Pairwise coprime numbers above 1 whose products give each of the values:
/// two numbers a and b with g = gcd(a, b) > 1 are replaced by g, a / g, and
/// b / g until no such pair is left. The product of all the numbers falls at
/// each step, so the loop ends. It is used only on the two parts, made of
/// the same primes, that one pair of numbers sharing those primes gives, so
/// the list stays short.
std::vector<Words> coprime_parts_of_few(std::vector<Words> parts) {
    sort_without_repeats(parts);
    for (bool split = true; split;) {
        split = false;
        for (std::size_t i = 0; i < parts.size() && !split; ++i) {
            for (std::size_t j = i + 1; j < parts.size() && !split; ++j) {
                Words common = detail::gcd(parts[i], parts[j]);
                if (!is_above_one(common)) {
                    continue;
                }
                Words first_rest = exact_quotient(parts[i], common);
                Words second_rest = exact_quotient(parts[j], common);
                parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(j));
                parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(i));
                parts.push_back(std::move(common));
                parts.push_back(std::move(first_rest));
                parts.push_back(std::move(second_rest));
                sort_without_repeats(parts);
                split = true;
            }
        }
    }
    return parts;
}

/// Splits value into the largest divisor made only of primes that divide
/// primes_of, and the rest, which has none of those primes.
std::pair<Words, Words> split_by_primes_of(const Words& value, const Words& primes_of) {
    Words part{1};
    Words rest = value;
    for (Words common = detail::gcd(rest, primes_of); is_above_one(common); common = detail::gcd(rest, common)) {
        part = detail::multiply(part, common);
        rest = exact_quotient(rest, common);
    }
    return {std::move(part), std::move(rest)};
}

/// Lists below this many pairs are compared directly with gcd, which costs
/// less than a batch for so few numbers.
constexpr std::size_t direct_pair_limit = 16;

/// Adds to pairs every (x, y) from the positions in xs and ys for which
/// gcd(left[x], right[y]) > 1. The left values must be pairwise coprime, and
/// so must the right values. Then the batch answer of a left value over
/// both lists is its greatest common divisor with the product of the right
/// values, and the other way round, so one batch shows which values have a
/// partner on the other side. The side with more such values is cut in
/// half until a side has one value left, which then pairs with every value
/// left on the other side. Two coprime values cannot share the same prime,
/// so a value has at most one partner for each of its primes, and the work
/// grows with the number of pairs found, not with the square of the lists.
void find_pairs_between(const std::vector<Words>& left, const std::vector<std::size_t>& xs,
                        const std::vector<Words>& right, const std::vector<std::size_t>& ys,
                        std::vector<std::pair<std::size_t, std::size_t>>& pairs) {
    if (xs.empty() || ys.empty()) {
        return;
    }
    // Written as a division so that the product cannot wrap with a 32-bit size_t.
    if (xs.size() <= direct_pair_limit / ys.size()) {
        for (const std::size_t x : xs) {
            for (const std::size_t y : ys) {
                if (is_above_one(detail::gcd(left[x], right[y]))) {
                    pairs.emplace_back(x, y);
                }
            }
        }
        return;
    }

    // ### Keep The Values That Have A Partner ###
    std::vector<Words> values;
    values.reserve(xs.size() + ys.size());
    for (const std::size_t x : xs) {
        values.push_back(left[x]);
    }
    for (const std::size_t y : ys) {
        values.push_back(right[y]);
    }
    const std::vector<Words> answers = detail::batch_gcd_words(values);
    values.clear();
    values.shrink_to_fit();
    std::vector<std::size_t> paired_xs;
    std::vector<std::size_t> paired_ys;
    for (std::size_t i = 0; i < xs.size(); ++i) {
        if (is_above_one(answers[i])) {
            paired_xs.push_back(xs[i]);
        }
    }
    for (std::size_t i = 0; i < ys.size(); ++i) {
        if (is_above_one(answers[xs.size() + i])) {
            paired_ys.push_back(ys[i]);
        }
    }
    if (paired_xs.empty() || paired_ys.empty()) {
        if (paired_xs.size() != paired_ys.size()) {
            report_defect("a value has a partner on the other side, but no value there has one.");
        }
        return;
    }

    // ### Pair Or Cut In Half ###
    if (paired_xs.size() == 1 || paired_ys.size() == 1) {
        for (const std::size_t x : paired_xs) {
            for (const std::size_t y : paired_ys) {
                pairs.emplace_back(x, y);
            }
        }
        return;
    }
    if (paired_xs.size() >= paired_ys.size()) {
        const auto middle = paired_xs.begin() + static_cast<std::ptrdiff_t>(paired_xs.size() / 2);
        find_pairs_between(left, std::vector<std::size_t>(paired_xs.begin(), middle), right, paired_ys, pairs);
        find_pairs_between(left, std::vector<std::size_t>(middle, paired_xs.end()), right, paired_ys, pairs);
    } else {
        const auto middle = paired_ys.begin() + static_cast<std::ptrdiff_t>(paired_ys.size() / 2);
        find_pairs_between(left, paired_xs, right, std::vector<std::size_t>(paired_ys.begin(), middle), pairs);
        find_pairs_between(left, paired_xs, right, std::vector<std::size_t>(middle, paired_ys.end()), pairs);
    }
}

/// One number of a coprime base: it is above 1 and coprime to every other
/// part, and owners lists, in ascending order, the positions of the values
/// that it divides. Each value is a product of powers of the parts that it
/// owns, so a value shares a prime with a part exactly when it owns it.
struct CoprimePart {
    Words value;
    std::vector<std::size_t> owners;
};

/// The coprime base of the values of two coprime bases. Parts that share a
/// prime with no part of the other base stay as they are. For each pair x, y
/// that shares a prime, g = gcd(x, y) holds exactly the primes they share;
/// the parts of x and of y made of those primes are split with
/// coprime_parts_of_few, and what is left of x and of y stays as a part of
/// its own. The g of different pairs are coprime, because the parts within
/// each base are.
std::vector<CoprimePart> merge_coprime_parts(std::vector<CoprimePart> left, std::vector<CoprimePart> right) {
    std::vector<Words> left_values;
    std::vector<Words> right_values;
    left_values.reserve(left.size());
    right_values.reserve(right.size());
    for (const CoprimePart& part : left) {
        left_values.push_back(part.value);
    }
    for (const CoprimePart& part : right) {
        right_values.push_back(part.value);
    }
    std::vector<std::size_t> xs(left.size());
    std::vector<std::size_t> ys(right.size());
    std::iota(xs.begin(), xs.end(), std::size_t{0});
    std::iota(ys.begin(), ys.end(), std::size_t{0});
    std::vector<std::pair<std::size_t, std::size_t>> pairs;
    find_pairs_between(left_values, xs, right_values, ys, pairs);

    std::vector<CoprimePart> merged;
    merged.reserve(left.size() + right.size() + 2 * pairs.size());
    std::vector<bool> left_paired(left.size(), false);
    std::vector<bool> right_paired(right.size(), false);
    for (const auto& [x, y] : pairs) {
        const Words common = detail::gcd(left_values[x], right_values[y]);
        auto [left_part, left_rest] = split_by_primes_of(left_values[x], common);
        auto [right_part, right_rest] = split_by_primes_of(right_values[y], common);
        left_values[x] = std::move(left_rest);
        right_values[y] = std::move(right_rest);
        left_paired[x] = true;
        right_paired[y] = true;
        std::vector<std::size_t> owners;
        owners.reserve(left[x].owners.size() + right[y].owners.size());
        std::set_union(left[x].owners.begin(), left[x].owners.end(), right[y].owners.begin(), right[y].owners.end(),
                       std::back_inserter(owners));
        for (Words& piece : coprime_parts_of_few({std::move(left_part), std::move(right_part)})) {
            merged.push_back(CoprimePart{std::move(piece), owners});
        }
    }
    const auto keep_rest = [&merged](std::vector<CoprimePart>& parts, std::vector<Words>& rests,
                                     const std::vector<bool>& paired) {
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (!paired[i]) {
                merged.push_back(std::move(parts[i]));
            } else if (is_above_one(rests[i])) {
                merged.push_back(CoprimePart{std::move(rests[i]), std::move(parts[i].owners)});
            }
        }
    };
    keep_rest(left, left_values, left_paired);
    keep_rest(right, right_values, right_paired);
    return merged;
}

/// A coprime base of values[first] to values[last - 1], which must be above
/// 1, built by merging the bases of the two halves.
std::vector<CoprimePart> coprime_parts(const std::vector<Words>& values, std::size_t first, std::size_t last) {
    if (last - first == 1) {
        return {CoprimePart{values[first], {first}}};
    }
    const std::size_t middle = first + (last - first) / 2;
    return merge_coprime_parts(coprime_parts(values, first, middle), coprime_parts(values, middle, last));
}

// ### Shared Primes ###

/// Related positions for one finding: at most maximum_audit_related_moduli,
/// and a flag for more.
struct RelatedList {
    std::vector<std::size_t> positions;
    bool more = false;

    /// Adds the copies of one distinct modulus. Returns false once the list
    /// is full and another position was left out.
    bool add_copies(const std::vector<std::size_t>& copies) {
        for (const std::size_t copy : copies) {
            if (positions.size() == maximum_audit_related_moduli) {
                more = true;
                return false;
            }
            positions.push_back(copy);
        }
        return true;
    }
};

/// Step 4: shared primes, from batch greatest common divisors over the
/// distinct moduli.
void find_shared_primes(std::vector<DistinctModulus>& moduli, const KeyAuditOptions& options) {
    std::vector<Words> values;
    values.reserve(moduli.size());
    for (const DistinctModulus& modulus : moduli) {
        values.push_back(modulus.value.words());
    }
    const std::vector<Words> answers = detail::batch_gcd_words(values);
    values.clear();
    values.shrink_to_fit();
    report_progress(options, KeyCheck::shared_prime, moduli.size(), moduli.size());

    // ### Group The Weak Moduli By Their Answer ###
    // A prime shared by moduli i and j divides both answers, and a prime
    // that divides both answers divides both moduli, so i and j share a
    // prime exactly when their answers do.
    std::vector<std::size_t> weak;
    for (std::size_t i = 0; i < answers.size(); ++i) {
        if (is_above_one(answers[i])) {
            weak.push_back(i);
        }
    }
    if (weak.empty()) {
        return;
    }
    std::stable_sort(weak.begin(), weak.end(), [&answers](std::size_t a, std::size_t b) {
        return detail::compare(answers[a], answers[b]) < 0;
    });
    std::vector<std::vector<std::size_t>> classes; // Moduli with equal answers, in list order.
    std::vector<std::size_t> class_of(moduli.size(), 0);
    for (std::size_t position = 0; position < weak.size(); ++position) {
        if (position == 0 || detail::compare(answers[weak[position]], answers[weak[position - 1]]) != 0) {
            classes.emplace_back();
        }
        classes.back().push_back(weak[position]);
        class_of[weak[position]] = classes.size() - 1;
    }

    // ### Split The Answers That Share A Prime Into Coprime Parts ###
    // Usually each answer is one shared prime, the answers are coprime, and
    // one more batch over the distinct answers shows it. The answers that
    // share a prime with another one are split into a coprime base. Two
    // classes then share a prime exactly when they own a common part, and a
    // part below an answer is a factor of the moduli with that answer.
    std::vector<CoprimePart> parts;
    std::vector<std::vector<std::size_t>> parts_of_class(classes.size());
    if (classes.size() >= 2) {
        std::vector<Words> class_answers;
        class_answers.reserve(classes.size());
        for (const std::vector<std::size_t>& members : classes) {
            class_answers.push_back(answers[members.front()]);
        }
        const std::vector<Words> class_overlap = detail::batch_gcd_words(class_answers);
        std::vector<std::size_t> overlapping;
        std::vector<Words> overlapping_answers;
        for (std::size_t c = 0; c < classes.size(); ++c) {
            if (is_above_one(class_overlap[c])) {
                overlapping.push_back(c);
                overlapping_answers.push_back(std::move(class_answers[c]));
            }
        }
        if (!overlapping.empty()) {
            parts = coprime_parts(overlapping_answers, 0, overlapping_answers.size());
        }
        for (std::size_t p = 0; p < parts.size(); ++p) {
            for (std::size_t& owner : parts[p].owners) {
                owner = overlapping[owner];
                parts_of_class[owner].push_back(p);
            }
        }
    }

    // ### Record The Findings ###
    for (const std::size_t i : weak) {
        const std::size_t own_class = class_of[i];
        RelatedList related;
        bool room = true;
        for (const std::size_t j : classes[own_class]) {
            if (j != i && !related.add_copies(moduli[j].copies)) {
                room = false;
                break;
            }
        }
        // Each class visited adds at least one position, so this list stays
        // short.
        std::vector<std::size_t> visited_classes{own_class};
        for (std::size_t k = 0; room && k < parts_of_class[own_class].size(); ++k) {
            for (const std::size_t other_class : parts[parts_of_class[own_class][k]].owners) {
                if (std::find(visited_classes.begin(), visited_classes.end(), other_class) != visited_classes.end()) {
                    continue;
                }
                visited_classes.push_back(other_class);
                for (const std::size_t j : classes[other_class]) {
                    if (!related.add_copies(moduli[j].copies)) {
                        room = false;
                        break;
                    }
                }
                if (!room) {
                    break;
                }
            }
        }
        if (related.positions.empty()) {
            report_defect("a modulus that shares a prime has no partner in the list.");
        }

        const BigInteger answer = BigInteger::from_words(answers[i]);
        std::optional<BigInteger> factor;
        if (answer < moduli[i].value) {
            factor = answer;
        } else if (!parts_of_class[own_class].empty()) {
            // Each prime of the modulus is shared. Its smallest coprime part
            // is a factor when the modulus has another part or is a power of
            // this one.
            const Words* smallest = nullptr;
            for (const std::size_t p : parts_of_class[own_class]) {
                if (smallest == nullptr || detail::compare(parts[p].value, *smallest) < 0) {
                    smallest = &parts[p].value;
                }
            }
            if (detail::compare(*smallest, answers[i]) < 0) {
                factor = BigInteger::from_words(*smallest);
            }
        }
        KeyFinding finding = factor ? finding_with_factor(KeyCheck::shared_prime, moduli[i].value, std::move(*factor))
                                    : finding_without_factor(KeyCheck::shared_prime);
        std::sort(related.positions.begin(), related.positions.end());
        finding.related_moduli = std::move(related.positions);
        finding.more_related_moduli = related.more;
        moduli[i].add(std::move(finding));
    }
}

} // namespace

namespace detail {

/// The exponent window alone, for the tests, which also read the number of
/// candidate sums it checked. It is declared again in tests/test-key-audit.cpp
/// instead of in a header, since nothing else calls it; it is not exported.
std::optional<BigInteger> exponent_window_search_counted(const BigInteger& n, unsigned window_bits,
                                                         std::uint64_t& candidate_checks);

std::optional<BigInteger> exponent_window_search_counted(const BigInteger& n, unsigned window_bits,
                                                         std::uint64_t& candidate_checks) {
    return exponent_window_search(n, window_bits, candidate_checks);
}

} // namespace detail

// ### Reading Moduli ###

BigInteger parse_modulus(std::string_view text) {
    // ### Validate The Text ###
    if (text.size() > maximum_audit_line_length) {
        throw std::length_error(too_long_message());
    }
    std::size_t first = 0;
    std::size_t last = text.size();
    while (first < last && is_blank(text[first])) {
        ++first;
    }
    while (last > first && is_blank(text[last - 1])) {
        --last;
    }
    if (first == last) {
        throw InvalidNumberError("The line holds no number. " + number_format_advice());
    }
    const std::string_view body = text.substr(first, last - first);
    const bool hexadecimal = body.size() >= 2 && body[0] == '0' && (body[1] == 'x' || body[1] == 'X');
    const std::size_t digits_start = hexadecimal ? 2 : 0;
    for (std::size_t i = digits_start; i < body.size(); ++i) {
        const bool allowed = hexadecimal ? hex_digit_value(body[i]) < 16 : is_decimal_digit(body[i]);
        if (!allowed) {
            throw InvalidNumberError(forbidden_byte_message(first + i + 1, static_cast<unsigned char>(body[i])));
        }
    }
    if (body.size() == digits_start) {
        throw InvalidNumberError("The line holds 0x with no hexadecimal digits after it. " + number_format_advice());
    }

    // ### Build The Value ###
    BigInteger value = hexadecimal ? value_of_hex_digits(body.substr(2)) : value_of_decimal_digits(body);
    if (value < big_three) {
        throw InvalidNumberError("The value is below 3, so it cannot be a public modulus.");
    }
    return value;
}

ModulusList read_moduli(std::string_view text) {
    ModulusList result;
    const auto add_error = [&result](std::size_t line_number, const std::string& message) {
        ++result.error_count;
        if (result.errors.size() < maximum_audit_stored_errors) {
            result.errors.push_back(ModulusInputError{line_number, "line " + std::to_string(line_number) + ": " +
                                                                       message});
        }
    };

    std::size_t line_number = 0;
    std::size_t start = 0;
    while (start < text.size()) {
        // ### Cut One Line ###
        const std::size_t end = text.find('\n', start);
        const std::size_t line_end = end == std::string_view::npos ? text.size() : end;
        std::string_view line = text.substr(start, line_end - start);
        start = end == std::string_view::npos ? text.size() : end + 1;
        ++line_number;
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }

        // ### Skip Blank And Comment Lines ###
        if (line.size() > maximum_audit_line_length) {
            add_error(line_number, too_long_message());
            continue;
        }
        std::size_t first = 0;
        while (first < line.size() && is_blank(line[first])) {
            ++first;
        }
        if (first == line.size() || line[first] == '#') {
            continue;
        }

        // ### Read The Modulus ###
        if (result.moduli.size() == maximum_audit_modulus_count) {
            add_error(line_number, "the input has more than " + with_commas(maximum_audit_modulus_count) +
                                       " moduli; split it into smaller files");
            break;
        }
        try {
            result.moduli.push_back(ModulusLine{line_number, parse_modulus(line)});
        } catch (const std::length_error& error) {
            add_error(line_number, error.what());
        } catch (const InvalidNumberError& error) {
            add_error(line_number, error.what());
        }
    }
    return result;
}

// ### Single Checks ###

std::vector<BigInteger> batch_gcd(const std::vector<BigInteger>& numbers) {
    // ### Validate Inputs ###
    check_list_limits(numbers, "batch_gcd");
    for (const BigInteger& number : numbers) {
        if (number.is_zero()) {
            throw std::invalid_argument("A number given to batch_gcd is 0. Give numbers of 1 or more.");
        }
    }

    // ### Compute And Check ###
    std::vector<Words> values;
    values.reserve(numbers.size());
    for (const BigInteger& number : numbers) {
        values.push_back(number.words());
    }
    std::vector<Words> answers = detail::batch_gcd_words(values);
    std::vector<BigInteger> result;
    result.reserve(answers.size());
    for (std::size_t i = 0; i < answers.size(); ++i) {
        BigInteger answer = BigInteger::from_words(std::move(answers[i]));
        if (answer.is_zero() || !(numbers[i] % answer).is_zero()) {
            report_defect("a batch greatest common divisor does not divide its number.");
        }
        result.push_back(std::move(answer));
    }
    return result;
}

bool has_roca_fingerprint(const BigInteger& modulus) {
    if (modulus.is_zero()) {
        throw std::invalid_argument("The modulus given to has_roca_fingerprint is 0. Give a modulus of 1 or more.");
    }
    const RocaTables& tables = roca_tables();
    if (modulus < big_three) {
        return false;
    }
    std::array<std::uint32_t, roca_primes.size()> exponents{};
    for (std::size_t i = 0; i < roca_primes.size(); ++i) {
        const std::uint32_t residue = remainder_by_small(modulus, roca_primes[i]);
        if (residue == 0) {
            return false;
        }
        const std::int32_t logarithm = tables.logarithms[i][residue];
        if (logarithm < 0) {
            return false;
        }
        exponents[i] = static_cast<std::uint32_t>(logarithm);
    }
    // One exponent t with t = exponents[i] modulo orders[i] for every i
    // exists exactly when each pair agrees modulo the gcd of their orders.
    for (std::size_t i = 0; i < roca_primes.size(); ++i) {
        for (std::size_t j = i + 1; j < roca_primes.size(); ++j) {
            const std::uint32_t common = std::gcd(tables.orders[i], tables.orders[j]);
            if (exponents[i] % common != exponents[j] % common) {
                return false;
            }
        }
    }
    return true;
}

std::optional<BigInteger> find_close_prime_factor(const BigInteger& n, std::uint64_t fermat_steps,
                                                  unsigned exponent_window_bits) {
    // ### Validate Inputs ###
    if (n < big_three || n.is_even()) {
        throw std::invalid_argument("The number given to find_close_prime_factor must be odd and at least 3.");
    }
    if (n.bit_length() > maximum_audit_modulus_bits) {
        throw std::length_error("The number given to find_close_prime_factor has more than " +
                                with_commas(maximum_audit_modulus_bits) + " bits, the largest size it accepts.");
    }
    if (fermat_steps > maximum_fermat_steps) {
        throw std::invalid_argument("The Fermat step count given to find_close_prime_factor must be from 0 to " +
                                    with_commas(maximum_fermat_steps) + ".");
    }
    if (exponent_window_bits > maximum_exponent_window_bits) {
        throw std::invalid_argument("The exponent window given to find_close_prime_factor must be from 0 to " +
                                    std::to_string(maximum_exponent_window_bits) + " bits.");
    }
    if (fermat_steps == 0 && exponent_window_bits == 0) {
        return std::nullopt;
    }

    // ### Perfect Square ###
    BigInteger root;
    if (is_square(n, root)) {
        return root;
    }

    // ### Fermat's Method, Then The Exponent Window ###
    std::optional<BigInteger> factor;
    if (fermat_steps != 0) {
        factor = fermat_search(n, root, fermat_steps);
    }
    if (!factor && exponent_window_bits != 0) {
        std::uint64_t candidate_checks = 0;
        factor = exponent_window_search(n, exponent_window_bits, candidate_checks);
    }
    if (factor && (*factor <= big_one || *factor >= n || !(n % *factor).is_zero())) {
        report_defect("the search for close primes gave a number that does not properly divide n.");
    }
    return factor;
}

// ### Whole Audit ###

const char* key_check_name(KeyCheck check) noexcept {
    switch (check) {
    case KeyCheck::duplicate_modulus:
        return "duplicate_modulus";
    case KeyCheck::small_factor:
        return "small_factor";
    case KeyCheck::not_proven_composite:
        return "not_proven_composite";
    case KeyCheck::shared_prime:
        return "shared_prime";
    case KeyCheck::close_primes:
        return "close_primes";
    case KeyCheck::p_minus_1:
        return "p_minus_1";
    case KeyCheck::p_plus_1:
        return "p_plus_1";
    case KeyCheck::ecm:
        return "ecm";
    case KeyCheck::roca_fingerprint:
        return "roca_fingerprint";
    }
    return "unknown";
}

std::vector<ModulusAudit> audit_moduli(const std::vector<BigInteger>& moduli, const KeyAuditOptions& options) {
    // ### Validate Inputs ###
    check_options(options);
    check_list_limits(moduli, "audit_moduli");
    for (const BigInteger& modulus : moduli) {
        if (modulus < big_three) {
            throw std::invalid_argument("A modulus given to audit_moduli is below 3. Give moduli of 3 or more.");
        }
    }

    // ### Step 1: Duplicate Moduli ###
    std::vector<std::size_t> by_value(moduli.size());
    std::iota(by_value.begin(), by_value.end(), std::size_t{0});
    std::stable_sort(by_value.begin(), by_value.end(),
                     [&moduli](std::size_t a, std::size_t b) { return moduli[a] < moduli[b]; });
    std::vector<DistinctModulus> distinct;
    std::vector<std::size_t> distinct_of(moduli.size(), 0);
    for (std::size_t position = 0; position < by_value.size(); ++position) {
        const std::size_t index = by_value[position];
        if (position == 0 || moduli[index] != moduli[by_value[position - 1]]) {
            distinct.emplace_back();
            distinct.back().value = moduli[index];
        }
        distinct.back().copies.push_back(index);
    }
    // List the distinct moduli in the order of their first copies.
    std::sort(distinct.begin(), distinct.end(), [](const DistinctModulus& a, const DistinctModulus& b) {
        return a.copies.front() < b.copies.front();
    });
    for (std::size_t d = 0; d < distinct.size(); ++d) {
        for (const std::size_t index : distinct[d].copies) {
            distinct_of[index] = d;
        }
    }
    const std::size_t total = distinct.size();
    report_progress(options, KeyCheck::duplicate_modulus, total, total);

    // ### Step 2: Small Factors ###
    if (options.small_factor_bound != 0) {
        for (std::size_t d = 0; d < total; ++d) {
            DistinctModulus& modulus = distinct[d];
            const BoundedFactorization found = factor_with_bound(modulus.value, options.small_factor_bound);
            if (!found.factors.empty() && BigInteger(found.factors.front().prime) < modulus.value) {
                modulus.proven_composite = true;
                modulus.add(finding_with_factor(KeyCheck::small_factor, modulus.value,
                                                BigInteger(found.factors.front().prime)));
            } else if (found.factors.empty()) {
                modulus.untouched_kind = found.cofactor_kind;
            }
            report_progress(options, KeyCheck::small_factor, d + 1, total);
        }
    }

    // ### Step 3: Moduli Not Proven Composite ###
    if (options.primality_check) {
        for (std::size_t d = 0; d < total; ++d) {
            DistinctModulus& modulus = distinct[d];
            bool flagged = false;
            if (modulus.value.is_even() || modulus.proven_composite) {
                flagged = false;
            } else if (const std::optional<std::uint64_t> small = modulus.value.to_uint64()) {
                flagged = is_prime(*small);
            } else if (modulus.value.bit_length() <= maximum_tested_cofactor_bits) {
                // factor_with_bound already ran the base-2 test on a modulus
                // in which it found no prime: unknown means that it passed.
                flagged = modulus.untouched_kind ? *modulus.untouched_kind == CofactorKind::unknown
                                                 : detail::passes_strong_test_to_base_2(modulus.value.words());
            }
            if (flagged) {
                modulus.add(finding_without_factor(KeyCheck::not_proven_composite));
            }
            report_progress(options, KeyCheck::not_proven_composite, d + 1, total);
        }
    }

    // ### Step 4: Shared Primes ###
    if (options.shared_prime_check && total >= 2) {
        find_shared_primes(distinct, options);
    }

    // ### Step 5: ROCA Fingerprint ###
    if (options.roca_check) {
        for (std::size_t d = 0; d < total; ++d) {
            DistinctModulus& modulus = distinct[d];
            if (modulus.value.bit_length() >= roca_minimum_modulus_bits && has_roca_fingerprint(modulus.value)) {
                modulus.add(finding_without_factor(KeyCheck::roca_fingerprint));
            }
            report_progress(options, KeyCheck::roca_fingerprint, d + 1, total);
        }
    }

    // ### Step 6: Close Primes ###
    if (options.fermat_steps != 0 || options.exponent_window_bits != 0) {
        for (std::size_t d = 0; d < total; ++d) {
            DistinctModulus& modulus = distinct[d];
            if (!modulus.value.is_even()) {
                if (std::optional<BigInteger> factor =
                        find_close_prime_factor(modulus.value, options.fermat_steps, options.exponent_window_bits)) {
                    modulus.add(finding_with_factor(KeyCheck::close_primes, modulus.value, std::move(*factor)));
                }
            }
            report_progress(options, KeyCheck::close_primes, d + 1, total);
        }
    }

    // ### Step 7: Searches For Smooth Group Orders ###
    const auto run_search = [&distinct, &options, total](KeyCheck check, auto&& search) {
        for (std::size_t d = 0; d < total; ++d) {
            DistinctModulus& modulus = distinct[d];
            if (!modulus.value.is_even() && !modulus.has_factor) {
                if (std::optional<BigInteger> factor = search(modulus.value)) {
                    modulus.add(finding_with_factor(check, modulus.value, std::move(*factor)));
                }
            }
            report_progress(options, check, d + 1, total);
        }
    };
    if (options.p_minus_1_b1 != 0) {
        run_search(KeyCheck::p_minus_1, [&options](const BigInteger& n) {
            return find_factor_p_minus_1(n, options.p_minus_1_b1, options.p_minus_1_b2);
        });
    }
    if (options.p_plus_1_b1 != 0) {
        run_search(KeyCheck::p_plus_1, [&options](const BigInteger& n) {
            return find_factor_p_plus_1(n, options.p_plus_1_b1, options.p_plus_1_b2, options.p_plus_1_seeds);
        });
    }
    if (options.ecm_b1 != 0) {
        run_search(KeyCheck::ecm, [&options](const BigInteger& n) {
            return find_factor_ecm(n, options.ecm_b1, options.ecm_b2, options.ecm_curves, options.ecm_first_sigma);
        });
    }

    // ### Give Each Copy Its Findings ###
    std::vector<ModulusAudit> result(moduli.size());
    for (std::size_t index = 0; index < moduli.size(); ++index) {
        const DistinctModulus& modulus = distinct[distinct_of[index]];
        ModulusAudit& audit = result[index];
        audit.index = index;
        if (modulus.copies.size() > 1) {
            // The copies are in ascending order, so the list holds the first
            // copies other than this one.
            KeyFinding duplicate = finding_without_factor(KeyCheck::duplicate_modulus);
            for (const std::size_t other : modulus.copies) {
                if (other == index) {
                    continue;
                }
                if (duplicate.related_moduli.size() == maximum_audit_related_moduli) {
                    duplicate.more_related_moduli = true;
                    break;
                }
                duplicate.related_moduli.push_back(other);
            }
            audit.findings.push_back(std::move(duplicate));
        }
        // The steps ran in a different order from KeyCheck, so the findings
        // are copied check by check.
        for (const KeyCheck check : finding_order) {
            for (const KeyFinding& finding : modulus.findings) {
                if (finding.check == check) {
                    audit.findings.push_back(finding);
                }
            }
        }
    }
    return result;
}

std::vector<ModulusAudit> audit_moduli(const std::vector<BigInteger>& moduli) {
    return audit_moduli(moduli, KeyAuditOptions{});
}

} // namespace prime_capacitor
