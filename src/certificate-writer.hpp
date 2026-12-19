/*
This file is part of Prime Capacitor
certificate-writer.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-19
Summary: Internal interface of the writer of primality certificates of
         version 1: the kinds of step and the text that the steps become.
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

#ifndef PRIME_CAPACITOR_CERTIFICATE_WRITER_HPP
#define PRIME_CAPACITOR_CERTIFICATE_WRITER_HPP

#include <string>
#include <optional>
#include <string_view>
#include <vector>

#include "prime-capacitor/big-integer.hpp"

namespace prime_capacitor::detail {

/// The kinds of step in a certificate of version 1.
enum class CertificateStepKind { ecpp, pocklington, small };

/// One step of a certificate. An ecpp step uses every field; a pocklington
/// step uses n, q and a; a small step uses n.
struct CertificateStep {
    CertificateStepKind kind = CertificateStepKind::small;
    BigInteger n;
    BigInteger a;
    BigInteger b;
    BigInteger m;
    BigInteger q;
    BigInteger x;
    BigInteger y;
};

/// Writes the certificate text of version 1 for n with these steps, in the
/// grammar of the certificate format page. Writes no host names, user names
/// or paths. Throws std::bad_alloc when memory runs out.
std::string write_certificate(const BigInteger& n, const std::vector<CertificateStep>& steps);

/// Writes the certificate for n with these steps and then checks it with the
/// library's own certificate checker, so that nothing claims a proof the
/// checker would not accept. Returns the text when the checker accepts it,
/// and no value when the check runs out of its work limit, which leaves the
/// number undecided. Any other rejection means that the writer and the
/// checker disagree, which is a defect, so it throws InternalError with
/// source naming the part that built the steps.
std::optional<std::string> write_checked_certificate(const BigInteger& n, const std::vector<CertificateStep>& steps,
                                                     std::string_view source);

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_CERTIFICATE_WRITER_HPP
