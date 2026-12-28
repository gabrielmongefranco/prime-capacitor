/*
This file is part of Prime Capacitor
transform-against-karatsuba.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-28
Last Modified: 2026-12-28
Summary: Squares a dense value by an exact number-theoretic transform and by
         the library's own method, at the widths a giant Lucas-Lehmer round
         works on, and checks the two agree. Where the two cross decides
         whether issue 78 is worth building.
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

/*
 * This program reads only the public interface, so it is built against a
 * build tree or an installed package:
 *
 *   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
 *   cmake --build build --parallel
 *   g++ -std=c++17 -O2 -I include \
 *       -o build/transform-against-karatsuba \
 *       docs/research-notes/transform-against-karatsuba.cpp \
 *       build/libprime-capacitor.a -lpthread
 *   build/transform-against-karatsuba
 *
 * The transform here is an ordinary radix-2 number-theoretic transform over
 * two 31-bit primes, with precomputed roots and Shoup multipliers. It is a
 * fair but not a tuned implementation: a transform written for speed, with a
 * higher radix and vector instructions, is usually three to five times
 * faster, and the note that quotes these numbers says so.
 */

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>
#include "prime-capacitor/prime-capacitor.hpp"
using namespace prime_capacitor;

using u64 = std::uint64_t;
using u32 = std::uint32_t;

static u64 power_mod(u64 base, u64 exponent, u64 modulus) {
    u64 result = 1;
    base %= modulus;
    while (exponent) {
        if (exponent & 1) result = static_cast<unsigned __int128>(result) * base % modulus;
        base = static_cast<unsigned __int128>(base) * base % modulus;
        exponent >>= 1;
    }
    return result;
}

struct Ntt {
    u64 prime, root;
    explicit Ntt(u64 p, u64 g) : prime(p), root(g) {}
    void transform(std::vector<u64>& a, bool inverse) const {
        const std::size_t n = a.size();
        for (std::size_t i = 1, j = 0; i < n; ++i) {
            std::size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        // Twiddle factors precomputed once per transform, and Shoup's
        // precomputed-multiplier trick, so the butterfly costs one multiply
        // and a shift rather than a division.
        std::vector<u64> twiddles(n / 2), shoup(n / 2);
        for (std::size_t len = 2; len <= n; len <<= 1) {
            u64 step = power_mod(root, (prime - 1) / len, prime);
            if (inverse) step = power_mod(step, prime - 2, prime);
            const std::size_t half = len / 2;
            u64 w = 1;
            for (std::size_t k = 0; k < half; ++k) {
                twiddles[k] = w;
                shoup[k] = static_cast<u64>((static_cast<unsigned __int128>(w) << 64) / prime);
                w = static_cast<unsigned __int128>(w) * step % prime;
            }
            for (std::size_t i = 0; i < n; i += len) {
                for (std::size_t k = 0; k < half; ++k) {
                    const u64 u = a[i + k];
                    const u64 b = a[i + k + half];
                    const u64 q = static_cast<u64>(
                        (static_cast<unsigned __int128>(shoup[k]) * b) >> 64);
                    std::int64_t r = static_cast<std::int64_t>(twiddles[k] * b - q * prime);
                    if (r < 0) r += static_cast<std::int64_t>(prime);
                    if (r >= static_cast<std::int64_t>(prime)) r -= static_cast<std::int64_t>(prime);
                    const u64 v = static_cast<u64>(r);
                    a[i + k] = u + v < prime ? u + v : u + v - prime;
                    a[i + k + half] = u >= v ? u - v : u + prime - v;
                }
            }
        }
        if (inverse) {
            const u64 factor = power_mod(n, prime - 2, prime);
            for (u64& x : a) x = static_cast<unsigned __int128>(x) * factor % prime;
        }
    }
    /// The squared coefficients, modulo this prime.
    std::vector<u64> square(const std::vector<u32>& limbs, std::size_t length) const {
        std::vector<u64> a(length, 0);
        for (std::size_t i = 0; i < limbs.size(); ++i) a[i] = limbs[i];
        transform(a, false);
        for (u64& x : a) x = static_cast<unsigned __int128>(x) * x % prime;
        transform(a, true);
        return a;
    }
};

/// Rebuilds the integer from the two residue sets: one Chinese-remainder
/// step for each coefficient, then one carry pass over the 16-bit places.
/// The library's square returns a whole integer, so a fair comparison has to
/// pay for this as well as for the convolutions.
std::vector<u64> rebuild(const std::vector<u64>& a, const std::vector<u64>& b, const Ntt& first,
                         const Ntt& second) {
    const u64 inverse = power_mod(first.prime % second.prime, second.prime - 2, second.prime);
    std::vector<u64> words((a.size() * 16) / 64 + 2, 0);
    unsigned __int128 carry = 0;
    std::size_t bit = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const u64 low = a[i] % second.prime;
        const u64 difference = b[i] >= low ? b[i] - low : b[i] + second.prime - low;
        const u64 step = static_cast<u64>(static_cast<unsigned __int128>(difference) * inverse %
                                          second.prime);
        const unsigned __int128 coefficient =
            static_cast<unsigned __int128>(a[i]) + static_cast<unsigned __int128>(first.prime) * step;
        carry += coefficient;
        const u64 place = static_cast<u64>(carry & 0xFFFFu);
        carry >>= 16;
        words[bit / 64] |= place << (bit % 64);
        bit += 16;
    }
    return words;
}

/// Checks the rebuilt integer against the library's own square, so the path
/// that is timed below is the path that is known to be right.
bool transform_agrees(std::size_t bits, const Ntt& first, const Ntt& second) {
    const BigInteger value = BigInteger::power_of_two(bits) - BigInteger(3);
    const std::size_t count = (bits + 15) / 16;
    const BigInteger base(65536);
    std::vector<u32> limbs(count, 0);
    BigInteger rest = value;
    for (std::size_t i = 0; i < count; ++i) {
        limbs[i] = static_cast<u32>(*(rest % base).to_uint64());
        rest = rest / base;
    }
    std::size_t length = 1;
    while (length < 2 * count) {
        length <<= 1;
    }
    const std::vector<u64> words = rebuild(first.square(limbs, length), second.square(limbs, length),
                                           first, second);
    return BigInteger::from_words(words) == value * value;
}

int main() {
    const u64 p1 = 2013265921, g1 = 31;   // 15 * 2^27 + 1
    const u64 p2 = 1811939329, g2 = 13;   // 27 * 2^26 + 1
    const Ntt first(p1, g1), second(p2, g2);

    for (const std::size_t bits : {std::size_t{1024}, std::size_t{4096}, std::size_t{16384}}) {
        std::printf("%6zu bits: the transform square %s the library's\n", bits,
                    transform_agrees(bits, first, second) ? "equals" : "DIFFERS FROM");
    }
    std::printf("\n");

    std::printf("Exact integer square by transform, against the library's own square\n");
    std::printf("%10s %10s %16s %16s %10s\n", "bits", "length", "transform", "library", "ratio");
    for (std::size_t bits : {131072u, 262144u, 524288u, 1048576u}) {
        const std::size_t limb_bits = 16;
        const std::size_t count = bits / limb_bits;
        std::size_t length = 1;
        while (length < 2 * count) length <<= 1;
        std::vector<u32> limbs(count, 0xFFFFu);

        const int rounds = bits <= 262144 ? 4 : 2;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < rounds; ++i) {
            const std::vector<u64> a = first.square(limbs, length);
            const std::vector<u64> b = second.square(limbs, length);
            const std::vector<u64> whole = rebuild(a, b, first, second);
            if (whole.empty()) {
                return 1;
            }
        }
        const double transform_each =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / rounds;

        const BigInteger value = BigInteger::power_of_two(bits) - BigInteger(1);
        const auto t1 = std::chrono::steady_clock::now();
        for (int i = 0; i < rounds; ++i) {
            const BigInteger square = value * value;
            if (square.is_zero()) return 1;
        }
        const double library_each =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count() / rounds;

        std::printf("%10zu %10zu %14.2f ms %14.2f ms %10.2f\n", bits, length,
                    transform_each * 1000.0, library_each * 1000.0, transform_each / library_each);
    }
    return 0;
}
