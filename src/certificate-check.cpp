/*
This file is part of Prime Capacitor
certificate-check.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-19
Summary: The checker of primality certificates of version 1. It reads the
         certificate text as untrusted input, checks its size, its lines and
         its grammar before it converts any number, bounds the work, and then
         checks every step with exact arithmetic on public BigInteger
         operations. It reports the first problem in the order that the
         certificate format page defines. It implements the proof checks
         itself, on the public BigInteger operations, and may include only
         the public headers and the standard headers that
         tests/check-certificate-includes.cmake allows.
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
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/primality-proof.hpp"
#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor {
namespace {

// ### Configuration ###

/// The first two lines of every certificate of version 1.
constexpr std::string_view title_line = "Prime Capacitor primality certificate";
constexpr std::string_view version_line = "version 1";
constexpr std::string_view version_prefix = "version ";

/// The line that ends a certificate.
constexpr std::string_view end_line = "end";

/// The step headers.
constexpr std::string_view ecpp_header = "step ecpp";
constexpr std::string_view pocklington_header = "step pocklington";
constexpr std::string_view small_header = "step small";

/// The keys of the number lines of each kind of step, in the order in which
/// they must appear.
constexpr std::string_view ecpp_keys = "nabmqxy";
constexpr std::string_view pocklington_keys = "nqa";
constexpr std::string_view small_keys = "n";

/// The work of a step is w^3 units, where w is the number of digits of its n
/// line divided by this, rounded up. 19 digits are just under one 64-bit word.
constexpr std::uint64_t digits_per_work_word = 19;

/// Numbers are converted with this bit limit. A number of
/// maximum_certificate_digits digits is below 2^16388, so a number that
/// passed the digit limit always converts.
constexpr std::size_t conversion_maximum_bits = 16388;

/// The most steps whose text the checker keeps. A certificate may have at
/// most max(1, bit length of its number) steps, and that number has at most
/// maximum_certificate_bits bits when the step count is checked, so the
/// header of the first step beyond the limit is always among the steps kept.
/// The rest are only counted, which bounds the memory for any text.
constexpr std::uint64_t maximum_kept_steps = std::uint64_t{maximum_certificate_bits} + 1;

/// The numbers of a small step must be below 2^64, and every other step needs
/// a number of at least 2^64, so that each step shrinks the number enough for
/// the step count limit to hold.
constexpr unsigned small_step_bits = 64;

/// The bases of the strong test that decides a small step. Together they
/// decide every odd number below 2^64 exactly; a base that is a multiple of
/// the number is skipped after it is reduced.
constexpr std::array<std::uint64_t, 7> small_step_bases = {2, 325, 9375, 28178, 450775, 9780504, 1795265022};

// ### Results ###

/// A problem and the line where it was found.
struct Failure {
    CertificateProblem problem = CertificateProblem::none;
    std::uint64_t line = 0;
};

/// No value when a check passed, and the failure otherwise.
using Outcome = std::optional<Failure>;

Failure fail(CertificateProblem problem, std::uint64_t line) {
    return Failure{problem, line};
}

// ### Certificate Text ###

enum class StepKind { ecpp, pocklington, small };

/// The digits of one number line and the line number where they are.
struct NumberText {
    std::string_view digits;
    std::uint64_t line = 0;
};

/// The text of one step as read by the grammar. fields holds the number
/// lines in the order of the keys of the kind.
struct StepText {
    StepKind kind = StepKind::small;
    std::uint64_t header_line = 0;
    std::array<NumberText, 7> fields{};
};

/// Everything that the grammar pass keeps for the later stages.
struct CertificateText {
    NumberText number;
    std::vector<StepText> steps;
    std::uint64_t step_count = 0;
    std::uint64_t work = 0;
};

std::string_view keys_of(StepKind kind) noexcept {
    switch (kind) {
    case StepKind::ecpp:
        return ecpp_keys;
    case StepKind::pocklington:
        return pocklington_keys;
    case StepKind::small:
        break;
    }
    return small_keys;
}

bool is_digit(char character) noexcept {
    return character >= '0' && character <= '9';
}

/// True when text is a decimal number in canonical form: "0", or a nonzero
/// digit followed by digits.
bool is_canonical_decimal(std::string_view text) noexcept {
    if (text.empty() || (text.size() > 1 && text.front() == '0')) {
        return false;
    }
    return std::all_of(text.begin(), text.end(), is_digit);
}

/// True when every byte of the line is printable ASCII, 0x20 to 0x7E.
bool has_only_printable_bytes(std::string_view line) noexcept {
    for (const char character : line) {
        const auto byte = static_cast<unsigned char>(character);
        if (byte < 0x20 || byte > 0x7E) {
            return false;
        }
    }
    return true;
}

/// True when the line is a comment: "#" alone, or "#" followed by text that
/// does not end with a space.
bool is_comment_line(std::string_view line) noexcept {
    return !line.empty() && line.front() == '#' && (line.size() == 1 || line.back() != ' ');
}

/// Reads a line of the form "K DIGITS" for the key K, with the checks of the
/// keyed number rule in their order.
Outcome read_keyed_number(std::string_view line, char key, std::uint64_t line_number, NumberText& number) {
    if (line.size() < 2 || line[0] != key || line[1] != ' ') {
        return fail(CertificateProblem::unexpected_line, line_number);
    }
    const std::string_view digits = line.substr(2);
    if (!is_canonical_decimal(digits)) {
        return fail(CertificateProblem::bad_number, line_number);
    }
    if (std::uint64_t{digits.size()} > std::uint64_t{maximum_certificate_digits}) {
        return fail(CertificateProblem::number_too_large, line_number);
    }
    number.digits = digits;
    number.line = line_number;
    return std::nullopt;
}

/// The work units of a step whose n line has digit_count digits.
std::uint64_t step_work(std::uint64_t digit_count) noexcept {
    const std::uint64_t words = (digit_count + digits_per_work_word - 1) / digits_per_work_word;
    return words * words * words;
}

// ### Lines And Grammar ###

/// The states of the grammar.
enum class GrammarState { title, version, number, between, field, after_end };

/// Reads the text line by line, checks each line's length, bytes, line feed
/// and place in the grammar, and keeps the number lines of every step.
/// Converts no number.
class GrammarReader {
public:
    explicit GrammarReader(CertificateText& result) noexcept : result_(result) {}

    /// Checks one complete line, without its line feed.
    Outcome read_line(std::string_view line, std::uint64_t line_number) {
        switch (state_) {
        case GrammarState::title:
            if (line != title_line) {
                return fail(CertificateProblem::wrong_header, line_number);
            }
            state_ = GrammarState::version;
            return std::nullopt;
        case GrammarState::version:
            return read_version(line, line_number);
        case GrammarState::number:
            if (Outcome failure = read_keyed_number(line, 'n', line_number, result_.number)) {
                return failure;
            }
            state_ = GrammarState::between;
            return std::nullopt;
        case GrammarState::between:
            return read_between(line, line_number);
        case GrammarState::field:
            return read_field(line, line_number);
        case GrammarState::after_end:
            break;
        }
        return fail(CertificateProblem::text_after_end, line_number);
    }

    /// True when the end line has been read.
    bool finished() const noexcept {
        return state_ == GrammarState::after_end;
    }

private:
    Outcome read_version(std::string_view line, std::uint64_t line_number) {
        if (line == version_line) {
            state_ = GrammarState::number;
            return std::nullopt;
        }
        const bool other_version = line.size() > version_prefix.size() &&
                                   line.substr(0, version_prefix.size()) == version_prefix &&
                                   is_canonical_decimal(line.substr(version_prefix.size()));
        return fail(other_version ? CertificateProblem::unsupported_version : CertificateProblem::wrong_header,
                    line_number);
    }

    Outcome read_between(std::string_view line, std::uint64_t line_number) {
        if (is_comment_line(line)) {
            return std::nullopt;
        }
        if (last_step_small_) {
            if (line == end_line) {
                state_ = GrammarState::after_end;
                return std::nullopt;
            }
            return fail(CertificateProblem::unexpected_line, line_number);
        }
        if (line == end_line) {
            return fail(CertificateProblem::missing_small_step, line_number);
        }
        if (line == ecpp_header) {
            start_step(StepKind::ecpp, line_number);
        } else if (line == pocklington_header) {
            start_step(StepKind::pocklington, line_number);
        } else if (line == small_header) {
            start_step(StepKind::small, line_number);
        } else {
            // This also covers a line that starts with "#" and ends with a space.
            return fail(CertificateProblem::unexpected_line, line_number);
        }
        return std::nullopt;
    }

    void start_step(StepKind kind, std::uint64_t line_number) {
        current_ = StepText{};
        current_.kind = kind;
        current_.header_line = line_number;
        field_index_ = 0;
        state_ = GrammarState::field;
    }

    Outcome read_field(std::string_view line, std::uint64_t line_number) {
        const std::string_view keys = keys_of(current_.kind);
        NumberText& field = current_.fields[field_index_];
        if (Outcome failure = read_keyed_number(line, keys[field_index_], line_number, field)) {
            return failure;
        }
        ++field_index_;
        if (field_index_ < keys.size()) {
            return std::nullopt;
        }

        // The step is complete.
        if (current_.kind != StepKind::small) {
            result_.work += step_work(std::uint64_t{current_.fields[0].digits.size()});
        }
        if (result_.step_count < maximum_kept_steps) {
            result_.steps.push_back(current_);
        }
        ++result_.step_count;
        last_step_small_ = current_.kind == StepKind::small;
        state_ = GrammarState::between;
        return std::nullopt;
    }

    CertificateText& result_;
    GrammarState state_ = GrammarState::title;
    StepText current_;
    std::size_t field_index_ = 0;
    bool last_step_small_ = false;
};

/// Stages 1 and 2: the size of the text, then each line's length, bytes,
/// line feed and grammar, in one pass from the first line to the last.
Outcome read_certificate_text(std::string_view text, CertificateText& result) {
    // ### Size ###
    if (std::uint64_t{text.size()} > std::uint64_t{maximum_certificate_bytes}) {
        return fail(CertificateProblem::too_large, 0);
    }
    if (text.empty()) {
        return fail(CertificateProblem::wrong_header, 1);
    }

    // ### Lines ###
    GrammarReader reader(result);
    std::size_t position = 0;
    std::uint64_t line_number = 0;
    while (position < text.size()) {
        ++line_number;
        // Only the first maximum_certificate_line_length + 1 bytes are searched
        // for the line feed, so a very long line is refused without reading it.
        const std::size_t searched = std::min(text.size() - position, maximum_certificate_line_length + 1);
        const std::string_view window = text.substr(position, searched);
        const std::size_t line_feed = window.find('\n');
        if (line_feed == std::string_view::npos && searched > maximum_certificate_line_length) {
            return fail(CertificateProblem::line_too_long, line_number);
        }
        const std::string_view line = line_feed == std::string_view::npos ? window : window.substr(0, line_feed);
        if (!has_only_printable_bytes(line)) {
            return fail(CertificateProblem::bad_character, line_number);
        }
        if (line_feed == std::string_view::npos) {
            return fail(CertificateProblem::missing_line_feed, line_number);
        }
        if (Outcome failure = reader.read_line(line, line_number)) {
            return failure;
        }
        position += line_feed + 1;
    }
    if (!reader.finished()) {
        return fail(CertificateProblem::missing_end, line_number + 1);
    }
    return std::nullopt;
}

// ### Exact Arithmetic ###

/// The value 2^64, used to read the words of a scalar with divide.
BigInteger two_to_the_64() {
    return BigInteger(std::numeric_limits<std::uint64_t>::max()).plus(1);
}

/// (a * b) mod n.
BigInteger multiply_modulo(const BigInteger& a, const BigInteger& b, const BigInteger& n) {
    return a.times(b).modulo(n);
}

/// (a - b) mod n for a and b below n, computed without a negative value.
BigInteger subtract_modulo(const BigInteger& a, const BigInteger& b, const BigInteger& n) {
    return a.plus(n).minus(b).modulo(n);
}

/// The 64-bit words of value, lowest first, read with divide only.
std::vector<std::uint64_t> words_of(const BigInteger& value) {
    const BigInteger word_base = two_to_the_64();
    std::vector<std::uint64_t> words;
    BigInteger rest = value;
    while (rest.bit_length() != 0) {
        BigInteger::DivisionResult division = rest.divide(word_base);
        const std::optional<std::uint64_t> word = division.remainder.to_uint64();
        if (!word.has_value()) {
            throw InternalError("A remainder modulo 2^64 did not fit in 64 bits in the certificate checker.");
        }
        words.push_back(*word);
        rest = std::move(division.quotient);
    }
    return words;
}

/// A point of a curve y^2 = x^3 + ax + b modulo n: the point at infinity O,
/// or (x, y) with 0 <= x, y < n.
struct Point {
    bool infinity = true;
    BigInteger x;
    BigInteger y;
};

/// The curve and the modulus of an elliptic curve step.
struct Curve {
    const BigInteger& a;
    const BigInteger& n;
};

/// P + Q by the exact affine rules of the certificate format. Returns no
/// value when the rules fail: when an inverse modulo n does not exist, or
/// when the points have the same x and y values that are neither equal nor
/// opposite. For a prime n no step fails.
std::optional<Point> add_points(const Point& p, const Point& q, const Curve& curve) {
    const BigInteger& n = curve.n;
    if (p.infinity) {
        return q;
    }
    if (q.infinity) {
        return p;
    }
    BigInteger slope;
    if (p.x != q.x) {
        const BigInteger difference = subtract_modulo(q.x, p.x, n);
        const std::optional<BigInteger> inverse = inverse_modulo(difference, n);
        if (!inverse.has_value()) {
            return std::nullopt;
        }
        slope = multiply_modulo(subtract_modulo(q.y, p.y, n), *inverse, n);
    } else if (p.y.plus(q.y).modulo(n).bit_length() == 0) {
        // Opposite points, tested before doubling, so that y = 0 gives O.
        return Point{};
    } else if (p.y == q.y) {
        const BigInteger twice_y = p.y.times(2).modulo(n);
        const std::optional<BigInteger> inverse = inverse_modulo(twice_y, n);
        if (!inverse.has_value()) {
            return std::nullopt;
        }
        const BigInteger numerator = multiply_modulo(p.x, p.x, n).times(3).plus(curve.a).modulo(n);
        slope = multiply_modulo(numerator, *inverse, n);
    } else {
        return std::nullopt;
    }
    Point sum;
    sum.infinity = false;
    sum.x = subtract_modulo(subtract_modulo(multiply_modulo(slope, slope, n), p.x, n), q.x, n);
    sum.y = subtract_modulo(multiply_modulo(slope, subtract_modulo(p.x, sum.x, n), n), p.y, n);
    return sum;
}

/// k * P by doubling and adding from the most significant bit of k, with
/// add_points for every step. Returns no value when any step fails.
std::optional<Point> multiply_point(const BigInteger& k, const Point& p, const Curve& curve) {
    const std::vector<std::uint64_t> words = words_of(k);
    Point result;
    for (std::size_t word_index = words.size(); word_index-- > 0;) {
        for (unsigned bit = 64; bit-- > 0;) {
            std::optional<Point> doubled = add_points(result, result, curve);
            if (!doubled.has_value()) {
                return std::nullopt;
            }
            result = std::move(*doubled);
            if (((words[word_index] >> bit) & 1u) != 0) {
                std::optional<Point> sum = add_points(result, p, curve);
                if (!sum.has_value()) {
                    return std::nullopt;
                }
                result = std::move(*sum);
            }
        }
    }
    return result;
}

// ### Steps ###

/// The numbers of one step after conversion, with the lines they came from.
struct Step {
    StepKind kind = StepKind::small;
    std::array<BigInteger, 7> values{};
    std::array<std::uint64_t, 7> lines{};

    const BigInteger& value(char key) const noexcept {
        return values[index_of(key)];
    }

    std::uint64_t line(char key) const noexcept {
        return lines[index_of(key)];
    }

private:
    std::size_t index_of(char key) const noexcept {
        const std::size_t index = keys_of(kind).find(key);
        return index == std::string_view::npos ? 0 : index;
    }
};

/// Converts digits that passed the grammar. A conversion that fails anyway
/// is reported as bad_number on that line rather than thrown.
Outcome convert(const NumberText& number, BigInteger& value) {
    try {
        value = BigInteger::from_decimal(number.digits, conversion_maximum_bits);
    } catch (const InvalidNumberError&) {
        return fail(CertificateProblem::bad_number, number.line);
    } catch (const std::length_error&) {
        return fail(CertificateProblem::bad_number, number.line);
    }
    return std::nullopt;
}

/// The cheap checks of an elliptic curve step, in table order. pending is
/// set to the check in progress, so that an arithmetic error is reported as
/// that check's problem.
Outcome check_ecpp_cheap(const Step& step, const BigInteger& link, Failure& pending) {
    const BigInteger& n = step.value('n');
    const BigInteger& a = step.value('a');
    const BigInteger& b = step.value('b');
    const BigInteger& m = step.value('m');
    const BigInteger& q = step.value('q');
    const BigInteger& x = step.value('x');
    const BigInteger& y = step.value('y');

    pending = fail(CertificateProblem::wrong_number, step.line('n'));
    if (n != link) {
        return pending;
    }
    pending = fail(CertificateProblem::number_too_large, step.line('n'));
    if (std::uint64_t{n.bit_length()} > std::uint64_t{maximum_certificate_bits}) {
        return pending;
    }
    pending = fail(CertificateProblem::value_out_of_range, step.line('n'));
    if (n.bit_length() <= small_step_bits) {
        return pending;
    }
    pending = fail(CertificateProblem::not_coprime_to_6, step.line('n'));
    const std::optional<std::uint64_t> remainder_6 = n.modulo(BigInteger(6)).to_uint64();
    if (!remainder_6.has_value() || (*remainder_6 != 1 && *remainder_6 != 5)) {
        return pending;
    }
    for (const char key : {'a', 'b', 'x', 'y'}) {
        pending = fail(CertificateProblem::value_out_of_range, step.line(key));
        if (step.value(key) >= n) {
            return pending;
        }
    }
    pending = fail(CertificateProblem::value_out_of_range, step.line('q'));
    if (q < BigInteger(2) || q >= n) {
        return pending;
    }

    pending = fail(CertificateProblem::singular_curve, step.line('a'));
    const BigInteger four_a_cubed = multiply_modulo(multiply_modulo(a, a, n), a, n).times(4);
    const BigInteger twenty_seven_b_squared = multiply_modulo(b, b, n).times(27);
    const BigInteger discriminant = four_a_cubed.plus(twenty_seven_b_squared).modulo(n);
    if (gcd(discriminant, n) != BigInteger(1)) {
        return pending;
    }

    pending = fail(CertificateProblem::point_not_on_curve, step.line('x'));
    const BigInteger left = multiply_modulo(y, y, n);
    const BigInteger right = multiply_modulo(multiply_modulo(x, x, n), x, n).plus(multiply_modulo(a, x, n)).plus(b).modulo(n);
    if (left != right) {
        return pending;
    }

    pending = fail(CertificateProblem::order_out_of_range, step.line('m'));
    const BigInteger n_plus_1 = n.plus(1);
    const BigInteger distance = m <= n_plus_1 ? n_plus_1.minus(m) : m.minus(n_plus_1);
    if (distance.times(distance) > n.times(4)) {
        return pending;
    }

    pending = fail(CertificateProblem::q_does_not_divide_m, step.line('q'));
    if (m.modulo(q).bit_length() != 0) {
        return pending;
    }

    pending = fail(CertificateProblem::q_too_large, step.line('q'));
    if (m < q.times(2)) {
        return pending;
    }

    // q > (n^(1/4) + 1)^2, in integers: (q - 1)^2 > n and ((q - 1)^2 - n)^2 > 16nq.
    pending = fail(CertificateProblem::q_too_small, step.line('q'));
    const BigInteger q_minus_1 = q.minus(1);
    const BigInteger q_minus_1_squared = q_minus_1.times(q_minus_1);
    if (q_minus_1_squared <= n) {
        return pending;
    }
    const BigInteger excess = q_minus_1_squared.minus(n);
    if (excess.times(excess) <= n.times(q).times(16)) {
        return pending;
    }
    return std::nullopt;
}

/// The expensive checks of an elliptic curve step: R = (m/q)P is not O and
/// qR is O, with the exact point arithmetic.
Outcome check_ecpp_expensive(const Step& step, Failure& pending) {
    const BigInteger& n = step.value('n');
    const BigInteger& m = step.value('m');
    const BigInteger& q = step.value('q');
    const Curve curve{step.value('a'), n};
    Point point;
    point.infinity = false;
    point.x = step.value('x');
    point.y = step.value('y');

    pending = fail(CertificateProblem::point_arithmetic_failed, step.line('x'));
    const std::optional<Point> r = multiply_point(m.divided_by(q), point, curve);
    if (!r.has_value()) {
        return pending;
    }
    if (r->infinity) {
        return fail(CertificateProblem::point_order_wrong, step.line('m'));
    }
    const std::optional<Point> s = multiply_point(q, *r, curve);
    if (!s.has_value()) {
        return pending;
    }
    if (!s->infinity) {
        return fail(CertificateProblem::point_order_wrong, step.line('q'));
    }
    return std::nullopt;
}

/// The cheap checks of a Pocklington step, in table order.
Outcome check_pocklington_cheap(const Step& step, const BigInteger& link, Failure& pending) {
    const BigInteger& n = step.value('n');
    const BigInteger& q = step.value('q');
    const BigInteger& a = step.value('a');

    pending = fail(CertificateProblem::wrong_number, step.line('n'));
    if (n != link) {
        return pending;
    }
    pending = fail(CertificateProblem::number_too_large, step.line('n'));
    if (std::uint64_t{n.bit_length()} > std::uint64_t{maximum_certificate_bits}) {
        return pending;
    }
    pending = fail(CertificateProblem::value_out_of_range, step.line('n'));
    if (n.bit_length() <= small_step_bits) {
        return pending;
    }
    pending = fail(CertificateProblem::pocklington_failed, step.line('n'));
    if (n.modulo(BigInteger(2)).bit_length() == 0) {
        return pending;
    }

    // q >= 2, q divides n - 1, 2q <= n - 1 and (q + 1)^2 > n.
    pending = fail(CertificateProblem::pocklington_failed, step.line('q'));
    const BigInteger n_minus_1 = n.minus(1);
    if (q < BigInteger(2) || n_minus_1.modulo(q).bit_length() != 0 || q.times(2) > n_minus_1) {
        return pending;
    }
    const BigInteger q_plus_1 = q.plus(1);
    if (q_plus_1.times(q_plus_1) <= n) {
        return pending;
    }

    pending = fail(CertificateProblem::value_out_of_range, step.line('a'));
    if (a < BigInteger(2) || a > n.minus(2)) {
        return pending;
    }
    return std::nullopt;
}

/// The expensive check of a Pocklington step: a^(n-1) = 1 (mod n) and
/// gcd(a^((n-1)/q) - 1, n) = 1. The cheap checks have shown that q divides
/// n - 1, so a^(n-1) is the q-th power of t = a^((n-1)/q); computing it that
/// way keeps the two exponents together about as long as n - 1. The identity
/// holds modulo any n, so a composite number is judged exactly as before.
Outcome check_pocklington_expensive(const Step& step, Failure& pending) {
    const BigInteger& n = step.value('n');
    const BigInteger& q = step.value('q');
    const BigInteger& a = step.value('a');
    pending = fail(CertificateProblem::pocklington_failed, step.line('a'));
    const BigInteger partial = power_modulo(a, n.minus(1).divided_by(q), n);
    if (power_modulo(partial, q, n) != BigInteger(1)) {
        return pending;
    }
    if (gcd(subtract_modulo(partial, BigInteger(1), n), n) != BigInteger(1)) {
        return pending;
    }
    return std::nullopt;
}

/// True when the odd number n, from 5 to 2^64 - 1, passes the strong test to
/// base.
bool passes_strong_test(const BigInteger& n, std::uint64_t n_value, std::uint64_t base) {
    std::uint64_t odd_part = n_value - 1;
    unsigned two_power = 0;
    while ((odd_part & 1u) == 0) {
        odd_part >>= 1;
        ++two_power;
    }
    const BigInteger n_minus_1 = n.minus(1);
    BigInteger power = power_modulo(BigInteger(base), BigInteger(odd_part), n);
    if (power == BigInteger(1) || power == n_minus_1) {
        return true;
    }
    for (unsigned squaring = 1; squaring < two_power; ++squaring) {
        power = multiply_modulo(power, power, n);
        if (power == n_minus_1) {
            return true;
        }
    }
    return false;
}

/// The checks of a small step: the link, 2 <= n < 2^64, and the strong test
/// to every base of small_step_bases.
Outcome check_small(const Step& step, const BigInteger& link, Failure& pending) {
    const BigInteger& n = step.value('n');
    pending = fail(CertificateProblem::wrong_number, step.line('n'));
    if (n != link) {
        return pending;
    }
    pending = fail(CertificateProblem::value_out_of_range, step.line('n'));
    const std::optional<std::uint64_t> value = n.to_uint64();
    if (!value.has_value() || *value < 2) {
        return pending;
    }
    pending = fail(CertificateProblem::small_step_not_prime, step.line('n'));
    if (*value == 2 || *value == 3) {
        return std::nullopt;
    }
    if ((*value & 1u) == 0) {
        return pending;
    }
    for (const std::uint64_t base : small_step_bases) {
        const std::uint64_t reduced = base % *value;
        if (reduced != 0 && !passes_strong_test(n, *value, reduced)) {
            return pending;
        }
    }
    return std::nullopt;
}

/// Runs one group of checks and maps an arithmetic error to the problem of
/// the check in progress, so that no text makes the checker throw.
/// std::bad_alloc and InternalError still propagate.
template <typename Checks>
Outcome run_checks(Checks&& checks, Failure& pending) {
    try {
        return checks();
    } catch (const std::length_error&) {
        return pending;
    } catch (const std::domain_error&) {
        return pending;
    } catch (const InvalidNumberError&) {
        return pending;
    }
}

// ### The Whole Check ###

/// Stages 3 to 5 of the check, after the grammar passed: the work bound, the
/// conversion with the cheap checks of every step, and the expensive checks.
Outcome check_steps(const CertificateText& text, const BigInteger* expected, BigInteger& proven) {
    // ### Work ###
    if (text.work > maximum_certificate_work) {
        return fail(CertificateProblem::too_much_work, 0);
    }

    // ### Number And Step Count ###
    BigInteger number;
    if (Outcome failure = convert(text.number, number)) {
        return failure;
    }
    if (expected != nullptr && number != *expected) {
        return fail(CertificateProblem::wrong_number, text.number.line);
    }
    if (std::uint64_t{number.bit_length()} > std::uint64_t{maximum_certificate_bits}) {
        return fail(CertificateProblem::number_too_large, text.number.line);
    }
    const std::uint64_t allowed_steps = std::max<std::uint64_t>(1, std::uint64_t{number.bit_length()});
    if (text.step_count > allowed_steps) {
        // allowed_steps is at most maximum_certificate_bits here, so that step is kept.
        return fail(CertificateProblem::too_many_steps, text.steps[static_cast<std::size_t>(allowed_steps)].header_line);
    }

    // ### Cheap Checks ###
    std::vector<Step> steps;
    steps.reserve(text.steps.size());
    BigInteger link = number;
    for (const StepText& step_text : text.steps) {
        Step step;
        step.kind = step_text.kind;
        const std::size_t field_count = keys_of(step.kind).size();
        for (std::size_t index = 0; index < field_count; ++index) {
            step.lines[index] = step_text.fields[index].line;
            if (Outcome failure = convert(step_text.fields[index], step.values[index])) {
                return failure;
            }
        }
        Failure pending;
        const Outcome failure = run_checks(
            [&]() -> Outcome {
                switch (step.kind) {
                case StepKind::ecpp:
                    return check_ecpp_cheap(step, link, pending);
                case StepKind::pocklington:
                    return check_pocklington_cheap(step, link, pending);
                case StepKind::small:
                    break;
                }
                return check_small(step, link, pending);
            },
            pending);
        if (failure.has_value()) {
            return failure;
        }
        if (step.kind != StepKind::small) {
            link = step.value('q');
        }
        steps.push_back(std::move(step));
    }

    // ### Expensive Checks ###
    for (const Step& step : steps) {
        if (step.kind == StepKind::small) {
            continue;
        }
        Failure pending;
        const Outcome failure = run_checks(
            [&]() -> Outcome {
                return step.kind == StepKind::ecpp ? check_ecpp_expensive(step, pending)
                                                   : check_pocklington_expensive(step, pending);
            },
            pending);
        if (failure.has_value()) {
            return failure;
        }
    }
    proven = std::move(number);
    return std::nullopt;
}

CertificateCheck check_certificate(std::string_view text, const BigInteger* expected) {
    CertificateCheck check;
    CertificateText certificate;
    Outcome failure = read_certificate_text(text, certificate);
    BigInteger proven;
    if (!failure.has_value()) {
        failure = check_steps(certificate, expected, proven);
    }
    if (failure.has_value()) {
        check.valid = false;
        check.problem = failure->problem;
        check.line = failure->line;
        return check;
    }
    check.valid = true;
    check.problem = CertificateProblem::none;
    check.line = 0;
    check.n = std::move(proven);
    return check;
}

} // namespace

CertificateCheck check_primality_certificate(std::string_view text, const BigInteger& n) {
    return check_certificate(text, &n);
}

CertificateCheck check_primality_certificate(std::string_view text) {
    return check_certificate(text, nullptr);
}

} // namespace prime_capacitor
