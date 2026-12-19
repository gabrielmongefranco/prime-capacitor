/*
This file is part of Prime Capacitor
seeded-sequence.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-19
Last Modified: 2026-12-19
Summary: A small deterministic sequence of 64-bit values from a seed and a
         stream number, so that a seeded search gives the same answer on
         every platform.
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

#ifndef PRIME_CAPACITOR_SEEDED_SEQUENCE_HPP
#define PRIME_CAPACITOR_SEEDED_SEQUENCE_HPP

#include <cstdint>

namespace prime_capacitor::detail {

/// The mixing function of SplitMix64 (S. Vigna): a 64-bit value advanced by a
/// constant and stirred. It uses only whole-number operations that every
/// platform computes the same way.
inline std::uint64_t mix(std::uint64_t value) noexcept {
    value += 0x9e3779b97f4a7c15u;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9u;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebu;
    return value ^ (value >> 31);
}

/// A sequence of 64-bit values from a seed and a stream number. Two streams
/// of the same seed run independently, so a caller can give each part of a
/// search its own stream and keep the whole search repeatable.
class SeededSequence {
public:
    SeededSequence(std::uint64_t seed, std::uint64_t stream) noexcept : state_(mix(seed ^ mix(stream))) {}

    std::uint64_t next() noexcept {
        state_ = mix(state_);
        return state_;
    }

private:
    std::uint64_t state_;
};

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_SEEDED_SEQUENCE_HPP
