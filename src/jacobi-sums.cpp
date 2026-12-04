/*
This file is part of Prime Capacitor
jacobi-sums.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: The Jacobi sums of the APR-CL test: sums of roots of unity with
         small integer coefficients, their reduction modulo a cyclotomic
         polynomial, products, automorphisms, and the check of their norm.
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

#include "jacobi-sums.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {
namespace {

/// The absolute value of value as an unsigned number, without overflow for
/// the most negative value.
std::uint64_t magnitude(std::int64_t value) noexcept {
    return value < 0 ? 0 - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
}

/// The largest absolute value among the coefficients.
std::uint64_t largest_magnitude(const SmallCyclotomic& values) noexcept {
    std::uint64_t largest = 0;
    for (const std::int64_t value : values) {
        const std::uint64_t size = magnitude(value);
        largest = size > largest ? size : largest;
    }
    return largest;
}

} // namespace

std::size_t cyclotomic_degree(std::uint64_t p, unsigned k) noexcept {
    return static_cast<std::size_t>((p - 1) * cyclotomic_order(p, k - 1));
}

std::uint64_t cyclotomic_order(std::uint64_t p, unsigned k) noexcept {
    std::uint64_t order = 1;
    for (unsigned count = 0; count < k; ++count) {
        order *= p;
    }
    return order;
}

SmallCyclotomic reduce_cyclotomic(std::uint64_t p, unsigned k, const std::vector<std::int64_t>& values) {
    const std::size_t degree = cyclotomic_degree(p, k);
    const std::size_t step = static_cast<std::size_t>(cyclotomic_order(p, k - 1));
    SmallCyclotomic reduced(degree);
    for (std::size_t c = 0; c < degree; ++c) {
        reduced[c] = values[c] - values[degree + c % step];
    }
    return reduced;
}

SmallCyclotomic multiply_cyclotomic(std::uint64_t p, unsigned k, const SmallCyclotomic& a, const SmallCyclotomic& b) {
    const std::size_t order = static_cast<std::size_t>(cyclotomic_order(p, k));
    const std::size_t degree = cyclotomic_degree(p, k);
    // Each total below gathers at most degree products, and the reduction
    // subtracts two totals, so 2 * degree * |a| * |b| must stay below 2^63.
    const std::uint64_t limit = (std::uint64_t{1} << 62) / degree;
    const std::uint64_t largest_a = largest_magnitude(a);
    const std::uint64_t largest_b = largest_magnitude(b);
    if (largest_a != 0 && largest_b > limit / largest_a) {
        throw std::overflow_error("A product of Jacobi sums has a coefficient that does not fit in 64 bits.");
    }
    std::vector<std::int64_t> totals(order, 0);
    for (std::size_t i = 0; i < degree; ++i) {
        for (std::size_t j = 0; j < degree; ++j) {
            totals[(i + j) % order] += a[i] * b[j];
        }
    }
    return reduce_cyclotomic(p, k, totals);
}

SmallCyclotomic inverse_automorphism(std::uint64_t p, unsigned k, const SmallCyclotomic& a, std::uint64_t x) {
    const std::uint64_t order = cyclotomic_order(p, k);
    const std::size_t degree = cyclotomic_degree(p, k);
    std::vector<std::int64_t> values(static_cast<std::size_t>(order), 0);
    for (std::uint64_t i = 0; i < order; ++i) {
        const std::uint64_t source = (x % order) * i % order;
        if (source < degree) {
            values[static_cast<std::size_t>(i)] = a[static_cast<std::size_t>(source)];
        }
    }
    return reduce_cyclotomic(p, k, values);
}

bool has_norm(std::uint64_t p, unsigned k, const SmallCyclotomic& a, std::uint64_t q) {
    if (a.size() != cyclotomic_degree(p, k) || largest_magnitude(a) > q) {
        return false;
    }
    const std::uint64_t order = cyclotomic_order(p, k);
    const SmallCyclotomic product = multiply_cyclotomic(p, k, a, inverse_automorphism(p, k, a, order - 1));
    if (product[0] < 0 || static_cast<std::uint64_t>(product[0]) != q) {
        return false;
    }
    for (std::size_t c = 1; c < product.size(); ++c) {
        if (product[c] != 0) {
            return false;
        }
    }
    return true;
}

std::vector<SmallCyclotomic> compute_jacobi_sums(std::uint64_t q, const std::vector<JacobiSumRequest>& requests) {
    // ### Validate Inputs ###
    if (q < 3 || q > std::numeric_limits<std::uint32_t>::max() || !prime_capacitor::is_prime(q)) {
        throw std::invalid_argument("A Jacobi sum needs an odd prime q below 2^32.");
    }
    for (const JacobiSumRequest& request : requests) {
        if (request.k == 0 || request.p < 2 || (q - 1) % cyclotomic_order(request.p, request.k) != 0) {
            throw std::invalid_argument("A Jacobi sum needs a prime power p^k that divides q - 1.");
        }
    }

    // ### Discrete Logarithms Modulo q ###
    // logarithm[g^x mod q] = x for x from 0 to q - 2. q is below 2^32, so every
    // product of two residues fits in 64 bits.
    const std::uint64_t generator = prime_capacitor::primitive_root(q);
    std::vector<std::uint32_t> logarithm(static_cast<std::size_t>(q), 0);
    std::uint64_t power = 1;
    for (std::uint64_t x = 0; x + 1 < q; ++x) {
        logarithm[static_cast<std::size_t>(power)] = static_cast<std::uint32_t>(x);
        power = power * generator % q;
    }

    // ### Count The Powers Of zeta ###
    // For x from 1 to q - 2, g^x is neither 0 nor 1, so 1 - g^x is a unit and
    // f(x) is its logarithm.
    std::vector<std::vector<std::uint64_t>> counts;
    counts.reserve(requests.size());
    for (const JacobiSumRequest& request : requests) {
        counts.emplace_back(static_cast<std::size_t>(cyclotomic_order(request.p, request.k)), 0);
    }
    power = generator;
    for (std::uint64_t x = 1; x + 1 < q; ++x) {
        const std::uint64_t one_minus_power = q + 1 - power;
        const std::uint64_t f_of_x = logarithm[static_cast<std::size_t>(one_minus_power)];
        for (std::size_t index = 0; index < requests.size(); ++index) {
            const JacobiSumRequest& request = requests[index];
            const std::uint64_t order = counts[index].size();
            const std::uint64_t exponent = ((request.a % order) * (x % order) + (request.b % order) * (f_of_x % order)) % order;
            ++counts[index][static_cast<std::size_t>(exponent)];
        }
        power = power * generator % q;
    }
    logarithm.clear();
    logarithm.shrink_to_fit();

    // ### Reduce Each Sum ###
    std::vector<SmallCyclotomic> sums;
    sums.reserve(requests.size());
    for (std::size_t index = 0; index < requests.size(); ++index) {
        std::vector<std::int64_t> totals(counts[index].size());
        for (std::size_t i = 0; i < totals.size(); ++i) {
            totals[i] = static_cast<std::int64_t>(counts[index][i]); // At most q - 2.
        }
        sums.push_back(reduce_cyclotomic(requests[index].p, requests[index].k, totals));
    }
    return sums;
}

} // namespace prime_capacitor::detail
