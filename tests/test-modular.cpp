/*
This file is part of Prime Capacitor
test-modular.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Tests of the helpers modulo a prime, the sums of squares, the primes
         in a progression, and the proven bounds, each checked by its
         definition with arithmetic written for the tests.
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

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

namespace pc = prime_capacitor;
using test_support::multiply_modulo;
using test_support::power_modulo;
using test_support::TierValue;

// ### Test Sizes ###

/// Every prime up to this limit is checked for the non-residue and roots.
const TierValue<std::uint64_t> prime_check_limit{100000, 1000000};

/// Every prime up to this limit gets a full check of its primitive root.
const TierValue<std::uint64_t> primitive_root_check_limit{5000, 50000};

/// Every prime up to this limit gets every k-th root checked by brute force.
const TierValue<std::uint64_t> exhaustive_root_limit{60, 200};

/// Every n up to this limit is compared with a brute-force search.
const TierValue<std::uint64_t> squares_check_limit{20000, 200000};

/// Every modulus up to this limit is checked for its least primes.
const TierValue<std::uint64_t> progression_check_limit{300, 1500};

/// Random 64-bit inputs for the checks that use only the definition.
const TierValue<unsigned> random_input_count{300, 10000};

// ### Primes With Many Factors In p - 1 ###

// 2^64 - 2^32 + 1: p - 1 = 2^32 * 3 * 5 * 17 * 257 * 65537. Tonelli-Shanks
// needs 32 rounds for it, and the k-th roots need every prime of p - 1.
constexpr std::uint64_t two_adic_prime = 18446744069414584321u;
// 119 * 2^23 + 1 and 3 * 2^30 + 1, both prime.
constexpr std::uint64_t ntt_prime = 998244353u;
constexpr std::uint64_t three_two_30_prime = 3221225473u;

// ### Reference Arithmetic ###

/// Euler's criterion with the slow reference arithmetic: true when a is a
/// nonzero square modulo the odd prime p.
bool is_square_by_euler(std::uint64_t a, std::uint64_t p) {
    return power_modulo(a % p, (p - 1) / 2, p) == 1;
}

/// Runs an operation and names the exception it throws, or "no exception".
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::invalid_argument";
    } catch (const std::length_error& error) {
        const std::string message = error.what();
        CHECK_AT(message, !message.empty() && message.back() == '.');
        return "std::length_error";
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

/// The primes up to limit, by trial division, which is independent of the
/// library's tables.
std::vector<std::uint64_t> primes_up_to(std::uint64_t limit) {
    std::vector<std::uint64_t> primes;
    std::vector<bool> composite(static_cast<std::size_t>(limit) + 1, false);
    for (std::uint64_t n = 2; n <= limit; ++n) {
        if (composite[static_cast<std::size_t>(n)]) {
            continue;
        }
        primes.push_back(n);
        for (std::uint64_t multiple = n * n; multiple <= limit; multiple += n) {
            composite[static_cast<std::size_t>(multiple)] = true;
        }
    }
    return primes;
}

/// Some 64-bit primes with different shapes of p - 1.
std::vector<std::uint64_t> large_primes() {
    std::vector<std::uint64_t> primes = {two_adic_prime, ntt_prime, three_two_30_prime, pc::largest_64_bit_prime,
                                         4294967291u, 1000000007u};
    test_support::RandomGenerator random(11);
    for (unsigned index = 0; index < random_input_count.value() / 10 + 5; ++index) {
        primes.push_back(*pc::previous_prime(random.next_with_bits(64)));
    }
    return primes;
}

// ### Smallest Non-Residue ###

void check_smallest_nonresidue() {
    for (const std::uint64_t p : primes_up_to(prime_check_limit.value())) {
        if (p == 2) {
            continue;
        }
        const std::uint64_t found = pc::smallest_nonresidue(p);
        bool correct = found < p && !is_square_by_euler(found, p);
        for (std::uint64_t smaller = 1; correct && smaller < found; ++smaller) {
            correct = is_square_by_euler(smaller, p);
        }
        CHECK_AT(p, correct);
        // Corollary 1.1 of Lamzouri, Li, and Soundararajan: below ln(p)^2 for p >= 5.
        if (p >= 5) {
            const double log_p = std::log(static_cast<double>(p));
            CHECK_AT(p, static_cast<double>(found) < log_p * log_p);
        }
    }
    for (const std::uint64_t p : large_primes()) {
        const std::uint64_t found = pc::smallest_nonresidue(p);
        CHECK_AT(p, !is_square_by_euler(found, p));
        for (std::uint64_t smaller = 2; smaller < found; ++smaller) {
            CHECK_AT(p, is_square_by_euler(smaller, p));
        }
    }
    CHECK_EQUAL(pc::smallest_nonresidue(5), std::uint64_t{2});
    CHECK_EQUAL(pc::smallest_nonresidue(71), std::uint64_t{7});
    CHECK_EQUAL(exception_thrown_by([] { pc::smallest_nonresidue(2); }), std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { pc::smallest_nonresidue(91); }), std::string("std::invalid_argument"));
}

// ### Square Roots ###

void check_square_roots() {
    // Every residue of every prime below 2,000.
    for (const std::uint64_t p : primes_up_to(2000)) {
        std::vector<std::uint64_t> smallest_root(static_cast<std::size_t>(p), p);
        for (std::uint64_t x = p; x-- > 0;) {
            smallest_root[static_cast<std::size_t>(x * x % p)] = std::min(x, p - x == p ? x : p - x);
        }
        for (std::uint64_t a = 0; a < p; ++a) {
            const std::optional<std::uint64_t> found = pc::sqrt_mod_prime(a, p);
            const std::uint64_t expected = smallest_root[static_cast<std::size_t>(a)];
            if (expected == p) {
                CHECK_AT(a, !found.has_value());
            } else {
                CHECK_AT(a, found.has_value() && *found == expected);
            }
        }
    }
    // Squares of random values modulo large primes give back the smaller root.
    test_support::RandomGenerator random(23);
    for (const std::uint64_t p : large_primes()) {
        for (int round = 0; round < 20; ++round) {
            const std::uint64_t x = random.next_below(p);
            const std::uint64_t a = multiply_modulo(x, x, p);
            const std::optional<std::uint64_t> found = pc::sqrt_mod_prime(a, p);
            CHECK_AT(a, found.has_value() && *found == std::min(x, p - x == p ? x : p - x));
        }
        const std::uint64_t nonresidue = pc::smallest_nonresidue(p);
        CHECK_AT(p, !pc::sqrt_mod_prime(nonresidue, p).has_value());
    }
    // Any a is reduced first, and p = 2 is allowed.
    CHECK_EQUAL(pc::sqrt_mod_prime(4 + 7, 7), std::optional<std::uint64_t>(2));
    CHECK_EQUAL(pc::sqrt_mod_prime(3, 2), std::optional<std::uint64_t>(1));
    CHECK_EQUAL(exception_thrown_by([] { pc::sqrt_mod_prime(4, 15); }), std::string("std::invalid_argument"));
}

// ### K-th Roots ###

void check_kth_roots() {
    // Every a and every k up to p + 1 for small primes, by brute force.
    for (const std::uint64_t p : primes_up_to(exhaustive_root_limit.value())) {
        for (std::uint64_t k = 1; k <= p + 1; ++k) {
            std::set<std::uint64_t> powers;
            for (std::uint64_t x = 0; x < p; ++x) {
                powers.insert(power_modulo(x, k, p));
            }
            for (std::uint64_t a = 0; a < p; ++a) {
                const std::optional<std::uint64_t> found = pc::kth_root_mod_prime(a, k, p);
                if (powers.count(a) == 0) {
                    CHECK_AT(std::to_string(a) + "^(1/" + std::to_string(k) + ") mod " + std::to_string(p),
                             !found.has_value());
                } else {
                    CHECK_AT(std::to_string(a) + "^(1/" + std::to_string(k) + ") mod " + std::to_string(p),
                             found.has_value() && *found < p && power_modulo(*found, k, p) == a);
                }
            }
        }
    }

    // Powers of random values modulo large primes, for k that share many
    // factors with p - 1, including a prime that divides p - 1 twice.
    const std::uint64_t square_prime = *pc::next_prime(std::uint64_t{1} << 18);
    std::uint64_t repeated_factor_prime = 0;
    for (std::uint64_t multiplier = 2; repeated_factor_prime == 0; ++multiplier) {
        const std::uint64_t candidate = multiplier * square_prime * square_prime + 1;
        if (pc::is_prime(candidate)) {
            repeated_factor_prime = candidate;
        }
    }
    struct RootCase {
        std::uint64_t p;
        std::uint64_t k;
    };
    std::vector<RootCase> cases = {
        {two_adic_prime, 2},           {two_adic_prime, 3},          {two_adic_prime, 4},
        {two_adic_prime, 15},          {two_adic_prime, 64},         {two_adic_prime, std::uint64_t{1} << 32},
        {two_adic_prime, 65537},       {two_adic_prime, 255 * 257},  {two_adic_prime, two_adic_prime - 1},
        {two_adic_prime, UINT64_MAX},  {ntt_prime, 7 * 17 * 8},      {ntt_prime, std::uint64_t{1} << 23},
        {repeated_factor_prime, square_prime},
        {repeated_factor_prime, square_prime * square_prime},
        {repeated_factor_prime, 2 * square_prime},
        {pc::largest_64_bit_prime, 2}, {pc::largest_64_bit_prime, 3},
    };
    test_support::RandomGenerator random(31);
    for (const RootCase& root_case : cases) {
        for (int round = 0; round < 10; ++round) {
            const std::uint64_t x = 1 + random.next_below(root_case.p - 1);
            const std::uint64_t a = power_modulo(x, root_case.k, root_case.p);
            const std::optional<std::uint64_t> found = pc::kth_root_mod_prime(a, root_case.k, root_case.p);
            CHECK_AT(std::to_string(root_case.p) + " k=" + std::to_string(root_case.k),
                     found.has_value() && power_modulo(*found, root_case.k, root_case.p) == a);
        }
    }
    // A non-residue has no square root, so it has no root for any even k.
    CHECK(!pc::kth_root_mod_prime(pc::smallest_nonresidue(two_adic_prime), 6, two_adic_prime).has_value());
    CHECK_EQUAL(exception_thrown_by([] { pc::kth_root_mod_prime(4, 0, 7); }), std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { pc::kth_root_mod_prime(4, 2, 9); }), std::string("std::invalid_argument"));
}

// ### Primitive Roots ###

/// The multiplicative order of g modulo p, by repeated multiplication.
std::uint64_t order_by_counting(std::uint64_t g, std::uint64_t p) {
    std::uint64_t value = g % p;
    std::uint64_t order = 1;
    while (value != 1) {
        value = value * g % p;
        ++order;
    }
    return order;
}

void check_primitive_roots() {
    // Published least primitive roots of the primes 2, 3, 5, ..., 41 (OEIS A001918).
    const std::pair<std::uint64_t, std::uint64_t> published[] = {
        {2, 1}, {3, 2}, {5, 2}, {7, 3}, {11, 2}, {13, 2}, {17, 3}, {19, 2}, {23, 5}, {29, 2}, {31, 3}, {37, 2}, {41, 6},
    };
    for (const auto& [p, root] : published) {
        CHECK_EQUAL_AT(p, pc::primitive_root(p), root);
    }
    // Every prime below the limit: the order is p - 1, and no smaller g has it.
    for (const std::uint64_t p : primes_up_to(primitive_root_check_limit.value())) {
        if (p == 2) {
            continue;
        }
        const std::uint64_t root = pc::primitive_root(p);
        CHECK_EQUAL_AT(p, order_by_counting(root, p), p - 1);
        for (std::uint64_t smaller = 2; smaller < root; ++smaller) {
            CHECK_AT(p, order_by_counting(smaller, p) != p - 1);
        }
    }
    // For the large primes, check the order with the factors of p - 1 found
    // by the library, after confirming those factors by multiplication.
    for (const std::uint64_t p : large_primes()) {
        const std::vector<pc::PrimeFactor> factors = pc::factor(p - 1);
        std::uint64_t product = 1;
        for (const pc::PrimeFactor& found : factors) {
            for (unsigned step = 0; step < found.exponent; ++step) {
                product *= found.prime;
            }
        }
        CHECK_EQUAL_AT(p, product, p - 1);
        auto is_generator = [&](std::uint64_t g) {
            for (const pc::PrimeFactor& found : factors) {
                if (power_modulo(g, (p - 1) / found.prime, p) == 1) {
                    return false;
                }
            }
            return true;
        };
        const std::uint64_t root = pc::primitive_root(p);
        CHECK_AT(p, is_generator(root));
        for (std::uint64_t smaller = 2; smaller < root; ++smaller) {
            CHECK_AT(p, !is_generator(smaller));
        }
    }
    CHECK_EQUAL(exception_thrown_by([] { pc::primitive_root(1); }), std::string("std::invalid_argument"));
}

// ### Sums Of Squares ###

/// The x and y with x^2 + y^2 = n and the largest x, by trying every x.
std::optional<std::pair<std::uint64_t, std::uint64_t>> two_squares_by_search(std::uint64_t n) {
    for (std::uint64_t x = static_cast<std::uint64_t>(std::sqrt(static_cast<double>(n))) + 1;; --x) {
        if (x * x <= n) {
            const std::uint64_t rest = n - x * x;
            const std::uint64_t y = static_cast<std::uint64_t>(std::sqrt(static_cast<double>(rest)));
            for (std::uint64_t candidate = y > 0 ? y - 1 : 0; candidate <= y + 1; ++candidate) {
                if (candidate * candidate == rest && candidate <= x) {
                    return std::make_pair(x, candidate);
                }
            }
        }
        if (x == 0) {
            return std::nullopt;
        }
    }
}

/// True when a, b, c, d descend and their squares add up to n, with no overflow.
bool is_valid_four_squares(std::uint64_t n, const std::array<std::uint64_t, 4>& squares) {
    std::uint64_t rest = n;
    for (std::size_t index = 0; index < 4; ++index) {
        const std::uint64_t value = squares[index];
        if (index > 0 && value > squares[index - 1]) {
            return false;
        }
        if (value > 0 && (value > UINT64_MAX / value || value * value > rest)) {
            return false;
        }
        rest -= value * value;
    }
    return rest == 0;
}

void check_sums_of_squares() {
    const std::uint64_t limit = squares_check_limit.value();
    for (std::uint64_t n = 0; n <= limit; ++n) {
        CHECK_EQUAL_AT(n, pc::two_squares(n), two_squares_by_search(n));
        CHECK_AT(n, is_valid_four_squares(n, pc::four_squares(n)));
    }

    // The first answer in descending order, by brute force for small n.
    for (std::uint64_t n = 0; n <= 3000; ++n) {
        std::array<std::uint64_t, 4> expected{};
        bool found = false;
        for (std::uint64_t a = 55; !found && a-- > 0;) {
            for (std::uint64_t b = a + 1; a * a <= n && !found && b-- > 0;) {
                for (std::uint64_t c = b + 1; a * a + b * b <= n && !found && c-- > 0;) {
                    if (a * a + b * b + c * c > n) {
                        continue;
                    }
                    const std::uint64_t rest = n - a * a - b * b - c * c;
                    for (std::uint64_t d = 0; d <= c && d * d <= rest; ++d) {
                        if (d * d == rest) {
                            expected = {a, b, c, d};
                            found = true;
                        }
                    }
                }
            }
        }
        CHECK_AT(n, found && pc::four_squares(n) == expected);
    }

    // Large primes that leave a remainder of 1 when divided by 4 have one
    // answer, and the others have none.
    for (const std::uint64_t p : large_primes()) {
        const auto found = pc::two_squares(p);
        if (p % 4 == 1) {
            CHECK_AT(p, found.has_value() && found->first >= found->second &&
                            found->first * found->first + found->second * found->second == p);
        } else {
            CHECK_AT(p, !found.has_value());
        }
    }
    // Random 64-bit numbers: any answer must be right, and four squares always exist.
    test_support::RandomGenerator random(43);
    for (unsigned index = 0; index < random_input_count.value(); ++index) {
        const std::uint64_t n = random.next();
        const auto two = pc::two_squares(n);
        if (two) {
            CHECK_AT(n, two->first >= two->second && two->first <= UINT32_MAX &&
                            n - two->first * two->first == two->second * two->second);
        }
        CHECK_AT(n, is_valid_four_squares(n, pc::four_squares(n)));
    }
    const auto power_of_two = pc::two_squares(std::uint64_t{1} << 63);
    CHECK(power_of_two.has_value() && power_of_two->first == std::uint64_t{1} << 31 &&
          power_of_two->second == std::uint64_t{1} << 31);
    CHECK(!pc::two_squares(UINT64_MAX).has_value()); // 3 divides it once.

    // Multiples of 8 force every root to be even, so the answer for 7 * 4^k
    // is 2^(k - 1) times the answer {5, 1, 1, 1} for 28, which is not a
    // multiple of 8. 7 itself gives {2, 1, 1, 1}. The largest k that fits
    // took days before the library divided out the forced factors of 4.
    std::uint64_t power_of_four = 1;
    for (unsigned k = 0; k <= 30; ++k) {
        const std::uint64_t root_scale = k == 0 ? 1 : std::uint64_t{1} << (k - 1);
        const std::array<std::uint64_t, 4> expected =
            k == 0 ? std::array<std::uint64_t, 4>{2, 1, 1, 1}
                   : std::array<std::uint64_t, 4>{5 * root_scale, root_scale, root_scale, root_scale};
        CHECK_AT(7 * power_of_four, pc::four_squares(7 * power_of_four) == expected);
        power_of_four *= 4;
    }
    CHECK_AT(std::uint64_t{1} << 63, is_valid_four_squares(std::uint64_t{1} << 63, pc::four_squares(std::uint64_t{1} << 63)));
    // After a = 2^32 - 1, the rest is 3 * 4^15, whose three squares must all
    // be multiples of 2^15. The answer is {2^32 - 1, 2^15, 2^15, 2^15}.
    const std::uint64_t large_root = 4294967295u;
    const std::uint64_t power_of_four_rest = large_root * large_root + 3 * (std::uint64_t{1} << 30);
    const std::array<std::uint64_t, 4> expected_rest{large_root, 32768, 32768, 32768};
    CHECK_AT(power_of_four_rest, pc::four_squares(power_of_four_rest) == expected_rest);
    CHECK_AT(UINT64_MAX, is_valid_four_squares(UINT64_MAX, pc::four_squares(UINT64_MAX)));
}

// ### Primes In A Progression ###

void check_progressions() {
    const std::uint64_t limit = progression_check_limit.value();
    for (std::uint64_t q = 1; q <= limit; ++q) {
        std::uint64_t phi = 0;
        for (std::uint64_t a = 0; a < q; ++a) {
            phi += std::gcd(a, q) == 1 ? 1 : 0;
        }
        for (std::uint64_t a = 0; a < q; ++a) {
            if (std::gcd(a, q) != 1) {
                CHECK_EQUAL(exception_thrown_by([&] { pc::least_prime_in_progression(a, q); }),
                            std::string("std::invalid_argument"));
                continue;
            }
            std::uint64_t expected = a;
            while (!test_support::is_prime_by_trial_division(expected)) {
                expected += q;
            }
            CHECK_EQUAL_AT(std::to_string(a) + " mod " + std::to_string(q), pc::least_prime_in_progression(a, q),
                           std::optional<std::uint64_t>(expected));
            // Corollary 1.2 of Lamzouri, Li, and Soundararajan, for q above 3.
            if (q > 3) {
                const double bound = static_cast<double>(phi) * std::log(static_cast<double>(q));
                CHECK_AT(q, static_cast<double>(expected) <= bound * bound);
            }
            // The next prime after a point, against the same scan.
            const std::uint64_t start = expected + 1000;
            std::uint64_t next = start + 1;
            while (next % q != a || !test_support::is_prime_by_trial_division(next)) {
                ++next;
            }
            CHECK_EQUAL_AT(start, pc::next_prime_in_progression(start, a, q), std::optional<std::uint64_t>(next));
        }
    }
    // Near 2^64 the answer may not fit.
    CHECK_EQUAL(pc::next_prime_in_progression(pc::largest_64_bit_prime, 1, 2), std::optional<std::uint64_t>());
    CHECK_EQUAL(pc::next_prime_in_progression(UINT64_MAX, 1, 4), std::optional<std::uint64_t>());
    CHECK_EQUAL(pc::next_prime_in_progression(pc::largest_64_bit_prime - 1, pc::largest_64_bit_prime % 1000, 1000),
                std::optional<std::uint64_t>(pc::largest_64_bit_prime));
    CHECK_EQUAL(pc::least_prime_in_progression(1, UINT64_MAX), std::optional<std::uint64_t>());
    CHECK_EQUAL(exception_thrown_by([] { pc::least_prime_in_progression(1, 0); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { pc::next_prime_in_progression(5, 2, 4); }),
                std::string("std::invalid_argument"));
}

// ### Proven Bounds ###

void check_bounds() {
    // Published prime counts pi(10^k) (OEIS A006880) and pi(2^64).
    const std::pair<std::uint64_t, std::uint64_t> published_counts[] = {
        {1000000000000u, 37607912018u},
        {1000000000000000u, 29844570422669u},
        {10000000000000000u, 279238341033925u},
        {100000000000000000u, 2623557157654233u},
        {1000000000000000000u, 24739954287740860u},
        {10000000000000000000u, 234057667276344607u},
        {UINT64_MAX, pc::primes_below_2_to_64},
    };
    for (const auto& [x, count] : published_counts) {
        const pc::ProvenBounds bounds = pc::prime_count_bounds(x);
        CHECK_AT(x, bounds.lower <= count && count <= bounds.upper);
    }
    // Exact below the table limit, and around exact counts above it.
    for (std::uint64_t x = 0; x < pc::built_in_table_limit; x += 997) {
        const pc::ProvenBounds bounds = pc::prime_count_bounds(x);
        const std::uint64_t exact = pc::count_primes(x);
        CHECK_AT(x, bounds.lower == exact && bounds.upper == exact);
    }
    test_support::RandomGenerator random(53);
    for (int round = 0; round < 10; ++round) {
        const std::uint64_t x = pc::built_in_table_limit + random.next_below(1000000000u);
        const pc::ProvenBounds bounds = pc::prime_count_bounds(x);
        const std::uint64_t exact = pc::count_primes(x);
        CHECK_AT(x, bounds.lower <= exact && exact <= bounds.upper);
    }

    // Published n-th primes p(10^k) (OEIS A006988), and exact ones near the table.
    const std::pair<std::uint64_t, std::uint64_t> published_primes[] = {
        {1000000000000u, 29996224275833u},
        {1000000000000000u, 37124508045065437u},
        {10000000000000000u, 394906913903735329u},
        {100000000000000000u, 4185296581467695669u},
    };
    for (const auto& [n, prime] : published_primes) {
        const pc::ProvenBounds bounds = pc::nth_prime_bounds(n);
        CHECK_AT(n, bounds.lower <= prime && prime <= bounds.upper);
    }
    for (std::uint64_t n = 1; n < 200000; n += 4999) {
        const std::uint64_t exact = pc::nth_prime(n);
        const pc::ProvenBounds bounds = pc::nth_prime_bounds(n);
        CHECK_AT(n, bounds.lower <= exact && exact <= bounds.upper);
        if (n <= pc::count_primes(pc::built_in_table_limit - 1)) {
            CHECK_AT(n, bounds.lower == exact && bounds.upper == exact);
        }
    }
    for (const std::uint64_t n : {std::uint64_t{100000000}, std::uint64_t{1000000000}}) {
        const std::uint64_t exact = pc::nth_prime(n);
        const pc::ProvenBounds bounds = pc::nth_prime_bounds(n);
        CHECK_AT(n, bounds.lower <= exact && exact <= bounds.upper);
    }
    const pc::ProvenBounds last = pc::nth_prime_bounds(pc::primes_below_2_to_64);
    CHECK_AT(pc::primes_below_2_to_64, last.lower <= pc::largest_64_bit_prime &&
                                           last.upper == pc::largest_64_bit_prime);
    CHECK_EQUAL(exception_thrown_by([] { pc::nth_prime_bounds(0); }), std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([] { pc::nth_prime_bounds(pc::primes_below_2_to_64 + 1); }),
                std::string("std::length_error"));
}

void run_tests() {
    check_smallest_nonresidue();
    check_square_roots();
    check_kth_roots();
    check_primitive_roots();
    check_sums_of_squares();
    check_progressions();
    check_bounds();
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-modular", argument_count, arguments, run_tests);
}
