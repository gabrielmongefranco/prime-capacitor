/*
This file is part of Prime Capacitor
primality-proof.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-19
Summary: C++17 interface for the primality proofs of large numbers: the APR-CL
         test, elliptic curve primality proving (ECPP) with a certificate, and
         the certificate checker.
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

#ifndef PRIME_CAPACITOR_PRIMALITY_PROOF_HPP
#define PRIME_CAPACITOR_PRIMALITY_PROOF_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "big-integer.hpp"
#include "prime-capacitor.h"

namespace prime_capacitor {

/// The answer of a primality proof. prime and composite are proven:
/// composite means that n is proven not to be prime, and 0 and 1 give
/// composite. unknown means that the method could neither prove nor
/// disprove primality within its limits, so the caller can try another
/// method. The values match the C enum pc_proof_result.
enum class ProofResult {
    composite = PC_PROOF_COMPOSITE,
    prime = PC_PROOF_PRIME,
    unknown = PC_PROOF_UNKNOWN
};

/// The largest input, in bits, that prove_prime_apr_cl accepts: 4,096.
inline constexpr std::size_t maximum_apr_cl_bits = PC_APR_CL_MAX_BITS;

/// The largest number, in bits, that prove_prime_ecpp accepts and that a
/// certificate can prove: 16,384.
inline constexpr std::size_t maximum_certificate_bits = PC_CERTIFICATE_MAX_BITS;

/// The longest certificate line, in bytes, not counting its line feed: 5,000.
inline constexpr std::size_t maximum_certificate_line_length = PC_CERTIFICATE_MAX_LINE_LENGTH;

/// The most decimal digits that a number in a certificate may have: 4,933,
/// the most that a number of maximum_certificate_bits bits has.
inline constexpr std::size_t maximum_certificate_digits = PC_CERTIFICATE_MAX_DIGITS;

/// The largest certificate, in bytes, that the checker reads: 33,554,432
/// (32 MiB).
inline constexpr std::size_t maximum_certificate_bytes = PC_CERTIFICATE_MAX_BYTES;

/// The most work, in the units that the certificate format page defines,
/// that the checker spends on one certificate: 268,435,456 (2^28). A
/// certificate that needs more is refused before any arithmetic, so that a
/// check cannot run for hours.
inline constexpr std::uint64_t maximum_certificate_work = PC_CERTIFICATE_MAX_WORK;

/// Proves n prime or composite with the Jacobi sum test of Cohen and Lenstra
/// (APR-CL). Its answers do not depend on the generalized Riemann
/// hypothesis. Inputs below 2^64 are answered by the fixed-base test, which
/// is exact there. Returns unknown only when the search for an extra prime
/// in the test runs out of candidates, which the documentation describes.
/// The answer is the same for every thread_count.
///
/// thread_count is as for is_prime: 1 for the calling thread only,
/// all_processors (0) for one thread per processor, and at most
/// maximum_thread_count. Throws std::invalid_argument when thread_count is
/// above maximum_thread_count, std::length_error when n has more than
/// maximum_apr_cl_bits bits, std::bad_alloc when memory runs out, and
/// InternalError only if the library detects a defect in itself.
PRIME_CAPACITOR_API ProofResult prove_prime_apr_cl(const BigInteger& n);
PRIME_CAPACITOR_API ProofResult prove_prime_apr_cl(const BigInteger& n, unsigned thread_count);

/// How prove_prime_ecpp works.
struct EcppOptions {
    /// The number of threads, as for prove_prime_apr_cl.
    unsigned thread_count = 1;
    /// Chooses the curve points and the order of some searches. The same n,
    /// seed and library version give the same certificate for every thread
    /// count.
    std::uint64_t seed = 1;
};

/// The result of prove_prime_ecpp. These two members are the whole answer, so
/// a composite result gives the caller no factor and no base.
struct EcppProof {
    ProofResult result = ProofResult::unknown;
    /// The certificate when result is prime, and empty otherwise. It has
    /// passed check_primality_certificate for n.
    std::string certificate;
};

/// Proves n prime with elliptic curve primality proving and writes a
/// certificate that check_primality_certificate accepts. Returns prime only
/// after its own certificate passes that check. A composite result holds no
/// evidence: a number below 2^64 gets the answer of the fixed-base test, and
/// a larger even number or one that fails the strong test to base 2 is
/// composite from that test alone. When the chain of curves reports a
/// composite number, the library checks its factor, or the base to which n
/// fails the strong test, before the function returns. Returns unknown when
/// it cannot finish within its built-in limits. With the built-in table of
/// class polynomials this is the usual answer above about 3,000 bits, and it
/// can come after minutes of work; the documentation gives measured times.
///
/// Throws std::invalid_argument when options.thread_count is above
/// maximum_thread_count, std::length_error when n has more than
/// maximum_certificate_bits bits, std::bad_alloc when memory runs out, and
/// InternalError only if the library detects a defect in itself.
PRIME_CAPACITOR_API EcppProof prove_prime_ecpp(const BigInteger& n);
PRIME_CAPACITOR_API EcppProof prove_prime_ecpp(const BigInteger& n, const EcppOptions& options);

// ### Constructed Primes ###

/// The smallest size that construct_prime builds.
inline constexpr std::size_t minimum_constructed_prime_bits = PC_CONSTRUCTED_PRIME_MIN_BITS;

/// A prime that the library built, together with the certificate that proves
/// it. The certificate is in the format of the certificate format page, and
/// check_primality_certificate accepts it.
struct ConstructedPrime {
    /// The prime, of exactly the requested number of bits.
    BigInteger prime;
    /// The text that proves it.
    std::string certificate;
};

/// Builds a prime of exactly this many bits, from minimum_constructed_prime_bits
/// to maximum_certificate_bits, together with its certificate.
///
/// Proving a number somebody else chose is expensive; choosing a number
/// together with the evidence that proves it is cheap. The construction grows
/// a chain of primes in which each one proves the next by Pocklington's
/// theorem, so the certificate is a few kilobytes and checks in milliseconds,
/// where an elliptic-curve certificate for the same size is far larger.
///
/// The result depends only on bits and seed, and is the same on every
/// platform, so the same pair always gives the same prime. That also means it
/// is a public value: anyone who knows the seed can rebuild it. Never use a
/// constructed prime as a secret key, as a factor of an RSA modulus, or as
/// any other value that has to stay secret. The library does not read the
/// operating system's generator for cryptographic use and makes no claim of
/// secrecy. A program that needs a secret prime must draw it from a library
/// written for key generation.
///
/// Every result is checked with the library's own certificate checker before
/// it is returned, as the elliptic-curve proof does.
///
/// Throws std::invalid_argument when bits is outside the range, std::bad_alloc
/// when memory runs out, and InternalError when a self-check fails.
PRIME_CAPACITOR_API ConstructedPrime construct_prime(std::size_t bits, std::uint64_t seed);

/// Why the checker rejected a certificate. The values match the C enum
/// pc_certificate_problem. The certificate format page gives the order in
/// which the checker looks for them.
enum class CertificateProblem {
    none = PC_CERTIFICATE_VALID,
    too_large = PC_CERTIFICATE_TOO_LARGE,
    line_too_long = PC_CERTIFICATE_LINE_TOO_LONG,
    bad_character = PC_CERTIFICATE_BAD_CHARACTER,
    missing_line_feed = PC_CERTIFICATE_MISSING_LINE_FEED,
    wrong_header = PC_CERTIFICATE_WRONG_HEADER,
    unsupported_version = PC_CERTIFICATE_UNSUPPORTED_VERSION,
    unexpected_line = PC_CERTIFICATE_UNEXPECTED_LINE,
    bad_number = PC_CERTIFICATE_BAD_NUMBER,
    number_too_large = PC_CERTIFICATE_NUMBER_TOO_LARGE,
    missing_small_step = PC_CERTIFICATE_MISSING_SMALL_STEP,
    missing_end = PC_CERTIFICATE_MISSING_END,
    text_after_end = PC_CERTIFICATE_TEXT_AFTER_END,
    too_much_work = PC_CERTIFICATE_TOO_MUCH_WORK,
    wrong_number = PC_CERTIFICATE_WRONG_NUMBER,
    too_many_steps = PC_CERTIFICATE_TOO_MANY_STEPS,
    value_out_of_range = PC_CERTIFICATE_VALUE_OUT_OF_RANGE,
    not_coprime_to_6 = PC_CERTIFICATE_NOT_COPRIME_TO_6,
    singular_curve = PC_CERTIFICATE_SINGULAR_CURVE,
    point_not_on_curve = PC_CERTIFICATE_POINT_NOT_ON_CURVE,
    order_out_of_range = PC_CERTIFICATE_ORDER_OUT_OF_RANGE,
    q_does_not_divide_m = PC_CERTIFICATE_Q_DOES_NOT_DIVIDE_M,
    q_too_large = PC_CERTIFICATE_Q_TOO_LARGE,
    q_too_small = PC_CERTIFICATE_Q_TOO_SMALL,
    small_step_not_prime = PC_CERTIFICATE_SMALL_STEP_NOT_PRIME,
    pocklington_failed = PC_CERTIFICATE_POCKLINGTON_FAILED,
    point_arithmetic_failed = PC_CERTIFICATE_POINT_ARITHMETIC_FAILED,
    point_order_wrong = PC_CERTIFICATE_POINT_ORDER_WRONG
};

// The C values run from 0 without gaps, so tables can be indexed by them.
static_assert(PC_CERTIFICATE_VALID == 0, "the C values of pc_certificate_problem must start at 0");
static_assert(static_cast<int>(CertificateProblem::point_order_wrong) + 1 == PC_CERTIFICATE_PROBLEM_COUNT,
              "every pc_certificate_problem value must have a CertificateProblem value");

/// The verdict of check_primality_certificate.
struct CertificateCheck {
    /// True when the certificate proves that n is prime.
    bool valid = false;
    /// none when valid is true, and otherwise the first problem found.
    CertificateProblem problem = CertificateProblem::none;
    /// The 1-based line of the problem, or 0 for a problem with the whole
    /// text, such as its size.
    std::uint64_t line = 0;
    /// The number that the certificate proves prime. Set only when valid.
    BigInteger n;
};

/// Checks that a certificate proves n prime. The text is untrusted input:
/// the checker enforces every size limit before it converts a number or does
/// any arithmetic, and the verdict never contains bytes of the text. Returns
/// valid only when every check of the certificate format passes and the
/// certificate is for n. A check that cannot be completed counts as failed.
///
/// The work is limited by maximum_certificate_work; the documentation gives
/// the measured time of the largest certificate that the limit allows.
/// Throws std::bad_alloc when memory runs out, and InternalError only if the
/// library detects a defect in itself. Never throws because of the text.
PRIME_CAPACITOR_API CertificateCheck check_primality_certificate(std::string_view text, const BigInteger& n);

/// As above, for a caller that does not know n beforehand, such as the
/// command-line checker. The proven number is in CertificateCheck::n. A
/// caller that knows n must use the overload above, so that a valid
/// certificate for another number is not mistaken for one for n.
PRIME_CAPACITOR_API CertificateCheck check_primality_certificate(std::string_view text);

/// A short English sentence that says what the problem is and what to do.
/// Returns a sentence for an unknown value too. Never throws.
PRIME_CAPACITOR_API const char* certificate_problem_message(CertificateProblem problem) noexcept;

/// The name of the problem in lowercase with underscores, such as
/// "point_not_on_curve", for programs that read the command-line checker's
/// output. Returns "unknown_problem" for an unknown value. Never throws.
PRIME_CAPACITOR_API const char* certificate_problem_name(CertificateProblem problem) noexcept;

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_PRIMALITY_PROOF_HPP
