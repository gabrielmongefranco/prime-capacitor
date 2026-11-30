/*
This file is part of Prime Capacitor
factor.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Exact prime factorization of 64-bit integers, one at a time and over a
         range, and the test for prime powers.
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

#include "factor.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <vector>

#include "prime-capacitor/number-theory.hpp"

#include "modular-arithmetic.hpp"
#include "prime-table.hpp"
#include "small-tables.hpp"

namespace prime_capacitor {
namespace detail {
namespace {

// ### Trial Division Table ###

/// The number of odd primes below factor_trial_limit: 3, 5, 7, ..., 1021.
constexpr std::size_t factor_trial_prime_count = 171;

struct FactorTrialTable {
    std::uint64_t primes[factor_trial_prime_count];
    TrialDivisor divisors[factor_trial_prime_count];
};

constexpr FactorTrialTable make_factor_trial_table() noexcept {
    FactorTrialTable table{};
    std::size_t count = 0;
    for (std::size_t index = 1; index < small_prime_count && small_prime_list.values[index] < factor_trial_limit;
         ++index) {
        table.primes[count] = small_prime_list.values[index];
        table.divisors[count] = make_trial_divisor(small_prime_list.values[index]);
        ++count;
    }
    return table;
}

constexpr FactorTrialTable factor_trial_table = make_factor_trial_table();
static_assert(factor_trial_table.primes[factor_trial_prime_count - 1] == 1021,
              "the trial table must hold every odd prime below factor_trial_limit");

/// Below this value a number with no prime factor below factor_trial_limit is
/// prime: the smallest composite without such a factor is 1031^2.
constexpr std::uint64_t trial_prime_square = factor_trial_limit * factor_trial_limit;

// ### Pollard's Rho Method ###

/// The setting of disable_rho_for_tests.
std::atomic<bool> rho_disabled{false};

/// The most steps of one attempt. The smallest prime factor of a composite
/// 64-bit number is below 2^32, and the method needs about the square root of
/// that factor in steps, so this leaves a wide margin.
constexpr std::uint64_t rho_step_limit = std::uint64_t{1} << 22;

/// The number of attempts, each with its own constant, before the fallback.
constexpr std::uint64_t rho_attempt_count = 16;

/// The differences multiplied together before one greatest common divisor.
constexpr std::uint64_t rho_block_length = 128;

std::uint64_t absolute_difference(std::uint64_t a, std::uint64_t b) noexcept {
    return a > b ? a - b : b - a;
}

// ### Splitting ###

/// r and k with r^k = n for k of 2, 3, or 5, or no value. A number with no
/// prime factor below 1,024 is at least 1,031^k when it is a k-th power, so k
/// is at most 6 below 2^64. Every k from 2 to 6 is a multiple of 2, 3, or 5,
/// so repeating the check on r finds every perfect power.
std::optional<std::pair<std::uint64_t, unsigned>> perfect_power(std::uint64_t n) noexcept {
    for (const unsigned k : {2u, 3u, 5u}) {
        const std::uint64_t root = integer_root(n, k);
        const std::optional<std::uint64_t> power = checked_power(root, k);
        if (power && *power == n) {
            return std::make_pair(root, k);
        }
    }
    return std::nullopt;
}

/// Adds the prime factors of m, each with exponent times the given scale.
/// m has no prime factor below factor_trial_limit.
void split(std::uint64_t m, unsigned scale, std::vector<PrimeFactor>& factors) {
    if (m == 1) {
        return;
    }
    if (m < trial_prime_square || is_prime(m)) {
        factors.push_back(PrimeFactor{m, scale});
        return;
    }
    if (const auto power = perfect_power(m)) {
        split(power->first, scale * power->second, factors);
        return;
    }
    std::uint64_t divisor = 0;
    if (const std::optional<std::uint64_t> found = find_factor_with_rho(m)) {
        divisor = *found;
    } else {
        divisor = smallest_factor_by_trial_division(m);
    }
    split(divisor, scale, factors);
    split(m / divisor, scale, factors);
}

/// Sorts the factors by prime and merges repeated primes, which appear when
/// two parts of a split share a prime.
void sort_and_merge(std::vector<PrimeFactor>& factors) {
    std::sort(factors.begin(), factors.end(),
              [](const PrimeFactor& a, const PrimeFactor& b) { return a.prime < b.prime; });
    std::size_t kept = 0;
    for (std::size_t index = 0; index < factors.size(); ++index) {
        if (kept > 0 && factors[kept - 1].prime == factors[index].prime) {
            factors[kept - 1].exponent += factors[index].exponent;
        } else {
            factors[kept++] = factors[index];
        }
    }
    factors.resize(kept);
}

[[noreturn]] void report_factor_defect() {
    throw InternalError("Prime Capacitor computed a factorization that failed its own check. This is a defect in "
                        "the library. Please report it.");
}

/// Returns true when the primes ascend and their powers multiply to n.
bool product_matches(std::uint64_t n, const std::vector<PrimeFactor>& factors) noexcept {
    std::uint64_t product = 1;
    std::uint64_t previous = 1;
    for (const PrimeFactor& factor : factors) {
        if (factor.prime <= previous || factor.exponent == 0) {
            return false;
        }
        previous = factor.prime;
        for (unsigned step = 0; step < factor.exponent; ++step) {
            if (product > n / factor.prime) {
                return false;
            }
            product *= factor.prime;
        }
    }
    return product == n;
}

/// Adds the factors of an n of at least 1 to factors, unsorted, after any
/// already there.
void collect_factors(std::uint64_t n, std::vector<PrimeFactor>& factors) {
    // ### Powers Of 2 ###
    if ((n & 1u) == 0) {
        const unsigned twos = count_trailing_zeros(n);
        factors.push_back(PrimeFactor{2, twos});
        n >>= twos;
    }

    // ### Trial Division ###
    // Dividing by an odd prime is a multiplication by its inverse modulo 2^64,
    // which gives the exact quotient whenever the prime divides n.
    for (std::size_t index = 0; index < factor_trial_prime_count; ++index) {
        const std::uint64_t prime = factor_trial_table.primes[index];
        if (prime * prime > n) {
            if (n > 1) {
                factors.push_back(PrimeFactor{n, 1});
            }
            return;
        }
        const TrialDivisor& divisor = factor_trial_table.divisors[index];
        if (!is_divisible(n, divisor)) {
            continue;
        }
        unsigned exponent = 0;
        do {
            n *= divisor.inverse;
            ++exponent;
        } while (is_divisible(n, divisor));
        factors.push_back(PrimeFactor{prime, exponent});
    }

    // ### Larger Factors ###
    split(n, 1, factors);
}

// ### Range Factoring ###

/// The numbers factored together in one block of factor_range.
constexpr std::size_t range_block_length = std::size_t{1} << 16;

/// One prime factor of the number at an index of a block.
struct RangeEntry {
    std::uint64_t prime;
    std::uint32_t index;
    std::uint32_t exponent;
};

/// The largest sieving prime for a range from first to last that spans the
/// given count of numbers minus one.
///
/// Sieving with every prime up to sqrt(last) leaves only primes behind, but
/// near 2^64 that means about 200 million primes. Above the built-in table
/// the library sieves with the primes below the table limit and splits what
/// is left over with Pollard's rho method instead. A short range uses fewer
/// sieving primes. Collecting a sieving prime costs about a nanosecond, and
/// factoring a number about a microsecond, so up to 256 sieving primes per
/// number keep the collection a small part of the time.
std::uint64_t sieve_bound_for(std::uint64_t last, std::uint64_t span) noexcept {
    const std::uint64_t root = integer_square_root_of(last);
    const std::uint64_t table_bound = built_in_table_limit - 1;
    const std::uint64_t span_bound =
        span >= table_bound / 256 ? table_bound : std::max<std::uint64_t>(factor_trial_limit, (span + 1) * 256);
    return std::min({root, table_bound, span_bound});
}

/// The odd primes from 3 up to bound, with their trial divisors.
void collect_sieving_primes(std::uint64_t bound, std::vector<std::uint64_t>& primes,
                            std::vector<TrialDivisor>& divisors) {
    primes.clear();
    divisors.clear();
    if (bound < 3) {
        return;
    }
    OddPrimeGenerator generator(3, bound);
    std::vector<std::uint64_t> chunk;
    while (generator.next(chunk, 4096)) {
        for (const std::uint64_t prime : chunk) {
            primes.push_back(prime);
            divisors.push_back(make_trial_divisor(prime));
        }
    }
}

} // namespace

std::optional<std::uint64_t> find_factor_with_rho(std::uint64_t n) noexcept {
    if (rho_disabled.load(std::memory_order_relaxed)) {
        return std::nullopt;
    }
    const OddModulusArithmetic arithmetic(n);
    for (std::uint64_t attempt = 1; attempt <= rho_attempt_count; ++attempt) {
        // The map y -> y^2 + c, run on Montgomery forms. A Montgomery form is
        // the value times a unit, so every greatest common divisor with n is
        // the same as for the plain values.
        const std::uint64_t constant = arithmetic.to_form(attempt);
        auto step = [&arithmetic, constant](std::uint64_t value) {
            return arithmetic.add(arithmetic.square(value), constant);
        };

        std::uint64_t y = arithmetic.to_form(attempt + 1);
        std::uint64_t x = y;
        std::uint64_t saved_y = y;
        std::uint64_t product = arithmetic.one();
        std::uint64_t divisor = 1;
        for (std::uint64_t cycle_length = 1; divisor == 1 && cycle_length <= rho_step_limit; cycle_length *= 2) {
            x = y;
            for (std::uint64_t i = 0; i < cycle_length; ++i) {
                y = step(y);
            }
            for (std::uint64_t done = 0; done < cycle_length && divisor == 1; done += rho_block_length) {
                saved_y = y;
                const std::uint64_t steps = std::min(rho_block_length, cycle_length - done);
                for (std::uint64_t i = 0; i < steps; ++i) {
                    y = step(y);
                    product = arithmetic.multiply(product, absolute_difference(x, y));
                }
                divisor = std::gcd(product, n);
            }
        }
        if (divisor == 1) {
            continue; // The step limit ran out.
        }
        if (divisor == n) {
            // The block multiplied in every factor at once. Repeat it one step
            // at a time to find where the first factor appeared.
            do {
                saved_y = step(saved_y);
                divisor = std::gcd(absolute_difference(x, saved_y), n);
            } while (divisor == 1);
        }
        if (divisor != n) {
            return divisor;
        }
    }
    return std::nullopt;
}

std::uint64_t smallest_factor_by_trial_division(std::uint64_t n) noexcept {
    // The candidates are the numbers that 2, 3, and 5 do not divide, from the
    // multiple of 30 just below factor_trial_limit.
    const std::uint64_t first_base = factor_trial_limit / wheel_size * wheel_size;
    for (std::uint64_t base = first_base;; base += wheel_size) {
        for (const std::uint8_t residue : wheel.residues) {
            const std::uint64_t candidate = base + residue;
            if (candidate < factor_trial_limit) {
                continue;
            }
            if (candidate > n / candidate) {
                return n;
            }
            if (n % candidate == 0) {
                return candidate;
            }
        }
    }
}

bool disable_rho_for_tests(bool disabled) noexcept {
    return rho_disabled.exchange(disabled);
}

} // namespace detail

// ### Public Functions ###

std::vector<PrimeFactor> factor(std::uint64_t n) {
    if (n == 0) {
        throw std::invalid_argument("0 has no prime factorization, because every prime divides it. Pass a number "
                                    "of at least 1.");
    }
    std::vector<PrimeFactor> factors;
    detail::collect_factors(n, factors);
    detail::sort_and_merge(factors);
    for (const PrimeFactor& found : factors) {
        if (!is_prime(found.prime)) {
            detail::report_factor_defect();
        }
    }
    if (!detail::product_matches(n, factors)) {
        detail::report_factor_defect();
    }
    return factors;
}

void factor_range(std::uint64_t first, std::uint64_t last, const FactorVisitor& visit) {
    if (first == 0) {
        throw std::invalid_argument("The range starts at 0, which has no prime factorization. Start the range at "
                                    "1 or above.");
    }
    if (first > last) {
        throw std::invalid_argument("The start of the range is above its end. Pass the smaller number first.");
    }
    if (!visit) {
        throw std::invalid_argument("No function was given to receive the factors. Pass a function.");
    }

    // ### Prepare The Sieving Primes ###
    const std::uint64_t bound = detail::sieve_bound_for(last, last - first);
    // A number left after sieving with every prime up to bound is prime when
    // it is below (bound + 1)^2, since a composite would need two such primes.
    const std::uint64_t prime_leftover_limit = (bound + 1) * (bound + 1);
    std::vector<std::uint64_t> primes;
    std::vector<detail::TrialDivisor> divisors;
    detail::collect_sieving_primes(bound, primes, divisors);

    // first is at least 1, so last - first + 1 cannot wrap past 2^64.
    const std::size_t block_capacity =
        static_cast<std::size_t>(std::min<std::uint64_t>(detail::range_block_length, last - first + 1));
    std::vector<std::uint64_t> remaining(block_capacity);
    std::vector<detail::RangeEntry> entries;
    std::vector<detail::RangeEntry> grouped;
    std::vector<std::uint32_t> starts(block_capacity + 1);
    std::vector<PrimeFactor> leftover_factors;
    std::vector<PrimeFactor> factors;

    std::uint64_t block_low = first;
    for (;;) {
        // ### Sieve One Block ###
        // The block holds block_low to block_high. Both stay within 64 bits,
        // even when the range ends at 2^64 - 1.
        const std::uint64_t remaining_span = last - block_low;
        const std::size_t length = static_cast<std::size_t>(
            std::min<std::uint64_t>(block_capacity - 1, remaining_span) + 1);
        const std::uint64_t block_high = block_low + (length - 1);
        entries.clear();
        for (std::size_t index = 0; index < length; ++index) {
            remaining[index] = block_low + index;
        }

        for (std::size_t index = (block_low & 1u) == 0 ? 0 : 1; index < length; index += 2) {
            const unsigned twos = detail::count_trailing_zeros(remaining[index]);
            remaining[index] >>= twos;
            entries.push_back(detail::RangeEntry{2, static_cast<std::uint32_t>(index), twos});
        }

        for (std::size_t prime_index = 0; prime_index < primes.size(); ++prime_index) {
            const std::uint64_t prime = primes[prime_index];
            const detail::TrialDivisor& divisor = divisors[prime_index];
            const std::uint64_t offset = (prime - block_low % prime) % prime;
            for (std::uint64_t index = offset; index < length; index += prime) {
                std::uint64_t& value = remaining[static_cast<std::size_t>(index)];
                std::uint32_t exponent = 0;
                do {
                    value *= divisor.inverse;
                    ++exponent;
                } while (detail::is_divisible(value, divisor));
                entries.push_back(detail::RangeEntry{prime, static_cast<std::uint32_t>(index), exponent});
            }
        }

        // ### Finish What The Sieve Left ###
        for (std::size_t index = 0; index < length; ++index) {
            const std::uint64_t value = remaining[index];
            if (value == 1) {
                continue;
            }
            if (value < prime_leftover_limit) {
                entries.push_back(detail::RangeEntry{value, static_cast<std::uint32_t>(index), 1});
                continue;
            }
            leftover_factors.clear();
            detail::collect_factors(value, leftover_factors);
            detail::sort_and_merge(leftover_factors);
            for (const PrimeFactor& found : leftover_factors) {
                if (!is_prime(found.prime)) {
                    detail::report_factor_defect();
                }
                entries.push_back(detail::RangeEntry{found.prime, static_cast<std::uint32_t>(index), found.exponent});
            }
        }

        // ### Group The Factors By Number ###
        // A counting sort keeps the order in which the factors were found, and
        // that order is ascending for each number: 2, the sieving primes in
        // ascending order, then the primes above the sieving bound.
        std::fill(starts.begin(), starts.begin() + static_cast<std::ptrdiff_t>(length + 1), std::uint32_t{0});
        for (const detail::RangeEntry& entry : entries) {
            ++starts[entry.index + 1];
        }
        for (std::size_t index = 0; index < length; ++index) {
            starts[index + 1] += starts[index];
        }
        grouped.resize(entries.size());
        {
            std::vector<std::uint32_t>& next = starts;
            for (const detail::RangeEntry& entry : entries) {
                grouped[next[entry.index]++] = entry;
            }
        }

        // ### Visit Each Number ###
        // After the scatter, starts[index] is where the factors of the next
        // number begin, so the factors of number index run from the end of
        // the previous number to starts[index].
        std::size_t group_begin = 0;
        for (std::size_t index = 0; index < length; ++index) {
            const std::size_t group_end = starts[index];
            factors.clear();
            for (std::size_t position = group_begin; position < group_end; ++position) {
                factors.push_back(PrimeFactor{grouped[position].prime, grouped[position].exponent});
            }
            group_begin = group_end;
            const std::uint64_t n = block_low + index;
            if (!detail::product_matches(n, factors)) {
                detail::report_factor_defect();
            }
            if (!visit(n, factors)) {
                return;
            }
        }

        if (block_high == last) {
            return;
        }
        block_low = block_high + 1;
    }
}

std::optional<PrimeFactor> prime_power(std::uint64_t n) noexcept {
    if (n < 4) {
        return std::nullopt;
    }
    // If n = p^e for a prime p, the e-th root of n is p and every other root
    // is either not exact or not prime, so the first match is the answer.
    for (unsigned exponent = 2; exponent < 64; ++exponent) {
        const std::uint64_t root = detail::integer_root(n, exponent);
        if (root < 2) {
            break;
        }
        const std::optional<std::uint64_t> power = detail::checked_power(root, exponent);
        if (power && *power == n && is_prime(root)) {
            return PrimeFactor{root, exponent};
        }
    }
    return std::nullopt;
}

} // namespace prime_capacitor
