/*
This file is part of Prime Capacitor
test-ecpp.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Tests of elliptic curve primality proving: the Weierstrass curve
         arithmetic against brute-force point counts, the Kronecker symbol and
         Cornacchia's method against searches, the table of class polynomials,
         root finding, the prover with a verifier written only for these
         tests, its answers for composite numbers, backtracking, the
         certificate writer, and the size limit of prove_prime_ecpp.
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
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

#include "big-modular.hpp"
#include "big-primality.hpp"
#include "certificate-writer.hpp"
#include "class-polynomials.hpp"
#include "ecpp.hpp"
#include "modular-context.hpp"
#include "polynomial-roots.hpp"
#include "quadratic-forms.hpp"
#include "test-support.hpp"
#include "weierstrass-curve.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::EcppProof;
using prime_capacitor::ProofResult;
using prime_capacitor::detail::AffinePoint;
using prime_capacitor::detail::CertificateStep;
using prime_capacitor::detail::CertificateStepKind;
using prime_capacitor::detail::CurveOutcome;
using prime_capacitor::detail::CurveResult;
using prime_capacitor::detail::ModularContext;
using prime_capacitor::detail::ModularPolynomial;
using prime_capacitor::detail::RootSearch;
using prime_capacitor::detail::WeierstrassCurve;
using prime_capacitor::detail::Words;
using test_support::RandomGenerator;

// ### Configuration ###

/// Odd numbers below this get the brute-force checks of the Kronecker symbol
/// and Cornacchia's method, for every discriminant of the table, in the
/// quick tier. The long tier raises it to long_brute_force_limit, so that
/// the quick tier stays within its time budget.
constexpr std::uint64_t quick_brute_force_limit = 5000;
constexpr std::uint64_t long_brute_force_limit = 10000;
/// In the long tier, odd numbers below this get the Kronecker symbol checks,
/// and the primes among them Cornacchia's method, for every tenth
/// discriminant of the table.
constexpr std::uint64_t long_symbol_limit = 1000000;

/// Seeds of the pseudo-random choices of these tests.
constexpr std::uint64_t curve_seed = 20261202;
constexpr std::uint64_t table_seed = 31;

// ### Small Helpers ###

/// The name of the exception that operation throws, or "no exception".
template <typename Operation>
std::string exception_thrown_by(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::length_error&) {
        return "std::length_error";
    } catch (const std::invalid_argument&) {
        return "std::invalid_argument";
    } catch (const prime_capacitor::InternalError& error) {
        return std::string("InternalError: ") + error.what();
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

Words words_of(std::uint64_t value) {
    return value == 0 ? Words() : Words{value};
}

std::uint64_t to_64(const Words& value) {
    return value.empty() ? 0 : value[0];
}

/// floor(sqrt(value)), from the floating-point root corrected by a few
/// steps. value must be at most 2^63.
std::uint64_t square_root_floor(std::uint64_t value) {
    std::uint64_t root = static_cast<std::uint64_t>(std::sqrt(static_cast<double>(value)));
    while (root > 0 && root * root > value) {
        --root;
    }
    while ((root + 1) * (root + 1) <= value) {
        ++root;
    }
    return root;
}

/// A point with 64-bit coordinates.
AffinePoint small_point(std::uint64_t x, std::uint64_t y) {
    AffinePoint point;
    point.infinity = false;
    point.x = words_of(x);
    point.y = words_of(y);
    return point;
}

bool same_point(const CurveResult& left, const CurveResult& right) {
    if (left.outcome != right.outcome) {
        return false;
    }
    if (left.outcome != CurveOutcome::point) {
        return true;
    }
    return left.point.x == right.point.x && left.point.y == right.point.y;
}

/// The Legendre symbol (a / p) for an odd prime p, by Euler's criterion.
int legendre(std::uint64_t a, std::uint64_t p) {
    a %= p;
    if (a == 0) {
        return 0;
    }
    return test_support::power_modulo(a, (p - 1) / 2, p) == 1 ? 1 : -1;
}

/// The Legendre symbol (a / p) for an odd prime p below 2^32, by Euler's
/// criterion with products that fit in 64 bits.
int legendre_small(std::uint64_t a, std::uint64_t p) {
    a %= p;
    if (a == 0) {
        return 0;
    }
    std::uint64_t result = 1;
    std::uint64_t base = a;
    for (std::uint64_t exponent = (p - 1) / 2; exponent != 0; exponent >>= 1) {
        if ((exponent & 1u) != 0) {
            result = result * base % p;
        }
        base = base * base % p;
    }
    return result == 1 ? 1 : -1;
}

/// The strong probable-prime test with BigInteger arithmetic only, written
/// for these tests.
bool passes_strong_test(const BigInteger& n, std::uint64_t base) {
    const BigInteger n_minus_one = n.minus(1);
    std::size_t twos = 0;
    while (n_minus_one.shifted_right(twos).is_even()) {
        ++twos;
    }
    BigInteger value = prime_capacitor::power_modulo(BigInteger(base), n_minus_one.shifted_right(twos), n);
    if (value.compare(BigInteger(1)) == 0 || value.compare(n_minus_one) == 0) {
        return true;
    }
    for (std::size_t round = 1; round < twos; ++round) {
        value = value.times(value).modulo(n);
        if (value.compare(n_minus_one) == 0) {
            return true;
        }
    }
    return false;
}

BigInteger mersenne_number(std::size_t exponent) {
    return BigInteger::power_of_two(exponent).minus(1);
}

BigInteger proth_number(std::size_t m) {
    return BigInteger::power_of_two(m).times(3).plus(1);
}

/// A pseudo-random number with exactly this many bits.
BigInteger random_with_bits(RandomGenerator& random, std::size_t bits) {
    std::vector<std::uint64_t> words((bits + 63) / 64);
    for (std::uint64_t& word : words) {
        word = random.next();
    }
    const std::size_t top_bits = bits % 64 == 0 ? 64 : bits % 64;
    if (top_bits < 64) {
        words.back() &= (std::uint64_t{1} << top_bits) - 1;
    }
    words.back() |= std::uint64_t{1} << (top_bits - 1);
    return BigInteger::from_words(words);
}

// ### A Verifier Written Only For These Tests ###

// It follows the checks of the certificate format with public BigInteger
// arithmetic and shares no code with the prover or the library's checker.

struct VerifierPoint {
    bool infinity = true;
    BigInteger x;
    BigInteger y;
};

/// P + Q by the exact rule of the certificate format, or no value when an
/// inverse does not exist or the case "same x, y neither equal nor opposite"
/// occurs.
std::optional<VerifierPoint> verifier_add(const VerifierPoint& p, const VerifierPoint& q, const BigInteger& a,
                                          const BigInteger& n) {
    if (p.infinity) {
        return q;
    }
    if (q.infinity) {
        return p;
    }
    BigInteger lambda;
    if (p.x.compare(q.x) != 0) {
        const BigInteger difference = q.x.plus(n).minus(p.x).modulo(n);
        const std::optional<BigInteger> inverse = prime_capacitor::inverse_modulo(difference, n);
        if (!inverse) {
            return std::nullopt;
        }
        lambda = q.y.plus(n).minus(p.y).times(*inverse).modulo(n);
    } else if (p.y.plus(q.y).modulo(n).is_zero()) {
        return VerifierPoint{};
    } else if (p.y.compare(q.y) == 0) {
        const std::optional<BigInteger> inverse = prime_capacitor::inverse_modulo(p.y.times(2).modulo(n), n);
        if (!inverse) {
            return std::nullopt;
        }
        lambda = p.x.times(p.x).times(3).plus(a).times(*inverse).modulo(n);
    } else {
        return std::nullopt;
    }
    VerifierPoint sum;
    sum.infinity = false;
    sum.x = lambda.times(lambda).plus(n.times(2)).minus(p.x).minus(q.x).modulo(n);
    sum.y = lambda.times(p.x.plus(n).minus(sum.x)).plus(n).minus(p.y).modulo(n);
    return sum;
}

std::optional<VerifierPoint> verifier_multiply(const VerifierPoint& p, const BigInteger& k, const BigInteger& a,
                                               const BigInteger& n) {
    VerifierPoint result;
    for (std::size_t bit = k.bit_length(); bit-- > 0;) {
        std::optional<VerifierPoint> doubled = verifier_add(result, result, a, n);
        if (!doubled) {
            return std::nullopt;
        }
        result = *doubled;
        if (!k.shifted_right(bit).is_even()) {
            std::optional<VerifierPoint> sum = verifier_add(result, p, a, n);
            if (!sum) {
                return std::nullopt;
            }
            result = *sum;
        }
    }
    return result;
}

/// An empty string when the steps prove n prime, and otherwise what failed.
std::string verify_steps(const BigInteger& n, const std::vector<CertificateStep>& steps) {
    const BigInteger two_to_64 = BigInteger::power_of_two(64);
    BigInteger link = n;
    for (std::size_t index = 0; index < steps.size(); ++index) {
        const CertificateStep& step = steps[index];
        const std::string where = "step " + std::to_string(index) + ": ";
        if (step.n.compare(link) != 0) {
            return where + "n does not continue the chain";
        }
        if (step.kind == CertificateStepKind::small) {
            if (index + 1 != steps.size()) {
                return where + "a small step is not last";
            }
            const std::optional<std::uint64_t> value = step.n.to_uint64();
            if (!value || !test_support::is_prime_by_reference_test(*value)) {
                return where + "the small step is not a prime below 2^64";
            }
            return std::string();
        }
        if (step.kind != CertificateStepKind::ecpp) {
            return where + "unexpected step kind";
        }
        const BigInteger& m = step.m;
        const BigInteger& q = step.q;
        if (step.n.compare(two_to_64) < 0) {
            return where + "n is below 2^64";
        }
        const std::uint64_t residue = step.n.modulo(BigInteger(6)).to_uint64().value_or(0);
        if (residue != 1 && residue != 5) {
            return where + "n is not prime to 6";
        }
        if (step.a.compare(step.n) >= 0 || step.b.compare(step.n) >= 0 || step.x.compare(step.n) >= 0 ||
            step.y.compare(step.n) >= 0 || q.compare(BigInteger(2)) < 0 || q.compare(step.n) >= 0) {
            return where + "a value is out of range";
        }
        const BigInteger discriminant =
            step.a.times(step.a).times(step.a).times(4).plus(step.b.times(step.b).times(27)).modulo(step.n);
        if (prime_capacitor::gcd(discriminant, step.n).compare(BigInteger(1)) != 0) {
            return where + "the curve is singular";
        }
        const BigInteger left = step.y.times(step.y).modulo(step.n);
        const BigInteger right =
            step.x.times(step.x).times(step.x).plus(step.a.times(step.x)).plus(step.b).modulo(step.n);
        if (left.compare(right) != 0) {
            return where + "the point is not on the curve";
        }
        const BigInteger n_plus_one = step.n.plus(1);
        const BigInteger trace = m.compare(n_plus_one) <= 0 ? n_plus_one.minus(m) : m.minus(n_plus_one);
        if (trace.times(trace).compare(step.n.times(4)) > 0) {
            return where + "m is outside Hasse's bound";
        }
        const BigInteger::DivisionResult division = m.divide(q);
        if (!division.remainder.is_zero() || m.compare(q.times(2)) < 0) {
            return where + "q does not divide m, or m < 2q";
        }
        const BigInteger q_minus_one_squared = q.minus(1).times(q.minus(1));
        if (q_minus_one_squared.compare(step.n) <= 0) {
            return where + "q is too small";
        }
        const BigInteger excess = q_minus_one_squared.minus(step.n);
        if (excess.times(excess).compare(step.n.times(q).times(16)) <= 0) {
            return where + "q is too small";
        }
        VerifierPoint point;
        point.infinity = false;
        point.x = step.x;
        point.y = step.y;
        const std::optional<VerifierPoint> multiple = verifier_multiply(point, division.quotient, step.a, step.n);
        if (!multiple || multiple->infinity) {
            return where + "(m/q) P failed or is O";
        }
        const std::optional<VerifierPoint> product = verifier_multiply(*multiple, q, step.a, step.n);
        if (!product || !product->infinity) {
            return where + "q (m/q) P failed or is not O";
        }
        link = q;
    }
    return "the chain has no small step";
}

/// An empty string when the text has the grammar of version 1 and holds
/// exactly these steps, and otherwise the first difference.
std::string check_certificate_text(const std::string& text, const BigInteger& n,
                                   const std::vector<CertificateStep>& steps) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            return "the last line has no line feed";
        }
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    std::vector<std::string> expected = {"Prime Capacitor primality certificate", "version 1",
                                         "n " + n.to_decimal(),
                                         std::string("# Written by Prime Capacitor ") + pc_version_string()};
    for (const CertificateStep& step : steps) {
        if (step.kind == CertificateStepKind::ecpp) {
            expected.push_back("step ecpp");
            expected.push_back("n " + step.n.to_decimal());
            expected.push_back("a " + step.a.to_decimal());
            expected.push_back("b " + step.b.to_decimal());
            expected.push_back("m " + step.m.to_decimal());
            expected.push_back("q " + step.q.to_decimal());
            expected.push_back("x " + step.x.to_decimal());
            expected.push_back("y " + step.y.to_decimal());
        } else if (step.kind == CertificateStepKind::pocklington) {
            expected.push_back("step pocklington");
            expected.push_back("n " + step.n.to_decimal());
            expected.push_back("q " + step.q.to_decimal());
            expected.push_back("a " + step.a.to_decimal());
        } else {
            expected.push_back("step small");
            expected.push_back("n " + step.n.to_decimal());
        }
    }
    expected.push_back("end");
    if (lines.size() != expected.size()) {
        return "the certificate has " + std::to_string(lines.size()) + " lines instead of " +
               std::to_string(expected.size());
    }
    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (lines[index] != expected[index]) {
            return "line " + std::to_string(index + 1) + " differs";
        }
        for (const char character : lines[index]) {
            if (character < 0x20 || character > 0x7e) {
                return "line " + std::to_string(index + 1) + " has a byte outside printable ASCII";
            }
        }
    }
    return std::string();
}

// ### Weierstrass Curves Over Small Primes ###

/// The points of y^2 = x^3 + a x + b modulo the prime p, found by listing
/// the square roots of every residue.
std::vector<std::pair<std::uint64_t, std::uint64_t>> all_points(std::uint64_t p, std::uint64_t a, std::uint64_t b) {
    std::vector<std::vector<std::uint64_t>> roots(static_cast<std::size_t>(p));
    for (std::uint64_t y = 0; y < p; ++y) {
        roots[static_cast<std::size_t>(y * y % p)].push_back(y);
    }
    std::vector<std::pair<std::uint64_t, std::uint64_t>> points;
    for (std::uint64_t x = 0; x < p; ++x) {
        const std::uint64_t value = (x * x % p * x + a * x + b) % p;
        for (const std::uint64_t y : roots[static_cast<std::size_t>(value)]) {
            points.emplace_back(x, y);
        }
    }
    return points;
}

void check_curves_over_small_primes() {
    RandomGenerator random(curve_seed);
    const std::vector<bool> is_prime = test_support::sieve_below(1000);
    std::size_t curves_checked = 0;
    for (std::uint64_t p = 5; p < 1000; p += 2) {
        if (!is_prime[static_cast<std::size_t>(p)] || (p > 100 && p % 7 != 3)) {
            continue;
        }
        const ModularContext context(Words{p});
        for (unsigned curve_index = 0; curve_index < 3; ++curve_index) {
            const std::uint64_t a = random.next_below(p);
            const std::uint64_t b = random.next_below(p);
            if ((4 * a % p * a % p * a + 27 * b % p * b) % p == 0) {
                continue;
            }
            const auto points = all_points(p, a, b);
            const std::uint64_t order = points.size() + 1;
            ++curves_checked;
            const std::string name = "p=" + std::to_string(p) + " a=" + std::to_string(a) + " b=" + std::to_string(b);
            // Hasse's bound: (p + 1 - order)^2 <= 4p.
            const std::int64_t trace = static_cast<std::int64_t>(p + 1) - static_cast<std::int64_t>(order);
            CHECK_AT(name, static_cast<std::uint64_t>(trace * trace) <= 4 * p);
            const WeierstrassCurve curve(context, words_of(a));
            for (unsigned trial = 0; trial < 6 && !points.empty(); ++trial) {
                const auto& first = points[static_cast<std::size_t>(random.next_below(points.size()))];
                const auto& second = points[static_cast<std::size_t>(random.next_below(points.size()))];
                const auto& third = points[static_cast<std::size_t>(random.next_below(points.size()))];
                const AffinePoint p1 = small_point(first.first, first.second);
                const AffinePoint p2 = small_point(second.first, second.second);
                const AffinePoint p3 = small_point(third.first, third.second);
                // Associativity: (P1 + P2) + P3 = P1 + (P2 + P3).
                const CurveResult left_sum = curve.add_affine(p1, p2);
                const CurveResult right_sum = curve.add_affine(p2, p3);
                CHECK_AT(name, left_sum.outcome != CurveOutcome::failed && right_sum.outcome != CurveOutcome::failed);
                const CurveResult left = curve.add_affine(left_sum.point, p3);
                const CurveResult right = curve.add_affine(p1, right_sum.point);
                CHECK_AT(name, same_point(left, right));
                // The order of the group kills every point.
                const CurveResult killed = curve.multiply_affine(p1, words_of(order));
                CHECK_EQUAL_AT(name, static_cast<int>(killed.outcome), static_cast<int>(CurveOutcome::infinity));
                CHECK_EQUAL_AT(name, static_cast<int>(curve.multiply_jacobian(p1, words_of(order)).outcome),
                               static_cast<int>(CurveOutcome::infinity));
                // Jacobian against affine, for small and for large scalars.
                for (unsigned scalar_trial = 0; scalar_trial < 3; ++scalar_trial) {
                    const std::uint64_t small = 1 + random.next_below(3 * order);
                    CHECK_AT(name, same_point(curve.multiply_jacobian(p1, words_of(small)),
                                             curve.multiply_affine(p1, words_of(small))));
                    const BigInteger large = random_with_bits(random, 200);
                    const std::uint64_t reduced = large.modulo(BigInteger(order)).to_uint64().value_or(0);
                    const CurveResult expected = reduced == 0 ? CurveResult{}
                                                              : curve.multiply_affine(p1, words_of(reduced));
                    CHECK_AT(name, same_point(curve.multiply_jacobian(p1, large.words()), expected));
                }
            }
        }
    }
    CHECK(curves_checked > 100);
}

// ### Curves Modulo a Composite Number ###

void check_curves_modulo_composite() {
    // n = 1009 * 1013. Points that agree modulo 1009 but not modulo 1013 make
    // the affine rule fail with the factor 1009.
    const std::uint64_t p = 1009;
    const std::uint64_t r = 1013;
    const std::uint64_t n = p * r;
    const ModularContext context(Words{n});
    const std::uint64_t a = 2;
    const WeierstrassCurve curve(context, words_of(a));

    // Same x modulo p only: x2 = x1 + p.
    const CurveResult not_invertible = curve.add_affine(small_point(5, 7), small_point(5 + p, 11));
    CHECK_EQUAL(static_cast<int>(not_invertible.outcome), static_cast<int>(CurveOutcome::failed));
    CHECK_EQUAL(to_64(not_invertible.common), p);

    // Same x, y neither equal nor opposite: y2 = y1 modulo p and -y1 modulo
    // r, found by the Chinese remainder theorem.
    std::uint64_t y2 = 0;
    for (std::uint64_t candidate = 7; candidate < n; candidate += p) {
        if ((candidate + 7) % r == 0) {
            y2 = candidate;
            break;
        }
    }
    const CurveResult neither = curve.add_affine(small_point(5, 7), small_point(5, y2));
    CHECK_EQUAL(static_cast<int>(neither.outcome), static_cast<int>(CurveOutcome::failed));
    CHECK_EQUAL(to_64(neither.common), p);

    // y1 = y2 = 0 with equal x is the sum of opposite points, which is O.
    const CurveResult opposite = curve.add_affine(small_point(9, 0), small_point(9, 0));
    CHECK_EQUAL(static_cast<int>(opposite.outcome), static_cast<int>(CurveOutcome::infinity));

    // Doubling a point whose y is 0 modulo p alone needs 1 / (2y), which does
    // not exist.
    const CurveResult doubled = curve.add_affine(small_point(9, p), small_point(9, p));
    CHECK_EQUAL(static_cast<int>(doubled.outcome), static_cast<int>(CurveOutcome::failed));
    CHECK_EQUAL(to_64(doubled.common), p);

    // The number of points modulo p kills every point modulo p, but not
    // every point modulo r, so for some point P the Jacobian product
    // (#E mod p) P is O modulo p only, and its Z shares the factor p with n.
    const std::uint64_t b = 3;
    const std::uint64_t order_p = all_points(p, a, b).size() + 1;
    bool split = false;
    for (std::uint64_t x = 1; x < 200 && !split; ++x) {
        const std::uint64_t value = (x * x % n * x % n + a * x + b) % n;
        std::uint64_t root_p = 0;
        std::uint64_t root_r = 0;
        for (std::uint64_t t = 1; t < p && root_p == 0; ++t) {
            root_p = t * t % p == value % p ? t : 0;
        }
        for (std::uint64_t t = 1; t < r && root_r == 0; ++t) {
            root_r = t * t % r == value % r ? t : 0;
        }
        if (root_p == 0 || root_r == 0) {
            continue;
        }
        // y = root_p (mod p) and root_r (mod r).
        std::uint64_t y = root_p;
        while (y % r != root_r) {
            y += p;
        }
        const CurveResult product = curve.multiply_jacobian(small_point(x, y), words_of(order_p));
        if (product.outcome == CurveOutcome::failed) {
            CHECK_EQUAL(to_64(product.common), p);
            split = true;
        }
    }
    CHECK(split);
    CHECK_EQUAL(exception_thrown_by([&] { curve.multiply_jacobian(small_point(5, 7), Words()); }),
                std::string("std::invalid_argument"));
    CHECK_EQUAL(exception_thrown_by([&] { curve.multiply_affine(small_point(5, 7), Words()); }),
                std::string("std::invalid_argument"));
}

// ### Kronecker Symbol and Cornacchia's Method ###

/// The table entries whose index is a multiple of step.
std::vector<std::uint64_t> table_discriminants(std::size_t step) {
    std::vector<std::uint64_t> result;
    const prime_capacitor::detail::ClassPolynomialEntry* entries =
        prime_capacitor::detail::class_polynomial_entries();
    for (std::size_t index = 0; index < prime_capacitor::detail::class_polynomial_count; index += step) {
        result.push_back(entries[index].discriminant);
    }
    return result;
}

/// A square root of value modulo the odd prime p below 2^31, by the method
/// of Tonelli and Shanks, written for these tests. value must be a nonzero
/// square modulo p.
std::uint64_t small_square_root(std::uint64_t value, std::uint64_t p) {
    std::uint64_t odd = p - 1;
    unsigned twos = 0;
    while (odd % 2 == 0) {
        odd /= 2;
        ++twos;
    }
    const auto power = [p](std::uint64_t base, std::uint64_t exponent) {
        std::uint64_t result = 1;
        base %= p;
        while (exponent != 0) {
            if ((exponent & 1u) != 0) {
                result = result * base % p;
            }
            base = base * base % p;
            exponent >>= 1;
        }
        return result;
    };
    std::uint64_t non_square = 2;
    while (power(non_square, (p - 1) / 2) != p - 1) {
        ++non_square;
    }
    std::uint64_t c = power(non_square, odd);
    std::uint64_t t = power(value, odd);
    std::uint64_t root = power(value, (odd + 1) / 2);
    unsigned order_bits = twos;
    while (t != 1) {
        unsigned i = 0;
        std::uint64_t square = t;
        while (square != 1) {
            square = square * square % p;
            ++i;
        }
        std::uint64_t b = c;
        for (unsigned step = 0; step + i + 1 < order_bits; ++step) {
            b = b * b % p;
        }
        order_bits = i;
        c = b * b % p;
        t = t * c % p;
        root = root * b % p;
    }
    return root;
}

/// Kronecker symbols for every odd n below limit, and Cornacchia's method
/// for every odd n below brute_force_limit and every prime n below limit,
/// against references written for these tests, for every discriminant_step-th
/// discriminant of the table. brute_force_limit is at most limit.
void check_symbols_and_cornacchia(std::uint64_t limit, std::uint64_t brute_force_limit,
                                  std::size_t discriminant_step) {
    const std::vector<std::uint64_t> discriminants = table_discriminants(discriminant_step);
    const std::size_t discriminant_count = discriminants.size();

    // ### Smallest Prime Factors and Legendre Symbols ###
    std::vector<std::uint32_t> smallest_factor(static_cast<std::size_t>(limit), 0);
    std::vector<std::uint32_t> prime_index(static_cast<std::size_t>(limit), 0);
    std::vector<std::int8_t> legendre_table;
    std::uint32_t prime_count = 0;
    for (std::uint64_t n = 3; n < limit; n += 2) {
        if (smallest_factor[static_cast<std::size_t>(n)] != 0) {
            continue;
        }
        for (std::uint64_t multiple = n; multiple < limit; multiple += 2 * n) {
            if (smallest_factor[static_cast<std::size_t>(multiple)] == 0) {
                smallest_factor[static_cast<std::size_t>(multiple)] = static_cast<std::uint32_t>(n);
            }
        }
        prime_index[static_cast<std::size_t>(n)] = prime_count++;
        for (const std::uint64_t discriminant : discriminants) {
            legendre_table.push_back(static_cast<std::int8_t>(legendre_small((n - discriminant % n) % n, n)));
        }
    }

    std::uint64_t kronecker_checks = 0;
    std::uint64_t cornacchia_checks = 0;
    std::vector<std::uint64_t> root_of;
    std::vector<bool> has_root;
    for (std::uint64_t n = 3; n < limit; n += 2) {
        const bool n_is_prime = smallest_factor[static_cast<std::size_t>(n)] == n;
        const bool small = n < brute_force_limit;
        // ### Square Roots Modulo n by Listing Every Square ###
        if (small) {
            root_of.assign(static_cast<std::size_t>(n), 0);
            has_root.assign(static_cast<std::size_t>(n), false);
            for (std::uint64_t x = 0; x < n; ++x) {
                const std::size_t square = static_cast<std::size_t>(x * x % n);
                if (!has_root[square]) {
                    has_root[square] = true;
                    root_of[square] = x;
                }
            }
        }
        const Words n_words{n};
        for (std::size_t d_index = 0; d_index < discriminant_count; ++d_index) {
            const std::uint64_t discriminant = discriminants[d_index];
            int expected = 1;
            for (std::uint64_t rest = n; rest > 1;) {
                const std::uint32_t prime = smallest_factor[static_cast<std::size_t>(rest)];
                expected *= legendre_table[std::size_t{prime_index[prime]} * discriminant_count + d_index];
                rest /= prime;
            }
            const int actual = prime_capacitor::detail::kronecker_symbol(0 - static_cast<std::int64_t>(discriminant),
                                                                        n_words);
            ++kronecker_checks;
            if (actual != expected) {
                CHECK_EQUAL_AT("n=" + std::to_string(n) + " D=-" + std::to_string(discriminant), actual, expected);
            }

            // ### Cornacchia Against a Search Over v ###
            if (discriminant >= 4 * n || (!small && !n_is_prime) || expected != 1) {
                continue;
            }
            const std::uint64_t residue = (n - discriminant % n) % n;
            std::uint64_t root = 0;
            if (small) {
                if (!has_root[static_cast<std::size_t>(residue)]) {
                    continue;
                }
                root = root_of[static_cast<std::size_t>(residue)];
            } else {
                root = small_square_root(residue, n);
            }
            const auto solution = prime_capacitor::detail::modified_cornacchia(n_words, discriminant, words_of(root));
            ++cornacchia_checks;
            if (solution) {
                const std::uint64_t u = to_64(solution->first);
                const std::uint64_t v = to_64(solution->second);
                CHECK_AT("n=" + std::to_string(n), u * u + discriminant * v * v == 4 * n);
            }
            if (!n_is_prime) {
                continue;
            }
            bool exists = false;
            for (std::uint64_t v = 1; discriminant * v * v <= 4 * n && !exists; ++v) {
                const std::uint64_t remainder = 4 * n - discriminant * v * v;
                const std::uint64_t u = square_root_floor(remainder);
                exists = u * u == remainder && u > 0;
            }
            if (exists != solution.has_value()) {
                CHECK_EQUAL_AT("n=" + std::to_string(n) + " D=-" + std::to_string(discriminant), solution.has_value(),
                               exists);
            }
        }
    }
    CHECK(kronecker_checks > 1000);
    CHECK(cornacchia_checks > 1000);
}

void check_large_symbols() {
    // (D / n) for a large n against the product of (q* / n) and against the
    // Jacobi symbol of the residue, which reduces by reciprocity differently.
    RandomGenerator random(table_seed);
    for (unsigned trial = 0; trial < 20; ++trial) {
        BigInteger n = random_with_bits(random, 300);
        if (n.is_even()) {
            n = n.plus(1);
        }
        for (const std::uint64_t discriminant : table_discriminants(37)) {
            const int symbol = prime_capacitor::detail::kronecker_symbol(
                0 - static_cast<std::int64_t>(discriminant), n.words());
            const BigInteger residue = n.minus(BigInteger(discriminant).modulo(n));
            const int jacobi = prime_capacitor::detail::jacobi_symbol_of_words(residue.words(), n.words());
            CHECK_EQUAL_AT(n.to_decimal(), symbol, jacobi);
            int product = 1;
            for (const std::int64_t prime_discriminant : prime_capacitor::detail::prime_discriminants(discriminant)) {
                product *= prime_capacitor::detail::kronecker_symbol(prime_discriminant, n.words());
            }
            CHECK_EQUAL_AT(n.to_decimal(), symbol, product);
        }
    }
    // The prime discriminants multiply back to -D.
    for (const std::uint64_t discriminant : table_discriminants(1)) {
        std::int64_t product = 1;
        for (const std::int64_t prime_discriminant : prime_capacitor::detail::prime_discriminants(discriminant)) {
            product *= prime_discriminant;
        }
        CHECK_EQUAL_AT(discriminant, product, 0 - static_cast<std::int64_t>(discriminant));
    }
}

/// True when value is a prime discriminant: -4, 8, -8, or q* for an odd
/// prime q, which is q when q = 1 (mod 4) and -q when q = 3 (mod 4).
bool is_prime_discriminant(std::int64_t value) {
    if (value == -4 || value == 8 || value == -8) {
        return true;
    }
    const std::uint64_t magnitude =
        value < 0 ? 0 - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
    if (magnitude % 2 == 0 || !test_support::is_prime_by_reference_test(magnitude)) {
        return false;
    }
    return (magnitude % 4 == 1) == (value > 0);
}

void check_prime_discriminants() {
    namespace detail = prime_capacitor::detail;
    // Discriminants with each power of 2 a fundamental discriminant can have:
    // none, 4 (as -4) and 8 (as 8 or -8).
    const std::pair<std::uint64_t, std::vector<std::int64_t>> known[] = {
        {3, {-3}},         {4, {-4}},          {7, {-7}},          {8, {-8}},
        {15, {-3, 5}},     {20, {5, -4}},      {24, {-3, 8}},      {40, {5, -8}},
        {84, {-3, -7, -4}}, {120, {-3, 5, 8}}, {420, {-3, 5, -7, -4}}};
    for (const auto& [discriminant, expected] : known) {
        CHECK_AT("D=-" + std::to_string(discriminant), detail::prime_discriminants(discriminant) == expected);
    }
    // For every table entry: each element is a prime discriminant, the odd
    // primes come in ascending order, the power of 2 comes last, and the
    // elements multiply to -D.
    std::size_t with_eight = 0;
    for (const std::uint64_t discriminant : table_discriminants(1)) {
        const std::string name = "D=-" + std::to_string(discriminant);
        const std::vector<std::int64_t> list = detail::prime_discriminants(discriminant);
        std::int64_t product = 1;
        std::uint64_t previous_odd = 0;
        for (std::size_t index = 0; index < list.size(); ++index) {
            const std::int64_t element = list[index];
            CHECK_AT(name + " element " + std::to_string(element), is_prime_discriminant(element));
            const std::uint64_t magnitude =
                element < 0 ? 0 - static_cast<std::uint64_t>(element) : static_cast<std::uint64_t>(element);
            if (magnitude % 2 == 0) {
                CHECK_AT(name, index + 1 == list.size());
            } else {
                CHECK_AT(name, magnitude > previous_odd);
                previous_odd = magnitude;
            }
            product *= element;
        }
        CHECK_EQUAL_AT(name, product, 0 - static_cast<std::int64_t>(discriminant));
        if (discriminant % 8 == 0) {
            ++with_eight;
        }
    }
    // The table has 181 entries divisible by 8, which need 8 or -8.
    CHECK_EQUAL(with_eight, std::size_t{181});
}

// ### The Table of Class Polynomials ###

/// The coefficients of one table polynomial modulo the 64-bit p, lowest
/// degree first, with the leading 1, decoded without the library.
std::vector<std::uint64_t> table_polynomial_modulo(std::size_t index, std::uint64_t p) {
    const prime_capacitor::detail::ClassPolynomialEntry& entry =
        prime_capacitor::detail::class_polynomial_entries()[index];
    const std::uint64_t* words = prime_capacitor::detail::class_polynomial_words();
    std::size_t position = entry.first_word;
    std::vector<std::uint64_t> coefficients(std::size_t{entry.class_number} + 1, 0);
    coefficients[entry.class_number] = 1;
    // 2^64 mod p, for the place values of the words.
    const std::uint64_t word_base = (std::uint64_t{0} - p) % p;
    for (std::size_t degree = entry.class_number; degree-- > 0;) {
        const std::uint64_t header = words[position++];
        const std::size_t count = static_cast<std::size_t>(header & ~prime_capacitor::detail::class_polynomial_sign_bit);
        std::uint64_t value = 0;
        for (std::size_t word = count; word-- > 0;) {
            value = test_support::add_modulo(test_support::multiply_modulo(value, word_base, p),
                                             words[position + word] % p, p);
        }
        position += count;
        if ((header & prime_capacitor::detail::class_polynomial_sign_bit) != 0) {
            value = (p - value) % p;
        }
        coefficients[degree] = value;
    }
    return coefficients;
}

std::uint64_t evaluate_modulo(const std::vector<std::uint64_t>& coefficients, std::uint64_t x, std::uint64_t p) {
    std::uint64_t value = 0;
    for (std::size_t index = coefficients.size(); index-- > 0;) {
        value = test_support::add_modulo(test_support::multiply_modulo(value, x, p), coefficients[index], p);
    }
    return value;
}

void check_table_layout() {
    namespace detail = prime_capacitor::detail;
    const detail::ClassPolynomialEntry* entries = detail::class_polynomial_entries();
    std::size_t expected_word = 0;
    for (std::size_t index = 0; index < detail::class_polynomial_count; ++index) {
        const detail::ClassPolynomialEntry& entry = entries[index];
        const std::string name = "D=-" + std::to_string(entry.discriminant);
        CHECK_EQUAL_AT(name, std::size_t{entry.first_word}, expected_word);
        if (index > 0) {
            const detail::ClassPolynomialEntry& before = entries[index - 1];
            CHECK_AT(name, before.class_number < entry.class_number ||
                               (before.class_number == entry.class_number && before.discriminant < entry.discriminant));
        }
        CHECK_AT(name, entry.class_number >= 1 && entry.class_number <= detail::maximum_table_class_number);
        // The degree is the class number, counted from the reduced forms.
        CHECK_EQUAL_AT(name, detail::reduced_forms(entry.discriminant).size(), std::size_t{entry.class_number});
        CHECK_EQUAL_AT(name, entry.invariant == detail::ClassInvariant::j, entry.discriminant % 3 == 0);
        // Fundamental: -D = 1 (mod 4) and squarefree, or -D / 4 = 2 or 3 (mod 4)
        // and squarefree; checked through the prime discriminants.
        std::int64_t product = 1;
        for (const std::int64_t prime_discriminant : detail::prime_discriminants(entry.discriminant)) {
            product *= prime_discriminant;
        }
        CHECK_EQUAL_AT(name, product, 0 - static_cast<std::int64_t>(entry.discriminant));
        const std::uint64_t* words = detail::class_polynomial_words();
        for (std::uint32_t coefficient = 0; coefficient < entry.class_number; ++coefficient) {
            expected_word += 1 + static_cast<std::size_t>(words[expected_word] & ~detail::class_polynomial_sign_bit);
        }
    }
    CHECK_EQUAL(expected_word, detail::class_polynomial_word_count());
    // The h = 1 polynomials are known: j = 0 for D = -3 and gamma2 = 12, 20,
    // -15 and -32 for D = -4, -8, -7 and -11, the cube roots of 1728, 8000,
    // -3375 and -32768.
    const std::uint64_t p = test_support::is_prime_by_reference_test(1000003) ? 1000003 : 0;
    CHECK(p != 0);
    const std::pair<std::uint32_t, std::int64_t> known[] = {{3, 0}, {4, 12}, {7, -15}, {8, 20}, {11, -32}};
    for (const auto& [discriminant, root] : known) {
        for (std::size_t index = 0; index < 9; ++index) {
            if (entries[index].discriminant == discriminant) {
                const std::uint64_t value = root < 0 ? p - static_cast<std::uint64_t>(0 - root) : static_cast<std::uint64_t>(root);
                CHECK_EQUAL_AT(discriminant, evaluate_modulo(table_polynomial_modulo(index, p), value, p),
                               std::uint64_t{0});
            }
        }
    }
}

/// The first two primes p = (u^2 + |D| v^2) / 4 near 2^61 with v = 1 or 2,
/// and their u.
std::vector<std::pair<std::uint64_t, std::uint64_t>> split_primes(std::uint64_t discriminant) {
    std::vector<std::pair<std::uint64_t, std::uint64_t>> primes;
    std::uint64_t u = square_root_floor(std::uint64_t{1} << 63) - 1000;
    while (primes.size() < 2) {
        for (std::uint64_t v = 1; v <= 2 && primes.size() < 2; ++v) {
            const std::uint64_t total = u * u + discriminant * v * v;
            if (total % 4 == 0 && test_support::is_prime_by_reference_test(total / 4)) {
                primes.emplace_back(total / 4, u);
            }
        }
        --u;
    }
    return primes;
}

/// Adds every root of the monic polynomial modulo the prime of the context to
/// roots, when the polynomial splits into distinct linear factors: for a
/// random shift delta, the roots r with r + delta a nonzero square divide
/// (X + delta)^((p - 1) / 2) - 1 and the others (X + delta)^((p - 1) / 2) + 1,
/// so two greatest common divisors split the polynomial in two. Leaves out
/// the roots of a part that does not split within 32 shifts.
void collect_roots(const ModularContext& context, const ModularPolynomial& polynomial, RandomGenerator& random,
                   std::vector<std::uint64_t>& roots) {
    namespace detail = prime_capacitor::detail;
    const std::size_t size = polynomial.size();
    if (size < 2) {
        return;
    }
    const std::uint64_t p = context.n()[0];
    if (size == 2) {
        Words root(1);
        context.subtract(Words(1, 0), polynomial[0], root);
        roots.push_back(to_64(detail::from_montgomery(context.arithmetic(), root.data())));
        return;
    }
    const Words exponent{(p - 1) / 2};
    for (unsigned attempt = 0; attempt < 32; ++attempt) {
        const Words shift = detail::to_montgomery(context.arithmetic(), words_of(random.next() % p));
        ModularPolynomial power = detail::power_of_linear(context, shift, exponent, polynomial);
        ModularPolynomial plus = power;
        context.subtract(power[0], context.one(), power[0]);
        context.add(plus[0], context.one(), plus[0]);
        const detail::PolynomialResult first = detail::polynomial_gcd(context, polynomial, power);
        const detail::PolynomialResult second = detail::polynomial_gcd(context, polynomial, plus);
        if (first.factor || second.factor || first.value.size() < 2 || second.value.size() < 2 ||
            first.value.size() + second.value.size() != size + 1) {
            continue;
        }
        collect_roots(context, first.value, random, roots);
        collect_roots(context, second.value, random, roots);
        return;
    }
}

/// For a table entry and a split prime p: the polynomial has h distinct roots
/// modulo p, and each gives a curve with p + 1 - t points for a trace t of
/// the discriminant.
void check_table_entry(std::size_t index, RandomGenerator& random) {
    namespace detail = prime_capacitor::detail;
    const detail::ClassPolynomialEntry& entry = detail::class_polynomial_entries()[index];
    const std::string name = "D=-" + std::to_string(entry.discriminant);
    for (const auto& [p, u] : split_primes(entry.discriminant)) {
        const ModularContext context(Words{p});
        const std::vector<std::uint64_t> coefficients = table_polynomial_modulo(index, p);
        // ### Find Every Root ###
        ModularPolynomial polynomial;
        for (const std::uint64_t value : coefficients) {
            polynomial.push_back(prime_capacitor::detail::to_montgomery(context.arithmetic(), words_of(value)));
        }
        std::vector<std::uint64_t> roots;
        collect_roots(context, polynomial, random, roots);
        for (const std::uint64_t root : roots) {
            CHECK_EQUAL_AT(name, evaluate_modulo(coefficients, root, p), std::uint64_t{0});
        }
        for (std::size_t first = 0; first < roots.size(); ++first) {
            for (std::size_t second = first + 1; second < roots.size(); ++second) {
                CHECK_AT(name + " distinct roots", roots[first] != roots[second]);
            }
        }
        CHECK_EQUAL_AT(name, roots.size(), std::size_t{entry.class_number});

        // ### Each Root Gives a Curve With a Known Number of Points ###
        std::vector<std::uint64_t> orders{p + 1 - u, p + 1 + u};
        if (entry.discriminant == 3 || entry.discriminant == 4) {
            // The other traces of the units: 2v for D = -4, (u +- 3v) / 2 for
            // D = -3. Listing all six (or four) is enough for this check.
            const std::uint64_t remainder = (4 * p - u * u) / entry.discriminant;
            const std::uint64_t v = square_root_floor(remainder);
            if (entry.discriminant == 4) {
                orders.push_back(p + 1 - 2 * v);
                orders.push_back(p + 1 + 2 * v);
            } else {
                const std::uint64_t big = (u + 3 * v) / 2;
                const std::uint64_t small = u > 3 * v ? (u - 3 * v) / 2 : (3 * v - u) / 2;
                orders.push_back(p + 1 - big);
                orders.push_back(p + 1 + big);
                orders.push_back(p + 1 - small);
                orders.push_back(p + 1 + small);
            }
        }
        for (const std::uint64_t root : roots) {
            std::uint64_t j = root;
            if (entry.invariant == detail::ClassInvariant::gamma2) {
                j = test_support::multiply_modulo(test_support::multiply_modulo(root, root, p), root, p);
            }
            std::uint64_t a = 0;
            std::uint64_t b = 0;
            if (j == 0) {
                b = 1;
            } else if (j == 1728 % p) {
                a = 1;
            } else {
                const std::uint64_t inverse = test_support::power_modulo((1728 % p + p - j) % p, p - 2, p);
                const std::uint64_t k = test_support::multiply_modulo(j, inverse, p);
                a = test_support::multiply_modulo(3, k, p);
                b = test_support::multiply_modulo(2, k, p);
            }
            // A random point: x until x^3 + a x + b is a square.
            for (unsigned attempt = 0; attempt < 100; ++attempt) {
                const std::uint64_t x = random.next() % p;
                const std::uint64_t value = test_support::add_modulo(
                    test_support::add_modulo(test_support::multiply_modulo(test_support::multiply_modulo(x, x, p), x, p),
                                             test_support::multiply_modulo(a, x, p), p),
                    b, p);
                if (value == 0 || legendre(value, p) != 1) {
                    continue;
                }
                const std::optional<Words> y = prime_capacitor::detail::square_root_modulo_prime(words_of(value), Words{p});
                CHECK_AT(name, y.has_value());
                if (!y) {
                    break;
                }
                const WeierstrassCurve curve(context, words_of(a));
                bool killed = false;
                for (const std::uint64_t order : orders) {
                    killed = killed || curve.multiply_jacobian(small_point(x, to_64(*y)), words_of(order)).outcome ==
                                           CurveOutcome::infinity;
                }
                CHECK_AT(name + " p=" + std::to_string(p) + " j=" + std::to_string(j), killed);
                break;
            }
        }
    }
}

void check_class_polynomials() {
    check_table_layout();
    RandomGenerator random(table_seed);
    const std::size_t step = test_support::long_tier() ? 1 : 10;
    for (std::size_t index = 0; index < prime_capacitor::detail::class_polynomial_count; index += step) {
        check_table_entry(index, random);
    }
}

// ### Root Finding ###

void check_root_finding() {
    RandomGenerator random(curve_seed + 1);
    const std::vector<bool> is_prime = test_support::sieve_below(1000);
    // Primes below 1,000 against an evaluation at every residue.
    for (std::uint64_t p = 5; p < 1000; p += 2) {
        if (!is_prime[static_cast<std::size_t>(p)] || p % 3 != 2) {
            continue;
        }
        const ModularContext context(Words{p});
        for (unsigned trial = 0; trial < 4; ++trial) {
            const std::size_t degree = 1 + static_cast<std::size_t>(random.next_below(std::min<std::uint64_t>(16, p - 1)));
            // A product of distinct linear factors, times X^2 - c for a
            // non-square c in odd trials, which has no root.
            std::vector<std::uint64_t> coefficients{1};
            std::vector<std::uint64_t> chosen;
            while (chosen.size() < degree) {
                const std::uint64_t root = random.next_below(p);
                bool repeated = false;
                for (const std::uint64_t other : chosen) {
                    repeated = repeated || other == root;
                }
                if (repeated) {
                    continue;
                }
                chosen.push_back(root);
                std::vector<std::uint64_t> product(coefficients.size() + 1, 0);
                for (std::size_t index = 0; index < coefficients.size(); ++index) {
                    product[index + 1] = (product[index + 1] + coefficients[index]) % p;
                    product[index] = (product[index] + (p - root) * coefficients[index]) % p;
                }
                coefficients = product;
            }
            if (trial % 2 == 1) {
                std::uint64_t non_square = 2;
                while (legendre(non_square, p) != -1) {
                    ++non_square;
                }
                std::vector<std::uint64_t> product(coefficients.size() + 2, 0);
                for (std::size_t index = 0; index < coefficients.size(); ++index) {
                    product[index + 2] = (product[index + 2] + coefficients[index]) % p;
                    product[index] = (product[index] + (p - non_square) * coefficients[index]) % p;
                }
                coefficients = product;
            }
            ModularPolynomial polynomial;
            for (const std::uint64_t value : coefficients) {
                polynomial.push_back(prime_capacitor::detail::to_montgomery(context.arithmetic(), words_of(value)));
            }
            std::vector<std::uint64_t> brute_force;
            for (std::uint64_t x = 0; x < p; ++x) {
                if (evaluate_modulo(coefficients, x, p) == 0) {
                    brute_force.push_back(x);
                }
            }
            CHECK_EQUAL(brute_force.size(), degree);
            const RootSearch found =
                prime_capacitor::detail::find_root(context, polynomial, [&random]() { return random.next(); }, 64);
            const std::string name = "p=" + std::to_string(p) + " degree=" + std::to_string(degree);
            if (trial % 2 == 0) {
                // Without the quadratic factor every root is linear, so one is
                // always found.
                CHECK_EQUAL_AT(name, static_cast<int>(found.outcome), static_cast<int>(RootSearch::Outcome::root));
            }
            if (found.outcome == RootSearch::Outcome::root) {
                bool listed = false;
                for (const std::uint64_t root : brute_force) {
                    listed = listed || root == to_64(found.value);
                }
                CHECK_AT(name, listed);
            }
        }
        // A polynomial without roots: X^2 - c for a non-square c.
        std::uint64_t non_square = 2;
        while (legendre(non_square, p) != -1) {
            ++non_square;
        }
        const ModularPolynomial no_roots{
            prime_capacitor::detail::to_montgomery(context.arithmetic(), words_of(p - non_square)),
            Words(1, 0), context.one()};
        CHECK_EQUAL(static_cast<int>(prime_capacitor::detail::find_root(context, no_roots,
                                                                         [&random]() { return random.next(); }, 8)
                                         .outcome),
                    static_cast<int>(RootSearch::Outcome::no_root));
    }
    // A prime near 2^61, for each degree from 1 to 16.
    const std::uint64_t p = 2305843009213693951u; // 2^61 - 1
    const ModularContext context(Words{p});
    for (std::size_t degree = 1; degree <= 16; ++degree) {
        std::vector<std::uint64_t> coefficients{1};
        std::vector<std::uint64_t> chosen;
        for (std::size_t index = 0; index < degree; ++index) {
            const std::uint64_t root = random.next() % p;
            chosen.push_back(root);
            std::vector<std::uint64_t> product(coefficients.size() + 1, 0);
            for (std::size_t position = 0; position < coefficients.size(); ++position) {
                product[position + 1] = test_support::add_modulo(product[position + 1], coefficients[position], p);
                product[position] = test_support::add_modulo(
                    product[position], test_support::multiply_modulo(p - root, coefficients[position], p), p);
            }
            coefficients = product;
        }
        ModularPolynomial polynomial;
        for (const std::uint64_t value : coefficients) {
            polynomial.push_back(prime_capacitor::detail::to_montgomery(context.arithmetic(), words_of(value)));
        }
        const RootSearch found =
            prime_capacitor::detail::find_root(context, polynomial, [&random]() { return random.next(); }, 64);
        CHECK_EQUAL_AT(degree, static_cast<int>(found.outcome), static_cast<int>(RootSearch::Outcome::root));
        bool listed = false;
        for (const std::uint64_t root : chosen) {
            listed = listed || root == to_64(found.value);
        }
        CHECK_AT(degree, listed);
    }
}

// ### The Prover ###

/// Runs the prover on a prime and checks its steps and its certificate text.
/// Returns the certificate, or an empty string when the prover did not
/// answer prime.
std::string check_prover_on_prime(const BigInteger& n, unsigned thread_count, std::uint64_t seed = 1) {
    prime_capacitor::EcppOptions options;
    options.thread_count = thread_count;
    options.seed = seed;
    const prime_capacitor::detail::EcppRun run =
        prime_capacitor::detail::prove_ecpp_unchecked(n.words(), options, thread_count, nullptr);
    const std::string name = n.bit_length() < 200 ? n.to_decimal() : std::to_string(n.bit_length()) + "-bit prime";
    CHECK_EQUAL_AT(name, static_cast<int>(run.result), static_cast<int>(ProofResult::prime));
    if (run.result != ProofResult::prime) {
        return std::string();
    }
    CHECK_EQUAL_AT(name, verify_steps(n, run.steps), std::string());
    const std::string text = prime_capacitor::detail::write_certificate(n, run.steps);
    CHECK_EQUAL_AT(name, check_certificate_text(text, n, run.steps), std::string());
    return text;
}

/// The largest number below 2^bits that has no prime factor below 100 and
/// passes the strong test to base 2. That is what the prover asks of its
/// input; the prover then proves it prime, which these tests check. It is
/// found this way because the bounded-base test of previous_prime takes most
/// of a second at 512 bits.
BigInteger largest_candidate_below_power_of_two(std::size_t bits) {
    BigInteger candidate = BigInteger::power_of_two(bits).minus(1);
    while (true) {
        bool has_small_factor = false;
        for (std::uint64_t divisor = 3; divisor < 100 && !has_small_factor; divisor += 2) {
            has_small_factor = candidate.modulo(BigInteger(divisor)).is_zero();
        }
        if (!has_small_factor && prime_capacitor::detail::passes_strong_test_to_base_2(candidate.words())) {
            return candidate;
        }
        candidate = candidate.minus(2);
    }
}

void check_prover() {
    constexpr std::size_t sizes[] = {65, 96, 128, 192, 256, 384, 512};
    for (const std::size_t bits : sizes) {
        check_prover_on_prime(largest_candidate_below_power_of_two(bits), 1);
    }
    check_prover_on_prime(mersenne_number(127), 1);
    check_prover_on_prime(mersenne_number(521), 2);

    // The certificate is the same for every thread count with a fixed seed,
    // and another seed gives other points.
    const BigInteger n = largest_candidate_below_power_of_two(256);
    const std::string one_thread = check_prover_on_prime(n, 1, 7);
    CHECK_EQUAL(check_prover_on_prime(n, 2, 7), one_thread);
    CHECK_EQUAL(check_prover_on_prime(n, 4, 7), one_thread);
    CHECK(check_prover_on_prime(n, 1, 8) != one_thread);
}

/// The largest number below 2^bits - offset_count * 2^(bits - 10) that has no
/// prime factor below 100 and passes the strong test to base 2.
BigInteger candidate_below_offset(std::size_t bits, std::uint64_t offset_count) {
    const BigInteger top = BigInteger::power_of_two(bits).minus(BigInteger::power_of_two(bits - 10).times(offset_count));
    BigInteger candidate = top.minus(1);
    while (true) {
        bool has_small_factor = false;
        for (std::uint64_t divisor = 3; divisor < 100 && !has_small_factor; divisor += 2) {
            has_small_factor = candidate.modulo(BigInteger(divisor)).is_zero();
        }
        if (!has_small_factor && prime_capacitor::detail::passes_strong_test_to_base_2(candidate.words())) {
            return candidate;
        }
        candidate = candidate.minus(2);
    }
}

/// The prime 79 * 8 * (product of the odd primes below 1000) + 1, of 1,388
/// bits. Every number from 2 to 1000 is a square modulo it; its least
/// non-square is 1013.
BigInteger prime_with_large_least_non_square() {
    BigInteger product(8 * 79);
    const std::vector<bool> is_prime = test_support::sieve_below(1000);
    for (std::uint64_t prime = 3; prime < 1000; prime += 2) {
        if (is_prime[static_cast<std::size_t>(prime)]) {
            product = product.times(prime);
        }
    }
    return product.plus(1);
}

void check_prover_long() {
    constexpr std::size_t sizes[] = {768, 1024};
    for (const std::size_t bits : sizes) {
        check_prover_on_prime(largest_candidate_below_power_of_two(bits), 1);
    }
    // 2^2048 - 1557 is the largest prime below 2^2048. Its proof starts with
    // D = -2280 = -3 * 5 * -19 * -8, which the genus test admits only when it
    // uses the prime discriminant -8 for the power of 2.
    check_prover_on_prime(BigInteger::power_of_two(2048).minus(1557), 4);
    // With the table of class numbers up to 16, the prover answers unknown
    // for some primes of these sizes, such as 2^1536 - 3453, the largest
    // prime below 2^1536, and candidate_below_offset(2048, 1): no curve order
    // of the table gives a usable q for them. The two numbers below are the
    // next numbers of the sequence of candidate_below_offset, which it
    // proves.
    check_prover_on_prime(candidate_below_offset(1536, 1), 1);
    check_prover_on_prime(candidate_below_offset(2048, 2), 4);
    // The curves of each step need a non-square; for this prime the least one
    // is above 1000.
    const BigInteger large_non_square = prime_with_large_least_non_square();
    CHECK_EQUAL(large_non_square.bit_length(), std::size_t{1388});
    for (std::uint64_t c = 2; c <= 1000; ++c) {
        CHECK_AT(c, prime_capacitor::detail::jacobi_symbol_of_words(Words{c}, large_non_square.words()) != -1);
    }
    check_prover_on_prime(large_non_square, 4);
    check_prover_on_prime(mersenne_number(607), 1);
    check_prover_on_prime(mersenne_number(1279), 2);
    // Proth primes 3 * 2^m + 1 up to 1,024 bits.
    constexpr std::size_t proth_exponents[] = {189, 201, 209, 276, 353, 408, 438, 534};
    for (const std::size_t m : proth_exponents) {
        check_prover_on_prime(proth_number(m), 1);
    }
}

// ### Composite Numbers ###

/// Fails unless the prover answers composite with a witness that checks, or
/// unknown, for an n that passes the strong test to base 2.
void check_composite_run(const BigInteger& n) {
    const std::string name = n.to_decimal();
    prime_capacitor::detail::EcppRun run;
    const std::string thrown = exception_thrown_by([&] {
        run = prime_capacitor::detail::prove_ecpp_unchecked(n.words(), prime_capacitor::EcppOptions{}, 1, nullptr);
    });
    CHECK_EQUAL_AT(name, thrown, std::string("no exception"));
    CHECK_AT(name, run.result != ProofResult::prime);
    if (run.result != ProofResult::composite) {
        return;
    }
    if (!run.factor.empty()) {
        const BigInteger factor = BigInteger::from_words(run.factor);
        CHECK_AT(name, factor.compare(BigInteger(1)) > 0 && factor.compare(n) < 0);
        CHECK_AT(name, n.modulo(factor).is_zero());
    } else {
        CHECK_AT(name, run.witness_base >= 2);
        CHECK_AT(name, !passes_strong_test(n, run.witness_base));
    }
}

void check_composites() {
    test_support::CsvRows rows;
    if (!test_support::load_dataset("test-vectors-big.csv", "value,isprime,previous-prime,next-prime,category", rows)) {
        return;
    }
    std::size_t checked = 0;
    for (const std::vector<std::string>& row : rows) {
        if (row[4] != "strong-pseudoprime" && row[4] != "carmichael") {
            continue;
        }
        const BigInteger n = BigInteger::from_decimal(row[0]);
        // The prover's contract asks for an odd n that passes the strong test
        // to base 2.
        if (n.is_even() || !passes_strong_test(n, 2)) {
            continue;
        }
        check_composite_run(n);
        ++checked;
    }
    CHECK(checked >= 5);
    // Strong pseudoprimes to every prime base up to 37 and up to 41 (Sorenson
    // and Webster), which pass the extra bases of the prover, so the down-run
    // runs on a composite number.
    check_composite_run(BigInteger::from_decimal("318665857834031151167461"));
    check_composite_run(BigInteger::from_decimal("3317044064679887385961981"));
}

// ### Backtracking, Budgets and Hooks ###

void check_hooks() {
    namespace detail = prime_capacitor::detail;
    const BigInteger n = largest_candidate_below_power_of_two(160);
    const detail::EcppRun plain = detail::prove_ecpp_unchecked(n.words(), prime_capacitor::EcppOptions{}, 1, nullptr);
    CHECK_EQUAL(static_cast<int>(plain.result), static_cast<int>(ProofResult::prime));
    if (plain.steps.size() < 3) {
        CHECK(plain.steps.size() >= 3);
        return;
    }
    const Words first_q = plain.steps[0].q.words();
    const Words second_q = plain.steps[1].q.words();

    // A rejected cofactor: the down-run takes another q at step 0.
    detail::EcppTestHooks reject;
    reject.reject_cofactor = [&first_q](std::size_t step, const Words& q) { return step == 0 && q == first_q; };
    const detail::EcppRun rejected = detail::prove_ecpp_unchecked(n.words(), prime_capacitor::EcppOptions{}, 1, &reject);
    CHECK_EQUAL(static_cast<int>(rejected.result), static_cast<int>(ProofResult::prime));
    CHECK(rejected.steps.empty() || rejected.steps[0].q.words() != first_q);
    CHECK_EQUAL(verify_steps(n, rejected.steps), std::string());

    // A failed up-run step: the prover goes back to the down-run at that
    // step and still finishes.
    detail::EcppStatistics statistics;
    detail::EcppTestHooks fail;
    fail.statistics = &statistics;
    fail.fail_up_run_step = [&second_q](std::size_t step, const Words&, const Words& q) {
        return step == 1 && q == second_q;
    };
    const detail::EcppRun failed = detail::prove_ecpp_unchecked(n.words(), prime_capacitor::EcppOptions{}, 2, &fail);
    CHECK_EQUAL(static_cast<int>(failed.result), static_cast<int>(ProofResult::prime));
    CHECK(statistics.up_run_failures >= 1);
    CHECK(statistics.backtracks >= 1);
    CHECK(failed.steps.size() < 2 || failed.steps[1].q.words() != second_q);
    CHECK_EQUAL(verify_steps(n, failed.steps), std::string());
    // The steps before the failed one stay as they were.
    CHECK(!failed.steps.empty() && failed.steps[0].q.words() == first_q);

    // Every step for the number first_q fails, as steps for a composite
    // number can. The prover gives that number up after its second failure
    // and takes another q at step 0, so the failures for one number do not
    // use up its backtracks.
    detail::EcppStatistics stuck_statistics;
    detail::EcppTestHooks stuck;
    stuck.statistics = &stuck_statistics;
    stuck.fail_up_run_step = [&first_q](std::size_t, const Words& number, const Words&) { return number == first_q; };
    const detail::EcppRun given_up = detail::prove_ecpp_unchecked(n.words(), prime_capacitor::EcppOptions{}, 2, &stuck);
    CHECK_EQUAL(static_cast<int>(given_up.result), static_cast<int>(ProofResult::prime));
    CHECK_EQUAL(stuck_statistics.up_run_failures, std::uint64_t{2});
    CHECK(given_up.steps.empty() || given_up.steps[0].q.words() != first_q);
    CHECK_EQUAL(verify_steps(n, given_up.steps), std::string());

    // Every cofactor of step 1 rejected: each number of step 1 is given up,
    // and the prover goes back until its limit and answers unknown.
    const BigInteger smaller = largest_candidate_below_power_of_two(128);
    detail::EcppStatistics exhausted_statistics;
    detail::EcppTestHooks exhaust;
    exhaust.statistics = &exhausted_statistics;
    exhaust.reject_cofactor = [](std::size_t step, const Words&) { return step == 1; };
    const detail::EcppRun exhausted =
        detail::prove_ecpp_unchecked(smaller.words(), prime_capacitor::EcppOptions{}, 1, &exhaust);
    CHECK_EQUAL(static_cast<int>(exhausted.result), static_cast<int>(ProofResult::unknown));
    CHECK(exhausted.steps.empty());
    CHECK(exhausted_statistics.backtracks >= 1);

    // A tiny work budget ends the down-run with unknown.
    detail::EcppTestHooks budget;
    budget.work_budget = 1;
    const detail::EcppRun out_of_work =
        detail::prove_ecpp_unchecked(n.words(), prime_capacitor::EcppOptions{}, 1, &budget);
    CHECK_EQUAL(static_cast<int>(out_of_work.result), static_cast<int>(ProofResult::unknown));
}

// ### The Certificate Writer ###

void check_writer() {
    namespace detail = prime_capacitor::detail;
    CertificateStep ecpp;
    ecpp.kind = CertificateStepKind::ecpp;
    ecpp.n = BigInteger::from_decimal("77482862946038708833");
    ecpp.a = BigInteger::from_decimal("68229687828960331792");
    ecpp.b = BigInteger(0);
    ecpp.m = BigInteger::from_decimal("77482862942051566610");
    ecpp.q = BigInteger::from_decimal("45847847894705069");
    ecpp.x = BigInteger::from_decimal("47796118116459351577");
    ecpp.y = BigInteger::from_decimal("63916104924829601451");
    CertificateStep pocklington;
    pocklington.kind = CertificateStepKind::pocklington;
    pocklington.n = BigInteger(97);
    pocklington.q = BigInteger(3);
    pocklington.a = BigInteger(5);
    CertificateStep small;
    small.kind = CertificateStepKind::small;
    small.n = BigInteger::from_decimal("45847847894705069");
    const std::string text = detail::write_certificate(ecpp.n, {ecpp, pocklington, small});
    const std::string expected = std::string("Prime Capacitor primality certificate\n"
                                             "version 1\n"
                                             "n 77482862946038708833\n"
                                             "# Written by Prime Capacitor ") +
                                 pc_version_string() +
                                 "\n"
                                 "step ecpp\n"
                                 "n 77482862946038708833\n"
                                 "a 68229687828960331792\n"
                                 "b 0\n"
                                 "m 77482862942051566610\n"
                                 "q 45847847894705069\n"
                                 "x 47796118116459351577\n"
                                 "y 63916104924829601451\n"
                                 "step pocklington\n"
                                 "n 97\n"
                                 "q 3\n"
                                 "a 5\n"
                                 "step small\n"
                                 "n 45847847894705069\n"
                                 "end\n";
    CHECK_EQUAL(text, expected);
    // The synthetic example of the format page is a valid chain.
    CHECK_EQUAL(verify_steps(ecpp.n, {ecpp, small}), std::string());

    // A list without a final small step is a defect in the caller.
    const std::string without_small =
        exception_thrown_by([&] { detail::write_certificate(ecpp.n, std::vector<CertificateStep>{ecpp}); });
    CHECK(without_small.rfind("InternalError", 0) == 0);
    const std::string small_first =
        exception_thrown_by([&] { detail::write_certificate(ecpp.n, std::vector<CertificateStep>{small, small}); });
    CHECK(small_first.rfind("InternalError", 0) == 0);
    CHECK(exception_thrown_by([&] { detail::write_certificate(ecpp.n, {}); }).rfind("InternalError", 0) == 0);
}

// ### Limits ###

void check_limits() {
    CHECK_EQUAL(prime_capacitor::maximum_certificate_bits, std::size_t{16384});
    CHECK_EQUAL(prime_capacitor::maximum_certificate_bits, std::size_t{PC_CERTIFICATE_MAX_BITS});

    // 2^16384 has 16,385 bits, one more than the proof accepts.
    const BigInteger too_large = BigInteger::power_of_two(16384);
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::prove_prime_ecpp(too_large); }),
                std::string("std::length_error"));
    prime_capacitor::EcppOptions options;
    options.thread_count = 2;
    CHECK_EQUAL(exception_thrown_by([&] { prime_capacitor::prove_prime_ecpp(too_large, options); }),
                std::string("std::length_error"));
}

// ### Composite Answers That Need No Curve ###

/// Fails unless the proof answers composite with no certificate.
void check_composite(const BigInteger& n) {
    const EcppProof proof = prime_capacitor::prove_prime_ecpp(n);
    CHECK_EQUAL_AT(n.to_decimal(), proof.result, ProofResult::composite);
    CHECK_AT(n.to_decimal(), proof.certificate.empty());
}

void check_composite_numbers() {
    check_composite(BigInteger(0));
    check_composite(BigInteger(1));
    check_composite(BigInteger(UINT64_MAX));
    check_composite(BigInteger::power_of_two(64));
    check_composite(BigInteger::power_of_two(16383));

    // The square of 2^64 - 59 fails the strong test to base 2.
    const BigInteger prime(prime_capacitor::largest_64_bit_prime);
    check_composite(prime.times(prime));
}

// ### Extended Tier ###

/// The time in which the prover must answer for any input up to 16,384
/// bits on the reference machine: 30 minutes.
constexpr double maximum_proof_seconds = 1800.0;

/// Runs the prover on a large prime and prints the time at once, so that the
/// times measured so far are kept when the output goes to a file and the run
/// stops early. The answer must be prime with steps that pass the verifier,
/// or unknown; never composite. It must come within maximum_proof_seconds.
void check_large_prime(const std::string& name, const BigInteger& n) {
    prime_capacitor::detail::EcppStatistics statistics;
    prime_capacitor::detail::EcppTestHooks hooks;
    hooks.statistics = &statistics;
    const auto start = std::chrono::steady_clock::now();
    const prime_capacitor::detail::EcppRun run =
        prime_capacitor::detail::prove_ecpp_unchecked(n.words(), prime_capacitor::EcppOptions{}, 1, &hooks);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK_AT(name, run.result != ProofResult::composite);
    CHECK_AT(name, seconds < maximum_proof_seconds);
    if (run.result == ProofResult::prime) {
        CHECK_EQUAL_AT(name, verify_steps(n, run.steps), std::string());
    }
    std::cout << "test-ecpp: " << name << ": "
              << (run.result == ProofResult::prime ? "prime" : "unknown") << " in " << seconds << " seconds, "
              << statistics.steps << " steps, " << statistics.backtracks << " backtracks, "
              << statistics.square_roots << " square roots, " << statistics.strong_tests << " strong tests."
              << std::endl;
}

/// The first number from a random odd start of this many bits that has no
/// prime factor below 2^16 and passes the strong test to base 2, which is
/// what the prover asks of its input. It is not proven prime here; the
/// prover either proves it or answers unknown.
BigInteger base_2_candidate_with_bits(RandomGenerator& random, std::size_t bits) {
    BigInteger start = random_with_bits(random, bits);
    if (start.is_even()) {
        start = start.plus(1);
    }
    const std::vector<bool> is_prime = test_support::sieve_below(1 << 16);
    constexpr std::size_t window = 40000;
    while (true) {
        // ### Sieve the Window start + 2i ###
        std::vector<bool> survives(window, true);
        for (std::uint64_t prime = 3; prime < is_prime.size(); prime += 2) {
            if (!is_prime[static_cast<std::size_t>(prime)]) {
                continue;
            }
            const std::uint64_t residue = start.modulo(BigInteger(prime)).to_uint64().value_or(0);
            // start + 2i = 0 (mod prime) for i = (prime - residue) / 2 mod prime.
            std::uint64_t first = (prime - residue) % prime;
            first = first % 2 == 0 ? first / 2 : (first + prime) / 2;
            for (std::uint64_t index = first; index < window; index += prime) {
                survives[static_cast<std::size_t>(index)] = false;
            }
        }
        for (std::size_t index = 0; index < window; ++index) {
            if (!survives[index]) {
                continue;
            }
            const BigInteger candidate = start.plus(2 * static_cast<std::uint64_t>(index));
            if (prime_capacitor::detail::passes_strong_test_to_base_2(candidate.words())) {
                return candidate;
            }
        }
        start = start.plus(2 * static_cast<std::uint64_t>(window));
    }
}

/// The large cases of the extended tier. Measured on one core in a Release
/// build with GCC 13, every case answered unknown: 3,072 bits in 12.5 s,
/// 4,096 bits in 3.9 s, 8,192 bits in 87 s, 16,384 bits in 240 s,
/// 2^4253 - 1 in 3.7 s and 2^4423 - 1 in 13 s. The whole extended tier,
/// with the search for each base-2 candidate and the long tier, took about
/// 11 minutes.
void check_extended() {
    RandomGenerator random(curve_seed + 2);
    constexpr std::size_t sizes[] = {3072, 4096, 8192, 16384};
    for (const std::size_t bits : sizes) {
        check_large_prime(std::to_string(bits) + "-bit number", base_2_candidate_with_bits(random, bits));
    }
    check_large_prime("2^4253 - 1", mersenne_number(4253));
    check_large_prime("2^4423 - 1", mersenne_number(4423));
}

void run_tests() {
    check_limits();
    check_composite_numbers();
    check_writer();
    check_curves_over_small_primes();
    check_curves_modulo_composite();
    check_large_symbols();
    check_prime_discriminants();
    check_symbols_and_cornacchia(quick_brute_force_limit, quick_brute_force_limit, 1);
    check_class_polynomials();
    check_root_finding();
    check_prover();
    check_composites();
    check_hooks();
    if (test_support::long_tier()) {
        check_symbols_and_cornacchia(long_brute_force_limit, long_brute_force_limit, 1);
        check_symbols_and_cornacchia(long_symbol_limit, long_brute_force_limit, 10);
        check_prover_long();
    }
    if (test_support::extended_tier()) {
        check_extended();
    }
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-ecpp", argument_count, arguments, run_tests);
}
