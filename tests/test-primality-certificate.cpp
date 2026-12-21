/*
This file is part of Prime Capacitor
test-primality-certificate.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-19
Summary: Tests of the certificate checker: its limits; the name and the
         message of every problem; the committed certificates in
         data/certificates, which it must accept, including the prover's
         certificates of 256, 512 and 1,024 bits, and the forged one, which
         it must reject; one hand-built certificate for each problem, with
         the expected problem and line; every single change to the committed
         certificates, which it must reject unless the changed value is
         interchangeable; the order in which the checks of different steps
         run; malformed text; the work limit; and small steps.
         The long tier adds more changed values and 200,000 changed copies
         of the example certificate.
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
#include <fstream>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

#include "../fuzz/certificate-mutations.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::CertificateCheck;
using prime_capacitor::CertificateProblem;

// ### Configuration ###

/// The seed of the random values that replace numbers in the tamper checks.
constexpr std::uint64_t tamper_seed = 0x7A3B1E5C0FFEE123u;

/// The seed of the changed copies of the example certificate in the long tier.
constexpr std::uint64_t changed_copy_seed = 0x5EEDCE27A11CE5u;

/// Random replacement values per number line: one in the quick tier, more in
/// the long tier.
const test_support::TierValue<int> random_values_per_number{1, 12};

/// Changed copies of the example certificate in the long tier.
constexpr std::uint64_t long_tier_changed_copies = 200000;

/// The longest time that a refusal of a 10 MB line or a 33 MiB text may take.
constexpr std::chrono::milliseconds quick_refusal_time{100};

/// The line numbers of data/certificates/example.txt.
constexpr std::uint64_t example_number_line = 3;
constexpr std::uint64_t example_comment_line = 7;
constexpr std::uint64_t example_ecpp_line = 8;
constexpr std::uint64_t example_n_line = 9;
constexpr std::uint64_t example_a_line = 10;
constexpr std::uint64_t example_b_line = 11;
constexpr std::uint64_t example_m_line = 12;
constexpr std::uint64_t example_q_line = 13;
constexpr std::uint64_t example_x_line = 14;
constexpr std::uint64_t example_y_line = 15;
constexpr std::uint64_t example_small_line = 16;
constexpr std::uint64_t example_small_n_line = 17;
constexpr std::uint64_t example_end_line = 18;

/// The number of the example certificate.
constexpr const char* example_number = "77482862946038708833";

/// The point q * P on the curve of the example: (m/q) times it is O, so the
/// checker must reject it with point_order_wrong on the m line.
constexpr const char* example_point_of_small_order_x = "32144684689369913200";
constexpr const char* example_point_of_small_order_y = "61763858004139507042";

/// A point on the curve y^2 = x^3 + a'x with a' = a + 5 for the a of the
/// example. That curve does not have the order m, so q * ((m/q) P) is not O,
/// and the checker must reject it with point_order_wrong on the q line.
constexpr const char* example_other_curve_a = "68229687828960331797";
constexpr const char* example_other_curve_x = "10030617429605439951";
constexpr const char* example_other_curve_y = "24697245912572475650";

/// A valid elliptic curve step with m = 2q, the smallest m that the format
/// allows for its q. The curve is y^2 = x^3 + ax, whose point (0, 0) has
/// order 2, and q is below 2^64, so a small step for q follows.
constexpr const char* double_cofactor_n = "25341104367971814977";
constexpr const char* double_cofactor_a = "11263564477279978186";
constexpr const char* double_cofactor_m = "25341104358299901386";
constexpr const char* double_cofactor_q = "12670552179149950693";
constexpr const char* double_cofactor_x = "24941014622601221127";
constexpr const char* double_cofactor_y = "3341866229916651270";

/// The line numbers of data/certificates/generated-mixed-01.txt: an elliptic
/// curve step, a Pocklington step, another elliptic curve step and a small
/// step.
constexpr std::uint64_t mixed_first_m_line = 12;
constexpr std::uint64_t mixed_first_x_line = 14;
constexpr std::uint64_t mixed_first_y_line = 15;
constexpr std::uint64_t mixed_second_a_line = 19;
constexpr std::uint64_t mixed_third_m_line = 24;
constexpr std::uint64_t mixed_third_x_line = 26;
constexpr std::uint64_t mixed_third_y_line = 27;

/// The points q * P for the points P of the first and the third step of
/// data/certificates/generated-mixed-01.txt. (m/q) times each is O, so each
/// fails an expensive check with point_order_wrong on the m line of its step.
constexpr const char* mixed_first_small_order_x = "257665931688003177706186617086";
constexpr const char* mixed_first_small_order_y = "443777004921783985293032067338";
constexpr const char* mixed_third_small_order_x = "967661185776583258949";
constexpr const char* mixed_third_small_order_y = "848351668646149662848";

/// The factors of the number of data/certificates/forged-composite.txt.
constexpr std::uint64_t forged_factor_small = 59617;
constexpr std::uint64_t forged_factor_large = 3940428556838161;

// ### Problems Seen ###

/// The problems that the checks below have seen, so that the program can
/// check that every problem has at least one case.
std::set<int>& seen_problems() {
    static std::set<int> problems;
    return problems;
}

std::string name_of(CertificateProblem problem) {
    return prime_capacitor::certificate_problem_name(problem);
}

/// Checks that the text is rejected with this problem on this line, by the
/// overload without a number and, when expected is given, by the overload
/// with it.
void expect_problem(const std::string& label, std::string_view text, CertificateProblem problem, std::uint64_t line,
                    const BigInteger* expected = nullptr) {
    const CertificateCheck check = expected == nullptr ? prime_capacitor::check_primality_certificate(text)
                                                       : prime_capacitor::check_primality_certificate(text, *expected);
    CHECK_AT(label, !check.valid);
    CHECK_EQUAL_AT(label, name_of(check.problem), name_of(problem));
    CHECK_EQUAL_AT(label, check.line, line);
    CHECK_AT(label, check.n.bit_length() == 0);
    seen_problems().insert(static_cast<int>(problem));
}

/// Checks that the text is accepted for the number written in decimal.
void expect_valid(const std::string& label, std::string_view text, const std::string& number) {
    const CertificateCheck check = prime_capacitor::check_primality_certificate(text);
    CHECK_AT(label, check.valid);
    CHECK_EQUAL_AT(label, name_of(check.problem), name_of(CertificateProblem::none));
    CHECK_EQUAL_AT(label, check.line, std::uint64_t{0});
    CHECK_EQUAL_AT(label, check.n.to_decimal(), number);
}

// ### Certificate Text ###

/// The lines of text, without their line feeds. text ends with a line feed.
std::vector<std::string> lines_of(std::string_view text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t line_feed = text.find('\n', start);
        if (line_feed == std::string_view::npos) {
            lines.emplace_back(text.substr(start));
            break;
        }
        lines.emplace_back(text.substr(start, line_feed - start));
        start = line_feed + 1;
    }
    return lines;
}

/// The text of these lines, each followed by a line feed.
std::string text_of(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += line;
        text += '\n';
    }
    return text;
}

/// text with its 1-based line replaced.
std::string with_line(std::string_view text, std::uint64_t line, const std::string& replacement) {
    std::vector<std::string> lines = lines_of(text);
    lines[static_cast<std::size_t>(line - 1)] = replacement;
    return text_of(lines);
}

/// text with its 1-based line removed.
std::string without_line(std::string_view text, std::uint64_t line) {
    std::vector<std::string> lines = lines_of(text);
    lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(line - 1));
    return text_of(lines);
}

/// text with a line inserted so that it becomes the 1-based line.
std::string with_inserted_line(std::string_view text, std::uint64_t line, const std::string& inserted) {
    std::vector<std::string> lines = lines_of(text);
    lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(line - 1), inserted);
    return text_of(lines);
}

/// A certificate made of the header for number and the given step lines.
std::string certificate_of(const std::string& number, const std::vector<std::string>& step_lines) {
    std::vector<std::string> lines = {"Prime Capacitor primality certificate", "version 1", "n " + number};
    lines.insert(lines.end(), step_lines.begin(), step_lines.end());
    lines.emplace_back("end");
    return text_of(lines);
}

/// A certificate with one small step for number.
std::string small_step_certificate(const std::string& number) {
    return certificate_of(number, {"step small", "n " + number});
}

// ### Certificates In The Repository ###

/// The committed certificates that the checker must accept.
std::vector<std::string> valid_certificate_names() {
    std::vector<std::string> names = {"example.txt"};
    const std::pair<const char*, int> groups[] = {{"ecpp", 20}, {"pocklington", 7}, {"mixed", 3}, {"small", 4}};
    for (const auto& [group, count] : groups) {
        for (int index = 1; index <= count; ++index) {
            const std::string number = (index < 10 ? "0" : "") + std::to_string(index);
            names.push_back(std::string("generated-") + group + "-" + number + ".txt");
        }
    }
    return names;
}

/// The bytes of a committed certificate, or an empty text after a failed
/// check when the file cannot be read.
std::string read_certificate(const std::string& name) {
    const std::string path = std::string(PRIME_CAPACITOR_TEST_DATA_DIRECTORY) + "/certificates/" + name;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        test_support::report_failure(path.c_str(), 0, "",
                                     "The certificate cannot be opened. Restore it from the repository, or run "
                                     "tools/generate-test-certificates.py to write it again.");
        return std::string();
    }
    std::ostringstream content;
    content << input.rdbuf();
    return content.str();
}

// ### Layout Of A Valid Certificate ###

/// One number line of a certificate. step is the index of its step, or -1
/// for the number line of the header.
struct NumberLine {
    std::uint64_t line = 0;
    int step = -1;
    char key = 'n';
    BigInteger value;
};

/// One step of a certificate: its kind, its header line, and the indexes of
/// its number lines in Layout::numbers.
struct StepLayout {
    std::string kind;
    std::uint64_t header_line = 0;
    std::uint64_t last_line = 0;
    std::vector<std::size_t> numbers;

    /// The value of the number line with this key.
    const BigInteger& value(const std::vector<NumberLine>& all, char key) const {
        for (const std::size_t index : numbers) {
            if (all[index].key == key) {
                return all[index].value;
            }
        }
        return all[numbers.front()].value;
    }
};

/// The structure of a certificate that the checker accepts.
struct Layout {
    std::vector<std::string> lines;
    std::vector<NumberLine> numbers;
    std::vector<StepLayout> steps;
    std::vector<std::uint64_t> comment_lines;
    std::uint64_t end_line = 0;
};

Layout layout_of(std::string_view text) {
    Layout layout;
    layout.lines = lines_of(text);
    for (std::size_t index = 0; index < layout.lines.size(); ++index) {
        const std::string& line = layout.lines[index];
        const std::uint64_t line_number = index + 1;
        if (line.rfind("step ", 0) == 0) {
            StepLayout step;
            step.kind = line.substr(5);
            step.header_line = line_number;
            step.last_line = line_number;
            layout.steps.push_back(step);
        } else if (!line.empty() && line[0] == '#') {
            layout.comment_lines.push_back(line_number);
        } else if (line == "end") {
            layout.end_line = line_number;
        } else if (line_number >= 3 && line.size() > 2) {
            NumberLine number;
            number.line = line_number;
            number.key = line[0];
            number.value = BigInteger::from_decimal(line.substr(2), 16388);
            if (line_number > 3) {
                number.step = static_cast<int>(layout.steps.size()) - 1;
                layout.steps.back().numbers.push_back(layout.numbers.size());
                layout.steps.back().last_line = line_number;
            }
            layout.numbers.push_back(number);
        }
    }
    return layout;
}

// ### Arithmetic For The Tamper Checks ###

/// A square root of value modulo the odd prime p, or no value when value is
/// not a square. Uses the method of Tonelli and Shanks with public
/// BigInteger arithmetic only.
std::optional<BigInteger> square_root_modulo(const BigInteger& value, const BigInteger& p) {
    const BigInteger reduced = value.modulo(p);
    if (reduced.is_zero()) {
        return reduced;
    }
    const BigInteger p_minus_1 = p.minus(1);
    const BigInteger half = p_minus_1.shifted_right(1);
    if (prime_capacitor::power_modulo(reduced, half, p) != BigInteger(1)) {
        return std::nullopt;
    }
    BigInteger odd_part = p_minus_1;
    std::uint64_t two_power = 0;
    while (odd_part.is_even()) {
        odd_part = odd_part.shifted_right(1);
        ++two_power;
    }
    BigInteger non_residue(2);
    while (prime_capacitor::power_modulo(non_residue, half, p) != p_minus_1) {
        non_residue = non_residue.plus(1);
    }
    std::uint64_t order_bits = two_power;
    BigInteger generator = prime_capacitor::power_modulo(non_residue, odd_part, p);
    BigInteger error = prime_capacitor::power_modulo(reduced, odd_part, p);
    BigInteger root = prime_capacitor::power_modulo(reduced, odd_part.plus(1).shifted_right(1), p);
    while (error != BigInteger(1)) {
        std::uint64_t steps = 0;
        BigInteger power = error;
        while (power != BigInteger(1)) {
            power = power.times(power).modulo(p);
            ++steps;
        }
        BigInteger factor = generator;
        for (std::uint64_t squaring = 0; squaring + steps + 1 < order_bits; ++squaring) {
            factor = factor.times(factor).modulo(p);
        }
        order_bits = steps;
        generator = factor.times(factor).modulo(p);
        error = error.times(generator).modulo(p);
        root = root.times(factor).modulo(p);
    }
    return root;
}

/// The roots other than x of X^3 + aX + (b - y^2) modulo the prime n, for
/// the point (x, y) on y^2 = x^3 + ax + b. Dividing by (X - x) leaves
/// X^2 + xX + (x^2 + a), whose roots are (-x +- sqrt(-3x^2 - 4a)) / 2.
std::vector<BigInteger> other_roots(const BigInteger& n, const BigInteger& a, const BigInteger& x) {
    std::vector<BigInteger> roots;
    const BigInteger subtracted = x.times(x).times(3).plus(a.times(4)).modulo(n);
    const BigInteger discriminant = n.minus(subtracted).modulo(n);
    const std::optional<BigInteger> root = square_root_modulo(discriminant, n);
    if (!root.has_value()) {
        return roots;
    }
    const std::optional<BigInteger> inverse_of_2 = prime_capacitor::inverse_modulo(BigInteger(2), n);
    const BigInteger minus_x = n.minus(x).modulo(n);
    for (const BigInteger& sign_root : {*root, n.minus(*root).modulo(n)}) {
        const BigInteger candidate = minus_x.plus(sign_root).times(*inverse_of_2).modulo(n);
        if (candidate != x &&
            std::find(roots.begin(), roots.end(), candidate) == roots.end()) {
            roots.push_back(candidate);
        }
    }
    return roots;
}

/// A random decimal number of digit_count digits, without a leading zero.
std::string random_digits(test_support::RandomGenerator& random, std::size_t digit_count) {
    std::string digits;
    for (std::size_t index = 0; index < digit_count; ++index) {
        const std::uint64_t lowest = index == 0 && digit_count > 1 ? 1 : 0;
        digits.push_back(static_cast<char>('0' + lowest + random.next_below(10 - lowest)));
    }
    return digits;
}

// ### Limits ###

void check_limits() {
    CHECK_EQUAL(prime_capacitor::maximum_certificate_bits, std::size_t{16384});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_line_length, std::size_t{5000});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_digits, std::size_t{4933});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_bytes, std::size_t{33554432});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_work, std::uint64_t{1} << 28);

    // The digit limit is the number of digits of the largest number of
    // maximum_certificate_bits bits.
    const BigInteger largest = BigInteger::power_of_two(prime_capacitor::maximum_certificate_bits).minus(1);
    CHECK_EQUAL(static_cast<std::uint64_t>(largest.to_decimal().size()),
                std::uint64_t{prime_capacitor::maximum_certificate_digits});

    // A line of the largest number fits within the line limit with its name.
    CHECK(prime_capacitor::maximum_certificate_digits + 2 <= prime_capacitor::maximum_certificate_line_length);
}

// ### Problem Names And Messages ###

/// True when text holds only lowercase letters, digits and underscores, and
/// starts with a letter.
bool is_lowercase_name(const std::string& text) {
    if (text.empty() || text[0] < 'a' || text[0] > 'z') {
        return false;
    }
    for (const char character : text) {
        const bool allowed = (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') ||
                             character == '_';
        if (!allowed) {
            return false;
        }
    }
    return true;
}

/// True when text is a sentence: several words, ending with a period.
bool is_sentence(const std::string& text) {
    return text.size() > 10 && text.back() == '.' && text.find(' ') != std::string::npos;
}

void check_problem_names_and_messages() {
    CHECK_EQUAL(PC_CERTIFICATE_PROBLEM_COUNT, 28);
    std::set<std::string> names;
    std::set<std::string> messages;
    for (int value = 0; value < PC_CERTIFICATE_PROBLEM_COUNT; ++value) {
        const std::string label = "problem " + std::to_string(value);
        const auto problem = static_cast<CertificateProblem>(value);
        const char* name = prime_capacitor::certificate_problem_name(problem);
        const char* message = prime_capacitor::certificate_problem_message(problem);
        CHECK_AT(label, name != nullptr && message != nullptr);
        if (name == nullptr || message == nullptr) {
            continue;
        }
        CHECK_AT(label, is_lowercase_name(name));
        CHECK_AT(label, std::string(name) != "unknown_problem");
        CHECK_AT(label, is_sentence(message));
        names.insert(name);
        messages.insert(message);

        // The C functions give the same text.
        const auto c_problem = static_cast<pc_certificate_problem>(value);
        CHECK_EQUAL_AT(label, std::string(pc_certificate_problem_name(c_problem)), std::string(name));
        CHECK_EQUAL_AT(label, std::string(pc_certificate_problem_message(c_problem)), std::string(message));
    }
    CHECK_EQUAL(static_cast<int>(names.size()), PC_CERTIFICATE_PROBLEM_COUNT);
    CHECK_EQUAL(static_cast<int>(messages.size()), PC_CERTIFICATE_PROBLEM_COUNT);

    // The names match the C++ values and the C values.
    CHECK_EQUAL(std::string(prime_capacitor::certificate_problem_name(CertificateProblem::none)), std::string("none"));
    CHECK_EQUAL(std::string(prime_capacitor::certificate_problem_name(CertificateProblem::point_not_on_curve)),
                std::string("point_not_on_curve"));
    CHECK_EQUAL(std::string(prime_capacitor::certificate_problem_name(CertificateProblem::point_order_wrong)),
                std::string("point_order_wrong"));
    CHECK_EQUAL(static_cast<int>(CertificateProblem::too_large), static_cast<int>(PC_CERTIFICATE_TOO_LARGE));
    CHECK_EQUAL(static_cast<int>(CertificateProblem::point_arithmetic_failed),
                static_cast<int>(PC_CERTIFICATE_POINT_ARITHMETIC_FAILED));
    CHECK_EQUAL(static_cast<int>(prime_capacitor::ProofResult::composite), static_cast<int>(PC_PROOF_COMPOSITE));
    CHECK_EQUAL(static_cast<int>(prime_capacitor::ProofResult::prime), static_cast<int>(PC_PROOF_PRIME));
    CHECK_EQUAL(static_cast<int>(prime_capacitor::ProofResult::unknown), static_cast<int>(PC_PROOF_UNKNOWN));

    // Values that the library does not use still get a name and a sentence.
    for (const int value : {-1, PC_CERTIFICATE_PROBLEM_COUNT, 1000}) {
        const std::string label = "problem " + std::to_string(value);
        const auto problem = static_cast<CertificateProblem>(value);
        CHECK_EQUAL_AT(label, std::string(prime_capacitor::certificate_problem_name(problem)),
                       std::string("unknown_problem"));
        const std::string message = prime_capacitor::certificate_problem_message(problem);
        CHECK_AT(label, is_sentence(message));
        CHECK_AT(label, messages.count(message) == 0);
    }
}

// ### Committed Certificates ###

void check_committed_certificates() {
    for (const std::string& name : valid_certificate_names()) {
        const std::string text = read_certificate(name);
        if (text.empty()) {
            continue;
        }
        const Layout layout = layout_of(text);
        const BigInteger& number = layout.numbers.front().value;
        expect_valid(name, text, number.to_decimal());

        // The overload with n accepts the certificate for its own number only.
        const CertificateCheck same = prime_capacitor::check_primality_certificate(text, number);
        CHECK_AT(name, same.valid);
        CHECK_AT(name, same.n == number);
        const BigInteger other_numbers[] = {number.plus(2), number.plus(1), BigInteger(0)};
        for (const BigInteger& other : other_numbers) {
            expect_problem(name + " for another number", text, CertificateProblem::wrong_number, 3, &other);
        }

        // Every certificate carries its license after the number line.
        CHECK_AT(name, layout.lines.size() > 6 && layout.lines[3] == "# This file is part of Prime Capacitor.");
    }

    // The forged certificate for a composite number passes every check before
    // the point arithmetic, which fails on its x line.
    const std::string forged = read_certificate("forged-composite.txt");
    if (!forged.empty()) {
        const Layout layout = layout_of(forged);
        const BigInteger& number = layout.numbers.front().value;
        CHECK(number == BigInteger(forged_factor_small).times(BigInteger(forged_factor_large)));
        expect_problem("forged-composite.txt", forged, CertificateProblem::point_arithmetic_failed, 13);
        expect_problem("forged-composite.txt with its number", forged, CertificateProblem::point_arithmetic_failed,
                       13, &number);

        // The small step of the forged certificate is valid on its own.
        const std::string q = layout.numbers.back().value.to_decimal();
        expect_valid("the small step of the forged certificate", small_step_certificate(q), q);
    }
}

// ### The Prover's Certificates ###

/// The checker must accept the three certificates that `prove_prime_ecpp`
/// wrote for the largest primes below 2^256, 2^512 and 2^1024. They are kept
/// out of valid_certificate_names, because every change of the tampering
/// suite would then be checked against them as well, which takes far longer
/// than the smaller certificates. Checking all three with both overloads
/// takes about 1.2 seconds in an optimized build.
void check_prover_certificates() {
    for (const int bits : {256, 512, 1024}) {
        const std::string name = "prover-" + std::to_string(bits) + ".txt";
        const std::string text = read_certificate(name);
        if (text.empty()) {
            continue;
        }
        const Layout layout = layout_of(text);
        const BigInteger& number = layout.numbers.front().value;
        CHECK_AT(name, number.bit_length() == static_cast<std::size_t>(bits));
        expect_valid(name, text, number.to_decimal());

        // The overload with n accepts the certificate for its own number only.
        const CertificateCheck same = prime_capacitor::check_primality_certificate(text, number);
        CHECK_AT(name, same.valid);
        CHECK_AT(name, same.n == number);
        const BigInteger other = number.plus(2);
        expect_problem(name + " for another number", text, CertificateProblem::wrong_number, 3, &other);
    }
}

// ### One Case For Each Problem ###

void check_one_case_per_problem(const std::string& example) {
    const BigInteger example_n = BigInteger::from_decimal(example_number);

    // Text problems.
    expect_problem("33 MiB and one byte", std::string(prime_capacitor::maximum_certificate_bytes + 1, 'x'),
                   CertificateProblem::too_large, 0);
    expect_problem("a 6,000-byte line with a tab",
                   with_line(example, example_comment_line, "#" + std::string(2999, 'c') + "\t" +
                                                                std::string(3000, 'c')),
                   CertificateProblem::line_too_long, example_comment_line);
    expect_problem("CR LF line endings", text_of({"Prime Capacitor primality certificate\r", "version 1\r"}),
                   CertificateProblem::bad_character, 1);
    std::string unterminated = example;
    unterminated.pop_back();
    expect_problem("no final line feed", unterminated, CertificateProblem::missing_line_feed, example_end_line);
    expect_problem("empty text", "", CertificateProblem::wrong_header, 1);
    expect_problem("a title in other case", with_line(example, 1, "prime capacitor PRIMALITY certificate"),
                   CertificateProblem::wrong_header, 1);
    expect_problem("version 2", with_line(example, 2, "version 2"), CertificateProblem::unsupported_version, 2);
    expect_problem("an unknown step type", with_line(example, example_ecpp_line, "step apr-cl"),
                   CertificateProblem::unexpected_line, example_ecpp_line);
    expect_problem("a leading zero", with_line(example, example_a_line, "a 068229687828960331792"),
                   CertificateProblem::bad_number, example_a_line);
    expect_problem("4,934 digits", with_line(example, example_b_line, "b 1" + std::string(4933, '0')),
                   CertificateProblem::number_too_large, example_b_line);
    expect_problem("end before the small step",
                   with_line(without_line(example, example_small_n_line), example_small_line, "end"),
                   CertificateProblem::missing_small_step, example_small_line);
    expect_problem("no end line", without_line(example, example_end_line), CertificateProblem::missing_end,
                   example_end_line);
    expect_problem("an empty line after end", example + "\n", CertificateProblem::text_after_end,
                   example_end_line + 1);

    // Problems found after conversion.
    const BigInteger other_number = example_n.plus(2);
    expect_problem("the overload with another number", example, CertificateProblem::wrong_number, 3, &other_number);
    expect_problem("a step for another number", with_line(example, example_number_line, "n 77482862946038708831"),
                   CertificateProblem::wrong_number, example_n_line);
    expect_problem("a number above 16,384 bits",
                   certificate_of(BigInteger::power_of_two(16384).to_decimal(), {"step small", "n 2"}),
                   CertificateProblem::number_too_large, 3);
    expect_problem("four steps for a number of 3 bits",
                   certificate_of("5", {"step pocklington", "n 5", "q 2", "a 2", "step pocklington", "n 5", "q 2",
                                        "a 2", "step pocklington", "n 5", "q 2", "a 2", "step small", "n 2"}),
                   CertificateProblem::too_many_steps, 16);
    expect_problem("two steps for the number 0",
                   certificate_of("0", {"step pocklington", "n 0", "q 0", "a 0", "step small", "n 0"}),
                   CertificateProblem::too_many_steps, 8);

    // The cheap checks of an elliptic curve step, in the example.
    const std::string n_plus_1 = "77482862946038708834";
    expect_problem("an elliptic curve step below 2^64",
                   certificate_of("1000003", {"step ecpp", "n 1000003", "a 1", "b 1", "m 1000004", "q 2", "x 0",
                                              "y 1", "step small", "n 2"}),
                   CertificateProblem::value_out_of_range, 5);
    expect_problem("an even elliptic curve step",
                   with_line(with_line(example, example_number_line, "n " + n_plus_1), example_n_line,
                             "n " + n_plus_1),
                   CertificateProblem::not_coprime_to_6, example_n_line);
    expect_problem("a equal to n", with_line(example, example_a_line, std::string("a ") + example_number),
                   CertificateProblem::value_out_of_range, example_a_line);
    expect_problem("q equal to 1", with_line(example, example_q_line, "q 1"), CertificateProblem::value_out_of_range,
                   example_q_line);
    expect_problem("a singular curve",
                   with_line(with_line(example, example_a_line, "a 0"), example_b_line, "b 0"),
                   CertificateProblem::singular_curve, example_a_line);
    expect_problem("y + 1", with_line(example, example_y_line, "y 63916104924829601452"),
                   CertificateProblem::point_not_on_curve, example_x_line);
    expect_problem("m = 2n", with_line(example, example_m_line, "m 154965725892077417666"),
                   CertificateProblem::order_out_of_range, example_m_line);
    // The edges of Hasse's bound: with d = floor(2 sqrt(n)) = 17604870115,
    // m = n + 1 + d and m = n + 1 - d pass C9 and fail the next check,
    // because q does not divide them, and one step further out fails C9.
    expect_problem("m = n + 1 + d + 1", with_line(example, example_m_line, "m 77482862963643578950"),
                   CertificateProblem::order_out_of_range, example_m_line);
    expect_problem("m = n + 1 - d - 1", with_line(example, example_m_line, "m 77482862928433838718"),
                   CertificateProblem::order_out_of_range, example_m_line);
    expect_problem("m = n + 1 + d", with_line(example, example_m_line, "m 77482862963643578949"),
                   CertificateProblem::q_does_not_divide_m, example_q_line);
    expect_problem("m = n + 1 - d", with_line(example, example_m_line, "m 77482862928433838719"),
                   CertificateProblem::q_does_not_divide_m, example_q_line);
    expect_problem("m + 1", with_line(example, example_m_line, "m 77482862942051566611"),
                   CertificateProblem::q_does_not_divide_m, example_q_line);
    expect_problem("q = m", with_line(example, example_q_line, "q 77482862942051566610"),
                   CertificateProblem::q_too_large, example_q_line);
    expect_problem("q = 2", with_line(example, example_q_line, "q 2"), CertificateProblem::q_too_small,
                   example_q_line);
    // q = 8802435059 divides m = 77482862950307463363, which is inside
    // Hasse's bound, and (q - 1)^2 > n, but q is below
    // (n^(1/4) + 1)^2 = 8802622701.3, so only the second half of C12
    // rejects it.
    expect_problem("q just below (n^(1/4) + 1)^2",
                   with_line(with_line(with_line(example, example_m_line, "m 77482862950307463363"),
                                       example_q_line, "q 8802435059"),
                             example_small_n_line, "n 8802435059"),
                   CertificateProblem::q_too_small, example_q_line);

    // The format asks for m >= 2q, so a step with m = 2q is valid. A curve
    // y^2 = x^3 + ax always has a point of order 2, so this shape is common.
    const std::string double_cofactor =
        certificate_of(double_cofactor_n,
                       {"step ecpp", std::string("n ") + double_cofactor_n, std::string("a ") + double_cofactor_a,
                        "b 0", std::string("m ") + double_cofactor_m, std::string("q ") + double_cofactor_q,
                        std::string("x ") + double_cofactor_x, std::string("y ") + double_cofactor_y, "step small",
                        std::string("n ") + double_cofactor_q});
    CHECK(BigInteger::from_decimal(double_cofactor_m) == BigInteger::from_decimal(double_cofactor_q).times(2));
    expect_valid("m = 2q", double_cofactor, double_cofactor_n);
    // One less than 2q is not a multiple of q, and is rejected on the q line.
    const std::uint64_t double_cofactor_m_line = 8;
    const std::uint64_t double_cofactor_q_line = 9;
    expect_problem("m = 2q - 1",
                   with_line(double_cofactor, double_cofactor_m_line,
                             "m " + BigInteger::from_decimal(double_cofactor_m).minus(1).to_decimal()),
                   CertificateProblem::q_does_not_divide_m, double_cofactor_q_line);

    // The expensive checks of an elliptic curve step.
    expect_problem("a point of small order",
                   with_line(with_line(example, example_x_line,
                                       std::string("x ") + example_point_of_small_order_x),
                             example_y_line, std::string("y ") + example_point_of_small_order_y),
                   CertificateProblem::point_order_wrong, example_m_line);
    expect_problem("a curve of another order",
                   with_line(with_line(with_line(example, example_a_line, std::string("a ") + example_other_curve_a),
                                       example_x_line, std::string("x ") + example_other_curve_x),
                             example_y_line, std::string("y ") + example_other_curve_y),
                   CertificateProblem::point_order_wrong, example_q_line);

    // Small steps.
    expect_problem("a small step for 2^64", small_step_certificate("18446744073709551616"),
                   CertificateProblem::value_out_of_range, 5);
    expect_problem("a small step for 2047", small_step_certificate("2047"), CertificateProblem::small_step_not_prime,
                   5);

    // The Pocklington checks, in a generated Pocklington chain.
    const std::string chain = read_certificate("generated-pocklington-01.txt");
    if (!chain.empty()) {
        const Layout layout = layout_of(chain);
        const StepLayout& step = layout.steps.front();
        const BigInteger& n = step.value(layout.numbers, 'n');
        const BigInteger& q = step.value(layout.numbers, 'q');
        const std::uint64_t n_line = step.header_line + 1;
        const std::uint64_t q_line = step.header_line + 2;
        const std::uint64_t a_line = step.header_line + 3;
        const std::string even = n.plus(1).to_decimal();
        expect_problem("an even Pocklington step",
                       with_line(with_line(chain, 3, "n " + even), n_line, "n " + even),
                       CertificateProblem::pocklington_failed, n_line);
        expect_problem("q = 2 in a Pocklington step", with_line(chain, q_line, "q 2"),
                       CertificateProblem::pocklington_failed, q_line);
        expect_problem("a = 1 in a Pocklington step", with_line(chain, a_line, "a 1"),
                       CertificateProblem::value_out_of_range, a_line);
        expect_problem("a = n - 1 in a Pocklington step", with_line(chain, a_line, "a " + n.minus(1).to_decimal()),
                       CertificateProblem::value_out_of_range, a_line);
        expect_problem("a Pocklington step below 2^64",
                       certificate_of("1000003", {"step pocklington", "n 1000003", "q 1009", "a 2", "step small",
                                                  "n 1009"}),
                       CertificateProblem::value_out_of_range, 5);

        // a = 2^q mod n gives a^((n - 1)/q) = 2^(n - 1) = 1 (mod n), so the
        // greatest common divisor of the check is n.
        const BigInteger power_base = prime_capacitor::power_modulo(BigInteger(2), q, n);
        CHECK(power_base >= BigInteger(2) && power_base <= n.minus(2));
        expect_problem("a base whose power is 1", with_line(chain, a_line, "a " + power_base.to_decimal()),
                       CertificateProblem::pocklington_failed, a_line);
    }

    // Each of these passes every other check of its Pocklington step, so
    // only the named condition rejects it. n = 36893488147419103115 is 2q + 1
    // for the prime q below and is divisible by 5, and 2^(n-1) mod n is not 1.
    expect_problem("a Pocklington step that fails a^(n-1) = 1",
                   certificate_of("36893488147419103115",
                                  {"step pocklington", "n 36893488147419103115", "q 18446744073709551557", "a 2",
                                   "step small", "n 18446744073709551557"}),
                   CertificateProblem::pocklington_failed, 7);
    // 18457883288813385649 = 1454377 * 2908753 * 4363129 is a Carmichael
    // number, so 2^(n-1) mod n is 1, and the prime q = 4296263879 meets the
    // size conditions but does not divide n - 1.
    expect_problem("a Pocklington step whose q does not divide n - 1",
                   certificate_of("18457883288813385649",
                                  {"step pocklington", "n 18457883288813385649", "q 4296263879", "a 2", "step small",
                                   "n 4296263879"}),
                   CertificateProblem::pocklington_failed, 6);
}

// ### Order Of The Checks Between Steps ###

/// The checker runs the cheap checks of every step before any expensive
/// check, and the expensive checks from the first step to the last, so two
/// checkers that follow the format report the same problem and line.
void check_order_between_steps() {
    // The checks of a small step are cheap checks, so a composite small step
    // is reported before an expensive failure of the elliptic curve step
    // above it. Here q * ((m/q) P) is not O, which fails X4 on the q line.
    const std::string small_step_and_point_order =
        certificate_of("36893488147419103363",
                       {"step ecpp", "n 36893488147419103363", "a 691672907343361484", "b 24042809497439969360",
                        "m 36893488147419103364", "q 9223372036854775841", "x 17485029721327973432",
                        "y 12007621696699967246", "step small", "n 9223372036854775841"});
    expect_problem("a composite small step after an elliptic curve step with a wrong point",
                   small_step_and_point_order, CertificateProblem::small_step_not_prime, 13);
    // With a prime q, and again m = 4q, the small step passes and the
    // expensive failure of the same curve and point is reported.
    expect_problem("the same elliptic curve step with a prime q",
                   certificate_of("36893488147419103363",
                                  {"step ecpp", "n 36893488147419103363", "a 691672907343361484",
                                   "b 24042809497439969360", "m 36893488147419103628", "q 9223372036854775907",
                                   "x 17485029721327973432", "y 12007621696699967246", "step small",
                                   "n 9223372036854775907"}),
                   CertificateProblem::point_order_wrong, 9);

    const std::string chain = read_certificate("generated-mixed-01.txt");
    if (chain.empty()) {
        return;
    }
    const std::string first_small_order =
        with_line(with_line(chain, mixed_first_x_line, std::string("x ") + mixed_first_small_order_x),
                  mixed_first_y_line, std::string("y ") + mixed_first_small_order_y);
    const std::string third_small_order =
        with_line(with_line(chain, mixed_third_x_line, std::string("x ") + mixed_third_small_order_x),
                  mixed_third_y_line, std::string("y ") + mixed_third_small_order_y);
    expect_problem("an expensive failure in the first step", first_small_order,
                   CertificateProblem::point_order_wrong, mixed_first_m_line);
    expect_problem("an expensive failure in the third step", third_small_order,
                   CertificateProblem::point_order_wrong, mixed_third_m_line);

    // The second step fails a cheap check, which is reported before the
    // expensive failure of the first step.
    expect_problem("an expensive failure in the first step and a cheap failure in the second",
                   with_line(first_small_order, mixed_second_a_line, "a 1"), CertificateProblem::value_out_of_range,
                   mixed_second_a_line);

    // Both the first and the third step fail an expensive check, and the
    // first step is reported.
    const std::string both_small_order =
        with_line(with_line(first_small_order, mixed_third_x_line, std::string("x ") + mixed_third_small_order_x),
                  mixed_third_y_line, std::string("y ") + mixed_third_small_order_y);
    expect_problem("expensive failures in the first and the third step", both_small_order,
                   CertificateProblem::point_order_wrong, mixed_first_m_line);
}

// ### Interchangeable Values ###

/// y replaced by n - y, and x replaced by each other root of the curve
/// equation for the same y, in every elliptic curve step. Returns the number
/// of other roots tried.
std::uint64_t check_interchangeable_points(const std::string& name, const std::string& text) {
    const Layout layout = layout_of(text);
    const std::string number = layout.numbers.front().value.to_decimal();
    std::uint64_t root_count = 0;
    for (std::size_t step_index = 0; step_index < layout.steps.size(); ++step_index) {
        const StepLayout& step = layout.steps[step_index];
        if (step.kind != "ecpp") {
            continue;
        }
        const std::string label = name + " step " + std::to_string(step_index + 1);
        const BigInteger& n = step.value(layout.numbers, 'n');
        const BigInteger& a = step.value(layout.numbers, 'a');
        const BigInteger& x = step.value(layout.numbers, 'x');
        const BigInteger& y = step.value(layout.numbers, 'y');
        const std::uint64_t x_line = step.header_line + 6;
        const std::uint64_t y_line = step.header_line + 7;
        if (!y.is_zero()) {
            expect_valid(label + " with n - y", with_line(text, y_line, "y " + n.minus(y).to_decimal()), number);
        }
        for (const BigInteger& root : other_roots(n, a, x)) {
            ++root_count;
            const CertificateCheck check =
                prime_capacitor::check_primality_certificate(with_line(text, x_line, "x " + root.to_decimal()));
            CHECK_AT(label + " with another root " + root.to_decimal(),
                     check.valid || (check.problem == CertificateProblem::point_order_wrong));
        }
    }
    return root_count;
}

// ### Tampering ###

/// Counts of the tamper checks, for the report.
struct TamperCounts {
    std::uint64_t rejected = 0;
    std::uint64_t interchangeable = 0;
    std::uint64_t comments = 0;
};

/// Checks one changed copy that the checker must reject.
void expect_rejected(const std::string& label, const std::string& text, TamperCounts& counts) {
    const CertificateCheck check = prime_capacitor::check_primality_certificate(text);
    CHECK_AT(label, !check.valid);
    ++counts.rejected;
}

/// Every edit of a single number line: plus 1, minus 1, 0, the step's n, a
/// random number of the same digit count, and a swap with each other number
/// of the same step. Each must be rejected, except an edit of the base a of
/// a Pocklington step alone, which may keep a valid base.
void check_number_edits(const std::string& name, const std::string& text, const Layout& layout,
                        test_support::RandomGenerator& random, TamperCounts& counts) {
    for (const NumberLine& number : layout.numbers) {
        const std::string label = name + " line " + std::to_string(number.line);
        const std::string prefix = std::string(1, number.key) + " ";
        const std::string original = layout.lines[static_cast<std::size_t>(number.line - 1)];
        const StepLayout* step = number.step >= 0 ? &layout.steps[static_cast<std::size_t>(number.step)] : nullptr;

        std::vector<std::string> replacements = {number.value.plus(1).to_decimal(),
                                                 number.value.is_zero() ? std::string("-1")
                                                                        : number.value.minus(1).to_decimal(),
                                                 "0"};
        if (step != nullptr) {
            replacements.push_back(step->value(layout.numbers, 'n').to_decimal());
        }
        const std::size_t digit_count = original.size() - 2;
        for (int count = 0; count < random_values_per_number.value(); ++count) {
            replacements.push_back(random_digits(random, digit_count));
        }

        const bool pocklington_base = step != nullptr && step->kind == "pocklington" && number.key == 'a';
        for (const std::string& replacement : replacements) {
            const std::string changed_line = prefix + replacement;
            if (changed_line == original) {
                continue;
            }
            const std::string changed = with_line(text, number.line, changed_line);
            const std::string changed_label = label + " set to " + replacement;
            if (!pocklington_base || replacement == "-1") {
                expect_rejected(changed_label, changed, counts);
                continue;
            }
            // Another base from 2 to n - 2 proves the same step unless its
            // power is 1, so the check may accept it or fail it with
            // pocklington_failed; a base outside that range is out of range.
            const BigInteger base = BigInteger::from_decimal(replacement, 16388);
            const BigInteger& n = step->value(layout.numbers, 'n');
            const CertificateCheck check = prime_capacitor::check_primality_certificate(changed);
            if (base >= BigInteger(2) && base <= n.minus(2)) {
                CHECK_AT(changed_label, check.valid || check.problem == CertificateProblem::pocklington_failed);
                ++counts.interchangeable;
            } else {
                CHECK_AT(changed_label, !check.valid && check.problem == CertificateProblem::value_out_of_range);
                ++counts.rejected;
            }
        }

        // Swaps with each other number of the same step change two values.
        if (step == nullptr) {
            continue;
        }
        for (const std::size_t other_index : step->numbers) {
            const NumberLine& other = layout.numbers[other_index];
            if (other.line == number.line || other.value == number.value || other.line < number.line) {
                continue;
            }
            const std::string swapped =
                with_line(with_line(text, number.line, prefix + other.value.to_decimal()), other.line,
                          std::string(1, other.key) + " " + number.value.to_decimal());
            expect_rejected(label + " swapped with line " + std::to_string(other.line), swapped, counts);
        }
    }
}

/// Deleting or duplicating any line that is not a comment, swapping two
/// steps, removing the small step or the end line, and adding text after the
/// end line must all be rejected.
void check_structure_edits(const std::string& name, const std::string& text, const Layout& layout,
                           TamperCounts& counts) {
    for (std::uint64_t line = 1; line <= layout.lines.size(); ++line) {
        if (std::find(layout.comment_lines.begin(), layout.comment_lines.end(), line) != layout.comment_lines.end()) {
            continue;
        }
        const std::string label = name + " line " + std::to_string(line);
        expect_rejected(label + " deleted", without_line(text, line), counts);
        expect_rejected(label + " duplicated",
                        with_inserted_line(text, line, layout.lines[static_cast<std::size_t>(line - 1)]), counts);
    }

    // The lines of each step, as a block.
    std::vector<std::vector<std::string>> blocks;
    for (const StepLayout& step : layout.steps) {
        blocks.emplace_back(layout.lines.begin() + static_cast<std::ptrdiff_t>(step.header_line - 1),
                            layout.lines.begin() + static_cast<std::ptrdiff_t>(step.last_line));
    }
    const std::vector<std::string> head(layout.lines.begin(),
                                        layout.lines.begin() +
                                            static_cast<std::ptrdiff_t>(layout.steps.front().header_line - 1));
    const auto assemble = [&](const std::vector<std::vector<std::string>>& order, bool with_end) {
        std::vector<std::string> lines = head;
        for (const std::vector<std::string>& block : order) {
            lines.insert(lines.end(), block.begin(), block.end());
        }
        if (with_end) {
            lines.emplace_back("end");
        }
        return text_of(lines);
    };
    for (std::size_t first = 0; first < blocks.size(); ++first) {
        for (std::size_t second = first + 1; second < blocks.size(); ++second) {
            std::vector<std::vector<std::string>> order = blocks;
            std::swap(order[first], order[second]);
            expect_rejected(name + " steps " + std::to_string(first + 1) + " and " + std::to_string(second + 1) +
                                " swapped",
                            assemble(order, true), counts);
        }
    }
    std::vector<std::vector<std::string>> without_small = blocks;
    without_small.pop_back();
    expect_rejected(name + " without its small step", assemble(without_small, true), counts);
    expect_rejected(name + " without its end line", assemble(blocks, false), counts);
    for (const char* extra : {"", "end", "# A comment after the end line.", "step small"}) {
        expect_rejected(name + " with \"" + extra + "\" after the end line", text + extra + "\n", counts);
    }
}

/// Comment lines may be changed, deleted, duplicated or added between steps;
/// each such edit must be accepted. Each edit alone needs a full check of
/// the certificate, so the quick tier makes them one at a time only for the
/// certificates whose check is fast, and all at once in one copy of every
/// other certificate.
void check_comment_edits(const std::string& name, const std::string& text, const Layout& layout,
                         bool one_at_a_time, TamperCounts& counts) {
    const std::string number = layout.numbers.front().value.to_decimal();
    // The places for a new comment: after the number line and after each step.
    std::vector<std::uint64_t> places = {4};
    for (const StepLayout& step : layout.steps) {
        places.push_back(step.last_line + 1);
    }

    if (one_at_a_time) {
        for (const std::uint64_t line : layout.comment_lines) {
            const std::string label = name + " comment line " + std::to_string(line);
            expect_valid(label + " changed", with_line(text, line, "# Changed."), number);
            expect_valid(label + " shortened to #", with_line(text, line, "#"), number);
            expect_valid(label + " deleted", without_line(text, line), number);
            expect_valid(label + " duplicated",
                         with_inserted_line(text, line, layout.lines[static_cast<std::size_t>(line - 1)]), number);
            counts.comments += 4;
        }
        for (const std::uint64_t place : places) {
            expect_valid(name + " with a comment added as line " + std::to_string(place),
                         with_inserted_line(text, place, "# An added comment."), number);
            ++counts.comments;
        }
    } else {
        // Every comment changed, the first one duplicated, and a comment added
        // at each place, from the last place to the first so that the line
        // numbers of the earlier places stay valid.
        std::string changed = text;
        for (const std::uint64_t line : layout.comment_lines) {
            changed = with_line(changed, line, "# Changed comment " + std::to_string(line) + ".");
        }
        for (auto place = places.rbegin(); place != places.rend(); ++place) {
            changed = with_inserted_line(changed, *place, "# An added comment.");
        }
        changed = with_inserted_line(changed, layout.comment_lines.front(), "#");
        expect_valid(name + " with every comment changed and comments added", changed, number);
        ++counts.comments;
    }

    // A comment inside a step is not allowed.
    const StepLayout& first_step = layout.steps.front();
    expect_rejected(name + " with a comment inside a step",
                    with_inserted_line(text, first_step.header_line + 1, "# Inside a step."), counts);
}

/// The certificates that the tampering checks change: every committed test
/// certificate, and in the long tier also the prover's certificates of 256
/// and 512 bits. The 1,024-bit one has about 2,900 single edits, which would
/// take several minutes, so it is only checked whole, by test-primality-proof.
std::vector<std::string> tampered_certificate_names() {
    std::vector<std::string> names = valid_certificate_names();
    if (test_support::long_tier()) {
        names.push_back("prover-256.txt");
        names.push_back("prover-512.txt");
    }
    return names;
}

void check_tampering() {
    test_support::RandomGenerator random(tamper_seed);
    TamperCounts counts;
    std::uint64_t root_count = 0;
    for (const std::string& name : tampered_certificate_names()) {
        const std::string text = read_certificate(name);
        if (text.empty()) {
            continue;
        }
        const Layout layout = layout_of(text);
        check_number_edits(name, text, layout, random, counts);
        check_structure_edits(name, text, layout, counts);
        const bool fast_check = name == "example.txt" || name.rfind("generated-pocklington-", 0) == 0 ||
                                name.rfind("generated-small-", 0) == 0;
        check_comment_edits(name, text, layout, fast_check || test_support::long_tier(), counts);
        root_count += check_interchangeable_points(name, text);
    }
    // The committed set must exercise each kind of interchangeable value.
    CHECK(root_count > 0);
    CHECK(counts.interchangeable > 0);
    std::cout << "Tampering: " << counts.rejected << " edits rejected, " << counts.interchangeable
              << " replaced Pocklington bases, " << counts.comments << " comment edits accepted, and " << root_count
              << " other roots for x.\n";
}

// ### Malformed Input ###

void check_malformed_input(const std::string& example) {
    // Bytes outside printable ASCII, on the line where they appear.
    std::string carriage_returns;
    for (const std::string& line : lines_of(example)) {
        carriage_returns += line + "\r\n";
    }
    expect_problem("CR LF", carriage_returns, CertificateProblem::bad_character, 1);
    std::string with_nul = example;
    with_nul[with_nul.find("a 682")] = '\0';
    expect_problem("NUL", with_nul, CertificateProblem::bad_character, example_a_line);
    expect_problem("tab", with_line(example, example_b_line, "b\t0"), CertificateProblem::bad_character,
                   example_b_line);
    expect_problem("byte 0x80", with_line(example, example_comment_line, "# \x80"),
                   CertificateProblem::bad_character, example_comment_line);
    expect_problem("byte 0x7F", with_line(example, example_comment_line, "# \x7F"),
                   CertificateProblem::bad_character, example_comment_line);
    expect_problem("byte 0x1F", with_line(example, example_comment_line, "# \x1F"),
                   CertificateProblem::bad_character, example_comment_line);

    // The first and the last printable bytes, 0x20 and 0x7E, are allowed.
    expect_valid("a comment with bytes 0x20 and 0x7E", with_line(example, example_comment_line, "# ~"),
                 example_number);

    // Numbers that are not plain decimal digits.
    expect_problem("leading zero", with_line(example, example_m_line, "m 077482862942051566610"),
                   CertificateProblem::bad_number, example_m_line);
    expect_problem("plus sign", with_line(example, example_x_line, "x +47796118116459351577"),
                   CertificateProblem::bad_number, example_x_line);
    expect_problem("minus sign", with_line(example, example_y_line, "y -63916104924829601451"),
                   CertificateProblem::bad_number, example_y_line);
    expect_problem("space before a number", with_line(example, example_n_line, "n  77482862946038708833"),
                   CertificateProblem::bad_number, example_n_line);
    expect_problem("empty number", with_line(example, example_q_line, "q "), CertificateProblem::bad_number,
                   example_q_line);
    expect_problem("no space after the key", with_line(example, example_q_line, "q45847847894705069"),
                   CertificateProblem::unexpected_line, example_q_line);
    expect_problem("another key", with_line(example, example_q_line, "m 45847847894705069"),
                   CertificateProblem::unexpected_line, example_q_line);
    expect_problem("4,934 digits with a leading zero",
                   with_line(example, example_b_line, "b 0" + std::string(4933, '1')), CertificateProblem::bad_number,
                   example_b_line);
    expect_problem("a number line of 4,934 digits",
                   with_line(example, example_number_line, "n " + std::string(4934, '7')),
                   CertificateProblem::number_too_large, example_number_line);

    // Lines that are not allowed where they are.
    expect_problem("empty line", with_inserted_line(example, example_ecpp_line, ""),
                   CertificateProblem::unexpected_line, example_ecpp_line);
    expect_problem("comment ending with a space", with_line(example, example_comment_line, "# Comment "),
                   CertificateProblem::unexpected_line, example_comment_line);
    expect_problem("comment ending with a space after the small step",
                   with_inserted_line(example, example_end_line, "# "), CertificateProblem::unexpected_line,
                   example_end_line);
    expect_problem("comment inside a step", with_inserted_line(example, example_a_line, "# Inside."),
                   CertificateProblem::unexpected_line, example_a_line);
    expect_problem("comment after end", example + "# After the end.\n", CertificateProblem::text_after_end,
                   example_end_line + 1);
    expect_problem("upper-case step", with_line(example, example_ecpp_line, "STEP ECPP"),
                   CertificateProblem::unexpected_line, example_ecpp_line);
    expect_problem("end with a space", with_line(example, example_end_line, "end "),
                   CertificateProblem::unexpected_line, example_end_line);
    expect_problem("step after the small step", with_inserted_line(example, example_end_line, "step small"),
                   CertificateProblem::unexpected_line, example_end_line);
    expect_problem("end right after the number line",
                   with_inserted_line(example, example_comment_line, "end"),
                   CertificateProblem::missing_small_step, example_comment_line);
    const std::vector<std::string> example_lines = lines_of(example);
    expect_problem("text ends inside a step", text_of({example_lines.begin(), example_lines.begin() + 12}),
                   CertificateProblem::missing_end, 13);
    expect_problem("version 0", with_line(example, 2, "version 0"), CertificateProblem::unsupported_version, 2);
    expect_problem("version 10", with_line(example, 2, "version 10"), CertificateProblem::unsupported_version, 2);
    expect_problem("version 01", with_line(example, 2, "version 01"), CertificateProblem::wrong_header, 2);
    expect_problem("version", with_line(example, 2, "version"), CertificateProblem::wrong_header, 2);
    expect_problem("no version line", without_line(example, 2), CertificateProblem::wrong_header, 2);
    expect_problem("only a line feed", "\n", CertificateProblem::wrong_header, 1);

    // Line lengths at the limit and above it.
    const std::string longest_comment = "#" + std::string(prime_capacitor::maximum_certificate_line_length - 1, 'c');
    expect_valid("a comment of 5,000 bytes", with_line(example, example_comment_line, longest_comment),
                 example_number);
    expect_problem("a line of 5,001 bytes", with_line(example, example_comment_line, longest_comment + "c"),
                   CertificateProblem::line_too_long, example_comment_line);
    std::string unterminated_long = example + longest_comment + "c";
    expect_problem("an unterminated line of 5,001 bytes", unterminated_long, CertificateProblem::line_too_long,
                   example_end_line + 1);

    // A 10 MB line and a 33 MiB text are refused at once, before any
    // conversion.
    const std::string ten_megabytes = "Prime Capacitor primality certificate\nversion 1\nn " +
                                      std::string(10000000, '7') + "\n";
    auto start = std::chrono::steady_clock::now();
    expect_problem("a 10 MB line", ten_megabytes, CertificateProblem::line_too_long, 3);
    CHECK(std::chrono::steady_clock::now() - start < quick_refusal_time);
    const std::string oversized(prime_capacitor::maximum_certificate_bytes + 1, '7');
    start = std::chrono::steady_clock::now();
    expect_problem("33 MiB and one byte on one line", oversized, CertificateProblem::too_large, 0);
    CHECK(std::chrono::steady_clock::now() - start < quick_refusal_time);

    // A valid certificate of exactly 33 MiB, padded with comments, is
    // accepted, and one more byte makes it too large.
    std::vector<std::string> lines = lines_of(example);
    std::uint64_t remaining = prime_capacitor::maximum_certificate_bytes - example.size();
    std::vector<std::string> padding;
    const std::uint64_t full_line = prime_capacitor::maximum_certificate_line_length + 1;
    while (remaining > full_line + 1) {
        padding.push_back("#" + std::string(prime_capacitor::maximum_certificate_line_length - 1, 'c'));
        remaining -= full_line;
    }
    // The last comment takes the rest: at least "#" and its line feed.
    if (remaining > full_line) {
        padding.push_back("#" + std::string(prime_capacitor::maximum_certificate_line_length - 2, 'c'));
        remaining -= full_line - 1;
    }
    padding.push_back("#" + std::string(static_cast<std::size_t>(remaining - 2), 'c'));
    lines.insert(lines.begin() + 3, padding.begin(), padding.end());
    std::string largest = text_of(lines);
    CHECK_EQUAL(std::uint64_t{largest.size()}, std::uint64_t{prime_capacitor::maximum_certificate_bytes});
    expect_valid("a certificate of 33 MiB", largest, example_number);
    largest.insert(largest.find('#') + 1, "c");
    expect_problem("a certificate of 33 MiB and one byte", largest, CertificateProblem::too_large, 0);
}

// ### Work Limit ###

void check_work_limit() {
    // 16 Pocklington steps of 4,933 digits cost 16 * 260^3 = 281,216,000
    // units, above 2^28, and 15 cost 263,640,000 units, below it.
    const std::string number = "1" + std::string(4932, '0');
    for (const int step_count : {15, 16}) {
        std::vector<std::string> step_lines;
        for (int index = 0; index < step_count; ++index) {
            step_lines.insert(step_lines.end(), {"step pocklington", "n " + number, "q 2", "a 2"});
        }
        step_lines.insert(step_lines.end(), {"step small", "n 2"});
        const std::string text = certificate_of(number, step_lines);
        const std::string label = std::to_string(step_count) + " steps of 4,933 digits";
        if (step_count == 16) {
            const auto start = std::chrono::steady_clock::now();
            expect_problem(label, text, CertificateProblem::too_much_work, 0);
            CHECK(std::chrono::steady_clock::now() - start < quick_refusal_time);

            // The work check comes before the conversion of any number, so
            // it also comes before the comparison with the caller's number.
            const BigInteger caller_numbers[] = {
                BigInteger(5), BigInteger::from_decimal(number, prime_capacitor::maximum_certificate_bits)};
            for (const BigInteger& caller_number : caller_numbers) {
                expect_problem(label + " for the number " + caller_number.to_decimal().substr(0, 8), text,
                               CertificateProblem::too_much_work, 0, &caller_number);
            }
        } else {
            // The work passes, and the first step fails because its number is even.
            expect_problem(label, text, CertificateProblem::pocklington_failed, 5);
        }
    }

    // More steps than the checker keeps: a number of 16,384 bits allows
    // 16,384 steps, so the 16,385th step header is reported.
    const std::string largest = BigInteger::power_of_two(prime_capacitor::maximum_certificate_bits).minus(1).to_decimal();
    std::vector<std::string> step_lines;
    for (int index = 0; index < 20000; ++index) {
        step_lines.insert(step_lines.end(), {"step pocklington", "n 0", "q 0", "a 0"});
    }
    step_lines.insert(step_lines.end(), {"step small", "n 2"});
    expect_problem("20,001 steps", certificate_of(largest, step_lines), CertificateProblem::too_many_steps,
                   4 + 4 * std::uint64_t{prime_capacitor::maximum_certificate_bits});
}

// ### Small Steps ###

void check_small_steps() {
    for (const char* number : {"2", "3", "5", "18446744073709551557"}) {
        expect_valid(std::string("small step ") + number, small_step_certificate(number), number);
    }
    for (const char* number : {"2047", "3215031751", "3825123056546413051", "4", "18446744073709551615"}) {
        expect_problem(std::string("small step ") + number, small_step_certificate(number),
                       CertificateProblem::small_step_not_prime, 5);
    }
    for (const char* number : {"0", "1", "18446744073709551616"}) {
        expect_problem(std::string("small step ") + number, small_step_certificate(number),
                       CertificateProblem::value_out_of_range, 5);
    }

    // Every number below 3,000 is accepted exactly when it is prime.
    const std::vector<bool> primes = test_support::sieve_below(3000);
    for (std::uint64_t n = 2; n < primes.size(); ++n) {
        const CertificateCheck check = prime_capacitor::check_primality_certificate(
            small_step_certificate(std::to_string(n)));
        CHECK_EQUAL_AT(n, check.valid, bool{primes[static_cast<std::size_t>(n)]});
    }

    // Strong pseudoprimes to several of the first prime bases, and numbers
    // just below 2^64, agree with the reference test.
    for (const std::uint64_t n : {std::uint64_t{3215031751}, std::uint64_t{2152302898747},
                                  std::uint64_t{3474749660383}, std::uint64_t{341550071728321},
                                  std::uint64_t{3825123056546413051}}) {
        const CertificateCheck check =
            prime_capacitor::check_primality_certificate(small_step_certificate(std::to_string(n)));
        CHECK_EQUAL_AT(n, check.valid, test_support::is_prime_by_reference_test(n));
    }
    for (std::uint64_t n = UINT64_MAX; n > UINT64_MAX - 200; n -= 2) {
        const CertificateCheck check =
            prime_capacitor::check_primality_certificate(small_step_certificate(std::to_string(n)));
        CHECK_EQUAL_AT(n, check.valid, test_support::is_prime_by_reference_test(n));
    }
}

// ### C Interface ###

void check_c_interface(const std::string& example) {
    bool valid = false;
    pc_certificate_problem problem = PC_CERTIFICATE_TOO_LARGE;
    std::uint64_t line = 99;
    const std::string number = example_number;
    CHECK_EQUAL(pc_check_certificate(example.data(), example.size(), number.data(), number.size(), 128, &valid,
                                     &problem, &line),
                PC_OK);
    CHECK(valid);
    CHECK_EQUAL(static_cast<int>(problem), static_cast<int>(PC_CERTIFICATE_VALID));
    CHECK_EQUAL(line, std::uint64_t{0});

    const std::string other = "77482862946038708831";
    CHECK_EQUAL(pc_check_certificate(example.data(), example.size(), other.data(), other.size(), 128, &valid,
                                     &problem, &line),
                PC_OK);
    CHECK(!valid);
    CHECK_EQUAL(static_cast<int>(problem), static_cast<int>(PC_CERTIFICATE_WRONG_NUMBER));
    CHECK_EQUAL(line, std::uint64_t{3});
}

// ### Changed Copies ###

/// The long tier gives 200,000 changed copies of the example certificate to
/// the checker, with the checks of the fuzz target for each verdict.
void check_changed_copies(const std::string& example) {
    certificate_mutations::VerdictState state;
    std::uint64_t random_state = changed_copy_seed;
    std::uint64_t failures = 0;
    for (std::uint64_t index = 0; index < long_tier_changed_copies; ++index) {
        const std::string text = certificate_mutations::changed_copy(example, random_state);
        const std::string problem = certificate_mutations::check_verdict(text, state);
        if (!problem.empty() && failures++ < 5) {
            CHECK_AT("changed copy " + std::to_string(index), problem.empty());
        }
    }
    CHECK_EQUAL(failures, std::uint64_t{0});
    std::cout << "Changed copies: " << long_tier_changed_copies << " checked, " << state.accepted_count
              << " accepted.\n";
}

// ### Agreement With The Stated Pocklington Condition ###

/// True when condition P7 of the certificate format holds for the step
/// (n, q, a): a^(n-1) = 1 modulo n, and gcd(a^((n-1)/q) - 1, n) = 1. Both
/// powers are raised from a itself, the way the format page states the
/// condition, so this does not repeat the route the checker takes to them.
bool stated_pocklington_condition_holds(const BigInteger& n, const BigInteger& q, const BigInteger& a) {
    const BigInteger n_minus_1 = n.minus(1);
    if (power_modulo(a, n_minus_1, n) != BigInteger(1)) {
        return false;
    }
    const BigInteger partial = power_modulo(a, n_minus_1.divided_by(q), n);
    // partial - 1 modulo n. A partial of 0 stands for n - 1.
    const BigInteger difference = partial.bit_length() == 0 ? n_minus_1 : partial.minus(1);
    return gcd(difference, n) == BigInteger(1);
}

/// A certificate whose one large step proves n from the 64-bit prime q. The
/// base a sits on line 7.
std::string pocklington_step_certificate(const BigInteger& n, const BigInteger& q, const BigInteger& a) {
    return certificate_of(n.to_decimal(), {"step pocklington", "n " + n.to_decimal(), "q " + q.to_decimal(),
                                           "a " + a.to_decimal(), "step small", "n " + q.to_decimal()});
}

/// Compares the checker's verdict with condition P7 as the format page states
/// it, over steps n = h * q + 1 that pass every cheap check. Each round tries
/// a prime n with an ordinary base, the same prime with a base whose partial
/// power is 1, and a composite n, so both verdicts and both ways of failing
/// are covered.
void check_pocklington_condition_agreement() {
    // Line 7 of a certificate from pocklington_step_certificate holds a.
    constexpr std::uint64_t a_line = 7;
    constexpr std::uint64_t smallest_h = std::uint64_t{1} << 32;
    const test_support::TierValue<std::uint64_t> rounds{40, 400};
    test_support::RandomGenerator random(0x50C4B1497u);
    std::uint64_t proved = 0;
    std::uint64_t refused = 0;
    for (std::uint64_t index = 0; index < rounds.value(); ++index) {
        // q is an odd prime of 33 bits, so (q + 1)^2 stays above every n
        // below, and h is even and under q, which keeps n odd and in range.
        std::uint64_t q_value = random.next_with_bits(33) | 1u;
        while (!test_support::is_prime_by_reference_test(q_value)) {
            q_value += 2;
        }
        if (q_value <= smallest_h + 2) {
            continue;
        }
        const BigInteger q(q_value);
        const std::uint64_t start = smallest_h + (random.next_below(q_value - smallest_h) & ~std::uint64_t{1});

        // A prime n and a composite n built on the same q.
        BigInteger prime_n;
        BigInteger composite_n;
        for (std::uint64_t h = start; h < q_value; h += 2) {
            const BigInteger candidate = q.times(h).plus(1);
            if (is_prime(candidate)) {
                if (prime_n.bit_length() == 0) {
                    prime_n = candidate;
                }
            } else if (composite_n.bit_length() == 0) {
                composite_n = candidate;
            }
            if (prime_n.bit_length() != 0 && composite_n.bit_length() != 0) {
                break;
            }
        }
        const std::string label = "pocklington agreement " + std::to_string(index);
        const BigInteger ordinary_base(2 + random.next_below(1000));

        for (const BigInteger& n : {prime_n, composite_n}) {
            if (n.bit_length() == 0) {
                continue;
            }
            // An ordinary base, then a base that is a q-th power, whose
            // partial power is 1 and whose greatest common divisor is n.
            const BigInteger trapped_base = power_modulo(ordinary_base, q, n);
            for (const BigInteger& a : {ordinary_base, trapped_base}) {
                if (a.compare(BigInteger(2)) < 0 || a.compare(n.minus(2)) > 0) {
                    continue;
                }
                const std::string text = pocklington_step_certificate(n, q, a);
                if (stated_pocklington_condition_holds(n, q, a)) {
                    expect_valid(label, text, n.to_decimal());
                    ++proved;
                } else {
                    expect_problem(label, text, CertificateProblem::pocklington_failed, a_line);
                    ++refused;
                }
            }
        }
    }
    CHECK_AT("agreement saw a proof", proved > 0);
    CHECK_AT("agreement saw a refusal", refused > 0);
    std::cout << "Pocklington agreement: " << proved << " proved, " << refused << " refused.\n";
}

// ### Work Measurement ###

/// A random number of exactly bits bits whose two top bits are set, so at
/// least 1.5 * 2^(bits - 1). bits is at least 3.
BigInteger random_with_top_bits(test_support::RandomGenerator& random, std::uint64_t bits) {
    std::vector<std::uint64_t> words(static_cast<std::size_t>((bits + 63) / 64));
    for (std::uint64_t& word : words) {
        word = random.next();
    }
    const auto top = static_cast<std::size_t>(bits - 1);
    const BigInteger low_bits = BigInteger::from_words(words).modulo(BigInteger::power_of_two(top - 1));
    return low_bits.plus(BigInteger::power_of_two(top)).plus(BigInteger::power_of_two(top - 1));
}

/// True when value has no prime factor below 200.
bool has_no_small_factor(const BigInteger& value) {
    for (std::uint64_t divisor = 2; divisor < 200; ++divisor) {
        if (test_support::is_prime_by_reference_test(divisor) && value.modulo(BigInteger(divisor)).is_zero()) {
            return false;
        }
    }
    return true;
}

/// The smallest prime k * 2^(bits - 20) + 1 with an odd k from 2^19 to 2^20,
/// which has exactly bits bits, or 0 when there is none. is_prime proves
/// such a Proth number with one modular exponentiation.
BigInteger proth_prime_with_bits(std::uint64_t bits) {
    const BigInteger power = BigInteger::power_of_two(static_cast<std::size_t>(bits - 20));
    for (std::uint64_t k = (std::uint64_t{1} << 19) + 1; k < (std::uint64_t{1} << 20); k += 2) {
        const BigInteger candidate = power.times(k).plus(1);
        if (has_no_small_factor(candidate) && prime_capacitor::is_prime(candidate)) {
            return candidate;
        }
    }
    return BigInteger(0);
}

/// A certificate whose first step is an elliptic curve step for a prime of
/// bits bits. Every step passes its cheap checks: each q lies between
/// sqrt(n) and 4 sqrt(n), each m is the multiple of q nearest to n + 1, and
/// each b puts the random point on the curve. The first step's expensive checks then run to the end and fail with
/// point_order_wrong on its q line, because the curve does not have the
/// order m. The later numbers need not be prime, because only their cheap
/// checks run; the first one must be, because the point arithmetic modulo a
/// number with a small factor can fail early.
std::string measurement_certificate(test_support::RandomGenerator& random, std::uint64_t bits) {
    BigInteger n = proth_prime_with_bits(bits);
    CHECK_AT(bits, n.bit_length() == bits);
    if (n.bit_length() != bits) {
        return std::string();
    }
    const std::string number = n.to_decimal();
    std::vector<std::string> step_lines;
    for (;;) {
        // The next number has floor(s / 2) + 1 bits for an n of s bits, so
        // that it lies between sqrt(n) and 4 sqrt(n).
        const std::uint64_t next_bits = std::uint64_t{n.bit_length()} / 2 + 1;
        BigInteger q;
        if (next_bits <= 64) {
            std::uint64_t candidate = next_bits == 64 ? UINT64_MAX : (std::uint64_t{1} << next_bits) - 1;
            while (!test_support::is_prime_by_reference_test(candidate)) {
                candidate -= 2;
            }
            q = BigInteger(candidate);
        } else {
            do {
                q = random_with_top_bits(random, next_bits);
            } while (!has_no_small_factor(q));
        }
        const BigInteger m = n.plus(1).plus(q.shifted_right(1)).divided_by(q).times(q);
        BigInteger a;
        BigInteger b;
        const BigInteger x = BigInteger(random.next()).times(BigInteger(random.next())).modulo(n);
        const BigInteger y = BigInteger(random.next()).times(BigInteger(random.next())).modulo(n);
        for (;;) {
            a = BigInteger(random.next()).times(BigInteger(random.next())).modulo(n);
            const BigInteger right = x.times(x).times(x).plus(a.times(x)).modulo(n);
            b = y.times(y).plus(n).minus(right).modulo(n);
            const BigInteger discriminant = a.times(a).times(a).times(4).plus(b.times(b).times(27)).modulo(n);
            if (prime_capacitor::gcd(discriminant, n) == BigInteger(1)) {
                break;
            }
        }
        step_lines.insert(step_lines.end(),
                          {"step ecpp", "n " + n.to_decimal(), "a " + a.to_decimal(), "b " + b.to_decimal(),
                           "m " + m.to_decimal(), "q " + q.to_decimal(), "x " + x.to_decimal(),
                           "y " + y.to_decimal()});
        n = q;
        if (next_bits <= 64) {
            break;
        }
    }
    step_lines.insert(step_lines.end(), {"step small", "n " + n.to_decimal()});
    return certificate_of(number, step_lines);
}

/// Measures how long the expensive checks of one elliptic curve step take
/// for numbers of 2,048, 4,096 and 8,192 bits, and prints the time per work
/// unit and the time of a certificate that uses the whole work limit. Runs
/// in the extended tier only.
void measure_work_unit() {
    test_support::RandomGenerator random(0x3EA5C2E3E27u);
    for (const std::uint64_t bits : {2048u, 4096u, 8192u}) {
        const std::string text = measurement_certificate(random, bits);
        if (text.empty()) {
            continue;
        }
        const std::vector<std::string> lines = lines_of(text);
        const std::uint64_t digit_count = lines[2].size() - 2;
        const std::uint64_t words = (digit_count + 18) / 19;
        const std::uint64_t units = words * words * words;
        const auto start = std::chrono::steady_clock::now();
        expect_problem("measurement at " + std::to_string(bits) + " bits", text, CertificateProblem::point_order_wrong,
                       9);
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const double microseconds_per_unit = seconds * 1e6 / static_cast<double>(units);
        const double limit_minutes =
            microseconds_per_unit * static_cast<double>(prime_capacitor::maximum_certificate_work) / 60e6;
        std::cout << "Work measurement: one elliptic curve step of " << bits << " bits (" << digit_count
                  << " digits, " << units << " units) took " << seconds << " seconds, " << microseconds_per_unit
                  << " microseconds per unit; the work limit of " << prime_capacitor::maximum_certificate_work
                  << " units is then about " << limit_minutes << " minutes.\n";
    }
}

void run_tests() {
    check_limits();
    check_problem_names_and_messages();
    const std::string example = read_certificate("example.txt");
    if (example.empty()) {
        return;
    }
    check_committed_certificates();
    check_prover_certificates();
    check_one_case_per_problem(example);
    check_order_between_steps();
    check_malformed_input(example);
    check_work_limit();
    check_small_steps();
    check_c_interface(example);
    check_tampering();
    check_pocklington_condition_agreement();

    // Every problem has at least one case above.
    for (int value = 1; value < PC_CERTIFICATE_PROBLEM_COUNT; ++value) {
        CHECK_AT(name_of(static_cast<CertificateProblem>(value)), seen_problems().count(value) == 1);
    }

    if (test_support::long_tier()) {
        check_changed_copies(example);
    }
    if (test_support::extended_tier()) {
        measure_work_unit();
    }
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-primality-certificate", argument_count, arguments, run_tests);
}
