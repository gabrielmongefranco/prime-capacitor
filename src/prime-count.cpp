/*
This file is part of Prime Capacitor
prime-count.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-30
Summary: Exact prime counts and the n-th prime: a combinatorial count of the
         primes up to x, a segmented sieve for ranges, and the search for
         the n-th prime that uses the proven error limit of li(x), and the
         proven bounds on prime counts and the n-th prime from that limit.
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

#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/number-theory.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <vector>

#include "prime-table.hpp"
#include "small-tables.hpp"

namespace prime_capacitor {
namespace detail {
namespace {

static_assert(maximum_count_limit == 100000000000000u, "the C and C++ limits must match");

// The combinatorial count indexes its arrays with std::size_t up to twice the
// square root of maximum_count_limit, which is 10^7. This holds wherever
// std::size_t has at least 32 bits.
static_assert(std::numeric_limits<std::size_t>::max() / 2 >= 10000000u,
              "std::size_t must hold twice the square root of maximum_count_limit");

// ### Small Helpers ###

/// The largest integer whose square is at most x.
std::uint64_t integer_square_root(std::uint64_t x) noexcept {
    std::uint64_t root = static_cast<std::uint64_t>(std::sqrt(static_cast<double>(x)));
    // The floating-point square root can be off by one in either direction.
    while (root > 0 && root > x / root) {
        --root;
    }
    while (root + 1 <= x / (root + 1)) {
        ++root;
    }
    return root;
}

/// The number of set bits in a byte.
unsigned count_bits(std::uint8_t byte) noexcept {
    unsigned count = 0;
    for (; byte != 0; byte = static_cast<std::uint8_t>(byte & (byte - 1))) {
        ++count;
    }
    return count;
}

/// The number of primes up to x, for x below the built-in table limit.
std::uint64_t count_in_built_in_table(std::uint64_t x) noexcept {
    // 2, 3, and 5 have no bit in the table.
    std::uint64_t count = (x >= 2 ? 1 : 0) + (x >= 3 ? 1 : 0) + (x >= 5 ? 1 : 0);
    const TableView table = built_in_table();
    const std::uint64_t last_byte = x / wheel_size;
    for (std::uint64_t index = 0; index < last_byte; ++index) {
        count += count_bits(table.bytes[index]);
    }
    const std::uint64_t residue = x % wheel_size;
    const std::uint8_t mask = static_cast<std::uint8_t>(wheel.bits_below[residue] | wheel.bit[residue]);
    count += count_bits(static_cast<std::uint8_t>(table.bytes[last_byte] & mask));
    return count;
}

/// The odd primes up to a limit below 2^32, stored compactly.
///
/// Near 2^64 a range needs about 203 million base primes. Stored as 32-bit
/// numbers they would take 813 MB. Every gap between consecutive odd primes
/// below 2^32 is even and at most 336, so half of each gap fits in one byte,
/// and the list takes about 203 MB instead.
struct OddPrimeList {
    std::vector<std::uint8_t> half_gaps; // The first prime is 3; each next prime adds twice the next byte.
};

OddPrimeList odd_primes_up_to(std::uint64_t limit) {
    OddPrimeList list;
    if (limit < 3) {
        return list;
    }
    std::uint64_t previous = 3;
    const auto add = [&](std::uint64_t prime) {
        list.half_gaps.push_back(static_cast<std::uint8_t>((prime - previous) / 2));
        previous = prime;
    };
    list.half_gaps.push_back(0); // The step from 3 to 3.
    if (limit >= 5) {
        add(5);
    }

    TableView table = built_in_table();
    std::unique_ptr<std::uint8_t[]> larger_bytes;
    if (limit >= table.limit()) {
        // limit is below 2^32, so byte_count is below 1.5 * 10^8 and fits in
        // std::size_t on 32-bit systems too.
        const std::size_t byte_count = static_cast<std::size_t>(limit / wheel_size + 1);
        larger_bytes.reset(new std::uint8_t[byte_count]);
        sieve_prime_table(larger_bytes.get(), byte_count);
        table = TableView{larger_bytes.get(), byte_count};
    }
    for (std::size_t index = 0; index < table.byte_count; ++index) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            if (((table.bytes[index] >> bit) & 1u) == 0) {
                continue;
            }
            const std::uint64_t value = std::uint64_t{index} * wheel_size + wheel.residues[bit];
            if (value > limit) {
                return list;
            }
            add(value);
        }
    }
    return list;
}

// ### Combinatorial Count ###

/// The number of primes up to x, for x from 2 to maximum_count_limit.
///
/// This is the method that Lucy Hedgehog described in 2013, a form of
/// Legendre's method. For each value v of the form x / i (rounded down), it
/// keeps S(v), the count of numbers from 2 to v that have no prime factor
/// below the current prime p. Removing the multiples of p changes each S(v)
/// by S(v / p) - S(p - 1). After every prime up to sqrt(x) is handled, S(x) is
/// the number of primes up to x. There are about 2 * sqrt(x) such values, which
/// sets the memory, and the work is about x^(3/4).
std::uint64_t count_by_combinatorial_method(std::uint64_t x) {
    // x is at most maximum_count_limit, so the root is at most 10^7. The root,
    // every array index, and every product of two indexes below are at most
    // twice that, so they fit in std::size_t, as the static_assert above checks.
    // Only x, its quotients, and p^2 need 64 bits.
    const std::size_t root = static_cast<std::size_t>(integer_square_root(x));

    // large[i] holds S(x / i) and small[v] holds S(v), for i and v up to the root.
    // Every value of small is at most the number of primes up to the root, so
    // 32 bits suffice and the array takes half the memory.
    std::vector<std::uint64_t> large(root + 1);
    std::vector<std::uint32_t> small(root + 1);
    for (std::size_t i = 1; i <= root; ++i) {
        large[i] = x / i - 1;
        small[i] = static_cast<std::uint32_t>(i - 1);
    }

    for (std::size_t p = 2; p <= root; ++p) {
        if (small[p] == small[p - 1]) {
            continue; // p is not prime.
        }
        const std::uint32_t below_p = small[p - 1];
        const std::uint64_t p_squared = std::uint64_t{p} * p;

        // Values x / i of at least p^2 change. When i * p is at most the root,
        // S(x / (i * p)) is in large; otherwise x / (i * p) is at most the
        // root and S of it is in small.
        const std::size_t large_end = static_cast<std::size_t>(std::min<std::uint64_t>(root, x / p_squared));
        const std::size_t in_large_end = std::min(large_end, root / p);
        std::size_t i = 1;
        for (; i <= in_large_end; ++i) {
            large[i] -= large[i * p] - below_p;
        }
        // x / p / i equals x / (i * p). It is computed in floating point and
        // corrected, which is faster than integer division. x is at most 10^14,
        // below 2^53, so the conversion is exact and the estimate is off by at
        // most one. Here i * p is above the root, so the quotient is at most
        // the root and is a valid index of small.
        const std::uint64_t x_over_p = x / p;
        const double x_over_p_floating = static_cast<double>(x_over_p);
        for (; i <= large_end; ++i) {
            std::uint64_t quotient = static_cast<std::uint64_t>(x_over_p_floating / static_cast<double>(i));
            if (quotient * i > x_over_p) {
                --quotient;
            } else if ((quotient + 1) * i <= x_over_p) {
                ++quotient;
            }
            large[i] -= small[static_cast<std::size_t>(quotient)] - below_p;
        }

        // small[v] changes for v from p^2 to the root. All v with the same
        // v / p change by the same amount, so they are handled together.
        for (std::size_t quotient = root / p; quotient >= p; --quotient) {
            const std::uint32_t change = small[quotient] - below_p;
            const std::size_t end = std::min(root, quotient * p + p - 1);
            for (std::size_t v = quotient * p; v <= end; ++v) {
                small[v] -= change;
            }
        }
    }
    return large[1];
}

// ### Segmented Sieve ###

/// The outcome of sieving a range: how many primes it held, and the prime at
/// a requested position when the range reached it.
struct RangeResult {
    std::uint64_t count = 0;
    std::optional<std::uint64_t> found;
};

/// The number of odd numbers sieved at a time. Each segment loops over every
/// base prime once, so a range near 2^64, with about 200 million base primes,
/// needs long segments to keep that loop from taking most of the time. A range
/// with few base primes uses short segments, which stay in the processor cache.
std::size_t segment_length_for(std::size_t base_prime_count) noexcept {
    const std::size_t shortest = std::size_t{1} << 20;
    const std::size_t longest = std::size_t{1} << 26;
    return std::min(longest, std::max(shortest, base_prime_count / 2));
}

/// Sieves the odd numbers from low to high, both included, where low is odd
/// and at least built_in_table_limit and low <= high. Counts the primes, or
/// stops at the target-th prime when target is not 0.
RangeResult sieve_odd_range(std::uint64_t low, std::uint64_t high, std::uint64_t target) {
    const OddPrimeList base_primes = odd_primes_up_to(integer_square_root(high));
    const std::size_t segment_odd_numbers = segment_length_for(base_primes.half_gaps.size());
    std::vector<std::uint8_t> composite(segment_odd_numbers);
    RangeResult result;

    std::uint64_t segment_low = low;
    for (;;) {
        // The segment holds the odd numbers segment_low, segment_low + 2, ...
        // remaining can need 64 bits, but length is at most segment_odd_numbers.
        const std::uint64_t remaining = (high - segment_low) / 2 + 1;
        const std::size_t length = static_cast<std::size_t>(std::min<std::uint64_t>(segment_odd_numbers, remaining));
        const std::uint64_t segment_high = segment_low + 2 * (length - 1);
        std::fill(composite.begin(), composite.begin() + static_cast<std::ptrdiff_t>(length), std::uint8_t{0});

        std::uint64_t p = 3;
        for (const std::uint8_t half_gap : base_primes.half_gaps) {
            p += 2 * std::uint64_t{half_gap};
            const std::uint64_t p_squared = p * p;
            if (p_squared > segment_high) {
                break;
            }
            mark_odd_multiples(composite.data(), segment_low, length, p);
        }

        for (std::size_t index = 0; index < length; ++index) {
            if (composite[index] != 0) {
                continue;
            }
            ++result.count;
            if (target != 0 && result.count == target) {
                result.found = segment_low + 2 * index;
                return result;
            }
        }
        if (segment_high >= high - 1) {
            return result;
        }
        segment_low = segment_high + 2;
    }
}

/// Counts the primes from low to high, both included, or finds the
/// target-th of them when target is not 0.
RangeResult sieve_range(std::uint64_t low, std::uint64_t high, std::uint64_t target) {
    RangeResult result;
    if (low > high) {
        return result;
    }
    // The part below the built-in table limit is read from the table.
    if (low < built_in_table_limit) {
        const std::uint64_t table_high = std::min(high, built_in_table_limit - 1);
        if (target == 0) {
            result.count = count_in_built_in_table(table_high) - (low == 0 ? 0 : count_in_built_in_table(low - 1));
        } else {
            std::uint64_t candidate = low == 0 ? 0 : low - 1;
            while (result.count < target) {
                const std::optional<std::uint64_t> next = next_prime(candidate);
                if (!next || *next > table_high) {
                    break;
                }
                candidate = *next;
                ++result.count;
            }
            if (result.count == target) {
                result.found = candidate;
                return result;
            }
        }
        if (high < built_in_table_limit) {
            return result;
        }
        low = built_in_table_limit;
    }
    // The rest is sieved, odd numbers only, since every even number here is composite.
    const std::uint64_t odd_low = low | 1u;
    if (odd_low > high) {
        return result;
    }
    const RangeResult sieved = sieve_odd_range(odd_low, high, target == 0 ? 0 : target - result.count);
    result.count += sieved.count;
    result.found = sieved.found;
    return result;
}

// ### The N-th Prime ###

/// The logarithmic integral li(x) = integral from 0 to x of dt / ln(t), for x
/// above 1, from the series li(x) = gamma + ln(ln(x)) + sum of ln(x)^k / (k * k!).
double logarithmic_integral(double x) noexcept {
    const double euler_gamma = 0.57721566490153286061;
    const double log_x = std::log(x);
    double term = 1.0;
    double sum = 0.0;
    for (int k = 1; k < 1000; ++k) {
        term *= log_x / k;
        const double addition = term / k;
        sum += addition;
        if (addition < sum * 1e-17) {
            break;
        }
    }
    return euler_gamma + std::log(log_x) + sum;
}

/// The proven limit on |pi(x) - li(x)| for x of at least 2,657: sqrt(x) * ln(x)
/// / (8 * pi). Lowell Schoenfeld proved it in 1976 on the condition that the
/// Riemann hypothesis is true, and the 2026 proof removed the condition.
double count_error_limit(double x) noexcept {
    const double pi = 3.14159265358979323846;
    return std::sqrt(x) * std::log(x) / (8.0 * pi);
}

/// The largest x from 2,657 to maximum_count_limit for which value(x) is at
/// most target, where value increases with x. Returns 2,657 when no x qualifies.
template <typename Value>
std::uint64_t largest_x_with_value_at_most(double target, Value value) {
    std::uint64_t low = 2657;
    std::uint64_t high = maximum_count_limit;
    if (value(static_cast<double>(low)) > target) {
        return low;
    }
    while (low < high) {
        const std::uint64_t middle = low + (high - low + 1) / 2;
        if (value(static_cast<double>(middle)) <= target) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }
    return low;
}

/// The relative widening applied to the floating-point bounds. The series
/// for li(x) adds positive terms, and each loses about 10^-16 of its value to
/// rounding over at most a few hundred steps, so its error stays below
/// 10^-13 of li(x). Rounding x to a double moves li(x) by less than 64 near
/// 2^64. The widening is ten times the larger of those errors.
constexpr double bound_relative_widening = 1e-12;
constexpr double bound_absolute_widening = 64.0;

/// Returns the value rounded to a double in memory. On 32-bit x86, values
/// can keep extra bits while they stay in registers, and whether they do
/// depends on the code around them. Storing each result through a volatile
/// variable makes every call round the same way, so the same x always gives
/// the same bounds.
double as_stored_double(double value) noexcept {
    volatile double stored = value;
    return stored;
}

/// Bounds on pi(x) for x of at least built_in_table_limit, from Schoenfeld's
/// limit, widened to cover rounding.
ProvenBounds schoenfeld_count_bounds(std::uint64_t x) noexcept {
    // Every x here is at least the table limit, so pi(x) is at least the
    // number of primes in the table, and pi(x) is at most x. Counting the
    // table takes longer than the rest of the call, so it is counted once,
    // before any floating-point work.
    static const std::uint64_t table_count = count_in_built_in_table(built_in_table_limit - 1);

    const double value = static_cast<double>(x);
    const double estimate = as_stored_double(logarithmic_integral(value));
    const double limit = as_stored_double(count_error_limit(value));
    const double widening = as_stored_double((estimate + limit) * bound_relative_widening + bound_absolute_widening);
    const double lower = as_stored_double(std::ceil(as_stored_double(estimate - limit - widening)));
    const double upper = as_stored_double(std::floor(as_stored_double(estimate + limit + widening)));
    const std::uint64_t lower_count = lower <= static_cast<double>(table_count) ? table_count
                                                                               : static_cast<std::uint64_t>(lower);
    const std::uint64_t upper_count = upper >= value ? x : static_cast<std::uint64_t>(upper);
    return ProvenBounds{lower_count, upper_count};
}

} // namespace
} // namespace detail

// ### Public Functions ###

std::uint64_t count_primes(std::uint64_t x) {
    if (x > maximum_count_limit) {
        throw std::length_error("The number is above the largest value that count_primes accepts, which is "
                                "100,000,000,000,000 (10^14). Use a smaller number.");
    }
    if (x < built_in_table_limit) {
        return detail::count_in_built_in_table(x);
    }
    return detail::count_by_combinatorial_method(x);
}

std::uint64_t count_primes_between(std::uint64_t low, std::uint64_t high) {
    if (low > high) {
        throw std::invalid_argument("The start of the range is above its end. Pass the smaller number first.");
    }
    return detail::sieve_range(low, high, 0).count;
}

std::uint64_t nth_prime(std::uint64_t n) {
    if (n == 0) {
        throw std::invalid_argument("There is no 0th prime. The first prime, 2, is number 1.");
    }
    if (n > maximum_nth_prime_index) {
        throw std::length_error("The position is above the largest that nth_prime accepts, which is "
                                "3,204,941,750,802. Use a smaller position.");
    }

    // ### Small Positions ###
    const std::uint64_t primes_in_table = detail::count_in_built_in_table(built_in_table_limit - 1);
    if (n <= primes_in_table) {
        return *detail::sieve_range(0, built_in_table_limit - 1, n).found;
    }

    // ### Choose A Starting Point Below The Answer ###
    // pi(x) < li(x) + limit(x), so at the largest x with li(x) + limit(x) at
    // most n - 1 there are fewer than n primes. The answer is checked by an
    // exact count, so a floating-point error can cost time but never makes the
    // result wrong.
    const double target = static_cast<double>(n - 1);
    std::uint64_t start = detail::largest_x_with_value_at_most(
        target, [](double x) { return detail::logarithmic_integral(x) + detail::count_error_limit(x); });
    std::uint64_t primes_up_to_start = count_primes(start);
    while (primes_up_to_start >= n) {
        start -= start / 16;
        primes_up_to_start = count_primes(start);
    }

    // ### Sieve Forward To The Answer ###
    // pi(x) > li(x) - limit(x), so at the smallest x with li(x) - limit(x) of
    // at least n there are more than n primes, and the answer lies below it.
    std::uint64_t end = detail::largest_x_with_value_at_most(
        static_cast<double>(n), [](double x) { return detail::logarithmic_integral(x) - detail::count_error_limit(x); });
    end = std::max(end + 1, start + 1);
    std::uint64_t still_needed = n - primes_up_to_start;
    for (;;) {
        const detail::RangeResult part = detail::sieve_range(start + 1, end, still_needed);
        if (part.found) {
            return *part.found;
        }
        // Reached only if the floating-point estimate of the end was too low.
        still_needed -= part.count;
        start = end;
        end = start + start / 1024 + 1;
    }
}

ProvenBounds prime_count_bounds(std::uint64_t x) noexcept {
    if (x < built_in_table_limit) {
        const std::uint64_t exact = detail::count_in_built_in_table(x);
        return ProvenBounds{exact, exact};
    }
    return detail::schoenfeld_count_bounds(x);
}

ProvenBounds nth_prime_bounds(std::uint64_t n) {
    if (n == 0) {
        throw std::invalid_argument("There is no 0th prime. The first prime, 2, is number 1.");
    }
    if (n > primes_below_2_to_64) {
        throw std::length_error("The position is above the number of primes below 2^64, which is "
                                "425,656,284,035,217,743, so the prime does not fit in 64 bits. Use a smaller "
                                "position.");
    }
    const std::uint64_t primes_in_table = detail::count_in_built_in_table(built_in_table_limit - 1);
    if (n <= primes_in_table) {
        const std::uint64_t exact = *detail::sieve_range(0, built_in_table_limit - 1, n).found;
        return ProvenBounds{exact, exact};
    }

    // ### Lower Bound ###
    // At the largest x whose upper count bound is at most n - 1, fewer than n
    // primes are at most x, so the n-th prime is above x. The bounds grow with
    // x, so a binary search finds that x. The n-th prime is at least the table
    // limit when no x qualifies, because the table holds fewer than n primes.
    std::uint64_t lower = built_in_table_limit;
    {
        std::uint64_t low = built_in_table_limit;
        std::uint64_t high = UINT64_MAX;
        if (detail::schoenfeld_count_bounds(low).upper <= n - 1) {
            while (low < high) {
                const std::uint64_t middle = low + (high - low) / 2 + 1;
                if (detail::schoenfeld_count_bounds(middle).upper <= n - 1) {
                    low = middle;
                } else {
                    high = middle - 1;
                }
            }
            lower = low == UINT64_MAX ? low : low + 1;
        }
    }

    // ### Upper Bound ###
    // At the smallest x whose lower count bound is at least n, at least n
    // primes are at most x, so the n-th prime is at most x. When no 64-bit x
    // qualifies, the largest 64-bit prime is still an upper bound, because n
    // is at most the number of primes below 2^64.
    std::uint64_t upper = largest_64_bit_prime;
    if (detail::schoenfeld_count_bounds(UINT64_MAX).lower >= n) {
        std::uint64_t low = built_in_table_limit;
        std::uint64_t high = UINT64_MAX;
        while (low < high) {
            const std::uint64_t middle = low + (high - low) / 2;
            if (detail::schoenfeld_count_bounds(middle).lower >= n) {
                high = middle;
            } else {
                low = middle + 1;
            }
        }
        upper = std::min(low, largest_64_bit_prime);
    }
    return ProvenBounds{lower, upper};
}

} // namespace prime_capacitor
