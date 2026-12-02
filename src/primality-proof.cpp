/*
This file is part of Prime Capacitor
primality-proof.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: The public primality proofs for large numbers. prove_prime_apr_cl
         runs the APR-CL test, and prove_prime_ecpp runs elliptic curve
         primality proving, then writes its certificate and accepts it only
         after the independent checker does. Also holds the names and the
         messages of the problems that the checker reports.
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

#include "prime-capacitor/prime-capacitor.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "apr-cl.hpp"
#include "big-arithmetic.hpp"
#include "big-primality.hpp"
#include "certificate-writer.hpp"
#include "ecpp.hpp"

namespace prime_capacitor {
namespace {

// The size messages below state these limits as numbers of bits.
static_assert(maximum_apr_cl_bits == 4096, "update the bit count in the APR-CL size message");
static_assert(maximum_certificate_bits == 16384, "update the bit count in the ECPP size message");

// ### Checks Of The Answers ###

/// True when n is even. Zero counts as even.
bool is_even(const BigInteger& n) noexcept {
    const std::vector<std::uint64_t>& words = n.words();
    return words.empty() || (words[0] & 1u) == 0;
}

/// True when n fails the strong test (Miller-Rabin) to base, which proves n
/// composite. n must be odd and at least 5, and base from 2 to n - 2.
bool fails_strong_test(const BigInteger& n, std::uint64_t base) {
    const BigInteger n_minus_one = n.minus(1);
    const std::vector<std::uint64_t>& words = n_minus_one.words();

    // n - 1 = d * 2^s with d odd.
    std::size_t s = 0;
    std::size_t word_index = 0;
    while (words[word_index] == 0) {
        s += 64;
        ++word_index;
    }
    for (std::uint64_t word = words[word_index]; (word & 1u) == 0; word >>= 1) {
        ++s;
    }
    const BigInteger d = n_minus_one.shifted_right(s);

    BigInteger x = power_modulo(BigInteger(base), d, n);
    if (x.compare(BigInteger(1)) == 0 || x.compare(n_minus_one) == 0) {
        return false;
    }
    for (std::size_t round = 1; round < s; ++round) {
        x = x.times(x).modulo(n);
        if (x.compare(n_minus_one) == 0) {
            return false;
        }
    }
    return true;
}

/// True when factor is a proper divisor of n: 1 < factor < n and factor
/// divides n.
bool is_proper_divisor(const std::vector<detail::Word>& factor, const BigInteger& n) {
    // A factor with more words than n is too large, and is refused before it
    // is converted.
    if (factor.size() > n.words().size()) {
        return false;
    }
    const BigInteger divisor = BigInteger::from_words(factor);
    if (divisor.compare(BigInteger(1)) <= 0 || divisor.compare(n) >= 0) {
        return false;
    }
    return n.modulo(divisor).bit_length() == 0;
}

/// Writes the certificate for n with these steps and checks it with the
/// independent checker. A certificate that passes gives prime. A check that
/// cannot finish within its work limit gives unknown, because the proof
/// could not be confirmed. Any other rejection means that the prover and the
/// checker disagree, which is a defect, so it throws InternalError.
EcppProof checked_certificate(const BigInteger& n, const std::vector<detail::CertificateStep>& steps) {
    EcppProof proof;
    std::string text = detail::write_certificate(n, steps);
    const CertificateCheck check = check_primality_certificate(text, n);
    if (check.valid) {
        proof.result = ProofResult::prime;
        proof.certificate = std::move(text);
        return proof;
    }
    if (check.problem == CertificateProblem::too_much_work) {
        return proof;
    }
    throw InternalError(std::string("The certificate that the ECPP proof wrote failed the certificate check: ") +
                        certificate_problem_message(check.problem));
}

/// Confirms a composite answer of the prover with arithmetic of its own: a
/// proper divisor of n, or a base to which n fails the strong test. Throws
/// InternalError when the evidence does not hold, which is a defect.
EcppProof confirmed_composite(const BigInteger& n, const detail::EcppRun& run) {
    EcppProof proof;
    proof.result = ProofResult::composite;
    if (!run.factor.empty()) {
        if (!is_proper_divisor(run.factor, n)) {
            throw InternalError("The ECPP proof reported a factor that is not a proper divisor of the number.");
        }
        return proof;
    }
    const bool base_in_range = run.witness_base >= 2 && BigInteger(run.witness_base).compare(n.minus(2)) <= 0;
    if (!base_in_range || !fails_strong_test(n, run.witness_base)) {
        throw InternalError("The ECPP proof reported a composite number without a base that proves it.");
    }
    return proof;
}

} // namespace

// ### APR-CL ###

ProofResult prove_prime_apr_cl(const BigInteger& n) {
    return prove_prime_apr_cl(n, 1);
}

ProofResult prove_prime_apr_cl(const BigInteger& n, unsigned thread_count) {
    // ### Validate Inputs ###
    const unsigned threads = detail::threads_to_use(thread_count);
    if (n.bit_length() > maximum_apr_cl_bits) {
        throw std::length_error("The number has more than 4,096 bits, which is the largest size that the APR-CL "
                                "proof accepts. Use a smaller number, or prove_prime_ecpp.");
    }

    // ### Small And Even Numbers ###
    // Below 2^64 the fixed-base test is exact.
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        return is_prime(*small, Mode::standard) ? ProofResult::prime : ProofResult::composite;
    }
    if (is_even(n)) {
        return ProofResult::composite;
    }

    // ### Jacobi Sum Test ###
    return detail::prove_apr_cl(n.words(), threads, nullptr);
}

// ### ECPP ###

EcppProof prove_prime_ecpp(const BigInteger& n) {
    return prove_prime_ecpp(n, EcppOptions{});
}

EcppProof prove_prime_ecpp(const BigInteger& n, const EcppOptions& options) {
    // ### Validate Inputs ###
    const unsigned threads = detail::threads_to_use(options.thread_count);
    if (n.bit_length() > maximum_certificate_bits) {
        throw std::length_error("The number has more than 16,384 bits, which is the largest size that the ECPP "
                                "proof and its certificates accept. Use a smaller number.");
    }

    // ### Small Numbers ###
    // Below 2^64 the fixed-base test is exact, and a prime gets a certificate
    // of one small step.
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        if (!is_prime(*small, Mode::standard)) {
            EcppProof proof;
            proof.result = ProofResult::composite;
            return proof;
        }
        detail::CertificateStep step;
        step.kind = detail::CertificateStepKind::small;
        step.n = n;
        return checked_certificate(n, std::vector<detail::CertificateStep>{step});
    }

    // ### Quick Composite Checks ###
    if (is_even(n) || !detail::passes_strong_test_to_base_2(n.words())) {
        EcppProof proof;
        proof.result = ProofResult::composite;
        return proof;
    }

    // ### Chain Of Curves ###
    const detail::EcppRun run = detail::prove_ecpp_unchecked(n.words(), options, threads, nullptr);
    switch (run.result) {
    case ProofResult::prime:
        return checked_certificate(n, run.steps);
    case ProofResult::composite:
        return confirmed_composite(n, run);
    case ProofResult::unknown:
        break;
    }
    return EcppProof{};
}

// ### Certificate Problems ###

const char* certificate_problem_message(CertificateProblem problem) noexcept {
    switch (problem) {
    case CertificateProblem::none:
        return "The certificate is valid.";
    case CertificateProblem::too_large:
        return "The certificate is larger than 32 MiB, the most the checker reads.";
    case CertificateProblem::line_too_long:
        return "A line is longer than 5,000 bytes.";
    case CertificateProblem::bad_character:
        return "A line holds a byte that is not printable ASCII. Save the certificate with line "
               "feeds only, without tabs or carriage returns.";
    case CertificateProblem::missing_line_feed:
        return "The last line does not end with a line feed.";
    case CertificateProblem::wrong_header:
        return "The first two lines are not \"Prime Capacitor primality certificate\" and "
               "\"version 1\".";
    case CertificateProblem::unsupported_version:
        return "The certificate uses a format version that this checker does not read. Use a "
               "checker that supports that version.";
    case CertificateProblem::unexpected_line:
        return "A line is not allowed at this place in the certificate.";
    case CertificateProblem::bad_number:
        return "A number is not written as plain decimal digits without a sign or leading zeros.";
    case CertificateProblem::number_too_large:
        return "A number is larger than the checker accepts (16,384 bits, or 4,933 digits).";
    case CertificateProblem::missing_small_step:
        return "The chain of steps does not end with a small step.";
    case CertificateProblem::missing_end:
        return "The certificate does not end with the line \"end\".";
    case CertificateProblem::text_after_end:
        return "There is text after the line \"end\".";
    case CertificateProblem::too_much_work:
        return "Checking this certificate would take longer than the checker allows.";
    case CertificateProblem::wrong_number:
        return "The certificate is for a different number, or a step does not continue from the "
               "step before it.";
    case CertificateProblem::too_many_steps:
        return "The certificate has more steps than a valid one for this number can have.";
    case CertificateProblem::value_out_of_range:
        return "A value is outside the range that its step allows.";
    case CertificateProblem::not_coprime_to_6:
        return "An elliptic curve step is for a number divisible by 2 or 3.";
    case CertificateProblem::singular_curve:
        return "The curve of a step is singular for its number.";
    case CertificateProblem::point_not_on_curve:
        return "The point of a step is not on its curve.";
    case CertificateProblem::order_out_of_range:
        return "The curve order of a step is outside the range of Hasse's bound.";
    case CertificateProblem::q_does_not_divide_m:
        return "q does not divide the curve order m.";
    case CertificateProblem::q_too_large:
        return "The curve order m is less than twice q.";
    case CertificateProblem::q_too_small:
        return "q is not larger than (n^(1/4) + 1)^2.";
    case CertificateProblem::small_step_not_prime:
        return "The number of the small step is not prime.";
    case CertificateProblem::pocklington_failed:
        return "A Pocklington step does not prove its number prime.";
    case CertificateProblem::point_arithmetic_failed:
        return "The point arithmetic of a step needed an inverse that does not exist.";
    case CertificateProblem::point_order_wrong:
        return "The point of a step does not have the order that the step claims.";
    }
    return "This problem value is not one that Prime Capacitor uses. Check that the value came from a Prime "
           "Capacitor function.";
}

const char* certificate_problem_name(CertificateProblem problem) noexcept {
    switch (problem) {
    case CertificateProblem::none:
        return "none";
    case CertificateProblem::too_large:
        return "too_large";
    case CertificateProblem::line_too_long:
        return "line_too_long";
    case CertificateProblem::bad_character:
        return "bad_character";
    case CertificateProblem::missing_line_feed:
        return "missing_line_feed";
    case CertificateProblem::wrong_header:
        return "wrong_header";
    case CertificateProblem::unsupported_version:
        return "unsupported_version";
    case CertificateProblem::unexpected_line:
        return "unexpected_line";
    case CertificateProblem::bad_number:
        return "bad_number";
    case CertificateProblem::number_too_large:
        return "number_too_large";
    case CertificateProblem::missing_small_step:
        return "missing_small_step";
    case CertificateProblem::missing_end:
        return "missing_end";
    case CertificateProblem::text_after_end:
        return "text_after_end";
    case CertificateProblem::too_much_work:
        return "too_much_work";
    case CertificateProblem::wrong_number:
        return "wrong_number";
    case CertificateProblem::too_many_steps:
        return "too_many_steps";
    case CertificateProblem::value_out_of_range:
        return "value_out_of_range";
    case CertificateProblem::not_coprime_to_6:
        return "not_coprime_to_6";
    case CertificateProblem::singular_curve:
        return "singular_curve";
    case CertificateProblem::point_not_on_curve:
        return "point_not_on_curve";
    case CertificateProblem::order_out_of_range:
        return "order_out_of_range";
    case CertificateProblem::q_does_not_divide_m:
        return "q_does_not_divide_m";
    case CertificateProblem::q_too_large:
        return "q_too_large";
    case CertificateProblem::q_too_small:
        return "q_too_small";
    case CertificateProblem::small_step_not_prime:
        return "small_step_not_prime";
    case CertificateProblem::pocklington_failed:
        return "pocklington_failed";
    case CertificateProblem::point_arithmetic_failed:
        return "point_arithmetic_failed";
    case CertificateProblem::point_order_wrong:
        return "point_order_wrong";
    }
    return "unknown_problem";
}

} // namespace prime_capacitor
