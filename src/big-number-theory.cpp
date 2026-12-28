/*
This file is part of Prime Capacitor
big-number-theory.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-27
Summary: Public number theory for large integers: the factoring driver that
         combines trial division, caller-supplied certified orders, the
         base-2 test, proofs, and the p - 1, p + 1, and elliptic curve
         searches; the public forms of those searches; Miller's method; and
         square roots and two squares modulo a large prime.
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
#include <atomic>
#include <exception>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

#include "big-factor.hpp"
#include "big-modular.hpp"
#include "big-number-arithmetic.hpp"
#include "big-primality.hpp"
#include "certified-order.hpp"
#include "factor-finding.hpp"
#include "prime-table.hpp"
#include "special-forms.hpp"
#include "thread-runner.hpp"

namespace prime_capacitor {
namespace {

using detail::Words;

static_assert(maximum_search_bound == detail::odd_prime_generator_limit,
              "PC_MAXIMUM_SEARCH_BOUND must match the limit of the prime sieve");
static_assert(PC_MAXIMUM_TRIAL_DIVISION_BOUND == maximum_factor_bound,
              "PC_MAXIMUM_TRIAL_DIVISION_BOUND must match maximum_factor_bound");
static_assert(maximum_search_digits == detail::gmp_ecm_schedule.back().factor_digits,
              "maximum_search_digits must be the last row of the curve table");
static_assert(PC_DEFAULT_TRIAL_DIVISION_BOUND >= 2 && PC_DEFAULT_TRIAL_DIVISION_BOUND <= maximum_factor_bound,
              "the default trial division bound must be in range");
static_assert(maximum_thread_count == 64, "update the thread count in the message of check_options");
static_assert(PC_DEFAULT_MAXIMUM_PROOF_BITS <= maximum_big_integer_bits,
              "the default proof size must be in range");

const BigInteger one{1};

/// How many factor sums the certified-order Fermat search tries on one part.
/// Each sum costs a square of a number half the size of the part and four
/// remainders by small numbers, and about one sum in 120 gets past those and
/// pays for a square root. The whole budget was measured at 0.39
/// milliseconds on a part of 8,192 bits, 2.3 at 32,768 and 18 at 131,072.
///
/// Every budget is spent, on every part that holds a proved order, because
/// the search is never hopeless. The sums reach from twice the square root
/// of the part up by the budget times the step, which catches every split
/// whose two factors differ by less than about twice the order times the
/// square root of the budget times the fourth root of the part. Even an
/// order of 2, which any caller can claim for any odd number, leaves that
/// reach at about the fourth root of the part. A larger order only widens
/// it.
constexpr std::uint64_t certified_fermat_steps = 128;

/// One part while factor works on it. A settled part has its final status.
/// power_checked is true once the part is known not to be a perfect power.
///
/// order_claims holds the positions, in options.certified_orders, of the
/// claims still worth checking against this part, in ascending order with no
/// repeats. It records which checks to run, never their results: every claim
/// is proved again from scratch against the part's own value before anything
/// is concluded from it, so a list that is too long only wastes a little time
/// and a list that is too short only misses an opportunity. Neither can
/// change an answer.
struct WorkingPart {
    BigInteger value;
    unsigned exponent;
    PartStatus status;
    bool settled;
    bool power_checked;
    std::vector<std::size_t> order_claims;

    /// What an earlier screen of this exact value found, when one ran. It
    /// saves the worker from running the strong test to base 2 a second time
    /// on the number the bounded factorization already tested. It is set on
    /// that one part and nowhere else: new_part leaves it empty, so a part
    /// that came from a split, from a perfect-power root, or from the shared
    /// factor of two others is a different number and gets its own test. A
    /// merge of two equal values keeps it, because the value is the same.
    std::optional<detail::CofactorScreen> screen;
};

WorkingPart new_part(BigInteger value, unsigned exponent, std::vector<std::size_t> order_claims = {}) {
    return WorkingPart{std::move(value), exponent, PartStatus::unknown, false, false, std::move(order_claims),
                       std::nullopt};
}

/// The claims of both parents, in ascending order with no repeats, for a
/// part that divides both of them.
std::vector<std::size_t> merged_claims(const std::vector<std::size_t>& first,
                                       const std::vector<std::size_t>& second) {
    std::vector<std::size_t> merged;
    merged.reserve(first.size() + second.size());
    std::set_union(first.begin(), first.end(), second.begin(), second.end(), std::back_inserter(merged));
    return merged;
}

void check_options(const FactorOptions& options) {
    if (options.trial_division_bound < 2 || options.trial_division_bound > maximum_factor_bound) {
        throw std::invalid_argument("The trial division bound is outside its range. Use a bound from 2 to "
                                    "16,777,216 (2^24).");
    }
    if (options.search_digits > maximum_search_digits) {
        throw std::invalid_argument("The search size is above 65 digits. Use a size from 0 to 65 digits.");
    }
    if (options.maximum_proof_bits > maximum_big_integer_bits) {
        throw std::invalid_argument("The largest proof size is above 131,072 bits. Use a size from 0 to "
                                    "131,072 bits.");
    }
    if (options.thread_count > maximum_thread_count) {
        throw std::invalid_argument("The thread count is above 64, the largest the library accepts. Use a count "
                                    "from 0 to 64, where 0 means one thread for each processor.");
    }
    if (options.certified_orders.size() > maximum_certified_orders) {
        throw std::invalid_argument("More than 8 certified orders were given, which is the most the library "
                                    "accepts. Pass a list of 0 to 8 certified orders.");
    }
    // A malformed claim is reported here, at the call, rather than ignored
    // while the search runs.
    for (const CertifiedOrder& claim : options.certified_orders) {
        detail::validate_certified_order(claim, options.thread_count);
    }
}

std::uint64_t below_search_bound(std::uint64_t bound) noexcept {
    return std::min(bound, detail::odd_prime_generator_limit - 1);
}

/// The second-stage bound that a search of n with first-stage bound b1 uses
/// for a table bound b2: b2 itself when the methods accept it, which is when
/// it is below odd_prime_generator_limit or the polynomial second stage has a
/// plan for it, and the largest bound below that limit otherwise. A part
/// that is searched has at most maximum_tested_cofactor_bits bits, which has
/// a plan for every B1 of the search, so the full B2 of the table is used.
std::uint64_t searchable_b2(std::uint64_t b1, std::uint64_t b2, const Words& n) noexcept {
    if (b2 < detail::odd_prime_generator_limit || detail::polynomial_stage_two_plan(b1, b2, n.size())) {
        return b2;
    }
    return below_search_bound(b2);
}

/// How many starting values the p - 1 step of the search may try. A second
/// one is reached only when the first raised its power to 1 modulo every
/// prime factor at once, which finds nothing, so the usual run costs exactly
/// what it did before. Three is enough: each one separates two primes with
/// probability at least one half; see pollard_p_minus_1.
constexpr unsigned search_p_minus_1_bases = 3;

/// How many curves of one row may run at the same time. Curves are
/// independent, so the only limits are the threads the caller allows and the
/// memory the second stages would hold at once. A polynomial second stage
/// plans for up to 256 MiB by itself, so without the second limit a batch
/// could hold several times that; with it, the batch keeps to one stage's
/// worth of planned memory however many threads there are. A standard
/// second stage, which is what the default 20-digit row uses, plans for no
/// such block and is bounded by the threads alone.
unsigned concurrent_curves(const Words& n, std::uint64_t b1, std::uint64_t b2, unsigned curve_count,
                           unsigned thread_count) {
    // threads_to_use is what turns all_processors (0) into one thread per
    // processor, and it is the same resolution the proofs use, so a caller
    // who asks for all of them gets all of them here too.
    unsigned concurrent = std::min<unsigned>(detail::threads_to_use(thread_count), curve_count);
    if (const std::optional<detail::PolynomialStageTwoPlan> plan =
            detail::polynomial_stage_two_plan(b1, b2, n.size())) {
        const std::uint64_t each = std::max<std::uint64_t>(plan->memory_bytes, 1);
        const std::uint64_t affordable = std::max<std::uint64_t>(detail::polynomial_stage_two_memory_limit / each, 1);
        concurrent = static_cast<unsigned>(std::min<std::uint64_t>(concurrent, affordable));
    }
    return std::max(concurrent, 1u);
}

/// Runs the curves of one row, several at a time, and returns the factor of
/// the smallest starting value that found one.
///
/// The answer does not depend on the thread count. Curves are taken in
/// batches of neighbouring starting values, every curve of a batch finishes
/// before the next batch starts, and the batch's answer is read off in order
/// of starting value. So the factor is the one the smallest starting value
/// gives, which is the factor one thread would have returned, and a batch is
/// entered only when every earlier starting value has already come back with
/// nothing. What the threads change is how long that takes.
///
/// The cost of the extra threads is the curves of the winning batch that
/// start after the winner: at most one batch of work beyond what one thread
/// would have done. A row of the schedule holds from 74 to tens of thousands
/// of curves, so that is a small share of a row that finds something and
/// none at all of a row that does not.
std::optional<Words> run_curve_row(const Words& n, std::uint64_t b1, std::uint64_t b2, std::uint64_t first_sigma,
                                   unsigned curve_count, unsigned thread_count) {
    const unsigned concurrent = concurrent_curves(n, b1, b2, curve_count, thread_count);
    if (concurrent <= 1) {
        return detail::ecm(n, b1, b2, curve_count, first_sigma);
    }
    std::vector<std::optional<Words>> found(concurrent);
    std::vector<std::exception_ptr> failures(concurrent);
    for (unsigned done = 0; done < curve_count; done += concurrent) {
        const unsigned batch = std::min(concurrent, curve_count - done);
        for (std::optional<Words>& slot : found) {
            slot.reset();
        }
        for (std::exception_ptr& failure : failures) {
            failure = nullptr;
        }
        // Workers take curves from a shared counter rather than owning one
        // each, so that a thread the system cannot start leaves its curves
        // to the others instead of dropping them. Each result goes to the
        // slot of its own starting value, so which thread ran it does not
        // matter.
        std::atomic<unsigned> next_curve{0};
        std::atomic<bool> stop{false};
        // A curve that throws is kept beside its own starting value rather
        // than thrown from here, because one thread stops at the first
        // starting value that either finds a factor or throws, and never
        // reaches the ones after it. Reading the batch in order below
        // reproduces that: an earlier value that found a factor wins over a
        // later one that threw, and the failure of the earliest value that
        // has one is the failure the caller sees.
        detail::run_on_threads(batch, stop, [&](unsigned /* worker */) {
            for (unsigned index = next_curve.fetch_add(1); index < batch; index = next_curve.fetch_add(1)) {
                try {
                    found[index] = detail::ecm(n, b1, b2, 1, first_sigma + done + index);
                } catch (...) {
                    failures[index] = std::current_exception();
                }
            }
        });
        for (unsigned worker = 0; worker < batch; ++worker) {
            if (found[worker]) {
                return found[worker];
            }
            if (failures[worker]) {
                std::rethrow_exception(failures[worker]);
            }
        }
    }
    return std::nullopt;
}

/// Looks for a factor of an odd composite part with no small prime factors,
/// following the advice in the GMP-ECM README for factors of digits digits:
/// p - 1 once with 10 B1, p + 1 three times with 5 B1, and then the curves of
/// each row of the table up to that size, smaller rows first. The curves use
/// sigma = 6, 7, 8, ... in order, so the search always gives the same answer.
/// The p - 1 step may try another starting value when one leaves nothing to
/// go on, which keeps the same answer for the same input. The curves of each
/// row run on thread_count threads, and the answer is the same whatever that
/// count is; see run_curve_row.
std::optional<Words> search_for_factor(const Words& n, unsigned digits, unsigned thread_count) {
    if (digits == 0) {
        return std::nullopt;
    }
    std::size_t last_row = 0;
    while (detail::gmp_ecm_schedule[last_row].factor_digits < digits) {
        ++last_row;
    }
    const detail::EcmScheduleRow& target = detail::gmp_ecm_schedule[last_row];
    const std::uint64_t minus_b1 = below_search_bound(target.b1 * detail::gmp_ecm_p_minus_1_b1_multiplier);
    if (std::optional<Words> found =
            detail::pollard_p_minus_1(n, minus_b1, searchable_b2(minus_b1, target.gmp_ecm_b2, n),
                                      detail::StageTwoKind::automatic, search_p_minus_1_bases)) {
        return found;
    }
    const std::uint64_t plus_b1 = below_search_bound(target.b1 * detail::gmp_ecm_p_plus_1_b1_multiplier);
    if (std::optional<Words> found = detail::williams_p_plus_1(
            n, plus_b1, searchable_b2(plus_b1, target.gmp_ecm_b2, n), detail::gmp_ecm_p_plus_1_runs)) {
        return found;
    }
    std::uint64_t sigma = 6;
    for (std::size_t row = 0; row <= last_row; ++row) {
        const detail::EcmScheduleRow& curves = detail::gmp_ecm_schedule[row];
        const std::uint64_t b2 = searchable_b2(curves.b1, curves.gmp_ecm_b2, n);
        if (std::optional<Words> found =
                run_curve_row(n, curves.b1, b2, sigma, curves.expected_curves, thread_count)) {
            return found;
        }
        sigma += curves.expected_curves;
    }
    return std::nullopt;
}

/// Splits parts that share a factor until no two parts do. Two equal parts
/// become one, with the exponents added. Two parts a and b with a common
/// factor g above 1 become g, a / g, and b / g. Each step lowers the product
/// of the values, so the loop ends.
void make_coprime(std::vector<WorkingPart>& parts) {
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t first = 0; first < parts.size() && !changed; ++first) {
            for (std::size_t second = first + 1; second < parts.size() && !changed; ++second) {
                WorkingPart& a = parts[first];
                WorkingPart& b = parts[second];
                if (a.value == b.value) {
                    a.exponent += b.exponent;
                    if (!a.settled && b.settled) {
                        a.status = b.status;
                        a.settled = true;
                    }
                    a.power_checked = a.power_checked || b.power_checked;
                    a.order_claims = merged_claims(a.order_claims, b.order_claims);
                    parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(second));
                    changed = true;
                    break;
                }
                const BigInteger common = gcd(a.value, b.value);
                if (common == one) {
                    continue;
                }
                // The shared factor divides both parts, so both parents'
                // checks are worth running on it. Each remainder divides one
                // parent only and keeps that parent's list.
                std::vector<WorkingPart> replacements;
                replacements.push_back(
                    new_part(common, a.exponent + b.exponent, merged_claims(a.order_claims, b.order_claims)));
                const BigInteger rest_of_a = a.value / common;
                const BigInteger rest_of_b = b.value / common;
                if (rest_of_a != one) {
                    replacements.push_back(new_part(rest_of_a, a.exponent, a.order_claims));
                }
                if (rest_of_b != one) {
                    replacements.push_back(new_part(rest_of_b, b.exponent, b.order_claims));
                }
                parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(second));
                parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(first));
                parts.insert(parts.end(), replacements.begin(), replacements.end());
                changed = true;
            }
        }
    }
}

/// value raised to exponent, by repeated squaring.
BigInteger raise(const BigInteger& value, unsigned exponent) {
    BigInteger result = one;
    BigInteger square = value;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result = result * square;
        }
        exponent >>= 1;
        if (exponent != 0) {
            square = square * square;
        }
    }
    return result;
}

void append_small_factors(std::vector<FactorPart>& out, const std::vector<PrimeFactor>& factors) {
    for (const PrimeFactor& factor : factors) {
        out.push_back(FactorPart{BigInteger(factor.prime), factor.exponent, PartStatus::prime});
    }
}

/// The strong probable-prime test of an odd n of at least 5 to one base. A
/// false answer proves n composite.
bool passes_strong_test(const BigInteger& n, std::uint64_t base) {
    const BigInteger n_minus_1 = n - 1;
    // n - 1 = d * 2^twos with d odd. n - 1 is not zero, so a word is nonzero.
    std::size_t twos = 0;
    for (const std::uint64_t word : n_minus_1.words()) {
        if (word != 0) {
            for (std::uint64_t rest = word; (rest & 1u) == 0; rest >>= 1) {
                ++twos;
            }
            break;
        }
        twos += 64;
    }
    BigInteger x = power_modulo(BigInteger(base), n_minus_1.shifted_right(twos), n);
    if (x == one || x == n_minus_1) {
        return true;
    }
    for (std::size_t step = 1; step < twos; ++step) {
        x = x * x % n;
        if (x == n_minus_1) {
            return true;
        }
        if (x == one) {
            return false;
        }
    }
    return false;
}

/// Settles one part, or replaces it with smaller parts. Returns the parts
/// that take its place; a settled part comes back alone with its status.
std::vector<WorkingPart> work_on(WorkingPart part, const FactorOptions& options) {
    // A part below 2^64 is factored completely, and its primes need no
    // further work.
    if (const std::optional<std::uint64_t> small = part.value.to_uint64()) {
        std::vector<WorkingPart> replacements;
        for (const PrimeFactor& factor : prime_capacitor::factor(*small)) {
            WorkingPart prime = new_part(BigInteger(factor.prime), factor.exponent * part.exponent);
            prime.status = PartStatus::prime;
            prime.settled = true;
            prime.power_checked = true;
            replacements.push_back(std::move(prime));
        }
        return replacements;
    }

    const std::size_t bits = part.value.bit_length();
    // The perfect-power check takes about 0.2 seconds at the full capacity,
    // so every part gets it.
    if (!part.power_checked) {
        part.power_checked = true;
        const detail::PerfectPower power = detail::perfect_power(part.value.words());
        if (power.exponent > 1) {
            part.value = BigInteger::from_words(power.root);
            part.exponent *= power.exponent;
            // The root is a different number from the one that was screened,
            // so what the screen says about that one no longer applies.
            part.screen.reset();
            return {std::move(part)};
        }
    }
    part.power_checked = true;

    // ### Certified Orders ###
    //
    // Every claim the caller supplied for this part is proved again here,
    // against this value, with arithmetic on this value alone. Nothing that
    // came from the parent is trusted. A claim that is false for the
    // value costs a few modular powers and is then set aside.
    //
    // This runs before the size gates below on purpose. A claim settles a
    // part from a handful of modular powers, so it works at sizes where the
    // probable-prime test and the proof are too slow to attempt.
    if (!part.order_claims.empty()) {
        // The least common multiple of the orders that were proved on this
        // value. Every prime factor of the value is 1 modulo each of them,
        // so every prime factor is 1 modulo this.
        BigInteger common_order = one;
        std::vector<std::size_t> still_worth_checking;
        still_worth_checking.reserve(part.order_claims.size());
        for (const std::size_t index : part.order_claims) {
            const CertifiedOrder& claim = options.certified_orders[index];
            const detail::OrderCheckResult checked = detail::check_certified_order(part.value, claim);
            if (checked.outcome == detail::OrderOutcome::split) {
                // The proposed factor is confirmed by division before it is
                // used, so the two parts always multiply back to this one.
                if (checked.split_factor <= one) {
                    throw InternalError("A certified order proposed a factor below 2. Please report this with "
                                        "the input.");
                }
                const BigInteger::DivisionResult divided = part.value.divide(checked.split_factor);
                if (!divided.remainder.is_zero() || divided.quotient <= one) {
                    throw InternalError("A certified order proposed a factor that does not divide the part. "
                                        "Please report this with the input.");
                }
                return {new_part(checked.split_factor, part.exponent, part.order_claims),
                        new_part(divided.quotient, part.exponent, part.order_claims)};
            }
            if (checked.outcome == detail::OrderOutcome::certified) {
                common_order = common_order / gcd(common_order, claim.order) * claim.order;
            }
            if (!checked.claim_is_dead) {
                still_worth_checking.push_back(index);
            }
        }
        part.order_claims = std::move(still_worth_checking);
        // Every prime factor is at least common_order + 1, so two of them
        // would make the value at least the square of that. Below the
        // square there is room for one prime factor only. The comparison is
        // written as a division rather than a square, because the square of
        // the largest order the options accept does not fit in a BigInteger.
        const BigInteger least_prime_factor = common_order + one;
        if (common_order > one && part.value / least_prime_factor < least_prime_factor) {
            part.status = PartStatus::prime;
            part.settled = true;
            return {std::move(part)};
        }

        // Above the square and below the cube of the order, one square root
        // settles the part either way. Three prime factors would not fit
        // below the cube, so a composite part is the product of exactly two
        // primes, and the pair is the root of one quadratic. See
        // decide_below_cube_bound for the derivation.
        if (common_order > one) {
            const detail::CubeBoundResult decided = detail::decide_below_cube_bound(part.value, common_order);
            if (decided.outcome == detail::CubeOutcome::prime) {
                part.status = PartStatus::prime;
                part.settled = true;
                return {std::move(part)};
            }
            if (decided.outcome == detail::CubeOutcome::split) {
                // Confirmed by division before it is used, as for a split
                // from a claim, so the parts always multiply back to this
                // one whatever the test did.
                if (decided.first_factor <= one) {
                    throw InternalError("The cube bound proposed a factor below 2. Please report this with the "
                                        "input.");
                }
                const BigInteger::DivisionResult divided = part.value.divide(decided.first_factor);
                if (!divided.remainder.is_zero() || divided.quotient != decided.second_factor
                    || decided.first_factor == decided.second_factor) {
                    // The two factors are never equal, because a perfect
                    // power was already written as one above, so a part of
                    // the shape p * p cannot reach this point.
                    throw InternalError("The cube bound proposed a pair of factors that does not multiply back to "
                                        "the part. Please report this with the input.");
                }
                // Both factors are prime, because below the cube of the
                // order the part has room for exactly two prime factors.
                WorkingPart first = new_part(decided.first_factor, part.exponent, part.order_claims);
                WorkingPart second = new_part(decided.second_factor, part.exponent, part.order_claims);
                first.status = PartStatus::prime;
                first.settled = true;
                first.power_checked = true;
                second.status = PartStatus::prime;
                second.settled = true;
                second.power_checked = true;
                return {std::move(first), std::move(second)};
            }

            // Above the cube there is no decision to be had, but the order
            // still says which factor sums are possible, and Fermat's method
            // walks exactly those. It finds a pair of factors only when they
            // lie close together, which is the case the elliptic curve
            // search is worst at, so the two complement each other. A few
            // sums are tried and no more; see fermat_split_with_order.
            if (const std::optional<BigInteger> found =
                    detail::fermat_split_with_order(part.value, common_order, certified_fermat_steps)) {
                if (*found <= one) {
                    throw InternalError("Fermat's method with a certified order gave a number below 2. Please "
                                        "report this with the input.");
                }
                const BigInteger::DivisionResult divided = part.value.divide(*found);
                if (!divided.remainder.is_zero() || divided.quotient <= one) {
                    throw InternalError("Fermat's method with a certified order gave a number that does not "
                                        "divide the part. Please report this with the input.");
                }
                return {new_part(*found, part.exponent, part.order_claims),
                        new_part(divided.quotient, part.exponent, part.order_claims)};
            }
        }
    }

    // A part above the screening limit can still have a shape with an exact
    // test of its own: the Lucas-Lehmer test for 2^p - 1, and Proth's theorem
    // for k * 2^m + 1. Each costs about one modular exponentiation, the same
    // order of work as the general base-2 screen, and the Mersenne reduction
    // is a shift and an add, so that test is the cheaper of the two. What
    // makes the caller's proof budget rather than the screening limit decide
    // whether they run is that they are exact where the screen is not. A part
    // of any other shape gets no answer here and falls through to the unknown
    // status below.
    if (bits > maximum_tested_cofactor_bits && bits <= options.maximum_proof_bits) {
        if (const std::optional<bool> special = detail::decide_special_form(part.value.words())) {
            part.status = *special ? PartStatus::prime : PartStatus::composite;
            part.settled = true;
            return {std::move(part)};
        }
    }

    if (bits > maximum_tested_cofactor_bits) {
        part.status = PartStatus::unknown;
        part.settled = true;
        return {std::move(part)};
    }
    // A failing test to base 2 sometimes exposes a divisor of the part at no
    // extra cost, because the sequence of squares it computes can reach 1
    // from a square root of 1 other than 1 and -1. Taking it splits the part
    // without any search, and both pieces go back through this worker.
    // The bounded factorization has already run this test on the cofactor it
    // handed over, with the same divisor sink, so its answer is reused
    // rather than paid for twice. Every other part is a number it never saw.
    Words screen_divisor;
    bool passes_base_2;
    if (part.screen && part.screen->base_2_ran) {
        passes_base_2 = part.screen->base_2_passed;
        screen_divisor = part.screen->base_2_divisor;
    } else {
        passes_base_2 = detail::passes_strong_test_to_base_2(part.value.words(), &screen_divisor);
    }
    if (passes_base_2) {
        if (bits > options.maximum_proof_bits) {
            // Every composite 2^p - 1 passes the test to base 2, so base 3
            // gets a chance to show such a part composite before it is left
            // unproven and unsearched.
            if (passes_strong_test(part.value, 3)) {
                part.status = PartStatus::unknown;
                part.settled = true;
                return {std::move(part)};
            }
        } else if (is_prime(part.value, Mode::standard, options.thread_count)) {
            part.status = PartStatus::prime;
            part.settled = true;
            return {std::move(part)};
        }
    }

    if (!screen_divisor.empty()) {
        BigInteger divisor = BigInteger::from_words(screen_divisor);
        BigInteger rest = part.value / divisor;
        return {new_part(std::move(divisor), part.exponent), new_part(std::move(rest), part.exponent)};
    }

    const std::optional<Words> found =
        search_for_factor(part.value.words(), options.search_digits, options.thread_count);
    if (!found) {
        part.status = PartStatus::composite;
        part.settled = true;
        return {std::move(part)};
    }
    BigInteger factor_found = BigInteger::from_words(*found);
    BigInteger rest = part.value / factor_found;
    return {new_part(std::move(factor_found), part.exponent, part.order_claims),
            new_part(std::move(rest), part.exponent, part.order_claims)};
}

[[noreturn]] void report_product_mismatch() {
    throw InternalError("The parts found do not multiply back to the number. Please report this with the input.");
}

void require_prime(const BigInteger& p) {
    if (p.bit_length() > maximum_big_integer_bits) {
        throw std::length_error("The modulus has more than 131,072 bits, the largest that is_prime accepts. Use "
                                "a smaller prime.");
    }
    if (!is_prime(p)) {
        throw std::invalid_argument("The modulus is not prime. Pass a prime modulus.");
    }
}

std::optional<BigInteger> to_optional_big(std::optional<Words> found) {
    if (!found) {
        return std::nullopt;
    }
    return BigInteger::from_words(std::move(*found));
}

} // namespace

// ### Factoring Large Numbers ###

std::vector<FactorPart> factor(const BigInteger& n, const FactorOptions& options) {
    check_options(options);
    if (n.is_zero()) {
        throw std::invalid_argument("0 has no prime factorization, because every prime divides it. Pass a number "
                                    "of at least 1.");
    }

    std::vector<FactorPart> result;
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        append_small_factors(result, prime_capacitor::factor(*small));
        return result;
    }

    detail::CofactorScreen screen;
    const BoundedFactorization bounded =
        detail::factor_with_bound_screened(n, options.trial_division_bound, &screen);
    append_small_factors(result, bounded.factors);

    // The large parts all divide the cofactor, which has no prime up to the
    // bound, so they never share a factor with the small primes above.
    std::vector<WorkingPart> parts;
    if (bounded.cofactor != one) {
        // The starting part carries every claim. Each one is proved against
        // the cofactor itself before it is used, and again against every
        // part that comes out of a split.
        std::vector<std::size_t> all_claims(options.certified_orders.size());
        for (std::size_t index = 0; index < all_claims.size(); ++index) {
            all_claims[index] = index;
        }
        WorkingPart first = new_part(bounded.cofactor, 1, std::move(all_claims));
        // The screen describes the cofactor and nothing else, so it travels
        // only on this part.
        first.screen = screen;
        parts.push_back(std::move(first));
    }
    for (;;) {
        const auto unsettled =
            std::find_if(parts.begin(), parts.end(), [](const WorkingPart& part) { return !part.settled; });
        if (unsettled == parts.end()) {
            break;
        }
        WorkingPart part = std::move(*unsettled);
        parts.erase(unsettled);
        std::vector<WorkingPart> replacements = work_on(std::move(part), options);
        parts.insert(parts.end(), std::make_move_iterator(replacements.begin()),
                     std::make_move_iterator(replacements.end()));
        make_coprime(parts);
    }

    BigInteger product = one;
    for (const WorkingPart& part : parts) {
        product = product * raise(part.value, part.exponent);
    }
    if (product != bounded.cofactor) {
        report_product_mismatch();
    }

    for (WorkingPart& part : parts) {
        result.push_back(FactorPart{std::move(part.value), part.exponent, part.status});
    }
    std::sort(result.begin(), result.end(),
              [](const FactorPart& a, const FactorPart& b) { return a.value < b.value; });
    return result;
}

std::vector<FactorPart> factor(const BigInteger& n) {
    return factor(n, FactorOptions{});
}

// ### Finding One Factor ###

std::optional<BigInteger> find_factor_p_minus_1(const BigInteger& n, std::uint64_t b1, std::uint64_t b2) {
    return find_factor_p_minus_1(n, b1, b2, 1);
}

std::optional<BigInteger> find_factor_p_minus_1(const BigInteger& n, std::uint64_t b1, std::uint64_t b2,
                                                unsigned bases) {
    // The public methods keep b2 below maximum_search_bound, as their header
    // states, although the internal methods accept larger bounds.
    if (b2 >= maximum_search_bound) {
        throw std::invalid_argument("The bounds B1 and B2 must be below 1,099,540,988,100. Use smaller bounds.");
    }
    return to_optional_big(detail::pollard_p_minus_1(n.words(), b1, b2, detail::StageTwoKind::automatic, bases));
}

std::optional<BigInteger> find_factor_p_plus_1(const BigInteger& n, std::uint64_t b1, std::uint64_t b2,
                                               unsigned seeds) {
    if (b2 >= maximum_search_bound) {
        throw std::invalid_argument("The bounds B1 and B2 must be below 1,099,540,988,100. Use smaller bounds.");
    }
    return to_optional_big(detail::williams_p_plus_1(n.words(), b1, b2, seeds));
}

std::optional<BigInteger> find_factor_ecm(const BigInteger& n, std::uint64_t b1, std::uint64_t b2,
                                          unsigned curve_count, std::uint64_t first_sigma) {
    if (b2 >= maximum_search_bound) {
        throw std::invalid_argument("The bounds B1 and B2 must be below 1,099,540,988,100. Use smaller bounds.");
    }
    return to_optional_big(detail::ecm(n.words(), b1, b2, curve_count, first_sigma));
}

std::vector<FactorPart> factor_from_lambda_multiple(const BigInteger& n, const BigInteger& m) {
    const std::vector<Words> prime_powers = detail::split_with_lambda_multiple(n.words(), m.words());
    std::vector<FactorPart> result;
    result.reserve(prime_powers.size());
    for (const Words& prime_power : prime_powers) {
        const detail::PerfectPower power = detail::perfect_power(prime_power);
        result.push_back(FactorPart{BigInteger::from_words(power.root), power.exponent, PartStatus::prime});
    }
    std::sort(result.begin(), result.end(),
              [](const FactorPart& a, const FactorPart& b) { return a.value < b.value; });

    // Miller's method tests m only on the parts it has to split, so a wrong m
    // can pass, for example when n is below 2^64 or a power of 2. With the
    // factorization known, lambda(n) is exact: the least common multiple of
    // (p - 1) * p^(k - 1) over the odd prime powers p^k, and of 1, 2, or
    // 2^(k - 2) for 2, 4, or 2^k with k of at least 3.
    BigInteger lambda = one;
    for (const FactorPart& part : result) {
        BigInteger part_lambda;
        if (part.value == BigInteger(2)) {
            part_lambda = part.exponent < 3 ? BigInteger(part.exponent == 1 ? 1 : 2)
                                            : BigInteger::power_of_two(part.exponent - 2);
        } else {
            part_lambda = part.value - 1;
            for (unsigned step = 1; step < part.exponent; ++step) {
                part_lambda = part_lambda * part.value;
            }
        }
        lambda = lambda / gcd(lambda, part_lambda) * part_lambda;
    }
    if (!(m % lambda).is_zero()) {
        throw std::invalid_argument("m is not a multiple of lambda(n), so it cannot come from this n. Check that m "
                                    "was computed for the same n, for example as e * d - 1 from one pair of public "
                                    "and private exponents.");
    }
    return result;
}

// ### Helpers Modulo A Large Prime ###

std::optional<BigInteger> sqrt_mod_prime(const BigInteger& a, const BigInteger& p) {
    require_prime(p);
    return to_optional_big(detail::square_root_modulo_prime(a.words(), p.words()));
}

std::optional<std::pair<BigInteger, BigInteger>> two_squares_of_prime(const BigInteger& p) {
    require_prime(p);
    if (p == BigInteger(2)) {
        return std::make_pair(one, one);
    }
    if ((p.words()[0] & 3u) == 3u) {
        return std::nullopt;
    }
    std::pair<Words, Words> squares = detail::two_squares_of_prime(p.words());
    return std::make_pair(BigInteger::from_words(std::move(squares.first)),
                          BigInteger::from_words(std::move(squares.second)));
}

} // namespace prime_capacitor
