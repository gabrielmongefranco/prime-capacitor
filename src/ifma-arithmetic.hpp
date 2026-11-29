/*
This file is part of Prime Capacitor
ifma-arithmetic.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Internal interface of the Montgomery arithmetic that uses the
         AVX-512 IFMA instructions to work on several large numbers at once,
         one number in each 64-bit lane of a vector register, and of the
         choice between it and the scalar arithmetic in big-arithmetic.hpp for
         the Miller-Rabin bases of the bounded-base test.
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

#ifndef PRIME_CAPACITOR_IFMA_ARITHMETIC_HPP
#define PRIME_CAPACITOR_IFMA_ARITHMETIC_HPP

#include <cstddef>
#include <limits>
#include <new>
#include <vector>

#include "big-arithmetic.hpp"

namespace prime_capacitor::detail {

// ### Choice of Kernel ###

/// The arithmetic that runs the Miller-Rabin bases after base 2 in the
/// bounded-base test for large numbers.
enum class BaseKernel {
    /// Not a kernel of its own: the choice that choose_base_kernel makes when
    /// no kernel is forced.
    automatic,
    /// BigMontgomery, with the ADX row kernel or the portable loops, on four
    /// bases at once.
    scalar,
    /// IfmaModulus, on eight bases at once in 512-bit registers.
    ifma,
};

/// The largest modulus, in bits, that the IFMA kernels accept. It comes from
/// the bound on the sums of products in ifma-arithmetic.cpp. Larger moduli
/// use the scalar arithmetic.
inline constexpr std::size_t maximum_ifma_bits = 53194;

/// True when this build includes kernel and this processor can run it.
/// automatic and scalar are always available.
bool base_kernel_available(BaseKernel kernel) noexcept;

/// The kernel for the bounded-base test of a number with this many bits.
/// Never returns automatic. When a test has forced a kernel with
/// force_base_kernel, returns that kernel, except that a modulus above
/// maximum_ifma_bits always uses scalar.
BaseKernel choose_base_kernel(std::size_t bits) noexcept;

/// For tests: makes every bounded-base test that starts afterwards use kernel,
/// so that one test program can compare the kernels on the same numbers.
/// automatic restores the normal choice. Returns false, and changes nothing,
/// when kernel is not available. The setting is shared by every thread of the
/// program, so a test must not change it while the library is working on
/// another thread.
bool force_base_kernel(BaseKernel kernel) noexcept;

/// The number of bases that kernel tests at once: 8 for ifma and 4 for
/// scalar. automatic counts as scalar.
constexpr std::size_t lanes_of(BaseKernel kernel) noexcept {
    return kernel == BaseKernel::ifma ? 8 : BigMontgomery::maximum_lanes;
}

// ### Arithmetic on Several Numbers at Once ###

/// An allocator that starts every block of memory on a 64-byte boundary.
/// 64 bytes is the size of a 512-bit register and of a cache line on x86-64
/// processors, so a load of a whole register from such a block never spans
/// two cache lines. A copy of a vector that uses this allocator allocates
/// through it again, so copies and moves keep the alignment.
template <typename T>
struct CacheLineAllocator {
    using value_type = T;

    /// The alignment, in bytes, of every block.
    static constexpr std::size_t alignment = 64;

    CacheLineAllocator() noexcept = default;
    template <typename U>
    CacheLineAllocator(const CacheLineAllocator<U>&) noexcept {}

    /// Returns memory for count objects. Throws std::bad_array_new_length when
    /// count objects would need more bytes than std::size_t can hold, and
    /// std::bad_alloc when the memory is not available.
    T* allocate(std::size_t count) {
        if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            throw std::bad_array_new_length();
        }
        return static_cast<T*>(::operator new(count * sizeof(T), std::align_val_t{alignment}));
    }

    void deallocate(T* pointer, std::size_t) noexcept { ::operator delete(pointer, std::align_val_t{alignment}); }
};

/// Every CacheLineAllocator can free the memory of every other one.
template <typename T, typename U>
bool operator==(const CacheLineAllocator<T>&, const CacheLineAllocator<U>&) noexcept {
    return true;
}

template <typename T, typename U>
bool operator!=(const CacheLineAllocator<T>&, const CacheLineAllocator<U>&) noexcept {
    return false;
}

/// Words whose first word starts on a 64-byte boundary.
using CacheLineWords = std::vector<Word, CacheLineAllocator<Word>>;

class IfmaWorkspace;

/// Montgomery arithmetic modulo one large odd n on several values at once,
/// one value in each 64-bit lane of a vector register.
///
/// Inside, each value is split into L limbs of 52 bits, because IFMA
/// multiplies 52-bit numbers. With R' = 2^(52 * L) chosen above 4n, the
/// kernels keep every value below 2n instead of below n, which saves a
/// comparison after each step. The values that leave this class have k words,
/// the size of n in 64-bit words, plus one word, because 2n may need it.
/// BigMontgomery::finish reduces them below n.
///
/// The object is read-only after construction, so several threads may use one
/// object at once, each with its own IfmaWorkspace.
class IfmaModulus {
public:
    /// Prepares the constants for the modulus of scalar. Throws
    /// std::invalid_argument when this build or processor cannot run the IFMA
    /// kernels, or when n has more than maximum_ifma_bits bits.
    explicit IfmaModulus(const BigMontgomery& scalar);

    /// The number of values that each call works on.
    std::size_t lane_count() const noexcept { return lane_count_; }

    /// L, the number of 52-bit limbs in each value.
    std::size_t limb_count() const noexcept { return limb_count_; }

    /// k, the number of 64-bit words of n.
    std::size_t word_count() const noexcept { return word_count_; }

    /// For each lane l, raises bases[l] to the power exponent. results[l]
    /// receives k + 1 words with a value below 2n that is congruent to
    ///
    ///     bases[l]^exponent * correction * 2^(-52 * exponent)  (mod n).
    ///
    /// With the correction from correction_for_bases, that is
    /// bases[l]^exponent * 2^(64 * k) mod n plus a multiple of n: the value
    /// that BigMontgomery holds for bases[l]^exponent.
    ///
    /// bases holds lane_count() numbers, each below 2^51. exponent has enough
    /// words for exponent_bits bits, and exponent_bits is its bit length, so
    /// its top bit is set when exponent_bits is above 0. correction has k
    /// words and is below n. Throws std::invalid_argument when a base is too
    /// large, the top bit of the exponent is 0, or the workspace was made for
    /// a different object.
    void power_of_small_bases(const Word* bases, const Word* exponent, std::size_t exponent_bits,
                              const Word* correction, Word* const* results, IfmaWorkspace& workspace) const;

    /// The correction for power_of_small_bases, given two_to_exponent, the
    /// BigMontgomery form of 2^exponent. scalar must be the BigMontgomery for
    /// the same n.
    ///
    /// Each multiplication by a base divides by 2^52, and each later squaring
    /// squares that factor, so the factors multiply to 2^(-52 * exponent).
    /// The correction is the BigMontgomery form of 2^(52 * exponent), which is
    /// two_to_exponent raised to the 52nd power with BigMontgomery arithmetic.
    static std::vector<Word> correction_for_bases(const BigMontgomery& scalar,
                                                  const std::vector<Word>& two_to_exponent);

    // The three functions below run one step of the kernels. Each converts
    // the values to limbs and back, so they are slower than
    // power_of_small_bases and serve to check the kernels. values[l] and
    // factors[l] point to k + 1 words, each value below 2n, and the results
    // replace values[l], below 2n.

    /// values[l] = values[l]^2 / R' modulo n, for each lane l.
    void square(Word* const* values, IfmaWorkspace& workspace) const;

    /// values[l] = values[l] * factors[l] / R' modulo n, for each lane l.
    void multiply(Word* const* values, const Word* const* factors, IfmaWorkspace& workspace) const;

    /// values[l] = values[l] * smalls[l] / 2^52 modulo n, for each lane l.
    /// Each small number must be below 2^51; otherwise this throws
    /// std::invalid_argument.
    void multiply_small(Word* const* values, const Word* smalls, IfmaWorkspace& workspace) const;

private:
    void load_values(const Word* const* values, Word* limbs) const;
    void store_values(const Word* limbs, Word* const* values) const;
    void check_workspace(const IfmaWorkspace& workspace) const;
    void check_smalls(const Word* smalls) const;

    std::size_t lane_count_ = 0;
    std::size_t limb_count_ = 0;
    std::size_t word_count_ = 0;
    // The kernels load these two arrays as whole registers as often as they
    // load the workspace, so both start on a 64-byte boundary too.
    CacheLineWords modulus_lanes_; // Limb i of n in every lane of vector i, then zero limbs.
    CacheLineWords inverse_lanes_; // -1 / n modulo 2^52 in every lane.
    std::vector<Word> one_limbs_;  // R' mod n, the form of 1, as L limbs.
};

/// Working memory for IfmaModulus, for one thread at a time. Each of its
/// blocks starts on a 64-byte boundary, the size of a 512-bit register, as do
/// the modulus and inverse arrays of IfmaModulus, so that no load of a whole
/// register spans two cache lines.
class IfmaWorkspace {
public:
    explicit IfmaWorkspace(const IfmaModulus& modulus);
    IfmaWorkspace(const IfmaWorkspace&) = delete;
    IfmaWorkspace& operator=(const IfmaWorkspace&) = delete;

private:
    friend class IfmaModulus;

    Word* values() noexcept { return storage_.data(); }
    Word* factors() noexcept { return values() + block_size_; }
    Word* m_values() noexcept { return factors() + block_size_; }
    Word* bases() noexcept { return m_values() + block_size_; }

    std::size_t lane_count_;
    std::size_t limb_count_;
    std::size_t block_size_; // One value in every lane, with the zero limbs past the top limb.
    CacheLineWords storage_;
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_IFMA_ARITHMETIC_HPP
