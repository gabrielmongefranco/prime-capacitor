/*
This file is part of Prime Capacitor
certificate-writer.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-19
Summary: Writes primality certificates in the text format of version 1: the
         title, the version, the number, one comment line that names the
         library version, the steps, and the end line.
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

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "prime-capacitor/prime-capacitor.h"
#include "prime-capacitor/prime-capacitor.hpp"

namespace prime_capacitor::detail {
namespace {

/// Appends one keyed number line, such as "n 97", with its line feed.
void append_field(std::string& text, char key, const BigInteger& value) {
    text += key;
    text += ' ';
    text += value.to_decimal();
    text += '\n';
}

} // namespace

std::string write_certificate(const BigInteger& n, const std::vector<CertificateStep>& steps) {
    // The grammar needs exactly one small step, and it must be the last one;
    // a list without it would be a defect in the caller.
    if (steps.empty() || steps.back().kind != CertificateStepKind::small) {
        throw InternalError("A certificate was written without a final small step. This is a defect in the "
                            "library. Please report it.");
    }
    for (std::size_t index = 0; index + 1 < steps.size(); ++index) {
        if (steps[index].kind == CertificateStepKind::small) {
            throw InternalError("A certificate was written with a small step before its last step. This is a "
                                "defect in the library. Please report it.");
        }
    }

    // ### Header ###
    std::string text = "Prime Capacitor primality certificate\nversion 1\n";
    append_field(text, 'n', n);
    text += "# Written by Prime Capacitor ";
    text += pc_version_string();
    text += '\n';

    // ### Steps ###
    for (const CertificateStep& step : steps) {
        switch (step.kind) {
        case CertificateStepKind::ecpp:
            text += "step ecpp\n";
            append_field(text, 'n', step.n);
            append_field(text, 'a', step.a);
            append_field(text, 'b', step.b);
            append_field(text, 'm', step.m);
            append_field(text, 'q', step.q);
            append_field(text, 'x', step.x);
            append_field(text, 'y', step.y);
            break;
        case CertificateStepKind::pocklington:
            text += "step pocklington\n";
            append_field(text, 'n', step.n);
            append_field(text, 'q', step.q);
            append_field(text, 'a', step.a);
            break;
        case CertificateStepKind::small:
            text += "step small\n";
            append_field(text, 'n', step.n);
            break;
        }
    }
    text += "end\n";
    return text;
}

std::optional<std::string> write_checked_certificate(const BigInteger& n, const std::vector<CertificateStep>& steps,
                                                     std::string_view source) {
    std::string text = write_certificate(n, steps);
    const CertificateCheck check = check_primality_certificate(text, n);
    if (check.valid) {
        return text;
    }
    if (check.problem == CertificateProblem::too_much_work) {
        return std::nullopt;
    }
    throw InternalError(std::string("The certificate that ") + std::string(source) +
                        " wrote failed the certificate check: " + certificate_problem_message(check.problem));
}

} // namespace prime_capacitor::detail
