/*
This file is part of Prime Capacitor
ifma-square-and-recurrence.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-29
Last Modified: 2026-12-29
Summary: Squares a dense value with a vector number-theoretic transform that
         uses the fused multiply-add on 52-bit lanes, against the library's
         own square, and runs the whole Lucas-Lehmer recurrence both ways at
         two exponents. It answers whether a tuned transform beats the shipped
         square at the width the library accepts today, which the untuned
         program next to it could not answer.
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
 * This program needs a processor with the AVX-512 integer fused multiply-add
 * on 52-bit lanes. It refuses to build without it, because the whole point is
 * what that instruction can do. Check for it with:
 *
 *   grep -o avx512ifma /proc/cpuinfo | head -1
 *
 * Build it against a build tree, as the other research programs are built:
 *
 *   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
 *   cmake --build build --parallel
 *   g++ -std=c++17 -O3 -DNDEBUG -mavx512f -mavx512ifma -mavx512dq -mavx512vl \
 *       -I include -o build/ifma-square-and-recurrence \
 *       docs/research-notes/ifma-square-and-recurrence.cpp \
 *       build/libprime-capacitor.a -lpthread
 *   taskset -c 2 build/ifma-square-and-recurrence
 *
 * It takes a few minutes, most of it the two whole recurrences.
 *
 * Nothing here belongs in the library. It is a prototype kept as evidence for
 * one claim: that a transform written for a particular processor beats the
 * shipped square at widths the library accepts, which decides issue 78. It
 * has no fallback for a processor without the instruction, no threading and
 * no error handling worth the name, and it is not a primality test: the
 * recurrence below is checked against the library and is not evidence about
 * any number on its own.
 *
 * The transform works over one prime, q = 262131 * 2^32 + 1, which is below
 * 2^50. The value is cut into 16-bit places, so the largest coefficient of a
 * square of L places is L * 65535^2. At the widest value the library can hold
 * that is 131072 * 65535^2, which is 562,932,773,683,200: below q, so one
 * prime recovers every coefficient exactly and no second prime is needed.
 * Products are reduced by Montgomery's method with R = 2^52, which is what
 * the 52-bit multiply-add computes directly. Residues are kept below 2q
 * rather than below q, so a butterfly costs one conditional subtraction
 * instead of three.
 */

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include <immintrin.h>

#include "prime-capacitor/prime-capacitor.hpp"

#if !defined(__AVX512IFMA__)
#error "Build this with -mavx512ifma: it exists to measure that instruction."
#endif

namespace {

using prime_capacitor::BigInteger;
using Clock = std::chrono::steady_clock;

/* ---------------------------------------------------------------------------
   The transform itself: one prime, Montgomery products on 52-bit lanes.
   --------------------------------------------------------------------------- */

constexpr uint64_t Q = 1125844072267777ULL;      // 262131 * 2^32 + 1, below 2^50
constexpr uint64_t MASK52 = (1ULL << 52) - 1;

inline uint64_t mulmod(uint64_t a, uint64_t b) {
    return (uint64_t)((unsigned __int128)a * b % Q);
}
inline uint64_t powmod(uint64_t a, uint64_t e) {
    uint64_t r = 1;
    while (e) { if (e & 1) r = mulmod(r, a); a = mulmod(a, a); e >>= 1; }
    return r;
}
// -q^{-1} mod 2^52
inline uint64_t neg_qinv() {
    uint64_t inv = 1;
    for (int i = 0; i < 6; ++i) inv *= 2 - Q * inv;   // Newton, mod 2^64
    return ((~inv) + 1) & MASK52;                      // -inv mod 2^52
}

// Montgomery product with R = 2^52: returns a*b*R^{-1} mod q, in [0, 2q) for a,b < 2q.
inline __m512i mont(__m512i a, __m512i b, __m512i vq, __m512i vqinv) {
    const __m512i zero = _mm512_setzero_si512();
    __m512i lo = _mm512_madd52lo_epu64(zero, a, b);
    __m512i hi = _mm512_madd52hi_epu64(zero, a, b);
    __m512i m  = _mm512_madd52lo_epu64(zero, lo, vqinv);
    __m512i t  = _mm512_madd52hi_epu64(hi, m, vq);
    __mmask8 nz = _mm512_cmpneq_epu64_mask(lo, zero);
    return _mm512_mask_add_epi64(t, nz, t, _mm512_set1_epi64(1));
}
inline uint64_t mont_s(uint64_t a, uint64_t b, uint64_t qinv) {
    unsigned __int128 p = (unsigned __int128)a * b;
    uint64_t lo = (uint64_t)p & MASK52;
    uint64_t hi = (uint64_t)(p >> 52);
    uint64_t m = (lo * qinv) & MASK52;
    uint64_t t = hi + (uint64_t)(((unsigned __int128)m * Q) >> 52);
    return t + (lo != 0 ? 1 : 0);
}

// Conditional subtract of 2q, keeping lanes below 2q.
inline __m512i csub(__m512i x, __m512i v2q) {
    __m512i s = _mm512_sub_epi64(x, v2q);
    __mmask8 lt = _mm512_cmpgt_epu64_mask(v2q, x);
    return _mm512_mask_blend_epi64(lt, s, x);
}

struct Plan {
    size_t n = 0;
    uint64_t qinv = 0;
    std::vector<uint64_t> fwd;   // DIF root powers, level major
    std::vector<uint64_t> inv;   // DIT root powers
    uint64_t n_inv_mont = 0;     // N^{-1} * R^2 reduced once
    uint64_t r2 = 0;             // R^2 mod q

    void build(size_t length);
};


static uint64_t find_root(size_t n) {
    // q - 1 = 2^32 * 3 * 23 * 29 * 131
    const uint64_t factors[] = {2, 3, 23, 29, 131};
    uint64_t g = 2;
    for (;; ++g) {
        bool ok = true;
        for (uint64_t f : factors)
            if (powmod(g, (Q - 1) / f) == 1) { ok = false; break; }
        if (ok) break;
    }
    return powmod(g, (Q - 1) / n);
}

void Plan::build(size_t length) {
    n = length;
    qinv = neg_qinv();
    // R^2 mod q with R = 2^52
    unsigned __int128 r = ((unsigned __int128)1 << 52) % Q;
    r2 = (uint64_t)((r * r) % Q);
    const uint64_t w = find_root(n);
    const uint64_t wi = powmod(w, Q - 2);
    const uint64_t rmod = (uint64_t)(((unsigned __int128)1 << 52) % Q);

    fwd.clear(); inv.clear();
    fwd.reserve(n); inv.reserve(n);
    for (size_t len = n / 2; len >= 1; len >>= 1) {
        const uint64_t step = powmod(w, (uint64_t)(n / (2 * len)));
        uint64_t cur = rmod;
        for (size_t k = 0; k < len; ++k) { fwd.push_back(cur); cur = mulmod(cur, step); }
        if (len == 1) break;
    }
    for (size_t len = 1; len <= n / 2; len <<= 1) {
        const uint64_t step = powmod(wi, (uint64_t)(n / (2 * len)));
        uint64_t cur = rmod;
        for (size_t k = 0; k < len; ++k) { inv.push_back(cur); cur = mulmod(cur, step); }
    }
    const uint64_t ninv = powmod((uint64_t)n % Q, Q - 2);
    (void)rmod;
    // One Montgomery product by this constant undoes N, the R^-1 the pointwise
    // square introduced and the R^-1 the product itself introduces.
    n_inv_mont = mulmod(ninv, r2);
}

// --- small-level permutation helpers -------------------------------------
static inline __m512i swap4(__m512i x) {
    return _mm512_permutexvar_epi64(_mm512_setr_epi64(4,5,6,7,0,1,2,3), x);
}
static inline __m512i swap2(__m512i x) {
    return _mm512_permutexvar_epi64(_mm512_setr_epi64(2,3,0,1,6,7,4,5), x);
}
static inline __m512i swap1(__m512i x) {
    return _mm512_permutexvar_epi64(_mm512_setr_epi64(1,0,3,2,5,4,7,6), x);
}

void forward(const Plan& plan, uint64_t* a) {
    const size_t n = plan.n;
    const __m512i vq = _mm512_set1_epi64((long long)Q);
    const __m512i v2q = _mm512_set1_epi64((long long)(2 * Q));
    const __m512i vqinv = _mm512_set1_epi64((long long)plan.qinv);
    const uint64_t* tw = plan.fwd.data();
    const uint64_t rmod = (uint64_t)(((unsigned __int128)1 << 52) % Q);

    for (size_t len = n / 2; len >= 8; len >>= 1) {
        for (size_t start = 0; start < n; start += 2 * len) {
            for (size_t k = 0; k < len; k += 8) {
                __m512i u = _mm512_loadu_si512(a + start + k);
                __m512i v = _mm512_loadu_si512(a + start + k + len);
                __m512i w = _mm512_loadu_si512(tw + k);
                __m512i s = csub(_mm512_add_epi64(u, v), v2q);
                __m512i d = csub(_mm512_add_epi64(_mm512_sub_epi64(u, v), v2q), v2q);
                _mm512_storeu_si512(a + start + k, s);
                _mm512_storeu_si512(a + start + k + len, mont(d, w, vq, vqinv));
            }
        }
        tw += len;
    }
    // len = 4, 2, 1 inside one register
    struct Small { __m512i (*perm)(__m512i); __mmask8 mask; };
    const Small smalls[3] = {
        {swap4, (__mmask8)0xF0}, {swap2, (__mmask8)0xCC}, {swap1, (__mmask8)0xAA}};
    size_t len = 4;
    for (int s = 0; s < 3; ++s, len >>= 1) {
        alignas(64) uint64_t wbuf[8];
        for (size_t lane = 0; lane < 8; ++lane) {
            size_t k = (lane % (2 * len)) >= len ? (lane % len) : SIZE_MAX;
            wbuf[lane] = (k == SIZE_MAX) ? rmod : tw[k];
        }
        __m512i w = _mm512_load_si512(wbuf);
        for (size_t i = 0; i < n; i += 8) {
            __m512i x = _mm512_loadu_si512(a + i);
            __m512i xs = smalls[s].perm(x);
            __m512i t = _mm512_mask_sub_epi64(_mm512_add_epi64(x, xs),
                                              smalls[s].mask,
                                              _mm512_add_epi64(xs, v2q), x);
            t = csub(t, v2q);
            _mm512_storeu_si512(a + i, mont(t, w, vq, vqinv));
        }
        tw += len;
    }
}

void inverse(const Plan& plan, uint64_t* a) {
    const size_t n = plan.n;
    const __m512i vq = _mm512_set1_epi64((long long)Q);
    const __m512i v2q = _mm512_set1_epi64((long long)(2 * Q));
    const __m512i vqinv = _mm512_set1_epi64((long long)plan.qinv);
    const uint64_t* tw = plan.inv.data();
    const uint64_t rmod = (uint64_t)(((unsigned __int128)1 << 52) % Q);

    struct Small { __m512i (*perm)(__m512i); __mmask8 mask; };
    const Small smalls[3] = {
        {swap1, (__mmask8)0xAA}, {swap2, (__mmask8)0xCC}, {swap4, (__mmask8)0xF0}};
    size_t len = 1;
    for (int s = 0; s < 3; ++s, len <<= 1) {
        alignas(64) uint64_t wbuf[8];
        for (size_t lane = 0; lane < 8; ++lane) {
            bool upper = (lane % (2 * len)) >= len;
            wbuf[lane] = upper ? tw[lane % len] : rmod;
        }
        __m512i w = _mm512_load_si512(wbuf);
        for (size_t i = 0; i < n; i += 8) {
            __m512i x = mont(_mm512_loadu_si512(a + i), w, vq, vqinv);
            __m512i xs = smalls[s].perm(x);
            __m512i t = _mm512_mask_sub_epi64(_mm512_add_epi64(x, xs),
                                              smalls[s].mask,
                                              _mm512_add_epi64(xs, v2q), x);
            _mm512_storeu_si512(a + i, csub(t, v2q));
        }
        tw += len;
    }
    for (len = 8; len <= n / 2; len <<= 1) {
        for (size_t start = 0; start < n; start += 2 * len) {
            for (size_t k = 0; k < len; k += 8) {
                __m512i u = _mm512_loadu_si512(a + start + k);
                __m512i w = _mm512_loadu_si512(tw + k);
                __m512i v = mont(_mm512_loadu_si512(a + start + k + len), w, vq, vqinv);
                _mm512_storeu_si512(a + start + k, csub(_mm512_add_epi64(u, v), v2q));
                _mm512_storeu_si512(a + start + k + len,
                                    csub(_mm512_add_epi64(_mm512_sub_epi64(u, v), v2q), v2q));
            }
        }
        tw += len;
    }
}

void pointwise_square(const Plan& plan, uint64_t* a) {
    const __m512i vq = _mm512_set1_epi64((long long)Q);
    const __m512i vqinv = _mm512_set1_epi64((long long)plan.qinv);
    for (size_t i = 0; i < plan.n; i += 8) {
        __m512i x = _mm512_loadu_si512(a + i);
        _mm512_storeu_si512(a + i, mont(x, x, vq, vqinv));
    }
}


/* ---------------------------------------------------------------------------
   Reading a value as 16-bit places, and squaring it with the transform.

   --------------------------------------------------------------------------- */

struct Scratch {
    Plan plan;
    std::vector<uint64_t> work;
    std::vector<uint64_t> out;
    size_t digits = 0;
};

void prepare(Scratch& s, size_t digits) {
    size_t n = 16;                       // the eight-lane loops need a full group
    while (n < 2 * digits) n <<= 1;
    s.digits = digits;
    s.plan.build(n);
    s.work.assign(n, 0);
    s.out.assign(2 * digits + 2, 0);
}

// Square the value held as 16-bit digits, leaving 64-bit words in s.out.
void square_into(Scratch& s, const std::vector<uint16_t>& digits) {
    const size_t n = s.plan.n;
    std::memset(s.work.data(), 0, n * sizeof(uint64_t));
    for (size_t i = 0; i < digits.size(); ++i) s.work[i] = digits[i];
    forward(s.plan, s.work.data());
    pointwise_square(s.plan, s.work.data());
    inverse(s.plan, s.work.data());

    const uint64_t k = s.plan.n_inv_mont;
    const uint64_t qinv = s.plan.qinv;
    const size_t limit = 2 * digits.size();
    unsigned __int128 carry = 0;
    size_t word = 0;
    uint64_t acc = 0;
    int shift = 0;
    std::fill(s.out.begin(), s.out.end(), 0);
    for (size_t i = 0; i < limit; ++i) {
        uint64_t c = mont_s(s.work[i], k, qinv);
        if (c >= Q) c -= Q;
        if (c >= Q) c -= Q;
        carry += c;
        uint64_t digit = (uint64_t)(carry & 0xFFFFULL);
        carry >>= 16;
        acc |= digit << shift;
        shift += 16;
        if (shift == 64) { s.out[word++] = acc; acc = 0; shift = 0; }
    }
    while (carry) {
        uint64_t digit = (uint64_t)(carry & 0xFFFFULL);
        carry >>= 16;
        acc |= digit << shift;
        shift += 16;
        if (shift == 64) { s.out[word++] = acc; acc = 0; shift = 0; }
    }
    if (shift) s.out[word++] = acc;
    s.out.resize(word ? word : 1);
}

std::vector<uint16_t> to_digits(const BigInteger& value, size_t digits) {
    const auto& w = value.words();
    std::vector<uint16_t> out(digits, 0);
    for (size_t i = 0; i < digits; ++i) {
        size_t word = i / 4, part = i % 4;
        out[i] = word < w.size() ? (uint16_t)((w[word] >> (16 * part)) & 0xFFFF) : 0;
    }
    return out;
}

bool same(const std::vector<uint64_t>& got, const BigInteger& want) {
    const auto& w = want.words();
    size_t n = std::max(got.size(), w.size());
    for (size_t i = 0; i < n; ++i) {
        uint64_t a = i < got.size() ? got[i] : 0;
        uint64_t b = i < w.size() ? w[i] : 0;
        if (a != b) return false;
    }
    return true;
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

BigInteger dense_value(size_t bits, uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::vector<uint64_t> w((bits + 63) / 64);
    for (auto& x : w) x = rng();
    w.back() |= 1ULL << ((bits - 1) % 64);
    if (bits % 64) w.back() &= (~0ULL) >> (64 - bits % 64);
    return BigInteger::from_words(w);
}

BigInteger all_ones(size_t bits) {
    std::vector<uint64_t> w((bits + 63) / 64, ~0ULL);
    if (bits % 64) w.back() = (~0ULL) >> (64 - bits % 64);
    return BigInteger::from_words(w);
}


/* ---------------------------------------------------------------------------
   The whole Lucas-Lehmer recurrence over the same transform.
   --------------------------------------------------------------------------- */

struct State {
    Plan plan;
    std::vector<uint64_t> work;
    std::vector<uint16_t> digits;
    std::vector<uint64_t> square;   // 64-bit words of the full square
    std::vector<uint64_t> low, high;
    size_t exponent = 0, digit_count = 0, words = 0;
};

void setup(State& s, size_t p) {
    s.exponent = p;
    s.digit_count = (p + 15) / 16;
    s.words = (p + 63) / 64;
    size_t n = 16;                       // the eight-lane loops need a full group
    while (n < 2 * s.digit_count) n <<= 1;
    s.plan.build(n);
    s.work.assign(n, 0);
    s.digits.assign(s.digit_count, 0);
    s.square.assign(2 * s.words + 2, 0);
    s.low.assign(s.words, 0);
    s.high.assign(s.words + 1, 0);
}

// Square the digits into s.square (64-bit words), exactly.
void square_digits(State& s) {
    const size_t n = s.plan.n;
    std::memset(s.work.data(), 0, n * sizeof(uint64_t));
    for (size_t i = 0; i < s.digit_count; ++i) s.work[i] = s.digits[i];
    forward(s.plan, s.work.data());
    pointwise_square(s.plan, s.work.data());
    inverse(s.plan, s.work.data());

    const uint64_t k = s.plan.n_inv_mont, qinv = s.plan.qinv;
    std::fill(s.square.begin(), s.square.end(), 0);
    unsigned __int128 carry = 0;
    size_t word = 0; uint64_t acc = 0; int shift = 0;
    const size_t limit = 2 * s.digit_count;
    for (size_t i = 0; i < limit; ++i) {
        uint64_t c = mont_s(s.work[i], k, qinv);
        if (c >= Q) c -= Q;
        if (c >= Q) c -= Q;
        carry += c;
        acc |= (uint64_t)(carry & 0xFFFFULL) << shift;
        carry >>= 16;
        shift += 16;
        if (shift == 64) { s.square[word++] = acc; acc = 0; shift = 0; }
    }
    while (carry) {
        acc |= (uint64_t)(carry & 0xFFFFULL) << shift;
        carry >>= 16; shift += 16;
        if (shift == 64) { s.square[word++] = acc; acc = 0; shift = 0; }
    }
    if (shift) s.square[word] = acc;
}

// Compare a value held in words_plus_one words against 2^p - 1.
int compare_modulus(const std::vector<uint64_t>& v, size_t p) {
    const size_t words = (p + 63) / 64;
    const unsigned top = p % 64;
    for (size_t i = v.size(); i > words; --i) if (v[i - 1]) return 1;
    for (size_t i = words; i > 0; --i) {
        uint64_t limit = (i == words && top) ? ((1ULL << top) - 1) : ~0ULL;
        uint64_t have = i - 1 < v.size() ? v[i - 1] : 0;
        if (have != limit) return have > limit ? 1 : -1;
    }
    return 0;
}

// v -= 2^p - 1, for v at least that large.
void subtract_modulus(std::vector<uint64_t>& v, size_t p) {
    const size_t words = (p + 63) / 64;
    const unsigned top = p % 64;
    unsigned __int128 carry = 1;                      // add one
    for (size_t i = 0; i < v.size(); ++i) { carry += v[i]; v[i] = (uint64_t)carry; carry >>= 64; }
    if (top) {                                        // then clear bit p and above
        v[words - 1] &= (1ULL << top) - 1;
        for (size_t i = words; i < v.size(); ++i) v[i] = 0;
    } else {
        for (size_t i = words; i < v.size(); ++i) v[i] = 0;
    }
}

void add_modulus(std::vector<uint64_t>& v, size_t p) {
    const size_t words = (p + 63) / 64;
    const unsigned top = p % 64;
    unsigned __int128 carry = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        uint64_t add = i < words ? ((i == words - 1 && top) ? ((1ULL << top) - 1) : ~0ULL) : 0;
        carry += (unsigned __int128)v[i] + add;
        v[i] = (uint64_t)carry; carry >>= 64;
    }
}

void reduce_round(State& s) {
    const size_t p = s.exponent, words = s.words;
    const unsigned top = p % 64;
    std::vector<uint64_t> t(words + 1, 0);
    for (size_t i = 0; i < words; ++i) t[i] = i < s.square.size() ? s.square[i] : 0;
    if (top) t[words - 1] &= (1ULL << top) - 1;

    const size_t shift_words = p / 64;
    const unsigned shift_bits = p % 64;
    unsigned __int128 carry = 0;
    for (size_t i = 0; i < words; ++i) {
        uint64_t lo = (i + shift_words) < s.square.size() ? s.square[i + shift_words] : 0;
        uint64_t hi = (i + shift_words + 1) < s.square.size() ? s.square[i + shift_words + 1] : 0;
        const uint64_t piece =
            shift_bits ? ((lo >> shift_bits) | (hi << (64 - shift_bits))) : lo;
        carry += (unsigned __int128)t[i] + piece;
        t[i] = (uint64_t)carry; carry >>= 64;
    }
    t[words] = (uint64_t)carry;

    while (compare_modulus(t, p) >= 0) subtract_modulus(t, p);
    if (t[0] >= 2) {
        t[0] -= 2;
    } else {
        add_modulus(t, p);
        unsigned __int128 borrow = 2;
        for (size_t i = 0; i < t.size() && borrow; ++i) {
            unsigned __int128 cur = t[i];
            if (cur >= borrow) { t[i] = (uint64_t)(cur - borrow); borrow = 0; }
            else { t[i] = (uint64_t)(cur + ((unsigned __int128)1 << 64) - borrow); borrow = 1; }
        }
        while (compare_modulus(t, p) >= 0) subtract_modulus(t, p);
    }
    s.low.assign(t.begin(), t.begin() + words);
    for (size_t i = 0; i < s.digit_count; ++i) {
        size_t w = i / 4, part = i % 4;
        s.digits[i] = w < words ? (uint16_t)((s.low[w] >> (16 * part)) & 0xFFFF) : 0;
    }
}

bool residue_is_zero(const State& s) {
    bool zero = true, ones = true;
    const unsigned top = s.exponent % 64;
    for (size_t i = 0; i < s.words; ++i) {
        uint64_t limit = (i == s.words - 1 && top) ? ((1ULL << top) - 1) : ~0ULL;
        if (s.low[i]) zero = false;
        if (s.low[i] != limit) ones = false;
    }
    return zero || ones;
}

bool transform_ll(size_t p, double& seconds, std::vector<uint64_t>* residue = nullptr) {
    State s; setup(s, p);
    std::fill(s.digits.begin(), s.digits.end(), 0);
    s.digits[0] = 4;
    auto t0 = Clock::now();
    for (size_t i = 0; i + 2 < p; ++i) { square_digits(s); reduce_round(s); }
    auto t1 = Clock::now();
    seconds = std::chrono::duration<double>(t1 - t0).count();
    if (residue) *residue = s.low;
    return residue_is_zero(s);
}

// Reference recurrence on library arithmetic, for small exponents only.
bool reference_ll(size_t p, std::vector<uint64_t>* residue = nullptr) {
    BigInteger m = BigInteger::from_words({1});
    m = m.shifted_left(p).minus(BigInteger::from_words({1}));
    BigInteger s = BigInteger::from_words({4});
    const BigInteger two = BigInteger::from_words({2});
    for (size_t i = 0; i + 2 < p; ++i) {
        s = s.times(s);
        s = s.modulo(m);
        s = s.compare(two) >= 0 ? s.minus(two) : s.plus(m).minus(two);
    }
    if (residue) *residue = s.words();
    return s.words().empty() || s.is_zero();
}


// The recurrence may leave a zero residue written as 2^p - 1, which is the
// same number modulo the Mersenne number. Put both forms in one shape so two
// residues can be compared word for word.
std::vector<uint64_t> canonical(std::vector<uint64_t> residue, size_t p) {
    const size_t words = (p + 63) / 64;
    const unsigned top = p % 64;
    residue.resize(words, 0);
    bool all_ones = true;
    for (size_t i = 0; i < words; ++i) {
        const uint64_t limit = (i == words - 1 && top) ? ((1ULL << top) - 1) : ~0ULL;
        if (residue[i] != limit) { all_ones = false; break; }
    }
    if (all_ones) std::fill(residue.begin(), residue.end(), 0);
    while (!residue.empty() && residue.back() == 0) residue.pop_back();
    return residue;
}

// Every word of a result, folded into one number, so a timed loop cannot be
// discarded as unused and both sides pay the same price for being read.
uint64_t sink(const std::vector<uint64_t>& words) {
    uint64_t total = 0;
    for (const uint64_t word : words) total = total * 1000003u + word;
    return total;
}

}  // namespace

int main() {
    /* --- Does the recurrence agree with one run on library arithmetic? --- */
    std::printf("the transform recurrence against library arithmetic,\n");
    std::printf("comparing the whole final residue and not only the verdict\n");
    for (const std::size_t p : {127u, 521u, 1279u, 2203u, 4423u, 1277u, 2201u}) {
        double seconds = 0;
        std::vector<uint64_t> mine, theirs;
        const bool transform = transform_ll(p, seconds, &mine);
        const bool reference = reference_ll(p, &theirs);
        const bool same_residue = canonical(mine, p) == canonical(theirs, p);
        std::printf("  2^%-6zu - 1  transform says %-9s  library arithmetic says %-9s  %s\n", p,
                    transform ? "prime" : "composite", reference ? "prime" : "composite",
                    transform == reference && same_residue ? "residues agree" : "DISAGREE");
        if (transform != reference || !same_residue) return 1;
    }

    /* --- One square, at every width the comparison quotes. --- */
    std::printf("\nmedian microseconds for one square, each width checked against the library\n");
    std::printf("%10s %10s %12s %14s %14s %9s\n", "bits", "input", "library", "transform fresh",
                "transform kept", "checked");
    int failures = 0;
    uint64_t observed = 0;
    for (const std::size_t bits : {131072u, 262144u, 524288u, 1048576u}) {
        const std::size_t digits = (bits + 15) / 16;
        for (int kind = 0; kind < 3; ++kind) {
            const BigInteger value = kind == 0 ? all_ones(bits)
                                               : dense_value(bits, 0x5EED0000u + bits + kind);
            const std::vector<uint16_t> places = to_digits(value, digits);
            const BigInteger reference = value.times(value);

            Scratch kept;
            prepare(kept, digits);
            square_into(kept, places);
            const bool ok = same(kept.out, reference);
            if (!ok) ++failures;

            const int rounds = bits <= 262144 ? 15 : 7;
            std::vector<double> library, fresh, warm;
            for (int round = 0; round < rounds; ++round) {
                auto start = Clock::now();
                const BigInteger square = value.times(value);
                observed += sink(square.words());
                auto stop = Clock::now();
                library.push_back(std::chrono::duration<double, std::micro>(stop - start).count());

                Scratch cold;
                start = Clock::now();
                prepare(cold, digits);
                square_into(cold, places);
                observed += sink(cold.out);
                stop = Clock::now();
                if (!same(cold.out, reference)) ++failures;
                fresh.push_back(std::chrono::duration<double, std::micro>(stop - start).count());

                start = Clock::now();
                square_into(kept, places);
                observed += sink(kept.out);
                stop = Clock::now();
                if (!same(kept.out, reference)) ++failures;
                warm.push_back(std::chrono::duration<double, std::micro>(stop - start).count());
            }
            std::printf("%10zu %10s %12.1f %14.1f %14.1f %9s\n", bits,
                        kind == 0 ? "all ones" : (kind == 1 ? "dense a" : "dense b"),
                        median(library), median(fresh), median(warm), ok ? "yes" : "NO");
        }
    }
    if (failures) {
        std::printf("%d squares disagreed with the library\n", failures);
        return 1;
    }

    /* --- Both whole recurrences, against the public call. --- */
    std::printf("\nseconds for the whole recurrence, against the public primality test\n");
    std::printf("%10s %12s %12s %12s %12s\n", "exponent", "library", "transform", "library says",
                "transform says");
    for (const std::size_t p : {86243u, 131071u}) {
        const BigInteger modulus =
            BigInteger::from_words({1}).shifted_left(p).minus(BigInteger::from_words({1}));
        const auto start = Clock::now();
        const bool library = prime_capacitor::is_prime(modulus);
        const double library_seconds = std::chrono::duration<double>(Clock::now() - start).count();
        double transform_seconds = 0;
        const bool transform = transform_ll(p, transform_seconds);
        std::printf("%10zu %12.3f %12.3f %12s %12s\n", p, library_seconds, transform_seconds,
                    library ? "prime" : "composite", transform ? "prime" : "composite");
        if (library != transform) {
            std::printf("the two disagree at exponent %zu\n", p);
            return 1;
        }
    }
    std::printf("\nobserved %llu\n", static_cast<unsigned long long>(observed));
    std::printf("every width and both exponents agreed with the library\n");
    std::printf("the two exponents share one transform length, 16384, and the prime\n");
    std::printf("verdict at 86243 pins that arithmetic to an exactly zero residue\n");
    return 0;
}
