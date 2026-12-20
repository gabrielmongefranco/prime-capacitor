/*
This file is part of Prime Capacitor
prime-construction.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-19
Last Modified: 2026-12-19
Summary: Builds a prime of a requested size together with the certificate
         that proves it, by growing a chain of primes in which each one
         proves the next through Pocklington's theorem.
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
#include "big-arithmetic.hpp"
#include "certificate-writer.hpp"
#include "seeded-sequence.hpp"
#include "small-tables.hpp"

namespace prime_capacitor {

namespace {

using detail::SeededSequence;

/// The bases that a link tries, in order. Each one costs about one modular
/// power with an exponent as long as the number, and for a prime n the first
/// base succeeds unless a^((n - 1) / q) happens to be 1, which holds for a
/// fraction 1 / q of the bases.
constexpr std::uint64_t link_bases[] = {2, 3, 5, 7, 11, 13, 17, 19};

/// The sizes of the chain, from the requested size down to the base prime.
/// Each step takes a little more than half of the bits, so that the proven
/// prime q of the next size satisfies (q + 1)^2 > n and leaves an even
/// multiplier of at least 2. A chain of 16,384 bits has ten entries.
std::vector<std::size_t> chain_sizes(std::size_t bits) {
    std::vector<std::size_t> sizes{bits};
    while (sizes.back() > 64) {
        sizes.push_back((sizes.back() + 1) / 2 + 1);
    }
    return sizes;
}

/// A prime of exactly this many bits, from 2 to 64, chosen by the sequence.
/// The search starts at a seeded offset and wraps, so every prime of that
/// size can come up.
std::uint64_t seeded_prime_of_bits(std::size_t bits, SeededSequence& random) {
    const std::uint64_t low = std::uint64_t{1} << (bits - 1);
    const std::uint64_t high = bits == 64 ? ~std::uint64_t{0} : ((std::uint64_t{1} << bits) - 1);
    const std::uint64_t span = high - low + 1;
    const std::uint64_t offset = random.next() % span;
    for (std::uint64_t tried = 0; tried < span; ++tried) {
        const std::uint64_t candidate = low + ((offset + tried) % span);
        if (is_prime(candidate, Mode::standard)) {
            return candidate;
        }
    }
    throw InternalError("The construction found no prime of the requested size below 2^64.");
}

/// True when a small prime divides n and is smaller than n, which rules the
/// candidate out before any modular power is computed.
bool has_small_divisor(const BigInteger& n) {
    const std::vector<std::uint64_t>& words = n.words();
    for (std::size_t index = 0; index < detail::small_prime_count; ++index) {
        const std::uint32_t prime = detail::small_prime_list.values[index];
        if (detail::remainder_of_words(words.data(), words.size(), prime) == 0) {
            return true;
        }
    }
    return false;
}

/// x - 1 modulo n, for an x below n.
BigInteger one_less_modulo(const BigInteger& x, const BigInteger& n) {
    return x.bit_length() == 0 ? n.minus(1) : x.minus(1);
}

/// One link of the chain: the first n = h * q + 1 of the requested size, in
/// the seeded search order over even h, that one of the bases proves prime.
///
/// Pocklington's theorem: if a^(n - 1) = 1 modulo n and gcd(a^((n - 1) / q) -
/// 1, n) = 1 for a prime q dividing n - 1 with (q + 1)^2 > n, then n is
/// prime. Here (n - 1) / q is h, so the two powers are a^h and that value
/// raised to q, whose exponents together come to about the size of n.
struct ChainLink {
    BigInteger n;
    std::uint64_t base = 0;
};

ChainLink find_link(const BigInteger& q, std::size_t bits, SeededSequence& random) {
    const BigInteger low = BigInteger::power_of_two(bits - 1);
    const BigInteger high = BigInteger::power_of_two(bits).minus(1);
    // h * q lies between low - 1 and high - 1, and h is even so that n is odd.
    BigInteger first = low.minus(1).plus(q).minus(1).divided_by(q);
    BigInteger last = high.minus(1).divided_by(q);
    if (first.words()[0] % 2 != 0) {
        first = first.plus(1);
    }
    if (last.words()[0] % 2 != 0) {
        last = last.minus(1);
    }
    if (first.compare(last) > 0) {
        throw InternalError("The construction found no multiplier of the requested size for this link.");
    }
    const BigInteger count = last.minus(first).divided_by(BigInteger(2)).plus(1);
    // A seeded starting point inside the range, built from as many words as
    // the range needs so that every multiplier can come up.
    BigInteger start(0);
    for (std::size_t word = 0; word <= count.words().size(); ++word) {
        start = start.plus(BigInteger(random.next()).times(BigInteger::power_of_two(64 * word)));
    }
    start = start.modulo(count);

    BigInteger step = start;
    for (BigInteger tried(0); tried.compare(count) < 0; tried = tried.plus(1)) {
        const BigInteger h = first.plus(step.times(BigInteger(2)));
        const BigInteger n = h.times(q).plus(1);
        step = step.plus(1);
        if (step.compare(count) >= 0) {
            step = BigInteger(0);
        }
        if (n.bit_length() != bits || has_small_divisor(n)) {
            continue;
        }
        for (const std::uint64_t base : link_bases) {
            const BigInteger a(base);
            const BigInteger x = power_modulo(a, h, n);
            if (power_modulo(x, q, n) != BigInteger(1)) {
                break; // n is composite; no base will prove it.
            }
            if (gcd(one_less_modulo(x, n), n) == BigInteger(1)) {
                ChainLink link;
                link.n = n;
                link.base = base;
                return link;
            }
            // The greatest common divisor is n, so this base proves nothing
            // about n and the next one is tried.
        }
    }
    throw InternalError("The construction found no prime for this link of the chain.");
}

} // namespace

ConstructedPrime construct_prime(std::size_t bits, std::uint64_t seed) {
    if (bits < minimum_constructed_prime_bits || bits > maximum_certificate_bits) {
        throw std::invalid_argument("The requested size is outside the range that construct_prime builds. Ask for a "
                                    "size from 2 to 16,384 bits.");
    }

    // ### Build The Chain ###
    const std::vector<std::size_t> sizes = chain_sizes(bits);
    SeededSequence base_random(seed, sizes.back());
    std::vector<BigInteger> primes{BigInteger(seeded_prime_of_bits(sizes.back(), base_random))};
    std::vector<std::uint64_t> bases;
    for (std::size_t index = sizes.size() - 1; index-- > 0;) {
        SeededSequence random(seed, sizes[index]);
        const ChainLink link = find_link(primes.back(), sizes[index], random);
        primes.push_back(link.n);
        bases.push_back(link.base);
    }

    // ### Write The Steps From The Top Down ###
    std::vector<detail::CertificateStep> steps;
    for (std::size_t index = primes.size(); index-- > 1;) {
        detail::CertificateStep step;
        step.kind = detail::CertificateStepKind::pocklington;
        step.n = primes[index];
        step.q = primes[index - 1];
        step.a = BigInteger(bases[index - 1]);
        steps.push_back(std::move(step));
    }
    detail::CertificateStep last;
    last.kind = detail::CertificateStepKind::small;
    last.n = primes.front();
    steps.push_back(std::move(last));

    // ### Check It With The Library's Own Checker ###
    ConstructedPrime result;
    result.prime = primes.back();
    std::optional<std::string> text = detail::write_checked_certificate(result.prime, steps, "the prime construction");
    if (!text) {
        throw InternalError("The certificate that the prime construction wrote needs more work than the checker's "
                            "limit allows.");
    }
    result.certificate = std::move(*text);
    return result;
}

} // namespace prime_capacitor
