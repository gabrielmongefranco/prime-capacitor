/*
This file is part of Prime Capacitor
factor.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-11-30
Summary: Internal parts of 64-bit factoring that the modular helpers and the
         tests use: the split of one number and a switch that turns off
         Pollard's rho method so the tests can reach the fallback.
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

#ifndef PRIME_CAPACITOR_FACTOR_HPP
#define PRIME_CAPACITOR_FACTOR_HPP

#include <cstdint>
#include <optional>

#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {

/// Every prime below this limit is removed by trial division before
/// Pollard's rho method runs. A number left over that is below the square of
/// the limit is then prime.
inline constexpr std::uint64_t factor_trial_limit = 1024;

/// A proper factor of n found with Pollard's rho method in Brent's form, or no
/// value when every attempt failed. n must be odd, composite, not a prime
/// power, and have no prime factor below factor_trial_limit.
std::optional<std::uint64_t> find_factor_with_rho(std::uint64_t n) noexcept;

/// The smallest prime factor of n by trial division with a wheel, starting at
/// factor_trial_limit. It always finds the answer, and it is the fallback when
/// Pollard's rho method fails. n must have no prime factor below
/// factor_trial_limit and be at least 2.
std::uint64_t smallest_factor_by_trial_division(std::uint64_t n) noexcept;

/// Turns Pollard's rho method off (true) or back on (false) for every thread,
/// so that the tests can reach the trial-division fallback. Returns the
/// previous setting. The library never calls it.
bool disable_rho_for_tests(bool disabled) noexcept;

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_FACTOR_HPP
