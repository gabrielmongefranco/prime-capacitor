/*
This file is part of Prime Capacitor
fuzz-certificate.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-02
Summary: Fuzz target for the certificate checker, and its standalone program.
         Each input is given to check_primality_certificate as a certificate.
         The checker must never crash or throw because of the text, every
         verdict must name a known problem and a line of the input, and a
         number of at most 512 bits that the checker accepts must be prime by
         is_prime. The standalone program checks a fixed sequence of changed
         copies of the example certificate, so it needs no fuzzing engine.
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

#include <cerrno>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <new>
#include <optional>
#include <string>
#include <string_view>

#include "prime-capacitor/prime-capacitor.hpp"

#include "certificate-mutations.hpp"

namespace {

// The longest part of an input shown in a failure message.
constexpr std::size_t shown_text_length = 300;

/// Prints a failed check about an input and stops the program. Every byte
/// that is not printable ASCII is shown as \xNN, so the input cannot change
/// the terminal, and a long input is shortened. Both the fuzzing engine and
/// the test runner treat the abort as a failure.
[[noreturn]] void report_failure(std::string_view text, const std::string& problem) {
    std::string shown;
    for (std::size_t index = 0; index < text.size() && index < shown_text_length; ++index) {
        const unsigned char byte = static_cast<unsigned char>(text[index]);
        if (byte >= 0x20 && byte < 0x7F && byte != '\\') {
            shown.push_back(static_cast<char>(byte));
        } else {
            char escaped[8];
            std::snprintf(escaped, sizeof(escaped), "\\x%02X", static_cast<unsigned>(byte));
            shown += escaped;
        }
    }
    if (text.size() > shown_text_length) {
        shown += "...";
    }
    std::fprintf(stderr,
                 "A check failed for the certificate input \"%s\" (%zu bytes): %s This is a defect in the library "
                 "or in the fuzz target. Please report it together with this input.\n",
                 shown.c_str(), text.size(), problem.c_str());
    std::abort();
}

/// Runs every check on one input. Any sequence of bytes is a valid input;
/// inputs above maximum_input_bytes are skipped to keep each one quick.
void check_one_input(std::string_view text, certificate_mutations::VerdictState& state) {
    if (text.size() > certificate_mutations::maximum_input_bytes) {
        return;
    }
    std::string problem;
    try {
        problem = certificate_mutations::check_verdict(text, state);
    } catch (const std::bad_alloc&) {
        // Memory can run out on any input, which is not a defect of the checker.
        return;
    } catch (const std::exception& error) {
        problem = std::string("The checker threw an exception: ") + error.what();
    }
    if (!problem.empty()) {
        report_failure(text, problem);
    }
}

} // namespace

#if !defined(PRIME_CAPACITOR_FUZZ_STANDALONE)

// ### Fuzzing Engine Entry Point ###

/// Called by libFuzzer once for each input it generates. Returns 0 because
/// every input is acceptable; a failed check aborts instead of returning.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    static certificate_mutations::VerdictState state;
    check_one_input(std::string_view(reinterpret_cast<const char*>(data), size), state);
    return 0;
}

#else

namespace {

// ### Standalone Configuration ###

// The number of inputs checked when the command line gives no count.
constexpr std::uint64_t default_input_count = 20000;

// The fixed seed makes every run check the same inputs, so a failure can be
// repeated by running the program again.
constexpr std::uint64_t random_seed = 0xCE27F1CA7E5EED01u;

// A copy of data/certificates/example.txt. The changed copies start from it.
constexpr std::string_view example_certificate =
    "Prime Capacitor primality certificate\n"
    "version 1\n"
    "n 77482862946038708833\n"
    "# This file is part of Prime Capacitor.\n"
    "# Copyright (C) 2026 Gabriel Mongefranco. Licensed under the GNU Free Documentation License v1.3 or "
    "later.\n"
    "# See <https://www.gnu.org/licenses/fdl-1.3.html> and the README file for full license information.\n"
    "# Synthetic example: one elliptic curve step, then one small step.\n"
    "step ecpp\n"
    "n 77482862946038708833\n"
    "a 68229687828960331792\n"
    "b 0\n"
    "m 77482862942051566610\n"
    "q 45847847894705069\n"
    "x 47796118116459351577\n"
    "y 63916104924829601451\n"
    "step small\n"
    "n 45847847894705069\n"
    "end\n";

/// Reads the input count from its command-line text. Returns no value when the
/// text is not a whole number of 1 or more that fits in 64 bits.
std::optional<std::uint64_t> parse_input_count(const char* text) {
    if (text[0] < '0' || text[0] > '9') {
        return std::nullopt;
    }
    errno = 0;
    char* end = nullptr;
    const unsigned long long parsed = std::strtoull(text, &end, 10);
    if (errno != 0 || *end != '\0' || parsed == 0) {
        return std::nullopt;
    }
    return std::uint64_t{parsed};
}

} // namespace

// ### Standalone Entry Point ###

/// Checks the example certificate and a fixed sequence of changed copies of
/// it. The optional argument is the number of changed copies. Returns 0 when
/// every check passed and 2 when the argument is not usable; a failed check
/// aborts the program.
int main(int argument_count, char** arguments) {
    // ### Validate Inputs ###
    std::uint64_t input_count = default_input_count;
    if (argument_count > 2) {
        std::fprintf(stderr,
                     "Too many arguments were given. Give one number, the count of inputs to check, or nothing.\n");
        return 2;
    }
    if (argument_count == 2) {
        const std::optional<std::uint64_t> parsed = parse_input_count(arguments[1]);
        if (!parsed.has_value()) {
            std::fprintf(stderr,
                         "The count of inputs must be a whole number of 1 or more, written in digits only. "
                         "Run the program again with a number such as 20000.\n");
            return 2;
        }
        input_count = *parsed;
    }

    // ### Run The Checks ###
    certificate_mutations::VerdictState state;
    check_one_input(example_certificate, state);
    if (state.accepted_count != 1) {
        report_failure(example_certificate, "The checker rejected the example certificate.");
    }
    state.accepted_count = 0;
    std::uint64_t random_state = random_seed;
    for (std::uint64_t index = 0; index < input_count; ++index) {
        check_one_input(certificate_mutations::changed_copy(example_certificate, random_state), state);
    }

    // ### Report ###
    std::printf("Every check passed for %" PRIu64 " changed copies of the example certificate. The checker "
                "accepted %" PRIu64 " of them, and is_prime agreed with every accepted number of at most 512 "
                "bits.\n",
                input_count, state.accepted_count);
    return 0;
}

#endif
