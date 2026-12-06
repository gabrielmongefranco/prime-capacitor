/*
This file is part of Prime Capacitor
class-polynomials.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: The table of class polynomials that elliptic curve primality proving
         uses to build curves with a known number of points: its layout, and
         the functions that read a polynomial from it.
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

#ifndef PRIME_CAPACITOR_CLASS_POLYNOMIALS_HPP
#define PRIME_CAPACITOR_CLASS_POLYNOMIALS_HPP

#include <cstddef>
#include <cstdint>

namespace prime_capacitor::detail {

/// The modular function whose values at the reduced forms of a discriminant
/// are the roots of its class polynomial. gamma2 is the cube root of j that
/// is real on the imaginary axis; it is a class invariant when 3 does not
/// divide D, and its polynomial has much smaller coefficients than the one in
/// j. A root g of a gamma2 polynomial gives the j-invariant g^3.
enum class ClassInvariant : std::uint32_t { j = 0, gamma2 = 1 };

/// One entry of the table.
struct ClassPolynomialEntry {
    /// |D| for the fundamental discriminant D < 0.
    std::uint32_t discriminant;
    /// The class number h(D), which is the degree of the polynomial.
    std::uint32_t class_number;
    ClassInvariant invariant;
    /// The index in class_polynomial_words() of the first word of the
    /// polynomial.
    std::uint32_t first_word;
};

/// The number of entries: every fundamental discriminant D < 0 with class
/// number at most maximum_table_class_number.
inline constexpr std::size_t class_polynomial_count = 1225;

/// The largest class number in the table.
inline constexpr std::uint32_t maximum_table_class_number = 16;

/// The entries, ordered by class number and then by |D|. The array has
/// class_polynomial_count entries.
///
/// The polynomial of an entry starts at class_polynomial_words()[first_word]
/// and lists the coefficients from degree h - 1 down to degree 0; the leading
/// coefficient, 1, is not stored. Each coefficient is a header word, whose bit
/// 63 is the sign and whose low bits are the number of magnitude words,
/// followed by the magnitude, least significant word first. Zero has no
/// magnitude words.
///
/// tools/generate-class-polynomials.py computes the table and writes
/// class-polynomials.cpp. The tests check the polynomials independently:
/// their degree, and that their roots modulo split primes give curves with
/// the expected number of points.
const ClassPolynomialEntry* class_polynomial_entries() noexcept;

/// Every coefficient word of every polynomial.
const std::uint64_t* class_polynomial_words() noexcept;

/// The number of words that class_polynomial_words() holds.
std::size_t class_polynomial_word_count() noexcept;

/// The bit of a coefficient header word that marks a negative coefficient.
inline constexpr std::uint64_t class_polynomial_sign_bit = std::uint64_t{1} << 63;

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_CLASS_POLYNOMIALS_HPP
