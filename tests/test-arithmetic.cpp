/*
This file is part of Prime Capacitor
test-arithmetic.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Tests the internal arithmetic: 128-bit multiplication, bit counting,
         Montgomery arithmetic, trial division, the small prime tables, and the
         layout tables of the prime table. Each result is compared with a slow
         calculation written in this file.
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

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

#include "bit-operations.hpp"
#include "montgomery.hpp"
#include "small-tables.hpp"
#include "test-support.hpp"

namespace {

namespace detail = prime_capacitor::detail;
using test_support::add_modulo;
using test_support::multiply_modulo;
using test_support::RandomGenerator;

// ### Test Configuration ###

constexpr std::uint64_t random_seed = 0x5052494D45434150u;
constexpr int random_multiplication_count = 50000;
constexpr int random_moduli_per_bit_length = 16;
constexpr int random_values_per_modulus = 12;
constexpr int random_values_per_divisor = 300;
constexpr std::uint64_t exhaustive_divisibility_limit = 20000;

constexpr std::uint64_t two_to_32 = std::uint64_t{1} << 32;
constexpr std::uint64_t two_to_63 = std::uint64_t{1} << 63;

/// Inputs that sit on the carries and borders of 64-bit arithmetic.
const std::vector<std::uint64_t>& edge_values() {
    static const std::vector<std::uint64_t> values = {
        0,
        1,
        2,
        3,
        two_to_32 - 2,
        two_to_32 - 1,
        two_to_32,
        two_to_32 + 1,
        two_to_63 - 1,
        two_to_63,
        two_to_63 + 1,
        UINT64_MAX - 1,
        UINT64_MAX,
        0xFFFFFFFF00000000u,
        0x00000000FFFFFFFFu,
        0x0000000100000001u,
        0xAAAAAAAAAAAAAAAAu,
        0x5555555555555555u,
        0x8000000080000000u,
        0xFFFFFFFEFFFFFFFFu,
    };
    return values;
}

// ### 128-Bit Multiplication ###

/// The 128-bit product by shift-and-add: one doubling of a 128-bit value for
/// each bit of b.
detail::Product128 multiply_full_slowly(std::uint64_t a, std::uint64_t b) noexcept {
    detail::Product128 product{0, 0};
    std::uint64_t addend_low = a;
    std::uint64_t addend_high = 0;
    while (b != 0) {
        if ((b & 1u) != 0) {
            product.low += addend_low;
            const std::uint64_t carry = product.low < addend_low ? 1u : 0u;
            product.high += addend_high + carry;
        }
        addend_high = (addend_high << 1) | (addend_low >> 63);
        addend_low <<= 1;
        b >>= 1;
    }
    return product;
}

void check_one_multiplication(std::uint64_t a, std::uint64_t b) {
    const detail::Product128 expected = multiply_full_slowly(a, b);

    const detail::Product128 portable = detail::multiply_full_portable(a, b);
    CHECK_EQUAL_AT(a, portable.low, expected.low);
    CHECK_EQUAL_AT(a, portable.high, expected.high);

    const detail::Product128 selected = detail::multiply_full(a, b);
    CHECK_EQUAL_AT(a, selected.low, expected.low);
    CHECK_EQUAL_AT(a, selected.high, expected.high);
    CHECK_EQUAL_AT(a, detail::multiply_high(a, b), expected.high);

#if defined(PRIME_CAPACITOR_MULTIPLY_INT128)
    const detail::Product128 compiler = detail::multiply_full_int128(a, b);
    CHECK_EQUAL_AT(a, compiler.low, portable.low);
    CHECK_EQUAL_AT(a, compiler.high, portable.high);
#elif defined(PRIME_CAPACITOR_MULTIPLY_MSVC)
    const detail::Product128 compiler = detail::multiply_full_msvc(a, b);
    CHECK_EQUAL_AT(a, compiler.low, portable.low);
    CHECK_EQUAL_AT(a, compiler.high, portable.high);
#endif
}

void test_multiplication() {
    // The portable multiplication can run while the program is compiled.
    static_assert(detail::multiply_full_portable(UINT64_MAX, UINT64_MAX).low == 1, "portable multiplication is wrong");
    static_assert(detail::multiply_full_portable(UINT64_MAX, UINT64_MAX).high == UINT64_MAX - 1,
                  "portable multiplication is wrong");

    for (const std::uint64_t a : edge_values()) {
        for (const std::uint64_t b : edge_values()) {
            check_one_multiplication(a, b);
        }
    }

    RandomGenerator random(random_seed);
    for (int i = 0; i < random_multiplication_count; ++i) {
        check_one_multiplication(random.next(), random.next());
    }
    // Factors of every size, so that short and long factors meet.
    for (unsigned a_bits = 1; a_bits <= 64; ++a_bits) {
        for (unsigned b_bits = 1; b_bits <= 64; ++b_bits) {
            check_one_multiplication(random.next_with_bits(a_bits), random.next_with_bits(b_bits));
        }
    }
}

// ### Bit Counting ###

void check_bit_counts(std::uint64_t value) {
    CHECK_EQUAL_AT(value, detail::bit_length(value), detail::bit_length_portable(value));
    if (value != 0) {
        CHECK_EQUAL_AT(value, detail::count_trailing_zeros(value), detail::count_trailing_zeros_portable(value));
    }
}

void test_bit_counting() {
    CHECK_EQUAL(detail::bit_length(0), 0u);
    CHECK_EQUAL(detail::bit_length_portable(0), 0u);
    CHECK_EQUAL(detail::bit_length(1), 1u);
    CHECK_EQUAL(detail::bit_length(UINT64_MAX), 64u);
    CHECK_EQUAL(detail::count_trailing_zeros(1), 0u);
    CHECK_EQUAL(detail::count_trailing_zeros(two_to_63), 63u);

    for (unsigned shift = 0; shift < 64; ++shift) {
        const std::uint64_t power = std::uint64_t{1} << shift;
        // The portable versions are checked against the definition here, and
        // the fast versions are checked against the portable ones.
        CHECK_EQUAL_AT(power, detail::bit_length_portable(power), shift + 1);
        CHECK_EQUAL_AT(power, detail::count_trailing_zeros_portable(power), shift);
        CHECK_EQUAL_AT(power, detail::bit_length_portable(power - 1), shift);
        check_bit_counts(power);
        check_bit_counts(power - 1);
        check_bit_counts(power + 1);
        check_bit_counts(UINT64_MAX << shift);
        check_bit_counts(UINT64_MAX >> shift);
    }
    for (const std::uint64_t value : edge_values()) {
        check_bit_counts(value);
    }

    RandomGenerator random(random_seed + 1);
    for (int i = 0; i < 20000; ++i) {
        const std::uint64_t value = random.next();
        check_bit_counts(value);
        check_bit_counts(value >> random.next_below(64));
        check_bit_counts(value << random.next_below(64));
    }
}

// ### Inverse Modulo 2^64 ###

void test_inverse() {
    // 64-bit multiplication wraps at 2^64, so the product must be exactly 1.
    for (std::uint64_t odd = 1; odd < 70000; odd += 2) {
        CHECK_EQUAL_AT(odd, odd * detail::inverse_modulo_2_to_64(odd), 1u);
    }
    for (const std::uint64_t value : edge_values()) {
        const std::uint64_t odd = value | 1u;
        CHECK_EQUAL_AT(odd, odd * detail::inverse_modulo_2_to_64(odd), 1u);
    }
    RandomGenerator random(random_seed + 2);
    for (int i = 0; i < 50000; ++i) {
        const std::uint64_t odd = random.next() | 1u;
        CHECK_EQUAL_AT(odd, odd * detail::inverse_modulo_2_to_64(odd), 1u);
    }
    for (unsigned bits = 1; bits <= 64; ++bits) {
        const std::uint64_t odd = random.next_with_bits(bits) | 1u;
        CHECK_EQUAL_AT(odd, odd * detail::inverse_modulo_2_to_64(odd), 1u);
    }
}

// ### Montgomery Arithmetic ###

/// (2^doublings) mod modulus, by doubling 1 that many times.
std::uint64_t power_of_two_modulo(unsigned doublings, std::uint64_t modulus) noexcept {
    std::uint64_t value = 1;
    for (unsigned i = 0; i < doublings; ++i) {
        value = add_modulo(value, value, modulus);
    }
    return value;
}

/// The values that one modulus needs to check a pair of inputs.
struct ModulusUnderTest {
    detail::MontgomeryModulus montgomery;
    std::uint64_t modulus;
    std::uint64_t two_to_64;  // 2^64 mod modulus, by the slow calculation.
    std::uint64_t conversion; // The conversion factor that the library computed.
};

void check_montgomery_pair(const ModulusUnderTest& under_test, std::uint64_t a, std::uint64_t b) {
    const detail::MontgomeryModulus& montgomery = under_test.montgomery;
    const std::uint64_t n = under_test.modulus;
    const std::uint64_t a_reduced = a % n;
    const std::uint64_t b_reduced = b % n;

    // Converting accepts any 64-bit value, also one that is not below n.
    const std::uint64_t a_form = montgomery.to_montgomery(a, under_test.conversion);
    const std::uint64_t b_form = montgomery.to_montgomery(b, under_test.conversion);
    CHECK_EQUAL_AT(n, a_form, multiply_modulo(a_reduced, under_test.two_to_64, n));
    CHECK_EQUAL_AT(n, b_form, multiply_modulo(b_reduced, under_test.two_to_64, n));
    CHECK_EQUAL_AT(n, montgomery.from_montgomery(a_form), a_reduced);
    CHECK_EQUAL_AT(n, montgomery.from_montgomery(b_form), b_reduced);

    const std::uint64_t product = multiply_modulo(a_reduced, b_reduced, n);
    CHECK_EQUAL_AT(n, montgomery.from_montgomery(montgomery.multiply(a_form, b_form)), product);
    CHECK_EQUAL_AT(n, montgomery.multiply(a_form, b_form), multiply_modulo(product, under_test.two_to_64, n));
    CHECK_EQUAL_AT(n, montgomery.multiply(a_form, b_form), montgomery.multiply(b_form, a_form));

    const std::uint64_t square = multiply_modulo(a_reduced, a_reduced, n);
    const std::uint64_t square_form = multiply_modulo(square, under_test.two_to_64, n);
    CHECK_EQUAL_AT(n, montgomery.square(a_form), square_form);

    // Doubling works the same on plain values and on Montgomery values.
    CHECK_EQUAL_AT(n, montgomery.double_value(a_reduced), add_modulo(a_reduced, a_reduced, n));
    CHECK_EQUAL_AT(n, montgomery.double_value(a_form), add_modulo(a_form, a_form, n));

    // Doubling inside the squaring is allowed only for a modulus below 2^63.
    if (n < two_to_63) {
        CHECK_EQUAL_AT(n, montgomery.square_and_double(a_form, 0), square_form);
        CHECK_EQUAL_AT(n, montgomery.square_and_double(a_form, UINT64_MAX), add_modulo(square_form, square_form, n));
    }
}

void check_montgomery_modulus(std::uint64_t n, RandomGenerator& random) {
    const detail::MontgomeryModulus montgomery(n);
    const std::uint64_t two_to_64 = power_of_two_modulo(64, n);

    CHECK_EQUAL_AT(n, montgomery.modulus(), n);
    CHECK_EQUAL_AT(n, montgomery.one(), two_to_64);
    CHECK_EQUAL_AT(n, montgomery.minus_one(), multiply_modulo(n - 1, two_to_64, n));
    CHECK_EQUAL_AT(n, montgomery.from_montgomery(montgomery.one()), 1u);
    CHECK_EQUAL_AT(n, montgomery.from_montgomery(montgomery.minus_one()), n - 1);
    CHECK_EQUAL_AT(n, montgomery.from_montgomery(0), 0u);

    const std::uint64_t conversion = montgomery.compute_conversion_factor();
    CHECK_EQUAL_AT(n, conversion, power_of_two_modulo(128, n));

    const ModulusUnderTest under_test{montgomery, n, two_to_64, conversion};
    const std::uint64_t fixed_values[] = {0, 1, 2, n / 2, n / 2 + 1, n - 2, n - 1, n, UINT64_MAX};
    for (const std::uint64_t a : fixed_values) {
        for (const std::uint64_t b : fixed_values) {
            check_montgomery_pair(under_test, a, b);
        }
    }
    for (int i = 0; i < random_values_per_modulus; ++i) {
        check_montgomery_pair(under_test, random.next(), random.next());
        check_montgomery_pair(under_test, random.next_below(n), random.next_below(n));
    }
}

void test_montgomery() {
    RandomGenerator random(random_seed + 3);

    // Every odd modulus from 3 up to a few hundred, then the moduli next to
    // 2^32, on both sides of 2^63, and just below 2^64.
    for (std::uint64_t n = 3; n < 400; n += 2) {
        check_montgomery_modulus(n, random);
    }
    for (std::uint64_t offset = 1; offset < 64; offset += 2) {
        check_montgomery_modulus(two_to_32 - offset, random);
        check_montgomery_modulus(two_to_32 + offset, random);
        check_montgomery_modulus(two_to_63 - offset, random);
        check_montgomery_modulus(two_to_63 + offset, random);
        check_montgomery_modulus(UINT64_MAX - offset + 1, random);
    }
    for (unsigned bits = 2; bits <= 64; ++bits) {
        for (int i = 0; i < random_moduli_per_bit_length; ++i) {
            check_montgomery_modulus(random.next_with_bits(bits) | 1u, random);
        }
    }
}

// ### Small Primes And Trial Division ###

void test_small_primes() {
    std::size_t count = 0;
    for (std::uint32_t n = 0; n < detail::small_prime_limit; ++n) {
        const bool expected = test_support::is_prime_by_trial_division(n);
        CHECK_EQUAL_AT(n, detail::small_prime_flags.is_prime[n], expected);
        if (expected && count < detail::small_prime_count) {
            CHECK_EQUAL_AT(n, detail::small_prime_list.values[count], n);
        }
        count += expected ? 1u : 0u;
    }
    CHECK_EQUAL(detail::small_prime_count, count);
    CHECK_EQUAL(detail::small_prime_count, 564u);
    CHECK_EQUAL(detail::small_prime_list.values[0], 2u);
    CHECK_EQUAL(detail::small_prime_list.values[detail::first_trial_prime_index], 7u);
}

void check_divisor(std::uint64_t prime, const detail::TrialDivisor& divisor, RandomGenerator& random) {
    CHECK_EQUAL_AT(prime, prime * divisor.inverse, 1u);
    CHECK_EQUAL_AT(prime, divisor.largest_quotient, UINT64_MAX / prime);

    const auto check_value = [&](std::uint64_t n) {
        if (detail::is_divisible(n, divisor) != (n % prime == 0)) {
            // Name both numbers, because the input alone does not say which divisor failed.
            test_support::report_failure(__FILE__, __LINE__, std::to_string(n),
                                         "is_divisible disagrees with the % operator for the prime " +
                                             std::to_string(prime) + ".");
        }
        ++test_support::counters().checks;
    };
    // A multiple and both of its neighbors. The subtraction and the addition
    // wrap at the ends of the range, which still gives valid inputs.
    const auto check_near_multiple = [&](std::uint64_t quotient) {
        const std::uint64_t multiple = prime * quotient;
        check_value(multiple - 1);
        check_value(multiple);
        check_value(multiple + 1);
    };

    for (std::uint64_t n = 0; n < exhaustive_divisibility_limit; ++n) {
        check_value(n);
    }
    for (const std::uint64_t value : edge_values()) {
        check_value(value);
    }
    check_near_multiple(0);
    check_near_multiple(1);
    check_near_multiple(divisor.largest_quotient);
    check_near_multiple(divisor.largest_quotient - 1);
    for (int i = 0; i < random_values_per_divisor; ++i) {
        check_value(random.next());
        check_near_multiple(random.next_below(divisor.largest_quotient + 1));
    }
}

void test_trial_division() {
    RandomGenerator random(random_seed + 4);

    check_divisor(3, detail::trial_divisor_3, random);
    check_divisor(5, detail::trial_divisor_5, random);
    for (std::size_t i = 0; i < detail::trial_divisor_count; ++i) {
        const std::uint64_t prime = detail::small_prime_list.values[detail::first_trial_prime_index + i];
        check_divisor(prime, detail::trial_divisor_table.divisors[i], random);
    }

    CHECK_EQUAL(detail::trial_divisor_count_for(0), detail::short_trial_divisor_count);
    CHECK_EQUAL(detail::trial_divisor_count_for(detail::long_trial_division_start - 1), detail::short_trial_divisor_count);
    CHECK_EQUAL(detail::trial_divisor_count_for(detail::long_trial_division_start), detail::trial_divisor_count);
    CHECK_EQUAL(detail::trial_divisor_count_for(UINT64_MAX), detail::trial_divisor_count);

    // The block test must agree with dividing by each trial prime in turn.
    const auto has_divisor_by_division = [](std::uint64_t n, std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) {
            if (n % detail::small_prime_list.values[detail::first_trial_prime_index + i] == 0) {
                return true;
            }
        }
        return false;
    };
    const std::size_t counts[] = {0, detail::trial_divisor_block, detail::short_trial_divisor_count, detail::trial_divisor_count};
    const auto check_blocks = [&](std::uint64_t n) {
        for (const std::size_t count : counts) {
            CHECK_EQUAL_AT(n, detail::has_trial_divisor(n, count), has_divisor_by_division(n, count));
        }
    };
    for (std::uint64_t n = detail::small_prime_limit; n < detail::small_prime_limit + 30000; ++n) {
        check_blocks(n);
    }
    for (unsigned bits = 13; bits <= 64; ++bits) {
        for (int i = 0; i < 500; ++i) {
            check_blocks(random.next_with_bits(bits));
        }
    }
    // Each trial prime times a number with no small factor has exactly that
    // one trial prime as a divisor, so the result depends on the count.
    for (std::size_t i = 0; i < detail::trial_divisor_count; ++i) {
        const std::uint64_t prime = detail::small_prime_list.values[detail::first_trial_prime_index + i];
        check_blocks(prime * 4099);
        check_blocks(prime * 1000003);
    }
}

// ### Prime Table Layout ###

void test_wheel_tables() {
    // A number has a bit in the table when it shares no factor with 30.
    const auto has_bit = [](unsigned residue) { return std::gcd(residue, 30u) == 1; };

    CHECK_EQUAL(detail::wheel_size, 30u);
    const unsigned expected_residues[8] = {1, 7, 11, 13, 17, 19, 23, 29};
    for (unsigned index = 0; index < 8; ++index) {
        CHECK_EQUAL_AT(index, static_cast<unsigned>(detail::wheel.residues[index]), expected_residues[index]);
    }

    for (unsigned residue = 0; residue < 30; ++residue) {
        unsigned expected_bit = 0;
        unsigned expected_above = 0;
        unsigned expected_below = 0;
        unsigned next_index = 0;
        for (unsigned other = 0; other < 30; ++other) {
            if (!has_bit(other)) {
                continue;
            }
            const unsigned bit = 1u << next_index;
            ++next_index;
            expected_bit |= other == residue ? bit : 0u;
            expected_above |= other > residue ? bit : 0u;
            expected_below |= other < residue ? bit : 0u;
        }
        CHECK_EQUAL_AT(residue, static_cast<unsigned>(detail::wheel.bit[residue]), expected_bit);
        CHECK_EQUAL_AT(residue, static_cast<unsigned>(detail::wheel.bits_above[residue]), expected_above);
        CHECK_EQUAL_AT(residue, static_cast<unsigned>(detail::wheel.bits_below[residue]), expected_below);
        CHECK_EQUAL_AT(residue, detail::has_wheel_bit(residue), has_bit(residue));

        unsigned expected_gap_to_next = 1;
        while (!has_bit((residue + expected_gap_to_next) % 30)) {
            ++expected_gap_to_next;
        }
        unsigned expected_gap_to_previous = 1;
        while (!has_bit((residue + 30 - expected_gap_to_previous) % 30)) {
            ++expected_gap_to_previous;
        }
        CHECK_EQUAL_AT(residue, static_cast<unsigned>(detail::wheel.gap_to_next[residue]), expected_gap_to_next);
        CHECK_EQUAL_AT(residue, static_cast<unsigned>(detail::wheel.gap_to_previous[residue]), expected_gap_to_previous);
    }

    for (unsigned byte = 1; byte < 256; ++byte) {
        unsigned expected_lowest = 8;
        unsigned expected_highest = 0;
        for (unsigned index = 0; index < 8; ++index) {
            if (((byte >> index) & 1u) != 0) {
                expected_lowest = index < expected_lowest ? index : expected_lowest;
                expected_highest = index;
            }
        }
        CHECK_EQUAL_AT(byte, static_cast<unsigned>(detail::wheel.lowest_bit_index[byte]), expected_lowest);
        CHECK_EQUAL_AT(byte, static_cast<unsigned>(detail::wheel.highest_bit_index[byte]), expected_highest);
    }
}

void run_tests() {
    test_multiplication();
    test_bit_counting();
    test_inverse();
    test_montgomery();
    test_small_primes();
    test_trial_division();
    test_wheel_tables();
}

} // namespace

int main() {
    return test_support::run("test-arithmetic", run_tests);
}
