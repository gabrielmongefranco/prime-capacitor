/*
This file is part of Prime Capacitor
ifma-arithmetic.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Montgomery arithmetic with the AVX-512 IFMA instructions on eight
         large numbers at once, one number in each 64-bit lane of a 512-bit
         register, and the choice between these kernels and the scalar
         arithmetic. The Miller-Rabin bases of the bounded-base test share one
         modulus and one exponent, so each lane runs the same steps on a
         different base.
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

#include "ifma-arithmetic.hpp"

#include <algorithm>
#include <atomic>
#include <stdexcept>

#if defined(PRIME_CAPACITOR_IFMA_KERNEL)
#  include <immintrin.h>
#endif

namespace prime_capacitor::detail {
namespace {

// ### Limbs of 52 Bits ###

// VPMADD52LUQ and VPMADD52HUQ multiply the low 52 bits of two 64-bit lanes and
// add the low or the high 52 bits of the 104-bit product to a third lane. A
// value is therefore held as limbs of 52 bits, lowest first. Every limb that
// a kernel reads must be below 2^52, because the instructions ignore the bits
// above; every kernel stores only such limbs.
constexpr unsigned limb_bits = 52;
constexpr Word limb_mask = (Word{1} << limb_bits) - 1;

// Bound on the sums of products. Each column of a product collects at most
// 4L + 1 terms below 2^52 (see square_in_place and multiply_in_place) plus a
// carry below 2^12 from the column below. For L up to 1,023 that is below
// 4,093 * 2^52 + 2^12, which is below 2^64, so no 64-bit lane overflows and
// every carry is exact.
constexpr std::size_t maximum_limb_count = 1023;

// The square kernel sums block_width columns at a time. It reads up to
// block_width - 1 limbs past the top limb of a value and of n, so those
// arrays end with that many limbs of zero, which add nothing.
constexpr std::size_t block_width = 4;
constexpr std::size_t padding_limbs = block_width - 1;

/// L for a modulus of this many bits: the fewest limbs with 2^(52 * L) at
/// least 2^(bits + 2), so that R' = 2^(52 * L) is above 4n.
constexpr std::size_t limb_count_for_bits(std::size_t bits) noexcept {
    return (bits + 2 + limb_bits - 1) / limb_bits;
}

static_assert(limb_count_for_bits(maximum_ifma_bits) <= maximum_limb_count,
              "maximum_ifma_bits must keep every sum of products below 2^64");
static_assert(limb_count_for_bits(maximum_ifma_bits + 1) > maximum_limb_count,
              "maximum_ifma_bits should be the largest size that the bound allows");

/// Limb index of the value of word_count words: bits 52 * index up to
/// 52 * index + 51. Bits above the top word count as zero.
Word limb_of_words(const Word* words, std::size_t word_count, std::size_t index) noexcept {
    const std::size_t bit = index * limb_bits;
    const std::size_t word = bit / 64;
    const unsigned shift = static_cast<unsigned>(bit % 64);
    if (word >= word_count) {
        return 0;
    }
    Word limb = words[word] >> shift;
    // A limb that starts above bit 12 of a word continues into the next one.
    if (shift > 64 - limb_bits && word + 1 < word_count) {
        limb |= words[word + 1] << (64 - shift);
    }
    return limb & limb_mask;
}

/// Writes the value of limb_count limbs, limb i at limbs[i * stride], as
/// word_count words. The value must be below 2^(64 * word_count): bits that
/// fall above the top word are left out.
void limbs_to_words(const Word* limbs, std::size_t limb_count, std::size_t stride, Word* words,
                    std::size_t word_count) noexcept {
    std::fill(words, words + word_count, Word{0});
    for (std::size_t index = 0; index < limb_count; ++index) {
        const Word limb = limbs[index * stride];
        const std::size_t bit = index * limb_bits;
        const std::size_t word = bit / 64;
        const unsigned shift = static_cast<unsigned>(bit % 64);
        if (word < word_count) {
            words[word] |= limb << shift;
        }
        if (shift > 64 - limb_bits && word + 1 < word_count) {
            words[word + 1] |= limb >> (64 - shift);
        }
    }
}

/// Writes the value of word_count words as limb_count limbs, with each limb
/// repeated in all lane_count lanes of its vector.
void repeat_in_lanes(const Word* words, std::size_t word_count, Word* lanes, std::size_t limb_count,
                     std::size_t lane_count) noexcept {
    for (std::size_t index = 0; index < limb_count; ++index) {
        const Word limb = limb_of_words(words, word_count, index);
        std::fill(lanes + index * lane_count, lanes + (index + 1) * lane_count, limb);
    }
}

// ### Kernel Choice ###

// The forced kernel from force_base_kernel, as the integer value of the enum.
// Reads and writes are atomic so that a test that sets it never races with a
// library thread that reads it.
std::atomic<int> forced_kernel{static_cast<int>(BaseKernel::automatic)};

#if defined(PRIME_CAPACITOR_IFMA_KERNEL)

// ### Vector Operations ###

// The kernels are compiled for AVX-512 through target attributes on each
// function, not through compiler flags for the whole file. A whole-file flag
// would let the compiler use AVX-512 in any inline function from a header,
// such as a std::vector member, and the linker may keep that copy for the
// whole program, which would then fail on a processor without AVX-512.
#  define PRIME_CAPACITOR_IFMA_TARGET __attribute__((target("avx512f,avx512ifma,avx512vl")))

/// Operations on eight 64-bit lanes in a 512-bit register.
///
/// The kernels were also measured with four lanes in 256-bit registers. The
/// processor used for the measurement, CPUID family 6 model 173, issues two
/// IFMA instructions per cycle at either width, so eight lanes ran 1.4 to 1.7
/// times as fast as four at every size from 128 to 4,096 bits, and only the
/// 512-bit form is kept. The kernels take the lane operations as a template
/// parameter, so another width needs only another struct like this one.
// TODO: Offer four lanes in 256-bit registers on processors that lower their
// clock speed for 512-bit instructions, if a measurement there shows that
// four lanes are faster.
struct Lanes512 {
    using Vector = __m512i;
    static constexpr std::size_t lane_count = 8;

    PRIME_CAPACITOR_IFMA_TARGET static Vector load(const Word* source) noexcept {
        return _mm512_loadu_si512(source);
    }
    PRIME_CAPACITOR_IFMA_TARGET static void store(Word* destination, Vector value) noexcept {
        _mm512_storeu_si512(destination, value);
    }
    PRIME_CAPACITOR_IFMA_TARGET static Vector zero() noexcept { return _mm512_setzero_si512(); }
    PRIME_CAPACITOR_IFMA_TARGET static Vector repeat(Word value) noexcept {
        return _mm512_set1_epi64(static_cast<long long>(value));
    }
    PRIME_CAPACITOR_IFMA_TARGET static Vector add(Vector a, Vector b) noexcept { return _mm512_add_epi64(a, b); }
    /// The low 52 bits of each lane: the limb that a column keeps.
    PRIME_CAPACITOR_IFMA_TARGET static Vector low_limb(Vector value) noexcept {
        return _mm512_and_si512(value, repeat(limb_mask));
    }
    /// Each lane shifted down by 52 bits: the carry into the next column.
    PRIME_CAPACITOR_IFMA_TARGET static Vector carry_of(Vector value) noexcept {
        return _mm512_srli_epi64(value, limb_bits);
    }
    /// sum + the low 52 bits of a * b, in each lane.
    PRIME_CAPACITOR_IFMA_TARGET static Vector add_low_product(Vector sum, Vector a, Vector b) noexcept {
        return _mm512_madd52lo_epu64(sum, a, b);
    }
    /// sum + the high 52 bits of the 104-bit product a * b, in each lane.
    PRIME_CAPACITOR_IFMA_TARGET static Vector add_high_product(Vector sum, Vector a, Vector b) noexcept {
        return _mm512_madd52hi_epu64(sum, a, b);
    }
};

// ### Kernels ###

// Every array below holds one vector for each limb: limb i of the value in
// lane l is at index i * lane_count + l. Values and modulus_lanes have L
// vectors followed by padding_limbs vectors of zero, m_values has L vectors,
// and inverse_lanes has one. All values are below 2n with 52-bit limbs, and
// R' = 2^(52 * L) is above 4n.
//
// The products are summed column by column, from the lowest limb up. Column
// c collects the low halves of the products whose limb indexes add up to c
// and the high halves of those that add up to c - 1. While c is below L, a
// multiple m_c of n is added that makes the column a multiple of 2^52: m_c is
// the column times -1/n modulo 2^52. That is Montgomery's reduction one limb
// at a time. Columns 0 to L - 1 then hold only carries, and columns L to 2L - 1
// hold the result, (product + m * n) / R'. With both factors below 2n that is
// below (4n^2 + R' * n) / R' = n * (4n / R' + 1), which is below 2n, and so
// below R' / 2: the carry out of the top column is zero.

/// values = values^2 / R' modulo n, in place, with the result below 2n.
///
/// Each product values[i] * values[j] with i < j appears twice in the square,
/// so it is added once and the sum is doubled. A column then holds at most L
/// cross terms, counted twice, one diagonal term, and 2L terms of m * n:
/// 4L + 1 terms in all, as the bound above needs.
///
/// The columns are summed block_width at a time, each in its own register.
/// Row i of a block adds values[i] times the limbs at c0 - i to
/// c0 + block_width - 1 - i, where c0 is the first column of the block. The
/// next row needs the same limbs moved over by one place plus one new limb,
/// so each row loads two vectors for 2 * block_width multiplications, where
/// summing one column at a time loads two vectors for every two
/// multiplications. Rows whose limbs pass the top limb read the zero limbs at
/// the end of the arrays. Rows that meet the diagonal, where i < j holds only
/// for some columns, are added one product at a time.
///
/// Within a block the columns are then finished in order, because m_c
/// depends on the whole of column c, including the products of the m chosen
/// for the columns just below it in the same block. A block writes result
/// limbs c0 - L and up only after reading every limb it needs, and later
/// blocks read only limbs above those, so the result can replace the input.
template <typename Lanes>
PRIME_CAPACITOR_IFMA_TARGET void square_in_place(Word* values, Word* m_values, const Word* modulus_lanes,
                                                 const Word* inverse_lanes, std::size_t limb_count) noexcept {
    using Vector = typename Lanes::Vector;
    constexpr std::size_t lanes = Lanes::lane_count;
    constexpr std::size_t width = block_width;
    const Vector zero = Lanes::zero();
    const Vector inverse = Lanes::load(inverse_lanes);
    Vector carry = zero;
    Vector high_into_block = zero; // High halves from the last column of the block below.
    for (std::size_t c0 = 0; c0 < 2 * limb_count; c0 += width) {
        Vector low[width];  // Low halves for column c0 + w.
        Vector high[width]; // High halves from column c0 + w, which belong to column c0 + w + 1.
        for (std::size_t w = 0; w < width; ++w) {
            low[w] = zero;
            high[w] = zero;
        }
        // Rows from row_begin up have a limb at or below L - 1 in column c0.
        const std::size_t row_begin = c0 < limb_count ? 0 : c0 - limb_count + 1;

        // ### Cross Terms In Whole Rows ###
        // Below full_end, j = c0 + w - i is above i for every w.
        const std::size_t full_end = (c0 + 1) / 2;
        if (row_begin < full_end) {
            Vector window[width];
            for (std::size_t w = 0; w < width; ++w) {
                window[w] = Lanes::load(values + (c0 + w - row_begin) * lanes);
            }
            for (std::size_t i = row_begin;;) {
                const Vector a = Lanes::load(values + i * lanes);
                for (std::size_t w = 0; w < width; ++w) {
                    low[w] = Lanes::add_low_product(low[w], a, window[w]);
                    high[w] = Lanes::add_high_product(high[w], a, window[w]);
                }
                if (++i == full_end) {
                    break;
                }
                for (std::size_t w = width - 1; w > 0; --w) {
                    window[w] = window[w - 1];
                }
                window[0] = Lanes::load(values + (c0 - i) * lanes);
            }
        }

        // ### Cross Terms In Rows That Meet The Diagonal ###
        for (std::size_t i = std::max(full_end, row_begin); 2 * i + 1 < c0 + width; ++i) {
            const Vector a = Lanes::load(values + i * lanes);
            for (std::size_t w = 0; w < width; ++w) {
                if (c0 + w > 2 * i) {
                    const Vector b = Lanes::load(values + (c0 + w - i) * lanes);
                    low[w] = Lanes::add_low_product(low[w], a, b);
                    high[w] = Lanes::add_high_product(high[w], a, b);
                }
            }
        }

        // ### Doubling And Diagonal Terms ###
        for (std::size_t w = 0; w < width; ++w) {
            low[w] = Lanes::add(low[w], low[w]);
            high[w] = Lanes::add(high[w], high[w]);
            const std::size_t column = c0 + w;
            if (column % 2 == 0 && column / 2 < limb_count) {
                const Vector a = Lanes::load(values + (column / 2) * lanes);
                low[w] = Lanes::add_low_product(low[w], a, a);
                high[w] = Lanes::add_high_product(high[w], a, a);
            }
        }

        // ### Terms Of m * n For The m Chosen Below The Block ###
        const std::size_t chosen_end = std::min(c0, limb_count);
        if (row_begin < chosen_end) {
            Vector window[width];
            for (std::size_t w = 0; w < width; ++w) {
                window[w] = Lanes::load(modulus_lanes + (c0 + w - row_begin) * lanes);
            }
            for (std::size_t i = row_begin;;) {
                const Vector m = Lanes::load(m_values + i * lanes);
                for (std::size_t w = 0; w < width; ++w) {
                    low[w] = Lanes::add_low_product(low[w], m, window[w]);
                    high[w] = Lanes::add_high_product(high[w], m, window[w]);
                }
                if (++i == chosen_end) {
                    break;
                }
                for (std::size_t w = width - 1; w > 0; --w) {
                    window[w] = window[w - 1];
                }
                window[0] = Lanes::load(modulus_lanes + (c0 - i) * lanes);
            }
        }

        // ### Finish The Columns Of The Block In Order ###
        // Both loops run over the whole block width, so the compiler can
        // unroll them and keep low and high in registers.
        for (std::size_t t = 0; t < width; ++t) {
            const std::size_t column = c0 + t;
            if (column >= 2 * limb_count) {
                break;
            }
            Vector sum = Lanes::add(Lanes::add(carry, t == 0 ? high_into_block : high[t - 1]), low[t]);
            if (column < limb_count) {
                // m_c * n_0 is -sum modulo 2^52, so adding its low half leaves
                // a multiple of 2^52. Its other products belong to the columns
                // above: those of this block get them here, and later blocks
                // read m_c from m_values.
                const Vector m = Lanes::add_low_product(zero, sum, inverse);
                Lanes::store(m_values + column * lanes, m);
                for (std::size_t w = 0; w < width; ++w) {
                    if (w >= t) {
                        const Vector n = Lanes::load(modulus_lanes + (w - t) * lanes);
                        if (w == t) {
                            sum = Lanes::add_low_product(sum, m, n);
                        } else {
                            low[w] = Lanes::add_low_product(low[w], m, n);
                        }
                        high[w] = Lanes::add_high_product(high[w], m, n);
                    }
                }
            } else {
                Lanes::store(values + (column - limb_count) * lanes, Lanes::low_limb(sum));
            }
            carry = Lanes::carry_of(sum);
        }
        high_into_block = high[width - 1];
    }
}

/// values = values * factors / R' modulo n, in place, with the result below
/// 2n. factors may be the same array as values.
///
/// A column holds at most L low and L high halves of values * factors and
/// as many of m * n: 4L terms, within the bound above. Column c reads limbs
/// from c - L + 1 up and writes limb c - L, so the result can replace values.
template <typename Lanes>
PRIME_CAPACITOR_IFMA_TARGET void multiply_in_place(Word* values, const Word* factors, Word* m_values,
                                                   const Word* modulus_lanes, const Word* inverse_lanes,
                                                   std::size_t limb_count) noexcept {
    using Vector = typename Lanes::Vector;
    constexpr std::size_t lanes = Lanes::lane_count;
    const Vector zero = Lanes::zero();
    const Vector inverse = Lanes::load(inverse_lanes);
    const Vector modulus_low = Lanes::load(modulus_lanes);
    Vector carry = zero;
    Vector product_next = zero;
    Vector reduction_next = zero;
    for (std::size_t column = 0; column < 2 * limb_count; ++column) {
        Vector product_sum = product_next;
        Vector reduction_sum = reduction_next;
        product_next = zero;
        reduction_next = zero;
        const std::size_t first = column < limb_count ? 0 : column - limb_count + 1;
        const std::size_t last = std::min(column, limb_count - 1);
        for (std::size_t i = first; i <= last; ++i) {
            const Vector a = Lanes::load(values + i * lanes);
            const Vector b = Lanes::load(factors + (column - i) * lanes);
            product_sum = Lanes::add_low_product(product_sum, a, b);
            product_next = Lanes::add_high_product(product_next, a, b);
        }
        const std::size_t end = std::min(column, limb_count);
        for (std::size_t i = first; i < end; ++i) {
            const Vector m = Lanes::load(m_values + i * lanes);
            const Vector n = Lanes::load(modulus_lanes + (column - i) * lanes);
            reduction_sum = Lanes::add_low_product(reduction_sum, m, n);
            reduction_next = Lanes::add_high_product(reduction_next, m, n);
        }
        Vector sum = Lanes::add(carry, Lanes::add(product_sum, reduction_sum));
        if (column < limb_count) {
            const Vector m = Lanes::add_low_product(zero, sum, inverse);
            Lanes::store(m_values + column * lanes, m);
            sum = Lanes::add_low_product(sum, m, modulus_low);
            reduction_next = Lanes::add_high_product(reduction_next, m, modulus_low);
        } else {
            Lanes::store(values + (column - limb_count) * lanes, Lanes::low_limb(sum));
        }
        carry = Lanes::carry_of(sum);
    }
}

/// values = values * smalls / 2^52 modulo n, in place, for the small numbers
/// below 2^51 in the lanes of small_lanes. The result stays below 2n.
///
/// This costs 4L multiplications instead of the 3L^2 of a square. One limb of
/// reduction is enough: m = (values * smalls) * (-1/n) modulo 2^52 makes the
/// lowest limb of values * smalls + m * n zero. The sum is below
/// 2n * 2^51 + 2^52 * n = 2^53 * n, so after the division by 2^52 the result
/// is below 2n. Each column holds at most four terms and a carry.
template <typename Lanes>
PRIME_CAPACITOR_IFMA_TARGET void multiply_small_in_place(Word* values, const Word* small_lanes,
                                                         const Word* modulus_lanes, const Word* inverse_lanes,
                                                         std::size_t limb_count) noexcept {
    using Vector = typename Lanes::Vector;
    constexpr std::size_t lanes = Lanes::lane_count;
    const Vector zero = Lanes::zero();
    const Vector smalls = Lanes::load(small_lanes);
    const Vector lowest = Lanes::add_low_product(zero, Lanes::load(values), smalls);
    const Vector m = Lanes::add_low_product(zero, lowest, Lanes::load(inverse_lanes));
    Vector carry = Lanes::carry_of(Lanes::add_low_product(lowest, m, Lanes::load(modulus_lanes)));
    // Column j becomes limb j - 1 of the result. It reads limbs j - 1 and j
    // of values, and limb j - 1 is written only after it has been read.
    for (std::size_t j = 1; j < limb_count; ++j) {
        const Vector below = Lanes::load(values + (j - 1) * lanes);
        const Vector here = Lanes::load(values + j * lanes);
        Vector from_values = Lanes::add_high_product(zero, below, smalls);
        from_values = Lanes::add_low_product(from_values, here, smalls);
        Vector from_modulus = Lanes::add_high_product(zero, m, Lanes::load(modulus_lanes + (j - 1) * lanes));
        from_modulus = Lanes::add_low_product(from_modulus, m, Lanes::load(modulus_lanes + j * lanes));
        const Vector sum = Lanes::add(carry, Lanes::add(from_values, from_modulus));
        Lanes::store(values + (j - 1) * lanes, Lanes::low_limb(sum));
        carry = Lanes::carry_of(sum);
    }
    const std::size_t top = limb_count - 1;
    Vector sum = Lanes::add_high_product(carry, Lanes::load(values + top * lanes), smalls);
    sum = Lanes::add_high_product(sum, m, Lanes::load(modulus_lanes + top * lanes));
    // The result is below 2n, which is below R' / 2, so this limb has no carry.
    Lanes::store(values + top * lanes, Lanes::low_limb(sum));
}

/// The loop of power_of_small_bases: values = R' * (bases * 2^-52)^exponent,
/// then times factors / R'. Starting from R', the form of 1, a square keeps
/// the form R' * x and a multiplication by a base adds one factor of
/// base * 2^-52, so the loop ends with R' * bases^exponent * 2^(-52 *
/// exponent), all modulo n.
template <typename Lanes>
PRIME_CAPACITOR_IFMA_TARGET void power_in_place(Word* values, Word* m_values, const Word* factors, const Word* bases,
                                                const Word* exponent, std::size_t exponent_bits,
                                                const Word* one_limbs, const Word* modulus_lanes,
                                                const Word* inverse_lanes, std::size_t limb_count) noexcept {
    constexpr std::size_t lanes = Lanes::lane_count;
    for (std::size_t i = 0; i < limb_count; ++i) {
        Lanes::store(values + i * lanes, Lanes::repeat(one_limbs[i]));
    }
    if (exponent_bits > 0) {
        // The top bit of the exponent is set, and the square of the form of 1
        // is the form of 1, so the first step is one multiplication.
        multiply_small_in_place<Lanes>(values, bases, modulus_lanes, inverse_lanes, limb_count);
        for (std::size_t bit = exponent_bits - 1; bit-- > 0;) {
            square_in_place<Lanes>(values, m_values, modulus_lanes, inverse_lanes, limb_count);
            if (((exponent[bit / 64] >> (bit % 64)) & 1u) != 0) {
                multiply_small_in_place<Lanes>(values, bases, modulus_lanes, inverse_lanes, limb_count);
            }
        }
    }
    multiply_in_place<Lanes>(values, factors, m_values, modulus_lanes, inverse_lanes, limb_count);
}

#endif // PRIME_CAPACITOR_IFMA_KERNEL

} // namespace

// ### Kernel Choice ###

bool base_kernel_available(BaseKernel kernel) noexcept {
    switch (kernel) {
    case BaseKernel::automatic:
    case BaseKernel::scalar:
        return true;
    case BaseKernel::ifma:
        return ifma_kernels_available();
    }
    return false;
}

BaseKernel choose_base_kernel(std::size_t bits) noexcept {
    const bool ifma_fits = bits <= maximum_ifma_bits;
    const BaseKernel forced = static_cast<BaseKernel>(forced_kernel.load(std::memory_order_relaxed));
    if (forced != BaseKernel::automatic) {
        return forced == BaseKernel::scalar || ifma_fits ? forced : BaseKernel::scalar;
    }
    return ifma_kernels_available() && ifma_fits ? BaseKernel::ifma : BaseKernel::scalar;
}

bool force_base_kernel(BaseKernel kernel) noexcept {
    if (!base_kernel_available(kernel)) {
        return false;
    }
    forced_kernel.store(static_cast<int>(kernel), std::memory_order_relaxed);
    return true;
}

// ### Arithmetic on Several Numbers at Once ###

IfmaModulus::IfmaModulus(const BigMontgomery& scalar) {
    if (!ifma_kernels_available()) {
        throw std::invalid_argument("This build or processor cannot run the IFMA kernels. Use the scalar kernel.");
    }
    const std::size_t k = scalar.size();
    const std::size_t bits = bit_length_of_words(scalar.modulus(), k);
    if (bits > maximum_ifma_bits) {
        throw std::invalid_argument("The modulus has more bits than the IFMA kernels accept. Use the scalar kernel.");
    }
    lane_count_ = lanes_of(BaseKernel::ifma);
    word_count_ = k;
    limb_count_ = limb_count_for_bits(bits);

    // The limbs past the top limb stay zero, as the square kernel needs.
    modulus_lanes_.assign((limb_count_ + padding_limbs) * lane_count_, 0);
    repeat_in_lanes(scalar.modulus(), k, modulus_lanes_.data(), limb_count_, lane_count_);

    // -1/n modulo 2^64, reduced modulo 2^52, is -1/n modulo 2^52.
    const Word inverse = (0 - inverse_modulo_2_to_64(scalar.modulus()[0])) & limb_mask;
    inverse_lanes_.assign(lane_count_, inverse);

    // R' mod n, by doubling 1 a total of 52 * L times with the scalar code.
    std::vector<Word> one(k, 0);
    one[0] = 1;
    for (std::size_t step = 0; step < limb_bits * limb_count_; ++step) {
        scalar.double_value(one.data());
    }
    one_limbs_.resize(limb_count_);
    for (std::size_t index = 0; index < limb_count_; ++index) {
        one_limbs_[index] = limb_of_words(one.data(), k, index);
    }
}

std::vector<Word> IfmaModulus::correction_for_bases(const BigMontgomery& scalar,
                                                    const std::vector<Word>& two_to_exponent) {
    // 52 is 110100 in binary. Reading its bits from the top gives the powers
    // x, x^3, x^6, x^13, x^26, and x^52.
    const Word* x = two_to_exponent.data();
    std::vector<Word> power = two_to_exponent;
    Word* p = power.data();
    scalar.square(p, p);
    scalar.multiply(p, x, p);
    scalar.square(p, p);
    scalar.square(p, p);
    scalar.multiply(p, x, p);
    scalar.square(p, p);
    scalar.square(p, p);
    return power;
}

void IfmaModulus::check_workspace(const IfmaWorkspace& workspace) const {
    if (workspace.lane_count_ != lane_count_ || workspace.limb_count_ != limb_count_) {
        throw std::invalid_argument("The IFMA workspace was made for a different modulus or kernel.");
    }
}

void IfmaModulus::check_smalls(const Word* smalls) const {
    for (std::size_t lane = 0; lane < lane_count_; ++lane) {
        if (smalls[lane] >= (Word{1} << 51)) {
            throw std::invalid_argument("A base for the IFMA kernels is 2^51 or more. Use a base below 2^51.");
        }
    }
}

void IfmaModulus::load_values(const Word* const* values, Word* limbs) const {
    const std::size_t k = word_count_;
    // 2n, to check that every value is below it, as the kernels need.
    // Lane 0 of modulus_lanes_ holds the limbs of n.
    std::vector<Word> twice_modulus(k + 1, 0);
    limbs_to_words(modulus_lanes_.data(), limb_count_, lane_count_, twice_modulus.data(), k + 1);
    Word top_bit = 0;
    for (std::size_t i = 0; i <= k; ++i) {
        const Word word = twice_modulus[i];
        twice_modulus[i] = (word << 1) | top_bit;
        top_bit = word >> 63;
    }
    for (std::size_t lane = 0; lane < lane_count_; ++lane) {
        if (compare_words(values[lane], twice_modulus.data(), k + 1) >= 0) {
            throw std::invalid_argument("A value for the IFMA kernels is 2n or more. Use a value below 2n.");
        }
        for (std::size_t index = 0; index < limb_count_; ++index) {
            limbs[index * lane_count_ + lane] = limb_of_words(values[lane], k + 1, index);
        }
    }
}

void IfmaModulus::store_values(const Word* limbs, Word* const* values) const {
    // Each value is below 2n, which is below 2^(64k + 1), so k + 1 words hold it.
    for (std::size_t lane = 0; lane < lane_count_; ++lane) {
        limbs_to_words(limbs + lane, limb_count_, lane_count_, values[lane], word_count_ + 1);
    }
}

void IfmaModulus::power_of_small_bases(const Word* bases, const Word* exponent, std::size_t exponent_bits,
                                       const Word* correction, Word* const* results,
                                       IfmaWorkspace& workspace) const {
    check_workspace(workspace);
    check_smalls(bases);
    // The kernel loop starts with a multiplication for the top bit, which
    // would give a wrong power if that bit were 0.
    if (exponent_bits > 0 && ((exponent[(exponent_bits - 1) / 64] >> ((exponent_bits - 1) % 64)) & 1u) == 0) {
        throw std::invalid_argument("The top bit of the exponent for the IFMA kernels is 0. Pass the bit length of "
                                    "the exponent.");
    }
    std::copy(bases, bases + lane_count_, workspace.bases());
    repeat_in_lanes(correction, word_count_, workspace.factors(), limb_count_, lane_count_);
#if defined(PRIME_CAPACITOR_IFMA_KERNEL)
    power_in_place<Lanes512>(workspace.values(), workspace.m_values(), workspace.factors(), workspace.bases(),
                             exponent, exponent_bits, one_limbs_.data(), modulus_lanes_.data(), inverse_lanes_.data(),
                             limb_count_);
#else
    // No object can be made without the kernels, so this is never reached.
    static_cast<void>(exponent);
    static_cast<void>(exponent_bits);
#endif
    store_values(workspace.values(), results);
}

void IfmaModulus::square(Word* const* values, IfmaWorkspace& workspace) const {
    check_workspace(workspace);
    load_values(values, workspace.values());
#if defined(PRIME_CAPACITOR_IFMA_KERNEL)
    square_in_place<Lanes512>(workspace.values(), workspace.m_values(), modulus_lanes_.data(), inverse_lanes_.data(),
                              limb_count_);
#endif
    store_values(workspace.values(), values);
}

void IfmaModulus::multiply(Word* const* values, const Word* const* factors, IfmaWorkspace& workspace) const {
    check_workspace(workspace);
    load_values(values, workspace.values());
    load_values(factors, workspace.factors());
#if defined(PRIME_CAPACITOR_IFMA_KERNEL)
    multiply_in_place<Lanes512>(workspace.values(), workspace.factors(), workspace.m_values(), modulus_lanes_.data(),
                                inverse_lanes_.data(), limb_count_);
#endif
    store_values(workspace.values(), values);
}

void IfmaModulus::multiply_small(Word* const* values, const Word* smalls, IfmaWorkspace& workspace) const {
    check_workspace(workspace);
    check_smalls(smalls);
    load_values(values, workspace.values());
    std::copy(smalls, smalls + lane_count_, workspace.bases());
#if defined(PRIME_CAPACITOR_IFMA_KERNEL)
    multiply_small_in_place<Lanes512>(workspace.values(), workspace.bases(), modulus_lanes_.data(),
                                      inverse_lanes_.data(), limb_count_);
#endif
    store_values(workspace.values(), values);
}

IfmaWorkspace::IfmaWorkspace(const IfmaModulus& modulus)
    : lane_count_(modulus.lane_count()),
      limb_count_(modulus.limb_count()),
      block_size_((modulus.limb_count() + padding_limbs) * modulus.lane_count()),
      // Three blocks, then the bases. Every word starts at zero, and the
      // kernels write only the L limbs of each value, so the padding limbs
      // stay zero. Each block is a whole number of 8-word vectors, so every
      // block starts on a 64-byte boundary, as the first one does.
      storage_(3 * block_size_ + lane_count_, 0) {}

} // namespace prime_capacitor::detail
