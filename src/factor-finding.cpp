/*
This file is part of Prime Capacitor
factor-finding.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-01
Summary: Pollard's p - 1 method, Williams' p + 1 method, and the elliptic
         curve method, which each look for one factor of a large odd
         composite number. The arithmetic is Montgomery multiplication modulo
         the number. The second stage of each method is either the standard
         continuation with baby steps and giant steps or the polynomial
         second stage, which tests whole blocks of giant steps with
         polynomial arithmetic.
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

#include "factor-finding.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

#include "polynomial-arithmetic.hpp"
#include "prime-table.hpp"

namespace prime_capacitor::detail {
namespace {

// ### Configuration ###

/// The number of primes of the first stage between two checks of the
/// greatest common divisor. A check costs about as much as 40 to 140
/// multiplications modulo n, depending on the size of n, and these primes
/// cost tens of thousands, so the checks take well under 1 percent of the
/// time. A check that returns n repeats at most this many primes one at a
/// time.
constexpr std::size_t stage_one_primes_per_check = 4096;

/// The fewest and most primes of the second stage between two checks. The
/// count is 2 D within these limits, so that a chunk of primes spans a
/// bounded number of giant steps, which are kept in memory for the chunk.
/// Each prime costs about one multiplication, so at the fewest primes, used
/// when D is 30 or less, the checks take a noticeable share of the second
/// stage.
constexpr std::size_t stage_two_fewest_primes_per_check = 256;
constexpr std::size_t stage_two_most_primes_per_check = 8192;

/// The values of the polynomial second stage, or the differences of a walk
/// over the giant steps, between two checks when the product of all of them
/// gave n. Each value costs one multiplication modulo n, and a check costs
/// about as much as 40 to 140 of them, the same balance as the fewest primes
/// between two checks of the standard continuation.
constexpr std::size_t polynomial_values_per_check = 256;

/// The smallest step of the polynomial second stage and its number of baby
/// steps. The step doubles with each level, up to the highest level.
constexpr std::uint64_t polynomial_base_step = 2310;
constexpr std::uint64_t polynomial_base_block_size = 240;
constexpr std::uint64_t polynomial_highest_level = 8;

/// The extra coefficients of the memory estimate, beyond the product tree,
/// and the bytes that each coefficient takes beyond its 8 k bytes of data.
/// See polynomial_stage_two_plan in the header.
constexpr std::uint64_t polynomial_extra_coefficient_rows = 20;
constexpr std::uint64_t polynomial_bytes_per_coefficient_beyond_data = 40;

/// The candidates for the step D of the second stage, largest first. Each is
/// a product of the first primes, so that few numbers below D / 2 are
/// prime to it and the baby steps are few. Each prime factor of a candidate
/// is at most half of it, which stage_two_step relies on.
constexpr std::uint64_t stage_two_step_candidates[] = {30030, 2310, 210, 30, 6};

/// The starting values of the p + 1 method as fractions, numerator first.
/// The header explains the choice.
constexpr std::uint64_t p_plus_1_seeds[maximum_p_plus_1_seeds][2] = {
    {2, 7}, {6, 5}, {3, 1}, {4, 1}, {5, 1}, {6, 1}, {8, 1}, {9, 1}, {10, 1}, {11, 1}};

/// Suyama's parameter must stay below this, so that sigma^2 and the other
/// small numbers built from it are formed without overflow.
constexpr std::uint64_t sigma_limit = std::uint64_t{1} << 63;

// ### Small Helpers ###

bool is_one(const Words& value) noexcept {
    return value.size() == 1 && value[0] == 1;
}

/// A copy of value without zero words at its top.
Words normalized_copy(const Words& value) {
    std::size_t count = value.size();
    while (count > 0 && value[count - 1] == 0) {
        --count;
    }
    return Words(value.begin(), value.begin() + static_cast<std::ptrdiff_t>(count));
}

/// The largest power of the prime q that is at most bound, which is at least q.
std::uint64_t largest_power_up_to(std::uint64_t q, std::uint64_t bound) noexcept {
    std::uint64_t power = q;
    while (power <= bound / q) {
        power *= q;
    }
    return power;
}

/// Checks the rules on n that the header lists, and returns n without zero
/// words at its top.
Words checked_modulus(const Words& n) {
    Words modulus = normalized_copy(n);
    if (modulus.empty() || (modulus.size() == 1 && modulus[0] < 3) || (modulus[0] & 1u) == 0) {
        throw std::invalid_argument("Factor finding needs an odd number of 3 or more. "
                                    "Divide out every factor of 2 first.");
    }
    return modulus;
}

/// Checks the rules on the bounds that the header lists. The rule on a b2
/// at or above odd_prime_generator_limit depends on the second stage, so
/// choose_stage_two checks it.
void check_bounds(std::uint64_t b1, std::uint64_t b2) {
    if (b1 < 2) {
        throw std::invalid_argument("The first-stage bound B1 must be at least 2. Use a larger B1.");
    }
    if (b1 >= odd_prime_generator_limit) {
        throw std::invalid_argument("The bounds B1 and B2 must be below 1,099,540,988,100. "
                                    "Use smaller bounds.");
    }
    if (b2 > maximum_polynomial_stage_two_bound) {
        throw std::invalid_argument("The second-stage bound B2 must be at most 2^50, which is "
                                    "1,125,899,906,842,624. Use a smaller B2.");
    }
}

/// The second stage of a call: none when b2 <= b1, the polynomial second
/// stage when plan has a value, and the standard continuation otherwise.
struct StageTwoChoice {
    bool runs = false;
    std::optional<PolynomialStageTwoPlan> plan;
};

/// Chooses the second stage by the rules in the header, and throws
/// std::invalid_argument when the bounds need a second stage that kind or n
/// rules out. modulus_words is the size of n without zero words at the top.
StageTwoChoice choose_stage_two(std::uint64_t b1, std::uint64_t b2, std::size_t modulus_words, StageTwoKind kind) {
    StageTwoChoice choice;
    if (b2 <= b1) {
        return choice;
    }
    choice.runs = true;
    if (kind == StageTwoKind::automatic) {
        // From the limit of the sieve on, only the polynomial stage can run,
        // so the threshold, which only compares the speeds of the two
        // stages, does not apply there.
        const bool needs_polynomial = b2 >= odd_prime_generator_limit;
        std::optional<PolynomialStageTwoPlan> plan =
            polynomial_stage_two_plan(b1, b2, modulus_words, !needs_polynomial);
        if (plan && (needs_polynomial || plan->level >= polynomial_stage_two_minimum_level)) {
            choice.plan = plan;
        }
    } else if (kind == StageTwoKind::polynomial) {
        choice.plan = polynomial_stage_two_plan(b1, b2, modulus_words, false);
        if (!choice.plan) {
            throw std::invalid_argument("The polynomial second stage needs B1 of at least 1,155 and a number of at "
                                        "most about 8,700 bits. Use a larger B1 or the standard second stage.");
        }
    } else if (kind != StageTwoKind::standard_continuation) {
        throw std::invalid_argument("The kind of second stage is not one of the listed kinds. Pass automatic, "
                                    "standard_continuation, or polynomial.");
    }
    if (!choice.plan && b2 >= odd_prime_generator_limit) {
        throw std::invalid_argument("B2 at or above 1,099,540,988,100 needs the polynomial second stage, which "
                                    "needs B1 of at least 1,155 and a number of at most about 8,700 bits. Use a "
                                    "smaller B2.");
    }
    return choice;
}

// ### Arithmetic Modulo n ###

/// What a stage reports: still searching, a proper factor found, or failed
/// because every prime of n came out at once in a single step.
enum class Progress { searching, found, failed };

struct StageResult {
    Progress progress = Progress::searching;
    Words factor; // Set only when progress is found.
};

/// Classifies g, a greatest common divisor with n.
StageResult classify(Words g, const Words& n) {
    if (is_one(g)) {
        return {};
    }
    if (compare(g, n) == 0) {
        return {Progress::failed, {}};
    }
    return {Progress::found, std::move(g)};
}

/// Montgomery arithmetic modulo n on values of exactly k words, where k is
/// the number of words of n. Every value here is in Montgomery form. R is
/// prime to n, because n is odd, so the greatest common divisor of n with a
/// Montgomery form is the same as with the plain value.
class ModularContext {
public:
    explicit ModularContext(const Words& n) : n_(n), montgomery_(n.data(), n.size()) {
        two_ = montgomery_.one();
        add_modulo(montgomery_, two_.data(), two_.data(), two_.data());
    }

    std::size_t size() const noexcept { return n_.size(); }
    const Words& n() const noexcept { return n_; }
    const Words& one() const noexcept { return montgomery_.one(); }
    const Words& two() const noexcept { return two_; }
    const BigMontgomery& arithmetic() const noexcept { return montgomery_; }

    /// result = a * b. result may be the same vector as a or b.
    void multiply(const Words& a, const Words& b, Words& result) const noexcept {
        montgomery_.multiply(a.data(), b.data(), result.data());
    }

    /// result = a^2. result may be the same vector as a.
    void square(const Words& a, Words& result) const noexcept { montgomery_.square(a.data(), result.data()); }

    /// result = a + b. result may be the same vector as a or b.
    void add(const Words& a, const Words& b, Words& result) const noexcept {
        add_modulo(montgomery_, a.data(), b.data(), result.data());
    }

    /// result = a - b. result may be the same vector as a or b.
    void subtract(const Words& a, const Words& b, Words& result) const noexcept {
        subtract_modulo(montgomery_, a.data(), b.data(), result.data());
    }

    /// The Montgomery form of a small number.
    Words from_small(std::uint64_t value) const { return to_montgomery(montgomery_, Words{value}); }

    /// gcd(value, n), as a normalized number.
    Words gcd_with_n(const Words& value) const { return gcd(value, n_); }

    /// Sets inverse to the Montgomery form of 1 / value and returns true, or
    /// returns false and sets common to gcd(value, n) when value has no
    /// inverse, which makes common a factor of n or n itself.
    bool invert(const Words& value, Words& inverse, Words& common) const {
        const Words plain = from_montgomery(montgomery_, value.data());
        std::optional<Words> plain_inverse = inverse_modulo(plain, n_);
        if (!plain_inverse) {
            common = gcd(plain, n_);
            return false;
        }
        inverse = to_montgomery(montgomery_, *plain_inverse);
        return true;
    }

private:
    Words n_;
    BigMontgomery montgomery_;
    Words two_;
};

/// Replaces each value with its inverse, with one inversion for all of them:
/// the products of the values from the first one on are formed, the last one
/// is inverted, and the inverses are peeled off from the end. That costs three
/// multiplications for each value instead of an inversion each. When a value
/// has no inverse, the result holds the factor of n that it shares, or reports
/// failure when every value that has no inverse is 0 modulo n.
StageResult invert_all(const ModularContext& context, std::vector<Words>& values) {
    if (values.empty()) {
        return {};
    }
    const std::size_t k = context.size();
    std::vector<Words> prefix(values.size(), Words(k));
    prefix[0] = values[0];
    for (std::size_t i = 1; i < values.size(); ++i) {
        context.multiply(prefix[i - 1], values[i], prefix[i]);
    }
    Words inverse(k);
    Words common;
    if (!context.invert(prefix.back(), inverse, common)) {
        StageResult result = classify(common, context.n());
        if (result.progress == Progress::found) {
            return result;
        }
        // The product is 0 modulo n, so look at the values one at a time for
        // one that shares only part of n.
        for (const Words& value : values) {
            result = classify(context.gcd_with_n(value), context.n());
            if (result.progress == Progress::found) {
                return result;
            }
        }
        return {Progress::failed, {}};
    }
    Words single_inverse(k);
    for (std::size_t i = values.size(); i-- > 1;) {
        context.multiply(inverse, prefix[i - 1], single_inverse);
        context.multiply(inverse, values[i], inverse);
        values[i] = single_inverse;
    }
    values[0] = inverse;
    return {};
}

// ### Powers and Lucas Sequences ###

/// value = value^exponent, for an exponent of 1 or more, by squaring and
/// multiplying from the top bit down.
void raise_to_power(const ModularContext& context, Words& value, std::uint64_t exponent, Words& base) {
    base = value;
    for (unsigned bit = bit_length(exponent) - 1; bit-- > 0;) {
        context.square(value, value);
        if (((exponent >> bit) & 1u) != 0) {
            context.multiply(value, base, value);
        }
    }
}

/// The pair V_k(p), V_(k+1)(p) of the Lucas sequence with V_0 = 2, V_1 = p,
/// and V_(i+1) = p V_i - V_(i-1), for any k. If p = a + 1/a, then
/// V_k(p) = a^k + 1/a^k, so V_k(V_j(p)) = V_(jk)(p).
///
/// The ladder keeps V_i and V_(i+1) and uses V_(2i) = V_i^2 - 2 and
/// V_(2i+1) = V_i V_(i+1) - p, which costs two multiplications for each bit
/// of k.
std::pair<Words, Words> lucas_pair(const ModularContext& context, const Words& p, std::uint64_t k) {
    if (k == 0) {
        return {context.two(), p};
    }
    Words low = p;
    Words high(context.size());
    context.square(p, high);
    context.subtract(high, context.two(), high);
    for (unsigned bit = bit_length(k) - 1; bit-- > 0;) {
        if (((k >> bit) & 1u) != 0) {
            context.multiply(low, high, low);
            context.subtract(low, p, low);
            context.square(high, high);
            context.subtract(high, context.two(), high);
        } else {
            context.multiply(low, high, high);
            context.subtract(high, p, high);
            context.square(low, low);
            context.subtract(low, context.two(), low);
        }
    }
    return {std::move(low), std::move(high)};
}

// ### Points on Montgomery Curves ###

/// A point (X : Z) of a curve b y^2 = x^3 + A x^2 + x, without its y
/// coordinate. x = X / Z, and Z = 0 is the point at infinity, which is the
/// zero of the group. A point that is the zero modulo a prime p of n has Z
/// divisible by p, and keeps that through every later operation.
struct Point {
    Words x;
    Words z;
};

/// Doubling and differential addition on one curve, from Montgomery's paper
/// "Speeding the Pollard and elliptic curve methods of factorization"
/// (Mathematics of Computation 48, 1987), section 10.3.1.
class CurveArithmetic {
public:
    /// a24 is (A + 2) / 4 in Montgomery form.
    CurveArithmetic(const ModularContext& context, Words a24)
        : context_(context),
          a24_(std::move(a24)),
          sum_(context.size()),
          difference_(context.size()),
          first_(context.size()),
          second_(context.size()) {}

    /// result = 2 point. result may be the same object as point.
    /// Costs 2 squares and 3 multiplications.
    void double_point(const Point& point, Point& result) {
        context_.add(point.x, point.z, sum_);
        context_.square(sum_, sum_); // (X + Z)^2
        context_.subtract(point.x, point.z, difference_);
        context_.square(difference_, difference_); // (X - Z)^2
        context_.multiply(sum_, difference_, result.x);
        context_.subtract(sum_, difference_, first_); // 4 X Z
        context_.multiply(a24_, first_, second_);
        context_.add(second_, difference_, second_);
        context_.multiply(first_, second_, result.z);
    }

    /// result = p + q, where difference = p - q. result may be the same
    /// object as p or q but not as difference. Costs 2 squares and 4
    /// multiplications.
    void add_points(const Point& p, const Point& q, const Point& difference, Point& result) {
        context_.subtract(p.x, p.z, first_);
        context_.add(q.x, q.z, second_);
        context_.multiply(first_, second_, first_); // (Xp - Zp)(Xq + Zq)
        context_.add(p.x, p.z, sum_);
        context_.subtract(q.x, q.z, difference_);
        context_.multiply(sum_, difference_, second_); // (Xp + Zp)(Xq - Zq)
        context_.add(first_, second_, sum_);
        context_.subtract(first_, second_, difference_);
        context_.square(sum_, sum_);
        context_.square(difference_, difference_);
        context_.multiply(difference.z, sum_, result.x);
        context_.multiply(difference.x, difference_, result.z);
    }

    /// Sets low = k point and high = (k + 1) point, for k of 1 or more, by
    /// the Montgomery ladder: low and high always differ by point, so each
    /// bit of k costs one addition and one doubling.
    void ladder(const Point& point, std::uint64_t k, Point& low, Point& high) {
        const Point base = point;
        low = base;
        double_point(base, high);
        for (unsigned bit = bit_length(k) - 1; bit-- > 0;) {
            if (((k >> bit) & 1u) != 0) {
                add_points(high, low, base, low);
                double_point(high, high);
            } else {
                add_points(high, low, base, high);
                double_point(low, low);
            }
        }
    }

private:
    const ModularContext& context_;
    Words a24_;
    Words sum_;
    Words difference_;
    Words first_;
    Words second_;
};

// ### First Stage ###

// A method of the first stage provides:
//   State state() const and void restore(const State&), to save and go back;
//   void apply(std::uint64_t multiplier), which raises the group element to
//     that power, or multiplies the point by it;
//   const Words& test_value(), a value that is 0 modulo a prime p of n
//     exactly when the element has become the identity modulo p.

/// Applies every prime power up to b1 to the method's element. The prime
/// powers are multiplied together while the product fits in 64 bits, which
/// gives the same result as one prime power at a time, with fewer calls.
///
/// After each chunk of primes the greatest common divisor of the test value
/// with n is checked. If it is n, the chunk is repeated from the last good
/// check one prime at a time, with a check after each, so that the primes
/// of n whose orders finish at different primes come out apart.
template <typename Method>
StageResult run_stage_one(const ModularContext& context, Method& method, std::uint64_t b1) {
    auto checkpoint = method.state();
    OddPrimeGenerator generator(3, b1);
    std::vector<std::uint64_t> primes;
    bool first_chunk = true;
    while (true) {
        generator.next(primes, stage_one_primes_per_check);
        if (first_chunk) {
            primes.insert(primes.begin(), 2); // The generator lists odd primes only.
            first_chunk = false;
        }
        if (primes.empty()) {
            return {};
        }

        std::uint64_t product = 1;
        for (const std::uint64_t prime : primes) {
            const std::uint64_t power = largest_power_up_to(prime, b1);
            if (product > std::numeric_limits<std::uint64_t>::max() / power) {
                method.apply(product);
                product = 1;
            }
            product *= power;
        }
        if (product > 1) {
            method.apply(product);
        }
        StageResult result = classify(context.gcd_with_n(method.test_value()), context.n());
        if (result.progress == Progress::searching) {
            checkpoint = method.state();
            continue;
        }
        if (result.progress == Progress::found) {
            return result;
        }

        method.restore(checkpoint);
        for (const std::uint64_t prime : primes) {
            for (std::uint64_t power = prime;; power *= prime) {
                method.apply(prime);
                result = classify(context.gcd_with_n(method.test_value()), context.n());
                if (result.progress != Progress::searching) {
                    return result;
                }
                if (power > b1 / prime) {
                    break;
                }
            }
        }
        // The steps one at a time reach the same element as the whole chunk,
        // so the loop above always returns. This line is never reached.
        return {Progress::failed, {}};
    }
}

/// The first stage of the p - 1 method: the element is a power of a fixed
/// value modulo n.
class PowerMethod {
public:
    PowerMethod(const ModularContext& context, Words start)
        : context_(context), value_(std::move(start)), base_(context.size()), test_(context.size()) {}

    Words state() const { return value_; }
    void restore(const Words& saved) { value_ = saved; }
    void apply(std::uint64_t multiplier) { raise_to_power(context_, value_, multiplier, base_); }

    /// value - 1, which is 0 modulo p when value = 1 modulo p.
    const Words& test_value() {
        context_.subtract(value_, context_.one(), test_);
        return test_;
    }

    const Words& value() const noexcept { return value_; }

private:
    const ModularContext& context_;
    Words value_;
    Words base_;
    Words test_;
};

/// The first stage of the p + 1 method: the element is a + 1/a for a power a
/// of a fixed number in a field of p^2 elements, held as a Lucas value.
class LucasMethod {
public:
    LucasMethod(const ModularContext& context, Words start)
        : context_(context), value_(std::move(start)), test_(context.size()) {}

    Words state() const { return value_; }
    void restore(const Words& saved) { value_ = saved; }
    void apply(std::uint64_t multiplier) { value_ = lucas_pair(context_, value_, multiplier).first; }

    /// value - 2, which is 0 modulo p when a = 1 modulo p, since
    /// a + 1/a - 2 = (a - 1)^2 / a.
    const Words& test_value() {
        context_.subtract(value_, context_.two(), test_);
        return test_;
    }

    const Words& value() const noexcept { return value_; }

private:
    const ModularContext& context_;
    Words value_;
    Words test_;
};

/// The first stage of the elliptic curve method: the element is a point.
class CurveMethod {
public:
    CurveMethod(CurveArithmetic& curve, Point start) : curve_(curve), point_(std::move(start)), spare_(point_) {}

    Point state() const { return point_; }
    void restore(const Point& saved) { point_ = saved; }
    void apply(std::uint64_t multiplier) { curve_.ladder(point_, multiplier, point_, spare_); }

    /// Z, which is 0 modulo p when the point is the zero modulo p.
    const Words& test_value() const noexcept { return point_.z; }

    const Point& point() const noexcept { return point_; }

private:
    CurveArithmetic& curve_;
    Point point_;
    Point spare_; // Receives the unused (k + 1) point of each ladder.
};

// ### Second Stage ###

/// The baby steps of a second stage with step D: the odd j up to D / 2 that
/// are prime to D, and the position of each j in that list. For the steps of
/// the polynomial second stage, D / 2 is not prime to D, so the list is
/// exactly the set T of the header.
struct StageTwoPlan {
    std::uint64_t step = 2;
    std::vector<std::uint64_t> offsets;
    std::vector<std::size_t> offset_index; // Indexed by j; not_an_offset for other j.
};

constexpr std::size_t not_an_offset = std::numeric_limits<std::size_t>::max();

StageTwoPlan make_stage_two_plan_for_step(std::uint64_t step) {
    StageTwoPlan plan;
    plan.step = step;
    const std::uint64_t half = plan.step / 2;
    plan.offset_index.assign(static_cast<std::size_t>(half + 1), not_an_offset);
    for (std::uint64_t j = 1; j <= half; j += 2) {
        if (std::gcd(j, plan.step) == 1) {
            plan.offset_index[static_cast<std::size_t>(j)] = plan.offsets.size();
            plan.offsets.push_back(j);
        }
    }
    return plan;
}

StageTwoPlan make_stage_two_plan(std::uint64_t b1, std::uint64_t b2) {
    return make_stage_two_plan_for_step(stage_two_step(b1, b2));
}

/// The giant step index m of a prime q of the second stage, with q = m D +- j
/// and j at most D / 2.
std::uint64_t giant_index(std::uint64_t q, std::uint64_t step) noexcept {
    return (q + step / 2) / step;
}

/// Runs the second stage over the primes above b1 up to b2. babies holds the
/// value for each baby step j of the plan, and giants supplies the value for
/// each giant step m, both in the same form, so that giant m minus baby j is
/// 0 modulo p exactly when the element has order dividing m D - j or
/// m D + j modulo p. All the differences are multiplied together, and the
/// greatest common divisor with n is checked after each chunk of primes.
template <typename GiantSource>
StageResult run_stage_two(const ModularContext& context, const StageTwoPlan& plan, const std::vector<Words>& babies,
                          GiantSource& giants, std::uint64_t b1, std::uint64_t b2) {
    const std::size_t k = context.size();
    const std::uint64_t step = plan.step;
    const std::size_t primes_per_check = static_cast<std::size_t>(std::clamp<std::uint64_t>(
        2 * step, stage_two_fewest_primes_per_check, stage_two_most_primes_per_check));

    OddPrimeGenerator generator(b1 + 1, b2);
    std::vector<std::uint64_t> primes;
    std::vector<Words> giant_values;
    std::vector<std::uint8_t> offset_used(plan.offset_index.size(), 0);
    std::vector<std::uint64_t> used_offsets;
    Words accumulator = context.one();
    Words term(k);
    Words product(k);

    // Calls visit with the difference for each prime of the chunk, skipping
    // a j already used with the same m, since one difference covers both
    // m D - j and m D + j. Stops early when visit returns false.
    const auto for_each_difference = [&](auto&& visit) {
        const std::uint64_t first_m = giant_index(primes.front(), step);
        std::uint64_t current_m = 0; // Every giant index is 1 or more.
        for (const std::uint64_t prime : primes) {
            const std::uint64_t m = giant_index(prime, step);
            const std::uint64_t j = prime > m * step ? prime - m * step : m * step - prime;
            if (m != current_m) {
                for (const std::uint64_t used : used_offsets) {
                    offset_used[static_cast<std::size_t>(used)] = 0;
                }
                used_offsets.clear();
                current_m = m;
            }
            if (offset_used[static_cast<std::size_t>(j)] != 0) {
                continue;
            }
            offset_used[static_cast<std::size_t>(j)] = 1;
            used_offsets.push_back(j);
            context.subtract(giant_values[static_cast<std::size_t>(m - first_m)],
                             babies[plan.offset_index[static_cast<std::size_t>(j)]], term);
            if (!visit(term)) {
                return;
            }
        }
    };

    while (generator.next(primes, primes_per_check)) {
        StageResult result =
            giants.values(giant_index(primes.front(), step), giant_index(primes.back(), step), giant_values);
        if (result.progress != Progress::searching) {
            return result;
        }
        const Words saved = accumulator;
        for_each_difference([&](const Words& difference) {
            context.multiply(accumulator, difference, accumulator);
            return true;
        });
        result = classify(context.gcd_with_n(accumulator), context.n());
        if (result.progress == Progress::found) {
            return result;
        }
        if (result.progress == Progress::searching) {
            continue;
        }

        // The product is 0 modulo n. Repeat the chunk one difference at a
        // time, and leave out any difference that is 0 modulo n by itself.
        accumulator = saved;
        for_each_difference([&](const Words& difference) {
            context.multiply(accumulator, difference, product);
            result = classify(context.gcd_with_n(product), context.n());
            if (result.progress == Progress::searching) {
                accumulator = product;
                return true;
            }
            if (result.progress == Progress::found) {
                return false;
            }
            // accumulator is prime to n, so the difference holds the factor.
            result = classify(context.gcd_with_n(difference), context.n());
            return result.progress != Progress::found;
        });
        if (result.progress == Progress::found) {
            return result;
        }
    }
    return {};
}

/// Multiplies the values value_at(index) for index from 0 to count - 1 into
/// accumulator, checking the greatest common divisor with n after each group
/// of polynomial_values_per_check of them. A group whose check gives n is
/// repeated one value at a time from the last good check. A value whose
/// product with the accumulator gives n is 0 modulo n by itself, because the
/// accumulator is prime to n; on_zero(index) is then called and its result
/// returned when it found a factor, and the value is left out. Returns the
/// first proper factor, or a result that is still searching.
template <typename ValueAt, typename OnZero>
StageResult multiply_values_with_checks(const ModularContext& context, Words& accumulator, std::size_t count,
                                        ValueAt&& value_at, OnZero&& on_zero) {
    Words product(context.size());
    for (std::size_t start = 0; start < count; start += polynomial_values_per_check) {
        const std::size_t end = std::min(count, start + polynomial_values_per_check);
        const Words saved = accumulator;
        for (std::size_t index = start; index < end; ++index) {
            context.multiply(accumulator, value_at(index), accumulator);
        }
        StageResult result = classify(context.gcd_with_n(accumulator), context.n());
        if (result.progress == Progress::found) {
            return result;
        }
        if (result.progress == Progress::searching) {
            continue;
        }
        accumulator = saved;
        for (std::size_t index = start; index < end; ++index) {
            context.multiply(accumulator, value_at(index), product);
            result = classify(context.gcd_with_n(product), context.n());
            if (result.progress == Progress::found) {
                return result;
            }
            if (result.progress == Progress::searching) {
                accumulator = product;
                continue;
            }
            result = on_zero(index);
            if (result.progress == Progress::found) {
                return result;
            }
        }
    }
    return {};
}

/// The polynomial second stage of the header, on baby values x_j for each j
/// of T in increasing order (Montgomery forms) and giant values y_i from a
/// source that make_giants creates. A source has a method
/// values(first, last, out) that sets out to the giant values first to last
/// and reports a factor when it cannot form them, as LucasGiants and
/// CurveGiants do. Each value of H at x_j is the product of x_j - y_i over
/// every giant step of the plan.
template <typename MakeGiants>
StageResult run_polynomial_stage_two(const ModularContext& context, const PolynomialStageTwoPlan& plan,
                                     const std::vector<Words>& babies, MakeGiants&& make_giants) {
    if (plan.block_size != babies.size()) {
        throw InternalError("The baby steps of the polynomial second stage do not match its plan. This is a "
                            "defect in the library. Please report it.");
    }
    const std::size_t block_size = babies.size();
    const PolynomialRing ring(context.arithmetic(), block_size + 1);
    const ProductTree tree = product_tree(ring, babies);
    const Polynomial& f = tree.levels[0][0];
    const Polynomial f_reciprocal = reciprocal(ring, f);

    // H is the product of G - F over the blocks so far, modulo F. G and F
    // are both monic of degree dF, so G - F has degree below dF, and the
    // product of two such polynomials has degree at most 2 dF - 2, which
    // remainder() accepts.
    Polynomial h;
    {
        auto giants = make_giants();
        std::vector<Words> roots;
        for (std::uint64_t block = 0; block < plan.block_count; ++block) {
            const std::uint64_t first = plan.first_giant + block * plan.block_size;
            StageResult result = giants.values(first, first + plan.block_size - 1, roots);
            if (result.progress != Progress::searching) {
                return result;
            }
            Polynomial difference = polynomial_from_roots(ring, roots);
            roots.clear();
            difference.pop_back();
            for (std::size_t i = 0; i < block_size; ++i) {
                context.subtract(difference[i], f[i], difference[i]);
            }
            if (block == 0) {
                h = std::move(difference);
            } else {
                // The factors are freed before the remainder, to lower the
                // peak memory.
                const Polynomial product = ring.multiply(h, difference);
                difference = Polynomial();
                h = Polynomial();
                h = remainder(ring, product, f, f_reciprocal);
            }
        }
    }
    const std::vector<Words> values = evaluate_at_roots(ring, h, tree, f_reciprocal);

    Words product = context.one();
    for (const Words& value : values) {
        context.multiply(product, value, product);
    }
    const StageResult all = classify(context.gcd_with_n(product), context.n());
    if (all.progress != Progress::failed) {
        return all;
    }

    // Every prime of n came out at once. Look at the values in the order of
    // T, and when one value is 0 modulo n by itself, at the differences of
    // that baby step with each giant step in order.
    const auto walk_giants = [&](std::size_t baby_index) -> StageResult {
        const Words& baby = babies[baby_index];
        auto giants = make_giants();
        std::vector<Words> giant_values;
        Words accumulator = context.one();
        Words difference(context.size());
        for (std::uint64_t block = 0; block < plan.block_count; ++block) {
            const std::uint64_t first = plan.first_giant + block * plan.block_size;
            StageResult result = giants.values(first, first + plan.block_size - 1, giant_values);
            if (result.progress != Progress::searching) {
                return result;
            }
            result = multiply_values_with_checks(
                context, accumulator, giant_values.size(),
                [&](std::size_t index) -> const Words& {
                    context.subtract(baby, giant_values[index], difference);
                    return difference;
                },
                // A difference that is 0 modulo n by itself is left out.
                [](std::size_t) { return StageResult{}; });
            if (result.progress == Progress::found) {
                return result;
            }
        }
        return {};
    };
    Words accumulator = context.one();
    return multiply_values_with_checks(
        context, accumulator, values.size(), [&](std::size_t index) -> const Words& { return values[index]; },
        walk_giants);
}

/// The giant steps V_(m D)(p) of the p - 1 and p + 1 methods, from
/// V_((m+1) D) = V_D V_(m D) - V_((m-1) D).
class LucasGiants {
public:
    LucasGiants(const ModularContext& context, const Words& p, std::uint64_t step)
        : context_(context), step_value_(lucas_pair(context, p, step).first), next_(context.size()) {}

    /// Sets values to the giant steps first to last, in order. first must not
    /// be below the last value of the previous call.
    StageResult values(std::uint64_t first, std::uint64_t last, std::vector<Words>& values) {
        if (m_ == 0) {
            std::pair<Words, Words> start = lucas_pair(context_, step_value_, first - 1);
            previous_ = std::move(start.first);
            current_ = std::move(start.second);
            m_ = first;
        }
        while (m_ < first) {
            advance();
        }
        values.clear();
        values.push_back(current_);
        while (m_ < last) {
            advance();
            values.push_back(current_);
        }
        return {};
    }

private:
    void advance() {
        context_.multiply(current_, step_value_, next_);
        context_.subtract(next_, previous_, next_);
        std::swap(previous_, current_);
        std::swap(current_, next_);
        ++m_;
    }

    const ModularContext& context_;
    Words step_value_; // V_D(p).
    Words previous_;
    Words current_;
    Words next_;
    std::uint64_t m_ = 0; // The index of current_, or 0 before the first call.
};

/// The baby steps V_j(p) of the p - 1 and p + 1 methods, from
/// V_(j+2) = V_2 V_j - V_(j-2) and V_(-1) = V_1.
std::vector<Words> lucas_babies(const ModularContext& context, const StageTwoPlan& plan, const Words& p) {
    const std::size_t k = context.size();
    std::vector<Words> babies(plan.offsets.size(), Words(k));
    Words v2(k);
    context.square(p, v2);
    context.subtract(v2, context.two(), v2);
    Words previous = p; // V_(j-2), starting with V_(-1).
    Words current = p;  // V_j, starting with V_1.
    Words next(k);
    for (std::uint64_t j = 1; j <= plan.step / 2; j += 2) {
        const std::size_t index = plan.offset_index[static_cast<std::size_t>(j)];
        if (index != not_an_offset) {
            babies[index] = current;
        }
        context.multiply(current, v2, next);
        context.subtract(next, previous, next);
        std::swap(previous, current);
        std::swap(current, next);
    }
    return babies;
}

/// The second stage on a Lucas value p, for the p - 1 and p + 1 methods,
/// on the path that choice names.
StageResult lucas_stage_two(const ModularContext& context, const Words& p, std::uint64_t b1, std::uint64_t b2,
                            const StageTwoChoice& choice) {
    if (choice.plan) {
        const StageTwoPlan offsets = make_stage_two_plan_for_step(choice.plan->step);
        const std::vector<Words> babies = lucas_babies(context, offsets, p);
        return run_polynomial_stage_two(context, *choice.plan, babies,
                                        [&] { return LucasGiants(context, p, choice.plan->step); });
    }
    const StageTwoPlan plan = make_stage_two_plan(b1, b2);
    const std::vector<Words> babies = lucas_babies(context, plan, p);
    LucasGiants giants(context, p, plan.step);
    return run_stage_two(context, plan, babies, giants, b1, b2);
}

/// The giant steps m D Q of the elliptic curve method, returned as x
/// coordinates X / Z. Each chunk of points shares one inversion.
class CurveGiants {
public:
    CurveGiants(const ModularContext& context, CurveArithmetic& curve, const Point& point, std::uint64_t step)
        : context_(context), curve_(curve), step_point_(point), previous_(point), current_(point), next_(point) {
        Point unused = point;
        curve_.ladder(point, step, step_point_, unused);
    }

    /// Sets values to the x coordinates of the giant steps first to last,
    /// in order. first must not be below the last value of the previous call.
    StageResult values(std::uint64_t first, std::uint64_t last, std::vector<Words>& values) {
        if (m_ == 0) {
            if (first == 1) {
                current_ = step_point_;
            } else {
                curve_.ladder(step_point_, first - 1, previous_, current_);
            }
            m_ = first;
        }
        while (m_ < first) {
            advance();
        }
        values.clear();
        z_values_.clear();
        values.push_back(current_.x);
        z_values_.push_back(current_.z);
        while (m_ < last) {
            advance();
            values.push_back(current_.x);
            z_values_.push_back(current_.z);
        }
        StageResult result = invert_all(context_, z_values_);
        if (result.progress != Progress::searching) {
            return result;
        }
        for (std::size_t i = 0; i < values.size(); ++i) {
            context_.multiply(values[i], z_values_[i], values[i]);
        }
        return {};
    }

private:
    void advance() {
        if (m_ == 1) {
            curve_.double_point(current_, next_); // The point before D Q is the zero, so double instead.
        } else {
            curve_.add_points(current_, step_point_, previous_, next_);
        }
        std::swap(previous_, current_);
        std::swap(current_, next_);
        ++m_;
    }

    const ModularContext& context_;
    CurveArithmetic& curve_;
    Point step_point_; // D Q.
    Point previous_;
    Point current_;
    Point next_;
    std::vector<Words> z_values_;
    std::uint64_t m_ = 0; // The index of current_, or 0 before the first call.
};

/// Sets babies to the x coordinates of j Q for the offsets j of the plan, in
/// their order, from the point Q left by the first stage. The points j Q are
/// formed by (j + 2) Q = j Q + 2 Q, with difference (j - 2) Q, and turned
/// into x coordinates with one shared inversion.
StageResult curve_babies(const ModularContext& context, CurveArithmetic& curve, const Point& point,
                         const StageTwoPlan& plan, std::vector<Words>& babies) {
    babies.assign(plan.offsets.size(), Words());
    std::vector<Words> baby_z(plan.offsets.size());
    Point twice = point;
    curve.double_point(point, twice);
    Point previous = point; // (j - 2) Q, starting with -Q, which has the same x as Q.
    Point current = point;  // j Q.
    Point next = point;
    for (std::uint64_t j = 1; j <= plan.step / 2; j += 2) {
        const std::size_t index = plan.offset_index[static_cast<std::size_t>(j)];
        if (index != not_an_offset) {
            babies[index] = current.x;
            baby_z[index] = current.z;
        }
        if (j == 1) {
            curve.add_points(twice, current, point, next); // 3 Q = 2 Q + Q, with difference Q.
        } else {
            curve.add_points(current, twice, previous, next);
        }
        std::swap(previous, current);
        std::swap(current, next);
    }
    StageResult result = invert_all(context, baby_z);
    if (result.progress != Progress::searching) {
        return result;
    }
    for (std::size_t i = 0; i < babies.size(); ++i) {
        context.multiply(babies[i], baby_z[i], babies[i]);
    }
    return {};
}

/// The second stage of the elliptic curve method from the point Q left by
/// the first stage, on the path that choice names.
StageResult curve_stage_two(const ModularContext& context, CurveArithmetic& curve, const Point& point,
                            std::uint64_t b1, std::uint64_t b2, const StageTwoChoice& choice) {
    const StageTwoPlan plan =
        choice.plan ? make_stage_two_plan_for_step(choice.plan->step) : make_stage_two_plan(b1, b2);
    std::vector<Words> babies;
    StageResult result = curve_babies(context, curve, point, plan, babies);
    if (result.progress != Progress::searching) {
        return result;
    }
    if (choice.plan) {
        return run_polynomial_stage_two(context, *choice.plan, babies,
                                        [&] { return CurveGiants(context, curve, point, plan.step); });
    }
    CurveGiants giants(context, curve, point, plan.step);
    return run_stage_two(context, plan, babies, giants, b1, b2);
}

/// Turns a stage result into the value that the public functions return.
std::optional<Words> factor_of(StageResult result) {
    if (result.progress == Progress::found) {
        return std::move(result.factor);
    }
    return std::nullopt;
}

} // namespace

// ### Factor Finding ###

std::uint64_t stage_two_step(std::uint64_t b1, std::uint64_t b2) noexcept {
    if (b2 <= b1) {
        return 2;
    }
    const std::uint64_t range = b2 - b1;
    for (const std::uint64_t candidate : stage_two_step_candidates) {
        if (candidate / 2 <= b1 && candidate * candidate <= 10 * range) {
            return candidate;
        }
    }
    return 2;
}

std::optional<PolynomialStageTwoPlan> polynomial_stage_two_plan(std::uint64_t b1, std::uint64_t b2,
                                                                std::size_t modulus_words,
                                                                bool apply_threshold) noexcept {
    if (b2 <= b1 || b1 < polynomial_base_step / 2 || b2 > maximum_polynomial_stage_two_bound ||
        (apply_threshold && b2 - b1 < polynomial_stage_two_threshold(modulus_words))) {
        return std::nullopt;
    }
    // A modulus this large needs far more transform primes than the list has.
    if (static_cast<std::uint64_t>(modulus_words) > (std::uint64_t{1} << 24)) {
        return std::nullopt;
    }
    const std::uint64_t k = static_cast<std::uint64_t>(modulus_words);
    std::optional<PolynomialStageTwoPlan> kept;
    for (std::uint64_t level = 0; level <= polynomial_highest_level; ++level) {
        const std::uint64_t step = polynomial_base_step << level;
        const std::uint64_t block_size = polynomial_base_block_size << level;
        if (step / 2 > b1) {
            break;
        }
        const std::size_t primes =
            ntt_primes_needed(static_cast<std::size_t>(64 * k), static_cast<std::size_t>(block_size + 1));
        if (primes > maximum_ntt_primes) {
            break;
        }
        // ceil(log2 dF), and the smallest power of two of at least 2 dF + 1;
        // dF = 240 * 2^a is never a power of two.
        const std::uint64_t log_block_size = bit_length(block_size - 1);
        const std::uint64_t transform_length = std::uint64_t{1} << bit_length(2 * block_size);
        const std::uint64_t memory = (8 * k + polynomial_bytes_per_coefficient_beyond_data) * block_size *
                                         (log_block_size + polynomial_extra_coefficient_rows) +
                                     16 * static_cast<std::uint64_t>(primes) * transform_length;
        if (memory > polynomial_stage_two_memory_limit) {
            break;
        }
        const std::uint64_t first_giant = (b1 + 1 + step / 2) / step;
        const std::uint64_t last_needed = (b2 + step / 2) / step;
        const std::uint64_t blocks = (last_needed - first_giant + block_size) / block_size;
        const std::uint64_t last_giant = first_giant + blocks * block_size - 1;
        kept = PolynomialStageTwoPlan{level,
                                      step,
                                      block_size,
                                      first_giant,
                                      blocks,
                                      last_giant,
                                      last_giant * step + step / 2 - 1,
                                      static_cast<std::uint64_t>(primes),
                                      memory};
        if (blocks <= polynomial_stage_two_target_blocks) {
            break;
        }
    }
    return kept;
}

std::optional<Words> pollard_p_minus_1(const Words& n, std::uint64_t b1, std::uint64_t b2) {
    return pollard_p_minus_1(n, b1, b2, StageTwoKind::automatic);
}

std::optional<Words> pollard_p_minus_1(const Words& n, std::uint64_t b1, std::uint64_t b2, StageTwoKind kind) {
    const Words modulus = checked_modulus(n);
    check_bounds(b1, b2);
    const StageTwoChoice choice = choose_stage_two(b1, b2, modulus.size(), kind);
    const ModularContext context(modulus);

    PowerMethod method(context, context.from_small(3));
    StageResult result = run_stage_one(context, method, b1);
    if (result.progress != Progress::searching || !choice.runs) {
        return factor_of(std::move(result));
    }

    // The second stage works on V_k(x + 1/x) = x^k + 1/x^k, which lets one
    // difference cover both m D - j and m D + j.
    const Words& x = method.value();
    Words inverse(context.size());
    Words common;
    if (!context.invert(x, inverse, common)) {
        return factor_of(classify(std::move(common), context.n()));
    }
    Words p(context.size());
    context.add(x, inverse, p);
    return factor_of(lucas_stage_two(context, p, b1, b2, choice));
}

std::optional<Words> williams_p_plus_1(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned seeds) {
    return williams_p_plus_1(n, b1, b2, seeds, StageTwoKind::automatic);
}

std::optional<Words> williams_p_plus_1(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned seeds,
                                       StageTwoKind kind) {
    const Words modulus = checked_modulus(n);
    check_bounds(b1, b2);
    if (seeds < 1 || seeds > maximum_p_plus_1_seeds) {
        throw std::invalid_argument("The p + 1 method takes from 1 to 10 starting values. "
                                    "Use a count in that range.");
    }
    const StageTwoChoice choice = choose_stage_two(b1, b2, modulus.size(), kind);
    const ModularContext context(modulus);

    for (unsigned seed = 0; seed < seeds; ++seed) {
        Words start = context.from_small(p_plus_1_seeds[seed][0]);
        const std::uint64_t denominator = p_plus_1_seeds[seed][1];
        if (denominator != 1) {
            Words inverse(context.size());
            Words common;
            if (!context.invert(context.from_small(denominator), inverse, common)) {
                StageResult shared = classify(std::move(common), context.n());
                if (shared.progress == Progress::found) {
                    return std::move(shared.factor);
                }
                continue;
            }
            context.multiply(start, inverse, start);
        }

        LucasMethod method(context, std::move(start));
        StageResult result = run_stage_one(context, method, b1);
        if (result.progress == Progress::searching && choice.runs) {
            result = lucas_stage_two(context, method.value(), b1, b2, choice);
        }
        if (result.progress == Progress::found) {
            return std::move(result.factor);
        }
    }
    return std::nullopt;
}

std::optional<Words> ecm(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned curve_count,
                         std::uint64_t first_sigma) {
    return ecm(n, b1, b2, curve_count, first_sigma, StageTwoKind::automatic);
}

std::optional<Words> ecm(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned curve_count,
                         std::uint64_t first_sigma, StageTwoKind kind) {
    const Words modulus = checked_modulus(n);
    check_bounds(b1, b2);
    if (first_sigma < 6 || first_sigma >= sigma_limit - curve_count) {
        throw std::invalid_argument("Suyama's parameter sigma must be at least 6, and sigma plus the curve "
                                    "count must stay below 2^63. Use a sigma in that range.");
    }
    const StageTwoChoice choice = choose_stage_two(b1, b2, modulus.size(), kind);
    const ModularContext context(modulus);
    const std::size_t k = context.size();
    const Words five = context.from_small(5);
    const Words sixteen = context.from_small(16);

    for (unsigned curve_index = 0; curve_index < curve_count; ++curve_index) {
        // Suyama's parametrization: u = sigma^2 - 5, v = 4 sigma, starting
        // point (u^3 : v^3), and (A + 2) / 4 = (v - u)^3 (3u + v) / (16 u^3 v).
        const Words sigma = context.from_small(first_sigma + curve_index);
        Words u(k);
        context.square(sigma, u);
        context.subtract(u, five, u);
        Words v(k);
        context.add(sigma, sigma, v);
        context.add(v, v, v);

        Point start{Words(k), Words(k)};
        context.square(u, start.x);
        context.multiply(start.x, u, start.x);
        context.square(v, start.z);
        context.multiply(start.z, v, start.z);

        Words numerator(k);
        context.subtract(v, u, numerator);
        Words cube(k);
        context.square(numerator, cube);
        context.multiply(cube, numerator, numerator);
        Words three_u_plus_v(k);
        context.add(u, u, three_u_plus_v);
        context.add(three_u_plus_v, u, three_u_plus_v);
        context.add(three_u_plus_v, v, three_u_plus_v);
        context.multiply(numerator, three_u_plus_v, numerator);

        Words denominator(k);
        context.multiply(start.x, v, denominator);
        context.multiply(denominator, sixteen, denominator);
        Words inverse(k);
        Words common;
        if (!context.invert(denominator, inverse, common)) {
            // A failed inverse is a factor, unless it is n itself.
            StageResult shared = classify(std::move(common), context.n());
            if (shared.progress == Progress::found) {
                return std::move(shared.factor);
            }
            continue;
        }
        Words a24(k);
        context.multiply(numerator, inverse, a24);

        CurveArithmetic curve(context, std::move(a24));
        CurveMethod method(curve, std::move(start));
        StageResult result = run_stage_one(context, method, b1);
        if (result.progress == Progress::searching && choice.runs) {
            result = curve_stage_two(context, curve, method.point(), b1, b2, choice);
        }
        if (result.progress == Progress::found) {
            return std::move(result.factor);
        }
    }
    return std::nullopt;
}

} // namespace prime_capacitor::detail
