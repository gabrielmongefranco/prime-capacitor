/*
This file is part of Prime Capacitor
certificate-check.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Placeholder for the checker of primality certificates. Both
         check_primality_certificate functions throw InternalError, because
         this build has no certificate checker. The checker may include only
         the public headers and the standard headers that
         tests/check-certificate-includes.cmake allows.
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

#include <string_view>

#include "prime-capacitor/big-integer.hpp"
#include "prime-capacitor/primality-proof.hpp"
#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor {

CertificateCheck check_primality_certificate(std::string_view /* text */, const BigInteger& /* n */) {
    throw InternalError("This build of Prime Capacitor has no certificate checker.");
}

CertificateCheck check_primality_certificate(std::string_view /* text */) {
    throw InternalError("This build of Prime Capacitor has no certificate checker.");
}

} // namespace prime_capacitor
