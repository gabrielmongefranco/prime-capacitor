/*
This file is part of Prime Capacitor
power-forms.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-28
Summary: Numbers of the form b^n + c without building them: remainders
         modulo any 64-bit modulus, divisibility, exact prime exponents in
         b^n - 1 and b^n + 1, and the search for their prime factors up to a
         limit in the residue classes those factors must lie in.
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
#include <climits>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/power-forms.hpp"

#include "bit-operations.hpp"
#include "modular-arithmetic.hpp"
#include "montgomery.hpp"
#include "prime-exponents.hpp"

namespace prime_capacitor {
namespace {

using detail::OddModulusArithmetic;

// ### Powers Modulo Any Modulus ###

/// b^n mod 2^64, with 64-bit arithmetic that wraps. The low k bits of the
/// result are b^n mod 2^k for every k up to 64.
std::uint64_t power_modulo_two_to_64(std::uint64_t base, std::uint64_t exponent) noexcept {
    std::uint64_t result = 1;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result *= base;
        }
        base *= base;
        exponent >>= 1;
    }
    return result;
}

/// b^n mod q for an odd q of at least 3, with Montgomery arithmetic.
std::uint64_t power_modulo_odd(std::uint64_t base, std::uint64_t exponent, std::uint64_t odd_modulus) noexcept {
    const OddModulusArithmetic arithmetic(odd_modulus);
    return arithmetic.from_form(arithmetic.power(arithmetic.to_form(base), exponent));
}

/// b^n mod m for any m of at least 2.
///
/// An even m = 2^k * q with q odd is split into its two parts, because the
/// Montgomery arithmetic needs an odd modulus and the shift-and-add product
/// that works for any modulus is about 50 times slower. The remainders
/// modulo 2^k and modulo q are joined with the Chinese remainder theorem.
std::uint64_t power_modulo_any(std::uint64_t base, std::uint64_t exponent, std::uint64_t modulus) {
    if ((modulus & 1u) != 0) {
        return power_modulo_odd(base, exponent, modulus);
    }
    const unsigned twos = detail::count_trailing_zeros(modulus);
    const std::uint64_t odd_part = modulus >> twos;
    const std::uint64_t full_power = power_modulo_two_to_64(base, exponent);
    if (odd_part == 1) {
        return twos == 64 ? full_power : full_power & (modulus - 1);
    }
    // The odd part is at least 3, so 2^twos is below 2^64 / 3 and twos is at
    // most 62.
    const std::uint64_t power_of_two = std::uint64_t{1} << twos;
    const std::uint64_t low_remainder = full_power & (power_of_two - 1);
    const std::uint64_t odd_remainder = power_modulo_odd(base, exponent, odd_part);

    // The answer is low_remainder + 2^twos * t with t below the odd part, and
    // t = (odd_remainder - low_remainder) / 2^twos modulo the odd part.
    const std::optional<std::uint64_t> inverse = detail::inverse_modulo(power_of_two % odd_part, odd_part);
    if (!inverse) {
        throw InternalError("A power of two has no inverse modulo an odd number.");
    }
    const OddModulusArithmetic arithmetic(odd_part);
    const std::uint64_t difference = detail::subtract_modulo(odd_remainder, low_remainder % odd_part, odd_part);
    const std::uint64_t multiplier =
        arithmetic.from_form(arithmetic.multiply(arithmetic.to_form(difference), arithmetic.to_form(*inverse)));
    // low_remainder + 2^twos * multiplier is at most 2^twos - 1 + 2^twos * (q - 1),
    // which is below m, so the sum does not wrap.
    const std::uint64_t result = low_remainder + (multiplier << twos);
    if (result % odd_part != odd_remainder || (result & (power_of_two - 1)) != low_remainder) {
        throw InternalError("The Chinese remainder theorem gave a wrong remainder for a power.");
    }
    return result;
}

// ### Argument Checks ###

void check_modulus(std::uint64_t m) {
    if (m == 0) {
        throw std::invalid_argument("The modulus m must be at least 1.");
    }
}

void check_exponent_arguments(std::uint64_t b, std::uint64_t n, std::uint64_t p) {
    if (b < 2) {
        throw std::invalid_argument("The base b must be at least 2.");
    }
    if (n == 0) {
        throw std::invalid_argument("The exponent n must be at least 1.");
    }
    if (!is_prime(p)) {
        throw std::invalid_argument("The number p must be a prime below 2^64.");
    }
}

// ### Orders And Steps For The Search ###

/// Every divisor of a number from its prime factorization, in no set order.
/// A 64-bit number has at most 184,320 divisors, which
/// 18,401,055,938,125,660,800 = 2^7 * 3^4 * 5^2 * 7^2 * 11 * 13 * ... * 41 reaches.
std::vector<std::uint64_t> all_divisors(const std::vector<PrimeFactor>& factors) {
    std::vector<std::uint64_t> divisors{1};
    for (const PrimeFactor& factor : factors) {
        const std::size_t previous_count = divisors.size();
        std::uint64_t prime_power = 1;
        for (unsigned power = 1; power <= factor.exponent; ++power) {
            prime_power *= factor.prime; // Divides the number, so it fits.
            for (std::size_t index = 0; index < previous_count; ++index) {
                divisors.push_back(divisors[index] * prime_power);
            }
        }
    }
    return divisors;
}

/// The primes up to limit of a 64-bit number of at least 1, added to found.
void add_prime_factors_up_to(std::uint64_t value, std::uint64_t limit, std::vector<std::uint64_t>& found) {
    for (const PrimeFactor& factor : factor(value)) {
        if (factor.prime <= limit) {
            found.push_back(factor.prime);
        }
    }
}

/// The steps s of the classes p = 1 (mod s) that the search must try, and
/// the primes already found by factoring numbers that fit in 64 bits.
struct SearchPlan {
    std::vector<std::uint64_t> steps;
    std::vector<std::uint64_t> factored_primes;
};

/// Finds the orders that a prime factor of b^n - 1 or b^n + 1 can have, and
/// turns each one into either a factored number or a step.
///
/// An odd prime p that does not divide b has an order o, the smallest o of at
/// least 1 with b^o = 1 (mod p). By Fermat's little theorem o divides p - 1,
/// and p is odd, so p = 1 (mod lcm(2, o)).
///  - p divides b^n - 1 exactly when o divides n.
///  - p divides b^n + 1 exactly when b^n = -1, so b^(2n) = 1 and b^n != 1: o
///    divides 2n but not n. Then the exponent of 2 in o is one more than its
///    exponent in n, so o = 2^(v + 1) * e, with v the exponent of 2 in n and e
///    a divisor of the odd part of n.
/// A prime of order o divides b^o - 1. When b^o - 1 fits in 64 bits, its
/// primes are found by factoring it, and no search is needed for that order.
/// For b^n + 1 the prime divides b^(o/2) + 1, because it cannot divide
/// b^(o/2) - 1, so that smaller number is factored instead.
SearchPlan plan_search(std::uint64_t b, std::uint64_t n, PowerFormSign sign, std::uint64_t limit) {
    SearchPlan plan;
    const bool plus_one = sign == PowerFormSign::plus_one;
    // A prime of order o is at least o + 1, so an order above limit - 1, and
    // with it every step above limit - 1, cannot give a prime up to limit.
    const std::uint64_t largest_useful_step = limit - 1;

    // ### Orders 1 And 2 ###
    // The primes of order 1 divide b - 1 and those of order 2 divide b + 1.
    // b - 1 divides b^n - 1 for every n, and b + 1 divides b^n - 1 for an even
    // n and b^n + 1 for an odd n. When b is 2^64 - 1, b + 1 is 2^64, whose only
    // prime, 2, is added by the caller.
    const bool n_is_odd = (n & 1u) != 0;
    if (!plus_one && b - 1 >= 2) {
        add_prime_factors_up_to(b - 1, limit, plan.factored_primes);
    }
    if (plus_one == n_is_odd && b != UINT64_MAX) {
        add_prime_factors_up_to(b + 1, limit, plan.factored_primes);
    }

    // ### Larger Orders ###
    const std::vector<PrimeFactor> factors_of_n = factor(n);
    if (!plus_one) {
        for (const std::uint64_t order : all_divisors(factors_of_n)) {
            if (order <= 2) {
                continue;
            }
            // The step is lcm(2, order); for an odd order it is 2 * order,
            // which is compared without forming it, since it may pass 2^64.
            const bool order_is_odd = (order & 1u) != 0;
            if (order_is_odd ? order > largest_useful_step / 2 : order > largest_useful_step) {
                continue;
            }
            // b is at least 2, so b^order does not fit for an order above 63.
            const std::optional<std::uint64_t> power =
                order < 64 ? detail::checked_power(b, static_cast<unsigned>(order)) : std::nullopt;
            if (power) {
                add_prime_factors_up_to(*power - 1, limit, plan.factored_primes);
            } else {
                plan.steps.push_back(order_is_odd ? 2 * order : order);
            }
        }
    } else {
        const unsigned twos_in_n = detail::count_trailing_zeros(n);
        // An order of 2^64 or more is above every useful step.
        if (twos_in_n + 1 < 64) {
            const std::uint64_t power_of_two = std::uint64_t{1} << (twos_in_n + 1);
            std::vector<PrimeFactor> odd_factors;
            for (const PrimeFactor& factor : factors_of_n) {
                if (factor.prime != 2) {
                    odd_factors.push_back(factor);
                }
            }
            // For 2^n + 1 whose exponent is a multiple of 4, every prime
            // factor is 1 modulo twice the order, so the search can step by
            // twice the order instead of the order.
            //
            // A prime factor p of 2^n + 1 has 2^n = -1 modulo p, so the order
            // d of 2 divides 2n but not n, which puts exactly one more factor
            // of two in d than in n. With four dividing n that makes d a
            // multiple of 8, so p is 1 modulo 8, so 2 is a square modulo p,
            // so the order divides half of p - 1 and p is 1 modulo 2d.
            //
            // The proof needs two of its three conditions and not the third.
            // It needs base 2, because it rests on the quadratic character of
            // 2 at primes that are 1 modulo 8, which says nothing about any
            // other base. It needs four to divide n, which is where the
            // multiple of 8 comes from: for 2^2 + 1 = 5 the factor 5 is 5
            // modulo 8 and the argument fails. It does not need the odd part
            // of the exponent to be 1, which is what makes a Fermat number a
            // Fermat number, because nothing above looks at the odd part.
            const bool order_doubles = b == 2 && twos_in_n >= 2;
            for (const std::uint64_t odd_divisor : all_divisors(odd_factors)) {
                if (odd_divisor > largest_useful_step / power_of_two) {
                    continue;
                }
                const std::uint64_t order = power_of_two * odd_divisor;
                if (order <= 2) {
                    continue; // Order 2 was handled with b + 1 above.
                }
                const std::uint64_t half_order = order / 2;
                const std::optional<std::uint64_t> power =
                    half_order < 64 ? detail::checked_power(b, static_cast<unsigned>(half_order)) : std::nullopt;
                if (power && *power != UINT64_MAX) {
                    add_prime_factors_up_to(*power + 1, limit, plan.factored_primes);
                } else if (!order_doubles) {
                    plan.steps.push_back(order); // The order is even, so it is its own step.
                } else if (order <= largest_useful_step / 2) {
                    plan.steps.push_back(2 * order);
                }
                // A doubled step above the largest useful one needs no step at
                // all: the smallest number in its class is 1 plus the step,
                // which is already above the limit, so the class holds nothing
                // to search. Testing the order against half the largest useful
                // step, rather than the count of twos against 64, is what
                // keeps the doubling from overflowing now that the odd part of
                // the exponent can be more than 1.
            }
        }
    }

    // ### Minimal Steps ###
    // The class of s contains the class of every multiple of s, so a step
    // that is a multiple of another step adds nothing. The steps are closed
    // under taking multiples among the divisors of L, where L is lcm(2, n)
    // for b^n - 1 and 2n for b^n + 1, because b^o grows with o: a multiple of
    // a searched order that is still a possible order is also searched (for
    // b^n - 1 with n odd, a step t that does not divide n has t / 2 dividing
    // n, and t / 2 is a searched order whose step is t). So a step s is a
    // multiple of a smaller step exactly when s / q is a step for some prime q
    // that divides s. This needs a binary search for each prime of s, at most
    // 16 since s divides 2n, instead of comparing every pair of steps.
    std::sort(plan.steps.begin(), plan.steps.end());
    plan.steps.erase(std::unique(plan.steps.begin(), plan.steps.end()), plan.steps.end());
    std::vector<std::uint64_t> primes_of_2n{2};
    for (const PrimeFactor& factor : factors_of_n) {
        if (factor.prime != 2) {
            primes_of_2n.push_back(factor.prime);
        }
    }
    std::vector<std::uint64_t> minimal_steps;
    for (const std::uint64_t step : plan.steps) {
        bool is_multiple = false;
        for (const std::uint64_t prime : primes_of_2n) {
            if (step % prime == 0 && std::binary_search(plan.steps.begin(), plan.steps.end(), step / prime)) {
                is_multiple = true;
                break;
            }
        }
        if (!is_multiple) {
            minimal_steps.push_back(step);
        }
    }
    plan.steps = std::move(minimal_steps);
    return plan;
}

// ### Class Search ###

/// The odd primes that the search divides each candidate by before it takes
/// a modular power, which costs much more than a division.
constexpr std::uint64_t trial_division_primes[] = {3, 5, 7, 11, 13};

/// True when the candidate has one of the trial division primes as a proper
/// factor. A candidate that equals one of those primes is kept, since 5, 7,
/// 11, and 13 can be candidates, such as 1 + 4 = 5 and 1 + 6 = 7.
bool has_small_proper_factor(std::uint64_t candidate) noexcept {
    for (const std::uint64_t prime : trial_division_primes) {
        if (candidate % prime == 0 && candidate != prime) {
            return true;
        }
    }
    return false;
}

/// True when b^exponent is -1 (plus_one) or 1 (otherwise) modulo an odd
/// candidate of at least 3.
bool power_is_plus_or_minus_one(std::uint64_t b, std::uint64_t exponent, std::uint64_t candidate,
                                bool plus_one) noexcept {
    if (b == 2) {
        // The power is taken from the highest bit down, so the multiplication
        // by 2 is a doubling, and b needs no conversion to Montgomery form.
        // A full Montgomery power, with b converted to Montgomery form, makes
        // the search for factors of 2^67 - 1 take about 1.7 times as long.
        const detail::MontgomeryModulus modulus(candidate);
        std::uint64_t value = modulus.one();
        for (unsigned bit = detail::bit_length(exponent); bit-- > 0;) {
            value = modulus.square(value);
            if (((exponent >> bit) & 1u) != 0) {
                value = modulus.double_value(value);
            }
        }
        return value == (plus_one ? modulus.minus_one() : modulus.one());
    }
    const OddModulusArithmetic arithmetic(candidate);
    const std::uint64_t power = arithmetic.power(arithmetic.to_form(b), exponent);
    return power == (plus_one ? arithmetic.minus_one() : arithmetic.one());
}

/// Tries every candidate p = 1 + k * step up to limit and adds to found each
/// prime p that divides b^n - 1 or b^n + 1.
void search_class(std::uint64_t b, std::uint64_t n, bool plus_one, std::uint64_t step, std::uint64_t limit,
                  bool use_classes_modulo_8, std::vector<std::uint64_t>& found) {
    if (step > limit - 1) {
        return;
    }
    // For b = 2 and an odd n, n + 1 is even. If 2^n = 1 (mod p), then
    // 2 = 2^(n + 1) is a square modulo p, so p = 1 or 7 (mod 8). If
    // 2^n = -1 (mod p), then -2 = 2^(n + 1) is a square, so p = 1 or 3 (mod 8).
    // These are the two classes in which 2 or -2 is a square modulo p.
    const unsigned second_class_modulo_8 = plus_one ? 3u : 7u;
    std::uint64_t candidate = 1 + step;
    for (;;) {
        const unsigned class_modulo_8 = static_cast<unsigned>(candidate & 7u);
        const bool in_allowed_class =
            !use_classes_modulo_8 || class_modulo_8 == 1u || class_modulo_8 == second_class_modulo_8;
        // A prime that divides b divides b^n, so it cannot divide b^n +- 1.
        if (in_allowed_class && !has_small_proper_factor(candidate) &&
            (b < candidate || b % candidate != 0)) {
            // For a prime p that does not divide b, b^(p - 1) = 1 (mod p), so
            // the exponent can be reduced modulo p - 1. The reduction can be
            // wrong only for a composite candidate, which the primality test
            // below rejects in any case.
            const std::uint64_t exponent = n < candidate - 1 ? n : n % (candidate - 1);
            if (power_is_plus_or_minus_one(b, exponent, candidate, plus_one) && is_prime(candidate)) {
                found.push_back(candidate);
            }
        }
        if (candidate > limit - step) {
            break; // The next candidate would pass limit, or 2^64.
        }
        candidate += step;
    }
}

} // namespace

// ### Public Functions ###

std::uint64_t power_plus_constant_remainder(std::uint64_t b, std::uint64_t n, std::int64_t c, std::uint64_t m) {
    check_modulus(m);
    if (m == 1) {
        return 0;
    }
    const std::uint64_t power = n == 0 ? 1 : power_modulo_any(b, n, m);
    if (c >= 0) {
        return detail::add_modulo(power, static_cast<std::uint64_t>(c) % m, m);
    }
    // The magnitude of a negative c, computed without signed overflow. For
    // INT64_MIN it is 2^63.
    const std::uint64_t magnitude = 0 - static_cast<std::uint64_t>(c);
    return detail::subtract_modulo(power, magnitude % m, m);
}

bool divides_power_plus_constant(std::uint64_t m, std::uint64_t b, std::uint64_t n, std::int64_t c) {
    return power_plus_constant_remainder(b, n, c, m) == 0;
}

std::uint64_t exponent_in_power_minus_one(std::uint64_t b, std::uint64_t n, std::uint64_t p) {
    check_exponent_arguments(b, n, p);
    return detail::exponent_of_prime_in_power_plus_or_minus_one(b, n, p, false);
}

std::uint64_t exponent_in_power_plus_one(std::uint64_t b, std::uint64_t n, std::uint64_t p) {
    check_exponent_arguments(b, n, p);
    return detail::exponent_of_prime_in_power_plus_or_minus_one(b, n, p, true);
}

std::vector<PrimeFactor> find_small_factors_of_power(std::uint64_t b, std::uint64_t n, PowerFormSign sign,
                                                     std::uint64_t limit) {
    // ### Validate Inputs ###
    if (b < 2) {
        throw std::invalid_argument("The base b must be at least 2.");
    }
    if (n == 0) {
        throw std::invalid_argument("The exponent n must be at least 1.");
    }
    if (limit < 2) {
        throw std::invalid_argument("The limit must be at least 2.");
    }
    if (sign != PowerFormSign::minus_one && sign != PowerFormSign::plus_one) {
        throw std::invalid_argument("The sign must be PowerFormSign::minus_one or PowerFormSign::plus_one.");
    }
    const bool plus_one = sign == PowerFormSign::plus_one;

    // ### Find The Primes ###
    SearchPlan plan = plan_search(b, n, sign, limit);
    std::vector<std::uint64_t> primes = std::move(plan.factored_primes);
    if ((b & 1u) != 0) {
        primes.push_back(2); // b^n is odd, so b^n - 1 and b^n + 1 are even.
    }
    const bool use_classes_modulo_8 = b == 2 && (n & 1u) != 0;
    for (const std::uint64_t step : plan.steps) {
        search_class(b, n, plus_one, step, limit, use_classes_modulo_8, primes);
    }

    // ### Check And Attach Exponents ###
    // A prime can come from several steps and from factoring.
    std::sort(primes.begin(), primes.end());
    primes.erase(std::unique(primes.begin(), primes.end()), primes.end());
    const std::int64_t constant = plus_one ? 1 : -1;
    std::vector<PrimeFactor> result;
    result.reserve(primes.size());
    for (const std::uint64_t prime : primes) {
        if (prime > limit) {
            throw InternalError("The search for small factors of a power returned a prime above its limit.");
        }
        if (!divides_power_plus_constant(prime, b, n, constant)) {
            throw InternalError("The search for small factors of a power found a prime that does not divide it.");
        }
        const std::uint64_t exponent = detail::exponent_of_prime_in_power_plus_or_minus_one(b, n, prime, plus_one);
        if (exponent == 0 || exponent > UINT_MAX) {
            throw InternalError("The exponent of a prime factor of a power is out of range.");
        }
        result.push_back(PrimeFactor{prime, static_cast<unsigned>(exponent)});
    }
    return result;
}

} // namespace prime_capacitor
