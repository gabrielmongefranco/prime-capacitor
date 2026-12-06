/*
This file is part of Prime Capacitor
apr-cl.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: The APR-CL test, the Jacobi sum test of Cohen and Lenstra, which
         proves a large odd number prime or composite without depending on
         the generalized Riemann hypothesis: the preliminary checks, the
         Jacobi sum test for each pair of primes, condition L_p with its
         search for extra primes, and the final trial division.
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

#include "apr-cl.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(PRIME_CAPACITOR_THREADS)
#  include <system_error>
#  include <thread>
#endif

#include "prime-capacitor/prime-capacitor.hpp"

#include "apr-cl-parameters.hpp"
#include "big-modular.hpp"
#include "big-number-arithmetic.hpp"
#include "big-primality.hpp"
#include "cyclotomic-ring.hpp"
#include "jacobi-sums.hpp"

// The test follows two papers:
//
// [CL84] H. Cohen and H. W. Lenstra, Jr., "Primality testing and Jacobi
//        sums", Mathematics of Computation 42 (1984), pages 297-330.
// [CL87] H. Cohen and A. K. Lenstra, "Implementation of a new primality
//        test", Mathematics of Computation 48 (1987), pages 103-121.
//
// Condition L_p follows [CL84] (12.1), steps (f), (h2), (h3), (i) and (j),
// for every prime p dividing t, including p = 2. [CL87] (1.3) checks only odd
// p there, because it settles p = 2 with a Lucas-Lehmer test that this code
// does not have. The test values of each pair follow [CL87] (1.3), steps
// (i1a) to (i1d), which correct the case p^k = 4 of [CL84]. A prime answer
// rests on the theorems of [CL84], sections 6 to 9, on condition L_p for
// every p dividing t ([CL84] (6.4)), and on the final trial division
// ([CL84] section 3). The generalized Riemann hypothesis bounds only the time
// of the search for extra primes ([CL84] Remark 11.4(a)); the search here has
// a fixed limit, and the answer is unknown when it runs out.

namespace prime_capacitor::detail {
namespace {

using Element = CyclotomicRing::Element;

// ### Constants ###

/// The most candidates q = 2 * m * p + 1 that the search for an extra prime
/// tries for each p, as [CL87] (1.3)(j) allows for its Fortran program.
constexpr unsigned extra_prime_attempts = 50;

/// The first odd m of the candidates q = 2 * m * p + 1. Every candidate is
/// then at most 2 * (9 + 2 * 49) * 13 + 1 = 2,783 for the listed t.
constexpr std::uint64_t first_extra_prime_multiplier = 9;

/// The smallest number of steps of the final trial division that is split
/// among several threads. Each part first computes a power of n modulo s,
/// which costs about as much as a few hundred steps.
constexpr std::uint64_t smallest_split_division = 4096;

/// The largest p^k of a pair, which is the largest order that CyclotomicRing
/// accepts. Every listed t has all of its prime powers at or below it.
constexpr std::uint64_t largest_pair_order = 64;

/// The index of a Jacobi sum that a pair does not use.
constexpr std::size_t no_sum = std::numeric_limits<std::size_t>::max();

// ### Small Helpers ###

/// base^exponent modulo modulus, for a modulus below 2^32, so that every
/// product fits in 64 bits.
std::uint64_t power_modulo_small(std::uint64_t base, std::uint64_t exponent, std::uint64_t modulus) noexcept {
    std::uint64_t result = 1 % modulus;
    base %= modulus;
    while (exponent != 0) {
        if ((exponent & 1u) != 0) {
            result = result * base % modulus;
        }
        base = base * base % modulus;
        exponent >>= 1;
    }
    return result;
}

/// n modulo a divisor from 1 to 2^32 - 1.
std::uint64_t remainder_small(const Words& n, std::uint64_t divisor) noexcept {
    return remainder_of_words(n.data(), n.size(), static_cast<std::uint32_t>(divisor));
}

/// The distinct primes that divide value, in increasing order.
std::vector<std::uint64_t> prime_divisors(std::uint64_t value) {
    std::vector<std::uint64_t> primes;
    for (const PrimeFactor& factor : prime_capacitor::factor(value)) {
        primes.push_back(factor.prime);
    }
    return primes;
}

/// True when x is in the set M of [CL87] (1.3)(i1d): x = 1 or 3 (mod 8).
bool in_power_of_2_set(std::uint64_t x) noexcept {
    return x % 8 == 1 || x % 8 == 3;
}

/// The message of every InternalError that a failed self-check throws.
std::string defect_message(const char* what) {
    return std::string("The APR-CL test found a defect in Prime Capacitor: ") + what +
           " Please report it. The bounded-base test and ECPP do not use this code.";
}

// ### Threads ###

#if defined(PRIME_CAPACITOR_THREADS)
/// Joins every thread in a list when it goes out of scope, after asking them
/// to stop, so that no thread outlives the values it reads, even when an
/// exception leaves the function that started them.
class ThreadJoiner {
public:
    ThreadJoiner(std::vector<std::thread>& threads, std::atomic<bool>& stop) noexcept
        : threads_(threads), stop_(stop) {}
    ThreadJoiner(const ThreadJoiner&) = delete;
    ThreadJoiner& operator=(const ThreadJoiner&) = delete;
    ~ThreadJoiner() {
        stop_.store(true, std::memory_order_relaxed);
        join_all();
    }

    void join_all() noexcept {
        for (std::thread& thread : threads_) {
            if (thread.joinable()) {
                thread.join();
            }
        }
    }

private:
    std::vector<std::thread>& threads_;
    std::atomic<bool>& stop_;
};
#endif

/// Runs body(worker) once on the calling thread, as worker 0, and once on
/// each of up to thread_count - 1 extra threads, as workers 1 and up. The
/// bodies share their work through counters of their own, so a thread that
/// the system cannot start leaves its work to the others. An exception in
/// any body sets stop and is thrown again here once every thread has been
/// joined.
template <typename Body>
void run_on_threads(unsigned thread_count, std::atomic<bool>& stop, Body&& body) {
#if defined(PRIME_CAPACITOR_THREADS)
    if (thread_count > 1) {
        std::vector<std::exception_ptr> errors(thread_count);
        const auto guarded = [&body, &errors, &stop](unsigned worker) noexcept {
            try {
                body(worker);
            } catch (...) {
                errors[worker] = std::current_exception();
                stop.store(true, std::memory_order_relaxed);
            }
        };
        std::vector<std::thread> threads;
        threads.reserve(thread_count - 1);
        {
            ThreadJoiner joiner(threads, stop);
            for (unsigned worker = 1; worker < thread_count; ++worker) {
                try {
                    threads.emplace_back(guarded, worker);
                } catch (const std::system_error&) {
                    break; // The threads that did start take the remaining work.
                }
            }
            guarded(0);
            joiner.join_all();
        }
        for (const std::exception_ptr& error : errors) {
            if (error) {
                std::rethrow_exception(error);
            }
        }
        return;
    }
#else
    // Without thread support every body runs here, and nothing sets stop.
    static_cast<void>(thread_count);
    static_cast<void>(stop);
#endif
    body(0u);
}

// ### Pairs And Their Jacobi Sums ###

/// One pair of the Jacobi sum tests: a prime q dividing s and a prime p
/// dividing q - 1, with k = v_p(q - 1), or with a smaller k for the pair of
/// an extra prime. The sums are indexes into the list of Jacobi sums: J =
/// j(chi, chi), and for p = 2 with k >= 3 also J^(3) = j(chi^2, chi) and
/// J^(*) = j(chi^(3 * 2^(k - 3)), chi^(2^(k - 3))), as in [CL87] (1.1)(b2b)
/// and (b2c).
struct Pair {
    std::uint64_t p = 0;
    unsigned k = 0;
    std::uint64_t q = 0;
    std::size_t sum = no_sum;
    std::size_t sum_3 = no_sum;
    std::size_t sum_star = no_sum;
};

/// The Jacobi sums to compute for a pair, in the order that the indexes of
/// Pair use.
std::vector<JacobiSumRequest> requests_for(std::uint64_t p, unsigned k) {
    std::vector<JacobiSumRequest> requests;
    const std::uint64_t order = cyclotomic_order(p, k);
    if (order == 2) {
        return requests; // [CL87] (1.3)(i1b) needs no Jacobi sum.
    }
    requests.push_back(JacobiSumRequest{p, k, 1, 1});
    if (p == 2 && k >= 3) {
        const std::uint64_t eighth = order / 8; // 2^(k - 3), so zeta^eighth is a primitive 8th root.
        requests.push_back(JacobiSumRequest{p, k, 2, 1});
        requests.push_back(JacobiSumRequest{p, k, 3 * eighth, eighth});
    }
    return requests;
}

/// n = u * p^k + v with 0 <= v < p^k, for the p^k up to largest_pair_order
/// that prepare was called for. The threads only read it.
struct Quotients {
    std::vector<Words> u;
    std::vector<std::uint64_t> v;
    std::vector<unsigned char> ready;

    explicit Quotients(const Words& n)
        : u(largest_pair_order + 1), v(largest_pair_order + 1, 0), ready(largest_pair_order + 1, 0), n_(n) {}

    void prepare(std::size_t order) {
        if (order > largest_pair_order) {
            throw InternalError(defect_message("a pair has a p^k above the largest ring order."));
        }
        if (ready[order] == 0) {
            Words quotient = n_;
            v[order] = divide_by_word(quotient, order);
            u[order] = std::move(quotient);
            ready[order] = 1;
        }
    }

private:
    const Words& n_;
};

/// The Jacobi sum test of one pair, [CL87] (1.3)(i1) and (i2b): builds the
/// test values j_0 and j_v, computes eta = j_0^u * j_v, and returns the h
/// with eta = zeta^h, or no value when eta is not a power of zeta, which
/// proves n composite. With reference true, every product uses
/// multiply_reference.
std::optional<std::uint64_t> jacobi_sum_test(const CyclotomicRing& ring, const Pair& pair,
                                             const std::vector<SmallCyclotomic>& sums, const Quotients& quotients,
                                             bool reference) {
    const std::uint64_t p = ring.prime();
    const std::size_t order = ring.order();
    if (quotients.ready[order] == 0) {
        throw InternalError(defect_message("a quotient of n by p^k was not prepared."));
    }
    const Words& u = quotients.u[order];
    const std::uint64_t v = quotients.v[order];
    const auto product = [&ring, reference](const Element& a, const Element& b) {
        Element result;
        if (reference) {
            ring.multiply_reference(a, b, result);
        } else {
            ring.multiply(a, b, result);
        }
        return result;
    };
    const auto as_integer = [&ring](std::uint64_t value) {
        SmallCyclotomic coefficients(ring.degree(), 0);
        coefficients[0] = static_cast<std::int64_t>(value);
        return ring.from_integers(coefficients);
    };

    // ### Test Values ###
    Element first;  // j_0.
    Element second; // j_v.
    if (order == 2) {
        // (i1b): j_0 = q and j_v = 1.
        first = as_integer(pair.q);
        second = ring.one();
    } else if (order == 4) {
        // (i1c): j_0 = J^2 * q, and j_v = 1 for v = 1 and J^2 for v = 3.
        const Element sum = ring.from_integers(sums[pair.sum]);
        const Element sum_squared = product(sum, sum);
        first = product(sum_squared, as_integer(pair.q));
        second = v == 1 ? ring.one() : sum_squared;
    } else {
        // (i1a) for odd p: the products of sigma_x^(-1)(J^x) and of
        // sigma_x^(-1)(J^floor(v x / p^k)) over the x from 1 to p^k with no
        // factor p. (i1d) for p = 2: the same with J^(3) * J in place of J and
        // x = 1 or 3 (mod 8), and with an extra factor (J^(*))^2 in j_v when v
        // is not 1 or 3 (mod 8).
        Element base = ring.from_integers(sums[pair.sum]);
        if (p == 2) {
            base = product(ring.from_integers(sums[pair.sum_3]), base);
        }
        std::vector<Element> powers(order);
        powers[0] = ring.one();
        powers[1] = base;
        for (std::size_t x = 2; x < order; ++x) {
            powers[x] = product(powers[x - 1], base);
        }
        bool have_terms = false;
        for (std::uint64_t x = 1; x < order; ++x) {
            const bool in_set = p == 2 ? in_power_of_2_set(x) : x % p != 0;
            if (!in_set) {
                continue;
            }
            const std::size_t floor_index = static_cast<std::size_t>(v * x / order);
            Element first_term = ring.inverse_automorphism(powers[static_cast<std::size_t>(x)], x);
            Element second_term = ring.inverse_automorphism(powers[floor_index], x);
            if (have_terms) {
                first = product(first, first_term);
                second = product(second, second_term);
            } else {
                first = std::move(first_term);
                second = std::move(second_term);
                have_terms = true;
            }
        }
        if (p == 2 && !in_power_of_2_set(v)) {
            const Element star = ring.from_integers(sums[pair.sum_star]);
            second = product(second, product(star, star));
        }
    }

    // ### eta = j_0^u * j_v ###
    const Element eta = product(ring.power(first, u, reference), second);
    return ring.root_of_unity_exponent(eta);
}

/// The arithmetic of one thread: its own Montgomery constants, whose working
/// memory must not be shared, and a ring for each p^k that it has used.
class PairWorker {
public:
    explicit PairWorker(const BigMontgomery& modulus) : modulus_(modulus) {}
    PairWorker(const PairWorker&) = delete;
    PairWorker& operator=(const PairWorker&) = delete;

    const CyclotomicRing& ring(std::uint64_t p, unsigned k) {
        for (const std::unique_ptr<CyclotomicRing>& existing : rings_) {
            if (existing->prime() == p && existing->exponent() == k) {
                return *existing;
            }
        }
        rings_.push_back(std::make_unique<CyclotomicRing>(p, k, modulus_));
        return *rings_.back();
    }

private:
    BigMontgomery modulus_;
    std::vector<std::unique_ptr<CyclotomicRing>> rings_;
};

/// The answer of the pair test, as the threads leave it.
struct PairOutcome {
    bool done = false;
    bool found = false;
    std::uint64_t h = 0;
};

// ### The Final Trial Division ###

/// The numbers r_i = n^i mod s of the final trial division, one step at a
/// time. A step allocates no memory, apart from the division of n by an r_i of
/// at most sqrt(n).
///
/// s is even, so it is split as s = 2^e * m with m odd. Modulo m, the step
/// is one Montgomery product with the Montgomery form of n mod m, which turns
/// a plain residue into the plain residue of the next power. Modulo 2^e, it
/// is one product of words. The Chinese remainder theorem joins the two parts
/// into r_i = a + m * ((b - a) * m^(-1) mod 2^e), where a is the part modulo m
/// and b the part modulo 2^e; this costs one product of m by a word. For the
/// tiny n that the test hooks allow, m can be 1, and then a is always 0.
class DivisionSequence {
public:
    /// What one step found.
    enum class Step { go_on, is_one, divides };

    /// The working values of one thread.
    struct State {
        std::optional<BigMontgomery> odd_modulus; // A copy for each thread, for its working memory.
        Words odd_part;            // r_i mod m, a plain residue of m.size() words.
        Word power_of_2_part = 0;  // r_i mod 2^e.
        Words joined;              // r_i, with one word more than m.
    };

    DivisionSequence(const Words& n, const Words& s, const Words& n_mod_s)
        : n_(n), s_(s), n_mod_s_(n_mod_s), square_root_(integer_square_root(n)) {
        // ### Split s = 2^e * m ###
        std::size_t twos = 0;
        while (((s[twos / 64] >> (twos % 64)) & 1u) == 0) {
            ++twos;
        }
        if (twos > 63) {
            throw InternalError(defect_message("the APR-CL number s has more than 63 factors 2."));
        }
        twos_ = static_cast<unsigned>(twos);
        mask_ = twos_ == 0 ? 0 : (Word{1} << twos_) - 1;
        odd_ = shift_right(s, twos);
        if (compare(odd_, Words{1}) > 0) {
            odd_modulus_.emplace(odd_.data(), odd_.size());
            n_montgomery_ = to_montgomery(*odd_modulus_, divide(n_mod_s, odd_).remainder);
        }
        n_low_ = n_mod_s.empty() ? 0 : n_mod_s[0] & mask_;
        odd_inverse_ = inverse_modulo_2_to_64(odd_[0]) & mask_;
    }

    State make_state() const {
        State state{odd_modulus_, Words(odd_.size(), 0), 0, Words(odd_.size() + 1, 0)};
        return state;
    }

    /// Sets the state to r_index = n^index mod s.
    void start(State& state, std::uint64_t index) const {
        const Words value = power_modulo(n_mod_s_, Words{index}, s_);
        Words odd_value = divide(value, odd_).remainder;
        odd_value.resize(odd_.size(), 0);
        state.odd_part = std::move(odd_value);
        state.power_of_2_part = value.empty() ? 0 : value[0] & mask_;
    }

    /// Moves to the next r_i and checks it: is_one when r_i = 1, divides when
    /// 1 < r_i <= sqrt(n) and r_i divides n, and go_on otherwise.
    Step next(State& state) const {
        const std::size_t k = odd_.size();
        bool odd_part_is_one = true; // Everything is 1 modulo m = 1.
        if (state.odd_modulus.has_value()) {
            state.odd_modulus->multiply(state.odd_part.data(), n_montgomery_.data(), state.odd_part.data());
            odd_part_is_one = state.odd_part[0] == 1;
        }
        state.power_of_2_part = (state.power_of_2_part * n_low_) & mask_;
        for (std::size_t i = 1; i < k && odd_part_is_one; ++i) {
            odd_part_is_one = state.odd_part[i] == 0;
        }
        if (odd_part_is_one && state.power_of_2_part == (1u & mask_)) {
            return Step::is_one;
        }
        // ### Join The Two Parts ###
        const Word multiplier = ((state.power_of_2_part - state.odd_part[0]) * odd_inverse_) & mask_;
        Word carry = 0;
        for (std::size_t i = 0; i < k; ++i) {
            state.joined[i] = multiply_add(odd_[i], multiplier, state.odd_part[i], carry, carry);
        }
        state.joined[k] = carry;
        std::size_t length = k + 1;
        while (length > 0 && state.joined[length - 1] == 0) {
            --length;
        }
        // ### Divide n Only When r_i <= sqrt(n) ###
        if (length > square_root_.size() ||
            (length == square_root_.size() && compare_words(state.joined.data(), square_root_.data(), length) > 0)) {
            return Step::go_on;
        }
        const Words divisor(state.joined.begin(), state.joined.begin() + static_cast<std::ptrdiff_t>(length));
        if (compare(divisor, Words{1}) > 0 && divide(n_, divisor).remainder.empty()) {
            return Step::divides;
        }
        return Step::go_on;
    }

private:
    const Words& n_;
    const Words& s_;
    const Words& n_mod_s_;
    Words square_root_;
    unsigned twos_ = 0;
    Word mask_ = 0;             // 2^e - 1.
    Words odd_;                 // m.
    std::optional<BigMontgomery> odd_modulus_; // Empty when m = 1.
    Words n_montgomery_;        // (n mod m) * R mod m.
    Word n_low_ = 0;            // n mod 2^e.
    Word odd_inverse_ = 0;      // m^(-1) mod 2^e.
};

// ### The Test ###

/// How the search for an extra prime ended for one p.
enum class ExtraSearch { condition_met, composite, exhausted };

/// The state of one run of the test.
class AprClRun {
public:
    AprClRun(const Words& n, unsigned thread_count, const AprClTestHooks* hooks)
        : n_(n), thread_count_(thread_count), hooks_(hooks),
          counts_(hooks != nullptr ? &hooks->counts : nullptr), quotients_(n),
          n_mod_4_(remainder_small(n, 4)) {}

    ProofResult run();

private:
    void count(std::uint64_t AprClBranchCounts::*counter) const noexcept {
        if (counts_ != nullptr) {
            ++(counts_->*counter);
        }
    }

    bool hook(bool AprClTestHooks::*setting) const noexcept { return hooks_ != nullptr && hooks_->*setting; }

    void choose_parameters_for_n();
    bool has_common_factor() const;
    void compute_sums();
    std::optional<ProofResult> run_pair_tests();
    std::optional<ProofResult> apply_condition_steps(const Pair& pair, std::uint64_t h);
    void count_test_values(const Pair& pair) const;
    ExtraSearch search_extra_prime(std::uint64_t p);
    std::optional<std::uint64_t> checked_pair_test(const Pair& pair, PairWorker& worker);
    bool passes_extra_check(const Words& base) const;
    ProofResult final_trial_division() const;

    const Words& n_;
    unsigned thread_count_;
    const AprClTestHooks* hooks_;
    AprClBranchCounts* counts_;
    Quotients quotients_;
    std::uint64_t n_mod_4_;
    AprClParameters parameters_;
    std::vector<std::uint64_t> primes_of_t_;
    std::vector<bool> condition_met_; // Condition L_p, by the index of p in primes_of_t_.
    std::vector<Pair> pairs_;
    std::vector<SmallCyclotomic> sums_;
    std::unique_ptr<BigMontgomery> ring_modulus_;
    std::unique_ptr<PairWorker> main_worker_;
};

void AprClRun::choose_parameters_for_n() {
    // ### Choose t ###
    std::uint64_t listed_t = hooks_ != nullptr ? hooks_->forced_t : 0;
    if (listed_t == 0) {
        listed_t = select_listed_t(n_);
        if (listed_t == 0) {
            throw InternalError(defect_message("the APR-CL test was given a number larger than every listed t covers."));
        }
    } else {
        // A forced t needs n above every prime of t * e(t), so that a common
        // factor proves n composite.
        std::uint64_t largest_prime = 0;
        for (const PrimePower& factor : factor_e_of_t(listed_t)) {
            largest_prime = std::max(largest_prime, factor.prime);
        }
        for (const std::uint64_t prime : prime_divisors(listed_t)) {
            largest_prime = std::max(largest_prime, prime);
        }
        if (compare(n_, Words{largest_prime}) <= 0) {
            throw InternalError(defect_message("the APR-CL test hooks forced a t with a prime factor of t * e(t) "
                                               "that is not below n."));
        }
        // The rings of the pairs and of the extra primes hold p^k up to
        // largest_pair_order, as every listed t does.
        for (const PrimeFactor& part : prime_capacitor::factor(listed_t)) {
            if (cyclotomic_order(part.prime, part.exponent) > largest_pair_order) {
                throw InternalError(defect_message("the APR-CL test hooks forced a t with a prime power above 64."));
            }
        }
    }

    // ### Choose s ###
    parameters_ = choose_parameters(n_, listed_t, hook(&AprClTestHooks::over_shrink_s));
    if (compare(square(parameters_.s), n_) <= 0) {
        throw InternalError(defect_message("the APR-CL number s does not satisfy s^2 > n after shrinking."));
    }
    primes_of_t_ = prime_divisors(parameters_.t);
    condition_met_.assign(primes_of_t_.size(), false);
}

bool AprClRun::has_common_factor() const {
    // n is larger than every prime of t * s, so a shared prime is a proper
    // factor of n.
    for (const std::uint64_t p : primes_of_t_) {
        if (remainder_small(n_, p) == 0) {
            return true;
        }
    }
    for (const PrimePower& factor : parameters_.s_factors) {
        if (remainder_small(n_, factor.prime) == 0) {
            return true;
        }
    }
    return false;
}

void AprClRun::compute_sums() {
    // One q at a time, so that at most one table of discrete logarithms
    // exists at a time.
    bool corrupted = false;
    for (const PrimePower& factor : parameters_.s_factors) {
        const std::uint64_t q = factor.prime;
        if (q == 2) {
            continue;
        }
        std::vector<JacobiSumRequest> requests;
        std::vector<Pair> new_pairs;
        for (const PrimeFactor& part : prime_capacitor::factor(q - 1)) {
            Pair pair;
            pair.p = part.prime;
            pair.k = part.exponent;
            pair.q = q;
            const std::vector<JacobiSumRequest> wanted = requests_for(part.prime, part.exponent);
            const std::size_t first_index = sums_.size() + requests.size();
            if (!wanted.empty()) {
                pair.sum = first_index;
            }
            if (wanted.size() == 3) {
                pair.sum_3 = first_index + 1;
                pair.sum_star = first_index + 2;
            }
            requests.insert(requests.end(), wanted.begin(), wanted.end());
            new_pairs.push_back(pair);
        }
        std::vector<SmallCyclotomic> sums = compute_jacobi_sums(q, requests);
        if (hook(&AprClTestHooks::corrupt_jacobi_sum) && !corrupted && !sums.empty()) {
            sums[0][0] += 1;
            corrupted = true;
        }
        if (!hook(&AprClTestHooks::skip_norm_check)) {
            for (std::size_t index = 0; index < sums.size(); ++index) {
                if (!has_norm(requests[index].p, requests[index].k, sums[index], q)) {
                    throw InternalError(defect_message("a Jacobi sum failed the check S * conj(S) = q."));
                }
            }
        }
        sums_.insert(sums_.end(), sums.begin(), sums.end());
        pairs_.insert(pairs_.end(), new_pairs.begin(), new_pairs.end());
    }
}

std::optional<std::uint64_t> AprClRun::checked_pair_test(const Pair& pair, PairWorker& worker) {
    const CyclotomicRing& ring = worker.ring(pair.p, pair.k);
    const std::optional<std::uint64_t> fast = jacobi_sum_test(ring, pair, sums_, quotients_, false);
    if (fast.has_value() && fast.value() % pair.p != 0) {
        return fast;
    }
    // A failed or weak answer is computed again with the reference arithmetic,
    // which shares none of the sums of the fast products. [CL87] Remark 3.5
    // reports that a number that passes the strong test but fails a Jacobi
    // sum test showed a defect every time.
    const std::optional<std::uint64_t> slow = jacobi_sum_test(ring, pair, sums_, quotients_, true);
    if (slow != fast) {
        throw InternalError(defect_message("the fast and the reference ring arithmetic disagree."));
    }
    return fast;
}

std::optional<ProofResult> AprClRun::run_pair_tests() {
    // ### Share The Pairs Among The Threads ###
    // The most expensive pairs go first, so that the threads finish together.
    std::vector<std::size_t> schedule(pairs_.size());
    for (std::size_t index = 0; index < schedule.size(); ++index) {
        schedule[index] = index;
    }
    std::stable_sort(schedule.begin(), schedule.end(), [this](std::size_t a, std::size_t b) {
        return cyclotomic_degree(pairs_[a].p, pairs_[a].k) > cyclotomic_degree(pairs_[b].p, pairs_[b].k);
    });
    std::vector<PairOutcome> outcomes(pairs_.size());
    for (const Pair& pair : pairs_) {
        quotients_.prepare(static_cast<std::size_t>(cyclotomic_order(pair.p, pair.k)));
    }
    // The calling thread uses the main worker. The copies for the other
    // threads are made before any thread starts.
    std::vector<std::unique_ptr<PairWorker>> helpers;
    helpers.reserve(thread_count_ - 1);
    for (unsigned worker = 1; worker < thread_count_; ++worker) {
        helpers.push_back(std::make_unique<PairWorker>(*ring_modulus_));
    }
    std::atomic<std::size_t> next{0};
    std::atomic<bool> stop{false};
    run_on_threads(thread_count_, stop, [&](unsigned worker) {
        PairWorker& arithmetic = worker == 0 ? *main_worker_ : *helpers[worker - 1];
        while (!stop.load(std::memory_order_relaxed)) {
            const std::size_t position = next.fetch_add(1, std::memory_order_relaxed);
            if (position >= schedule.size()) {
                return;
            }
            const std::size_t index = schedule[position];
            const Pair& pair = pairs_[index];
            const std::optional<std::uint64_t> h =
                jacobi_sum_test(arithmetic.ring(pair.p, pair.k), pair, sums_, quotients_, false);
            outcomes[index].found = h.has_value();
            outcomes[index].h = h.value_or(0);
            outcomes[index].done = true;
            if (!h.has_value()) {
                stop.store(true, std::memory_order_relaxed);
            }
        }
    });

    // ### A Failed Pair Proves n Composite ###
    // The joins order every write of the threads before these reads.
    for (std::size_t index = 0; index < pairs_.size(); ++index) {
        if (outcomes[index].done && !outcomes[index].found) {
            const Pair& pair = pairs_[index];
            const std::optional<std::uint64_t> slow =
                jacobi_sum_test(main_worker_->ring(pair.p, pair.k), pair, sums_, quotients_, true);
            if (slow.has_value()) {
                throw InternalError(defect_message("the fast and the reference ring arithmetic disagree."));
            }
            count(&AprClBranchCounts::composite_by_pair);
            return ProofResult::composite;
        }
    }

    // ### Condition L_p From The Pairs, In Pair Order ###
    for (std::size_t index = 0; index < pairs_.size(); ++index) {
        if (!outcomes[index].done) {
            throw InternalError(defect_message("a Jacobi sum test was not run."));
        }
        count_test_values(pairs_[index]);
        const std::optional<ProofResult> answer = apply_condition_steps(pairs_[index], outcomes[index].h);
        if (answer.has_value()) {
            return answer;
        }
    }
    return std::nullopt;
}

void AprClRun::count_test_values(const Pair& pair) const {
    const std::uint64_t order = cyclotomic_order(pair.p, pair.k);
    if (pair.p != 2) {
        count(&AprClBranchCounts::odd_prime_test_values);
    } else if (order == 2) {
        count(&AprClBranchCounts::order_2_test_values);
    } else if (order == 4) {
        count(n_mod_4_ == 1 ? &AprClBranchCounts::order_4_test_values_v1 : &AprClBranchCounts::order_4_test_values_v3);
    } else {
        count(&AprClBranchCounts::power_of_2_test_values);
    }
}

bool AprClRun::passes_extra_check(const Words& base) const {
    // base^((n - 1) / 2) = -1 modulo n.
    const Words n_minus_one = subtract(n_, Words{1});
    const Words half = shift_right(n_minus_one, 1);
    return compare(power_modulo(base, half, n_), n_minus_one) == 0;
}

std::optional<ProofResult> AprClRun::apply_condition_steps(const Pair& pair, std::uint64_t h) {
    const std::size_t p_index = static_cast<std::size_t>(
        std::find(primes_of_t_.begin(), primes_of_t_.end(), pair.p) - primes_of_t_.begin());
    if (p_index >= primes_of_t_.size()) {
        throw InternalError(defect_message("a pair has a prime p that does not divide t."));
    }
    const std::uint64_t order = cyclotomic_order(pair.p, pair.k);

    // (h2): h is not 0 modulo p, and p is odd, or p^k = 2 and n = 1 (mod 4).
    if (h % pair.p != 0 && (pair.p != 2 || (order == 2 && n_mod_4_ == 1))) {
        if (!condition_met_[p_index]) {
            count(&AprClBranchCounts::condition_met_by_pair);
        }
        condition_met_[p_index] = true;
    }
    // (h3): h is odd, p = 2, k >= 2, and L_2 is not met yet.
    if (h % 2 != 0 && pair.p == 2 && pair.k >= 2 && !condition_met_[p_index]) {
        const Words base = hook(&AprClTestHooks::square_extra_check_base) ? square(Words{pair.q}) : Words{pair.q};
        if (!passes_extra_check(base)) {
            count(&AprClBranchCounts::composite_by_extra_check);
            return ProofResult::composite;
        }
        count(&AprClBranchCounts::condition_met_by_extra_check);
        condition_met_[p_index] = true;
    }
    return std::nullopt;
}

ExtraSearch AprClRun::search_extra_prime(std::uint64_t p) {
    if (p != 2) {
        count(&AprClBranchCounts::extra_search_odd_p);
    } else if (n_mod_4_ == 1) {
        count(&AprClBranchCounts::extra_search_2_n_1_mod_4);
    } else {
        count(remainder_small(n_, 8) == 3 ? &AprClBranchCounts::extra_search_2_n_3_mod_8
                                          : &AprClBranchCounts::extra_search_2_n_7_mod_8);
    }
    // k = 2 when p = 2 and n = 3 (mod 4), and 1 otherwise ([CL84] (12.1)(j)).
    const unsigned k = p == 2 && n_mod_4_ == 3 ? 2 : 1;
    const unsigned attempts = hook(&AprClTestHooks::exhaust_extra_search) ? 0 : extra_prime_attempts;
    for (unsigned attempt = 0; attempt < attempts; ++attempt) {
        // ### Candidate q = 2 m p + 1 ###
        const std::uint64_t multiplier = first_extra_prime_multiplier + 2 * std::uint64_t{attempt};
        const std::uint64_t q = 2 * multiplier * p + 1;
        if (!prime_capacitor::is_prime(q)) {
            continue;
        }
        bool divides_s = false;
        for (const PrimePower& factor : parameters_.s_factors) {
            divides_s = divides_s || factor.prime == q;
        }
        if (divides_s) {
            continue;
        }
        // [CL84] (12.1)(i) assumes that n is far larger than q. A forced small
        // t can make n equal to q, which would give q | n for a prime n.
        if (n_.size() == 1 && n_[0] == q) {
            count(&AprClBranchCounts::extra_search_skipped_n);
            continue;
        }
        // For p = 2 every candidate 4m + 1 is 1 modulo 4, as (i) asks when
        // n = 3 (mod 4).
        const std::uint64_t n_mod_q = remainder_small(n_, q);
        if (n_mod_q == 0) {
            count(&AprClBranchCounts::composite_by_extra_divisor);
            return ExtraSearch::composite; // q is a prime below n that divides it.
        }
        if (power_modulo_small(n_mod_q, (q - 1) / p, q) == 1) {
            continue;
        }

        // ### The Jacobi Sum Test For (p^k, q) ###
        Pair pair;
        pair.p = p;
        pair.k = k;
        pair.q = q;
        const std::vector<JacobiSumRequest> requests = requests_for(p, k);
        if (!requests.empty()) {
            std::vector<SmallCyclotomic> sums = compute_jacobi_sums(q, requests);
            if (!hook(&AprClTestHooks::skip_norm_check) && !has_norm(p, k, sums[0], q)) {
                throw InternalError(defect_message("a Jacobi sum failed the check S * conj(S) = q."));
            }
            pair.sum = sums_.size();
            sums_.push_back(std::move(sums[0]));
        }
        count_test_values(pair);
        quotients_.prepare(static_cast<std::size_t>(cyclotomic_order(p, k)));
        const std::optional<std::uint64_t> h = checked_pair_test(pair, *main_worker_);
        // [CL84] Remark 11.4(b): for a prime n, h is not 0 modulo p.
        if (!h.has_value() || h.value() % p == 0) {
            count(&AprClBranchCounts::composite_by_extra_pair);
            return ExtraSearch::composite;
        }
        const std::optional<ProofResult> answer = apply_condition_steps(pair, h.value());
        if (answer.has_value()) {
            return ExtraSearch::composite;
        }
        const std::size_t p_index = static_cast<std::size_t>(
            std::find(primes_of_t_.begin(), primes_of_t_.end(), p) - primes_of_t_.begin());
        if (!condition_met_[p_index]) {
            throw InternalError(defect_message("an extra prime did not settle condition L_p."));
        }
        return ExtraSearch::condition_met;
    }
    count(&AprClBranchCounts::extra_search_exhausted);
    return ExtraSearch::exhausted;
}

ProofResult AprClRun::final_trial_division() const {
    // [CL84] (12.1), step 5. Every divisor r of n is n^i modulo s for some i
    // from 0 to t - 1. Since s^2 > n, the least prime factor of a composite n
    // is below s and so equals some r_i = n^i mod s, and only r_i <= sqrt(n)
    // need a division ([CL87] Remark 5.6).
    const Words& s = parameters_.s;
    const Words n_mod_s = divide(n_, s).remainder;
    if (compare(power_modulo(n_mod_s, Words{parameters_.t}, s), Words{1}) != 0) {
        throw InternalError(defect_message("n^t is not 1 modulo s, which Proposition 4.1 of [CL84] promises."));
    }
    const DivisionSequence sequence(n_, s, n_mod_s);
    const std::uint64_t steps = parameters_.t;

    // ### Split The Steps Into Parts ###
    // Each part starts from n^(first - 1) mod s. The parts are taken in
    // increasing order, and the answer is decided by the stop with the least
    // index i, so it does not depend on the threads.
    const std::uint64_t part_count =
        thread_count_ > 1 && steps >= smallest_split_division ? std::uint64_t{thread_count_} * 4 : 1;
    const std::uint64_t part_size = (steps + part_count - 1) / part_count;
    constexpr std::uint64_t no_stop = std::numeric_limits<std::uint64_t>::max();
    std::atomic<std::uint64_t> next_part{0};
    std::atomic<std::uint64_t> best_stop{no_stop};
    std::atomic<bool> stop{false};
    std::vector<std::uint64_t> part_stop(static_cast<std::size_t>(part_count), no_stop);
    std::vector<unsigned char> part_composite(static_cast<std::size_t>(part_count), 0);

    run_on_threads(thread_count_, stop, [&](unsigned /* worker */) {
        DivisionSequence::State state = sequence.make_state();
        while (!stop.load(std::memory_order_relaxed)) {
            const std::uint64_t part = next_part.fetch_add(1, std::memory_order_relaxed);
            const std::uint64_t first = part * part_size + 1;
            if (part >= part_count || first > steps || first > best_stop.load(std::memory_order_relaxed)) {
                return;
            }
            const std::uint64_t last = std::min(steps, first + part_size - 1);
            sequence.start(state, first - 1);
            for (std::uint64_t i = first; i <= last; ++i) {
                if ((i & 255u) == 0 && i > best_stop.load(std::memory_order_relaxed)) {
                    return;
                }
                const DivisionSequence::Step step = sequence.next(state);
                if (step != DivisionSequence::Step::go_on) {
                    part_stop[static_cast<std::size_t>(part)] = i;
                    part_composite[static_cast<std::size_t>(part)] = step == DivisionSequence::Step::divides ? 1 : 0;
                    std::uint64_t current = best_stop.load(std::memory_order_relaxed);
                    while (i < current && !best_stop.compare_exchange_weak(current, i, std::memory_order_relaxed)) {
                    }
                    break;
                }
            }
        }
    });

    // ### The Stop With The Least Index Decides ###
    for (std::size_t part = 0; part < part_stop.size(); ++part) {
        if (part_stop[part] != no_stop) {
            if (part_composite[part] != 0) {
                count(&AprClBranchCounts::composite_by_final_division);
                return ProofResult::composite;
            }
            count(&AprClBranchCounts::prime_by_final_division);
            return ProofResult::prime;
        }
    }
    throw InternalError(defect_message("the final trial division ended without reaching 1."));
}

ProofResult AprClRun::run() {
    const bool final_only = hook(&AprClTestHooks::skip_to_final_division);

    // ### Preliminary Checks ###
    if (!final_only && !passes_strong_test_to_base_2(n_)) {
        return ProofResult::composite;
    }
    if (perfect_power(n_).exponent > 1) {
        return ProofResult::composite;
    }
    choose_parameters_for_n();
    if (has_common_factor()) {
        count(&AprClBranchCounts::composite_by_common_factor);
        return ProofResult::composite;
    }
    if (final_only) {
        return final_trial_division();
    }

    // ### Condition L_p At The Start ###
    // [CL84] (12.1)(f): for odd p, L_p holds when n^(p-1) is not 1 modulo p^2
    // ([CL84] Proposition 7.18).
    for (std::size_t index = 0; index < primes_of_t_.size(); ++index) {
        const std::uint64_t p = primes_of_t_[index];
        if (p != 2 && power_modulo_small(remainder_small(n_, p * p), p - 1, p * p) != 1) {
            condition_met_[index] = true;
            count(&AprClBranchCounts::condition_met_at_start);
        }
    }

    // ### Jacobi Sums And The Pair Tests ###
    compute_sums();
    ring_modulus_ = std::make_unique<BigMontgomery>(make_ring_modulus(n_));
    main_worker_ = std::make_unique<PairWorker>(*ring_modulus_);
    if (const std::optional<ProofResult> answer = run_pair_tests()) {
        return answer.value();
    }

    // ### Extra Primes For Condition L_p ###
    for (std::size_t index = 0; index < primes_of_t_.size(); ++index) {
        if (condition_met_[index]) {
            continue;
        }
        const std::uint64_t p = primes_of_t_[index];
        const ExtraSearch outcome = search_extra_prime(p);
        if (outcome == ExtraSearch::composite) {
            return ProofResult::composite;
        }
        if (outcome == ExtraSearch::exhausted) {
            // A p-th power would be composite; section 3.4 has already ruled
            // that out, so this is a guard.
            if (exact_root(n_, static_cast<unsigned>(p)).has_value()) {
                return ProofResult::composite;
            }
            return ProofResult::unknown;
        }
    }

    // ### Final Trial Division ###
    return final_trial_division();
}

} // namespace

ProofResult prove_apr_cl(const std::vector<Word>& n, unsigned thread_count, const AprClTestHooks* hooks) {
    // ### Validate Inputs ###
    const bool odd_and_normalized = !n.empty() && n.back() != 0 && (n[0] & 1u) != 0;
    if (!odd_and_normalized || (n.size() == 1 && n[0] < 3)) {
        throw InternalError(defect_message("the APR-CL test was given an even number or one with a zero top word."));
    }
    if (thread_count == 0 || thread_count > maximum_thread_count) {
        throw InternalError(defect_message("the APR-CL test was given a thread count outside 1 to the maximum."));
    }
    if (hooks == nullptr && n.size() < 2) {
        throw InternalError(defect_message("the APR-CL test was given a number below 2^64 without test hooks."));
    }
    AprClRun run(n, thread_count, hooks);
    return run.run();
}

std::optional<std::uint64_t> apr_cl_pair_exponent(const std::vector<Word>& n, std::uint64_t p, unsigned k,
                                                  std::uint64_t q, bool reference) {
    // ### Validate Inputs ###
    const std::uint64_t order = k == 0 || p < 2 ? 0 : cyclotomic_order(p, k);
    const bool odd = !n.empty() && n.back() != 0 && (n[0] & 1u) != 0;
    if (!odd || order < 2 || order > 64 || q < 3 || q > std::numeric_limits<std::uint32_t>::max() ||
        (q - 1) % order != 0 || compare(n, Words{std::max(q, order)}) <= 0 || remainder_small(n, q) == 0) {
        throw std::invalid_argument("The APR-CL pair test needs an odd n above q and p^k, an odd prime q, and p^k "
                                    "dividing q - 1.");
    }

    // ### Jacobi Sums Of The Pair ###
    Pair pair;
    pair.p = p;
    pair.k = k;
    pair.q = q;
    std::vector<SmallCyclotomic> sums;
    const std::vector<JacobiSumRequest> requests = requests_for(p, k);
    if (!requests.empty()) {
        sums = compute_jacobi_sums(q, requests);
        for (std::size_t index = 0; index < sums.size(); ++index) {
            if (!has_norm(p, k, sums[index], q)) {
                throw InternalError(defect_message("a Jacobi sum failed the check S * conj(S) = q."));
            }
        }
        pair.sum = 0;
        if (sums.size() == 3) {
            pair.sum_3 = 1;
            pair.sum_star = 2;
        }
    }

    // ### The Test ###
    Quotients quotients(n);
    quotients.prepare(static_cast<std::size_t>(order));
    const BigMontgomery modulus = make_ring_modulus(n);
    const CyclotomicRing ring(p, k, modulus);
    return jacobi_sum_test(ring, pair, sums, quotients, reference);
}

} // namespace prime_capacitor::detail
