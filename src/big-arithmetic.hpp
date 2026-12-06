/*
This file is part of Prime Capacitor
big-arithmetic.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-02
Summary: Arithmetic on numbers stored as arrays of 64-bit words, lowest word
         first: carries, comparison, small remainders, full squares, and
         Montgomery multiplication modulo a large odd number. On x86-64
         processors with the BMI2 and ADX features, the inner loops use MULX,
         ADCX and ADOX. Also holds the processor checks for those features and
         for the AVX-512 IFMA kernels in ifma-arithmetic.cpp.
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

#ifndef PRIME_CAPACITOR_BIG_ARITHMETIC_HPP
#define PRIME_CAPACITOR_BIG_ARITHMETIC_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "bit-operations.hpp"
#include "montgomery.hpp"

// The MULX/ADCX/ADOX row kernel is GCC-style inline assembly, so it is built
// only for x86-64 with GCC or Clang. It also needs 64-bit pointers, because it
// addresses memory with 64-bit registers, so the x32 ABI (-mx32) leaves it
// out. Defining PRIME_CAPACITOR_NO_ADX removes it, which lets the tests cover
// the portable loops on any processor. On a processor with AVX-512 IFMA, the
// bases after base 2 also need PRIME_CAPACITOR_NO_IFMA to run on those loops.
// PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY removes it too, so that option runs
// only portable code: the portable 64-by-64-bit product and the portable loops
// that use it.
#if defined(__x86_64__) && defined(__LP64__) && (defined(__GNUC__) || defined(__clang__)) && \
    !defined(PRIME_CAPACITOR_NO_ADX) && !defined(PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY)
#  define PRIME_CAPACITOR_ADX_KERNEL 1
#endif

// The AVX-512 IFMA kernels in ifma-arithmetic.cpp are written with compiler
// intrinsics inside functions that carry GCC-style target attributes, which
// GCC and Clang support. They are built for the same targets as the ADX
// kernel, x86-64 with 64-bit pointers, so the x32 ABI leaves them out too and
// both kernels have the same set of supported builds. Defining
// PRIME_CAPACITOR_NO_IFMA removes them, which lets the tests cover the ADX and
// portable loops on a processor with IFMA. PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY
// removes them too.
// TODO: Build the IFMA kernels with the Microsoft compiler too. It has the
// same intrinsics, but no target attributes, and it reads the processor
// features with __cpuidex and _xgetbv instead of inline assembly.
#if defined(__x86_64__) && defined(__LP64__) && (defined(__GNUC__) || defined(__clang__)) && \
    !defined(PRIME_CAPACITOR_NO_IFMA) && !defined(PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY)
#  define PRIME_CAPACITOR_IFMA_KERNEL 1
#endif

namespace prime_capacitor::detail {

using Word = std::uint64_t;

// ### Word Arithmetic ###

/// a + b + carry. carry must be 0 or 1 and receives the carry out, 0 or 1.
inline Word add_with_carry(Word a, Word b, Word& carry) noexcept {
    const Word partial = a + carry;
    const Word carry_in = static_cast<Word>(partial < carry);
    const Word sum = partial + b;
    carry = carry_in + static_cast<Word>(sum < b);
    return sum;
}

/// a - b - borrow. borrow must be 0 or 1 and receives the borrow out, 0 or 1.
inline Word subtract_with_borrow(Word a, Word b, Word& borrow) noexcept {
    const Word difference = a - b;
    const Word borrow_out = static_cast<Word>(a < b);
    const Word result = difference - borrow;
    borrow = borrow_out + static_cast<Word>(difference < borrow);
    return result;
}

/// a * b + c + d, returned as a low word with the high word in high. The sum
/// always fits in 128 bits, because (2^64 - 1)^2 + 2 * (2^64 - 1) = 2^128 - 1.
inline Word multiply_add(Word a, Word b, Word c, Word d, Word& high) noexcept {
#if defined(PRIME_CAPACITOR_MULTIPLY_INT128)
    // With a 128-bit type the compiler can use the carry flag directly.
    const UnsignedInt128 sum = static_cast<UnsignedInt128>(a) * b + c + d;
    high = static_cast<Word>(sum >> 64);
    return static_cast<Word>(sum);
#else
    const Product128 product = multiply_full(a, b);
    Word low = product.low + c;
    Word carry = static_cast<Word>(low < c);
    low += d;
    carry += static_cast<Word>(low < d);
    high = product.high + carry;
    return low;
#endif
}

// ### Arrays of Words ###

/// Compares a and b, which both have count words: negative, 0, or positive.
inline int compare_words(const Word* a, const Word* b, std::size_t count) noexcept {
    for (std::size_t i = count; i-- > 0;) {
        if (a[i] != b[i]) {
            return a[i] < b[i] ? -1 : 1;
        }
    }
    return 0;
}

/// a -= b over count words. Returns the borrow out of the top word.
inline Word subtract_words(Word* a, const Word* b, std::size_t count) noexcept {
    Word borrow = 0;
    for (std::size_t i = 0; i < count; ++i) {
        a[i] = subtract_with_borrow(a[i], b[i], borrow);
    }
    return borrow;
}

/// The number of bits needed to write the value of count words in binary.
inline std::size_t bit_length_of_words(const Word* words, std::size_t count) noexcept {
    for (std::size_t i = count; i-- > 0;) {
        if (words[i] != 0) {
            return i * 64 + bit_length(words[i]);
        }
    }
    return 0;
}

/// The remainder of the value of count words divided by divisor, which must be
/// from 1 to 2^32 - 1.
///
/// The value is read 32 bits at a time, so every intermediate number fits in 64
/// bits. This needs no 128-bit division, which not every compiler offers.
inline std::uint32_t remainder_of_words(const Word* words, std::size_t count, std::uint32_t divisor) noexcept {
    const Word low_mask = 0xFFFFFFFFu;
    Word remainder = 0;
    for (std::size_t i = count; i-- > 0;) {
        remainder = ((remainder << 32) | (words[i] >> 32)) % divisor;
        remainder = ((remainder << 32) | (words[i] & low_mask)) % divisor;
    }
    return static_cast<std::uint32_t>(remainder);
}

// ### Processor Features on x86-64 ###

#if defined(PRIME_CAPACITOR_ADX_KERNEL) || defined(PRIME_CAPACITOR_IFMA_KERNEL)

/// The four registers that the CPUID instruction writes.
struct CpuidResult {
    unsigned eax;
    unsigned ebx;
    unsigned ecx;
    unsigned edx;
};

/// Runs the CPUID instruction for one leaf and subleaf.
///
/// The CPUID macros in Clang's cpuid.h are written in AT&T syntax only and do
/// not build with -masm=intel. CPUID takes no written operands, so this one
/// line reads the same in both syntaxes.
inline CpuidResult run_cpuid(unsigned leaf, unsigned subleaf) noexcept {
    CpuidResult result{};
    __asm__ volatile("cpuid"
                     : "=a"(result.eax), "=b"(result.ebx), "=c"(result.ecx), "=d"(result.edx)
                     : "a"(leaf), "c"(subleaf));
    return result;
}

#endif // PRIME_CAPACITOR_ADX_KERNEL || PRIME_CAPACITOR_IFMA_KERNEL

#if defined(PRIME_CAPACITOR_IFMA_KERNEL)

/// True when the processor offers AVX-512F, AVX-512 IFMA, and AVX-512VL, and
/// the operating system saves the vector registers that they use.
///
/// The processor features alone are not enough: an operating system that does
/// not save the 512-bit registers on a thread switch would let one thread
/// overwrite another thread's values. CPUID leaf 1 reports OSXSAVE when the
/// operating system enables XGETBV, and XGETBV(0) returns the register states
/// that it saves: bit 1 for SSE, bit 2 for AVX, and bits 5, 6, and 7 for the
/// AVX-512 mask registers and the two halves of the 512-bit register file.
/// XGETBV takes no written operands, so the line reads the same in AT&T and
/// Intel syntax, as run_cpuid does.
inline bool processor_has_ifma() noexcept {
    if (run_cpuid(0, 0).eax < 7) {
        return false;
    }
    const bool os_uses_xsave = (run_cpuid(1, 0).ecx & (1u << 27)) != 0;
    if (!os_uses_xsave) {
        return false; // XGETBV would fault, so it must not run.
    }
    unsigned saved_low = 0;
    unsigned saved_high = 0;
    __asm__ volatile("xgetbv" : "=a"(saved_low), "=d"(saved_high) : "c"(0u));
    static_cast<void>(saved_high); // The states that the check needs are all in the low half.
    const unsigned needed_states = (1u << 1) | (1u << 2) | (1u << 5) | (1u << 6) | (1u << 7);
    if ((saved_low & needed_states) != needed_states) {
        return false;
    }
    const unsigned ebx = run_cpuid(7, 0).ebx;
    const bool has_avx512f = (ebx & (1u << 16)) != 0;
    const bool has_avx512ifma = (ebx & (1u << 21)) != 0;
    const bool has_avx512vl = (ebx & (1u << 31)) != 0;
    return has_avx512f && has_avx512ifma && has_avx512vl;
}

#endif // PRIME_CAPACITOR_IFMA_KERNEL

/// True when the IFMA kernels are built in and this processor can run them.
/// The processor is checked once, on the first call. The C++ language makes
/// that first check safe when several threads call at once.
inline bool ifma_kernels_available() noexcept {
#if defined(PRIME_CAPACITOR_IFMA_KERNEL)
    static const bool available = processor_has_ifma();
    return available;
#else
    return false;
#endif
}

// ### Row Kernel for x86-64 with ADX ###

#if defined(PRIME_CAPACITOR_ADX_KERNEL)

/// True when the processor offers BMI2 (MULX) and ADX (ADCX and ADOX). The
/// library is built for the baseline x86-64 instruction set, so this is
/// checked at run time instead of at compile time.
inline bool processor_has_adx() noexcept {
    // Leaf 0 reports the highest leaf; leaf 7 holds the features below.
    if (run_cpuid(0, 0).eax < 7) {
        return false;
    }
    const unsigned ebx = run_cpuid(7, 0).ebx;
    const bool has_bmi2 = (ebx & (1u << 8)) != 0;
    const bool has_adx = (ebx & (1u << 19)) != 0;
    return has_bmi2 && has_adx;
}

/// r[0..count) += a[0..count) * b, returning the carry word. The sum always
/// fits, because r + a * b < 2^(64 count) * 2^64.
///
/// There are two carry chains: ADCX adds the high half of the previous
/// product through the carry flag, and ADOX adds the word already in r through
/// the overflow flag. The processor can run both at once, which an ordinary
/// add-with-carry loop does not allow. The loop counter moves with LEA and
/// JRCXZ, which leave both flags unchanged. Each instruction is written in
/// AT&T syntax and in Intel syntax, separated by a bar inside braces, and the
/// compiler keeps the one that matches the syntax it writes, so the kernel
/// also builds with -masm=intel. The labels are names made unique by %=,
/// because Clang reads a numbered label such as 1b as a binary number in
/// Intel syntax. Only call this when processor_has_adx() is true.
inline Word add_row_adx(Word* r, const Word* a, std::size_t count, Word b) noexcept {
    std::size_t single_count = count & 3;
    const std::size_t block_count = count >> 2;
    Word carry;
    __asm__ volatile(
        "{xorl %%eax, %%eax|xor eax, eax}\n\t" // Carry word = 0; also clears CF and OF.
        "jrcxz .Lpc_row_blocks%=\n"
        ".Lpc_row_single%=:\n\t" // One word at a time until a multiple of four remain.
        "{mulxq (%[a]), %%r8, %%r9|mulx r9, r8, QWORD PTR [%[a]]}\n\t"
        "{adcxq %%rax, %%r8|adcx r8, rax}\n\t"
        "{adoxq (%[r]), %%r8|adox r8, QWORD PTR [%[r]]}\n\t"
        "{movq %%r8, (%[r])|mov QWORD PTR [%[r]], r8}\n\t"
        "{movq %%r9, %%rax|mov rax, r9}\n\t"
        "{leaq 8(%[a]), %[a]|lea %[a], [%[a] + 8]}\n\t"
        "{leaq 8(%[r]), %[r]|lea %[r], [%[r] + 8]}\n\t"
        "{leaq -1(%%rcx), %%rcx|lea rcx, [rcx - 1]}\n\t"
        "jrcxz .Lpc_row_blocks%=\n\t"
        "jmp .Lpc_row_single%=\n"
        ".Lpc_row_blocks%=:\n\t"
        "{movq %[blocks], %%rcx|mov rcx, %[blocks]}\n\t"
        "jrcxz .Lpc_row_done%=\n"
        ".Lpc_row_block%=:\n\t" // Four words per pass.
        "{mulxq 0(%[a]), %%r8, %%r9|mulx r9, r8, QWORD PTR [%[a]]}\n\t"
        "{adcxq %%rax, %%r8|adcx r8, rax}\n\t"
        "{adoxq 0(%[r]), %%r8|adox r8, QWORD PTR [%[r]]}\n\t"
        "{movq %%r8, 0(%[r])|mov QWORD PTR [%[r]], r8}\n\t"
        "{mulxq 8(%[a]), %%r10, %%rax|mulx rax, r10, QWORD PTR [%[a] + 8]}\n\t"
        "{adcxq %%r9, %%r10|adcx r10, r9}\n\t"
        "{adoxq 8(%[r]), %%r10|adox r10, QWORD PTR [%[r] + 8]}\n\t"
        "{movq %%r10, 8(%[r])|mov QWORD PTR [%[r] + 8], r10}\n\t"
        "{mulxq 16(%[a]), %%r8, %%r9|mulx r9, r8, QWORD PTR [%[a] + 16]}\n\t"
        "{adcxq %%rax, %%r8|adcx r8, rax}\n\t"
        "{adoxq 16(%[r]), %%r8|adox r8, QWORD PTR [%[r] + 16]}\n\t"
        "{movq %%r8, 16(%[r])|mov QWORD PTR [%[r] + 16], r8}\n\t"
        "{mulxq 24(%[a]), %%r10, %%rax|mulx rax, r10, QWORD PTR [%[a] + 24]}\n\t"
        "{adcxq %%r9, %%r10|adcx r10, r9}\n\t"
        "{adoxq 24(%[r]), %%r10|adox r10, QWORD PTR [%[r] + 24]}\n\t"
        "{movq %%r10, 24(%[r])|mov QWORD PTR [%[r] + 24], r10}\n\t"
        "{leaq 32(%[a]), %[a]|lea %[a], [%[a] + 32]}\n\t"
        "{leaq 32(%[r]), %[r]|lea %[r], [%[r] + 32]}\n\t"
        "{leaq -1(%%rcx), %%rcx|lea rcx, [rcx - 1]}\n\t"
        "jrcxz .Lpc_row_done%=\n\t"
        "jmp .Lpc_row_block%=\n"
        ".Lpc_row_done%=:\n\t" // Fold both pending carries into the carry word.
        "{movl $0, %%r8d|mov r8d, 0}\n\t" // MOV keeps the flags; XOR would clear them.
        "{adcxq %%r8, %%rax|adcx rax, r8}\n\t"
        "{adoxq %%r8, %%rax|adox rax, r8}\n\t"
        : "=&a"(carry), [a] "+r"(a), [r] "+r"(r), "+c"(single_count), "+d"(b)
        : [blocks] "rm"(block_count)
        : "r8", "r9", "r10", "cc", "memory");
    return carry;
}

#endif // PRIME_CAPACITOR_ADX_KERNEL

/// True when add_row_adx is built in and this processor can run it. The
/// processor is checked once, on the first call.
inline bool row_kernel_available() noexcept {
#if defined(PRIME_CAPACITOR_ADX_KERNEL)
    static const bool available = processor_has_adx();
    return available;
#else
    return false;
#endif
}

// ### Full Squares ###

/// product[0 .. 2 * count) = a^2, where a has count words. product must not
/// overlap a. use_row_kernel selects add_row_adx for the inner loops, and must
/// be true only when row_kernel_available() is.
///
/// Each product a[i] * a[j] with i different from j appears twice in the
/// square, so it is computed once and the sum is doubled. This saves nearly
/// half of the multiplications.
inline void square_words(const Word* a, std::size_t count, Word* product, bool use_row_kernel) noexcept {
    for (std::size_t i = 0; i < 2 * count; ++i) {
        product[i] = 0;
    }
#if defined(PRIME_CAPACITOR_ADX_KERNEL)
    if (use_row_kernel) {
        for (std::size_t i = 0; i + 1 < count; ++i) {
            product[i + count] = add_row_adx(product + 2 * i + 1, a + i + 1, count - 1 - i, a[i]);
        }
    } else
#else
    static_cast<void>(use_row_kernel); // Without the kernel every square uses the portable loop.
#endif
    for (std::size_t i = 0; i < count; ++i) {
        Word carry = 0;
        for (std::size_t j = i + 1; j < count; ++j) {
            product[i + j] = multiply_add(a[i], a[j], product[i + j], carry, carry);
        }
        product[i + count] = carry;
    }
    // The products above sum to less than a^2 / 2, so doubling them cannot
    // carry past the top word.
    Word top_bit = 0;
    for (std::size_t i = 0; i < 2 * count; ++i) {
        const Word word = product[i];
        product[i] = (word << 1) | top_bit;
        top_bit = word >> 63;
    }
    Word carry = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const Product128 diagonal = multiply_full(a[i], a[i]);
        product[2 * i] = add_with_carry(product[2 * i], diagonal.low, carry);
        product[2 * i + 1] = add_with_carry(product[2 * i + 1], diagonal.high, carry);
    }
}

// ### Montgomery Arithmetic for Large Moduli ###

/// Arithmetic modulo one large odd modulus n of k words, on values held in
/// Montgomery form. With R = 2^(64 * k), the Montgomery form of x is
/// (x * R) mod n. Every value passed in or returned has k words and is below n.
///
/// An object keeps working memory, so it must not be used by two threads at
/// once. The library creates one for each test, and each extra thread of a
/// test uses its own copy.
class BigMontgomery {
public:
    /// Prepares the constants for n, given as k words. n must be odd and at
    /// least 3. The top word is normally nonzero. It may be zero, which makes
    /// R = 2^(64k) at least 2^64 times n; reduce_wide needs that room to
    /// reduce a sum of many products at once.
    ///
    /// R mod n is found by doubling 1 a total of 64 * k times, which takes time
    /// that grows with k^2. That is small next to a primality test, which does
    /// thousands of multiplications, but not next to a short power. A caller
    /// that needs only a few multiplications finds R mod n with one division
    /// and passes it to the constructor below.
    BigMontgomery(const Word* modulus, std::size_t word_count) : BigMontgomery(modulus, word_count, nullptr) {}

    /// Prepares the constants for n as the constructor above does, but takes
    /// R mod n from the k words at radix_remainder instead of finding it.
    /// When radix_remainder is null, R mod n is found by doubling.
    BigMontgomery(const Word* modulus, std::size_t word_count, const Word* radix_remainder)
        : modulus_(modulus, modulus + word_count),
          negative_inverse_(0 - inverse_modulo_2_to_64(modulus[0])),
          scratch_(2 * word_count + 2, 0),
          lane_scratch_(maximum_lanes * (2 * word_count + 1), 0),
          one_(word_count, 0),
          minus_one_(word_count, 0) {
        use_adx_ = row_kernel_available();
        if (radix_remainder != nullptr) {
            one_.assign(radix_remainder, radix_remainder + word_count);
        } else {
            one_[0] = 1;
            for (std::size_t step = 0; step < 64 * word_count; ++step) {
                double_value(one_.data());
            }
        }
        minus_one_ = modulus_;
        subtract_words(minus_one_.data(), one_.data(), word_count);
    }

    std::size_t size() const noexcept { return modulus_.size(); }
    const Word* modulus() const noexcept { return modulus_.data(); }

    /// The Montgomery form of 1.
    const std::vector<Word>& one() const noexcept { return one_; }

    /// The Montgomery form of n - 1, which is -1 modulo n.
    const std::vector<Word>& minus_one() const noexcept { return minus_one_; }

    /// result = a * b / R mod n. result may be the same array as a or b.
    void multiply(const Word* a, const Word* b, Word* result) const noexcept {
        const std::size_t k = size();
        Word* product = scratch_.data();
        for (std::size_t i = 0; i < 2 * k + 1; ++i) {
            product[i] = 0;
        }
#if defined(PRIME_CAPACITOR_ADX_KERNEL)
        if (use_adx_) {
            for (std::size_t i = 0; i < k; ++i) {
                product[i + k] = add_row_adx(product + i, b, k, a[i]);
            }
            reduce(result);
            return;
        }
#endif
        for (std::size_t i = 0; i < k; ++i) {
            Word carry = 0;
            for (std::size_t j = 0; j < k; ++j) {
                product[i + j] = multiply_add(a[i], b[j], product[i + j], carry, carry);
            }
            product[i + k] = carry;
        }
        reduce(result);
    }

    /// result = a * a / R mod n. result may be the same array as a.
    void square(const Word* a, Word* result) const noexcept {
        square_words(a, size(), scratch_.data(), use_adx_);
        reduce(result);
    }

    /// The largest number of values that square_lanes squares at once.
    static constexpr std::size_t maximum_lanes = 4;

    /// Squares lane_count values side by side: values[l] = values[l]^2 / R
    /// mod n for each l. lane_count must be from 1 to maximum_lanes.
    ///
    /// One square is a chain of multiplications in which each step waits for
    /// the carry of the step before. Squares of different values do not wait
    /// for each other, so running several in the same loop lets the processor
    /// overlap their multiplications. This is about a quarter faster per
    /// square than squaring the values one at a time.
    ///
    /// The ADX row kernel already keeps the multiplier busy, so with it the
    /// values are squared one at a time, which measured faster.
    template <std::size_t lane_count>
    void square_lanes(Word* const* values) const noexcept {
        static_assert(lane_count >= 1 && lane_count <= maximum_lanes, "too many lanes");
#if defined(PRIME_CAPACITOR_ADX_KERNEL)
        if (use_adx_) {
            for (std::size_t lane = 0; lane < lane_count; ++lane) {
                square(values[lane], values[lane]);
            }
            return;
        }
#endif
        const std::size_t k = size();
        const std::size_t stride = 2 * k + 1;
        Word* products = lane_scratch_.data();
        for (std::size_t i = 0; i < lane_count * stride; ++i) {
            products[i] = 0;
        }
        for (std::size_t i = 0; i < k; ++i) {
            Word carry[lane_count] = {};
            for (std::size_t j = i + 1; j < k; ++j) {
                for (std::size_t lane = 0; lane < lane_count; ++lane) {
                    Word* product = products + lane * stride;
                    product[i + j] = multiply_add(values[lane][i], values[lane][j], product[i + j], carry[lane], carry[lane]);
                }
            }
            for (std::size_t lane = 0; lane < lane_count; ++lane) {
                products[lane * stride + i + k] = carry[lane];
            }
        }
        for (std::size_t lane = 0; lane < lane_count; ++lane) {
            Word* product = products + lane * stride;
            Word top_bit = 0;
            for (std::size_t i = 0; i < 2 * k; ++i) {
                const Word word = product[i];
                product[i] = (word << 1) | top_bit;
                top_bit = word >> 63;
            }
        }
        {
            Word carry[lane_count] = {};
            for (std::size_t i = 0; i < k; ++i) {
                for (std::size_t lane = 0; lane < lane_count; ++lane) {
                    Word* product = products + lane * stride;
                    const Product128 diagonal = multiply_full(values[lane][i], values[lane][i]);
                    product[2 * i] = add_with_carry(product[2 * i], diagonal.low, carry[lane]);
                    product[2 * i + 1] = add_with_carry(product[2 * i + 1], diagonal.high, carry[lane]);
                }
            }
        }
        for (std::size_t i = 0; i < k; ++i) {
            Word m[lane_count];
            Word carry[lane_count] = {};
            for (std::size_t lane = 0; lane < lane_count; ++lane) {
                m[lane] = products[lane * stride + i] * negative_inverse_;
            }
            for (std::size_t j = 0; j < k; ++j) {
                for (std::size_t lane = 0; lane < lane_count; ++lane) {
                    Word* product = products + lane * stride;
                    product[i + j] = multiply_add(m[lane], modulus_[j], product[i + j], carry[lane], carry[lane]);
                }
            }
            for (std::size_t lane = 0; lane < lane_count; ++lane) {
                Word* product = products + lane * stride;
                for (std::size_t index = i + k; carry[lane] != 0; ++index) {
                    const Word word = product[index] + carry[lane];
                    carry[lane] = static_cast<Word>(word < carry[lane]);
                    product[index] = word;
                }
            }
        }
        for (std::size_t lane = 0; lane < lane_count; ++lane) {
            finish(products + lane * stride + k, values[lane]);
        }
    }

    /// value = value * small / 2^64 mod n, for small below 2^63.
    ///
    /// This costs k multiplications instead of the k^2 of a full Montgomery
    /// multiplication. It divides by 2^64 instead of by R, so a caller that
    /// uses it must correct for the extra factor; see the Miller-Rabin code.
    void multiply_small(Word* value, Word small) const noexcept {
        const std::size_t k = size();
        Word* sum = scratch_.data();
        Word carry = 0;
        for (std::size_t j = 0; j < k; ++j) {
            sum[j] = multiply_add(value[j], small, carry, 0, carry);
        }
        sum[k] = carry;
        // Adding m * n with this m clears the lowest word, so the sum divides
        // exactly by 2^64. The quotient is below (small * n + 2^64 * n) / 2^64,
        // which is below 2n.
        const Word m = sum[0] * negative_inverse_;
        carry = 0;
        for (std::size_t j = 0; j < k; ++j) {
            sum[j] = multiply_add(m, modulus_[j], sum[j], carry, carry);
        }
        Word top_carry = 0;
        sum[k] = add_with_carry(sum[k], carry, top_carry);
        sum[k + 1] = top_carry;
        finish(sum + 1, value);
    }

    /// value = 2 * value mod n. Works the same on plain and Montgomery values.
    void double_value(Word* value) const noexcept {
        const std::size_t k = size();
        Word top_bit = 0;
        for (std::size_t i = 0; i < k; ++i) {
            const Word word = value[i];
            value[i] = (word << 1) | top_bit;
            top_bit = word >> 63;
        }
        if (top_bit != 0 || compare_words(value, modulus_.data(), k) >= 0) {
            subtract_words(value, modulus_.data(), k);
        }
    }

    /// Stores value mod n, where value has k + 1 words and is below 2n.
    /// result has k words and may be the same array as value. The IFMA
    /// kernels leave their results below 2n, and this gives the fully reduced
    /// value that comparisons need.
    void finish(const Word* value, Word* result) const noexcept {
        const std::size_t k = size();
        const bool reduce_once = value[k] != 0 || compare_words(value, modulus_.data(), k) >= 0;
        for (std::size_t i = 0; i < k; ++i) {
            result[i] = value[i];
        }
        if (reduce_once) {
            subtract_words(result, modulus_.data(), k);
        }
    }

    /// result = value / R mod n, for a value of 2k words that is below n * R,
    /// such as a sum of products of values below n. When the top word of n is
    /// zero, any sum of fewer than 2^64 such products is below n * R. result
    /// has k words and may be the same array as value.
    void reduce_wide(const Word* value, Word* result) const noexcept {
        const std::size_t k = size();
        Word* product = scratch_.data();
        for (std::size_t i = 0; i < 2 * k; ++i) {
            product[i] = value[i];
        }
        reduce(result);
    }

private:
    /// Divides the 2k-word number in the scratch memory by R modulo n and
    /// stores the result. The number must be below n * R.
    ///
    /// Each round adds a multiple of n that clears the lowest remaining word,
    /// so after k rounds the low k words are zero and the high words hold a
    /// value below 2n.
    void reduce(Word* result) const noexcept {
        const std::size_t k = size();
        Word* product = scratch_.data();
        product[2 * k] = 0;
#if defined(PRIME_CAPACITOR_ADX_KERNEL)
        if (use_adx_) {
            // The carry out of each row goes into the word above the row at
            // once. The one bit that can carry past that word is held in
            // pending and added by the next row, so no row walks a carry upward.
            Word pending = 0;
            for (std::size_t i = 0; i < k; ++i) {
                const Word m = product[i] * negative_inverse_;
                const Word row_carry = add_row_adx(product + i, modulus_.data(), k, m);
                Word carry_out = 0;
                const Word word = add_with_carry(product[i + k], row_carry, carry_out);
                Word second_carry = 0;
                product[i + k] = add_with_carry(word, pending, second_carry);
                pending = carry_out + second_carry;
            }
            product[2 * k] = pending;
            finish(product + k, result);
            return;
        }
#endif
        for (std::size_t i = 0; i < k; ++i) {
            const Word m = product[i] * negative_inverse_;
            Word carry = 0;
            for (std::size_t j = 0; j < k; ++j) {
                product[i + j] = multiply_add(m, modulus_[j], product[i + j], carry, carry);
            }
            for (std::size_t index = i + k; carry != 0; ++index) {
                const Word word = product[index] + carry;
                carry = static_cast<Word>(word < carry);
                product[index] = word;
            }
        }
        finish(product + k, result);
    }

    std::vector<Word> modulus_;
    Word negative_inverse_;               // -1 / n modulo 2^64.
    mutable std::vector<Word> scratch_;       // Working memory for one operation.
    mutable std::vector<Word> lane_scratch_;  // Working memory for square_lanes.
    std::vector<Word> one_;
    std::vector<Word> minus_one_;
    bool use_adx_ = false;  // True when add_row_adx may run on this processor.
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIG_ARITHMETIC_HPP
