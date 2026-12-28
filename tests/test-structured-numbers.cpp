/*
This file is part of Prime Capacitor
test-structured-numbers.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-28
Summary: Tests the recognizer for central binomial, Catalan, and ternary
         Fuss-Catalan numbers, the factoring with twice the bit length as
         the bound, and the splits of 4y^4 + 1 and of the two Aurifeuillean
         families, against values built by
         exact recurrences and by Kummer's theorem.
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
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/structured-numbers.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::BoundedFactorization;
using prime_capacitor::CofactorKind;
using prime_capacitor::CombinatorialFactorization;
using prime_capacitor::CombinatorialFamily;
using prime_capacitor::CombinatorialMatch;
using prime_capacitor::FactorPart;
using prime_capacitor::PartStatus;
using prime_capacitor::PrimeFactor;
using prime_capacitor::SophieGermainSplit;
using test_support::RandomGenerator;
using test_support::TierValue;

constexpr CombinatorialFamily all_families[] = {CombinatorialFamily::central_binomial, CombinatorialFamily::catalan,
                                                CombinatorialFamily::ternary_fuss_catalan};

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// Every member with an index up to this limit is recognized, together with
/// its neighbors v - 1, v + 1, 2v, and 3v + 1.
constexpr TierValue<std::uint64_t> enumerated_index_limit{128, 1024};

/// The random numbers compared with the reference list, and their largest
/// bit length.
constexpr int random_value_count = 3000;
constexpr std::size_t largest_random_bits = 4000;

/// The reference list holds every member of every family with up to this
/// many bits, so that it is complete for the random numbers above and for
/// every neighbor of the enumerated members.
constexpr std::size_t reference_bits = largest_random_bits + 1;

/// The largest y of the numbers 4y^4 + 1 that are split.
constexpr std::uint64_t largest_small_y = 4096;

// ### Reference Values ###

// The members are built here by exact recurrences, not by the library's
// Legendre code:
//   B(n + 1) = B(n) * 2(2n + 1) / (n + 1), with B(1) = 2;
//   C(n) = B(n) / (n + 1);
//   T(n + 1) = T(n) * (3n + 1)(3n + 2)(3n + 3) / ((n + 1)(2n + 1)(2n + 2)),
//   with T(1) = C(3, 1) = 3, and F(n) = T(n) / (2n + 1).
// Each division is checked to be exact.

using MemberList = std::vector<std::pair<CombinatorialFamily, std::uint64_t>>;
using ReferenceMap = std::map<BigInteger, MemberList>;

BigInteger exact_quotient(const BigInteger& value, std::uint64_t divisor) {
    const BigInteger::DivisionResult division = value.divide(BigInteger(divisor));
    CHECK_AT(value, division.remainder.is_zero());
    return division.quotient;
}

/// The members of one family for n = 1, 2, ..., up to the first member
/// with more than bit_limit bits, which is included. Element i is index i + 1.
std::vector<BigInteger> reference_members(CombinatorialFamily family, std::size_t bit_limit) {
    std::vector<BigInteger> members;
    if (family == CombinatorialFamily::ternary_fuss_catalan) {
        BigInteger ternary(3);
        for (std::uint64_t n = 1;; ++n) {
            members.push_back(exact_quotient(ternary, 2 * n + 1));
            if (members.back().bit_length() > bit_limit) {
                return members;
            }
            ternary = exact_quotient(ternary.times((3 * n + 1) * (3 * n + 2) * (3 * n + 3)),
                                     (n + 1) * (2 * n + 1) * (2 * n + 2));
        }
    }
    BigInteger central(2);
    for (std::uint64_t n = 1;; ++n) {
        members.push_back(family == CombinatorialFamily::catalan ? exact_quotient(central, n + 1) : central);
        if (members.back().bit_length() > bit_limit) {
            return members;
        }
        central = exact_quotient(central.times(2 * (2 * n + 1)), n + 1);
    }
}

/// Every member of the three families up to the first member of more than
/// reference_bits bits in each, keyed by value. Each list is in family
/// order and then index order, the order that the library returns.
struct Reference {
    ReferenceMap members;
    std::vector<BigInteger> by_index[3];
};

Reference build_reference() {
    Reference reference;
    for (std::size_t family_index = 0; family_index < 3; ++family_index) {
        const CombinatorialFamily family = all_families[family_index];
        reference.by_index[family_index] = reference_members(family, reference_bits);
        const std::vector<BigInteger>& members = reference.by_index[family_index];
        for (std::size_t index = 0; index < members.size(); ++index) {
            reference.members[members[index]].emplace_back(family, static_cast<std::uint64_t>(index + 1));
        }
    }
    return reference;
}

MemberList lookup(const Reference& reference, const BigInteger& value) {
    const auto found = reference.members.find(value);
    return found == reference.members.end() ? MemberList() : found->second;
}

MemberList members_of(const std::vector<CombinatorialMatch>& matches) {
    MemberList list;
    for (const CombinatorialMatch& match : matches) {
        list.emplace_back(match.family, match.index);
    }
    return list;
}

/// The product of the prime powers, multiplied in a balanced tree. Each
/// power is built by repeated multiplication.
BigInteger reference_product(const std::vector<PrimeFactor>& factors) {
    std::vector<BigInteger> level;
    for (const PrimeFactor& factor : factors) {
        BigInteger power(1);
        for (unsigned step = 0; step < factor.exponent; ++step) {
            power = power.times(factor.prime);
        }
        level.push_back(power);
    }
    if (level.empty()) {
        return BigInteger(1);
    }
    while (level.size() > 1) {
        std::vector<BigInteger> above;
        for (std::size_t index = 0; index + 1 < level.size(); index += 2) {
            above.push_back(level[index].times(level[index + 1]));
        }
        if (level.size() % 2 != 0) {
            above.push_back(level.back());
        }
        level = std::move(above);
    }
    return level.front();
}

/// True when the primes are in ascending order, each is prime, and each
/// exponent is at least 1.
bool is_valid_factor_list(const std::vector<PrimeFactor>& factors) {
    for (std::size_t index = 0; index < factors.size(); ++index) {
        if (!prime_capacitor::is_prime(factors[index].prime) || factors[index].exponent == 0) {
            return false;
        }
        if (index > 0 && factors[index - 1].prime >= factors[index].prime) {
            return false;
        }
    }
    return true;
}

/// Recognizes value and compares the result with the expected members. Each
/// match must carry a valid factorization that multiplies back to value.
void check_recognition(const BigInteger& value, const MemberList& expected) {
    const std::vector<CombinatorialMatch> matches = prime_capacitor::recognize_combinatorial_number(value);
    CHECK_AT(value, members_of(matches) == expected);
    for (const CombinatorialMatch& match : matches) {
        CHECK_AT(value, is_valid_factor_list(match.factors));
        CHECK_AT(value, reference_product(match.factors) == value);
    }
}

// ### Kummer Reference ###

// Kummer's theorem: the exponent of a prime p in C(a + b, a) is the number of
// carries when a and b are added in base p. So the exponent of p in
// C(2n, n) is the carries of n + n, in the Catalan number C(2n, n) / (n + 1)
// it is that minus the exponent of p in n + 1, and in the ternary number
// C(3n, n) / (2n + 1) it is the carries of n + 2n minus the exponent of p in
// 2n + 1.

std::uint64_t carries_in_base(std::uint64_t a, std::uint64_t b, std::uint64_t p) {
    std::uint64_t carries = 0;
    std::uint64_t carry = 0;
    while (a != 0 || b != 0 || carry != 0) {
        carry = (a % p + b % p + carry) >= p ? 1 : 0;
        carries += carry;
        a /= p;
        b /= p;
    }
    return carries;
}

std::uint64_t exponent_in(std::uint64_t value, std::uint64_t p) {
    std::uint64_t exponent = 0;
    while (value % p == 0) {
        value /= p;
        ++exponent;
    }
    return exponent;
}

std::vector<PrimeFactor> kummer_factors(CombinatorialFamily family, std::uint64_t n) {
    const std::uint64_t range = family == CombinatorialFamily::ternary_fuss_catalan ? 3 * n : 2 * n;
    const std::vector<bool> is_prime = test_support::sieve_below(range + 1);
    std::vector<PrimeFactor> factors;
    for (std::uint64_t p = 2; p <= range; ++p) {
        if (!is_prime[static_cast<std::size_t>(p)]) {
            continue;
        }
        std::uint64_t carries = 0;
        std::uint64_t removed = 0;
        switch (family) {
        case CombinatorialFamily::central_binomial:
            carries = carries_in_base(n, n, p);
            break;
        case CombinatorialFamily::catalan:
            carries = carries_in_base(n, n, p);
            removed = exponent_in(n + 1, p);
            break;
        case CombinatorialFamily::ternary_fuss_catalan:
            carries = carries_in_base(n, 2 * n, p);
            removed = exponent_in(2 * n + 1, p);
            break;
        }
        CHECK_AT(p, carries >= removed);
        if (carries > removed) {
            factors.push_back(PrimeFactor{p, static_cast<unsigned>(carries - removed)});
        }
    }
    return factors;
}

/// The expected figures for one large member.
struct LargeMember {
    CombinatorialFamily family;
    std::uint64_t index;
    std::size_t bits;
    std::size_t distinct_primes;
    std::uint64_t primes_with_multiplicity;
    std::uint64_t largest_prime;
};

/// Builds a large member from the Kummer reference, checks the expected
/// figures, and checks that the library recognizes and factors it.
BigInteger check_large_member(const LargeMember& expected) {
    const std::vector<PrimeFactor> factors = kummer_factors(expected.family, expected.index);
    std::uint64_t with_multiplicity = 0;
    for (const PrimeFactor& factor : factors) {
        with_multiplicity += factor.exponent;
    }
    const BigInteger value = reference_product(factors);
    CHECK_EQUAL_AT(expected.index, value.bit_length(), expected.bits);
    CHECK_EQUAL_AT(expected.index, factors.size(), expected.distinct_primes);
    CHECK_EQUAL_AT(expected.index, with_multiplicity, expected.primes_with_multiplicity);
    CHECK_EQUAL_AT(expected.index, factors.back().prime, expected.largest_prime);
    CHECK_EQUAL_AT(expected.index, factors.back().exponent, 1u);

    CHECK_AT(expected.index, prime_capacitor::combinatorial_factors(expected.family, expected.index) == factors);
    CHECK_AT(expected.index, prime_capacitor::combinatorial_value(expected.family, expected.index) == value);
    const std::vector<CombinatorialMatch> matches = prime_capacitor::recognize_combinatorial_number(value);
    CHECK_EQUAL_AT(expected.index, matches.size(), std::size_t{1});
    if (matches.size() == 1) {
        CHECK_AT(expected.index, matches[0].family == expected.family);
        CHECK_EQUAL_AT(expected.index, matches[0].index, expected.index);
        CHECK_AT(expected.index, matches[0].factors == factors);
    }
    return value;
}

// ### Other Helpers ###

template <typename Exception, typename Action>
bool throws(Action&& action) {
    try {
        action();
    } catch (const Exception&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

/// A random number with exactly bits bits.
BigInteger random_value(RandomGenerator& random, std::size_t bits) {
    std::vector<std::uint64_t> words((bits + 63) / 64);
    for (std::uint64_t& word : words) {
        word = random.next();
    }
    const std::size_t top_bits = bits - 64 * (words.size() - 1);
    if (top_bits < 64) {
        words.back() &= (std::uint64_t{1} << top_bits) - 1;
    }
    words.back() |= std::uint64_t{1} << (top_bits - 1);
    return BigInteger::from_words(words);
}

BigInteger sophie_germain_value(const BigInteger& y) {
    const BigInteger y_squared = y.times(y);
    return y_squared.times(y_squared).times(4).plus(1);
}

/// Checks the split of 4y^4 + 1 for this y: the parts, their exponents, and
/// their product. The statuses are checked by the callers.
std::optional<SophieGermainSplit> check_split(const BigInteger& y) {
    const BigInteger value = sophie_germain_value(y);
    const std::optional<SophieGermainSplit> split = prime_capacitor::split_sophie_germain(value);
    CHECK_AT(y, split.has_value());
    if (!split) {
        return split;
    }
    const BigInteger twice_y_squared = y.times(y).times(2);
    CHECK_AT(y, split->y == y);
    CHECK_AT(y, split->smaller.value == twice_y_squared.minus(y.times(2)).plus(1));
    CHECK_AT(y, split->larger.value == twice_y_squared.plus(y.times(2)).plus(1));
    CHECK_EQUAL_AT(y, split->smaller.exponent, 1u);
    CHECK_EQUAL_AT(y, split->larger.exponent, 1u);
    CHECK_AT(y, split->smaller.value.times(split->larger.value) == value);
    return split;
}

// ### Tests ###

void test_small_terms() {
    // The first terms of each family, computed from the definitions with
    // math.comb in a Python script.
    const std::vector<std::uint64_t> expected[3] = {
        {2, 6, 20, 70, 252}, {1, 2, 5, 14, 42}, {1, 3, 12, 55, 273, 1428, 7752}};
    for (std::size_t family_index = 0; family_index < 3; ++family_index) {
        const CombinatorialFamily family = all_families[family_index];
        for (std::size_t index = 0; index < expected[family_index].size(); ++index) {
            const std::uint64_t n = index + 1;
            const BigInteger value(expected[family_index][index]);
            CHECK_AT(n, prime_capacitor::combinatorial_value(family, n) == value);
            const std::vector<CombinatorialMatch> matches = prime_capacitor::recognize_combinatorial_number(value);
            bool found = false;
            for (const CombinatorialMatch& match : matches) {
                found = found || (match.family == family && match.index == n);
            }
            CHECK_AT(n, found);
        }
    }
    // The values that belong to two families, from a Python enumeration of
    // every index up to 400.
    check_recognition(BigInteger(1),
                      {{CombinatorialFamily::catalan, 1}, {CombinatorialFamily::ternary_fuss_catalan, 1}});
    check_recognition(BigInteger(2), {{CombinatorialFamily::central_binomial, 1}, {CombinatorialFamily::catalan, 2}});
    CHECK(prime_capacitor::recognize_combinatorial_number(BigInteger(1))[0].factors.empty());
    // 273 = 3 * 7 * 13.
    const std::vector<PrimeFactor> expected_273 = {{3, 1}, {7, 1}, {13, 1}};
    CHECK(prime_capacitor::combinatorial_factors(CombinatorialFamily::ternary_fuss_catalan, 5) == expected_273);
}

void test_enumerated_members(const Reference& reference) {
    const std::uint64_t limit = enumerated_index_limit.value();
    for (std::size_t family_index = 0; family_index < 3; ++family_index) {
        const std::vector<BigInteger>& members = reference.by_index[family_index];
        CHECK(members.size() > limit);
        // The neighbors of every enumerated member lie inside the reference
        // list, so a missing entry means the neighbor is not a member.
        for (const std::vector<BigInteger>& family_members : reference.by_index) {
            CHECK(family_members.back() > members[static_cast<std::size_t>(limit - 1)].times(3).plus(1));
        }
        for (std::uint64_t n = 1; n <= limit && n <= members.size(); ++n) {
            const BigInteger& value = members[static_cast<std::size_t>(n - 1)];
            check_recognition(value, lookup(reference, value));
            if (value > BigInteger(1)) {
                const BigInteger below = value.minus(1);
                check_recognition(below, lookup(reference, below));
            }
            for (const BigInteger& neighbor : {value.plus(1), value.times(2), value.times(3).plus(1)}) {
                check_recognition(neighbor, lookup(reference, neighbor));
            }
        }
    }
}

void test_random_values(const Reference& reference) {
    for (const std::vector<BigInteger>& family_members : reference.by_index) {
        CHECK(family_members.back().bit_length() > reference_bits);
    }
    RandomGenerator random(0x5354525543545552u);
    for (int count = 0; count < random_value_count; ++count) {
        const std::size_t bits = 1 + static_cast<std::size_t>(random.next_below(largest_random_bits));
        const BigInteger value = random_value(random, bits);
        const MemberList expected = lookup(reference, value);
        CHECK_AT(value, members_of(prime_capacitor::recognize_combinatorial_number(value)) == expected);
    }
}

void test_bound_on_members(const Reference& reference) {
    const std::uint64_t limit = enumerated_index_limit.value();
    for (std::size_t family_index = 0; family_index < 3; ++family_index) {
        const std::vector<BigInteger>& members = reference.by_index[family_index];
        for (std::uint64_t n = 1; n <= limit && n <= members.size(); ++n) {
            const BigInteger& value = members[static_cast<std::size_t>(n - 1)];
            const CombinatorialFactorization result = prime_capacitor::factor_combinatorial_number(value);
            CHECK_AT(value, members_of(result.matches) == lookup(reference, value));
            CHECK_AT(value, result.factorization.cofactor == BigInteger(1));
            CHECK_AT(value, result.factorization.cofactor_kind == CofactorKind::one);
            CHECK_AT(value, reference_product(result.factorization.factors) == value);

            // The bound without the recognizer: every prime factor is at most
            // twice the bit length.
            const std::uint64_t bound = 2 * static_cast<std::uint64_t>(value.bit_length());
            CHECK_EQUAL_AT(value, prime_capacitor::combinatorial_factor_bound(value), bound);
            const BoundedFactorization bounded = prime_capacitor::factor_with_bound(value, bound);
            CHECK_AT(value, bounded.cofactor == BigInteger(1));
            for (const PrimeFactor& factor : bounded.factors) {
                CHECK_AT(value, factor.prime <= bound);
            }
        }
    }
}

void test_published_figures() {
    // Figures recomputed with a Python script that counts carries in base p:
    // F(4096) has 11,264 bits, 926 distinct primes, 937 primes counted with
    // multiplicity, and largest prime 12,281; F(65536) has 180,519 bits,
    // 11,109, 11,152, and 196,597.
    check_large_member({CombinatorialFamily::ternary_fuss_catalan, 4096, 11264, 926, 937, 12281});
    check_large_member({CombinatorialFamily::ternary_fuss_catalan, 65536, 180519, 11109, 11152, 196597});
}

void test_not_a_member() {
    // 10,403 = 101 * 103 has 14 bits, so the bound is 28. Values below 2^64
    // are factored completely.
    const BigInteger value(10403);
    CHECK_EQUAL(prime_capacitor::combinatorial_factor_bound(value), std::uint64_t{28});
    const CombinatorialFactorization result = prime_capacitor::factor_combinatorial_number(value);
    CHECK(result.matches.empty());
    const std::vector<PrimeFactor> expected = {{101, 1}, {103, 1}};
    CHECK(result.factorization.factors == expected);
    CHECK(result.factorization.cofactor == BigInteger(1));
    CHECK(result.factorization.cofactor_kind == CofactorKind::one);
    CHECK(result.factorization.factors[0].prime > prime_capacitor::combinatorial_factor_bound(value));

    // The bound for the value 1 is 2, the smallest that factor_with_bound
    // accepts; for a value of the full capacity it is 2^22.
    CHECK_EQUAL(prime_capacitor::combinatorial_factor_bound(BigInteger(1)), std::uint64_t{2});
    const std::size_t capacity = prime_capacitor::big_integer_capacity_bits;
    const BigInteger largest = BigInteger::power_of_two(capacity - 1).minus(1).times(2).plus(1);
    CHECK_EQUAL(largest.bit_length(), capacity);
    CHECK_EQUAL(prime_capacitor::combinatorial_factor_bound(largest), std::uint64_t{1} << 22);
}

void test_boundary_values(const Reference& reference) {
    // Powers of 2 and the largest 64-bit value, with their neighbors. The
    // reference list covers them, so it gives the expected answer.
    for (const std::uint64_t value : {std::uint64_t{1} << 32, std::uint64_t{1} << 63, UINT64_MAX}) {
        for (const BigInteger& near : {BigInteger(value).minus(1), BigInteger(value), BigInteger(value).plus(1)}) {
            check_recognition(near, lookup(reference, near));
            CHECK_AT(near, !prime_capacitor::split_sophie_germain(near).has_value());
        }
    }
    // Numbers of the full capacity have no candidate the screen keeps, and
    // never cause std::length_error.
    const std::size_t capacity = prime_capacitor::big_integer_capacity_bits;
    const BigInteger all_ones = BigInteger::power_of_two(capacity - 1).minus(1).times(2).plus(1);
    CHECK(prime_capacitor::recognize_combinatorial_number(all_ones).empty());
    CHECK(!prime_capacitor::split_sophie_germain(all_ones).has_value());
    RandomGenerator random(0x434150414349545Fu);
    const BigInteger random_full = random_value(random, capacity);
    CHECK(prime_capacitor::recognize_combinatorial_number(random_full).empty());
}

void test_sophie_germain() {
    // Every y from 2 to 4,096. A Python script confirmed that none of the
    // neighbors value - 2, value - 1, value + 1, value + 2 has the form
    // 4y^4 + 1 for these y. The parts are below 2^26, so their status is
    // checked against trial division.
    for (std::uint64_t y = 2; y <= largest_small_y; ++y) {
        const BigInteger y_value(y);
        const std::optional<SophieGermainSplit> split = check_split(y_value);
        if (!split) {
            continue;
        }
        const std::uint64_t smaller = *split->smaller.value.to_uint64();
        const std::uint64_t larger = *split->larger.value.to_uint64();
        const PartStatus smaller_status =
            test_support::is_prime_by_trial_division(smaller) ? PartStatus::prime : PartStatus::composite;
        const PartStatus larger_status =
            test_support::is_prime_by_trial_division(larger) ? PartStatus::prime : PartStatus::composite;
        CHECK_AT(y, split->smaller.status == smaller_status);
        CHECK_AT(y, split->larger.status == larger_status);
        const BigInteger value = sophie_germain_value(y_value);
        CHECK_AT(y, !prime_capacitor::split_sophie_germain(value.minus(2)).has_value());
        CHECK_AT(y, !prime_capacitor::split_sophie_germain(value.minus(1)).has_value());
        CHECK_AT(y, !prime_capacitor::split_sophie_germain(value.plus(1)).has_value());
        CHECK_AT(y, !prime_capacitor::split_sophie_germain(value.plus(2)).has_value());
    }

    // The statuses of the first four, checked with Python by trial division:
    // 65 = 5 * 13, 325 = 13 * 25, 1025 = 25 * 41, 2501 = 41 * 61.
    const PartStatus expected[4][2] = {{PartStatus::prime, PartStatus::prime},
                                       {PartStatus::prime, PartStatus::composite},
                                       {PartStatus::composite, PartStatus::prime},
                                       {PartStatus::prime, PartStatus::prime}};
    const std::uint64_t expected_values[4][2] = {{5, 13}, {13, 25}, {25, 41}, {41, 61}};
    for (std::uint64_t y = 2; y <= 5; ++y) {
        const std::optional<SophieGermainSplit> split = prime_capacitor::split_sophie_germain(
            sophie_germain_value(BigInteger(y)));
        CHECK_AT(y, split.has_value());
        if (split) {
            const std::size_t row = static_cast<std::size_t>(y - 2);
            CHECK_AT(y, split->smaller.value == BigInteger(expected_values[row][0]));
            CHECK_AT(y, split->larger.value == BigInteger(expected_values[row][1]));
            CHECK_AT(y, split->smaller.status == expected[row][0]);
            CHECK_AT(y, split->larger.status == expected[row][1]);
        }
    }

    // y = 2^40 + 29 is the first y from 2^40 with a part that passes the
    // strong probable-prime test to base 2, found with a Python script. The
    // smaller part, 2,417,851,639,354,602,674,980,441 (82 bits), is
    // divisible by 1,877 and fails the test, so it is composite; the larger
    // part, 2,417,851,639,359,000,721,491,661, passes, so it stays unknown.
    {
        const BigInteger y = BigInteger((std::uint64_t{1} << 40) + 29);
        const std::optional<SophieGermainSplit> split = check_split(y);
        if (split) {
            CHECK(split->smaller.value ==
                  BigInteger::from_decimal("2417851639354602674980441"));
            CHECK(split->larger.value ==
                  BigInteger::from_decimal("2417851639359000721491661"));
            CHECK(split->smaller.status == PartStatus::composite);
            CHECK(split->larger.status == PartStatus::unknown);
        }
    }

    // y = 2^1024 + 1 gives a value of 4,099 bits and two parts of 2,050 bits,
    // the smaller divisible by 5. A Python script confirmed that the larger
    // leaves the remainder 3 when divided by 5 and that both fail the strong
    // probable-prime test to base 2, so both are proven composite.
    {
        const BigInteger y = BigInteger::power_of_two(1024).plus(1);
        const BigInteger value = sophie_germain_value(y);
        CHECK_EQUAL(value.bit_length(), std::size_t{4099});
        const std::optional<SophieGermainSplit> split = check_split(y);
        if (split) {
            CHECK_EQUAL(split->smaller.value.bit_length(), std::size_t{2050});
            CHECK_EQUAL(split->larger.value.bit_length(), std::size_t{2050});
            CHECK(split->smaller.value.modulo(BigInteger(5)).is_zero());
            CHECK(split->larger.value.modulo(BigInteger(5)) == BigInteger(3));
            CHECK(split->smaller.status == PartStatus::composite);
            CHECK(split->larger.status == PartStatus::composite);
        }
        for (const std::uint64_t offset : {std::uint64_t{1}, std::uint64_t{2}}) {
            CHECK(!prime_capacitor::split_sophie_germain(value.minus(offset)).has_value());
            CHECK(!prime_capacitor::split_sophie_germain(value.plus(offset)).has_value());
        }
    }

    // 5 is 4 * 1^4 + 1, but y = 1 gives the part 1, so it is not split.
    for (const std::uint64_t value : {0u, 1u, 4u, 5u, 64u, 66u}) {
        CHECK_AT(value, !prime_capacitor::split_sophie_germain(BigInteger(value)).has_value());
    }
}

BigInteger fifth_at_five_value(const BigInteger& u) {
    const BigInteger x = u.times(u).times(BigInteger(5));
    const BigInteger x_squared = x.times(x);
    return x_squared.times(x_squared).plus(x_squared.times(x)).plus(x_squared).plus(x).plus(1);
}

BigInteger sixth_at_three_value(const BigInteger& u) {
    const BigInteger y = u.times(u).times(BigInteger(3));
    return y.times(y).minus(y).plus(1);
}

void test_aurifeuillean() {
    using prime_capacitor::AurifeuilleanFamily;
    using prime_capacitor::AurifeuilleanSplit;

    // Every u up to 2,048 in both families. The parts must multiply back to
    // the value, share no factor, both exceed 1, and name the right u and
    // family. Nothing here trusts the identity: each split is checked by
    // multiplication against the value it came from.
    const std::uint64_t largest_u = test_support::long_tier() ? 2048 : 512;
    for (std::uint64_t raw = 1; raw <= largest_u; ++raw) {
        const BigInteger u(raw);
        const BigInteger fifth = fifth_at_five_value(u);
        const std::optional<AurifeuilleanSplit> fifth_split = prime_capacitor::split_aurifeuillean(fifth);
        CHECK_AT(raw, fifth_split.has_value());
        if (fifth_split) {
            CHECK_EQUAL_AT(raw, fifth_split->family, AurifeuilleanFamily::fifth_at_five);
            CHECK_EQUAL_AT(raw, fifth_split->u, u);
            CHECK_EQUAL_AT(raw, fifth_split->smaller.value.times(fifth_split->larger.value), fifth);
            CHECK_AT(raw, fifth_split->smaller.value > BigInteger(1));
            CHECK_AT(raw, fifth_split->smaller.value <= fifth_split->larger.value);
            CHECK_EQUAL_AT(raw, prime_capacitor::gcd(fifth_split->smaller.value,
                                                                        fifth_split->larger.value),
                           BigInteger(1));
        }

        // The sixth family starts at u = 2, because u = 1 gives the value 7,
        // whose smaller part would be 1. That value is below the smallest
        // member of either family, so the size floor refuses it before the
        // guard on u is consulted.
        const BigInteger sixth = sixth_at_three_value(u);
        const std::optional<AurifeuilleanSplit> sixth_split = prime_capacitor::split_aurifeuillean(sixth);
        if (raw == 1) {
            CHECK(!sixth_split.has_value());
            continue;
        }
        CHECK_AT(raw, sixth_split.has_value());
        if (sixth_split) {
            CHECK_EQUAL_AT(raw, sixth_split->family, AurifeuilleanFamily::sixth_at_three);
            CHECK_EQUAL_AT(raw, sixth_split->u, u);
            CHECK_EQUAL_AT(raw, sixth_split->smaller.value.times(sixth_split->larger.value), sixth);
            CHECK_AT(raw, sixth_split->smaller.value > BigInteger(1));
            CHECK_AT(raw, sixth_split->smaller.value <= sixth_split->larger.value);
            CHECK_EQUAL_AT(raw, prime_capacitor::gcd(sixth_split->smaller.value,
                                                                        sixth_split->larger.value),
                           BigInteger(1));
        }
    }

    // Neighbours of a member are not members. A value one away from either
    // family cannot itself be of that form, because consecutive members are
    // far apart at these sizes.
    for (std::uint64_t raw = 2; raw <= 256; ++raw) {
        for (const BigInteger& value : {fifth_at_five_value(BigInteger(raw)),
                                        sixth_at_three_value(BigInteger(raw))}) {
            for (const BigInteger& near : {value.minus(2), value.minus(1), value.plus(1), value.plus(2)}) {
                const std::optional<AurifeuilleanSplit> split = prime_capacitor::split_aurifeuillean(near);
                // A neighbour may belong to the other family; when it splits,
                // the split must still be right.
                if (split) {
                    CHECK_EQUAL_AT(raw, split->smaller.value.times(split->larger.value), near);
                }
            }
        }
    }

    // The fifth cyclotomic polynomial at an argument that is not five times a
    // square must be refused, since the identity needs that shape.
    for (std::uint64_t argument = 2; argument <= 400; ++argument) {
        const BigInteger x(argument);
        const BigInteger x_squared = x.times(x);
        const BigInteger value =
            x_squared.times(x_squared).plus(x_squared.times(x)).plus(x_squared).plus(x).plus(1);
        bool is_five_times_square = argument % 5 == 0;
        if (is_five_times_square) {
            const std::uint64_t rest = argument / 5;
            std::uint64_t root = 0;
            while ((root + 1) * (root + 1) <= rest) {
                ++root;
            }
            is_five_times_square = root * root == rest;
        }
        const std::optional<AurifeuilleanSplit> split = prime_capacitor::split_aurifeuillean(value);
        if (!is_five_times_square && split) {
            // Only acceptable if it matched the other family instead.
            CHECK_EQUAL_AT(argument, split->family, AurifeuilleanFamily::sixth_at_three);
            CHECK_EQUAL_AT(argument, split->smaller.value.times(split->larger.value), value);
        }
    }

    // The sixth cyclotomic polynomial at an argument that is not three times
    // a square must be refused. Without that check a non-member reaches the
    // part arithmetic, where it throws rather than returning no value.
    for (std::uint64_t argument = 2; argument <= 400; ++argument) {
        const BigInteger y(argument);
        const BigInteger value = y.times(y).minus(y).plus(1);
        bool is_three_times_square = argument % 3 == 0;
        if (is_three_times_square) {
            const std::uint64_t rest = argument / 3;
            std::uint64_t root = 0;
            while ((root + 1) * (root + 1) <= rest) {
                ++root;
            }
            is_three_times_square = root * root == rest && root >= 2;
        }
        const std::optional<AurifeuilleanSplit> split = prime_capacitor::split_aurifeuillean(value);
        if (is_three_times_square) {
            CHECK_AT(argument, split.has_value());
        } else if (split) {
            // Acceptable only if it matched the other family instead.
            CHECK_EQUAL_AT(argument, split->family, AurifeuilleanFamily::fifth_at_five);
            CHECK_EQUAL_AT(argument, split->smaller.value.times(split->larger.value), value);
        }
    }

    // Everything below the smallest member is refused, and a value of the
    // full capacity never throws.
    for (std::uint64_t small = 0; small < 133; ++small) {
        CHECK_AT(small, !prime_capacitor::split_aurifeuillean(BigInteger(small)).has_value());
    }
    const std::size_t capacity = prime_capacitor::big_integer_capacity_bits;
    const BigInteger all_ones = BigInteger::power_of_two(capacity - 1).minus(1).times(2).plus(1);
    CHECK(!prime_capacitor::split_aurifeuillean(all_ones).has_value());
    // All ones itself fails the remainder test, so it never reaches a root.
    // Subtracting 122 leaves a remainder that passes the sixth family's
    // screen, which does reach one.
    CHECK(!prime_capacitor::split_aurifeuillean(all_ones.minus(122)).has_value());

    // Values whose square root is the largest the library can hold. Asking
    // whether such a value is y^2 - y + 1 by squaring y would need one bit
    // more than the capacity and throw, so the question has to be asked on
    // the root instead. All ones above does not reach this, because its
    // remainder rules it out before any root is taken; these values do.
    const BigInteger half = BigInteger::power_of_two(capacity / 2);
    CHECK(!prime_capacitor::split_aurifeuillean(half.times(half.minus(1)).plus(1)).has_value());
    const BigInteger window = half.minus(1).times(half.minus(1));
    for (std::uint64_t offset = 0; offset < 600; ++offset) {
        CHECK_AT(offset, !prime_capacitor::split_aurifeuillean(window + BigInteger(offset)).has_value());
    }

    // Values far larger than anything the search could split, in both
    // families.
    const BigInteger large_u = BigInteger::power_of_two(64).plus(1);
    for (int family = 0; family < 2; ++family) {
        const BigInteger large =
            family == 0 ? fifth_at_five_value(large_u) : sixth_at_three_value(large_u);
        const std::optional<AurifeuilleanSplit> large_split = prime_capacitor::split_aurifeuillean(large);
        CHECK_AT(family, large_split.has_value());
        if (large_split) {
            CHECK_EQUAL_AT(family, large_split->u, large_u);
            CHECK_EQUAL_AT(family, large_split->smaller.value.times(large_split->larger.value), large);
            CHECK_AT(family, large_split->smaller.value <= large_split->larger.value);
        }
    }
}

void test_errors() {
    CHECK(throws<std::invalid_argument>([] { prime_capacitor::recognize_combinatorial_number(BigInteger()); }));
    CHECK(throws<std::invalid_argument>([] { prime_capacitor::factor_combinatorial_number(BigInteger()); }));
    CHECK(throws<std::invalid_argument>([] { prime_capacitor::combinatorial_factor_bound(BigInteger()); }));
    constexpr auto unknown_family = static_cast<CombinatorialFamily>(99);
    for (const CombinatorialFamily family : all_families) {
        const std::uint64_t largest = prime_capacitor::maximum_combinatorial_index(family);
        CHECK(throws<std::invalid_argument>([family] { prime_capacitor::combinatorial_value(family, 0); }));
        CHECK(throws<std::invalid_argument>([family] { prime_capacitor::combinatorial_factors(family, 0); }));
        CHECK(throws<std::length_error>(
            [family, largest] { prime_capacitor::combinatorial_value(family, largest + 1); }));
        CHECK(throws<std::length_error>(
            [family, largest] { prime_capacitor::combinatorial_factors(family, largest + 1); }));
        CHECK(throws<std::length_error>([family] { prime_capacitor::combinatorial_value(family, UINT64_MAX); }));
    }
    CHECK(throws<std::invalid_argument>([] { prime_capacitor::combinatorial_value(unknown_family, 1); }));
    CHECK(throws<std::invalid_argument>(
        [] { prime_capacitor::combinatorial_factors(unknown_family, 1); }));

    CHECK_EQUAL(std::string(prime_capacitor::combinatorial_family_name(CombinatorialFamily::central_binomial)),
                std::string("central_binomial"));
    CHECK_EQUAL(std::string(prime_capacitor::combinatorial_family_name(CombinatorialFamily::catalan)),
                std::string("catalan"));
    CHECK_EQUAL(std::string(prime_capacitor::combinatorial_family_name(CombinatorialFamily::ternary_fuss_catalan)),
                std::string("ternary_fuss_catalan"));
    CHECK_EQUAL(std::string(prime_capacitor::combinatorial_family_name(unknown_family)), std::string("unknown"));

    // Computed with Python 3.13 math.comb; see structured-numbers.cpp.
    CHECK_EQUAL(prime_capacitor::maximum_combinatorial_index(CombinatorialFamily::central_binomial),
                std::uint64_t{1048581});
    CHECK_EQUAL(prime_capacitor::maximum_combinatorial_index(CombinatorialFamily::catalan), std::uint64_t{1048591});
    CHECK_EQUAL(prime_capacitor::maximum_combinatorial_index(CombinatorialFamily::ternary_fuss_catalan),
                std::uint64_t{761259});
    CHECK_EQUAL(prime_capacitor::maximum_combinatorial_index(unknown_family), std::uint64_t{0});
}

void test_largest_indices() {
    // The value at the largest index of each family fits in a BigInteger,
    // and the recognizer finds it again; the next index is refused in
    // test_errors.
    for (const CombinatorialFamily family : all_families) {
        const std::uint64_t largest = prime_capacitor::maximum_combinatorial_index(family);
        const BigInteger value = prime_capacitor::combinatorial_value(family, largest);
        // Python 3.13 math.comb gives exactly 2,097,152 bits at each largest
        // index.
        CHECK_EQUAL_AT(largest, value.bit_length(), prime_capacitor::big_integer_capacity_bits);
        const std::vector<CombinatorialMatch> matches = prime_capacitor::recognize_combinatorial_number(value);
        CHECK_AT(largest, members_of(matches) == (MemberList{{family, largest}}));
    }
}

void test_shared_screen_exponents() {
    // B(950913), B(950914), and C(950923) all have the exponents 7, 5, 3, 2,
    // 5, and 3 for the primes 2, 3, 5, 7, 11, and 13. A copy of the
    // recognizer that printed each candidate it built showed that it builds
    // all three for the value crafted below, B(950913) and C(950923) for
    // B(950913), and all three for B(950914). So these values test the case
    // where more than one candidate passes the screen.
    struct Candidate {
        CombinatorialFamily family;
        std::uint64_t index;
    };
    constexpr Candidate candidates[] = {{CombinatorialFamily::central_binomial, 950913},
                                        {CombinatorialFamily::central_binomial, 950914},
                                        {CombinatorialFamily::catalan, 950923}};
    const std::vector<PrimeFactor> screen_powers = {{2, 7}, {3, 5}, {5, 3}, {7, 2}, {11, 5}, {13, 3}};
    for (const Candidate& candidate : candidates) {
        const std::vector<PrimeFactor> factors =
            prime_capacitor::combinatorial_factors(candidate.family, candidate.index);
        CHECK_AT(candidate.index, factors.size() >= screen_powers.size());
        if (factors.size() >= screen_powers.size()) {
            const auto screen_end = factors.begin() + static_cast<std::ptrdiff_t>(screen_powers.size());
            CHECK_AT(candidate.index, std::vector<PrimeFactor>(factors.begin(), screen_end) == screen_powers);
        }
    }

    // value = k * modulus + residue, where modulus is the product of p^(e + 1)
    // and residue the product of p^e over the six screen primes, so value has
    // the same exponents as the three candidates. k is the smallest that
    // gives 1,901,816 bits.
    constexpr std::size_t bits = 1901816;
    BigInteger modulus(1);
    BigInteger residue(1);
    for (const PrimeFactor& power : screen_powers) {
        for (unsigned step = 0; step < power.exponent; ++step) {
            modulus = modulus.times(power.prime);
            residue = residue.times(power.prime);
        }
        modulus = modulus.times(power.prime);
    }
    const BigInteger crafted =
        BigInteger::power_of_two(bits - 1).divide(modulus).quotient.plus(1).times(modulus).plus(residue);
    CHECK_EQUAL(crafted.bit_length(), bits);
    CHECK(prime_capacitor::recognize_combinatorial_number(crafted).empty());

    // The crafted value differs from each candidate, and each central
    // binomial member is found once, in its own family.
    for (const Candidate& candidate : candidates) {
        const BigInteger value = prime_capacitor::combinatorial_value(candidate.family, candidate.index);
        CHECK_AT(candidate.index, !(value == crafted));
        if (candidate.family == CombinatorialFamily::central_binomial) {
            const std::vector<CombinatorialMatch> matches = prime_capacitor::recognize_combinatorial_number(value);
            CHECK_AT(candidate.index, members_of(matches) == (MemberList{{candidate.family, candidate.index}}));
        }
    }
}

// ### Long Tier ###

void test_million_bit_example() {
    // F(400000) has 1,101,926 bits, 58,360 distinct primes, 58,428 primes
    // counted with multiplicity, and largest prime 1,199,999. A Python script
    // that counts carries in base p gave the same figures.
    const BigInteger value = check_large_member(
        {CombinatorialFamily::ternary_fuss_catalan, 400000, 1101926, 58360, 58428, 1199999});
    const CombinatorialFactorization member = prime_capacitor::factor_combinatorial_number(value);
    CHECK_EQUAL(member.matches.size(), std::size_t{1});
    CHECK(member.factorization.cofactor == BigInteger(1));
    CHECK(member.factorization.cofactor_kind == CofactorKind::one);

    // value + 2 is not a member, so the factorization must show it: a prime
    // above the bound or a cofactor above 1.
    const BigInteger other = value.plus(2);
    const CombinatorialFactorization result = prime_capacitor::factor_combinatorial_number(other);
    CHECK(result.matches.empty());
    const std::uint64_t bound = prime_capacitor::combinatorial_factor_bound(other);
    bool proves_not_member = result.factorization.cofactor > BigInteger(1);
    for (const PrimeFactor& factor : result.factorization.factors) {
        proves_not_member = proves_not_member || factor.prime > bound;
    }
    CHECK(proves_not_member);
    CHECK(reference_product(result.factorization.factors).times(result.factorization.cofactor) == other);
}

void test_half_capacity_members() {
    // C(2n, n) and the Catalan number at n = 2^19, which have about 2^20
    // bits. The figures come from a Python script that counts carries in
    // base p and checks the product against math.comb.
    check_large_member({CombinatorialFamily::central_binomial, 524288, 1048566, 55856, 55932, 1048573});
    check_large_member({CombinatorialFamily::catalan, 524288, 1048547, 55855, 55930, 1048573});
}

void test_near_capacity_split() {
    // y = 2^524287 + 3 gives a value of 2,097,151 bits and parts of 1,048,576
    // bits each (computed with Python). The parts have more than 8,192 bits,
    // so they are not tested.
    const BigInteger y = BigInteger::power_of_two(524287).plus(3);
    const BigInteger value = sophie_germain_value(y);
    CHECK_EQUAL(value.bit_length(), std::size_t{2097151});
    const std::optional<SophieGermainSplit> split = check_split(y);
    if (split) {
        CHECK_EQUAL(split->smaller.value.bit_length(), std::size_t{1048576});
        CHECK_EQUAL(split->larger.value.bit_length(), std::size_t{1048576});
        CHECK(split->smaller.status == PartStatus::unknown);
        CHECK(split->larger.status == PartStatus::unknown);
    }
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-structured-numbers", argument_count, arguments, [] {
        const Reference reference = build_reference();
        test_small_terms();
        test_enumerated_members(reference);
        test_random_values(reference);
        test_bound_on_members(reference);
        test_published_figures();
        test_not_a_member();
        test_boundary_values(reference);
        test_sophie_germain();
        test_aurifeuillean();
        test_errors();
        test_largest_indices();
        test_shared_screen_exponents();
        if (test_support::long_tier()) {
            test_million_bit_example();
            test_half_capacity_members();
            test_near_capacity_split();
        }
    });
}
