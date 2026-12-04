/*
This file is part of Prime Capacitor
test-primality-proof.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Tests of the public primality proofs for large numbers and of
         strict mode, which uses them: the thread counts they accept and
         refuse; the answers below 2^64; ECPP certificates, which the
         independent checker must accept, and the committed prover
         certificates, which the prover must write again byte for byte; the
         routing of strict mode through the special forms, APR-CL and ECPP,
         at and beyond their size limits, and the ProofNotFoundError that it
         throws when no proof decides; the strict searches; and the checks
         that let ECPP give prime only with an accepted certificate and
         composite only with evidence that holds. The long tier compares APR-CL, ECPP and
         the bounded-base test on large primes and checks every row of
         data/test-vectors-proofs.csv; the extended tier runs all three
         methods on every row and on two primes of 1,536 and 2,048 bits.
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

#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "big-primality.hpp"
#include "ecpp.hpp"
#include "prime-capacitor/prime-capacitor.hpp"
#include "test-support.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::CertificateProblem;
using prime_capacitor::Mode;
using prime_capacitor::ProofResult;
using prime_capacitor::detail::StrictRoutingHooks;

// ### Helpers ###

/// The message of the std::invalid_argument that operation throws, or a text
/// that says what happened instead.
template <typename Operation>
std::string invalid_argument_message(Operation&& operation) {
    try {
        operation();
        return "no exception";
    } catch (const std::invalid_argument& error) {
        return error.what();
    } catch (const std::exception& error) {
        return std::string("another exception: ") + error.what();
    }
}

/// The message of the ProofNotFoundError that operation throws, or an empty
/// text after a failed check when it throws nothing or something else.
template <typename Operation>
std::string proof_not_found_message(const std::string& label, Operation&& operation) {
    try {
        operation();
        test_support::report_failure(__FILE__, __LINE__, label, "No ProofNotFoundError was thrown.");
    } catch (const prime_capacitor::ProofNotFoundError& error) {
        ++test_support::counters().checks;
        return error.what();
    } catch (const std::exception& error) {
        test_support::report_failure(__FILE__, __LINE__, label,
                                     std::string("Another exception was thrown: ") + error.what());
    }
    return std::string();
}

/// True when text contains part.
bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

/// The Wagstaff number (2^p + 1) / 3. For a prime p above 3 it passes the
/// strong test to base 2 whether or not it is prime, because 2^((n - 1) / 2)
/// is -1 modulo n, and it has no factor below 2p + 1. It is neither a
/// Mersenne nor a Proth number, so strict mode needs a proof for it.
BigInteger wagstaff_number(std::size_t p) {
    return BigInteger::power_of_two(p).plus(1).divided_by(BigInteger(3));
}

/// 3 * 2^m + 1.
BigInteger proth_number(std::size_t m) {
    return BigInteger::power_of_two(m).times(3).plus(1);
}

/// (2^(kp) + 1) / (2^k + 1) for a power of two k and an odd prime p that
/// does not divide 2^k + 1. It has exactly k(p - 1) bits, so with p = 17 or
/// 257 it can have exactly 4,096 or 16,384 bits. Like a Wagstaff number,
/// which is the case k = 1, it passes the strong test to base 2 whether or
/// not it is prime: n - 1 = 2^k * d with p dividing the odd number d, so
/// 2^(k * d) = -1 modulo n. Its prime factors are 1 modulo 2kp, so it has no
/// factor below 1,024, and it is neither a Mersenne nor a Proth number.
BigInteger cyclotomic_number(std::size_t k, std::size_t p) {
    return BigInteger::power_of_two(k * p).plus(1).divided_by(BigInteger::power_of_two(k).plus(1));
}

/// True when n fails the strong test to base, which proves n composite. n is
/// odd and at least 5, and base is from 2 to n - 2. Written with public
/// BigInteger arithmetic only, so it shares no code with the proofs.
bool fails_strong_test(const BigInteger& n, std::uint64_t base) {
    const BigInteger n_minus_one = n.minus(1);
    std::size_t twos = 0;
    while (n_minus_one.shifted_right(twos).is_even()) {
        ++twos;
    }
    BigInteger x = prime_capacitor::power_modulo(BigInteger(base), n_minus_one.shifted_right(twos), n);
    if (x == BigInteger(1) || x == n_minus_one) {
        return false;
    }
    for (std::size_t round = 1; round < twos; ++round) {
        x = x.times(x).modulo(n);
        if (x == n_minus_one) {
            return false;
        }
    }
    return true;
}

/// The text of a file in data/, or an empty text after a failed check.
std::string read_data_file(const std::string& relative_path) {
    const std::string path = std::string(PRIME_CAPACITOR_TEST_DATA_DIRECTORY) + "/" + relative_path;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        test_support::report_failure(path.c_str(), 0, "",
                                     "The file cannot be opened. Restore it from the repository and run the test "
                                     "again.");
        return std::string();
    }
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

/// The certificate without its comment lines, which the format lets anyone
/// add, remove or change.
std::string without_comments(const std::string& certificate) {
    std::istringstream input(certificate);
    std::string result;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] != '#') {
            result += line + "\n";
        }
    }
    return result;
}

/// The number of step lines in a certificate.
std::size_t step_count(const std::string& certificate) {
    std::size_t count = 0;
    std::istringstream input(certificate);
    std::string line;
    while (std::getline(input, line)) {
        count += line.rfind("step ", 0) == 0 ? 1u : 0u;
    }
    return count;
}

/// Proves n with ECPP and, when it gives prime, checks the certificate with
/// both overloads of the checker. Returns the answer.
ProofResult checked_ecpp(const BigInteger& n, unsigned thread_count, const std::string& label) {
    prime_capacitor::EcppOptions options;
    options.thread_count = thread_count;
    const prime_capacitor::EcppProof proof = prime_capacitor::prove_prime_ecpp(n, options);
    if (proof.result == ProofResult::prime) {
        const prime_capacitor::CertificateCheck with_number =
            prime_capacitor::check_primality_certificate(proof.certificate, n);
        CHECK_AT(label, with_number.valid);
        CHECK_AT(label, with_number.n == n);
        const prime_capacitor::CertificateCheck without_number =
            prime_capacitor::check_primality_certificate(proof.certificate);
        CHECK_AT(label, without_number.valid);
        CHECK_AT(label, without_number.n == n);
        // The same certificate does not prove another number prime.
        const prime_capacitor::CertificateCheck other =
            prime_capacitor::check_primality_certificate(proof.certificate, n.plus(2));
        CHECK_EQUAL_AT(label, other.problem, CertificateProblem::wrong_number);
        CHECK_EQUAL_AT(label, other.line, std::uint64_t{3});
    } else {
        CHECK_AT(label, proof.certificate.empty());
    }
    return proof.result;
}

// ### Thread Counts ###

void check_thread_counts() {
    const BigInteger prime(prime_capacitor::largest_64_bit_prime);
    const unsigned too_many = prime_capacitor::maximum_thread_count + 1;

    // The proofs refuse a thread count above the maximum with the message
    // that is_prime gives.
    const std::string expected_message =
        invalid_argument_message([&] { prime_capacitor::is_prime(prime, Mode::standard, too_many); });
    CHECK(expected_message != "no exception");
    CHECK(expected_message.rfind("another exception", 0) != 0);
    CHECK_EQUAL(invalid_argument_message([&] { prime_capacitor::prove_prime_apr_cl(prime, too_many); }),
                expected_message);
    prime_capacitor::EcppOptions options;
    options.thread_count = too_many;
    CHECK_EQUAL(invalid_argument_message([&] { prime_capacitor::prove_prime_ecpp(prime, options); }),
                expected_message);

    // The thread count is checked before the size of the number.
    const BigInteger too_large = BigInteger::power_of_two(20000);
    CHECK_EQUAL(invalid_argument_message([&] { prime_capacitor::prove_prime_apr_cl(too_large, too_many); }),
                expected_message);
    CHECK_EQUAL(invalid_argument_message([&] { prime_capacitor::prove_prime_ecpp(too_large, options); }),
                expected_message);

    // Every count from all_processors (0) to the maximum is accepted.
    for (unsigned count = 0; count <= prime_capacitor::maximum_thread_count; ++count) {
        CHECK_EQUAL_AT("thread count " + std::to_string(count), prime_capacitor::prove_prime_apr_cl(prime, count),
                       ProofResult::prime);
    }
}

// ### Answers Below 2^64 ###

void check_small_inputs() {
    const std::uint64_t edge_values[] = {0,
                                         1,
                                         2,
                                         3,
                                         4,
                                         prime_capacitor::largest_64_bit_prime,
                                         prime_capacitor::largest_64_bit_prime + 2,
                                         UINT64_MAX};
    for (const std::uint64_t value : edge_values) {
        const BigInteger n(value);
        const ProofResult expected = prime_capacitor::is_prime(value) ? ProofResult::prime : ProofResult::composite;
        CHECK_EQUAL_AT(value, prime_capacitor::prove_prime_apr_cl(n), expected);
        const prime_capacitor::EcppProof proof = prime_capacitor::prove_prime_ecpp(n);
        CHECK_EQUAL_AT(value, proof.result, expected);
        if (proof.result == ProofResult::prime) {
            // A prime below 2^64 gets a certificate of one small step.
            CHECK_EQUAL_AT(value, step_count(proof.certificate), std::size_t{1});
            CHECK_AT(value, contains(proof.certificate, "step small\nn " + n.to_decimal() + "\nend\n"));
            CHECK_AT(value, prime_capacitor::check_primality_certificate(proof.certificate, n).valid);
        } else {
            CHECK_AT(value, proof.certificate.empty());
        }
    }

    // Strict mode keeps the 64-bit bounded-base test below 2^64.
    for (const std::uint64_t value : edge_values) {
        CHECK_EQUAL_AT(value, prime_capacitor::is_prime(BigInteger(value), Mode::strict),
                       prime_capacitor::is_prime(value, Mode::strict));
    }
}

// ### Certificates From End To End ###

void check_prover_certificate_file(std::size_t bits) {
    const std::string name = "certificates/prover-" + std::to_string(bits) + ".txt";
    const std::string committed = read_data_file(name);
    if (committed.empty()) {
        return;
    }
    const BigInteger n = *prime_capacitor::previous_prime(BigInteger::power_of_two(bits));
    const prime_capacitor::CertificateCheck check = prime_capacitor::check_primality_certificate(committed, n);
    CHECK_AT(name, check.valid);
    CHECK_EQUAL_AT(name, check.problem, CertificateProblem::none);

    // The prover writes the same certificate again with seed 1, apart from
    // the license lines of the committed file and the version comment.
    const prime_capacitor::EcppProof proof = prime_capacitor::prove_prime_ecpp(n);
    CHECK_EQUAL_AT(name, proof.result, ProofResult::prime);
    CHECK_EQUAL_AT(name, without_comments(proof.certificate), without_comments(committed));

    // Every thread count gives the same certificate.
    prime_capacitor::EcppOptions options;
    options.thread_count = 3;
    CHECK_EQUAL_AT(name, prime_capacitor::prove_prime_ecpp(n, options).certificate, proof.certificate);
}

void check_end_to_end() {
    // A 128-bit and a 256-bit prime, proven and checked.
    const BigInteger primes[] = {*prime_capacitor::previous_prime(BigInteger::power_of_two(128)),
                                 prime_capacitor::next_prime(BigInteger::power_of_two(255).plus(12345))};
    for (const BigInteger& prime : primes) {
        const std::string label = std::to_string(prime.bit_length()) + "-bit prime";
        CHECK_EQUAL_AT(label, checked_ecpp(prime, 1, label), ProofResult::prime);
        CHECK_EQUAL_AT(label, prime_capacitor::prove_prime_apr_cl(prime), ProofResult::prime);
    }

    // A different seed may choose other points, and the certificate still
    // passes.
    prime_capacitor::EcppOptions options;
    options.seed = 12345;
    const prime_capacitor::EcppProof seeded = prime_capacitor::prove_prime_ecpp(primes[1], options);
    CHECK_EQUAL(seeded.result, ProofResult::prime);
    CHECK(prime_capacitor::check_primality_certificate(seeded.certificate, primes[1]).valid);

    // A composite number that passes the strong test to base 2 is composite
    // for both proofs.
    const BigInteger pseudoprime = wagstaff_number(71);
    CHECK_EQUAL(prime_capacitor::prove_prime_apr_cl(pseudoprime), ProofResult::composite);
    CHECK_EQUAL(checked_ecpp(pseudoprime, 1, "(2^71 + 1) / 3"), ProofResult::composite);

    check_prover_certificate_file(256);
}

// ### Strict Mode ###

/// The rows of data/test-vectors-big.csv with their expected answers.
struct BigVector {
    BigInteger value;
    bool is_prime = false;
    BigInteger previous_prime;
    BigInteger next_prime;
};

std::vector<BigVector> read_big_vectors(std::size_t maximum_bits) {
    std::vector<BigVector> vectors;
    test_support::CsvRows rows;
    if (!test_support::load_dataset("test-vectors-big.csv", "value,isprime,previous-prime,next-prime,category",
                                    rows)) {
        return vectors;
    }
    for (const std::vector<std::string>& row : rows) {
        BigVector vector;
        vector.value = BigInteger::from_decimal(row[0], prime_capacitor::maximum_big_integer_bits);
        if (vector.value.bit_length() > maximum_bits) {
            continue;
        }
        vector.is_prime = row[1] == "1";
        vector.previous_prime = BigInteger::from_decimal(row[2], prime_capacitor::maximum_big_integer_bits);
        vector.next_prime = BigInteger::from_decimal(row[3], prime_capacitor::maximum_big_integer_bits);
        vectors.push_back(vector);
    }
    CHECK(vectors.size() >= 100);
    return vectors;
}

// Strict mode for a BigInteger equals APR-CL and the expected answers of the
// big test vectors, which the generator proved with the bounded-base test.
// The strict searches run on every search_sample_interval-th row.
constexpr std::size_t strict_vector_maximum_bits = 320;
constexpr std::size_t search_vector_maximum_bits = 256;
constexpr test_support::TierValue<std::size_t> search_sample_interval{8, 1};

void check_strict_on_vectors() {
    const std::vector<BigVector> vectors = read_big_vectors(strict_vector_maximum_bits);
    std::size_t index = 0;
    std::size_t searches = 0;
    for (const BigVector& vector : vectors) {
        const BigInteger& n = vector.value;
        const std::string label = n.to_decimal();
        CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::strict), vector.is_prime);
        CHECK_EQUAL_AT(label, prime_capacitor::prove_prime_apr_cl(n),
                       vector.is_prime ? ProofResult::prime : ProofResult::composite);
        if (n.bit_length() <= search_vector_maximum_bits && index++ % search_sample_interval.value() == 0) {
            CHECK_EQUAL_AT(label, prime_capacitor::next_prime(n, Mode::strict), vector.next_prime);
            CHECK_EQUAL_AT(label, prime_capacitor::previous_prime(n, Mode::strict), vector.previous_prime);
            ++searches;
        }
    }
    CHECK(searches >= 20);

    // Several threads give the same answers.
    const BigInteger mersenne_127 = BigInteger::power_of_two(127).minus(1);
    const BigInteger prime_above = prime_capacitor::next_prime(mersenne_127);
    for (const unsigned threads : {2u, 4u, prime_capacitor::all_processors}) {
        CHECK_EQUAL_AT(threads, prime_capacitor::is_prime(prime_above, Mode::strict, threads), true);
        CHECK_EQUAL_AT(threads, prime_capacitor::next_prime(mersenne_127, Mode::strict, threads), prime_above);
        CHECK_EQUAL_AT(threads, *prime_capacitor::previous_prime(prime_above, Mode::strict, threads),
                       *prime_capacitor::previous_prime(prime_above));
    }
}

/// Runs is_prime_strict with the hooks and returns its answer, or no value
/// after a failed check when it throws.
std::optional<bool> strict_answer(const BigInteger& n, StrictRoutingHooks& hooks) {
    try {
        return prime_capacitor::detail::is_prime_strict(n.words(), 1, &hooks);
    } catch (const std::exception& error) {
        test_support::report_failure(__FILE__, __LINE__, n.to_decimal(),
                                     std::string("An exception was thrown: ") + error.what());
    }
    return std::nullopt;
}

void check_strict_routing() {
    StrictRoutingHooks forced;
    forced.force_apr_cl_unknown = true;
    forced.force_ecpp_unknown = true;

    // ### Special Forms ###
    // Mersenne and Proth numbers are decided before any proof, so forcing
    // the proofs to unknown changes nothing and no proof is reached.
    CHECK_EQUAL(strict_answer(BigInteger::power_of_two(521).minus(1), forced), true);
    CHECK_EQUAL(strict_answer(BigInteger::power_of_two(257).minus(1), forced), false);
    CHECK_EQUAL(strict_answer(proth_number(534), forced), true);
    CHECK_EQUAL(strict_answer(proth_number(533), forced), false);
    CHECK_EQUAL(forced.apr_cl_calls, std::uint64_t{0});
    CHECK_EQUAL(forced.ecpp_calls, std::uint64_t{0});

    // Small factors and a failed base 2 are decided before any proof too.
    CHECK_EQUAL(strict_answer(BigInteger::power_of_two(100).plus(3), forced), false);
    CHECK_EQUAL(strict_answer(prime_capacitor::next_prime(BigInteger::power_of_two(100))
                                  .times(prime_capacitor::next_prime(BigInteger::power_of_two(90))),
                              forced),
                false);
    CHECK_EQUAL(forced.apr_cl_calls, std::uint64_t{0});

    // ### APR-CL Decides ###
    StrictRoutingHooks counted;
    CHECK_EQUAL(strict_answer(wagstaff_number(79), counted), true);
    CHECK_EQUAL(strict_answer(wagstaff_number(71), counted), false);
    CHECK_EQUAL(counted.apr_cl_calls, std::uint64_t{2});
    CHECK_EQUAL(counted.ecpp_calls, std::uint64_t{0});

    // ### ECPP Decides When APR-CL Has No Answer ###
    StrictRoutingHooks without_apr_cl;
    without_apr_cl.force_apr_cl_unknown = true;
    CHECK_EQUAL(strict_answer(wagstaff_number(127), without_apr_cl), true);
    CHECK_EQUAL(without_apr_cl.apr_cl_calls, std::uint64_t{1});
    CHECK_EQUAL(without_apr_cl.ecpp_calls, std::uint64_t{1});

    // ### No Proof Decides ###
    const BigInteger wagstaff_101 = wagstaff_number(101);
    StrictRoutingHooks both_unknown = forced;
    both_unknown.apr_cl_calls = 0;
    both_unknown.ecpp_calls = 0;
    const std::string small_message = proof_not_found_message(
        "(2^101 + 1) / 3", [&] { prime_capacitor::detail::is_prime_strict(wagstaff_101.words(), 1, &both_unknown); });
    CHECK(contains(small_message, "100 bits"));
    CHECK(contains(small_message, "APR-CL and ECPP"));
    CHECK_EQUAL(both_unknown.apr_cl_calls, std::uint64_t{1});
    CHECK_EQUAL(both_unknown.ecpp_calls, std::uint64_t{1});

    // Both limits are inclusive: a number of exactly maximum_apr_cl_bits
    // still reaches APR-CL, and one of exactly maximum_certificate_bits
    // still reaches ECPP.
    const BigInteger at_apr_cl_limit = cyclotomic_number(16, 257);
    CHECK_EQUAL(at_apr_cl_limit.bit_length(), std::size_t{prime_capacitor::maximum_apr_cl_bits});
    StrictRoutingHooks at_apr_cl_hooks = forced;
    at_apr_cl_hooks.apr_cl_calls = 0;
    at_apr_cl_hooks.ecpp_calls = 0;
    const std::string at_apr_cl_message = proof_not_found_message("(2^4112 + 1) / (2^16 + 1)", [&] {
        prime_capacitor::detail::is_prime_strict(at_apr_cl_limit.words(), 1, &at_apr_cl_hooks);
    });
    CHECK(contains(at_apr_cl_message, "4096 bits"));
    CHECK(contains(at_apr_cl_message, "APR-CL and ECPP"));
    CHECK_EQUAL(at_apr_cl_hooks.apr_cl_calls, std::uint64_t{1});
    CHECK_EQUAL(at_apr_cl_hooks.ecpp_calls, std::uint64_t{1});

    const BigInteger at_certificate_limit = cyclotomic_number(1024, 17);
    CHECK_EQUAL(at_certificate_limit.bit_length(), std::size_t{prime_capacitor::maximum_certificate_bits});
    StrictRoutingHooks at_certificate_hooks = forced;
    at_certificate_hooks.apr_cl_calls = 0;
    at_certificate_hooks.ecpp_calls = 0;
    const std::string at_certificate_message = proof_not_found_message("(2^17408 + 1) / (2^1024 + 1)", [&] {
        prime_capacitor::detail::is_prime_strict(at_certificate_limit.words(), 1, &at_certificate_hooks);
    });
    CHECK(contains(at_certificate_message, "16384 bits"));
    CHECK(contains(at_certificate_message, "APR-CL accepts at most 4,096 bits"));
    CHECK_EQUAL(at_certificate_hooks.apr_cl_calls, std::uint64_t{0});
    CHECK_EQUAL(at_certificate_hooks.ecpp_calls, std::uint64_t{1});

    // ECPP's composite answer is final. The composite (2^71 + 1) / 3 passes
    // base 2, and with APR-CL forced to unknown ECPP decides it.
    StrictRoutingHooks ecpp_only;
    ecpp_only.force_apr_cl_unknown = true;
    CHECK_EQUAL(strict_answer(wagstaff_number(71), ecpp_only), false);
    CHECK_EQUAL(ecpp_only.apr_cl_calls, std::uint64_t{1});
    CHECK_EQUAL(ecpp_only.ecpp_calls, std::uint64_t{1});

    // Above maximum_apr_cl_bits only ECPP is tried.
    const BigInteger wagstaff_4111 = wagstaff_number(4111);
    CHECK(wagstaff_4111.bit_length() > prime_capacitor::maximum_apr_cl_bits);
    StrictRoutingHooks without_ecpp;
    without_ecpp.force_ecpp_unknown = true;
    const std::string middle_message = proof_not_found_message("(2^4111 + 1) / 3", [&] {
        prime_capacitor::detail::is_prime_strict(wagstaff_4111.words(), 1, &without_ecpp);
    });
    CHECK(contains(middle_message, "4110 bits"));
    CHECK(contains(middle_message, "APR-CL accepts at most 4,096 bits"));
    CHECK_EQUAL(without_ecpp.apr_cl_calls, std::uint64_t{0});
    CHECK_EQUAL(without_ecpp.ecpp_calls, std::uint64_t{1});

    // Without the hooks forcing it, ECPP finds the composite (2^4111 + 1) / 3,
    // which passes base 2, so strict mode answers instead of throwing.
    StrictRoutingHooks natural_ecpp;
    CHECK_EQUAL(strict_answer(wagstaff_4111, natural_ecpp), false);
    CHECK_EQUAL(natural_ecpp.apr_cl_calls, std::uint64_t{0});
    CHECK_EQUAL(natural_ecpp.ecpp_calls, std::uint64_t{1});

    // Above maximum_certificate_bits no proof is tried, so a natural input
    // reaches ProofNotFoundError after the strong test to base 2 alone.
    const BigInteger wagstaff_16411 = wagstaff_number(16411);
    CHECK(wagstaff_16411.bit_length() > prime_capacitor::maximum_certificate_bits);
    StrictRoutingHooks nothing_forced;
    const std::string large_message = proof_not_found_message("(2^16411 + 1) / 3", [&] {
        prime_capacitor::detail::is_prime_strict(wagstaff_16411.words(), 1, &nothing_forced);
    });
    CHECK(contains(large_message, "16410 bits"));
    CHECK(contains(large_message, "more than 16,384 bits"));
    CHECK_EQUAL(nothing_forced.apr_cl_calls, std::uint64_t{0});
    CHECK_EQUAL(nothing_forced.ecpp_calls, std::uint64_t{0});

    // Standard mode never throws ProofNotFoundError; (2^101 + 1) / 3 is
    // prime. A Mersenne number of more than 16,384 bits is still decided in
    // strict mode.
    CHECK_EQUAL(prime_capacitor::is_prime(wagstaff_101, Mode::standard), true);
    CHECK_EQUAL(prime_capacitor::is_prime(BigInteger::power_of_two(19937).minus(1), Mode::strict), true);

    // ### Strict Searches ###
    // A search tests each candidate in turn, so the first candidate that no
    // proof decides ends it with ProofNotFoundError.
    const BigInteger start = BigInteger::power_of_two(200);
    StrictRoutingHooks search_hooks = forced;
    search_hooks.apr_cl_calls = 0;
    search_hooks.ecpp_calls = 0;
    proof_not_found_message("next prime after 2^200", [&] {
        prime_capacitor::detail::next_prime_routed(start, Mode::strict, 1, &search_hooks);
    });
    CHECK_EQUAL(search_hooks.apr_cl_calls, std::uint64_t{1});
    proof_not_found_message("previous prime before 2^200", [&] {
        prime_capacitor::detail::previous_prime_routed(start, Mode::strict, 1, &search_hooks);
    });
    CHECK_EQUAL(search_hooks.apr_cl_calls, std::uint64_t{2});
    CHECK_EQUAL(search_hooks.ecpp_calls, std::uint64_t{2});

    // Without hooks the searches find the same primes as in standard mode,
    // and the standard searches never reach the hooks.
    StrictRoutingHooks standard_hooks = forced;
    CHECK_EQUAL(prime_capacitor::detail::next_prime_routed(start, Mode::standard, 1, &standard_hooks),
                prime_capacitor::next_prime(start, Mode::strict));
    CHECK_EQUAL(*prime_capacitor::detail::previous_prime_routed(start, Mode::standard, 1, &standard_hooks),
                *prime_capacitor::previous_prime(start, Mode::strict));
    CHECK_EQUAL(standard_hooks.apr_cl_calls, std::uint64_t{0});
}

// ### Checks Of The ECPP Answers ###

/// True when operation throws InternalError. Any other outcome fails a check
/// and gives false.
template <typename Operation>
bool throws_internal_error(const std::string& label, Operation&& operation) {
    try {
        operation();
        test_support::report_failure(__FILE__, __LINE__, label, "No InternalError was thrown.");
    } catch (const prime_capacitor::InternalError&) {
        ++test_support::counters().checks;
        return true;
    } catch (const std::exception& error) {
        test_support::report_failure(__FILE__, __LINE__, label,
                                     std::string("Another exception was thrown: ") + error.what());
    }
    return false;
}

/// A certificate step of the given kind with the given n, q and a.
prime_capacitor::detail::CertificateStep step_of(prime_capacitor::detail::CertificateStepKind kind,
                                                  const BigInteger& n, const BigInteger& q = BigInteger(),
                                                  const BigInteger& a = BigInteger()) {
    prime_capacitor::detail::CertificateStep step;
    step.kind = kind;
    step.n = n;
    step.q = q;
    step.a = a;
    return step;
}

/// prove_prime_ecpp gives prime only for a certificate that the checker
/// accepts, and composite only with evidence that holds. The prover never
/// gives these functions bad input, so the tests give it to them directly.
void check_ecpp_answer_checks() {
    using prime_capacitor::detail::CertificateStep;
    using prime_capacitor::detail::CertificateStepKind;
    using prime_capacitor::detail::checked_ecpp_certificate;
    using prime_capacitor::detail::confirmed_ecpp_composite;
    using prime_capacitor::detail::EcppRun;

    // ### Certificates ###
    // A valid certificate gives prime, with the certificate text.
    const BigInteger small_prime = BigInteger::from_decimal("18446744073709551557");
    const prime_capacitor::EcppProof accepted =
        checked_ecpp_certificate(small_prime, {step_of(CertificateStepKind::small, small_prime)});
    CHECK_EQUAL(accepted.result, ProofResult::prime);
    CHECK(prime_capacitor::check_primality_certificate(accepted.certificate, small_prime).valid);

    // A certificate whose check would need more than the work limit gives
    // unknown and no text: 16 Pocklington steps of 4,933 digits.
    const BigInteger largest = BigInteger::from_decimal("1" + std::string(4932, '0'),
                                                        prime_capacitor::maximum_certificate_bits);
    std::vector<CertificateStep> heavy(16, step_of(CertificateStepKind::pocklington, largest, BigInteger(2),
                                                   BigInteger(2)));
    heavy.push_back(step_of(CertificateStepKind::small, BigInteger(2)));
    const prime_capacitor::EcppProof too_much_work = checked_ecpp_certificate(largest, heavy);
    CHECK_EQUAL(too_much_work.result, ProofResult::unknown);
    CHECK(too_much_work.certificate.empty());

    // Any other rejection is a defect: a small step for the composite
    // 2047, and a Pocklington step for 36893488147419103115, which is
    // divisible by 5.
    throws_internal_error("a certificate for 2047", [] {
        checked_ecpp_certificate(BigInteger(2047), {step_of(CertificateStepKind::small, BigInteger(2047))});
    });
    const BigInteger forged = BigInteger::from_decimal("36893488147419103115");
    throws_internal_error("a Pocklington certificate for a multiple of 5", [&] {
        checked_ecpp_certificate(forged, {step_of(CertificateStepKind::pocklington, forged, small_prime, BigInteger(2)),
                                          step_of(CertificateStepKind::small, small_prime)});
    });

    // ### Composite Answers ###
    // 234916529273020644337 = 59617 * 3940428556838161, and it fails the
    // strong test to base 2.
    const BigInteger composite = BigInteger::from_decimal("234916529273020644337");
    EcppRun with_factor;
    with_factor.result = ProofResult::composite;
    with_factor.factor = BigInteger(59617).words();
    CHECK_EQUAL(confirmed_ecpp_composite(composite, with_factor).result, ProofResult::composite);
    EcppRun with_base;
    with_base.result = ProofResult::composite;
    with_base.witness_base = 2;
    CHECK_EQUAL(confirmed_ecpp_composite(composite, with_base).result, ProofResult::composite);

    // A factor that does not divide n, 1, n itself, or a value with more
    // words than n is not evidence.
    for (const BigInteger& factor : {BigInteger(59618), BigInteger(1), composite, composite.times(composite)}) {
        EcppRun bad_factor = with_factor;
        bad_factor.factor = factor.words();
        throws_internal_error("the factor " + factor.to_decimal(),
                              [&] { confirmed_ecpp_composite(composite, bad_factor); });
    }

    // A base outside 2 to n - 2, or one to which n passes the strong test, is
    // not evidence. 2047 passes base 2, and 2^127 - 1 is prime.
    for (const std::uint64_t base : {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{2046}, std::uint64_t{2}}) {
        EcppRun bad_base = with_base;
        bad_base.witness_base = base;
        throws_internal_error("2047 with base " + std::to_string(base),
                              [&] { confirmed_ecpp_composite(BigInteger(2047), bad_base); });
    }
    EcppRun base_3 = with_base;
    base_3.witness_base = 3;
    CHECK_EQUAL(confirmed_ecpp_composite(BigInteger(2047), base_3).result, ProofResult::composite);
    throws_internal_error("2^127 - 1 with base 2",
                          [&] { confirmed_ecpp_composite(BigInteger::power_of_two(127).minus(1), with_base); });
}

// ### Long Tier ###

/// A row of data/test-vectors-proofs.csv.
struct ProofVector {
    BigInteger value;
    bool is_prime = false;
    std::string category;
};

std::vector<ProofVector> read_proof_vectors() {
    std::vector<ProofVector> vectors;
    test_support::CsvRows rows;
    if (!test_support::load_dataset("test-vectors-proofs.csv", "value,isprime,category", rows)) {
        return vectors;
    }
    for (const std::vector<std::string>& row : rows) {
        ProofVector vector;
        vector.value = BigInteger::from_decimal(row[0], prime_capacitor::maximum_big_integer_bits);
        vector.category = row[2];
        const bool known_flag = row[1] == "0" || row[1] == "1";
        const std::set<std::string> categories = {"constructed-prime-large", "strong-pseudoprime-large",
                                                  "composite-large"};
        CHECK_AT(row[0], known_flag);
        CHECK_AT(row[0], categories.count(vector.category) == 1);
        vector.is_prime = row[1] == "1";
        CHECK_EQUAL_AT(row[0], vector.is_prime, vector.category == "constructed-prime-large");
        vectors.push_back(vector);
    }
    CHECK_EQUAL(vectors.size(), std::size_t{15});
    return vectors;
}

/// The thread count for the long checks, so that they fit their budget on
/// computers with several processors. Every proof gives the same answer for
/// every thread count.
constexpr unsigned long_tier_threads = prime_capacitor::all_processors;

/// The bounded-base test runs only up to this size, because it takes about
/// 40 seconds for a 2,048-bit prime with the IFMA kernels and 4 minutes
/// without them.
constexpr std::size_t bounded_base_maximum_bits = 1024;

/// ECPP runs on the prime rows up to this size and on the 2,048-bit prime
/// row. The 1,792-bit row is proven by APR-CL alone.
constexpr std::size_t ecpp_maximum_bits = 1536;

/// The composite rows get APR-CL and ECPP up to this size.
constexpr std::size_t composite_proof_maximum_bits = 1536;

/// Confirms a composite row with a failed strong test to a base of at least
/// 3, from a fixed sequence of at most 20 bases. Returns true when a base
/// failed.
bool confirmed_composite(const BigInteger& n) {
    std::mt19937_64 random(20261202);
    for (int attempt = 0; attempt < 20; ++attempt) {
        const std::uint64_t base = 3 + random() % (UINT64_MAX - 3);
        if (fails_strong_test(n, base)) {
            return true;
        }
    }
    return false;
}

void check_proof_vectors() {
    const std::vector<ProofVector> vectors = read_proof_vectors();
    std::size_t checked = 0;
    for (const ProofVector& vector : vectors) {
        const BigInteger& n = vector.value;
        const std::size_t bits = n.bit_length();
        const std::string label = vector.category + " of " + std::to_string(bits) + " bits";
        const ProofResult expected = vector.is_prime ? ProofResult::prime : ProofResult::composite;
        std::cout << "Checking the " << label << "." << std::endl;

        if (vector.is_prime) {
            // Every prime row is proven by APR-CL, and by ECPP with a checked
            // certificate at the sizes ECPP reaches in the budget.
            CHECK_EQUAL_AT(label, prime_capacitor::prove_prime_apr_cl(n, long_tier_threads), expected);
            if (bits <= ecpp_maximum_bits || bits == 2048) {
                CHECK_EQUAL_AT(label, checked_ecpp(n, long_tier_threads, label), expected);
            }
        } else {
            // Every composite row fails the strong test to some base other
            // than 2, which proves it composite.
            CHECK_AT(label, confirmed_composite(n));
            if (bits <= composite_proof_maximum_bits && n.bit_length() <= prime_capacitor::maximum_apr_cl_bits) {
                CHECK_EQUAL_AT(label, prime_capacitor::prove_prime_apr_cl(n, long_tier_threads), expected);
                const ProofResult ecpp = checked_ecpp(n, long_tier_threads, label);
                CHECK_AT(label, ecpp != ProofResult::prime);
            }
        }
        if (bits <= bounded_base_maximum_bits) {
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime_bounded_base(n, long_tier_threads), vector.is_prime);
            // Standard and strict mode agree on these sizes.
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::standard, long_tier_threads), vector.is_prime);
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime(n, Mode::strict, long_tier_threads), vector.is_prime);
        }
        ++checked;
    }
    // Every row that was read was checked.
    CHECK_EQUAL(checked, vectors.size());
}

void check_large_agreement() {
    // previous_prime(2^1024) and the odd numbers next to it, with all three
    // methods.
    const BigInteger prime = *prime_capacitor::previous_prime(BigInteger::power_of_two(1024), Mode::standard,
                                                              long_tier_threads);
    const std::pair<BigInteger, const char*> neighbors[] = {
        {prime, "previous_prime(2^1024)"},
        {prime.minus(2), "previous_prime(2^1024) - 2"},
        {prime.minus(4), "previous_prime(2^1024) - 4"},
        {prime.plus(2), "previous_prime(2^1024) + 2"}};
    for (const auto& [n, label] : neighbors) {
        const bool expected = prime_capacitor::is_prime_bounded_base(n, long_tier_threads);
        CHECK_EQUAL_AT(label, expected, n == prime);
        CHECK_EQUAL_AT(label, prime_capacitor::prove_prime_apr_cl(n, long_tier_threads),
                       expected ? ProofResult::prime : ProofResult::composite);
        CHECK_EQUAL_AT(label, checked_ecpp(n, long_tier_threads, label),
                       expected ? ProofResult::prime : ProofResult::composite);
    }
    check_prover_certificate_file(512);
    check_prover_certificate_file(1024);
}

// ### Extended Tier ###

/// Every row of the proof test vectors with all three methods, and two
/// primes next to powers of two with their odd neighbors. ECPP may answer
/// unknown here, for example for 2^1536 - 3453, but never contradict the
/// others.
void check_extended() {
    for (const ProofVector& vector : read_proof_vectors()) {
        const BigInteger& n = vector.value;
        const std::string label = vector.category + " of " + std::to_string(n.bit_length()) + " bits";
        std::cout << "Checking the " << label << " with all three methods." << std::endl;
        const ProofResult expected = vector.is_prime ? ProofResult::prime : ProofResult::composite;
        CHECK_EQUAL_AT(label, prime_capacitor::is_prime_bounded_base(n, long_tier_threads), vector.is_prime);
        CHECK_EQUAL_AT(label, prime_capacitor::prove_prime_apr_cl(n, long_tier_threads), expected);
        const ProofResult ecpp = checked_ecpp(n, long_tier_threads, label);
        CHECK_AT(label, ecpp == expected || ecpp == ProofResult::unknown);
    }
    const std::pair<std::size_t, std::uint64_t> primes[] = {{1536, 3453}, {2048, 1557}};
    for (const auto& [bits, offset] : primes) {
        const BigInteger prime = BigInteger::power_of_two(bits).minus(offset);
        for (const BigInteger& n : {prime, prime.minus(2), prime.plus(2)}) {
            const std::string label = "2^" + std::to_string(bits) + " - " +
                                      BigInteger::power_of_two(bits).minus(n).to_decimal();
            std::cout << "Checking " << label << " with all three methods." << std::endl;
            const bool expected = n == prime;
            CHECK_EQUAL_AT(label, prime_capacitor::is_prime_bounded_base(n, long_tier_threads), expected);
            CHECK_EQUAL_AT(label, prime_capacitor::prove_prime_apr_cl(n, long_tier_threads),
                           expected ? ProofResult::prime : ProofResult::composite);
            const ProofResult ecpp = checked_ecpp(n, long_tier_threads, label);
            CHECK_AT(label, ecpp == (expected ? ProofResult::prime : ProofResult::composite) ||
                                ecpp == ProofResult::unknown);
        }
    }
}

void run_tests() {
    check_thread_counts();
    check_small_inputs();
    check_end_to_end();
    check_strict_on_vectors();
    check_strict_routing();
    check_ecpp_answer_checks();
    if (test_support::long_tier()) {
        check_large_agreement();
        check_proof_vectors();
    }
    if (test_support::extended_tier()) {
        check_extended();
    }
}

} // namespace

int main(int argument_count, char** arguments) {
    return test_support::run("test-primality-proof", argument_count, arguments, run_tests);
}
