/*
This file is part of Prime Capacitor
apr-cl-parameters.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Chooses the numbers t and s of the APR-CL test: the list of t
         values, e(t) and its prime factors, and the shrinking of s and t for
         one number.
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

#include "apr-cl-parameters.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

#include "bit-operations.hpp"

namespace prime_capacitor::detail {
namespace {

// ### The List Of t ###

// Highly divisible numbers whose e(t) grows along the list, from H. Cohen and
// H. W. Lenstra, Jr., section 4, Table 1, and other numbers with many
// divisors. The test takes the first t whose e(t)^2 is larger than n, so each
// entry covers the numbers from the end of the one before it:
//
//   t            largest bit count that every number   largest prime q
//                of that size is covered for            dividing e(t)
//   60           65                                     61
//   180          102                                    181
//   360          127                                    181
//   420          136                                    421
//   840          165                                    421
//   1,260        206                                    631
//   1,680        222                                    421
//   2,520        270                                    2,521
//   5,040        346                                    2,521
//   10,080       426                                    3,361
//   15,120       527                                    15,121
//   25,200       595                                    12,601
//   55,440       708                                    55,441
//   110,880      912                                    110,881
//   166,320      1,042                                  55,441
//   332,640      1,375                                  332,641
//   720,720      1,577                                  180,181
//   1,081,080    1,747                                  540,541
//   1,441,440    2,001                                  180,181
//   2,162,160    2,321                                  540,541
//   3,603,600    2,636                                  1,201,201
//   4,324,320    3,028                                  4,324,321
//   7,207,200    3,283                                  2,402,401
//   8,648,640    3,514                                  4,324,321
//   10,810,800   3,725                                  2,702,701
//   21,621,600   4,761                                  4,324,321
//
// 27,720 and 360,360 are left out because an earlier t has a larger e(t).
// 14,414,400 is left out because e(t) has the prime 14,414,401, whose table of
// discrete logarithms would take 58 MB. The tests recompute every column.
constexpr std::uint64_t t_values[] = {60,      180,     360,     420,      840,      1260,     1680,
                                      2520,    5040,    10080,   15120,    25200,    55440,    110880,
                                      166320,  332640,  720720,  1081080,  1441440,  2162160,  3603600,
                                      4324320, 7207200, 8648640, 10810800, 21621600};

static_assert(std::size(t_values) == apr_cl_t_count, "apr_cl_t_count must match the list of t");

/// The number of times the prime p divides value, which must not be 0.
unsigned valuation(std::uint64_t value, std::uint64_t p) noexcept {
    unsigned count = 0;
    while (value % p == 0) {
        value /= p;
        ++count;
    }
    return count;
}

/// a * b, or std::overflow_error when it does not fit in 64 bits.
std::uint64_t checked_product(std::uint64_t a, std::uint64_t b) {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) {
        throw std::overflow_error("A product in the choice of the APR-CL parameters does not fit in 64 bits.");
    }
    return a * b;
}

/// The greatest common divisor of two 64-bit numbers.
std::uint64_t gcd_64(std::uint64_t a, std::uint64_t b) noexcept {
    while (b != 0) {
        const std::uint64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

/// Every divisor of value, in increasing order, from its prime factors.
std::vector<std::uint64_t> divisors_of(std::uint64_t value) {
    std::vector<std::uint64_t> divisors{1};
    for (const PrimeFactor& factor : prime_capacitor::factor(value)) {
        const std::size_t previous_count = divisors.size();
        std::uint64_t power = 1;
        for (unsigned exponent = 1; exponent <= factor.exponent; ++exponent) {
            power *= factor.prime;
            for (std::size_t index = 0; index < previous_count; ++index) {
                divisors.push_back(divisors[index] * power);
            }
        }
    }
    std::sort(divisors.begin(), divisors.end());
    return divisors;
}

/// e(t) for every listed t, computed once on the first call. The C++ language
/// makes that first computation safe when several threads call at once.
const std::vector<Words>& listed_e_values() {
    static const std::vector<Words> values = [] {
        std::vector<Words> result;
        result.reserve(apr_cl_t_count);
        for (const std::uint64_t t : t_values) {
            result.push_back(product_of_prime_powers(factor_e_of_t(t)));
        }
        return result;
    }();
    return values;
}

/// True when a^2 > n.
bool square_exceeds(const Words& a, const Words& n) {
    return compare(square(a), n) > 0;
}

} // namespace

std::uint64_t apr_cl_t_value(std::size_t index) {
    if (index >= apr_cl_t_count) {
        throw std::out_of_range("The index of a listed APR-CL t is past the end of the list.");
    }
    return t_values[index];
}

std::vector<PrimePower> factor_e_of_t(std::uint64_t t) {
    if (t == 0 || t % 2 != 0 || t > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("The APR-CL number t must be even, at least 2, and below 2^32.");
    }
    std::vector<PrimePower> factors;
    factors.push_back(PrimePower{2, valuation(t, 2) + 2});
    for (const std::uint64_t divisor : divisors_of(t)) {
        const std::uint64_t q = divisor + 1;
        if (q > 2 && prime_capacitor::is_prime(q)) {
            factors.push_back(PrimePower{q, valuation(t, q) + 1});
        }
    }
    return factors;
}

Words product_of_prime_powers(const std::vector<PrimePower>& factors) {
    Words product{1};
    for (const PrimePower& factor : factors) {
        for (unsigned count = 0; count < factor.exponent; ++count) {
            product = multiply(product, Words{factor.prime});
        }
    }
    return product;
}

std::uint64_t unit_group_exponent(const std::vector<PrimePower>& factors) {
    std::uint64_t exponent = 1;
    for (const PrimePower& factor : factors) {
        std::uint64_t part = 1;
        if (factor.prime == 2) {
            if (factor.exponent >= 3) {
                part = std::uint64_t{1} << (factor.exponent - 2);
            } else if (factor.exponent == 2) {
                part = 2;
            }
        } else if (factor.exponent >= 1) {
            part = factor.prime - 1;
            for (unsigned count = 1; count < factor.exponent; ++count) {
                part = checked_product(part, factor.prime);
            }
        }
        exponent = checked_product(exponent / gcd_64(exponent, part), part);
    }
    return exponent;
}

std::uint64_t jacobi_sum_cost(std::uint64_t q) {
    std::uint64_t cost = 0;
    for (const PrimeFactor& factor : prime_capacitor::factor(q - 1)) {
        // phi(p^k) = (p - 1) * p^(k - 1).
        std::uint64_t phi = factor.prime - 1;
        for (unsigned count = 1; count < factor.exponent; ++count) {
            phi *= factor.prime;
        }
        cost += phi * phi;
    }
    return cost;
}

std::uint64_t scaled_log2(std::uint64_t value) noexcept {
    if (value == 0) {
        return 0;
    }
    const unsigned whole = bit_length(value) - 1;
    // y = value / 2^whole lies in [1, 2); hold it with 62 bits after the
    // point. Each squaring doubles the logarithm, and a square of 2 or more
    // gives the next bit of the fraction and is halved.
    std::uint64_t y = whole >= 62 ? value >> (whole - 62) : value << (62 - whole);
    std::uint64_t fraction = 0;
    for (int bit = 0; bit < 16; ++bit) {
        const Product128 square_of_y = multiply_full(y, y); // Value * 2^124.
        fraction <<= 1;
        if ((square_of_y.high >> 61) != 0) {
            // The square is 2 or more: keep 62 bits after the point of half of it.
            fraction |= 1u;
            y = (square_of_y.high << 1) | (square_of_y.low >> 63);
        } else {
            y = (square_of_y.high << 2) | (square_of_y.low >> 62);
        }
    }
    return (std::uint64_t{whole} << 16) | fraction;
}

std::uint64_t select_listed_t(const Words& n) {
    const std::vector<Words>& e_values = listed_e_values();
    for (std::size_t index = 0; index < apr_cl_t_count; ++index) {
        if (square_exceeds(e_values[index], n)) {
            return t_values[index];
        }
    }
    return 0;
}

AprClParameters choose_parameters(const Words& n, std::uint64_t listed_t, bool drop_one_more) {
    AprClParameters parameters;
    parameters.listed_t = listed_t;
    std::vector<PrimePower> factors = factor_e_of_t(listed_t);
    Words s = product_of_prime_powers(factors);

    // ### Order The Odd Prime Powers By Cost Per Bit ###
    struct Candidate {
        std::size_t index;       // Position in factors.
        std::uint64_t cost;      // jacobi_sum_cost(q).
        std::uint64_t log_size;  // scaled_log2(q^m).
    };
    std::vector<Candidate> candidates;
    for (std::size_t index = 0; index < factors.size(); ++index) {
        const PrimePower& factor = factors[index];
        if (factor.prime == 2) {
            continue;
        }
        std::uint64_t power = 1;
        for (unsigned count = 0; count < factor.exponent; ++count) {
            power *= factor.prime; // At most 4,324,321^2 for a listed t, far below 2^64.
        }
        candidates.push_back(Candidate{index, jacobi_sum_cost(factor.prime), scaled_log2(power)});
    }
    // cost_a / log_a > cost_b / log_b, compared as cost_a * log_b > cost_b * log_a.
    // For a listed t each cost is below 2^12 and each logarithm below 2^22, so
    // nothing overflows.
    std::sort(candidates.begin(), candidates.end(), [&factors](const Candidate& a, const Candidate& b) {
        const std::uint64_t left = a.cost * b.log_size;
        const std::uint64_t right = b.cost * a.log_size;
        if (left != right) {
            return left > right;
        }
        return factors[a.index].prime > factors[b.index].prime;
    });

    // ### Drop What s Does Not Need ###
    // A power that cannot be dropped now cannot be dropped later either, since
    // s only shrinks, so one pass in this order is the greedy method.
    std::vector<bool> dropped(factors.size(), false);
    std::size_t last_kept = factors.size();
    for (const Candidate& candidate : candidates) {
        const PrimePower& factor = factors[candidate.index];
        Words smaller = s;
        for (unsigned count = 0; count < factor.exponent; ++count) {
            divide_by_word(smaller, factor.prime);
        }
        if (square_exceeds(smaller, n)) {
            s = std::move(smaller);
            dropped[candidate.index] = true;
        } else {
            last_kept = candidate.index;
        }
    }
    if (drop_one_more && last_kept < factors.size()) {
        const PrimePower& factor = factors[last_kept];
        for (unsigned count = 0; count < factor.exponent; ++count) {
            divide_by_word(s, factor.prime);
        }
        dropped[last_kept] = true;
    }

    // ### Record s And The New t ###
    for (std::size_t index = 0; index < factors.size(); ++index) {
        if (!dropped[index]) {
            parameters.s_factors.push_back(factors[index]);
        }
    }
    parameters.s = std::move(s);
    parameters.t = unit_group_exponent(parameters.s_factors);
    return parameters;
}

} // namespace prime_capacitor::detail
