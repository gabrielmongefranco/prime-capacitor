/*
This file is part of Prime Capacitor
bit-operations.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-11-28
Summary: Bit counting and the 64-by-64-bit multiplication with a 128-bit result,
         each with a compiler-specific path and a portable fallback.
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

#ifndef PRIME_CAPACITOR_BIT_OPERATIONS_HPP
#define PRIME_CAPACITOR_BIT_OPERATIONS_HPP

#include <cstdint>

// Standard C++17 has no 128-bit integer type, so the full product of two 64-bit
// numbers needs one of three code paths. Exactly one of the two macros below is
// defined when a compiler-specific path is available. Defining
// PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY selects the portable path everywhere,
// which lets the tests cover that path on any compiler.
#if !defined(PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY)
#  if defined(__SIZEOF_INT128__)
#    define PRIME_CAPACITOR_MULTIPLY_INT128 1
#  elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
#    define PRIME_CAPACITOR_MULTIPLY_MSVC 1
#  endif
#endif

#if defined(_MSC_VER)
#  include <intrin.h>
#endif

namespace prime_capacitor::detail {

/// The 128-bit product of two 64-bit numbers, as two 64-bit halves.
struct Product128 {
    std::uint64_t low;
    std::uint64_t high;
};

/// Portable 64-by-64-bit multiplication. It splits each factor into 32-bit
/// halves, so every intermediate product fits in 64 bits.
constexpr Product128 multiply_full_portable(std::uint64_t a, std::uint64_t b) noexcept {
    const std::uint64_t low_mask = 0xFFFFFFFFu;
    const std::uint64_t a_low = a & low_mask;
    const std::uint64_t a_high = a >> 32;
    const std::uint64_t b_low = b & low_mask;
    const std::uint64_t b_high = b >> 32;

    const std::uint64_t low_low = a_low * b_low;
    const std::uint64_t low_high = a_low * b_high;
    const std::uint64_t high_low = a_high * b_low;
    const std::uint64_t high_high = a_high * b_high;

    // The sum of three values below 2^32 cannot overflow 64 bits.
    const std::uint64_t middle = (low_low >> 32) + (low_high & low_mask) + (high_low & low_mask);

    return Product128{
        (middle << 32) | (low_low & low_mask),
        high_high + (low_high >> 32) + (high_low >> 32) + (middle >> 32),
    };
}

#if defined(PRIME_CAPACITOR_MULTIPLY_INT128)

// The 128-bit integer type is a compiler extension. Marking the declaration
// keeps compilers that are set to warn about extensions quiet.
__extension__ typedef unsigned __int128 UnsignedInt128;

/// 64-by-64-bit multiplication with the 128-bit integer type of GCC and Clang.
inline Product128 multiply_full_int128(std::uint64_t a, std::uint64_t b) noexcept {
    const UnsignedInt128 product = static_cast<UnsignedInt128>(a) * b;
    return Product128{static_cast<std::uint64_t>(product), static_cast<std::uint64_t>(product >> 64)};
}

inline Product128 multiply_full(std::uint64_t a, std::uint64_t b) noexcept {
    return multiply_full_int128(a, b);
}

#elif defined(PRIME_CAPACITOR_MULTIPLY_MSVC)

/// 64-by-64-bit multiplication with the Microsoft compiler intrinsics.
inline Product128 multiply_full_msvc(std::uint64_t a, std::uint64_t b) noexcept {
#  if defined(_M_X64)
    unsigned __int64 high = 0;
    const unsigned __int64 low = _umul128(a, b, &high);
    return Product128{low, high};
#  else
    return Product128{a * b, __umulh(a, b)};
#  endif
}

inline Product128 multiply_full(std::uint64_t a, std::uint64_t b) noexcept {
    return multiply_full_msvc(a, b);
}

#else

inline Product128 multiply_full(std::uint64_t a, std::uint64_t b) noexcept {
    return multiply_full_portable(a, b);
}

#endif

/// The high 64 bits of the 128-bit product of a and b.
inline std::uint64_t multiply_high(std::uint64_t a, std::uint64_t b) noexcept {
    return multiply_full(a, b).high;
}

/// Portable count of the bits needed to write value in binary. Zero needs 0 bits.
constexpr unsigned bit_length_portable(std::uint64_t value) noexcept {
    unsigned length = 0;
    while (value != 0) {
        value >>= 1;
        ++length;
    }
    return length;
}

/// Portable count of the zero bits below the lowest set bit. value must not be 0.
constexpr unsigned count_trailing_zeros_portable(std::uint64_t value) noexcept {
    unsigned count = 0;
    while ((value & 1u) == 0) {
        value >>= 1;
        ++count;
    }
    return count;
}

/// The number of bits needed to write value in binary. Zero needs 0 bits.
inline unsigned bit_length(std::uint64_t value) noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return value == 0 ? 0u : 64u - static_cast<unsigned>(__builtin_clzll(value));
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    unsigned long index = 0;
    return _BitScanReverse64(&index, value) != 0 ? static_cast<unsigned>(index) + 1u : 0u;
#else
    return bit_length_portable(value);
#endif
}

/// The number of zero bits below the lowest set bit. value must not be 0.
inline unsigned count_trailing_zeros(std::uint64_t value) noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return static_cast<unsigned>(__builtin_ctzll(value));
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    unsigned long index = 0;
    _BitScanForward64(&index, value);
    return static_cast<unsigned>(index);
#else
    return count_trailing_zeros_portable(value);
#endif
}

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_BIT_OPERATIONS_HPP
