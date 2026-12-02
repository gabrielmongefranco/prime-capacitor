/*
This file is part of Prime Capacitor
certificate-writer.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Placeholder for the writer of primality certificates.
         write_certificate throws InternalError, because this build has no
         certificate writer.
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

#include "certificate-writer.hpp"

#include <string>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {

std::string write_certificate(const BigInteger& /* n */, const std::vector<CertificateStep>& /* steps */) {
    throw InternalError("This build of Prime Capacitor has no certificate writer.");
}

} // namespace prime_capacitor::detail
