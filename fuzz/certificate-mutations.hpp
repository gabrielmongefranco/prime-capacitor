/*
This file is part of Prime Capacitor
certificate-mutations.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Changed copies of a certificate, and the checks that every verdict
         of the certificate checker must pass whatever its input. The fuzz
         target of the certificate checker and the long tier of
         tests/test-primality-certificate.cpp both use them.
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

#ifndef PRIME_CAPACITOR_CERTIFICATE_MUTATIONS_HPP
#define PRIME_CAPACITOR_CERTIFICATE_MUTATIONS_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

namespace certificate_mutations {

// ### Configuration ###

/// The fuzz target ignores longer inputs. A certificate of this size has
/// about 4,000 digits in all, so any step that reaches the point arithmetic
/// has a number below about 3,000 bits and is checked in well under a second.
inline constexpr std::size_t maximum_input_bytes = 4096;

/// A number that a certificate proves is compared with is_prime when it has
/// at most this many bits, which keeps each comparison quick.
inline constexpr std::size_t maximum_compared_bits = 512;

/// Each changed copy gets from 1 to this many changes.
inline constexpr std::uint64_t maximum_changes = 3;

// ### Pseudo-Random Numbers ###

/// The SplitMix64 generator: returns the next value and advances the state.
/// It uses only 64-bit arithmetic that wraps, so one seed gives the same
/// sequence everywhere.
inline std::uint64_t next_random(std::uint64_t& state) noexcept {
    state += 0x9E3779B97F4A7C15u;
    std::uint64_t mixed = state;
    mixed = (mixed ^ (mixed >> 30)) * 0xBF58476D1CE4E5B9u;
    mixed = (mixed ^ (mixed >> 27)) * 0x94D049BB133111EBu;
    return mixed ^ (mixed >> 31);
}

/// A value below bound, which must not be 0.
inline std::size_t random_below(std::uint64_t& state, std::size_t bound) noexcept {
    return static_cast<std::size_t>(next_random(state) % std::uint64_t{bound});
}

// ### Changed Copies ###

/// Splits text after each line feed. A final piece without a line feed is
/// kept as a line too.
inline std::vector<std::string> split_lines(std::string_view text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t line_feed = text.find('\n', start);
        const std::size_t end = line_feed == std::string_view::npos ? text.size() : line_feed + 1;
        lines.emplace_back(text.substr(start, end - start));
        start = end;
    }
    return lines;
}

inline std::string join_lines(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += line;
    }
    return text;
}

/// The positions of the decimal digits in text.
inline std::vector<std::size_t> digit_positions(const std::string& text) {
    std::vector<std::size_t> positions;
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] >= '0' && text[index] <= '9') {
            positions.push_back(index);
        }
    }
    return positions;
}

/// Applies one random change to text: a byte replaced by any byte, a digit
/// replaced by another digit, a line deleted, duplicated or swapped with
/// another, the text cut short, a byte inserted, a number copied from one
/// line to another, or a number increased by 1.
inline void apply_one_change(std::string& text, std::uint64_t& state) {
    if (text.empty()) {
        text.push_back(static_cast<char>(next_random(state)));
        return;
    }
    switch (next_random(state) % 9) {
    case 0:
        text[random_below(state, text.size())] = static_cast<char>(next_random(state));
        return;
    case 1: {
        const std::vector<std::size_t> digits = digit_positions(text);
        if (!digits.empty()) {
            const std::size_t position = digits[random_below(state, digits.size())];
            text[position] = static_cast<char>('0' + random_below(state, 10));
        }
        return;
    }
    case 2:
    case 3:
    case 4: {
        std::vector<std::string> lines = split_lines(text);
        const std::size_t first = random_below(state, lines.size());
        const std::size_t second = random_below(state, lines.size());
        const std::uint64_t kind = next_random(state) % 3;
        if (kind == 0) {
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(first));
        } else if (kind == 1) {
            const std::string copy = lines[first];
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(first), copy);
        } else {
            std::swap(lines[first], lines[second]);
        }
        text = join_lines(lines);
        return;
    }
    case 5:
        text.resize(random_below(state, text.size()));
        return;
    case 6:
        text.insert(random_below(state, text.size() + 1), 1, static_cast<char>(next_random(state)));
        return;
    case 7: {
        // A number of one line replaces the number of another line, which
        // keeps the text in the grammar but breaks or joins links.
        std::vector<std::string> lines = split_lines(text);
        const std::size_t from = random_below(state, lines.size());
        const std::size_t to = random_below(state, lines.size());
        const std::size_t from_space = lines[from].find(' ');
        const std::size_t to_space = lines[to].find(' ');
        if (from_space != std::string::npos && to_space != std::string::npos) {
            const std::string number = lines[from].substr(from_space + 1);
            lines[to] = lines[to].substr(0, to_space + 1) + number;
            text = join_lines(lines);
        }
        return;
    }
    default: {
        // Adds 1 to the digits that end at a random digit.
        const std::vector<std::size_t> digits = digit_positions(text);
        if (digits.empty()) {
            return;
        }
        std::size_t position = digits[random_below(state, digits.size())];
        for (;;) {
            if (text[position] != '9') {
                ++text[position];
                return;
            }
            text[position] = '0';
            if (position == 0 || text[position - 1] < '0' || text[position - 1] > '9') {
                text.insert(position, 1, '1');
                return;
            }
            --position;
        }
    }
    }
}

/// A changed copy of base with 1 to maximum_changes random changes.
inline std::string changed_copy(std::string_view base, std::uint64_t& state) {
    std::string text(base);
    const std::uint64_t change_count = 1 + next_random(state) % maximum_changes;
    for (std::uint64_t count = 0; count < change_count; ++count) {
        apply_one_change(text, state);
    }
    return text;
}

// ### Checks Of One Verdict ###

/// What check_verdict keeps between inputs: the last number compared with
/// is_prime, so that the many changed copies that still prove the same number
/// cost one comparison, and the count of accepted inputs.
struct VerdictState {
    prime_capacitor::BigInteger compared_number;
    bool compared_known = false;
    bool compared_prime = false;
    std::uint64_t accepted_count = 0;
};

/// The number of lines of text, counting a final line without a line feed.
inline std::uint64_t line_count(std::string_view text) {
    std::uint64_t count = 0;
    for (const char character : text) {
        if (character == '\n') {
            ++count;
        }
    }
    if (!text.empty() && text.back() != '\n') {
        ++count;
    }
    return count;
}

/// Checks text with the certificate checker and returns a description of
/// the first rule that the verdict breaks, or an empty string when it breaks
/// none. The rules hold for every input: a rejection names a known problem
/// and a line of the text, an acceptance holds for the proven number with
/// both overloads and for no other number, and a proven number of at most
/// maximum_compared_bits bits is prime by is_prime.
inline std::string check_verdict(std::string_view text, VerdictState& state) {
    using prime_capacitor::CertificateProblem;
    const prime_capacitor::CertificateCheck check = prime_capacitor::check_primality_certificate(text);
    if (!check.valid) {
        const int problem = static_cast<int>(check.problem);
        if (problem < 1 || problem >= PC_CERTIFICATE_PROBLEM_COUNT) {
            return "A rejection has no known problem.";
        }
        if (check.line > line_count(text) + 1) {
            return "A rejection names a line after the end of the text.";
        }
        if (check.n.bit_length() != 0) {
            return "A rejection sets the proven number.";
        }
        return std::string();
    }
    if (check.problem != CertificateProblem::none || check.line != 0) {
        return "An acceptance names a problem or a line.";
    }
    if (check.n.bit_length() > prime_capacitor::maximum_certificate_bits) {
        return "An acceptance proves a number above the size limit.";
    }
    const prime_capacitor::CertificateCheck same = prime_capacitor::check_primality_certificate(text, check.n);
    if (!same.valid || same.n != check.n) {
        return "The overload with the proven number does not accept the certificate.";
    }
    const prime_capacitor::CertificateCheck other =
        prime_capacitor::check_primality_certificate(text, check.n.plus(1));
    if (other.valid || other.problem != CertificateProblem::wrong_number || other.line != 3) {
        return "The overload with another number does not reject the certificate with wrong_number on line 3.";
    }
    if (check.n.bit_length() <= maximum_compared_bits) {
        if (!state.compared_known || state.compared_number != check.n) {
            state.compared_number = check.n;
            state.compared_prime = prime_capacitor::is_prime(check.n);
            state.compared_known = true;
        }
        if (!state.compared_prime) {
            return "The checker accepted a certificate for a number that is_prime finds composite.";
        }
    }
    ++state.accepted_count;
    return std::string();
}

} // namespace certificate_mutations

#endif // PRIME_CAPACITOR_CERTIFICATE_MUTATIONS_HPP
