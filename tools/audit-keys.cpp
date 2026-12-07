/*
This file is part of Prime Capacitor
audit-keys.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-07
Summary: The command-line tool prime-capacitor-audit-keys. It reads public
         moduli, one per line, runs the public key audit of the library on
         them, and writes one machine-readable line for each modulus and
         each finding, with a short summary for people.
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

#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "prime-capacitor/prime-capacitor.hpp"
#include "prime-capacitor/key-audit.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::KeyAuditOptions;
using prime_capacitor::KeyCheck;
using prime_capacitor::KeyFinding;
using prime_capacitor::ModulusAudit;
using prime_capacitor::ModulusList;

// ### Configuration ###

/// The exit codes of the program.
constexpr int exit_no_weakness = 0;
constexpr int exit_weakness_found = 1;
constexpr int exit_input_error = 2;
constexpr int exit_audit_failed = 3;

/// The most bytes the tool reads: 134,217,728 (128 MiB). A larger input is
/// refused before any of it is parsed.
constexpr std::size_t maximum_input_bytes = std::size_t{128} << 20;

/// The input is read in pieces of this many bytes.
constexpr std::size_t read_chunk_bytes = std::size_t{1} << 20;

/// The summary for people lists the line numbers of at most this many weak
/// moduli.
constexpr std::size_t maximum_listed_lines = 20;

/// The shortest time between two progress messages.
constexpr std::chrono::seconds progress_interval{1};

/// Option names and values are repeated in messages only when they are
/// printable ASCII and at most this long.
constexpr std::size_t maximum_echoed_length = 40;

/// The longest decimal number the option parser reads: 2^64 - 1 has 20 digits.
constexpr std::size_t maximum_digit_count = 20;

/// The number of starting values of the p + 1 method when --p-plus-1 gives
/// none, as the library's own default.
constexpr unsigned default_p_plus_1_seeds = 3;

/// The checks in the order of KeyCheck, for the summary.
constexpr std::array<KeyCheck, 9> all_checks = {
    KeyCheck::duplicate_modulus, KeyCheck::small_factor, KeyCheck::not_proven_composite,
    KeyCheck::shared_prime,      KeyCheck::close_primes, KeyCheck::p_minus_1,
    KeyCheck::p_plus_1,          KeyCheck::ecm,          KeyCheck::roca_fingerprint};

struct Options {
    KeyAuditOptions audit;
    std::string path = "-";
    bool path_given = false;
    bool show_factors = false;
    bool show_progress = false;
    bool quiet = false;
    bool show_help = false;
};

// ### Messages ###

std::string with_commas(std::uint64_t count) {
    std::string digits = std::to_string(count);
    for (std::size_t position = digits.size(); position > 3; position -= 3) {
        digits.insert(position - 3, 1, ',');
    }
    return digits;
}

/// True when text can be shown safely: short and printable ASCII only.
bool is_safe_to_show(std::string_view text) {
    if (text.empty() || text.size() > maximum_echoed_length) {
        return false;
    }
    for (const char character : text) {
        if (character < 0x20 || character > 0x7E) {
            return false;
        }
    }
    return true;
}

static_assert(prime_capacitor::maximum_audit_related_moduli == 10,
              "the help text gives the number of related lines a finding lists");

int report_usage_error(const std::string& message) {
    std::cerr << "Error: " << message << " Run prime-capacitor-audit-keys --help to see the options." << std::endl;
    return exit_input_error;
}

void print_help() {
    std::cout
        << "prime-capacitor-audit-keys looks for known weaknesses in public moduli.\n"
           "\n"
           "Usage:\n"
           "  prime-capacitor-audit-keys [options] [FILE]\n"
           "\n"
           "FILE holds the moduli, one per line. Without FILE, or with -, the tool reads\n"
           "standard input. It reads at most 134,217,728 bytes (128 MiB).\n"
           "\n"
           "Give the tool public moduli only. The library does not run in constant time,\n"
           "so it must never be given private keys or any other secret value.\n"
           "\n"
           "Input format:\n"
           "  Each line holds one modulus, in decimal digits or as 0x followed by\n"
           "  hexadecimal digits, with nothing else on the line. Spaces and tabs around\n"
           "  the number are allowed. Blank lines and lines that start with # are\n"
           "  skipped. A line may have at most 8,192 bytes, a modulus at most 16,384\n"
           "  bits, and the input at most 1,048,576 moduli. PEM and DER files are not\n"
           "  read; print the modulus of a key or certificate with OpenSSL instead:\n"
           "\n"
           "    openssl rsa -pubin -in key.pem -noout -modulus\n"
           "    openssl x509 -in cert.pem -noout -modulus\n"
           "\n"
           "  Each prints Modulus= followed by hexadecimal digits. Write 0x in place of\n"
           "  Modulus= to make a line this tool reads.\n"
           "\n"
           "What the tool checks, for each modulus:\n"
           "  duplicate_modulus     The same modulus appears more than once. This alone\n"
           "                        does not count as a weakness.\n"
           "  small_factor          A prime factor up to the trial division bound.\n"
           "  not_proven_composite  The modulus is prime, or passed the strong\n"
           "                        probable-prime test to base 2. Almost every\n"
           "                        product of two primes fails that test, but a few\n"
           "                        pass it, so this can also mark a valid modulus.\n"
           "  shared_prime          A factor shared with another modulus in the input,\n"
           "                        found with batch greatest common divisors.\n"
           "  close_primes          The modulus splits into two factors near its square\n"
           "                        root, close enough for Fermat's method or the\n"
           "                        exponent window to find them. They are not the\n"
           "                        largest divisors of the modulus.\n"
           "  p_minus_1, p_plus_1, ecm\n"
           "                        A factor found by Pollard's p - 1 method, Williams'\n"
           "                        p + 1 method, or the elliptic curve method. These\n"
           "                        run only when given bounds.\n"
           "  roca_fingerprint      The fingerprint of the ROCA weakness (CVE-2017-15361),\n"
           "                        for moduli of 512 bits or more.\n"
           "Finding nothing does not prove that a key is safe: the tool checks only the\n"
           "weaknesses listed here.\n"
           "\n"
           "Options:\n"
           "  --small-factor-bound B    Trial division by the primes up to B, from 2 to\n"
           "                            16,777,216, or 0 to turn it off. Default 65,536.\n"
           "  --fermat-steps S          Steps of Fermat's method, from 0 (off) to\n"
           "                            4,294,967,296. Default 1,048,576.\n"
           "  --exponent-window-bits W  Size of the exponent window, from 0 (off) to 40.\n"
           "                            Default 24. It stores 2^H powers of 16 bytes\n"
           "                            each, where H is W/2 rounded up, so it takes\n"
           "                            2^(H + 4) bytes: 64 KiB at 24 and 16 MiB at 40.\n"
           "  --p-minus-1 B1[,B2]       Run Pollard's p - 1 method with these bounds.\n"
           "  --p-plus-1 B1[,B2[,SEEDS]]\n"
           "                            Run Williams' p + 1 method with these bounds and\n"
           "                            1 to 10 starting values (default 3).\n"
           "  --ecm B1,B2,CURVES        Run the elliptic curve method on CURVES curves.\n"
           "                            All three values are required, so write B2 as 0\n"
           "                            for no second stage: --ecm 11000,0,2.\n"
           "                            For all three methods, B1 must be at least 2, and\n"
           "                            B1 and B2 below 1,099,540,988,100. A method has no\n"
           "                            second stage when B2 is at most B1, and B2 left\n"
           "                            out of --p-minus-1 or --p-plus-1 means 0.\n"
           "  --no-shared-prime-check   Skip the batch greatest common divisors.\n"
           "  --no-roca-check           Skip the ROCA fingerprint.\n"
           "  --no-primality-check      Skip the test that shows a modulus is composite.\n"
           "  --show-factors            Also print each factor found, in hexadecimal. A\n"
           "                            factor of a public modulus reveals the private\n"
           "                            key, so keep this output secret.\n"
           "  --progress                Print progress to standard error, at most once a\n"
           "                            second, and once more each time a check finishes.\n"
           "  --quiet                   Do not print the summary for people.\n"
           "  --help                    Show this help.\n"
           "\n"
           "Time per 2,048-bit modulus, on one core of a 2026 Intel Xeon processor:\n"
           "  default checks          about 0.03 seconds, plus the batch greatest\n"
           "                          common divisors: about 1 second for 1,000 moduli,\n"
           "                          37 seconds for 10,000, and 4 minutes for 32,768\n"
           "                          (the batch takes 6 to 7.5 times as long when\n"
           "                          many moduli share primes in a chain)\n"
           "  default checks, larger  0.07 seconds at 4,096 bits, 0.3 at 8,192 bits,\n"
           "  moduli                  and 1.3 at 16,384 bits\n"
           "  --exponent-window-bits  0.006 seconds at 24 bits, 0.07 at 32, 1.6 at 40\n"
           "  --fermat-steps          0.021 seconds for 1,048,576 steps\n"
           "  --p-minus-1 100000,10000000     0.63 seconds\n"
           "  --p-plus-1 100000,10000000,3    2.1 seconds\n"
           "  --ecm 11000,0,1         0.14 seconds for each curve\n"
           "\n"
           "Output:\n"
           "  Standard output gets one record per line, as key=value fields:\n"
           "    # prime-capacitor-audit-keys output version 1\n"
           "    modulus line=N bits=B findings=F\n"
           "    finding line=N check=NAME [factor_bits=B] [related_lines=N,N]\n"
           "            [more_related_lines=yes] [factor=0x...]\n"
           "    summary moduli=M weak=W findings=F\n"
           "  A finding record is one line; it is shown on two lines above to fit.\n"
           "  related_lines lists up to 10 other copies of a repeated modulus, or up to\n"
           "  10 moduli that share a prime with this one. more_related_lines=yes means\n"
           "  that there are more than it lists. factor= appears only with\n"
           "  --show-factors. A factor is a divisor above 1 and below the modulus, and\n"
           "  is not always prime.\n"
           "  A modulus is weak when it has a finding other than duplicate_modulus.\n"
           "  Unless --quiet is given, a summary for people goes to standard error.\n"
           "\n"
           "Exit codes:\n"
           "  0  The audit ran and found no weakness.\n"
           "  1  The audit ran and found at least one weakness.\n"
           "  2  The command line or the input has an error. Nothing was audited.\n"
           "  3  The audit could not finish.\n";
}

// ### Command Line ###

/// A decimal number of digits only, or no value for anything else or a
/// value above 2^64 - 1.
std::optional<std::uint64_t> parse_number(std::string_view text) {
    if (text.empty() || text.size() > maximum_digit_count) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (const char character : text) {
        if (character < '0' || character > '9') {
            return std::nullopt;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(character - '0');
        if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) {
            return std::nullopt;
        }
        value = value * 10 + digit;
    }
    return value;
}

/// Splits text at commas into at least minimum_count and at most
/// maximum_count numbers, or returns no value.
std::optional<std::vector<std::uint64_t>> parse_number_list(std::string_view text, std::size_t minimum_count,
                                                            std::size_t maximum_count) {
    std::vector<std::uint64_t> numbers;
    std::size_t start = 0;
    for (;;) {
        const std::size_t comma = text.find(',', start);
        const std::string_view piece = text.substr(start, comma == std::string_view::npos ? text.npos : comma - start);
        const std::optional<std::uint64_t> number = parse_number(piece);
        if (!number || numbers.size() == maximum_count) {
            return std::nullopt;
        }
        numbers.push_back(*number);
        if (comma == std::string_view::npos) {
            break;
        }
        start = comma + 1;
    }
    if (numbers.size() < minimum_count) {
        return std::nullopt;
    }
    return numbers;
}

std::string value_error(std::string_view name, std::string_view value, const std::string& rule) {
    const std::string shown = is_safe_to_show(value) ? "The value \"" + std::string(value) + "\"" : "The value";
    return shown + " given for " + std::string(name) + " is not valid. " + rule;
}

/// Checks the bounds of a search method: b1 from 2 and below the sieve
/// limit, and b2 below it.
bool valid_search_bounds(std::uint64_t b1, std::uint64_t b2) {
    return b1 >= 2 && b1 < prime_capacitor::maximum_search_bound && b2 < prime_capacitor::maximum_search_bound;
}

/// Reads the command line into options. Returns an exit code when the command
/// line is not valid, and no value when it is.
std::optional<int> parse_command_line(int argument_count, char** arguments, Options& options) {
    const std::string bound_rule = "Give B1 from 2, and B1 and B2 below " +
                                   with_commas(prime_capacitor::maximum_search_bound) +
                                   ", written in digits only and separated by commas.";
    for (int index = 1; index < argument_count; ++index) {
        const std::string_view argument = arguments[index];

        // ### Flags ###
        if (argument == "--help" || argument == "-h") {
            options.show_help = true;
            continue;
        }
        if (argument == "--no-shared-prime-check") {
            options.audit.shared_prime_check = false;
            continue;
        }
        if (argument == "--no-roca-check") {
            options.audit.roca_check = false;
            continue;
        }
        if (argument == "--no-primality-check") {
            options.audit.primality_check = false;
            continue;
        }
        if (argument == "--show-factors") {
            options.show_factors = true;
            continue;
        }
        if (argument == "--progress") {
            options.show_progress = true;
            continue;
        }
        if (argument == "--quiet") {
            options.quiet = true;
            continue;
        }

        // ### The Input File ###
        if (argument == "-" || argument.empty() || argument.front() != '-') {
            if (options.path_given) {
                return report_usage_error("More than one input file was given. Give at most one file.");
            }
            options.path = std::string(argument);
            options.path_given = true;
            continue;
        }

        // ### Options With A Value ###
        const bool known = argument == "--small-factor-bound" || argument == "--fermat-steps" ||
                           argument == "--exponent-window-bits" || argument == "--p-minus-1" ||
                           argument == "--p-plus-1" || argument == "--ecm";
        if (!known) {
            if (is_safe_to_show(argument)) {
                return report_usage_error("The option \"" + std::string(argument) + "\" is not known.");
            }
            return report_usage_error("An unknown option was given.");
        }
        if (index + 1 >= argument_count) {
            return report_usage_error("The option " + std::string(argument) + " needs a value after it.");
        }
        const std::string_view value = arguments[++index];
        if (argument == "--small-factor-bound") {
            const std::optional<std::uint64_t> number = parse_number(value);
            if (!number || *number == 1 || *number > prime_capacitor::maximum_factor_bound) {
                return report_usage_error(value_error(argument, value,
                                                      "Give 0, or a bound from 2 to " +
                                                          with_commas(prime_capacitor::maximum_factor_bound) +
                                                          ", written in digits only."));
            }
            options.audit.small_factor_bound = *number;
        } else if (argument == "--fermat-steps") {
            const std::optional<std::uint64_t> number = parse_number(value);
            if (!number || *number > prime_capacitor::maximum_fermat_steps) {
                return report_usage_error(value_error(argument, value,
                                                      "Give a count from 0 to " +
                                                          with_commas(prime_capacitor::maximum_fermat_steps) +
                                                          ", written in digits only."));
            }
            options.audit.fermat_steps = *number;
        } else if (argument == "--exponent-window-bits") {
            const std::optional<std::uint64_t> number = parse_number(value);
            if (!number || *number > prime_capacitor::maximum_exponent_window_bits) {
                return report_usage_error(
                    value_error(argument, value, "Give a count from 0 to 40, written in digits only."));
            }
            options.audit.exponent_window_bits = static_cast<unsigned>(*number);
        } else if (argument == "--p-minus-1") {
            const std::optional<std::vector<std::uint64_t>> numbers = parse_number_list(value, 1, 2);
            if (!numbers || !valid_search_bounds((*numbers)[0], numbers->size() > 1 ? (*numbers)[1] : 0)) {
                return report_usage_error(value_error(argument, value, bound_rule));
            }
            options.audit.p_minus_1_b1 = (*numbers)[0];
            options.audit.p_minus_1_b2 = numbers->size() > 1 ? (*numbers)[1] : 0;
        } else if (argument == "--p-plus-1") {
            const std::optional<std::vector<std::uint64_t>> numbers = parse_number_list(value, 1, 3);
            const std::uint64_t seeds = numbers && numbers->size() > 2 ? (*numbers)[2] : default_p_plus_1_seeds;
            if (!numbers || !valid_search_bounds((*numbers)[0], numbers->size() > 1 ? (*numbers)[1] : 0) ||
                seeds < 1 || seeds > 10) {
                return report_usage_error(
                    value_error(argument, value, bound_rule + " SEEDS must be from 1 to 10."));
            }
            options.audit.p_plus_1_b1 = (*numbers)[0];
            options.audit.p_plus_1_b2 = numbers->size() > 1 ? (*numbers)[1] : 0;
            options.audit.p_plus_1_seeds = static_cast<unsigned>(seeds);
        } else {
            const std::optional<std::vector<std::uint64_t>> numbers = parse_number_list(value, 3, 3);
            if (!numbers || !valid_search_bounds((*numbers)[0], (*numbers)[1]) || (*numbers)[2] < 1 ||
                (*numbers)[2] > std::numeric_limits<unsigned>::max()) {
                return report_usage_error(
                    value_error(argument, value, bound_rule + " CURVES must be 1 or more."));
            }
            options.audit.ecm_b1 = (*numbers)[0];
            options.audit.ecm_b2 = (*numbers)[1];
            options.audit.ecm_curves = static_cast<unsigned>((*numbers)[2]);
        }
    }
    return std::nullopt;
}

// ### Input ###

/// The system's description of an errno value, or a plain note when the
/// value is 0 because the system gave no reason.
std::string system_error_text(int error_code) {
    if (error_code == 0) {
        return "the system gave no reason";
    }
    return std::generic_category().message(error_code);
}

/// Closes a file opened by open_binary_file.
struct FileCloser {
    void operator()(std::FILE* file) const noexcept { std::fclose(file); }
};

/// Opens path for reading in binary mode, or returns null and leaves the
/// reason in errno. The C library is used instead of std::ifstream because
/// some standard libraries report a read error on a stream as the end of the
/// input, and std::ferror tells the two apart on every platform. MSVC marks
/// std::fopen as deprecated, so fopen_s is used there.
std::unique_ptr<std::FILE, FileCloser> open_binary_file(const std::string& path) {
#if defined(_MSC_VER)
    std::FILE* file = nullptr;
    const errno_t result = fopen_s(&file, path.c_str(), "rb");
    if (result != 0) {
        errno = result;
        return nullptr;
    }
    return std::unique_ptr<std::FILE, FileCloser>(file);
#else
    return std::unique_ptr<std::FILE, FileCloser>(std::fopen(path.c_str(), "rb"));
#endif
}

/// Reads the whole input into text. Returns an exit code and prints the
/// reason when the input cannot be read or is too large. A file is read in
/// binary mode; standard input is read in the mode the system gives it.
std::optional<int> read_input(const Options& options, std::string& text) {
    const bool from_standard_input = options.path == "-";
    const std::string shown_name = from_standard_input        ? std::string("standard input")
                                   : is_safe_to_show(options.path) ? "the file \"" + options.path + "\""
                                                                    : std::string("the input file");
    std::unique_ptr<std::FILE, FileCloser> opened_file;
    if (!from_standard_input) {
        errno = 0;
        opened_file = open_binary_file(options.path);
        if (!opened_file) {
            std::cerr << "Error: " << shown_name << " could not be opened: " << system_error_text(errno)
                      << ". Check the path and the permissions, then run the tool again." << std::endl;
            return exit_input_error;
        }
    }
    std::FILE* const file = from_standard_input ? stdin : opened_file.get();
    std::vector<char> buffer(read_chunk_bytes);
    bool too_large = false;
    errno = 0;
    for (;;) {
        const std::size_t count = std::fread(buffer.data(), 1, buffer.size(), file);
        if (count > maximum_input_bytes - text.size()) {
            too_large = true;
            break;
        }
        text.append(buffer.data(), count);
        if (count < buffer.size()) {
            break;
        }
    }
    const int read_error = errno;
    if (std::ferror(file) != 0) {
        std::cerr << "Error: " << shown_name << " could not be read: " << system_error_text(read_error)
                  << ". Check the path and the permissions, then run the tool again." << std::endl;
        return exit_input_error;
    }
    if (too_large) {
        std::cerr << "Error: " << shown_name << " is larger than " << with_commas(maximum_input_bytes)
                  << " bytes (128 MiB), the most the tool reads. Split it into smaller files." << std::endl;
        return exit_input_error;
    }
    return std::nullopt;
}

// ### Output ###

std::string to_hex(const BigInteger& value) {
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    const std::vector<std::uint64_t>& words = value.words();
    for (std::size_t i = words.size(); i-- > 0;) {
        for (int shift = 60; shift >= 0; shift -= 4) {
            text += digits[(words[i] >> shift) & 0xFu];
        }
    }
    const std::size_t first = text.find_first_not_of('0');
    return "0x" + (first == std::string::npos ? std::string("0") : text.substr(first));
}

/// Writes the records of the audit and returns the number of weak moduli.
std::size_t write_records(const ModulusList& list, const std::vector<ModulusAudit>& audits, const Options& options,
                          std::array<std::size_t, all_checks.size()>& moduli_by_check,
                          std::vector<std::size_t>& weak_lines, std::size_t& finding_count) {
    std::cout << "# prime-capacitor-audit-keys output version 1\n";
    std::size_t weak = 0;
    for (const ModulusAudit& audit : audits) {
        const std::size_t line = list.moduli[audit.index].line_number;
        std::cout << "modulus line=" << line << " bits=" << list.moduli[audit.index].modulus.bit_length()
                  << " findings=" << audit.findings.size() << '\n';
        bool is_weak = false;
        for (const KeyFinding& finding : audit.findings) {
            std::cout << "finding line=" << line << " check=" << prime_capacitor::key_check_name(finding.check);
            if (finding.factor) {
                std::cout << " factor_bits=" << finding.factor->bit_length();
            }
            if (!finding.related_moduli.empty()) {
                std::cout << " related_lines=";
                for (std::size_t i = 0; i < finding.related_moduli.size(); ++i) {
                    std::cout << (i == 0 ? "" : ",") << list.moduli[finding.related_moduli[i]].line_number;
                }
            }
            if (finding.more_related_moduli) {
                std::cout << " more_related_lines=yes";
            }
            if (finding.factor && options.show_factors) {
                std::cout << " factor=" << to_hex(*finding.factor);
            }
            std::cout << '\n';
            ++finding_count;
            ++moduli_by_check[static_cast<std::size_t>(finding.check)];
            is_weak = is_weak || finding.check != KeyCheck::duplicate_modulus;
        }
        if (is_weak) {
            ++weak;
            weak_lines.push_back(line);
        }
    }
    std::cout << "summary moduli=" << audits.size() << " weak=" << weak << " findings=" << finding_count << '\n';
    return weak;
}

void print_summary(std::size_t moduli, std::size_t weak, const std::array<std::size_t, all_checks.size()>& by_check,
                   const std::vector<std::size_t>& weak_lines) {
    std::cerr << "Checked " << with_commas(moduli) << (moduli == 1 ? " modulus. " : " moduli. ");
    if (weak == 0) {
        std::cerr << "None has a weakness that the tool checks for.\n";
    } else {
        std::cerr << with_commas(weak) << (weak == 1 ? " has" : " have") << " a weakness:";
        bool first = true;
        for (const KeyCheck check : all_checks) {
            const std::size_t count = by_check[static_cast<std::size_t>(check)];
            if (check == KeyCheck::duplicate_modulus || count == 0) {
                continue;
            }
            std::cerr << (first ? " " : ", ") << prime_capacitor::key_check_name(check) << " " << with_commas(count);
            first = false;
        }
        std::cerr << (weak_lines.size() == 1 ? ".\nThe weak modulus is on line " : ".\nWeak moduli are on lines ");
        for (std::size_t i = 0; i < weak_lines.size() && i < maximum_listed_lines; ++i) {
            std::cerr << (i == 0 ? "" : ", ") << weak_lines[i];
        }
        if (weak_lines.size() > maximum_listed_lines) {
            std::cerr << ", and " << with_commas(weak_lines.size() - maximum_listed_lines) << " more";
        }
        std::cerr << ".\n";
    }
    const std::size_t repeated = by_check[static_cast<std::size_t>(KeyCheck::duplicate_modulus)];
    if (repeated != 0) {
        std::cerr << with_commas(repeated) << (repeated == 1 ? " modulus appears" : " moduli appear")
                  << " more than once in the input.\n";
    }
    std::cerr << "Finding nothing does not prove that a key is safe, because the tool checks only the weaknesses "
                 "listed in --help.\n";
}

// ### Audit ###

int run_audit(const Options& options) {
    // ### Read And Check The Input ###
    std::string text;
    if (const std::optional<int> exit_code = read_input(options, text)) {
        return *exit_code;
    }
    const ModulusList list = prime_capacitor::read_moduli(text);
    text.clear();
    text.shrink_to_fit();
    if (list.error_count != 0) {
        for (const prime_capacitor::ModulusInputError& error : list.errors) {
            std::cerr << "Error: " << error.message << "\n";
        }
        if (list.error_count > list.errors.size()) {
            std::cerr << "and " << with_commas(list.error_count - list.errors.size()) << " more errors\n";
        }
        std::cerr << "Nothing was audited, because the input has errors. Fix the lines above and run the tool again."
                  << std::endl;
        return exit_input_error;
    }
    if (list.moduli.empty()) {
        std::cerr << "Error: the input holds no moduli. Write one modulus on each line." << std::endl;
        return exit_input_error;
    }
    std::uint64_t total_bits = 0;
    std::vector<BigInteger> moduli;
    moduli.reserve(list.moduli.size());
    for (const prime_capacitor::ModulusLine& line : list.moduli) {
        total_bits += line.modulus.bit_length();
        moduli.push_back(line.modulus);
    }
    if (total_bits > prime_capacitor::maximum_audit_total_bits) {
        std::cerr << "Error: the moduli have " << with_commas(total_bits) << " bits in all, more than the limit of "
                  << with_commas(prime_capacitor::maximum_audit_total_bits)
                  << ". Split the moduli into files of at most half the limit each, then audit every pair of "
                     "files together as one input. Auditing each file alone misses a prime that two moduli in "
                     "different files share."
                  << std::endl;
        return exit_input_error;
    }

    // ### Run The Audit ###
    KeyAuditOptions audit_options = options.audit;
    if (options.show_progress) {
        auto last_report = std::chrono::steady_clock::now();
        audit_options.progress = [last_report](KeyCheck check, std::size_t done, std::size_t total) mutable {
            const auto now = std::chrono::steady_clock::now();
            if (now - last_report >= progress_interval || done == total) {
                std::cerr << "Progress: " << prime_capacitor::key_check_name(check) << " " << done << " of " << total
                          << std::endl;
                last_report = now;
            }
        };
    }
    const std::vector<ModulusAudit> audits = prime_capacitor::audit_moduli(moduli, audit_options);

    // ### Write The Results ###
    std::array<std::size_t, all_checks.size()> moduli_by_check{};
    std::vector<std::size_t> weak_lines;
    std::size_t finding_count = 0;
    const std::size_t weak = write_records(list, audits, options, moduli_by_check, weak_lines, finding_count);
    std::cout.flush();
    if (!std::cout) {
        std::cerr << "Error: the results could not be written to standard output. Check that the disk has free "
                     "space, then run the tool again."
                  << std::endl;
        return exit_audit_failed;
    }
    if (!options.quiet) {
        print_summary(audits.size(), weak, moduli_by_check, weak_lines);
    }
    return weak == 0 ? exit_no_weakness : exit_weakness_found;
}

} // namespace

int main(int argument_count, char** arguments) {
    try {
        Options options;
        if (const std::optional<int> exit_code = parse_command_line(argument_count, arguments, options)) {
            return *exit_code;
        }
        if (options.show_help) {
            print_help();
            std::cout.flush();
            return std::cout ? exit_no_weakness : exit_audit_failed;
        }
        return run_audit(options);
    } catch (const std::bad_alloc&) {
        std::cerr << "Error: the computer does not have enough free memory to finish the audit. Close other programs "
                     "or split the input into smaller files, then run the tool again."
                  << std::endl;
    } catch (const std::exception& error) {
        std::cerr << "Error: the audit stopped because of an unexpected problem: " << error.what()
                  << " Please report it." << std::endl;
    }
    return exit_audit_failed;
}
