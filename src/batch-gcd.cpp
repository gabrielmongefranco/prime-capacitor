/*
This file is part of Prime Capacitor
batch-gcd.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-06
Summary: Internal batch greatest common divisors for the public key audit: the
         product tree, the remainder tree, the reciprocal by Newton's
         method, and the remainder by Barrett's method, reduced from the top
         for values that are much larger than the divisor.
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

#include "batch-gcd.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {
namespace {

/// The most unit corrections that reciprocal_of accepts after its Newton
/// step. The step leaves an error of well under one unit, plus the rounding
/// of two floors, so more than a few corrections would mean a defect.
constexpr unsigned maximum_reciprocal_corrections = 8;

/// The most subtractions of the divisor that one Barrett step needs: the
/// quotient estimate of algorithm 14.42 is never more than 2 too small.
constexpr unsigned maximum_barrett_subtractions = 2;

// ### Helpers ###

Words normalized(const Words& value) {
    Words copy = value;
    while (!copy.empty() && copy.back() == 0) {
        copy.pop_back();
    }
    return copy;
}

std::size_t bits_of(const Words& value) noexcept {
    return bit_length_of_words(value.data(), value.size());
}

/// 2^exponent as words.
Words power_of_two(std::size_t exponent) {
    Words result(exponent / 64 + 1, 0);
    result.back() = Word{1} << (exponent % 64);
    return result;
}

/// The count bits of value that start at bit low, as a normalized number.
/// Only the words that hold those bits are read, so taking many pieces of a
/// very long value costs time in proportion to the pieces, not to the value.
Words bit_slice(const Words& value, std::size_t low, std::size_t count) {
    const std::size_t first_word = low / 64;
    if (count == 0 || first_word >= value.size()) {
        return Words();
    }
    const unsigned offset = static_cast<unsigned>(low % 64);
    const std::size_t word_count = (count + 63) / 64;
    Words result(word_count, 0);
    for (std::size_t i = 0; i < word_count; ++i) {
        const std::size_t source = first_word + i;
        if (source >= value.size()) {
            break;
        }
        Word piece = value[source] >> offset;
        if (offset != 0 && source + 1 < value.size()) {
            piece |= value[source + 1] << (64 - offset);
        }
        result[i] = piece;
    }
    const unsigned top_bits = static_cast<unsigned>(count % 64);
    if (top_bits != 0) {
        result.back() &= (Word{1} << top_bits) - 1;
    }
    while (!result.empty() && result.back() == 0) {
        result.pop_back();
    }
    return result;
}

/// True when the low count bits of value are not all zero.
bool has_low_bits(const Words& value, std::size_t count) noexcept {
    const std::size_t whole_words = std::min(count / 64, value.size());
    for (std::size_t i = 0; i < whole_words; ++i) {
        if (value[i] != 0) {
            return true;
        }
    }
    const unsigned extra = static_cast<unsigned>(count % 64);
    if (extra != 0 && whole_words < value.size()) {
        return (value[whole_words] & ((Word{1} << extra) - 1)) != 0;
    }
    return false;
}

[[noreturn]] void report_defect(const char* what) {
    throw InternalError(std::string("The batch greatest common divisor code found a defect in itself: ") + what +
                        " Please report this as a bug.");
}

/// One step of Barrett's method: x mod d for x below 2^(2k), where k is the
/// bit length of d and reciprocal is floor(2^(2k) / d).
Words barrett_step(const Words& x, const Words& d, const Words& reciprocal, std::size_t k) {
    if (compare(x, d) < 0) {
        return normalized(x);
    }
    const Words estimate = shift_right(multiply(shift_right(x, k - 1), reciprocal), k + 1);
    const Words product = multiply(estimate, d);
    if (compare(product, x) > 0) {
        report_defect("a Barrett quotient estimate was too large, so the reciprocal does not match the divisor.");
    }
    Words remainder = subtract(x, product);
    for (unsigned step = 0; compare(remainder, d) >= 0; ++step) {
        if (step == maximum_barrett_subtractions) {
            report_defect("a Barrett step needed a third subtraction.");
        }
        remainder = subtract(remainder, d);
    }
    return remainder;
}

} // namespace

// ### Reciprocals and Remainders ###

Words reciprocal_of(const Words& d, std::size_t threshold) {
    const Words divisor = normalized(d);
    if (divisor.empty()) {
        throw std::domain_error("The divisor is zero. Use a divisor other than zero.");
    }
    const std::size_t k = bits_of(divisor);
    const Words limit = power_of_two(2 * k);
    // h bits of the divisor give a first estimate good to about h - 2 bits,
    // and one Newton step doubles that to about 2h - 4 bits, which is more
    // than k + 60 bits, so only a few unit corrections remain.
    const std::size_t top_bits = (k + 1) / 2 + 32;
    if (divisor.size() < threshold || top_bits >= k) {
        return divide(limit, divisor).quotient;
    }

    // ### First Estimate From The Top Bits ###
    // X0 = R * 2^s, where R is the reciprocal of the top h bits of d and
    // s = k - h. Every product with X0 is formed with the shorter R and then
    // shifted, which halves the length of one factor.
    const std::size_t shift = k - top_bits;
    const Words top_reciprocal = reciprocal_of(shift_right(divisor, shift), threshold);
    Words estimate = shift_left(top_reciprocal, shift);
    const Words scaled_limit = power_of_two(2 * k - shift);
    const Words short_product = multiply(divisor, top_reciprocal);

    // ### One Newton Step ###
    // X1 = X0 + X0 (2^(2k) - d X0) / 2^(2k), with the correction rounded
    // away from X0. With d X0 = (d R) 2^s, the correction equals
    // R (2^(2k - s) - d R) / 2^(2h). check is d * X1, built from d R and
    // d times the correction instead of a full product.
    const std::size_t correction_shift = 2 * top_bits;
    Words check;
    if (compare(short_product, scaled_limit) <= 0) {
        const Words correction =
            shift_right(multiply(top_reciprocal, subtract(scaled_limit, short_product)), correction_shift);
        estimate = add(estimate, correction);
        check = add(shift_left(short_product, shift), multiply(divisor, correction));
    } else {
        const Words scaled = multiply(top_reciprocal, subtract(short_product, scaled_limit));
        Words correction = shift_right(scaled, correction_shift);
        if (has_low_bits(scaled, correction_shift)) {
            correction = add(correction, Words{1});
        }
        if (compare(correction, estimate) > 0) {
            report_defect("a Newton step for a reciprocal went below zero.");
        }
        estimate = subtract(estimate, correction);
        check = subtract(shift_left(short_product, shift), multiply(divisor, correction));
    }

    // ### Exact Correction ###
    unsigned corrections = 0;
    while (compare(check, limit) > 0) {
        if (++corrections > maximum_reciprocal_corrections) {
            report_defect("a reciprocal needed more corrections than its error allows.");
        }
        estimate = subtract(estimate, Words{1});
        check = subtract(check, divisor);
    }
    for (Words next = add(check, divisor); compare(next, limit) <= 0; next = add(check, divisor)) {
        if (++corrections > maximum_reciprocal_corrections) {
            report_defect("a reciprocal needed more corrections than its error allows.");
        }
        estimate = add(estimate, Words{1});
        check = std::move(next);
    }
    return estimate;
}

Words remainder_by_reciprocal(const Words& x, const Words& d, const Words& reciprocal, std::size_t threshold) {
    const Words divisor = normalized(d);
    if (divisor.empty()) {
        throw std::domain_error("The divisor is zero. Use a divisor other than zero.");
    }
    if (divisor.size() < threshold) {
        return divide(x, divisor).remainder;
    }
    if (compare(x, divisor) < 0) {
        return normalized(x);
    }
    const std::size_t k = bits_of(divisor);
    const std::size_t length = bits_of(x);
    if (length <= 2 * k) {
        return barrett_step(x, divisor, reciprocal, k);
    }

    // ### Reduce From The Top, k Bits At A Time ###
    // x is cut into pieces of k bits. The top two pieces together are below
    // 2^(2k); after that, each remainder is below 2^k, so the remainder times
    // 2^k plus the next piece is below 2^(2k) as well.
    const std::size_t piece_count = (length + k - 1) / k;
    const std::size_t top_start = (piece_count - 2) * k;
    Words remainder = barrett_step(bit_slice(x, top_start, length - top_start), divisor, reciprocal, k);
    for (std::size_t piece = piece_count - 2; piece-- > 0;) {
        const Words value = add(shift_left(remainder, k), bit_slice(x, piece * k, k));
        remainder = barrett_step(value, divisor, reciprocal, k);
    }
    return remainder;
}

// ### Batch Greatest Common Divisors ###

std::vector<Words> batch_gcd_words(const std::vector<Words>& values) {
    // ### Validate Inputs ###
    for (const Words& value : values) {
        if (bits_of(value) == 0) {
            throw std::invalid_argument("A number given to the batch greatest common divisor is 0. Give numbers of 1 "
                                        "or more.");
        }
    }
    if (values.empty()) {
        return {};
    }
    if (values.size() == 1) {
        // The product of all the other numbers is 1.
        return {Words{1}};
    }

    // ### Build The Product Tree ###
    // Sorting by bit length puts numbers of similar size next to each other,
    // so most nodes multiply two factors of similar size.
    std::vector<std::size_t> order(values.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&values](std::size_t a, std::size_t b) {
        return bits_of(values[a]) < bits_of(values[b]);
    });
    std::vector<std::vector<Words>> levels;
    levels.emplace_back();
    levels.back().reserve(values.size());
    for (const std::size_t index : order) {
        levels.back().push_back(normalized(values[index]));
    }
    while (levels.back().size() > 1) {
        const std::vector<Words>& below = levels.back();
        std::vector<Words> above;
        above.reserve((below.size() + 1) / 2);
        for (std::size_t i = 0; i < below.size(); i += 2) {
            // A node without a partner is copied to the level above unchanged.
            above.push_back(i + 1 < below.size() ? multiply(below[i], below[i + 1]) : below[i]);
        }
        levels.push_back(std::move(above));
    }

    // ### Build The Remainder Tree From The Root Down ###
    // The remainder at the root is the product itself. Each node then takes
    // its parent's remainder modulo the square of its own value, so the
    // remainder at a leaf n is the product modulo n^2.
    std::vector<Words> remainders = std::move(levels.back());
    levels.pop_back();
    while (!levels.empty()) {
        const std::vector<Words>& level = levels.back();
        std::vector<Words> next(level.size());
        for (std::size_t i = 0; i < level.size(); ++i) {
            const Words& parent_remainder = remainders[i / 2];
            if (i + 1 == level.size() && i % 2 == 0) {
                // A node copied up unchanged equals its parent, so the
                // parent's remainder is already reduced modulo its square.
                next[i] = parent_remainder;
                continue;
            }
            const Words square_value = square(level[i]);
            if (compare(parent_remainder, square_value) < 0) {
                // Already reduced, as for the larger child of the root,
                // whose square is above the whole product.
                next[i] = parent_remainder;
                continue;
            }
            const Words reciprocal = reciprocal_of(square_value);
            next[i] = remainder_by_reciprocal(parent_remainder, square_value, reciprocal);
        }
        remainders = std::move(next);
        if (levels.size() > 1) {
            levels.pop_back();
        } else {
            break;
        }
    }

    // ### Read The Answers At The Leaves ###
    const std::vector<Words>& leaves = levels.back();
    std::vector<Words> answers(values.size());
    for (std::size_t i = 0; i < leaves.size(); ++i) {
        DivisionResult quotient = divide(remainders[i], leaves[i]);
        if (!quotient.remainder.empty()) {
            report_defect("the product modulo the square of a number was not a multiple of the number.");
        }
        answers[order[i]] = gcd(leaves[i], quotient.quotient);
    }
    return answers;
}

} // namespace prime_capacitor::detail
