/*
This file is part of Prime Capacitor
test-factor-finding.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-01
Summary: Tests of the p - 1 method, the p + 1 method, and the elliptic curve
         method. For primes below 2^34, the test works out with its own slow
         arithmetic whether each method must find the prime, and checks the
         answer both ways. Larger primes are built so that p - 1 or p + 1 has
         only small prime factors, and the elliptic curve cases use curves
         whose point orders the test confirms with its own curve arithmetic.
         The polynomial second stage gets the same kinds of checks, with its
         plans compared against an independent copy of the plan rule. Every
         factor returned is checked by division.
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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
#  include <thread>
#endif

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/number-theory.hpp"
// factor-finding.hpp alone must provide odd_prime_generator_limit, which its
// rules name, so prime-table.hpp is not included here.
#include "factor-finding.hpp"
#include "test-support.hpp"

namespace {

namespace detail = prime_capacitor::detail;
using detail::Word;
using detail::Words;
using test_support::RandomGenerator;
using test_support::TierValue;

// ### Test Configuration ###

// Each TierValue holds the setting for the quick tier, then for the long tier.

/// The number of random primes below 2^34 in each sweep that predicts the
/// answer exactly.
constexpr TierValue<int> exact_sweep_count{150, 4000};

/// The number of primes of about 40 bits that the elliptic curve method must
/// find, and the most curves it may use for each.
constexpr TierValue<int> curve_sweep_count{6, 100};
constexpr unsigned curve_sweep_curves = 400;

/// The number of large primes built with p - 1 or p + 1 made of small primes.
constexpr TierValue<int> built_prime_count{3, 20};

/// The bounds of the exact sweeps. With primes of 26 to 34 bits they give a
/// mix of found and missed primes in both stages.
constexpr std::uint64_t sweep_b1 = 1000;
constexpr std::uint64_t sweep_b2 = 60000;

/// The bounds of the sweeps with a small B1, and the step D of the second
/// stage that each must give. Each B1 is half of its D, the smallest B1 that
/// allows that D, so the second stage starts with giant step m = 1 and uses
/// baby steps j up to B1. Each B2 is large enough for its D.
struct SmallBoundCase {
    std::uint64_t b1;
    std::uint64_t b2;
    std::uint64_t step;
};
constexpr SmallBoundCase small_bound_cases[] = {
    {3, 60000, 6}, {15, 60000, 30}, {105, 60000, 210}, {1155, 600000, 2310}};

/// The number of random primes of 18 to 24 bits in the sweeps with a small B1.
constexpr TierValue<int> small_bound_sweep_count{12, 200};

/// The largest second-stage bound of the test.
constexpr std::uint64_t largest_sweep_b2 = 600000;

/// The number of random primes in the sweeps with the polynomial second
/// stage forced. Each prime takes about 20 such stages.
constexpr TierValue<int> polynomial_sweep_count{6, 1000};
constexpr int polynomial_sweep_curves_per_prime = 3;

/// A prime of 160 bits whose neighbors have prime factors too large for any
/// bound used here: q - 1 is a multiple of 2^61 - 1 and q + 1 is a multiple of
/// 2^31 - 1. The test checks both facts and that q is prime. It is the large
/// cofactor of most inputs, which none of the methods can find with these
/// bounds, so that the factor found is always the small prime.
const Words large_prime = {0x7fffffc400000095u, 0x000000037fffffedu, 0x80000000u};
constexpr Word large_prime_minus_1_factor = (Word{1} << 61) - 1;
constexpr Word large_prime_plus_1_factor = (Word{1} << 31) - 1;

// ### Reference Arithmetic ###

// These functions share no code with the library. They use the slow 64-bit
// arithmetic of test-support.hpp and the reference products of words.

/// value mod divisor, for a divisor of 1 or more, reading the words from the
/// top: remainder = remainder * 2^64 + word, modulo divisor.
Word reference_remainder(const Words& value, Word divisor) {
    const Word two_to_64 = (~Word{0} % divisor + 1) % divisor;
    Word remainder = 0;
    for (std::size_t index = value.size(); index-- > 0;) {
        remainder = test_support::add_modulo(test_support::multiply_modulo(remainder, two_to_64, divisor),
                                             value[index] % divisor, divisor);
    }
    return remainder;
}

/// a * b by the reference product.
Words reference_product(const Words& a, const Words& b) {
    return test_support::multiply_words(a, b);
}

/// The decimal text of a number, or "no factor", for failure messages.
std::string decimal(const std::optional<Words>& value) {
    if (!value) {
        return "no factor";
    }
    return value->empty() ? std::string("0") : test_support::reference_decimal_from_words(*value);
}

/// A prime and its exponent in a factorization.
struct PrimePower {
    Word prime;
    unsigned exponent;
};

/// The factorization of n by trial division, for n below about 2^40.
std::vector<PrimePower> factor_by_trial_division(Word n) {
    std::vector<PrimePower> factors;
    for (Word divisor = 2; divisor <= n / divisor; divisor += divisor == 2 ? 1 : 2) {
        if (n % divisor != 0) {
            continue;
        }
        PrimePower power{divisor, 0};
        while (n % divisor == 0) {
            n /= divisor;
            ++power.exponent;
        }
        factors.push_back(power);
    }
    if (n > 1) {
        factors.push_back({n, 1});
    }
    return factors;
}

/// The Lucas value V_k(p) modulo the prime m, with V_0 = 2, V_1 = p, and
/// V_(i+1) = p V_i - V_(i-1), by the doubling formulas
/// V_(2i) = V_i^2 - 2 and V_(2i+1) = V_i V_(i+1) - p.
Word reference_lucas(Word p, Word k, Word m) {
    Word low = 2 % m;
    Word high = p;
    const Word two = 2 % m;
    for (int bit = 63; bit >= 0; --bit) {
        const Word cross = test_support::add_modulo(test_support::multiply_modulo(low, high, m), m - p, m);
        if (((k >> bit) & 1u) != 0) {
            low = cross;
            high = test_support::add_modulo(test_support::multiply_modulo(high, high, m), m - two, m);
        } else {
            high = cross;
            low = test_support::add_modulo(test_support::multiply_modulo(low, low, m), m - two, m);
        }
    }
    return low;
}

/// The order of an element in a group of order group_size, given a test of
/// whether the element raised to k is the identity: start from the group
/// order and remove each prime while the smaller power is still the identity.
Word element_order(Word group_size, const std::function<bool(Word)>& is_identity) {
    Word order = group_size;
    for (const PrimePower& power : factor_by_trial_division(group_size)) {
        for (unsigned step = 0; step < power.exponent && is_identity(order / power.prime); ++step) {
            order /= power.prime;
        }
    }
    return order;
}

/// What is left of an element's order after the first stage with bound b1,
/// which removes from each prime r up to b1 the largest power r^e that is
/// at most b1.
Word order_left_after_stage_one(Word order, std::uint64_t b1) {
    Word left = 1;
    for (const PrimePower& power : factor_by_trial_division(order)) {
        unsigned removed = 0;
        if (power.prime <= b1) {
            for (Word reached = power.prime; reached <= b1; reached *= power.prime) {
                ++removed;
                if (reached > b1 / power.prime) {
                    break;
                }
            }
        }
        for (unsigned step = removed; step < power.exponent; ++step) {
            left *= power.prime;
        }
    }
    return left;
}

/// The primes up to the largest second-stage bound of the test.
const std::vector<Word>& primes_for_stage_two() {
    static const std::vector<Word> primes = [] {
        const std::vector<bool> is_prime = test_support::sieve_below(largest_sweep_b2 + 1);
        std::vector<Word> list;
        for (std::size_t n = 0; n < is_prime.size(); ++n) {
            if (is_prime[n]) {
                list.push_back(n);
            }
        }
        return list;
    }();
    return primes;
}

/// True when a method with bounds b1 and b2 must find an element whose order
/// is left after the first stage. The second stage pairs each prime q with
/// q = m D +- j and catches an order that divides m D - j or m D + j, where D
/// is the step that stage_two_step gives; the header of the library documents
/// that pairing.
bool stages_catch(Word left, std::uint64_t b1, std::uint64_t b2) {
    if (left == 1) {
        return true;
    }
    if (b2 <= b1) {
        return false;
    }
    const Word step = detail::stage_two_step(b1, b2);
    if (left > b2 + step) {
        return false;
    }
    for (const Word q : primes_for_stage_two()) {
        if (q <= b1) {
            continue;
        }
        if (q > b2) {
            break;
        }
        const Word m = (q + step / 2) / step;
        const Word j = q > m * step ? q - m * step : m * step - q;
        if ((m * step - j) % left == 0 || (m * step + j) % left == 0) {
            return true;
        }
    }
    return false;
}

/// True when the p - 1 method with these bounds must find the prime p.
bool predict_p_minus_1(Word p, std::uint64_t b1, std::uint64_t b2) {
    const Word order = element_order(p - 1, [&](Word k) { return test_support::power_modulo(3, k, p) == 1; });
    return stages_catch(order_left_after_stage_one(order, b1), b1, b2);
}

/// The starting values of the p + 1 method, as the library lists them.
constexpr Word seed_fractions[][2] = {{2, 7}, {6, 5}, {3, 1}, {4, 1}, {5, 1}, {6, 1}, {8, 1}, {9, 1}, {10, 1}, {11, 1}};

/// The starting value number seed modulo the prime p.
Word seed_modulo(unsigned seed, Word p) {
    const Word numerator = seed_fractions[seed][0] % p;
    const Word denominator_inverse = test_support::power_modulo(seed_fractions[seed][1] % p, p - 2, p);
    return test_support::multiply_modulo(numerator, denominator_inverse, p);
}

/// For the p + 1 method: no value when some starting value P has P^2 - 4 = 0
/// modulo p, since the method then behaves in a special way; otherwise true
/// when one of the first seeds starting values must find p.
std::optional<bool> predict_p_plus_1(Word p, std::uint64_t b1, std::uint64_t b2, unsigned seeds) {
    bool found = false;
    for (unsigned seed = 0; seed < seeds; ++seed) {
        const Word start = seed_modulo(seed, p);
        const Word discriminant =
            test_support::add_modulo(test_support::multiply_modulo(start, start, p), p - 4, p);
        if (discriminant == 0) {
            return std::nullopt;
        }
        // Euler's criterion: the discriminant is a square exactly when this is 1.
        const bool is_square = test_support::power_modulo(discriminant, (p - 1) / 2, p) == 1;
        const Word group_size = is_square ? p - 1 : p + 1;
        const Word order = element_order(group_size, [&](Word k) { return reference_lucas(start, k, p) == 2; });
        found = found || stages_catch(order_left_after_stage_one(order, b1), b1, b2);
    }
    return found;
}

// ### Reference Curve Arithmetic ###

/// Arithmetic modulo a prime below 2^32, where the product of two values
/// fits in one word.
struct SmallPrimeField {
    using Value = Word;
    Word p;

    Value from(Word value) const { return value % p; }
    Value add(Value a, Value b) const { return (a + b) % p; }
    Value subtract(Value a, Value b) const { return (a + p - b) % p; }
    Value multiply(Value a, Value b) const { return a * b % p; }
    Value inverse(Value a) const { return test_support::power_modulo(a, p - 2, p); } // Fermat's little theorem.
    bool is_zero(Value a) const { return a == 0; }
};

/// Arithmetic modulo a prime of any size, with the library's tested general
/// arithmetic: products, division, and inverses, but none of the code of the
/// factor-finding methods.
struct BigPrimeField {
    using Value = Words;
    Words p;

    Value reduce(const Words& value) const { return detail::divide(value, p).remainder; }
    Value from(Word value) const { return reduce({value}); }
    Value add(const Value& a, const Value& b) const { return reduce(detail::add(a, b)); }
    Value subtract(const Value& a, const Value& b) const { return reduce(detail::subtract(detail::add(a, p), b)); }
    Value multiply(const Value& a, const Value& b) const { return reduce(detail::multiply(a, b)); }
    Value inverse(const Value& a) const { return *detail::inverse_modulo(a, p); }
    bool is_zero(const Value& a) const {
        return std::all_of(a.begin(), a.end(), [](Word word) { return word == 0; });
    }
};

/// The curve b y^2 = x^3 + A x^2 + x of Suyama's parametrization for sigma,
/// modulo a prime, with its starting point (u^3 : v^3), where u = sigma^2 - 5
/// and v = 4 sigma, and (A + 2) / 4 = (v - u)^3 (3u + v) / (16 u^3 v). Points
/// are held as (X : Z) without y, and Z = 0 is the zero of the group.
template <typename Field>
class ReferenceCurve {
public:
    using Value = typename Field::Value;

    ReferenceCurve(const Field& field, Word sigma) : field_(field) {
        const Value s = field.from(sigma);
        const Value u = field.subtract(field.multiply(s, s), field.from(5));
        const Value v = field.multiply(field.from(4), s);
        const Value u_cubed = field.multiply(field.multiply(u, u), u);
        start_ = {u_cubed, field.multiply(field.multiply(v, v), v)};
        const Value v_minus_u = field.subtract(v, u);
        const Value numerator = field.multiply(field.multiply(field.multiply(v_minus_u, v_minus_u), v_minus_u),
                                               field.add(field.multiply(field.from(3), u), v));
        const Value denominator = field.multiply(field.multiply(field.from(16), u_cubed), v);
        if (field.is_zero(denominator)) {
            return;
        }
        a24_ = field.multiply(numerator, field.inverse(denominator));
        // A = -2 and A = 2 give (A + 2) / 4 = 0 and 1, where the cubic has a
        // repeated root and the curve is not an elliptic curve.
        usable_ = !field.is_zero(a24_) && !field.is_zero(field.subtract(a24_, field.from(1)));
    }

    /// False when 16 u^3 v is 0 modulo the prime or the curve is singular.
    bool usable() const { return usable_; }

    /// True when k times the starting point is the zero, for k of 1 or more,
    /// by the Montgomery ladder.
    bool times_is_zero(const Words& k) const {
        Point low = start_;
        Point high = twice(start_);
        for (std::size_t bit = test_support::bit_length_of_words(k) - 1; bit-- > 0;) {
            if (((k[bit / 64] >> (bit % 64)) & 1u) != 0) {
                low = sum(high, low, start_);
                high = twice(high);
            } else {
                high = sum(high, low, start_);
                low = twice(low);
            }
        }
        return field_.is_zero(low.z);
    }

private:
    struct Point {
        Value x;
        Value z;
    };

    /// 2 P: X = (X + Z)^2 (X - Z)^2 and Z = 4XZ ((X - Z)^2 + a24 4XZ), where
    /// 4XZ = (X + Z)^2 - (X - Z)^2.
    Point twice(const Point& point) const {
        const Value plus = field_.add(point.x, point.z);
        const Value minus = field_.subtract(point.x, point.z);
        const Value plus_squared = field_.multiply(plus, plus);
        const Value minus_squared = field_.multiply(minus, minus);
        const Value four_xz = field_.subtract(plus_squared, minus_squared);
        return {field_.multiply(plus_squared, minus_squared),
                field_.multiply(four_xz, field_.add(minus_squared, field_.multiply(a24_, four_xz)))};
    }

    /// P + Q from P, Q, and P - Q: with s = (Xp - Zp)(Xq + Zq) and
    /// t = (Xp + Zp)(Xq - Zq), X = Z_(P-Q) (s + t)^2 and Z = X_(P-Q) (s - t)^2.
    Point sum(const Point& p, const Point& q, const Point& difference) const {
        const Value s = field_.multiply(field_.subtract(p.x, p.z), field_.add(q.x, q.z));
        const Value t = field_.multiply(field_.add(p.x, p.z), field_.subtract(q.x, q.z));
        const Value s_plus_t = field_.add(s, t);
        const Value s_minus_t = field_.subtract(s, t);
        return {field_.multiply(difference.z, field_.multiply(s_plus_t, s_plus_t)),
                field_.multiply(difference.x, field_.multiply(s_minus_t, s_minus_t))};
    }

    const Field& field_;
    Point start_;
    Value a24_{};
    bool usable_ = false;
};

/// The order of the starting point of the curve for sigma modulo a prime p
/// below 2^32, or 0 when the curve is not usable modulo p. The point lies on
/// the curve or on its twist, and either group has from p + 1 - 2 sqrt(p) to
/// p + 1 + 2 sqrt(p) elements, so the first multiple of the point in that
/// range that is the zero is a multiple of its order.
Word reference_point_order(Word p, Word sigma) {
    const SmallPrimeField field{p};
    const ReferenceCurve<SmallPrimeField> curve(field, sigma);
    if (!curve.usable()) {
        return 0;
    }
    Word root = 0;
    while ((root + 1) * (root + 1) <= p) {
        ++root;
    }
    const auto is_zero = [&](Word k) { return curve.times_is_zero(Words{k}); };
    for (Word size = p + 1 - 2 * (root + 1); size <= p + 1 + 2 * (root + 1); ++size) {
        if (is_zero(size)) {
            return element_order(size, is_zero);
        }
    }
    return 0;
}

/// For the elliptic curve method with one curve, true when the method must
/// find a prime from a starting point of this order, and no value when the
/// answer depends on more than the order. The formulas for x alone break
/// down when the difference of the two points added is the zero or a point
/// of order 2, and can then give a wrong point, so the method may find the
/// prime where exact arithmetic would not, or miss it. With Q the point left
/// by the first stage, the differences are: points of the first stage, which
/// are the zero or of order 2 only when Q is; k Q for k up to D / 2 in
/// the baby steps; and m D Q in the giant steps. When none of them can be
/// the zero or of order 2, no baby or giant step is the zero either, and the
/// pairing of stages_catch decides.
std::optional<bool> predict_ecm(Word order, std::uint64_t b1, std::uint64_t b2) {
    const Word left = order_left_after_stage_one(order, b1);
    if (left == 1) {
        return true;
    }
    if (left == 2) {
        return std::nullopt;
    }
    if (b2 <= b1) {
        return false;
    }
    const Word step = detail::stage_two_step(b1, b2);
    for (Word k = 1; k <= step / 2; ++k) {
        if (2 * k % left == 0) {
            return std::nullopt;
        }
    }
    Word last_prime = 0;
    for (const Word q : primes_for_stage_two()) {
        if (q > b2) {
            break;
        }
        last_prime = q;
    }
    for (Word m = 1; m <= (last_prime + step / 2) / step + 1; ++m) {
        if (2 * m * step % left == 0) {
            return std::nullopt;
        }
    }
    return stages_catch(left, b1, b2);
}

/// A random prime of fewest_bits to most_bits bits, with each size equally
/// likely.
Word random_prime_with_bits(RandomGenerator& random, unsigned fewest_bits, unsigned most_bits) {
    const unsigned bits = fewest_bits + static_cast<unsigned>(random.next_below(most_bits - fewest_bits + 1));
    while (true) {
        const Word candidate = random.next_with_bits(bits) | 1u;
        if (test_support::is_prime_by_reference_test(candidate)) {
            return candidate;
        }
    }
}

/// A random prime of 26 to 34 bits, with each size equally likely.
Word random_sweep_prime(RandomGenerator& random) {
    return random_prime_with_bits(random, 26, 34);
}

/// Checks that a method's answer is the expected prime, or no factor when
/// none is expected. A factor is also checked by division: it must lie
/// strictly between 1 and n and divide n exactly.
void check_answer(const std::string& label, const Words& n, const std::optional<Words>& answer,
                  const std::optional<Words>& expected) {
    CHECK_EQUAL_AT(label, decimal(answer), decimal(expected));
    if (!answer) {
        return;
    }
    const Words& factor = *answer;
    const bool proper = !factor.empty() && !(factor.size() == 1 && factor[0] == 1) && detail::compare(factor, n) < 0;
    CHECK_AT(label, proper);
    if (proper) {
        const detail::DivisionResult division = detail::divide(n, factor);
        CHECK_AT(label, division.remainder.empty());
        CHECK_AT(label, reference_product(factor, division.quotient) == n);
    }
}

/// The text of an exception's type, or "none" when the call throws nothing.
std::string exception_thrown_by(const std::function<void()>& call) {
    try {
        call();
    } catch (const std::invalid_argument&) {
        return "std::invalid_argument";
    } catch (const std::exception&) {
        return "another exception";
    }
    return "none";
}

// ### Inputs ###

/// Checks the facts about large_prime that the tests rely on.
void check_large_prime() {
    CHECK(prime_capacitor::is_prime(prime_capacitor::BigInteger::from_words(large_prime)));
    CHECK_EQUAL(reference_remainder(large_prime, large_prime_minus_1_factor), Word{1});
    CHECK_EQUAL(reference_remainder(large_prime, large_prime_plus_1_factor), large_prime_plus_1_factor - 1);
    // The order of 3 modulo large_prime keeps the factor 2^61 - 1, so the
    // p - 1 method cannot reach it.
    const Words q_minus_1 = detail::subtract(large_prime, {1});
    const Words exponent = detail::divide(q_minus_1, {large_prime_minus_1_factor}).quotient;
    CHECK(!(detail::power_modulo({3}, exponent, large_prime) == Words{1}));
}

/// large_prime^13, a cofactor of 2,080 bits, so that the methods also run on
/// numbers of 33 words.
Words large_cofactor() {
    Words power = large_prime;
    for (int step = 1; step < 13; ++step) {
        power = reference_product(power, large_prime);
    }
    return power;
}

/// Checks that each function rejects the arguments that the header rules out.
void check_argument_rules() {
    const Words n = reference_product({1000003}, large_prime);
    const std::string invalid = "std::invalid_argument";
    for (const Words& bad : {Words{}, Words{0}, Words{1}, Words{2}, Words{100}, Words{0, 1}}) {
        CHECK_EQUAL(exception_thrown_by([&] { detail::pollard_p_minus_1(bad, 10, 10); }), invalid);
        CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(bad, 10, 10, 1); }), invalid);
        CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(bad, 10, 10, 1, 6); }), invalid);
    }
    const std::uint64_t limit = detail::odd_prime_generator_limit;
    for (const std::pair<std::uint64_t, std::uint64_t>& bounds :
         {std::pair<std::uint64_t, std::uint64_t>{0, 10}, {1, 10}, {limit, 10}, {10, limit}}) {
        CHECK_EQUAL(exception_thrown_by([&] { detail::pollard_p_minus_1(n, bounds.first, bounds.second); }), invalid);
        CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(n, bounds.first, bounds.second, 1); }),
                    invalid);
        CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, bounds.first, bounds.second, 1, 6); }), invalid);
    }
    CHECK_EQUAL(exception_thrown_by([&] {
                    detail::pollard_p_minus_1(n, 10, 10, detail::StageTwoKind::automatic, 0);
                }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&] {
                    detail::pollard_p_minus_1(n, 10, 10, detail::StageTwoKind::automatic,
                                              detail::maximum_p_minus_1_bases + 1);
                }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&] {
                    detail::pollard_p_minus_1(n, 10, 10, detail::StageTwoKind::automatic,
                                              detail::maximum_p_minus_1_bases);
                }),
                std::string("none"));
    CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(n, 10, 10, 0); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(n, 10, 10, detail::maximum_p_plus_1_seeds + 1); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 10, 10, 1, 5); }), invalid);
    const std::uint64_t sigma_limit = std::uint64_t{1} << 63;
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 10, 10, 1, sigma_limit - 1); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 10, 10, 0, sigma_limit - 1); }), std::string("none"));

    // The largest accepted bounds and the smallest odd input are accepted.
    CHECK_EQUAL(exception_thrown_by([&] { detail::pollard_p_minus_1({3}, 2, 2); }), std::string("none"));
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 2, limit - 1, 0, 6); }), std::string("none"));
}

/// A starting value whose power reaches 1 at every prime factor at once
/// leaves the method with nothing, and another starting value gets past it.
void check_p_minus_1_other_bases() {
    // The fixture of issue 94. 88,573 is 23 times 3,851, and 3 has order 11
    // at both, so with the bound 11 its power is 1 modulo the whole number.
    const Words fixture{88573};
    CHECK(!detail::pollard_p_minus_1(fixture, 11, 11).has_value());
    const std::optional<Words> retried =
        detail::pollard_p_minus_1(fixture, 11, 11, detail::StageTwoKind::automatic, 3);
    CHECK(retried.has_value());
    CHECK_EQUAL(retried.value_or(Words{}), Words{23});

    // The same from the public function, which takes the same count.
    const prime_capacitor::BigInteger fixture_big(88573);
    const std::optional<prime_capacitor::BigInteger> public_one =
        prime_capacitor::find_factor_p_minus_1(fixture_big, 11, 11);
    const std::optional<prime_capacitor::BigInteger> public_three =
        prime_capacitor::find_factor_p_minus_1(fixture_big, 11, 11, 3);
    CHECK(!public_one.has_value());
    CHECK(public_three.has_value() && *public_three == prime_capacitor::BigInteger(23));

    // Every count from 2 up gives the same answer, and the first count that
    // reaches base 2, which is the second in the list, is where it starts.
    for (unsigned bases = 2; bases <= detail::maximum_p_minus_1_bases; ++bases) {
        const std::optional<Words> found =
            detail::pollard_p_minus_1(fixture, 11, 11, detail::StageTwoKind::automatic, bases);
        CHECK_EQUAL_AT(bases, found.value_or(Words{}), Words{23});
    }

    // A run that simply reaches the end of its bounds is not retried, so a
    // larger count changes neither the answer nor the work. 1,000,003 and
    // 2^61 - 1 have no order small enough for the bound 11.
    const Words beyond = reference_product({1000003}, large_prime);
    for (unsigned bases = 1; bases <= detail::maximum_p_minus_1_bases; ++bases) {
        CHECK_AT(bases, !detail::pollard_p_minus_1(beyond, 11, 11, detail::StageTwoKind::automatic, bases)
                             .has_value());
    }

    // A later starting value that shares a factor with the input is not a
    // unit, and the shared factor is the answer. For 91 = 7 times 13 the
    // bound 11 leaves every earlier starting value with nothing, and the
    // one that shares a factor is reached. The first starting value is
    // never checked that way, so a single run answers what it always did.
    const Words shares{91};
    CHECK(!detail::pollard_p_minus_1(shares, 11, 11).has_value());
    const std::optional<Words> shared =
        detail::pollard_p_minus_1(shares, 11, 11, detail::StageTwoKind::automatic,
                                  detail::maximum_p_minus_1_bases);
    CHECK(shared.has_value());
    CHECK_EQUAL(shared.value_or(Words{}), Words{13});
}

/// Checks the step of the second stage against the rule in the header.
void check_stage_two_step() {
    CHECK_EQUAL(detail::stage_two_step(1000, 1000), std::uint64_t{2});
    CHECK_EQUAL(detail::stage_two_step(1000, 10), std::uint64_t{2});
    // Each D needs B1 of at least D / 2: 3 for 6, 15 for 30, 105 for 210,
    // 1155 for 2310, and 15015 for 30030.
    CHECK_EQUAL(detail::stage_two_step(2, 1000000), std::uint64_t{2});
    CHECK_EQUAL(detail::stage_two_step(3, 1000000), std::uint64_t{6});
    CHECK_EQUAL(detail::stage_two_step(14, 1000000), std::uint64_t{6});
    CHECK_EQUAL(detail::stage_two_step(15, 1000000), std::uint64_t{30});
    CHECK_EQUAL(detail::stage_two_step(104, 1000000), std::uint64_t{30});
    CHECK_EQUAL(detail::stage_two_step(105, 1000000), std::uint64_t{210});
    CHECK_EQUAL(detail::stage_two_step(1154, 1000000), std::uint64_t{210});
    CHECK_EQUAL(detail::stage_two_step(1155, 1000000), std::uint64_t{2310});
    CHECK_EQUAL(detail::stage_two_step(15014, 1000000000), std::uint64_t{2310});
    CHECK_EQUAL(detail::stage_two_step(15015, 1000000000), std::uint64_t{30030});
    CHECK_EQUAL(detail::stage_two_step(1000, 1003), std::uint64_t{2});
    CHECK_EQUAL(detail::stage_two_step(1000, 1004), std::uint64_t{6});
    CHECK_EQUAL(detail::stage_two_step(1000, 60000), std::uint64_t{210});
    CHECK_EQUAL(detail::stage_two_step(1000, 100000), std::uint64_t{210});
    CHECK_EQUAL(detail::stage_two_step(10000, 1000000), std::uint64_t{2310});
    CHECK_EQUAL(detail::stage_two_step(1000000, 1000000000), std::uint64_t{30030});
    // 2310^2 = 5,336,100 is at most 10 (b2 - b1) from b2 - b1 = 533,610 on.
    CHECK_EQUAL(detail::stage_two_step(10000, 10000 + 533609), std::uint64_t{210});
    CHECK_EQUAL(detail::stage_two_step(10000, 10000 + 533610), std::uint64_t{2310});
}

/// Checks that the table copied from GMP-ECM keeps its shape: one row for
/// each 5 digits from 20 to 65, with every column growing.
void check_schedule() {
    const auto& rows = detail::gmp_ecm_schedule;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        CHECK_EQUAL_AT(index, rows[index].factor_digits, 20 + 5 * static_cast<unsigned>(index));
        CHECK_AT(index, rows[index].gmp_ecm_b2 > rows[index].b1);
        if (index > 0) {
            CHECK_AT(index, rows[index].b1 > rows[index - 1].b1);
            CHECK_AT(index, rows[index].gmp_ecm_b2 > rows[index - 1].gmp_ecm_b2);
            CHECK_AT(index, rows[index].expected_curves > rows[index - 1].expected_curves);
        }
    }
}

// ### Exact Sweeps ###

/// For random primes p below 2^34, works out with the reference arithmetic
/// whether each method must find p, and checks the answer: the factor p when
/// it must, and no factor when it must not. The cofactor is large_prime, or
/// a prime below 2^29 that none of the methods can find, so that n fills one
/// word, and the Montgomery arithmetic on one word is covered too.
void check_exact_sweeps() {
    RandomGenerator random(0x5EED0001u);
    constexpr unsigned seeds = 3;

    // A small cofactor that no method can find with the sweep bounds.
    Word small_cofactor = 0;
    for (Word candidate = (Word{1} << 28) + 1; small_cofactor == 0; candidate += 2) {
        if (!test_support::is_prime_by_reference_test(candidate) ||
            predict_p_minus_1(candidate, sweep_b1, sweep_b2)) {
            continue;
        }
        const std::optional<bool> plus = predict_p_plus_1(candidate, sweep_b1, sweep_b2, seeds);
        if (plus && !*plus) {
            small_cofactor = candidate;
        }
    }

    int counts[2][2][2] = {}; // [method][stage two used][found]
    for (int index = 0; index < exact_sweep_count.value(); ++index) {
        const Word p = random_sweep_prime(random);
        const Words cofactor = index % 2 == 0 ? large_prime : Words{small_cofactor};
        const Words n = reference_product({p}, cofactor);
        const std::string label = std::to_string(p);

        for (int stage_two = 0; stage_two < 2; ++stage_two) {
            const std::uint64_t b2 = stage_two != 0 ? sweep_b2 : sweep_b1;
            const bool minus_expected = predict_p_minus_1(p, sweep_b1, b2);
            check_answer(label + " p - 1", n, detail::pollard_p_minus_1(n, sweep_b1, b2),
                         minus_expected ? std::optional<Words>(Words{p}) : std::nullopt);
            ++counts[0][stage_two][minus_expected ? 1 : 0];

            const std::optional<bool> plus_expected = predict_p_plus_1(p, sweep_b1, b2, seeds);
            if (plus_expected) {
                check_answer(label + " p + 1", n, detail::williams_p_plus_1(n, sweep_b1, b2, seeds),
                             *plus_expected ? std::optional<Words>(Words{p}) : std::nullopt);
                ++counts[1][stage_two][*plus_expected ? 1 : 0];
            }
        }
    }
    // The sweep proves little unless both answers occur for each method and
    // stage, and the second stage finds primes that the first one misses.
    for (int method = 0; method < 2; ++method) {
        for (int stage_two = 0; stage_two < 2; ++stage_two) {
            CHECK_AT(method * 2 + stage_two, counts[method][stage_two][0] >= 5);
            CHECK_AT(method * 2 + stage_two, counts[method][stage_two][1] >= 5);
        }
        CHECK_AT(method, counts[method][1][1] > counts[method][0][1]);
    }
}

/// Sweeps with a small B1, where the step D of the second stage is up to
/// 2 B1. For random primes p of 18 to 24 bits, works out whether each method
/// must find p and checks the answer, as check_exact_sweeps does. The
/// elliptic curve method uses one curve with a random sigma, and the test
/// finds the order of its starting point with its own curve arithmetic.
void check_small_bound_sweeps() {
    for (const SmallBoundCase& bounds : small_bound_cases) {
        CHECK_EQUAL_AT(bounds.b1, detail::stage_two_step(bounds.b1, bounds.b2), bounds.step);
    }
    RandomGenerator random(0x5EED0007u);
    constexpr unsigned seeds = 3;
    const auto expected = [](bool found, Word p) { return found ? std::optional<Words>(Words{p}) : std::nullopt; };

    int counts[3][2] = {};        // [method][found]
    int stage_two_finds[3] = {}; // Primes that the first stage alone misses.
    for (int index = 0; index < small_bound_sweep_count.value(); ++index) {
        Word p = 0;
        Word sigma = 0;
        Word order = 0;
        while (order == 0) {
            p = random_prime_with_bits(random, 18, 24);
            sigma = 6 + random.next_below(1000000);
            order = reference_point_order(p, sigma);
        }
        const Words n = reference_product({p}, large_prime);
        for (const SmallBoundCase& bounds : small_bound_cases) {
            const std::string label = std::to_string(p) + " with B1 " + std::to_string(bounds.b1);

            const bool minus_expected = predict_p_minus_1(p, bounds.b1, bounds.b2);
            check_answer(label + " p - 1", n, detail::pollard_p_minus_1(n, bounds.b1, bounds.b2),
                         expected(minus_expected, p));
            ++counts[0][minus_expected ? 1 : 0];
            stage_two_finds[0] += minus_expected && !predict_p_minus_1(p, bounds.b1, bounds.b1) ? 1 : 0;

            const std::optional<bool> plus_expected = predict_p_plus_1(p, bounds.b1, bounds.b2, seeds);
            if (plus_expected) {
                check_answer(label + " p + 1", n, detail::williams_p_plus_1(n, bounds.b1, bounds.b2, seeds),
                             expected(*plus_expected, p));
                ++counts[1][*plus_expected ? 1 : 0];
                stage_two_finds[1] += *plus_expected && !*predict_p_plus_1(p, bounds.b1, bounds.b1, seeds) ? 1 : 0;
            }

            // When the answer depends on more than the order, p and no factor
            // are both right answers.
            const std::string curve_label = label + " ECM sigma " + std::to_string(sigma);
            const std::optional<Words> curve_answer = detail::ecm(n, bounds.b1, bounds.b2, 1, sigma);
            const std::optional<bool> curve_expected = predict_ecm(order, bounds.b1, bounds.b2);
            if (!curve_expected) {
                check_answer(curve_label, n, curve_answer, curve_answer ? std::optional<Words>(Words{p}) : std::nullopt);
                continue;
            }
            check_answer(curve_label, n, curve_answer, expected(*curve_expected, p));
            ++counts[2][*curve_expected ? 1 : 0];
            stage_two_finds[2] += *curve_expected && predict_ecm(order, bounds.b1, bounds.b1) == false ? 1 : 0;
        }
    }
    // As in check_exact_sweeps, the sweep proves little unless both answers
    // occur and the second stage finds primes that the first one misses.
    for (int method = 0; method < 3; ++method) {
        CHECK_AT(method, counts[method][0] >= 5);
        CHECK_AT(method, counts[method][1] >= 5);
        CHECK_AT(method, stage_two_finds[method] >= 5);
    }
}

// ### Built Primes ###

/// A random product of distinct primes from 3 up to bound, times 2, with at
/// least bits bits. One prime, required, is always included, and 3 is
/// always included too.
Words smooth_number(RandomGenerator& random, std::uint64_t bound, std::size_t bits, Word required) {
    const std::vector<bool> is_prime = test_support::sieve_below(bound + 1);
    std::vector<bool> used(is_prime.size(), false);
    Words product = reference_product({2}, {3});
    used[3] = true;
    if (required != 0) {
        product = reference_product(product, {required});
    }
    while (test_support::bit_length_of_words(product) < bits) {
        const std::size_t candidate = static_cast<std::size_t>(3 + random.next_below(bound - 2));
        if (is_prime[candidate] && !used[candidate] && candidate != required) {
            used[candidate] = true;
            product = reference_product(product, {static_cast<Word>(candidate)});
        }
    }
    return product;
}

/// Primes p of about 100 bits with p - 1 = 2 times distinct primes up to b1,
/// times one prime r between b1 and b2 in the second case. The p - 1 method
/// must find p in the first stage in the first case, and only in the second
/// stage in the second case. The order of 3 modulo p keeps the factor r,
/// which the test checks with Euler's theorem: 3^((p - 1) / r) is not 1.
/// The cofactor alternates between large_prime and large_cofactor().
void check_built_p_minus_1() {
    RandomGenerator random(0x5EED0002u);
    constexpr std::uint64_t b1 = 5000;
    constexpr std::uint64_t b2 = 200000;
    for (int index = 0; index < built_prime_count.value(); ++index) {
        for (const Word required : {Word{0}, Word{150001}}) {
            Words p;
            while (true) {
                const Words p_minus_1 = smooth_number(random, b1, 96, required);
                p = detail::add(p_minus_1, {1});
                if (!prime_capacitor::is_prime(prime_capacitor::BigInteger::from_words(p))) {
                    continue;
                }
                if (required == 0 ||
                    !(detail::power_modulo({3}, detail::divide(p_minus_1, {required}).quotient, p) == Words{1})) {
                    break;
                }
            }
            const Words n = reference_product(p, index % 2 == 0 ? large_prime : large_cofactor());
            const std::string label = test_support::reference_decimal_from_words(p);
            const std::optional<Words> expected_first = required == 0 ? std::optional<Words>(p) : std::nullopt;
            check_answer(label + " stage 1", n, detail::pollard_p_minus_1(n, b1, b1), expected_first);
            check_answer(label + " stage 2", n, detail::pollard_p_minus_1(n, b1, b2), p);
        }
    }
}

/// The Lucas value V_k(start) modulo m for large numbers, with the library's
/// tested general arithmetic: products and division, but none of the code
/// of the factor-finding methods.
Words big_lucas(const Words& start, const Words& k, const Words& m) {
    const auto reduce = [&](const Words& value) { return detail::divide(value, m).remainder; };
    const auto minus = [&](const Words& a, const Words& b) {
        return reduce(detail::subtract(detail::add(a, m), b));
    };
    Words low = {2};
    Words high = start;
    const std::size_t bits = test_support::bit_length_of_words(k);
    for (std::size_t bit = bits; bit-- > 0;) {
        const Words cross = minus(reduce(detail::multiply(low, high)), start);
        if (((k[bit / 64] >> (bit % 64)) & 1u) != 0) {
            low = cross;
            high = minus(reduce(detail::multiply(high, high)), {2});
        } else {
            high = cross;
            low = minus(reduce(detail::multiply(low, low)), {2});
        }
    }
    return low;
}

/// Primes p of about 100 bits with p + 1 = 2 times distinct primes up to b1,
/// including 3, times one prime r between b1 and b2 in the second case.
/// Since 3 divides p + 1, p = 2 modulo 3, so -3 is not a square modulo p and
/// the first starting value, 2/7, has P^2 - 4 = -192/49, which is -3 times
/// a square. The method then works in the group of order p + 1 and must find
/// p with one starting value. In the second case, the test checks that the
/// order keeps the factor r: V_((p+1)/r)(P) is not 2. The cofactor
/// alternates between large_prime and large_cofactor().
void check_built_p_plus_1() {
    RandomGenerator random(0x5EED0003u);
    constexpr std::uint64_t b1 = 5000;
    constexpr std::uint64_t b2 = 200000;
    for (int index = 0; index < built_prime_count.value(); ++index) {
        for (const Word required : {Word{0}, Word{150001}}) {
            Words p;
            while (true) {
                const Words p_plus_1 = smooth_number(random, b1, 96, required);
                p = detail::subtract(p_plus_1, {1});
                if (!prime_capacitor::is_prime(prime_capacitor::BigInteger::from_words(p))) {
                    continue;
                }
                if (required == 0) {
                    break;
                }
                const Words seven_inverse = *detail::inverse_modulo({7}, p);
                const Words start = detail::divide(detail::multiply({2}, seven_inverse), p).remainder;
                if (!(big_lucas(start, detail::divide(p_plus_1, {required}).quotient, p) == Words{2})) {
                    break;
                }
            }
            const Words n = reference_product(p, index % 2 == 0 ? large_prime : large_cofactor());
            const std::string label = test_support::reference_decimal_from_words(p);
            const std::optional<Words> expected_first = required == 0 ? std::optional<Words>(p) : std::nullopt;
            check_answer(label + " stage 1", n, detail::williams_p_plus_1(n, b1, b1, 1), expected_first);
            check_answer(label + " stage 2", n, detail::williams_p_plus_1(n, b1, b2, 1), p);
        }
    }
}

// ### Several Primes Found at Once ###

/// A prime p below 2^50 with p - 1 = 2 r times distinct odd primes below 98,
/// where 3^((p - 1) / r) is not 1 modulo p, so that the order of 3 has the
/// factor r.
Word prime_with_largest_factor(RandomGenerator& random, Word r) {
    const Word small_primes[] = {3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97};
    while (true) {
        Word p_minus_1 = 2 * r;
        for (const Word prime : small_primes) {
            if (random.next_below(2) == 0 && p_minus_1 <= (Word{1} << 50) / prime) {
                p_minus_1 *= prime;
            }
        }
        const Word p = p_minus_1 + 1;
        if (p > (Word{1} << 36) && test_support::is_prime_by_reference_test(p) &&
            test_support::power_modulo(3, p_minus_1 / r, p) != 1) {
            return p;
        }
    }
}

/// n = p q where the orders of 3 modulo p and modulo q both finish within
/// the same chunk of primes, so the check after the chunk gives n itself.
/// The method then repeats the chunk one prime at a time. When the orders
/// finish at different primes, p comes out alone; when they finish at the
/// same prime, nothing can split them and the method returns no factor.
void check_found_at_once() {
    RandomGenerator random(0x5EED0004u);
    struct Case {
        Word p_largest;
        Word q_largest;
        std::uint64_t b1;
        std::uint64_t b2;
        bool splits;
    };
    const Case cases[] = {
        {101, 103, 1000, 1000, true},      // Both in the first stage.
        {101, 101, 1000, 1000, false},     // The same prime finishes both.
        {1009, 1013, 1000, 100000, true},  // Both in the second stage.
        {1009, 1009, 1000, 100000, false}, // The same prime finishes both.
    };
    for (const Case& test_case : cases) {
        for (int repeat = 0; repeat < 3; ++repeat) {
            const Word p = prime_with_largest_factor(random, test_case.p_largest);
            Word q = prime_with_largest_factor(random, test_case.q_largest);
            while (q == p) {
                q = prime_with_largest_factor(random, test_case.q_largest);
            }
            const Words n = reference_product({p}, {q});
            const std::string label = std::to_string(p) + " * " + std::to_string(q);
            CHECK_AT(label, predict_p_minus_1(p, test_case.b1, test_case.b2));
            CHECK_AT(label, predict_p_minus_1(q, test_case.b1, test_case.b2));
            check_answer(label, n, detail::pollard_p_minus_1(n, test_case.b1, test_case.b2),
                         test_case.splits ? std::optional<Words>(Words{p}) : std::nullopt);
        }
    }
}

// ### Elliptic Curves ###

/// A prime p and a curve that finds it, with the order of the curve's
/// starting point modulo p and the factorization of that order.
/// check_curve_orders confirms each order with the test's own curve
/// arithmetic, and that exactly one multiple of it lies from
/// p + 1 - 2 sqrt(p) to p + 1 + 2 sqrt(p), so that multiple is the number
/// of points of the group that holds the starting point.
struct CurveCase {
    const char* prime;
    std::uint64_t sigma;
    const char* point_order;
    std::vector<PrimePower> order_factors;
    std::uint64_t b1;
    std::uint64_t b2;
    bool needs_stage_two;
};

const CurveCase curve_cases[] = {
    // 26 digits. 812519 is above B1, so the second stage must find p.
    {"23767793006380953108298723", 82, "990324708599514847231393",
     {{7, 1}, {19, 1}, {419, 1}, {617, 1}, {1009, 1}, {5021, 1}, {6997, 1}, {812519, 1}},
     10000, 1000000, true},
    // 30 digits. Every prime power is below B1 = 10,000, so the first stage finds p.
    {"983224602799320754066286345597", 35, "81935383566610118132492321716",
     {{2, 2}, {13, 1}, {17, 1}, {103, 1}, {353, 1}, {1303, 1}, {3313, 1}, {3733, 1}, {3907, 1}, {5003, 1}, {8093, 1}},
     10000, 10000, false},
    // 35 digits. B1 = 12,000 leaves 827129 for the second stage.
    {"63426408816326081561108421963865637", 68, "1982075275510190048275699053200172",
     {{2, 2}, {3, 1}, {1801, 1}, {2837, 1}, {5099, 1}, {7607, 1}, {9371, 1}, {9413, 1}, {11423, 1}, {827129, 1}},
     12000, 1000000, true},
};

/// Checks the facts that each curve case states about its order, with the
/// test's own curve arithmetic on the library's general arithmetic: the
/// listed primes multiply to the order, the order times the starting point
/// is the zero modulo p, and the order divided by any of its primes is not,
/// so the order is exact. The order is above 4 sqrt(p), the width of the
/// range from p + 1 - 2 sqrt(p) to p + 1 + 2 sqrt(p), so a multiple k times
/// the order in that range has k next to (p + 1) / order, and exactly one
/// of the two such k gives a multiple there. Last, the prime powers above
/// B1 are none when the first stage must find p, and exactly one prime from
/// B1 to B2 when the second stage must.
void check_curve_orders() {
    for (const CurveCase& test_case : curve_cases) {
        const std::string label = test_case.prime;
        const Words p = test_support::reference_words_from_decimal(test_case.prime);
        const Words order = test_support::reference_words_from_decimal(test_case.point_order);

        Words product = {1};
        unsigned powers_above_b1 = 0;
        for (const PrimePower& power : test_case.order_factors) {
            CHECK_AT(label, test_support::is_prime_by_reference_test(power.prime));
            Word prime_power = 1;
            for (unsigned step = 0; step < power.exponent; ++step) {
                prime_power *= power.prime;
            }
            product = reference_product(product, {prime_power});
            if (prime_power > test_case.b1) {
                ++powers_above_b1;
                CHECK_AT(label, test_case.needs_stage_two && power.exponent == 1 && power.prime <= test_case.b2);
            }
        }
        CHECK_AT(label, product == order);
        CHECK_EQUAL_AT(label, powers_above_b1, test_case.needs_stage_two ? 1u : 0u);

        const BigPrimeField field{p};
        const ReferenceCurve<BigPrimeField> curve(field, test_case.sigma);
        CHECK_AT(label, curve.usable());
        CHECK_AT(label, curve.times_is_zero(order));
        for (const PrimePower& power : test_case.order_factors) {
            CHECK_AT(label + " without " + std::to_string(power.prime),
                     !curve.times_is_zero(detail::divide(order, {power.prime}).quotient));
        }

        CHECK_AT(label, detail::compare(reference_product(order, order), reference_product({16}, p)) > 0);
        const Words p_plus_1 = detail::add(p, {1});
        const Words below = detail::divide(p_plus_1, order).quotient;
        unsigned multiples_in_range = 0;
        for (const Words& k : {below, detail::add(below, {1})}) {
            const Words multiple = reference_product(k, order);
            const Words distance = detail::compare(multiple, p_plus_1) < 0 ? detail::subtract(p_plus_1, multiple)
                                                                            : detail::subtract(multiple, p_plus_1);
            // |multiple - (p + 1)| <= 2 sqrt(p) exactly when its square is at most 4 p.
            if (!k.empty() && detail::compare(reference_product(distance, distance), reference_product({4}, p)) <= 0) {
                ++multiples_in_range;
            }
        }
        CHECK_EQUAL_AT(label, multiples_in_range, 1u);
    }
}

/// Runs the curves of curve_cases: the right sigma finds p, the stage that
/// the order needs is the one that finds it, and a run that starts two curves
/// earlier still ends with p.
void check_curve_cases() {
    for (const CurveCase& test_case : curve_cases) {
        const Words p = test_support::reference_words_from_decimal(test_case.prime);
        const std::string label = test_case.prime;
        CHECK_AT(label, prime_capacitor::is_prime(prime_capacitor::BigInteger::from_words(p)));
        const Words n = reference_product(p, large_prime);
        check_answer(label, n, detail::ecm(n, test_case.b1, test_case.b2, 1, test_case.sigma), p);
        check_answer(label + " from an earlier sigma", n,
                     detail::ecm(n, test_case.b1, test_case.b2, 3, test_case.sigma - 2), p);
        if (test_case.needs_stage_two) {
            check_answer(label + " first stage only", n, detail::ecm(n, test_case.b1, test_case.b1, 1, test_case.sigma),
                         std::nullopt);
        }
    }
}

/// Primes of about 40 bits times large_prime: the method must find each
/// with at most curve_sweep_curves curves. GMP-ECM's table expects 74 curves
/// with B1 = 11,000 for a 20-digit factor, so 400 curves with B1 = 2,000
/// leave a wide margin for 12 digits.
void check_curve_sweep() {
    RandomGenerator random(0x5EED0005u);
    for (int index = 0; index < curve_sweep_count.value(); ++index) {
        Word p = 0;
        while (p == 0) {
            const Word candidate = (Word{1} << 39) + random.next_below(Word{1} << 39);
            if (test_support::is_prime_by_reference_test(candidate | 1u)) {
                p = candidate | 1u;
            }
        }
        const Words n = reference_product({p}, large_prime);
        const std::uint64_t first_sigma = 6 + random.next_below(1000000);
        check_answer(std::to_string(p), n, detail::ecm(n, 2000, 200000, curve_sweep_curves, first_sigma), Words{p});
    }
}

/// The setup of a curve needs the inverse of 16 u^3 v, where u = sigma^2 - 5
/// and v = 4 sigma. When that shares a prime with n, the prime is the answer,
/// even with the smallest bounds. The same holds for the denominators 7 and
/// 5 of the first starting values of the p + 1 method.
void check_failed_inverses() {
    // sigma = 6: u = 31 and v = 24 = 2^3 * 3. sigma = 7: u = 44 = 2^2 * 11.
    check_answer("31 with sigma 6", reference_product({31}, large_prime),
                 detail::ecm(reference_product({31}, large_prime), 2, 2, 1, 6), Words{31});
    check_answer("3 with sigma 6", reference_product({3}, large_prime),
                 detail::ecm(reference_product({3}, large_prime), 2, 2, 1, 6), Words{3});
    check_answer("11 with sigma 7", reference_product({11}, large_prime),
                 detail::ecm(reference_product({11}, large_prime), 2, 2, 1, 7), Words{11});
    check_answer("7 with seed 2/7", reference_product({7}, large_prime),
                 detail::williams_p_plus_1(reference_product({7}, large_prime), 2, 2, 1), Words{7});
    // The first starting value, 2/7, is 1 modulo 5, and V_2(1) - 2 = -3 is
    // not 0 modulo 5, so only the inverse of 5 for 6/5 finds 5.
    check_answer("5 with seed 6/5", reference_product({5}, large_prime),
                 detail::williams_p_plus_1(reference_product({5}, large_prime), 2, 2, 2), Words{5});
}

// ### Polynomial Second Stage ###

/// The minimum ranges of the automatic choice, written again here from the
/// table in the header: 10,000,000 up to 5 words, 15,000,000 up to 7,
/// 30,000,000 up to 12, 40,000,000 up to 16, 50,000,000 up to 24, and
/// 70,000,000 above.
std::uint64_t reference_threshold(std::size_t words) {
    if (words <= 5) {
        return 10000000;
    }
    if (words <= 7) {
        return 15000000;
    }
    if (words <= 12) {
        return 30000000;
    }
    if (words <= 16) {
        return 40000000;
    }
    if (words <= 24) {
        return 50000000;
    }
    return 70000000;
}

/// The plan rule of the header, written again here from its description, so
/// that the test compares the library with an independent copy. The memory
/// constants are the ones the header states: 8 k + 40 bytes for each
/// coefficient, and 20 rows of dF coefficients beyond the product tree.
std::optional<detail::PolynomialStageTwoPlan> reference_plan(std::uint64_t b1, std::uint64_t b2, std::size_t words,
                                                             bool apply_threshold) {
    if (b2 <= b1 || b1 < 1155 || b2 > (std::uint64_t{1} << 50) ||
        (apply_threshold && b2 - b1 < reference_threshold(words))) {
        return std::nullopt;
    }
    std::optional<detail::PolynomialStageTwoPlan> kept;
    for (std::uint64_t level = 0; level <= 8; ++level) {
        const std::uint64_t step = std::uint64_t{2310} << level;
        const std::uint64_t block_size = std::uint64_t{240} << level;
        std::uint64_t log_block_size = 0;
        while ((std::uint64_t{1} << log_block_size) < block_size) {
            ++log_block_size;
        }
        std::uint64_t transform_length = 1;
        while (transform_length < 2 * block_size + 1) {
            transform_length *= 2;
        }
        // ceil((2 * 64 k + ceil(log2(dF + 1)) + 1) / 61); dF + 1 is never a
        // power of two, so ceil(log2(dF + 1)) = ceil(log2 dF).
        const std::uint64_t primes = (2 * 64 * static_cast<std::uint64_t>(words) + log_block_size + 1 + 60) / 61;
        const std::uint64_t memory =
            (8 * static_cast<std::uint64_t>(words) + 40) * block_size * (log_block_size + 20) + 16 * primes * transform_length;
        if (step / 2 > b1 || primes > 288 || memory > (std::uint64_t{256} << 20)) {
            break;
        }
        const std::uint64_t first = (b1 + 1 + step / 2) / step;
        const std::uint64_t last_needed = (b2 + step / 2) / step;
        const std::uint64_t blocks = (last_needed - first + block_size) / block_size;
        const std::uint64_t last = first + blocks * block_size - 1;
        kept = detail::PolynomialStageTwoPlan{level, step, block_size, first, blocks, last, last * step + step / 2 - 1,
                                              primes, memory};
        if (blocks <= detail::polynomial_stage_two_target_blocks) {
            break;
        }
    }
    return kept;
}

/// A short text of a plan for failure messages: level, first giant, blocks,
/// last giant, and covered bound.
std::string plan_text(const std::optional<detail::PolynomialStageTwoPlan>& plan) {
    if (!plan) {
        return "no plan";
    }
    return "a " + std::to_string(plan->level) + ", i0 " + std::to_string(plan->first_giant) + ", blocks " +
           std::to_string(plan->block_count) + ", last " + std::to_string(plan->last_giant) + ", covered " +
           std::to_string(plan->covered_b2) + ", primes " + std::to_string(plan->ntt_prime_count) + ", memory " +
           std::to_string(plan->memory_bytes);
}

/// Checks polynomial_stage_two_plan: the plans for the rows of the GMP-ECM
/// table and other bounds, computed independently in Python from the same
/// rule, then the rule and its guarantees on a grid of bounds and sizes.
void check_polynomial_plan() {
    struct PlanCase {
        std::uint64_t b1;
        std::uint64_t b2;
        std::size_t words;
        bool apply_threshold;
        std::uint64_t level;
        std::uint64_t first_giant;
        std::uint64_t block_count;
        std::uint64_t last_giant;
        std::uint64_t covered_b2;
    };
    const PlanCase cases[] = {
        // The rows for 25 to 65 digits at 5 words.
        {50000, 13000000, 5, true, 1, 11, 6, 2890, 13354109},
        {250000, 130000000, 5, true, 3, 14, 4, 7693, 142175879},
        {1000000, 1000000000, 5, true, 4, 27, 8, 30746, 1136390639},
        {3000000, 5700000000, 5, true, 6, 20, 3, 46099, 6815350079},
        {11000000, 35000000000, 5, true, 7, 37, 4, 122916, 36343950719},
        {43000000, 240000000000, 5, true, 8, 73, 7, 430152, 254374982399},
        {110000000, 780000000000, 5, true, 8, 186, 22, 1351865, 799439182079},
        {260000000, 3200000000000, 5, true, 8, 440, 89, 5468599, 3233911000319},
        {850000000, 16000000000000, 5, true, 8, 1437, 441, 27096476, 16023772343039},
        // At 16 words the memory limit stops at a = 7.
        {11000000, 35000000000, 16, true, 7, 37, 4, 122916, 36343950719},
        {43000000, 240000000000, 16, true, 7, 145, 27, 829584, 245291544959},
        {850000000, 16000000000000, 16, true, 7, 2875, 1762, 54131514, 16005606207359},
        // At 128 words it stops at a = 4.
        {250000, 130000000, 128, true, 3, 14, 4, 7693, 142175879},
        {3000000, 5700000000, 128, true, 4, 81, 41, 157520, 5821957679},
        {850000000, 16000000000000, 128, true, 4, 22998, 112729, 432902357, 16000071133199},
        // The bounds of the built cases below, at 3 words.
        {20000, 400000000, 3, true, 4, 1, 3, 11520, 425797679},
        {20000, 100000000, 3, true, 3, 1, 3, 5760, 106454039},
        // Bounds of the forced sweeps, below the threshold.
        {1200, 60000, 3, false, 0, 1, 1, 240, 555554},
        {2000, 200000, 3, false, 0, 1, 1, 240, 555554},
        {5000, 300000, 3, false, 0, 2, 1, 241, 557864},
        {1155, 1200, 137, false, 0, 1, 1, 240, 555554},
        // The smallest B1 with the largest B2 the sieve allows, and with 2^50.
        {1155, 1099540988100, 5, true, 0, 1, 1983300, 475992000, 1099541521154},
        {1155, std::uint64_t{1} << 50, 5, true, 0, 1, 2030843988, 487402557120, 1125899906948354},
    };
    for (const PlanCase& test_case : cases) {
        const std::string label = std::to_string(test_case.b1) + ", " + std::to_string(test_case.b2) + ", " +
                                  std::to_string(test_case.words) + " words";
        const std::optional<detail::PolynomialStageTwoPlan> plan = detail::polynomial_stage_two_plan(
            test_case.b1, test_case.b2, test_case.words, test_case.apply_threshold);
        CHECK_AT(label, plan.has_value());
        if (!plan) {
            continue;
        }
        CHECK_EQUAL_AT(label, plan->level, test_case.level);
        CHECK_EQUAL_AT(label, plan->first_giant, test_case.first_giant);
        CHECK_EQUAL_AT(label, plan->block_count, test_case.block_count);
        CHECK_EQUAL_AT(label, plan->last_giant, test_case.last_giant);
        CHECK_EQUAL_AT(label, plan->covered_b2, test_case.covered_b2);
    }
    CHECK(!detail::polynomial_stage_two_plan(1155, 1200, 138, false));

    // The minimum ranges of the automatic choice match the table in the
    // header for every size, and never shrink as n grows.
    for (std::size_t words = 0; words <= 300; ++words) {
        CHECK_EQUAL_AT(words, detail::polynomial_stage_two_threshold(words), reference_threshold(words));
    }
    for (std::size_t row = 1; row < detail::polynomial_stage_two_thresholds.size(); ++row) {
        CHECK_AT(row, detail::polynomial_stage_two_thresholds[row].maximum_words >
                          detail::polynomial_stage_two_thresholds[row - 1].maximum_words);
        CHECK_AT(row, detail::polynomial_stage_two_thresholds[row].minimum_range >
                          detail::polynomial_stage_two_thresholds[row - 1].minimum_range);
    }
    CHECK_EQUAL(detail::polynomial_stage_two_thresholds.back().maximum_words, std::size_t{137});

    // With the threshold, the rows from 30 digits on have a plan at every
    // size up to 137 words, since the 30-digit row has B2 - B1 = 129,750,000.
    // The 25-digit row, with B2 - B1 = 12,950,000, has one only up to 5
    // words, so from 6 words on, which includes 1,024 bits, its curves use
    // the standard continuation. The same holds for
    // the p - 1 and p + 1 calls of the driver for 25 digits, with B1 of
    // 500,000 and 250,000. The 20-digit row has none. Without the threshold,
    // every row has one.
    for (const std::size_t words : {std::size_t{1}, std::size_t{5}, std::size_t{6}, std::size_t{8}, std::size_t{16},
                                    std::size_t{32}, std::size_t{128}, std::size_t{137}}) {
        for (const detail::EcmScheduleRow& row : detail::gmp_ecm_schedule) {
            const std::string label = std::to_string(row.factor_digits) + " digits, " + std::to_string(words) + " words";
            const bool expected = row.factor_digits >= 30 || (row.factor_digits == 25 && words <= 5);
            CHECK_EQUAL_AT(label, detail::polynomial_stage_two_plan(row.b1, row.gmp_ecm_b2, words).has_value(),
                           expected);
            CHECK_AT(label, detail::polynomial_stage_two_plan(row.b1, row.gmp_ecm_b2, words, false).has_value());
        }
        const std::string label = std::to_string(words) + " words";
        CHECK_EQUAL_AT(label, detail::polynomial_stage_two_plan(500000, 13000000, words).has_value(), words <= 5);
        CHECK_EQUAL_AT(label, detail::polynomial_stage_two_plan(250000, 13000000, words).has_value(), words <= 5);
    }

    const std::uint64_t limit = detail::odd_prime_generator_limit;
    const std::uint64_t first_bounds[] = {2, 1154, 1155, 1200, 2309, 2310, 5000, 20000, 250000, 1000000, 147840,
                                          1000000000, limit - 1};
    const std::uint64_t ranges[] = {0, 1, 1000, 19999999, 20000000, 100000000, 5000000000, 1000000000000};
    const std::uint64_t second_bounds[] = {limit, limit + 1, std::uint64_t{1} << 50, (std::uint64_t{1} << 50) + 1};
    const std::size_t sizes[] = {1, 3, 5, 16, 33, 128, 137, 138, 5000};
    for (const std::uint64_t b1 : first_bounds) {
        std::vector<std::uint64_t> b2_values;
        for (const std::uint64_t range : ranges) {
            b2_values.push_back(b1 + range);
        }
        b2_values.insert(b2_values.end(), std::begin(second_bounds), std::end(second_bounds));
        for (const std::uint64_t b2 : b2_values) {
            for (const std::size_t words : sizes) {
                for (const bool apply_threshold : {true, false}) {
                    const std::string label = std::to_string(b1) + ", " + std::to_string(b2) + ", " +
                                              std::to_string(words) + (apply_threshold ? " words" : " words, forced");
                    const std::optional<detail::PolynomialStageTwoPlan> plan =
                        detail::polynomial_stage_two_plan(b1, b2, words, apply_threshold);
                    CHECK_EQUAL_AT(label, plan_text(plan), plan_text(reference_plan(b1, b2, words, apply_threshold)));
                    if (b1 < 1155 || b2 <= b1 || b2 > (std::uint64_t{1} << 50) ||
                        (apply_threshold && b2 - b1 < reference_threshold(words))) {
                        CHECK_AT(label, !plan);
                    }
                    if (!plan) {
                        continue;
                    }
                    CHECK_EQUAL_AT(label, plan->step, std::uint64_t{2310} << plan->level);
                    CHECK_EQUAL_AT(label, plan->block_size, std::uint64_t{240} << plan->level);
                    CHECK_AT(label, plan->covered_b2 >= b2);
                    CHECK_AT(label, plan->first_giant >= 1);
                    CHECK_AT(label, plan->first_giant * plan->step - plan->step / 2 <= b1 + 1);
                    CHECK_AT(label, plan->step / 2 <= b1);
                    CHECK_AT(label, plan->memory_bytes <= detail::polynomial_stage_two_memory_limit);
                    CHECK_AT(label, plan->ntt_prime_count <= 288);
                    CHECK_EQUAL_AT(label, plan->last_giant, plan->first_giant + plan->block_count * plan->block_size - 1);
                    CHECK_EQUAL_AT(label, plan->covered_b2, plan->last_giant * plan->step + plan->step / 2 - 1);
                }
            }
        }
    }
}

/// The baby steps T of a step d: the j from 1 to d / 2 with gcd(j, d) = 1.
std::vector<Word> baby_steps(Word step) {
    std::vector<Word> offsets;
    for (Word j = 1; j < step / 2; ++j) {
        if (std::gcd(j, step) == 1) {
            offsets.push_back(j);
        }
    }
    return offsets;
}

/// True when the polynomial second stage of the plan catches an order left
/// after the first stage: some giant step i of the plan and some j in T have
/// left dividing i d - j or i d + j.
bool polynomial_stages_catch(Word left, const detail::PolynomialStageTwoPlan& plan) {
    if (left == 1) {
        return true;
    }
    const std::vector<Word> offsets = baby_steps(plan.step);
    for (Word i = plan.first_giant; i <= plan.last_giant; ++i) {
        for (const Word j : offsets) {
            if ((i * plan.step - j) % left == 0 || (i * plan.step + j) % left == 0) {
                return true;
            }
        }
    }
    return false;
}

/// The p - 1 prediction for the polynomial second stage.
bool predict_p_minus_1_polynomial(Word p, std::uint64_t b1, const detail::PolynomialStageTwoPlan& plan) {
    const Word order = element_order(p - 1, [&](Word k) { return test_support::power_modulo(3, k, p) == 1; });
    return polynomial_stages_catch(order_left_after_stage_one(order, b1), plan);
}

/// For the p + 1 method, the order left after the first stage for each of
/// the first seeds starting values, or no value in the special case of
/// predict_p_plus_1.
std::optional<std::vector<Word>> p_plus_1_orders_left(Word p, std::uint64_t b1, unsigned seeds) {
    std::vector<Word> lefts;
    for (unsigned seed = 0; seed < seeds; ++seed) {
        const Word start = seed_modulo(seed, p);
        const Word discriminant =
            test_support::add_modulo(test_support::multiply_modulo(start, start, p), p - 4, p);
        if (discriminant == 0) {
            return std::nullopt;
        }
        const bool is_square = test_support::power_modulo(discriminant, (p - 1) / 2, p) == 1;
        const Word group_size = is_square ? p - 1 : p + 1;
        const Word order = element_order(group_size, [&](Word k) { return reference_lucas(start, k, p) == 2; });
        lefts.push_back(order_left_after_stage_one(order, b1));
    }
    return lefts;
}

/// The curve prediction for the polynomial second stage, with the same cases
/// left open as predict_ecm, for the plan's step and giant steps: the baby
/// and giant steps are formed with the same additions as in the standard
/// continuation.
std::optional<bool> predict_ecm_polynomial(Word order, std::uint64_t b1, const detail::PolynomialStageTwoPlan& plan) {
    const Word left = order_left_after_stage_one(order, b1);
    if (left == 1) {
        return true;
    }
    if (left == 2) {
        return std::nullopt;
    }
    for (Word k = 1; k <= plan.step / 2; ++k) {
        if (2 * k % left == 0) {
            return std::nullopt;
        }
    }
    for (Word m = 1; m <= plan.last_giant + 1; ++m) {
        if (2 * m * plan.step % left == 0) {
            return std::nullopt;
        }
    }
    return polynomial_stages_catch(left, plan);
}

/// Checks the argument rules that the polynomial second stage adds.
void check_polynomial_argument_rules() {
    const Words n = reference_product({1000003}, large_prime);
    const std::string invalid = "std::invalid_argument";
    const std::string none = "none";
    const std::uint64_t limit = detail::odd_prime_generator_limit;
    const std::uint64_t too_large = detail::maximum_polynomial_stage_two_bound + 1;
    CHECK_EQUAL(exception_thrown_by([&] { detail::pollard_p_minus_1(n, 2000, too_large); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::williams_p_plus_1(n, 2000, too_large, 1); }), invalid);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 2000, too_large, 0, 6); }), invalid);
    // A B2 at the limit of the sieve or at 2^50 is accepted with B1 of
    // 1,155 or more, since the polynomial second stage takes it; the checks
    // run before any curve, so zero curves show the rule alone.
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 1155, limit, 0, 6); }), none);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 1155, detail::maximum_polynomial_stage_two_bound, 0, 6); }),
                none);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, 1154, limit, 0, 6); }), invalid);
    // From the limit of the sieve on, the automatic choice takes the
    // polynomial second stage even when B2 - B1 is below the threshold.
    CHECK(limit + 1000 - (limit - 1) < detail::polynomial_stage_two_threshold(n.size()));
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, limit - 1, limit + 1000, 0, 6); }), none);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(n, limit - 1, limit, 0, 6); }), none);
    // The polynomial second stage needs B1 of at least 1,155.
    CHECK_EQUAL(exception_thrown_by(
                    [&] { detail::ecm(n, 1154, 100000, 0, 6, detail::StageTwoKind::polynomial); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by(
                    [&] { detail::pollard_p_minus_1(n, 1154, 100000, detail::StageTwoKind::polynomial); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by(
                    [&] { detail::williams_p_plus_1(n, 1154, 100000, 1, detail::StageTwoKind::polynomial); }),
                invalid);
    // Without a second stage the kind does not matter.
    CHECK_EQUAL(exception_thrown_by(
                    [&] { detail::ecm(n, 1154, 1154, 0, 6, detail::StageTwoKind::polynomial); }),
                none);
    // The standard continuation still needs B2 below the limit of the sieve.
    CHECK_EQUAL(exception_thrown_by(
                    [&] { detail::ecm(n, 2000, limit, 0, 6, detail::StageTwoKind::standard_continuation); }),
                invalid);
    CHECK_EQUAL(exception_thrown_by(
                    [&] { detail::ecm(n, 2000, limit - 1, 0, 6, detail::StageTwoKind::standard_continuation); }),
                none);
    // A modulus of 138 words is too large for the polynomial second stage.
    Words wide = large_cofactor();
    while (wide.size() < 138) {
        wide = reference_product(wide, large_prime);
    }
    CHECK(wide.size() >= 138);
    CHECK_EQUAL(exception_thrown_by([&] { detail::ecm(wide, 2000, limit, 0, 6); }), invalid);
    // The public wrapper keeps B2 below maximum_search_bound.
    CHECK_EQUAL(exception_thrown_by([&] {
                    prime_capacitor::find_factor_ecm(prime_capacitor::BigInteger::from_words(n), 2000,
                                                     prime_capacitor::maximum_search_bound, 0, 6);
                }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&] {
                    prime_capacitor::find_factor_p_minus_1(prime_capacitor::BigInteger::from_words(n), 2000,
                                                           prime_capacitor::maximum_search_bound);
                }),
                invalid);
    CHECK_EQUAL(exception_thrown_by([&] {
                    prime_capacitor::find_factor_p_plus_1(prime_capacitor::BigInteger::from_words(n), 2000,
                                                          prime_capacitor::maximum_search_bound, 1);
                }),
                invalid);
}

/// Primes p of 32 bits whose point orders have one prime q above B1 =
/// 20,000, times 3 or 6, so that the second stage must find p exactly when
/// it covers q. The orders were found with an x-only ladder in Python and
/// are confirmed here with the test's own curve arithmetic. The cofactor is
/// large_prime, so n has 3 words. With B2 = 400,000,000 the plan has a = 4
/// and covers primes up to 425,797,679; with B2 = 100,000,000 it covers up
/// to 106,454,039, below every q here.
void check_polynomial_built_cases() {
    struct BuiltCurve {
        Word p;
        Word sigma;
        Word order;
        Word large_factor;
    };
    const BuiltCurve curves[] = {
        {4000000007u, 8, 1000010229u, 333336743u},
        {4000000009u, 6, 666671718u, 111111953u},
        {4000000019u, 7, 499996479u, 166665493u},
    };
    constexpr std::uint64_t b1 = 20000;
    for (std::size_t index = 0; index < 3; ++index) {
        const BuiltCurve& curve = curves[index];
        const std::string label = std::to_string(curve.p) + " with sigma " + std::to_string(curve.sigma);
        CHECK_AT(label, test_support::is_prime_by_reference_test(curve.p));
        CHECK_AT(label, test_support::is_prime_by_reference_test(curve.large_factor));
        CHECK_EQUAL_AT(label, reference_point_order(curve.p, curve.sigma), curve.order);
        CHECK_EQUAL_AT(label, order_left_after_stage_one(curve.order, b1), curve.large_factor);

        const Words n = reference_product({curve.p}, large_prime);
        check_answer(label + " polynomial", n, detail::ecm(n, b1, 400000000, 1, curve.sigma, detail::StageTwoKind::polynomial),
                     Words{curve.p});
        if (index == 0) {
            check_answer(label + " automatic", n, detail::ecm(n, b1, 400000000, 1, curve.sigma), Words{curve.p});
        }
        check_answer(label + " first stage only", n, detail::ecm(n, b1, b1, 1, curve.sigma), std::nullopt);
        check_answer(label + " short second stage", n,
                     detail::ecm(n, b1, 100000000, 1, curve.sigma, detail::StageTwoKind::polynomial), std::nullopt);
        if (test_support::long_tier()) {
            check_answer(label + " standard", n,
                         detail::ecm(n, b1, 400000000, 1, curve.sigma, detail::StageTwoKind::standard_continuation),
                         Words{curve.p});
        }
    }

    // p - 1 = 6 * 300000031 with both prime, and 3 has order p - 1.
    const Word minus_prime = 1800000187u;
    CHECK(test_support::is_prime_by_reference_test(minus_prime));
    CHECK(test_support::is_prime_by_reference_test(300000031u));
    CHECK(predict_p_minus_1(minus_prime, b1, b1) == false);
    CHECK_EQUAL(element_order(minus_prime - 1, [&](Word k) { return test_support::power_modulo(3, k, minus_prime) == 1; }),
                minus_prime - 1);
    const Words minus_n = reference_product({minus_prime}, large_prime);
    check_answer("p - 1 polynomial", minus_n,
                 detail::pollard_p_minus_1(minus_n, b1, 400000000, detail::StageTwoKind::polynomial), Words{minus_prime});
    check_answer("p - 1 first stage only", minus_n, detail::pollard_p_minus_1(minus_n, b1, b1), std::nullopt);

    // p + 1 = 6 * 300000047 with both prime. For the starting value 2/7,
    // P^2 - 4 is not a square modulo p and the Lucas order is 300000047.
    const Word plus_prime = 1800000281u;
    CHECK(test_support::is_prime_by_reference_test(plus_prime));
    CHECK(test_support::is_prime_by_reference_test(300000047u));
    const Word start = seed_modulo(0, plus_prime);
    const Word discriminant =
        test_support::add_modulo(test_support::multiply_modulo(start, start, plus_prime), plus_prime - 4, plus_prime);
    CHECK(test_support::power_modulo(discriminant, (plus_prime - 1) / 2, plus_prime) == plus_prime - 1);
    CHECK_EQUAL(element_order(plus_prime + 1, [&](Word k) { return reference_lucas(start, k, plus_prime) == 2; }),
                Word{300000047u});
    const Words plus_n = reference_product({plus_prime}, large_prime);
    check_answer("p + 1 polynomial", plus_n,
                 detail::williams_p_plus_1(plus_n, b1, 400000000, 1, detail::StageTwoKind::polynomial), Words{plus_prime});
    check_answer("p + 1 first stage only", plus_n, detail::williams_p_plus_1(plus_n, b1, b1, 1), std::nullopt);
}

/// Sweeps with the polynomial second stage forced: for random primes,
/// predicts with the reference arithmetic whether each method must find p
/// and checks the answer, as check_exact_sweeps and check_small_bound_sweeps
/// do. The cofactor is large_prime. Each prime that the standard
/// continuation must find in its second stage, because the order left after
/// the first stage is one prime from B1 to B2, must be found by the
/// polynomial stage too.
void check_polynomial_sweeps() {
    RandomGenerator random(0x5EED0008u);
    constexpr unsigned seeds = 3;
    const std::uint64_t first_bounds[] = {1200, 5000};
    const std::uint64_t second_bounds[] = {60000, 300000};
    const auto expected = [](bool found, Word p) { return found ? std::optional<Words>(Words{p}) : std::nullopt; };
    const auto is_one_prime_in = [](Word left, std::uint64_t b1, std::uint64_t b2) {
        return left > b1 && left <= b2 && test_support::is_prime_by_reference_test(left);
    };

    int counts[3][2] = {}; // [method][found]
    for (int index = 0; index < polynomial_sweep_count.value(); ++index) {
        const Word p = random_sweep_prime(random);
        const Words n = reference_product({p}, large_prime);
        for (const std::uint64_t b1 : first_bounds) {
            for (const std::uint64_t b2 : second_bounds) {
                const std::string label = std::to_string(p) + " with " + std::to_string(b1) + ", " + std::to_string(b2);
                const std::optional<detail::PolynomialStageTwoPlan> plan = detail::polynomial_stage_two_plan(b1, b2, 3, false);
                CHECK_AT(label, plan.has_value());
                if (!plan) {
                    continue;
                }

                const bool minus_expected = predict_p_minus_1_polynomial(p, b1, *plan);
                check_answer(label + " p - 1", n, detail::pollard_p_minus_1(n, b1, b2, detail::StageTwoKind::polynomial),
                             expected(minus_expected, p));
                ++counts[0][minus_expected ? 1 : 0];
                const Word minus_order =
                    element_order(p - 1, [&](Word k) { return test_support::power_modulo(3, k, p) == 1; });
                if (is_one_prime_in(order_left_after_stage_one(minus_order, b1), b1, b2)) {
                    CHECK_AT(label + " p - 1", minus_expected);
                }

                if (const std::optional<std::vector<Word>> lefts = p_plus_1_orders_left(p, b1, seeds)) {
                    bool plus_expected = false;
                    for (const Word left : *lefts) {
                        const bool caught = polynomial_stages_catch(left, *plan);
                        plus_expected = plus_expected || caught;
                        if (is_one_prime_in(left, b1, b2)) {
                            CHECK_AT(label + " p + 1", caught);
                        }
                    }
                    check_answer(label + " p + 1", n,
                                 detail::williams_p_plus_1(n, b1, b2, seeds, detail::StageTwoKind::polynomial),
                                 expected(plus_expected, p));
                    ++counts[1][plus_expected ? 1 : 0];
                }
            }
        }

        // The curves use primes of 26 to 30 bits, so that the order left
        // after the first stage is often above the highest number the plan
        // covers, about 555,000, and the stage misses some of them. Each
        // curve runs with one pair of bounds, taken in turn.
        for (int curve_index = 0; curve_index < polynomial_sweep_curves_per_prime; ++curve_index) {
            Word curve_p = 0;
            Word sigma = 0;
            Word order = 0;
            while (order == 0) {
                curve_p = random_prime_with_bits(random, 26, 30);
                sigma = 6 + random.next_below(1000000);
                order = reference_point_order(curve_p, sigma);
            }
            const std::size_t pair = static_cast<std::size_t>(index * polynomial_sweep_curves_per_prime + curve_index);
            const std::uint64_t b1 = first_bounds[pair % 2];
            const std::uint64_t b2 = second_bounds[(pair / 2) % 2];
            const std::optional<detail::PolynomialStageTwoPlan> plan = detail::polynomial_stage_two_plan(b1, b2, 3, false);
            if (!plan) {
                CHECK_AT(b1, plan.has_value());
                continue;
            }
            const Words curve_n = reference_product({curve_p}, large_prime);
            const std::string curve_label = std::to_string(curve_p) + " with " + std::to_string(b1) + ", " +
                                            std::to_string(b2) + ", ECM sigma " + std::to_string(sigma);
            const std::optional<Words> curve_answer =
                detail::ecm(curve_n, b1, b2, 1, sigma, detail::StageTwoKind::polynomial);
            const std::optional<bool> curve_expected = predict_ecm_polynomial(order, b1, *plan);
            if (!curve_expected) {
                // When the answer depends on more than the order, p and no
                // factor are both right answers.
                check_answer(curve_label, curve_n, curve_answer,
                             curve_answer ? std::optional<Words>(Words{curve_p}) : std::nullopt);
                continue;
            }
            check_answer(curve_label, curve_n, curve_answer, expected(*curve_expected, curve_p));
            ++counts[2][*curve_expected ? 1 : 0];
            if (is_one_prime_in(order_left_after_stage_one(order, b1), b1, b2)) {
                CHECK_AT(curve_label, *curve_expected);
            }
        }
    }
    // The sweep proves little unless both answers occur for each method.
    for (int method = 0; method < 3; ++method) {
        CHECK_AT(method, counts[method][0] >= 1);
        CHECK_AT(method, counts[method][1] >= 1);
    }
}

/// A prime q from low to high, with p = 6 q + 1 prime and 3^6 not 1
/// modulo p, so that the order of 3 modulo p keeps the factor q.
struct SixQPrime {
    Word q;
    Word p;
};

std::optional<SixQPrime> six_q_prime(Word q) {
    if (!test_support::is_prime_by_reference_test(q)) {
        return std::nullopt;
    }
    const Word p = 6 * q + 1;
    if (!test_support::is_prime_by_reference_test(p) || test_support::power_modulo(3, 6, p) == 1) {
        return std::nullopt;
    }
    return SixQPrime{q, p};
}

/// The pairs (i, j) of the plan with q dividing i d - j or i d + j.
std::vector<std::pair<Word, Word>> hits(Word q, const detail::PolynomialStageTwoPlan& plan) {
    std::vector<std::pair<Word, Word>> found;
    for (Word i = plan.first_giant; i <= plan.last_giant; ++i) {
        for (const Word j : baby_steps(plan.step)) {
            if ((i * plan.step - j) % q == 0 || (i * plan.step + j) % q == 0) {
                found.emplace_back(i, j);
            }
        }
    }
    return found;
}

/// n = p1 p2 where the polynomial second stage finds both primes, so the
/// product of all its values gives n and it must look at them in order.
/// Each q is above covered_b2 / 13, so of its multiples up to covered_b2
/// only q itself is prime to 2310 and can be i d +- j; the test confirms
/// that each q has exactly one pair (i, j). With the two q at different j,
/// the prime whose j comes first in T comes out; with the same j and the
/// same sign, the one with the smaller giant step does.
void check_polynomial_found_at_once() {
    constexpr std::uint64_t b1 = 2000;
    constexpr std::uint64_t b2 = 200000;
    const std::optional<detail::PolynomialStageTwoPlan> plan = detail::polynomial_stage_two_plan(b1, b2, 1, false);
    CHECK(plan.has_value());
    if (!plan) {
        return;
    }
    const Word low = plan->covered_b2 / 13 + 1;
    const Word high = plan->covered_b2;
    RandomGenerator random(0x5EED0009u);
    const auto random_six_q = [&]() {
        while (true) {
            if (const std::optional<SixQPrime> found = six_q_prime(low + random.next_below(high - low + 1))) {
                return *found;
            }
        }
    };
    for (int repeat = 0; repeat < 3; ++repeat) {
        // Different j.
        const SixQPrime first = random_six_q();
        const std::vector<std::pair<Word, Word>> first_hits = hits(first.q, *plan);
        CHECK_EQUAL(first_hits.size(), std::size_t{1});
        if (first_hits.size() != 1) {
            return;
        }
        SixQPrime second = random_six_q();
        std::vector<std::pair<Word, Word>> second_hits = hits(second.q, *plan);
        while (second.q == first.q || second_hits.size() != 1 || second_hits[0].second == first_hits[0].second) {
            CHECK_EQUAL(second_hits.size(), std::size_t{1});
            second = random_six_q();
            second_hits = hits(second.q, *plan);
        }
        const Words n = reference_product({first.p}, {second.p});
        const Word expected = first_hits[0].second < second_hits[0].second ? first.p : second.p;
        const std::string label = std::to_string(first.p) + " * " + std::to_string(second.p);
        check_answer(label, n, detail::pollard_p_minus_1(n, b1, b2, detail::StageTwoKind::polynomial), Words{expected});

        // Same j and same sign: q2 = q1 + t d.
        std::optional<SixQPrime> later;
        for (Word q = first.q + plan->step; q <= high && !later; q += plan->step) {
            later = six_q_prime(q);
        }
        if (!later) {
            continue;
        }
        const std::vector<std::pair<Word, Word>> later_hits = hits(later->q, *plan);
        CHECK_EQUAL(later_hits.size(), std::size_t{1});
        if (later_hits.size() == 1) {
            CHECK_EQUAL(later_hits[0].second, first_hits[0].second);
            CHECK(later_hits[0].first > first_hits[0].first);
        }
        const Words same_j = reference_product({first.p}, {later->p});
        check_answer(label + " same j", same_j,
                     detail::pollard_p_minus_1(same_j, b1, b2, detail::StageTwoKind::polynomial), Words{first.p});
    }
}

/// The same arguments give the same answer, and the rows for 60 and 65
/// digits, with their p - 1 and p + 1 bounds, have plans at 5 words, so the
/// factor driver can run them with the full B2 of the table.
void check_polynomial_determinism_and_rows() {
    for (const std::size_t row : {std::size_t{8}, std::size_t{9}}) {
        const detail::EcmScheduleRow& schedule = detail::gmp_ecm_schedule[row];
        const std::string label = std::to_string(schedule.factor_digits) + " digits";
        CHECK_AT(label, detail::polynomial_stage_two_plan(schedule.b1, schedule.gmp_ecm_b2, 5).has_value());
        CHECK_AT(label, detail::polynomial_stage_two_plan(schedule.b1 * detail::gmp_ecm_p_minus_1_b1_multiplier,
                                                          schedule.gmp_ecm_b2, 5)
                            .has_value());
        CHECK_AT(label, detail::polynomial_stage_two_plan(schedule.b1 * detail::gmp_ecm_p_plus_1_b1_multiplier,
                                                          schedule.gmp_ecm_b2, 5)
                            .has_value());
    }
    if (!test_support::long_tier()) {
        return;
    }
    const Words n = reference_product({4000000007u}, large_prime);
    const std::optional<Words> first = detail::ecm(n, 20000, 400000000, 3, 6, detail::StageTwoKind::polynomial);
    const std::optional<Words> second = detail::ecm(n, 20000, 400000000, 3, 6, detail::StageTwoKind::polynomial);
    CHECK_EQUAL(decimal(first), decimal(second));
}

// ### Other Inputs ###

/// Prime inputs give no factor, zero words at the top change nothing, and
/// n = 15 on one word gives 5: with B1 = 10, the exponent 2^3 * 3^2 * 5 * 7
/// is a multiple of 4, the order of 3 modulo 5.
void check_other_inputs() {
    check_answer("large prime p - 1", large_prime, detail::pollard_p_minus_1(large_prime, 1000, 100000), std::nullopt);
    check_answer("large prime p + 1", large_prime, detail::williams_p_plus_1(large_prime, 1000, 100000, 3),
                 std::nullopt);
    check_answer("large prime ECM", large_prime, detail::ecm(large_prime, 1000, 100000, 3, 6), std::nullopt);
    check_answer("15", {15}, detail::pollard_p_minus_1({15}, 10, 10), Words{5});

    // 4621 is prime and 4620 = 2^2 * 3 * 5 * 7 * 11, so B1 = 20 finds it. The
    // order of 3 modulo 1000000007 has a prime factor far above 20.
    const Word smooth = 4621;
    const Word other = 1000000007;
    CHECK(test_support::is_prime_by_reference_test(smooth));
    CHECK(test_support::is_prime_by_reference_test(other));
    CHECK(predict_p_minus_1(smooth, 20, 20));
    CHECK(!predict_p_minus_1(other, 20, 20));
    const Words n = reference_product({smooth}, {other});
    check_answer("4621 * 1000000007", n, detail::pollard_p_minus_1(n, 20, 20), Words{smooth});
    Words padded = n;
    padded.push_back(0);
    padded.push_back(0);
    check_answer("with zero words at the top", n, detail::pollard_p_minus_1(padded, 20, 20), Words{smooth});
}

// ### Several Threads ###

#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED

/// Runs the three methods on four threads at once and compares each answer
/// with the same call made on this thread. ThreadSanitizer builds check the
/// same calls for data races.
void check_several_threads() {
    constexpr unsigned thread_count = 4;
    std::vector<Words> inputs;
    RandomGenerator random(0x5EED0006u);
    for (unsigned index = 0; index < thread_count; ++index) {
        inputs.push_back(reference_product({random_sweep_prime(random)}, large_prime));
    }
    const auto run_all = [](const Words& n) {
        std::vector<std::optional<Words>> answers;
        answers.push_back(detail::pollard_p_minus_1(n, 2000, 100000));
        answers.push_back(detail::williams_p_plus_1(n, 2000, 100000, 3));
        answers.push_back(detail::ecm(n, 500, 20000, 20, 6));
        answers.push_back(detail::pollard_p_minus_1(n, 2000, 100000, detail::StageTwoKind::polynomial));
        answers.push_back(detail::ecm(n, 2000, 100000, 2, 6, detail::StageTwoKind::polynomial));
        return answers;
    };
    std::vector<std::vector<std::optional<Words>>> results(thread_count);
    std::vector<std::thread> threads;
    for (unsigned index = 0; index < thread_count; ++index) {
        threads.emplace_back([&, index] { results[index] = run_all(inputs[index]); });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    for (unsigned index = 0; index < thread_count; ++index) {
        const std::vector<std::optional<Words>> expected = run_all(inputs[index]);
        for (std::size_t method = 0; method < expected.size(); ++method) {
            CHECK_EQUAL_AT(index, decimal(results[index][method]), decimal(expected[method]));
        }
    }
}

#endif // PRIME_CAPACITOR_TEST_THREADS_SUPPORTED

void run_tests() {
    check_large_prime();
    check_argument_rules();
    check_stage_two_step();
    check_schedule();
    check_exact_sweeps();
    check_small_bound_sweeps();
    check_built_p_minus_1();
    check_built_p_plus_1();
    check_found_at_once();
    check_p_minus_1_other_bases();
    check_curve_orders();
    check_curve_cases();
    check_curve_sweep();
    check_failed_inverses();
    check_polynomial_plan();
    check_polynomial_argument_rules();
    check_polynomial_built_cases();
    check_polynomial_sweeps();
    check_polynomial_found_at_once();
    check_polynomial_determinism_and_rows();
    check_other_inputs();
#if PRIME_CAPACITOR_TEST_THREADS_SUPPORTED
    check_several_threads();
#endif
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-factor-finding", argument_count, arguments, run_tests);
}
