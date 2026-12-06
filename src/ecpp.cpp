/*
This file is part of Prime Capacitor
ecpp.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Elliptic curve primality proving (ECPP) by the method of Atkin and
         Morain. The down-run finds a chain n = N_0 > N_1 > ... of numbers,
         each a large prime factor of the number of points of a curve with
         complex multiplication modulo the one before it, and backtracks when
         a number cannot continue the chain. The up-run then builds each curve
         from a class polynomial and finds a point whose multiples prove the
         step, on several threads, and checks each step with exact affine
         arithmetic before it is kept.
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

#include "ecpp.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#if defined(PRIME_CAPACITOR_THREADS)
#  include <atomic>
#  include <system_error>
#  include <thread>
#endif

#include "prime-capacitor/prime-capacitor.hpp"

#include "big-factor.hpp"
#include "big-modular.hpp"
#include "big-number-arithmetic.hpp"
#include "big-primality.hpp"
#include "class-polynomials.hpp"
#include "modular-context.hpp"
#include "polynomial-roots.hpp"
#include "quadratic-forms.hpp"
#include "weierstrass-curve.hpp"

namespace prime_capacitor::detail {
namespace {

// ### Configuration ###

/// Primes up to this bound are divided out of each candidate curve order;
/// what is left is the candidate q of the next step.
constexpr std::uint64_t small_prime_bound = std::uint64_t{1} << 20;

/// The down-run prefers a q with at least this many bits fewer than its n,
/// which keeps the chain short. A q that gains fewer bits is tried only after
/// every discriminant of the table, as a fallback; it still gains at least one
/// bit, because m >= 2q and m <= n + 1 + 2 sqrt(n).
constexpr std::size_t minimum_bits_gained = 8;

/// The down-run gives up with unknown after going back this many times. A
/// number that has no usable discriminant costs a pass over the whole table,
/// so the limit keeps the time near a small multiple of one pass.
constexpr std::uint64_t maximum_backtracks = 16;

/// A step of the up-run fails for a prime number only when its seeded
/// choices are unlucky, which is rare. A number after n whose steps fail
/// this many times is treated like a number that a step showed composite:
/// the prover gives it up, and the number before it tries its next curve
/// order. Searching the same number again keeps its cached square roots, so
/// it is tried first.
constexpr unsigned maximum_up_run_failures_per_level = 2;

/// Bases of the strong test that n must pass before the down-run, beyond the
/// base 2 that the caller tested. A composite n that passes base 2 almost
/// always fails one of them, which gives a verified witness at once.
constexpr std::uint64_t extra_witness_bases[] = {3, 5, 7};

/// Limits of the up-run for one step: the shifts tried while splitting the
/// class polynomial, the x values tried for each curve, and the points with
/// a value of x tried for each curve.
constexpr unsigned maximum_root_attempts = 64;
constexpr unsigned maximum_x_attempts = 64;
constexpr unsigned maximum_point_attempts = 8;

const PrimeProductTree& small_prime_tree() {
    static const PrimeProductTree tree(small_prime_bound);
    return tree;
}

// ### Small Helpers ###

/// The SplitMix64 generator of S. Vigna: a 64-bit state advanced by a
/// constant and mixed. It gives the seeded sequences of the up-run, so the
/// same seed gives the same certificate on every platform.
std::uint64_t mix(std::uint64_t value) noexcept {
    value += 0x9e3779b97f4a7c15u;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9u;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebu;
    return value ^ (value >> 31);
}

/// A sequence of 64-bit values from a seed and a stream number.
class SeededSequence {
public:
    SeededSequence(std::uint64_t seed, std::uint64_t stream) noexcept : state_(mix(seed ^ mix(stream))) {}
    std::uint64_t next() noexcept {
        state_ = mix(state_);
        return state_;
    }

private:
    std::uint64_t state_;
};

Words words_of(std::uint64_t value) {
    return value == 0 ? Words() : Words{value};
}

std::size_t bits_of(const Words& value) noexcept {
    return bit_length_of_words(value.data(), value.size());
}

/// The work units of one modular exponentiation with an exponent as long as
/// the modulus.
std::uint64_t exponentiation_work(const Words& n) noexcept {
    const std::uint64_t k = n.size();
    return static_cast<std::uint64_t>(bits_of(n)) * k * k;
}

/// The strong probable-prime test of the odd n >= 5 to a base from 2 to
/// n - 2. A false answer proves n composite.
bool passes_strong_test(const Words& n, std::uint64_t base) {
    const Words n_minus_one = subtract(n, Words{1});
    std::size_t twos = 0;
    while (((n_minus_one[twos / 64] >> (twos % 64)) & 1u) == 0) {
        ++twos;
    }
    Words value = power_modulo(Words{base}, shift_right(n_minus_one, twos), n);
    if ((value.size() == 1 && value[0] == 1) || compare(value, n_minus_one) == 0) {
        return true;
    }
    for (std::size_t round = 1; round < twos; ++round) {
        value = divide(square(value), n).remainder;
        if (compare(value, n_minus_one) == 0) {
            return true;
        }
    }
    return false;
}

/// True when the Words value is below 2^64.
bool fits_in_64_bits(const Words& value) noexcept {
    return value.size() <= 1;
}

std::uint64_t to_64_bits(const Words& value) noexcept {
    return value.empty() ? 0 : value[0];
}

/// True when q is far enough above n^(1/4) for the theorem of the step:
/// q > (n^(1/4) + 1)^2, tested with integers only as (q - 1)^2 > n and
/// ((q - 1)^2 - n)^2 > 16 n q, the same test that the checker makes.
bool is_large_enough(const Words& q, const Words& n) {
    if (bits_of(q) < 2) {
        return false;
    }
    const Words q_minus_one_squared = square(subtract(q, Words{1}));
    if (compare(q_minus_one_squared, n) <= 0) {
        return false;
    }
    const Words excess = subtract(q_minus_one_squared, n);
    const Words left = square(excess);
    const Words right = shift_left(multiply(n, q), 4);
    return compare(left, right) > 0;
}

// ### The Down-Run ###

/// A curve order whose q gained fewer than minimum_bits_gained bits, kept
/// for when no other order of the level works.
struct Fallback {
    std::size_t entry = 0;
    Words m;
    Words q;
};

/// One number of the chain, with the state of its search for a usable
/// discriminant and curve order.
struct Level {
    explicit Level(Words value) : n(std::move(value)), roots(n) {}

    Words n;
    DiscriminantRoots roots;
    /// The Kronecker symbols (q* / n) computed so far.
    std::map<std::int64_t, int> symbols;
    /// The next entry of the class polynomial table to try.
    std::size_t next_entry = 0;
    /// The curve orders of the current discriminant not yet tried.
    std::vector<Words> candidates;
    std::size_t next_candidate = 0;
    std::size_t candidate_entry = 0;
    std::vector<Fallback> fallbacks;
    std::size_t next_fallback = 0;
    /// True once a strong test to base 3 has passed, after a failed square
    /// root suggested that n might be composite.
    bool passed_extra_test = false;
    /// The number of times a step of the up-run failed for this number.
    unsigned up_run_failures = 0;
    /// The step chosen at this level: the table entry, the curve order and q.
    std::size_t chosen_entry = 0;
    Words chosen_m;
    Words chosen_q;
};

/// What the search at one level found.
enum class SearchOutcome { found, exhausted, composite, out_of_work };

class DownRun {
public:
    DownRun(const EcppTestHooks* hooks, EcppStatistics& statistics, std::uint64_t budget)
        : hooks_(hooks), statistics_(statistics), budget_(budget) {}

    /// Searches the level for the next usable curve order. On found, the
    /// level's chosen fields are set. composite means that a strong test
    /// proved the number of the level composite.
    SearchOutcome search(Level& level, std::size_t step_index);

private:
    bool charge(std::uint64_t work) noexcept {
        statistics_.work += work;
        return statistics_.work <= budget_;
    }

    /// True when every prime discriminant of D has Kronecker symbol 1
    /// modulo n. For a prime n this is needed for 4n = u^2 + |D| v^2 to have
    /// a solution, because n then splits in the genus field of D.
    bool genus_characters_allow(Level& level, std::uint64_t discriminant);

    /// The candidate curve orders n + 1 - t for the traces t of the curves
    /// with complex multiplication by the discriminant: +-u, and also +-2v
    /// for D = -4 and +-(u + 3v)/2, +-(u - 3v)/2 for D = -3 (Atkin and
    /// Morain, section 8.6.2).
    static std::vector<Words> curve_orders(const Words& n, std::uint64_t discriminant, const Words& u,
                                           const Words& v);

    /// How the cofactor q of the curve order m fits the rules of a step:
    /// q < n, m >= 2q and q > (n^(1/4) + 1)^2 make it usable, and a gain of
    /// fewer than minimum_bits_gained bits makes it a fallback.
    enum class Size { unusable, small_gain, usable };
    static Size classify_size(const Level& level, const Words& m, const Words& q);

    /// True when q passes the strong test to base 2 (or is prime, below
    /// 2^64) and the test hooks do not reject it.
    bool passes_tests(const Words& q, std::size_t step_index);

    const EcppTestHooks* hooks_;
    EcppStatistics& statistics_;
    std::uint64_t budget_;
};

bool DownRun::genus_characters_allow(Level& level, std::uint64_t discriminant) {
    for (const std::int64_t prime_discriminant : prime_discriminants(discriminant)) {
        auto found = level.symbols.find(prime_discriminant);
        if (found == level.symbols.end()) {
            found = level.symbols.emplace(prime_discriminant, kronecker_symbol(prime_discriminant, level.n)).first;
        }
        if (found->second != 1) {
            return false;
        }
    }
    return true;
}

std::vector<Words> DownRun::curve_orders(const Words& n, std::uint64_t discriminant, const Words& u,
                                         const Words& v) {
    std::vector<Words> traces{u};
    if (discriminant == 4) {
        traces.push_back(shift_left(v, 1));
    } else if (discriminant == 3) {
        const Words three_v = multiply(v, Words{3});
        traces.push_back(shift_right(add(u, three_v), 1));
        // |u - 3v| / 2; the sign does not matter, because both signs of each
        // trace are listed.
        const Words difference = compare(u, three_v) >= 0 ? subtract(u, three_v) : subtract(three_v, u);
        traces.push_back(shift_right(difference, 1));
    }
    const Words n_plus_one = add(n, Words{1});
    std::vector<Words> orders;
    for (const Words& trace : traces) {
        if (trace.empty()) {
            orders.push_back(n_plus_one);
            continue;
        }
        orders.push_back(subtract(n_plus_one, trace));
        orders.push_back(add(n_plus_one, trace));
    }
    return orders;
}

DownRun::Size DownRun::classify_size(const Level& level, const Words& m, const Words& q) {
    const Words& n = level.n;
    if (q.empty() || compare(q, n) >= 0 || compare(shift_left(q, 1), m) > 0 || !is_large_enough(q, n)) {
        return Size::unusable;
    }
    return bits_of(q) + minimum_bits_gained > bits_of(n) ? Size::small_gain : Size::usable;
}

bool DownRun::passes_tests(const Words& q, std::size_t step_index) {
    if (fits_in_64_bits(q)) {
        // The fixed-base test is exact below 2^64.
        if (!prime_capacitor::is_prime(to_64_bits(q))) {
            return false;
        }
    } else {
        ++statistics_.strong_tests;
        static_cast<void>(charge(exponentiation_work(q)));
        if (!passes_strong_test_to_base_2(q)) {
            return false;
        }
    }
    return hooks_ == nullptr || !hooks_->reject_cofactor || !hooks_->reject_cofactor(step_index, q);
}

SearchOutcome DownRun::search(Level& level, std::size_t step_index) {
    const ClassPolynomialEntry* entries = class_polynomial_entries();
    while (true) {
        // ### Try the Curve Orders of the Current Discriminant ###
        while (level.next_candidate < level.candidates.size()) {
            const Words& m = level.candidates[level.next_candidate++];
            if (!charge(exponentiation_work(level.n) / 2)) {
                return SearchOutcome::out_of_work;
            }
            Words q = m;
            small_prime_tree().remove_small_primes(q);
            const Size size = classify_size(level, m, q);
            if (size == Size::small_gain) {
                level.fallbacks.push_back({level.candidate_entry, m, std::move(q)});
                continue;
            }
            if (size == Size::usable && passes_tests(q, step_index)) {
                level.chosen_entry = level.candidate_entry;
                level.chosen_m = m;
                level.chosen_q = std::move(q);
                return SearchOutcome::found;
            }
            if (statistics_.work > budget_) {
                return SearchOutcome::out_of_work;
            }
        }

        // ### Move to the Next Discriminant ###
        if (level.next_entry >= class_polynomial_count) {
            // ### Fall Back to Smaller Gains ###
            // Every discriminant has been tried. The orders whose q gained
            // fewer than minimum_bits_gained bits still make valid steps, so
            // they are tried last, in the order they were found.
            while (level.next_fallback < level.fallbacks.size()) {
                Fallback& fallback = level.fallbacks[level.next_fallback++];
                if (passes_tests(fallback.q, step_index)) {
                    level.chosen_entry = fallback.entry;
                    level.chosen_m = std::move(fallback.m);
                    level.chosen_q = std::move(fallback.q);
                    return SearchOutcome::found;
                }
                if (statistics_.work > budget_) {
                    return SearchOutcome::out_of_work;
                }
            }
            return SearchOutcome::exhausted;
        }
        const std::size_t entry_index = level.next_entry++;
        const std::uint64_t discriminant = entries[entry_index].discriminant;
        level.candidates.clear();
        level.next_candidate = 0;
        if (!genus_characters_allow(level, discriminant)) {
            continue;
        }
        ++statistics_.discriminants_tried;
        const std::size_t roots_before = level.roots.roots_computed();
        const DiscriminantRoots::Result root = level.roots.root_of(discriminant);
        const std::size_t new_roots = level.roots.roots_computed() - roots_before;
        statistics_.square_roots += new_roots;
        if (!charge(3 * exponentiation_work(level.n) * new_roots)) {
            return SearchOutcome::out_of_work;
        }
        if (root.outcome == DiscriminantRoots::Outcome::failed) {
            // For a prime n this does not happen after the genus test, so the
            // number may be composite. A strong test to base 3 can prove
            // that; if it passes, only this discriminant is skipped.
            if (!level.passed_extra_test) {
                static_cast<void>(charge(exponentiation_work(level.n)));
                if (!passes_strong_test(level.n, 3)) {
                    return SearchOutcome::composite;
                }
                level.passed_extra_test = true;
            }
            continue;
        }
        const std::optional<std::pair<Words, Words>> solution =
            modified_cornacchia(level.n, discriminant, root.root);
        if (!solution) {
            continue;
        }
        level.candidates = curve_orders(level.n, discriminant, solution->first, solution->second);
        level.candidate_entry = entry_index;
    }
}

// ### The Up-Run ###

/// A step fixed by the down-run.
struct StepPlan {
    Words n;
    std::size_t entry = 0;
    Words m;
    Words q;
};

/// The outcome of the up-run for one step.
struct StepOutcome {
    bool succeeded = false;
    CertificateStep step;
    /// A factor f of n with 1 < f < n, when one was found.
    Words factor;
};

/// The class polynomial of a table entry modulo n, monic, in Montgomery form.
ModularPolynomial class_polynomial_modulo(const ModularContext& context, const ClassPolynomialEntry& entry) {
    const std::uint64_t* words = class_polynomial_words();
    std::size_t position = entry.first_word;
    const std::size_t k = context.size();
    ModularPolynomial polynomial(std::size_t{entry.class_number} + 1, Words(k, 0));
    polynomial[entry.class_number] = context.one();
    for (std::size_t degree = entry.class_number; degree-- > 0;) {
        const std::uint64_t header = words[position++];
        const std::size_t count = static_cast<std::size_t>(header & ~class_polynomial_sign_bit);
        Words magnitude(words + position, words + position + count);
        position += count;
        const Words reduced = divide(magnitude, context.n()).remainder;
        Words value = to_montgomery(context.arithmetic(), reduced);
        if ((header & class_polynomial_sign_bit) != 0) {
            context.subtract(Words(k, 0), value, value);
        }
        polynomial[degree] = std::move(value);
    }
    return polynomial;
}

/// The least c from 2 with Jacobi symbol (c / n) = -1 and, when cubic is
/// true and 3 divides n - 1, also c^((n - 1) / 3) != 1, so that c is neither
/// a square nor a cube modulo a prime n.
std::optional<std::uint64_t> find_non_residue(const Words& n, bool cubic) {
    const Words n_minus_one = subtract(n, Words{1});
    const DivisionResult third = divide(n_minus_one, Words{3});
    const bool check_cube = cubic && third.remainder.empty();
    for (std::uint64_t c = 2; c <= maximum_non_square_search; ++c) {
        if (jacobi_symbol_of_words(Words{c}, n) != -1) {
            continue;
        }
        if (check_cube) {
            const Words power = power_modulo(Words{c}, third.quotient, n);
            if (power.size() == 1 && power[0] == 1) {
                continue;
            }
        }
        return c;
    }
    return std::nullopt;
}

/// The curves (a, b), as plain values, that the up-run tries for a
/// j-invariant: for j other than 0 and 1728, a = 3k and b = 2k with
/// k = j / (1728 - j) and its quadratic twist; for j = 0, b = g^i for i from
/// 0 to 5; for j = 1728, a = g^i for i from 0 to 3 (Atkin and Morain,
/// section 8.6.2). Returns no curves when an inverse or a non-residue is
/// missing, and sets factor when an inverse is missing because of a factor.
std::vector<std::pair<Words, Words>> candidate_curves(const ModularContext& context, const Words& j, Words& factor) {
    const Words& n = context.n();
    const BigMontgomery& arithmetic = context.arithmetic();
    const std::size_t k = context.size();
    std::vector<std::pair<Words, Words>> curves;
    const Words j_1728 = divide(Words{1728}, n).remainder;
    const bool j_is_zero = j.empty();
    const bool j_is_1728 = compare(j, j_1728) == 0;
    const std::optional<std::uint64_t> generator = find_non_residue(n, j_is_zero);
    if (!generator) {
        return curves;
    }
    const Words g = to_montgomery(arithmetic, Words{*generator});
    if (j_is_zero || j_is_1728) {
        const unsigned count = j_is_zero ? 6u : 4u;
        Words power = context.one();
        for (unsigned i = 0; i < count; ++i) {
            const Words plain = from_montgomery(arithmetic, power.data());
            if (j_is_zero) {
                curves.emplace_back(Words(), plain);
            } else {
                curves.emplace_back(plain, Words());
            }
            context.multiply(power, g, power);
        }
        return curves;
    }
    // k = j / (1728 - j)
    Words j_value = to_montgomery(arithmetic, j);
    Words denominator(k), inverse(k), scaled(k);
    context.subtract(to_montgomery(arithmetic, j_1728), j_value, denominator);
    Words common;
    if (!context.invert(denominator, inverse, common)) {
        factor = std::move(common);
        return curves;
    }
    context.multiply(j_value, inverse, scaled);
    Words a(k), b(k);
    context.add(scaled, scaled, b);
    context.add(b, scaled, a);
    curves.emplace_back(from_montgomery(arithmetic, a.data()), from_montgomery(arithmetic, b.data()));
    // The twist by g: a g^2, b g^3.
    Words g_squared(k);
    context.square(g, g_squared);
    context.multiply(a, g_squared, a);
    context.multiply(b, g_squared, b);
    context.multiply(b, g, b);
    curves.emplace_back(from_montgomery(arithmetic, a.data()), from_montgomery(arithmetic, b.data()));
    return curves;
}

/// True when 1 < value < n, so that a greatest common divisor with n is a
/// proper factor of n.
bool is_proper_factor(const Words& value, const Words& n) {
    return bits_of(value) >= 2 && compare(value, n) < 0;
}

/// Builds the curve and the point of one step and checks the step with exact
/// affine arithmetic.
StepOutcome run_up_step(const StepPlan& plan, std::uint64_t seed, std::size_t step_index) {
    StepOutcome outcome;
    const ModularContext context(plan.n);
    const Words& n = plan.n;
    const ClassPolynomialEntry& entry = class_polynomial_entries()[plan.entry];
    SeededSequence shifts(seed, 2 * static_cast<std::uint64_t>(step_index));
    SeededSequence x_values(seed, 2 * static_cast<std::uint64_t>(step_index) + 1);

    // ### Root of the Class Polynomial ###
    const ModularPolynomial polynomial = class_polynomial_modulo(context, entry);
    const RootSearch root = find_root(
        context, polynomial, [&shifts]() { return shifts.next(); }, maximum_root_attempts);
    if (root.outcome == RootSearch::Outcome::factor) {
        if (is_proper_factor(root.value, n)) {
            outcome.factor = root.value;
        }
        return outcome;
    }
    if (root.outcome != RootSearch::Outcome::root) {
        return outcome;
    }
    Words j = root.value;
    if (entry.invariant == ClassInvariant::gamma2) {
        j = divide(multiply(square(j), j), n).remainder;
    }

    // ### Curves and Points ###
    Words factor;
    const std::vector<std::pair<Words, Words>> curves = candidate_curves(context, j, factor);
    if (is_proper_factor(factor, n)) {
        outcome.factor = factor;
        return outcome;
    }
    const Words cofactor = divide(plan.m, plan.q).quotient;
    for (const std::pair<Words, Words>& curve : curves) {
        const Words& a = curve.first;
        const Words& b = curve.second;
        // The curve must not be singular: gcd(4a^3 + 27b^2, n) = 1.
        const Words singular_test =
            divide(add(multiply(Words{4}, multiply(square(a), a)), multiply(Words{27}, square(b))), n).remainder;
        const Words common = gcd(singular_test, n);
        if (!is_one(common)) {
            if (is_proper_factor(common, n)) {
                outcome.factor = common;
                return outcome;
            }
            continue;
        }
        const WeierstrassCurve weierstrass(context, a);
        unsigned points_tried = 0;
        bool wrong_order = false;
        for (unsigned x_attempt = 0; x_attempt < maximum_x_attempts && points_tried < maximum_point_attempts &&
                                     !wrong_order;
             ++x_attempt) {
            // ### Choose a Point ###
            const Words x = divide(words_of(x_values.next()), n).remainder;
            const Words right_side = divide(add(multiply(add(square(x), a), x), b), n).remainder;
            if (right_side.empty()) {
                continue;
            }
            const int symbol = jacobi_symbol_of_words(right_side, n);
            if (symbol == 0) {
                const Words shared = gcd(right_side, n);
                if (is_proper_factor(shared, n)) {
                    outcome.factor = shared;
                }
                return outcome;
            }
            if (symbol != 1) {
                continue;
            }
            std::optional<Words> y;
            try {
                y = square_root_modulo_prime(right_side, n);
            } catch (const std::invalid_argument&) {
                // The arithmetic of the square root disagrees with a prime
                // n, so this step fails.
                return outcome;
            }
            if (!y) {
                return outcome;
            }
            ++points_tried;
            AffinePoint point;
            point.infinity = false;
            point.x = x;
            point.y = *y;

            // ### Fast Test: (m/q) P != O and q (m/q) P = O ###
            const CurveResult multiple = weierstrass.multiply_jacobian(point, cofactor);
            if (multiple.outcome == CurveOutcome::failed) {
                if (is_proper_factor(multiple.common, n)) {
                    outcome.factor = multiple.common;
                }
                return outcome;
            }
            if (multiple.outcome == CurveOutcome::infinity) {
                continue;
            }
            const CurveResult product = weierstrass.multiply_jacobian(multiple.point, plan.q);
            if (product.outcome == CurveOutcome::failed) {
                if (is_proper_factor(product.common, n)) {
                    outcome.factor = product.common;
                }
                return outcome;
            }
            if (product.outcome != CurveOutcome::infinity) {
                // The curve does not have m points, so try the next twist.
                wrong_order = true;
                continue;
            }

            // ### Exact Check of the Step ###
            // The checker of the certificate repeats these two products with
            // the same rule. A failure here means that n is composite, so
            // the step fails and the prover goes back.
            const CurveResult exact_multiple = weierstrass.multiply_affine(point, cofactor);
            if (exact_multiple.outcome != CurveOutcome::point) {
                return outcome;
            }
            const CurveResult exact_product = weierstrass.multiply_affine(exact_multiple.point, plan.q);
            if (exact_product.outcome != CurveOutcome::infinity) {
                return outcome;
            }
            outcome.succeeded = true;
            outcome.step.kind = CertificateStepKind::ecpp;
            outcome.step.n = BigInteger::from_words(n);
            outcome.step.a = BigInteger::from_words(a);
            outcome.step.b = BigInteger::from_words(b);
            outcome.step.m = BigInteger::from_words(plan.m);
            outcome.step.q = BigInteger::from_words(plan.q);
            outcome.step.x = BigInteger::from_words(point.x);
            outcome.step.y = BigInteger::from_words(point.y);
            return outcome;
        }
    }
    return outcome;
}

#if defined(PRIME_CAPACITOR_THREADS)
/// Joins every thread in a list when it goes out of scope, so that no thread
/// outlives the values it reads, even when an exception leaves the function
/// that started them.
class ThreadJoiner {
public:
    explicit ThreadJoiner(std::vector<std::thread>& threads) noexcept : threads_(threads) {}
    ThreadJoiner(const ThreadJoiner&) = delete;
    ThreadJoiner& operator=(const ThreadJoiner&) = delete;
    ~ThreadJoiner() { join_all(); }

    void join_all() noexcept {
        for (std::thread& thread : threads_) {
            if (thread.joinable()) {
                thread.join();
            }
        }
    }

private:
    std::vector<std::thread>& threads_;
};
#endif

/// Runs the up-run of the steps without an outcome yet, on up to
/// thread_count threads. Each step writes only its own outcome, and its
/// random choices depend only on the seed and its index, so the outcomes are
/// the same for every thread count.
void run_up_steps(const std::vector<StepPlan>& plans, std::vector<std::optional<StepOutcome>>& outcomes,
                  std::uint64_t seed, unsigned thread_count, const EcppTestHooks* hooks) {
    std::vector<std::size_t> pending;
    for (std::size_t index = 0; index < plans.size(); ++index) {
        if (!outcomes[index]) {
            pending.push_back(index);
        }
    }
    const auto run_one = [&](std::size_t index) {
        StepOutcome result;
        if (hooks != nullptr && hooks->fail_up_run_step &&
            hooks->fail_up_run_step(index, plans[index].n, plans[index].q)) {
            outcomes[index] = std::move(result);
            return;
        }
        outcomes[index] = run_up_step(plans[index], seed, index);
    };
#if defined(PRIME_CAPACITOR_THREADS)
    const std::size_t helper_count =
        thread_count > 1 ? std::min<std::size_t>(thread_count - 1, pending.size() > 0 ? pending.size() - 1 : 0) : 0;
    if (helper_count > 0) {
        std::atomic<std::size_t> next{0};
        std::atomic<bool> stop{false};
        std::vector<std::exception_ptr> errors(helper_count + 1);
        const auto work = [&](std::exception_ptr& error) noexcept {
            try {
                while (!stop.load(std::memory_order_relaxed)) {
                    const std::size_t position = next.fetch_add(1, std::memory_order_relaxed);
                    if (position >= pending.size()) {
                        return;
                    }
                    run_one(pending[position]);
                }
            } catch (...) {
                error = std::current_exception();
                stop.store(true, std::memory_order_relaxed);
            }
        };
        std::vector<std::thread> threads;
        threads.reserve(helper_count);
        ThreadJoiner joiner(threads);
        for (std::size_t helper = 0; helper < helper_count; ++helper) {
            try {
                threads.emplace_back(work, std::ref(errors[helper + 1]));
            } catch (const std::system_error&) {
                // The system has no more threads to give; the threads that
                // started, and the calling thread, run every step.
                break;
            }
        }
        work(errors[0]);
        joiner.join_all();
        for (const std::exception_ptr& error : errors) {
            if (error) {
                std::rethrow_exception(error);
            }
        }
        return;
    }
#else
    static_cast<void>(thread_count);
#endif
    for (const std::size_t index : pending) {
        run_one(index);
    }
}

} // namespace

// ### The Prover ###

EcppRun prove_ecpp_unchecked(const std::vector<Word>& n, const EcppOptions& options, unsigned thread_count,
                             const EcppTestHooks* hooks) {
    EcppStatistics statistics;
    EcppRun run;
    const std::uint64_t budget =
        hooks != nullptr && hooks->work_budget != 0 ? hooks->work_budget : default_ecpp_work_budget;
    const auto finish = [&](EcppRun result) {
        if (hooks != nullptr && hooks->statistics != nullptr) {
            *hooks->statistics = statistics;
        }
        return result;
    };

    // ### Witnesses Before the Search ###
    for (const std::uint64_t base : extra_witness_bases) {
        if (!passes_strong_test(n, base)) {
            run.result = ProofResult::composite;
            run.witness_base = base;
            return finish(std::move(run));
        }
    }

    try {
        std::vector<std::unique_ptr<Level>> levels;
        levels.push_back(std::make_unique<Level>(n));
        std::vector<std::optional<StepOutcome>> outcomes;
        DownRun down_run(hooks, statistics, budget);
        while (true) {
            // ### Down-Run ###
            // Extend the chain until its last number is below 2^64.
            while (!fits_in_64_bits(levels.back()->n)) {
                const std::size_t step_index = levels.size() - 1;
                // A new search changes the step of this level, so an up-run
                // outcome kept for it no longer applies.
                if (outcomes.size() > step_index) {
                    outcomes.resize(step_index);
                }
                const SearchOutcome found = down_run.search(*levels.back(), step_index);
                if (found == SearchOutcome::found) {
                    levels.push_back(std::make_unique<Level>(levels.back()->chosen_q));
                    continue;
                }
                if (found == SearchOutcome::out_of_work) {
                    return finish(std::move(run));
                }
                if (found == SearchOutcome::composite && levels.size() == 1) {
                    run.result = ProofResult::composite;
                    run.witness_base = 3;
                    return finish(std::move(run));
                }
                // The number of this level cannot continue the chain, so go
                // back to the level before it and try its next curve order.
                if (levels.size() == 1 || statistics.backtracks == maximum_backtracks) {
                    return finish(std::move(run));
                }
                ++statistics.backtracks;
                levels.pop_back();
            }

            // ### Up-Run ###
            const std::size_t step_count = levels.size() - 1;
            std::vector<StepPlan> plans(step_count);
            for (std::size_t index = 0; index < step_count; ++index) {
                plans[index].n = levels[index]->n;
                plans[index].entry = levels[index]->chosen_entry;
                plans[index].m = levels[index]->chosen_m;
                plans[index].q = levels[index]->chosen_q;
            }
            outcomes.resize(step_count);
            run_up_steps(plans, outcomes, options.seed, thread_count, hooks);
            std::size_t first_failure = step_count;
            for (std::size_t index = 0; index < step_count; ++index) {
                if (!outcomes[index]->succeeded) {
                    first_failure = index;
                    break;
                }
            }
            if (first_failure == step_count) {
                for (std::size_t index = 0; index < step_count; ++index) {
                    run.steps.push_back(std::move(outcomes[index]->step));
                }
                CertificateStep small;
                small.kind = CertificateStepKind::small;
                small.n = BigInteger::from_words(levels.back()->n);
                run.steps.push_back(std::move(small));
                run.result = ProofResult::prime;
                statistics.steps = run.steps.size();
                return finish(std::move(run));
            }

            // ### A Failed Step ###
            ++statistics.up_run_failures;
            const StepOutcome& failed = *outcomes[first_failure];
            if (first_failure == 0 && !failed.factor.empty()) {
                run.result = ProofResult::composite;
                run.factor = failed.factor;
                return finish(std::move(run));
            }
            if (statistics.backtracks == maximum_backtracks) {
                return finish(std::move(run));
            }
            ++statistics.backtracks;
            Level& failed_level = *levels[first_failure];
            ++failed_level.up_run_failures;
            const bool give_up_number =
                first_failure > 0 &&
                (!failed.factor.empty() || failed_level.up_run_failures >= maximum_up_run_failures_per_level);
            if (give_up_number) {
                // The failed step's number cannot continue the chain, so go
                // back to the level before it, keep the outcomes of the
                // steps before that level, and try its next curve order.
                levels.resize(first_failure);
                outcomes.resize(first_failure - 1);
            } else {
                // Keep the outcomes of the steps before the failed one, which
                // do not change, and search again from the failed step's
                // number.
                levels.resize(first_failure + 1);
                outcomes.resize(first_failure);
            }
        }
    } catch (const std::invalid_argument&) {
        // Every internal function that can throw this does so only for
        // arguments that a composite number can produce. It is never
        // evidence by itself, so the answer is unknown.
        return finish(EcppRun{});
    }
}

} // namespace prime_capacitor::detail
