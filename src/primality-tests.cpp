/*
This file is part of Prime Capacitor
primality-tests.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-07
Summary: The two exact primality tests for 64-bit integers: the fixed-base test
         and the bounded-base test. Both are Miller-Rabin tests that differ
         only in the bases they try.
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

#include "primality-tests.hpp"

#include "bit-operations.hpp"
#include "montgomery.hpp"
#include "small-tables.hpp"

namespace prime_capacitor {
namespace detail {
namespace {

// A Miller-Rabin test of an odd number n writes n - 1 as odd_part * 2^twos.
// n passes the test for a base when base^odd_part is 1 or -1 modulo n, or when
// squaring that value up to twos - 1 times reaches -1. A prime passes for
// every base that it does not divide; a base that n divides leaves 0 and
// fails. A composite number that fails for a base it does not divide is
// proven composite.

// The bases of the fixed-base test after base 2. Together with base 2, the
// first set is exact below three_base_limit and the second below 2^64.
constexpr std::uint64_t small_range_bases[2] = {7, 61};
constexpr std::uint64_t full_range_bases[6] = {325, 9375, 28178, 450775, 9780504, 1795265022};

// The bounded-base test runs this many bases side by side.
constexpr std::size_t bounded_base_group = 8;

// Bach's bound applies below sharper_bound_start, so to inputs of up to the
// bit length of sharper_bound_start - 1 (12 bits for 2,999).
static_assert(bounded_base_limit_for_bit_length(64) < small_prime_limit &&
                  bach_base_limit_for_bit_length(bit_length_portable(sharper_bound_start - 1)) < small_prime_limit,
              "the small prime list must hold every base of the bounded-base test");

/// The last part of a Miller-Rabin test: value is base^odd_part in Montgomery
/// form. Returns true when it is 1 or -1, or when squaring it up to twos - 1
/// times reaches -1.
bool finishes_base_2(const MontgomeryModulus& modulus, std::uint64_t value, unsigned twos) noexcept {
    if (value == modulus.one() || value == modulus.minus_one()) {
        return true;
    }
    for (unsigned round = 1; round < twos; ++round) {
        value = modulus.square(value);
        if (value == modulus.minus_one()) {
            return true;
        }
    }
    return false;
}

// Below this modulus, a doubled square still fits the Montgomery reduction.
constexpr std::uint64_t square_and_double_limit = std::uint64_t{1} << 63;

/// Returns a mask with every bit set when the highest bit of value is set, and
/// 0 otherwise.
constexpr std::uint64_t mask_from_top_bit(std::uint64_t value) noexcept {
    return 0 - (value >> 63);
}

/// The Miller-Rabin test for base 2.
///
/// Multiplying by 2 is one addition, so this test needs only squarings. It
/// reads the exponent from its highest bit down: square, then double when the
/// bit is set. The doubling never uses a branch, because the exponent bits are
/// as unpredictable as coin flips.
bool passes_base_2(const MontgomeryModulus& modulus, std::uint64_t odd_part, unsigned twos) noexcept {
    // Move the exponent to the top of the word, so that its next bit is always
    // the highest bit. Start at 2, which accounts for the first exponent bit.
    const unsigned exponent_bits = bit_length(odd_part);
    std::uint64_t exponent = odd_part << (64 - exponent_bits);
    std::uint64_t value = modulus.double_value(modulus.one());
    if (modulus.modulus() < square_and_double_limit) {
        for (unsigned step = 1; step < exponent_bits; ++step) {
            exponent <<= 1;
            value = modulus.square_and_double(value, mask_from_top_bit(exponent));
        }
    } else {
        for (unsigned step = 1; step < exponent_bits; ++step) {
            exponent <<= 1;
            const std::uint64_t squared = modulus.square(value);
            const std::uint64_t doubled = modulus.double_value(squared);
            value = squared ^ ((squared ^ doubled) & mask_from_top_bit(exponent));
        }
    }
    return finishes_base_2(modulus, value, twos);
}

/// Miller-Rabin tests for base_count bases at once. Returns true when n passes
/// for every base.
///
/// The bases share the exponent, so their multiplications are independent and
/// the processor can overlap them. Each chain reads the exponent three bits at
/// a time: three squarings, then one multiplication by a precomputed power of
/// the base. The power for the bits 000 is 1, so no step needs a branch.
template <std::size_t base_count>
bool passes_bases(const MontgomeryModulus& modulus, std::uint64_t conversion_factor,
                  const std::uint64_t (&bases)[base_count], std::uint64_t odd_part, unsigned twos) noexcept {
    constexpr unsigned window_bits = 3;
    constexpr std::size_t window_values = std::size_t{1} << window_bits;

    // power[w][i] is bases[i] raised to w, in Montgomery form.
    std::uint64_t power[window_values][base_count];
    for (std::size_t i = 0; i < base_count; ++i) {
        power[0][i] = modulus.one();
        power[1][i] = modulus.to_montgomery(bases[i], conversion_factor);
    }
    for (std::size_t w = 2; w < window_values; ++w) {
        for (std::size_t i = 0; i < base_count; ++i) {
            power[w][i] = (w % 2 == 0) ? modulus.square(power[w / 2][i])
                                       : modulus.multiply(power[w - 1][i], power[1][i]);
        }
    }

    // The highest window may hold fewer than three bits.
    unsigned remaining_bits = bit_length(odd_part);
    const unsigned first_width = (remaining_bits % window_bits == 0) ? window_bits : remaining_bits % window_bits;
    remaining_bits -= first_width;

    std::uint64_t value[base_count];
    {
        const std::size_t window = static_cast<std::size_t>(odd_part >> remaining_bits);
        for (std::size_t i = 0; i < base_count; ++i) {
            value[i] = power[window][i];
        }
    }
    while (remaining_bits > 0) {
        remaining_bits -= window_bits;
        const std::size_t window = static_cast<std::size_t>((odd_part >> remaining_bits) & (window_values - 1));
        for (unsigned step = 0; step < window_bits; ++step) {
            for (std::size_t i = 0; i < base_count; ++i) {
                value[i] = modulus.square(value[i]);
            }
        }
        for (std::size_t i = 0; i < base_count; ++i) {
            value[i] = modulus.multiply(value[i], power[window][i]);
        }
    }

    // Once a chain reaches 1 it stays at 1 and can no longer reach -1, so the
    // remaining squarings cannot turn a failure into a pass.
    unsigned passed[base_count];
    for (std::size_t i = 0; i < base_count; ++i) {
        passed[i] = static_cast<unsigned>(value[i] == modulus.one()) | static_cast<unsigned>(value[i] == modulus.minus_one());
    }
    for (unsigned round = 1; round < twos; ++round) {
        for (std::size_t i = 0; i < base_count; ++i) {
            value[i] = modulus.square(value[i]);
            passed[i] |= static_cast<unsigned>(value[i] == modulus.minus_one());
        }
    }

    unsigned all_passed = 1;
    for (std::size_t i = 0; i < base_count; ++i) {
        all_passed &= passed[i];
    }
    return all_passed != 0;
}

/// The bounded-base test after base 2: every odd prime base that is at most
/// bounded_base_limit(n) and below n.
bool passes_bounded_bases(const MontgomeryModulus& modulus, std::uint64_t odd_part, unsigned twos) noexcept {
    const std::uint64_t n = modulus.modulus();
    const std::uint32_t limit = bounded_base_limit(n);
    const std::uint64_t conversion_factor = modulus.compute_conversion_factor();
    const std::uint32_t* primes = small_prime_list.values;

    const auto is_base = [&](std::size_t index) noexcept {
        return index < small_prime_count && primes[index] <= limit && primes[index] < n;
    };

    std::size_t index = 1; // Skip 2, which the caller has already tested.
    while (is_base(index)) {
        std::uint64_t bases[bounded_base_group];
        std::size_t filled = 0;
        while (filled < bounded_base_group && is_base(index)) {
            bases[filled] = primes[index];
            ++filled;
            ++index;
        }
        // Fill a short last group by repeating a base, which changes nothing.
        for (std::size_t i = filled; i < bounded_base_group; ++i) {
            bases[i] = bases[0];
        }
        if (!passes_bases(modulus, conversion_factor, bases, odd_part, twos)) {
            return false;
        }
    }
    return true;
}

/// The Miller-Rabin tests that follow base 2 in the chosen mode. Standard mode
/// needs n to be at least small_prime_limit, so that every fixed base is
/// nonzero modulo n.
bool passes_remaining_bases(const MontgomeryModulus& modulus, std::uint64_t odd_part, unsigned twos, Mode mode) noexcept {
    if (mode == Mode::strict) {
        return passes_bounded_bases(modulus, odd_part, twos);
    }
    const std::uint64_t conversion_factor = modulus.compute_conversion_factor();
    if (modulus.modulus() < three_base_limit) {
        return passes_bases(modulus, conversion_factor, small_range_bases, odd_part, twos);
    }
    return passes_bases(modulus, conversion_factor, full_range_bases, odd_part, twos);
}

/// Runs the Miller-Rabin tests of the chosen mode on an odd n of at least 3.
/// Standard mode needs n to be at least small_prime_limit.
bool passes_miller_rabin(std::uint64_t n, Mode mode) noexcept {
    const MontgomeryModulus modulus(n);
    const unsigned twos = count_trailing_zeros(n - 1);
    const std::uint64_t odd_part = (n - 1) >> twos;

    // Base 2 runs alone first, because it rejects nearly every composite
    // number, and a rejected number then costs one chain instead of several.
    if (!passes_base_2(modulus, odd_part, twos)) {
        return false;
    }
    return passes_remaining_bases(modulus, odd_part, twos, mode);
}

/// One search candidate with the values that its Miller-Rabin tests need.
struct Candidate {
    MontgomeryModulus modulus;
    std::uint64_t odd_part;
    unsigned twos;

    explicit Candidate(std::uint64_t n) noexcept
        : modulus(n), odd_part((n - 1) >> count_trailing_zeros(n - 1)), twos(count_trailing_zeros(n - 1)) {}
};

} // namespace

std::size_t find_first_prime(const std::uint64_t* candidates, std::size_t count, Mode mode) noexcept {
    if (count == 0) {
        return 0;
    }

    // Unused places repeat the first candidate, which changes no result.
    const auto pick = [&](std::size_t i) noexcept { return candidates[i < count ? i : 0]; };
    const Candidate batch[search_batch_size] = {Candidate(pick(0)), Candidate(pick(1)), Candidate(pick(2)),
                                                Candidate(pick(3))};
    static_assert(search_batch_size == 4, "the batch above lists four candidates");

    // Run the base-2 chains of the whole batch side by side. One chain cannot
    // go faster, because each squaring waits for the one before it, but
    // chains for different candidates do not wait for each other. Every chain
    // starts at 1 and reads the same number of exponent bits; the leading zero
    // bits of a shorter exponent leave its value at 1.
    unsigned exponent_bits = 0;
    bool every_modulus_fits_doubling = true;
    for (std::size_t i = 0; i < search_batch_size; ++i) {
        const unsigned bits = bit_length(batch[i].odd_part);
        exponent_bits = bits > exponent_bits ? bits : exponent_bits;
        every_modulus_fits_doubling = every_modulus_fits_doubling && batch[i].modulus.modulus() < square_and_double_limit;
    }
    // Move each exponent to the top of the word, so that its next bit is
    // always the highest bit.
    std::uint64_t exponent[search_batch_size];
    std::uint64_t value[search_batch_size];
    for (std::size_t i = 0; i < search_batch_size; ++i) {
        exponent[i] = batch[i].odd_part << (64 - exponent_bits);
        value[i] = batch[i].modulus.one();
    }
    if (every_modulus_fits_doubling) {
        for (unsigned step = 0; step < exponent_bits; ++step) {
            for (std::size_t i = 0; i < search_batch_size; ++i) {
                value[i] = batch[i].modulus.square_and_double(value[i], mask_from_top_bit(exponent[i]));
                exponent[i] <<= 1;
            }
        }
    } else {
        for (unsigned step = 0; step < exponent_bits; ++step) {
            for (std::size_t i = 0; i < search_batch_size; ++i) {
                const std::uint64_t squared = batch[i].modulus.square(value[i]);
                const std::uint64_t doubled = batch[i].modulus.double_value(squared);
                value[i] = squared ^ ((squared ^ doubled) & mask_from_top_bit(exponent[i]));
                exponent[i] <<= 1;
            }
        }
    }

    // Finish each candidate in search order and stop at the first prime.
    for (std::size_t i = 0; i < count; ++i) {
        if (finishes_base_2(batch[i].modulus, value[i], batch[i].twos) &&
            passes_remaining_bases(batch[i].modulus, batch[i].odd_part, batch[i].twos, mode)) {
            return i;
        }
    }
    return count;
}

std::uint32_t bounded_base_limit(std::uint64_t n) noexcept {
    const std::uint64_t bits = bit_length(n);
    const std::uint64_t limit =
        n < sharper_bound_start ? bach_base_limit_for_bit_length(bits) : bounded_base_limit_for_bit_length(bits);
    return static_cast<std::uint32_t>(limit);
}

std::size_t bounded_base_count(std::uint64_t n) noexcept {
    const std::uint32_t limit = bounded_base_limit(n);
    std::size_t count = 0;
    while (count < small_prime_count && small_prime_list.values[count] <= limit && small_prime_list.values[count] < n) {
        ++count;
    }
    return count;
}

bool is_large_odd_prime(std::uint64_t n, Mode mode) noexcept {
    if (is_divisible(n, trial_divisor_3) || is_divisible(n, trial_divisor_5)) {
        return false;
    }
    if (has_trial_divisor(n, trial_divisor_count_for(n))) {
        return false;
    }
    return passes_miller_rabin(n, mode);
}

} // namespace detail

bool is_prime_fixed_base(std::uint64_t n) noexcept {
    if (n < detail::small_prime_limit) {
        return detail::small_prime_flags.is_prime[n];
    }
    if ((n & 1u) == 0) {
        return false;
    }
    return detail::is_large_odd_prime(n, Mode::standard);
}

bool is_prime_bounded_base(std::uint64_t n) noexcept {
    if (n < 3) {
        return n == 2;
    }
    if ((n & 1u) == 0) {
        return false;
    }
    return detail::passes_miller_rabin(n, Mode::strict);
}

} // namespace prime_capacitor
