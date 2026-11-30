/*
This file is part of Prime Capacitor
valuations.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: The exponent of a prime in n!, in C(n, k), in the q-factorial, and
         in the q-binomial coefficient, found with Legendre's formula,
         Kummer's theorem, the multiplicative order, and the
         lifting-the-exponent lemma without building those numbers.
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

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/valuations.hpp"

#include "modular-arithmetic.hpp"
#include "prime-exponents.hpp"

namespace prime_capacitor {
namespace {

// ### Checks ###

void require_prime(std::uint64_t p) {
    if (!is_prime(p)) {
        throw std::invalid_argument("The argument p is not prime. Pass a prime p from 2 through "
                                    "18,446,744,073,709,551,557.");
    }
}

void require_base(std::uint64_t q) {
    if (q < 2) {
        throw std::invalid_argument("The base q is less than 2. Pass a base q of at least 2. For q = 1 the "
                                    "q-factorial is n!, which factorial_exponent covers.");
    }
}

void require_k_at_most_n(std::uint64_t n, std::uint64_t k) {
    if (k > n) {
        throw std::invalid_argument("The argument k is greater than n. Pass a k from 0 through n.");
    }
}

[[noreturn]] void report_internal_defect() {
    throw InternalError("Prime Capacitor computed a prime exponent that failed its own check. This is a defect in "
                        "the library. Please report it.");
}

[[noreturn]] void report_overflow() {
    throw std::overflow_error("The exponent is greater than 2^64 - 1, so it does not fit in the 64-bit result.");
}

std::uint64_t checked_add(std::uint64_t a, std::uint64_t b) {
    if (a > UINT64_MAX - b) {
        report_overflow();
    }
    return a + b;
}

std::uint64_t checked_multiply(std::uint64_t a, std::uint64_t b) {
    if (a != 0 && b > UINT64_MAX / a) {
        report_overflow();
    }
    return a * b;
}

// ### Kummer's Theorem ###

/// The number of carries when a and b are added in base p, for a + b that
/// fits in 64 bits. By Kummer's theorem it is the exponent of p in
/// C(a + b, a). It is computed digit by digit, so it shares no step with
/// Legendre's formula and serves as a check of it.
std::uint64_t count_carries(std::uint64_t a, std::uint64_t b, std::uint64_t p) noexcept {
    std::uint64_t carries = 0;
    std::uint64_t carry = 0;
    while (a != 0 || b != 0 || carry != 0) {
        const std::uint64_t digit_a = a % p;
        const std::uint64_t digit_b = b % p;
        a /= p;
        b /= p;
        // The digits are below p, so a sum of p or more is a carry. The sum is
        // compared against p without adding, because p can be near 2^64.
        carry = digit_a >= p - digit_b - carry ? 1 : 0;
        carries += carry;
    }
    return carries;
}

// ### Multiplicative Order ###

/// The order of residue modulo the odd prime p, for residue from 1 to p - 1.
std::uint64_t order_modulo_odd_prime(std::uint64_t residue, std::uint64_t p) {
    if (residue == 1) {
        return 1;
    }
    const detail::OddModulusArithmetic arithmetic(p);
    const std::uint64_t base = arithmetic.to_form(residue);
    // The order divides p - 1. Removing each prime f from r while
    // a^(r / f) = 1 leaves the smallest such r, because the r values with
    // a^r = 1 are exactly the multiples of the order.
    std::uint64_t order = p - 1;
    for (const PrimeFactor& found : factor(p - 1)) {
        while (order % found.prime == 0 && arithmetic.power(base, order / found.prime) == arithmetic.one()) {
            order /= found.prime;
        }
    }
    if (arithmetic.power(base, order) != arithmetic.one()) {
        report_internal_defect();
    }
    return order;
}

// ### Blocks Of The q-Factorial ###

// The method comes from GitHub issue #8 of this project, comment
// 7250565839, section 2 ("Query prime exponents without building the
// number"), and the q_factorial_valuation function of experiments/valuations.py
// in comment 7250677165:
// https://github.com/gabrielmongefranco/prime-capacitor/issues/8#issuecomment-7250565839
//
// For a prime p that does not divide q, p divides R_j(q) = (q^j - 1) / (q - 1)
// only when j is a multiple of a block length r, and then for j = r t the
// exponent of p in R_j is e + v_p(t), where e is the exponent of p in R_r(q).
// Each case follows from the lifting-the-exponent lemma:
// - p = 2 (so q is odd): R_j is a sum of j odd numbers, so it is odd for odd
//   j, and v_2(R_j) = v_2(q + 1) + v_2(j) - 1 for even j. So r = 2 and
//   e = v_2(q + 1), since v_2(2t) - 1 = v_2(t).
// - p odd and dividing q - 1: v_p(q^j - 1) = v_p(q - 1) + v_p(j), so
//   v_p(R_j) = v_p(j). So r = 1 and e = 0.
// - any other odd p: p divides q^j - 1 exactly when the order r of q modulo
//   p divides j, and v_p(q^(r t) - 1) = v_p(q^r - 1) + v_p(t). p does not
//   divide q - 1, so v_p(R_j) = v_p(q^j - 1) and e = v_p(q^r - 1).
// Summing over j from 1 to n gives m e + v_p(m!) with m = floor(n / r). For
// p = 2 this equals the form v_2(n!) + floor(n / 2) (v_2(q + 1) - 1) used in
// issue #8, because v_2(n!) = floor(n / 2) + v_2(floor(n / 2)!).

/// How the prime p divides the numbers R_j(q). block_length is 0 when p
/// divides q, and then p divides no R_j.
struct RepunitBlocks {
    std::uint64_t q;
    std::uint64_t p;
    std::uint64_t block_length;
};

/// Finds the block length for q of at least 2 and a prime p. Factors p - 1
/// only in the last case of the list above.
RepunitBlocks find_repunit_blocks(std::uint64_t q, std::uint64_t p) {
    const std::uint64_t residue = q % p;
    if (residue == 0) {
        return {q, p, 0};
    }
    if (p == 2) {
        return {q, p, 2};
    }
    return {q, p, order_modulo_odd_prime(residue, p)};
}

/// The exponent e of p in R_r(q), for a block length r that is not 0.
std::uint64_t exponent_per_block(const RepunitBlocks& blocks) {
    if (blocks.p == 2) {
        // v_2(q + 1), found without computing q + 1, which overflows for
        // q = 2^64 - 1.
        return detail::exponent_of_prime_in_power_plus_or_minus_one(blocks.q, 1, 2, true);
    }
    if (blocks.block_length == 1) {
        return 0;
    }
    return detail::exponent_of_prime_in_power_plus_or_minus_one(blocks.q, blocks.block_length, blocks.p, false);
}

} // namespace

// ### Public Functions ###

std::uint64_t factorial_exponent(std::uint64_t n, std::uint64_t p) {
    require_prime(p);
    return detail::factorial_exponent_of_prime(n, p);
}

std::uint64_t binomial_exponent(std::uint64_t n, std::uint64_t k, std::uint64_t p) {
    require_prime(p);
    require_k_at_most_n(n, k);
    const std::uint64_t in_n = detail::factorial_exponent_of_prime(n, p);
    const std::uint64_t in_k = detail::factorial_exponent_of_prime(k, p);
    const std::uint64_t in_rest = detail::factorial_exponent_of_prime(n - k, p);
    // C(n, k) is an integer, so the exponent in n! covers the other two.
    if (in_k > in_n || in_rest > in_n - in_k) {
        report_internal_defect();
    }
    const std::uint64_t answer = in_n - in_k - in_rest;
    if (answer != count_carries(k, n - k, p)) {
        report_internal_defect();
    }
    return answer;
}

std::uint64_t multiplicative_order_modulo_prime(std::uint64_t a, std::uint64_t p) {
    require_prime(p);
    const std::uint64_t residue = a % p;
    if (residue == 0) {
        throw std::invalid_argument("The argument a is a multiple of p, so no power of a is 1 modulo p. Pass an a "
                                    "that p does not divide.");
    }
    if (p == 2) {
        return 1;
    }
    return order_modulo_odd_prime(residue, p);
}

std::uint64_t q_factorial_exponent(std::uint64_t q, std::uint64_t n, std::uint64_t p) {
    require_base(q);
    require_prime(p);
    if (q % p == 0 || n < 2) {
        return 0;
    }
    const RepunitBlocks blocks = find_repunit_blocks(q, p);
    const std::uint64_t block_count = n / blocks.block_length;
    if (block_count == 0) {
        return 0;
    }
    const std::uint64_t per_block = exponent_per_block(blocks);
    return checked_add(checked_multiply(block_count, per_block),
                       detail::factorial_exponent_of_prime(block_count, p));
}

std::uint64_t q_binomial_exponent(std::uint64_t q, std::uint64_t n, std::uint64_t k, std::uint64_t p) {
    require_base(q);
    require_prime(p);
    require_k_at_most_n(n, k);
    if (q % p == 0 || k == 0 || k == n) {
        return 0;
    }
    const RepunitBlocks blocks = find_repunit_blocks(q, p);
    const std::uint64_t blocks_in_n = n / blocks.block_length;
    const std::uint64_t blocks_in_k = k / blocks.block_length;
    const std::uint64_t blocks_in_rest = (n - k) / blocks.block_length;
    // floor(x + y) - floor(x) - floor(y) is 0 or 1 for x, y >= 0, so extra_block
    // is 0 or 1. Write a, b, c for the three block counts. Since a >= b + c, the
    // exponent of p in a! is at least the exponent in (b + c)!, which is at least
    // the exponents in b! and c! added together, because C(b + c, b) is an
    // integer. So in_n - in_k - in_rest cannot go below 0.
    const std::uint64_t extra_block = blocks_in_n - blocks_in_k - blocks_in_rest;
    const std::uint64_t in_n = detail::factorial_exponent_of_prime(blocks_in_n, p);
    const std::uint64_t in_k = detail::factorial_exponent_of_prime(blocks_in_k, p);
    const std::uint64_t in_rest = detail::factorial_exponent_of_prime(blocks_in_rest, p);
    if (blocks_in_k + blocks_in_rest > blocks_in_n || extra_block > 1 || in_k > in_n ||
        in_rest > in_n - in_k) {
        report_internal_defect();
    }
    const std::uint64_t answer = in_n - in_k - in_rest;
    if (extra_block == 0) {
        return answer;
    }
    // Here answer is at most 128: the carries of b + c in base p plus the
    // exponent of p in a = b + c + 1. So the sum fits; it is checked anyway.
    return checked_add(answer, exponent_per_block(blocks));
}

} // namespace prime_capacitor
