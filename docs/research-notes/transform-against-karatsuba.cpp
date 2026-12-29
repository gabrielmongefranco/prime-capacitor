/*
This file is part of Prime Capacitor
transform-against-karatsuba.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-28
Last Modified: 2026-12-29
Summary: Squares dense values by an exact number-theoretic transform and by
         the library's own method, at the widths a giant Lucas-Lehmer round
         works on, checking every timed width against the library and stopping
         on any disagreement. It reports a fresh transform plan, a reused plan
         and a complete recurrence round separately, because the three cost
         different amounts and only the last is what issue 78 would run.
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
 * fair but not a tuned implementation, and the gap to a tuned one is large:
 * a vector transform using the fused multiply-add on 52-bit lanes measured
 * nine to eleven times faster than this one at the same widths on the same
 * machine. Treat every number this program prints as one implementation's,
 * not as a bound on what a transform can do.
 *
 * The exit code is non-zero if any timed width disagrees with the library,
 * so a disagreement stops the run rather than scrolling past.
 */

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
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
    // The plan: for every level of a transform of this length, the twiddle
    // factors and their Shoup multipliers, forward and inverse. Building it is
    // the setup a recurrence pays once and a one-off square pays every time,
    // which is why the two are timed apart below.
    std::size_t planned = 0;
    std::vector<u64> forward_twiddles, forward_shoup, inverse_twiddles, inverse_shoup;

    explicit Ntt(u64 p, u64 g) : prime(p), root(g) {}

    void plan(std::size_t n) {
        if (planned == n) return;
        planned = n;
        forward_twiddles.assign(n, 0);
        forward_shoup.assign(n, 0);
        inverse_twiddles.assign(n, 0);
        inverse_shoup.assign(n, 0);
        std::size_t at = 0;
        for (std::size_t len = 2; len <= n; len <<= 1) {
            const u64 step = power_mod(root, (prime - 1) / len, prime);
            const u64 back = power_mod(step, prime - 2, prime);
            const std::size_t half = len / 2;
            u64 w = 1, v = 1;
            for (std::size_t k = 0; k < half; ++k) {
                forward_twiddles[at + k] = w;
                forward_shoup[at + k] =
                    static_cast<u64>((static_cast<unsigned __int128>(w) << 64) / prime);
                inverse_twiddles[at + k] = v;
                inverse_shoup[at + k] =
                    static_cast<u64>((static_cast<unsigned __int128>(v) << 64) / prime);
                w = static_cast<unsigned __int128>(w) * step % prime;
                v = static_cast<unsigned __int128>(v) * back % prime;
            }
            at += half;
        }
    }

    void transform(std::vector<u64>& a, bool inverse) const {
        const std::size_t n = a.size();
        for (std::size_t i = 1, j = 0; i < n; ++i) {
            std::size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        const u64* twiddles = (inverse ? inverse_twiddles : forward_twiddles).data();
        const u64* shoup = (inverse ? inverse_shoup : forward_shoup).data();
        for (std::size_t len = 2; len <= n; len <<= 1) {
            const std::size_t half = len / 2;
            for (std::size_t i = 0; i < n; i += len) {
                for (std::size_t k = 0; k < half; ++k) {
                    const u64 u = a[i + k];
                    const u64 b = a[i + k + half];
                    const u64 q = static_cast<u64>(
                        (static_cast<unsigned __int128>(shoup[k]) * b) >> 64);
                    std::int64_t r = static_cast<std::int64_t>(twiddles[k] * b - q * prime);
                    if (r < 0) r += static_cast<std::int64_t>(prime);
                    if (r >= static_cast<std::int64_t>(prime))
                        r -= static_cast<std::int64_t>(prime);
                    const u64 v = static_cast<u64>(r);
                    a[i + k] = u + v < prime ? u + v : u + v - prime;
                    a[i + k + half] = u >= v ? u - v : u + prime - v;
                }
            }
            twiddles += half;
            shoup += half;
        }
        if (inverse) {
            const u64 factor = power_mod(n, prime - 2, prime);
            for (u64& x : a) x = static_cast<unsigned __int128>(x) * factor % prime;
        }
    }
    /// The squared coefficients, modulo this prime. The plan has to be built
    /// for this length first.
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

/// The 16-bit places of a value, which is how the transform reads it.
std::vector<u32> places_of(const BigInteger& value, std::size_t count) {
    const std::vector<u64>& words = value.words();
    std::vector<u32> limbs(count, 0);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t word = i / 4, part = i % 4;
        limbs[i] = word < words.size()
                       ? static_cast<u32>((words[word] >> (16 * part)) & 0xFFFFu)
                       : 0;
    }
    return limbs;
}

/// The transform length for a value of this many 16-bit places.
std::size_t length_for(std::size_t count) {
    std::size_t length = 1;
    while (length < 2 * count) length <<= 1;
    return length;
}

/// One whole square by transform: both convolutions, the Chinese remainder
/// step and the carry pass, ending in the 64-bit words of the product.
std::vector<u64> whole_square(const std::vector<u32>& limbs, std::size_t length, const Ntt& first,
                              const Ntt& second) {
    return rebuild(first.square(limbs, length), second.square(limbs, length), first, second);
}

/// A dense value of exactly this many bits, from a fixed seed so that a rerun
/// on another machine squares the same numbers.
BigInteger dense_value(std::size_t bits, u64 seed) {
    std::mt19937_64 source(seed);
    std::vector<u64> words((bits + 63) / 64);
    for (u64& word : words) word = source();
    if (bits % 64) words.back() &= (~u64{0}) >> (64 - bits % 64);
    words.back() |= u64{1} << ((bits - 1) % 64);
    return BigInteger::from_words(words);
}

/// Every bit set, which is the Mersenne state at its densest.
BigInteger all_ones(std::size_t bits) {
    std::vector<u64> words((bits + 63) / 64, ~u64{0});
    if (bits % 64) words.back() = (~u64{0}) >> (64 - bits % 64);
    return BigInteger::from_words(words);
}

/// Folds a square back below 2^bits - 1 and subtracts two, which is the rest
/// of a Lucas-Lehmer round once the square is in hand. The fold is the cheap
/// one a Mersenne modulus allows, because 2^bits is one modulo 2^bits - 1, so
/// the high half is added to the low half rather than divided out.
BigInteger recurrence_tail(const std::vector<u64>& square_words, std::size_t bits,
                           const BigInteger& modulus) {
    const std::size_t words = (bits + 63) / 64;
    const unsigned top = bits % 64;
    std::vector<u64> low(words, 0);
    for (std::size_t i = 0; i < words && i < square_words.size(); ++i) low[i] = square_words[i];
    if (top) low[words - 1] &= (u64{1} << top) - 1;

    const std::size_t whole = bits / 64;
    unsigned __int128 carry = 0;
    for (std::size_t i = 0; i < words; ++i) {
        const u64 lower = i + whole < square_words.size() ? square_words[i + whole] : 0;
        const u64 upper = i + whole + 1 < square_words.size() ? square_words[i + whole + 1] : 0;
        const u64 piece = top ? ((lower >> top) | (upper << (64 - top))) : lower;
        carry += static_cast<unsigned __int128>(low[i]) + piece;
        low[i] = static_cast<u64>(carry);
        carry >>= 64;
    }
    low.push_back(static_cast<u64>(carry));

    BigInteger folded = BigInteger::from_words(low);
    while (folded >= modulus) folded = folded - modulus;
    return folded >= BigInteger(2) ? folded - BigInteger(2)
                                   : folded + modulus - BigInteger(2);
}

/// Every word of a result, folded into one number. The timed loops below read
/// this, so nothing they computed can be discarded as unused, and both sides
/// pay the same price for being observed.
u64 sink(const std::vector<u64>& words) {
    u64 total = 0;
    for (const u64 word : words) total = total * 1000003u + word;
    return total;
}
u64 sink(const BigInteger& value) { return sink(value.words()); }

struct Case {
    const char* name;
    BigInteger value;
};

int main() {
    const u64 p1 = 2013265921, g1 = 31;   // 15 * 2^27 + 1
    const u64 p2 = 1811939329, g2 = 13;   // 27 * 2^26 + 1

    std::printf("Exact integer square by transform, against the library's own square\n");
    std::printf("Every timed width is checked against the library, on every input.\n\n");
    std::printf("%10s %8s %10s %12s %12s %12s %12s\n", "bits", "input", "length", "fresh plan",
                "reused plan", "library", "round");

    int disagreements = 0;
    u64 observed = 0;
    for (const std::size_t bits : {std::size_t{131072}, std::size_t{262144}, std::size_t{524288},
                                   std::size_t{1048576}}) {
        const std::size_t count = (bits + 15) / 16;
        const std::size_t length = length_for(count);
        const BigInteger modulus = BigInteger::power_of_two(bits) - BigInteger(1);
        Ntt kept_first(p1, g1), kept_second(p2, g2);
        kept_first.plan(length);
        kept_second.plan(length);

        const Case cases[3] = {{"all ones", all_ones(bits)},
                               {"dense a", dense_value(bits, 0x5EED0001u + bits)},
                               {"dense b", dense_value(bits, 0x5EED0002u + bits)}};
        for (const Case& item : cases) {
            const std::vector<u32> limbs = places_of(item.value, count);
            const BigInteger reference = item.value * item.value;

            // The checks run at the width that is about to be timed, on the
            // value that is about to be timed, over the same code paths. Both
            // the square and the rest of the round are checked, because both
            // are timed.
            const std::vector<u64> square_words = whole_square(limbs, length, kept_first,
                                                               kept_second);
            const BigInteger round_result = recurrence_tail(square_words, bits, modulus);
            const BigInteger round_expected =
                (reference % modulus) >= BigInteger(2)
                    ? (reference % modulus) - BigInteger(2)
                    : (reference % modulus) + modulus - BigInteger(2);
            if (BigInteger::from_words(square_words) != reference ||
                round_result != round_expected) {
                std::printf("%10zu %8s  DISAGREES WITH THE LIBRARY\n", bits, item.name);
                ++disagreements;
                continue;
            }

            const int rounds = bits <= 262144 ? 7 : 3;

            // A plan built for this width and thrown away afterwards, which
            // is what a single square outside a recurrence has to pay.
            auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < rounds; ++i) {
                Ntt fresh_first(p1, g1), fresh_second(p2, g2);
                fresh_first.plan(length);
                fresh_second.plan(length);
                observed += sink(whole_square(limbs, length, fresh_first, fresh_second));
            }
            const double fresh =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / rounds;

            // The same plan kept across rounds, which is what a recurrence does.
            t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < rounds; ++i) {
                observed += sink(whole_square(limbs, length, kept_first, kept_second));
            }
            const double reused =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / rounds;

            t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < rounds; ++i) {
                observed += sink(item.value * item.value);
            }
            const double library =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / rounds;

            // Square, fold back below the Mersenne number and subtract two:
            // the whole round, not the square alone.
            // A whole round, which also has to hand its own result to the
            // next square rather than squaring the same value again.
            std::vector<u32> state = limbs;
            t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < rounds; ++i) {
                const BigInteger next =
                    recurrence_tail(whole_square(state, length, kept_first, kept_second), bits,
                                    modulus);
                state = places_of(next, count);
                observed += sink(next);
            }
            const double round =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / rounds;

            std::printf("%10zu %8s %10zu %9.2f ms %9.2f ms %9.2f ms %9.2f ms\n", bits, item.name,
                        length, fresh * 1000.0, reused * 1000.0, library * 1000.0, round * 1000.0);
        }
    }
    std::printf("\nobserved %llu\n", static_cast<unsigned long long>(observed));
    if (disagreements) {
        std::printf("%d width and input pairs disagreed with the library\n", disagreements);
        return 1;
    }
    std::printf("every timed width agreed with the library's square\n");
    return 0;
}
