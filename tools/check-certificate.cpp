/*
This file is part of Prime Capacitor
check-certificate.cpp
Author(s): Gabriel Mongefranco
Created: 2026-12-02
Last Modified: 2026-12-07
Summary: The command-line checker of primality certificates. It reads one
         certificate from a file or from standard input in binary mode,
         checks it with the library's certificate checker, and prints the
         verdict for people and as a line that starts with "result=" for
         programs. It never copies bytes of the certificate or of the number
         given on the command line to its output: the only number it prints
         is the proven number of a valid certificate, written again in
         decimal from the checked value.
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

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iostream>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

#include "prime-capacitor/prime-capacitor.hpp"

namespace {

using prime_capacitor::BigInteger;
using prime_capacitor::CertificateCheck;

// ### Configuration ###

/// The exit codes of the program.
constexpr int exit_valid = 0;
constexpr int exit_rejected = 1;
constexpr int exit_input_error = 2;
constexpr int exit_check_failed = 3;

/// The tool reads one byte more than the checker accepts, so that the
/// checker can tell a certificate that is too large from one at the limit.
constexpr std::size_t maximum_read_bytes = prime_capacitor::maximum_certificate_bytes + 1;

/// The input is read in pieces of this many bytes.
constexpr std::size_t read_chunk_bytes = std::size_t{1} << 20;

/// Option names and paths are repeated in messages only when they are
/// printable ASCII and at most this long.
constexpr std::size_t maximum_echoed_length = 40;

struct Options {
    std::string path;
    bool path_given = false;
    std::optional<BigInteger> number;
    bool show_help = false;
};

// ### Messages ###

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

int report_usage_error(const std::string& message) {
    std::cerr << "Error: " << message << " Run prime-capacitor-check-certificate --help to see the usage."
              << std::endl;
    return exit_input_error;
}

void print_help() {
    std::cout << "prime-capacitor-check-certificate checks a primality certificate of version 1.\n"
                 "\n"
                 "Usage:\n"
                 "  prime-capacitor-check-certificate [--number DECIMAL] FILE\n"
                 "\n"
                 "FILE holds the certificate. With -, the tool reads standard input. A\n"
                 "certificate may have at most 33,554,432 bytes (32 MiB). The tool reads one\n"
                 "byte more than that, so that it can tell a file above the limit from a file\n"
                 "at the limit. The certificate must use line feeds only, without carriage\n"
                 "returns.\n"
                 "\n"
                 "Options:\n"
                 "  --number DECIMAL  Check that the certificate proves this number prime,\n"
                 "                    and not some other number. DECIMAL is written in\n"
                 "                    digits only and has at most 16,384 bits.\n"
                 "  --help            Show this help.\n"
                 "\n"
                 "Output:\n"
                 "  Standard output gets the verdict for people, then one line for programs:\n"
                 "    result=valid\n"
                 "    result=invalid problem=NAME line=LINE\n"
                 "  NAME is the first problem found, such as point_not_on_curve, and LINE is\n"
                 "  its line in the certificate, or 0 for a problem with the whole text. The\n"
                 "  certificate format page lists every problem and the order of the checks.\n"
                 "\n"
                 "Exit codes:\n"
                 "  0  The certificate proves that its number is prime.\n"
                 "  1  The certificate was checked and does not prove it.\n"
                 "  2  The command line has an error, or the file could not be read.\n"
                 "  3  The check could not finish, because the verdict could not be written,\n"
                 "     because memory ran out, or because of a defect in the program.\n";
}

// ### Command Line ###

/// Reads the command line into options. Returns an exit code when the command
/// line is not valid, and no value when it is.
std::optional<int> parse_command_line(int argument_count, char** arguments, Options& options) {
    for (int index = 1; index < argument_count; ++index) {
        const std::string_view argument = arguments[index];
        if (argument == "--help" || argument == "-h") {
            options.show_help = true;
            continue;
        }
        if (argument == "--number") {
            if (options.number.has_value()) {
                return report_usage_error("The option --number was given more than once. Give it at most once.");
            }
            if (index + 1 >= argument_count) {
                return report_usage_error("The option --number needs a number after it.");
            }
            const std::string_view value = arguments[++index];
            // The value is never repeated in a message, because it is input.
            try {
                options.number = BigInteger::from_decimal(value, prime_capacitor::maximum_certificate_bits);
            } catch (const prime_capacitor::InvalidNumberError&) {
                return report_usage_error("The value given for --number is not a decimal number. Write it in "
                                          "digits only, without a sign, spaces or separators.");
            } catch (const std::length_error&) {
                return report_usage_error("The value given for --number has more than 16,384 bits, the most "
                                          "that a certificate can prove.");
            }
            continue;
        }
        if (argument == "-" || argument.empty() || argument.front() != '-') {
            if (options.path_given) {
                return report_usage_error("More than one certificate file was given. Give exactly one file.");
            }
            options.path = std::string(argument);
            options.path_given = true;
            continue;
        }
        if (is_safe_to_show(argument)) {
            return report_usage_error("The option \"" + std::string(argument) + "\" is not known.");
        }
        return report_usage_error("An unknown option was given.");
    }
    if (!options.path_given && !options.show_help) {
        return report_usage_error("No certificate file was given. Give the path of the file, or - for "
                                  "standard input.");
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
/// reason in errno. MSVC marks std::fopen as deprecated, so fopen_s is used
/// there.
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

/// Switches standard input to binary mode on Windows, so that a carriage
/// return reaches the checker, which rejects it, on every system. Returns
/// false when the switch failed.
bool use_binary_standard_input() {
#if defined(_WIN32)
    return _setmode(_fileno(stdin), _O_BINARY) != -1;
#else
    return true;
#endif
}

/// Reads at most maximum_read_bytes of the input into text. Returns an exit
/// code and prints the reason when the input cannot be read.
std::optional<int> read_input(const Options& options, std::string& text) {
    const bool from_standard_input = options.path == "-";
    const std::string shown_name = from_standard_input              ? std::string("standard input")
                                   : is_safe_to_show(options.path) ? "the file \"" + options.path + "\""
                                                                    : std::string("the certificate file");
    std::unique_ptr<std::FILE, FileCloser> opened_file;
    if (from_standard_input) {
        if (!use_binary_standard_input()) {
            std::cerr << "Error: standard input could not be switched to binary mode. Give the certificate as a "
                         "file instead."
                      << std::endl;
            return exit_input_error;
        }
    } else {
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
    errno = 0;
    while (text.size() < maximum_read_bytes) {
        const std::size_t wanted = std::min(buffer.size(), maximum_read_bytes - text.size());
        const std::size_t count = std::fread(buffer.data(), 1, wanted, file);
        text.append(buffer.data(), count);
        if (count < wanted) {
            break;
        }
    }
    const int read_error = errno;
    if (std::ferror(file) != 0) {
        std::cerr << "Error: " << shown_name << " could not be read: " << system_error_text(read_error)
                  << ". Check the path and the permissions, then run the tool again." << std::endl;
        return exit_input_error;
    }
    return std::nullopt;
}

// ### Check ###

/// Checks the certificate and prints the verdict. Returns the exit code.
int run_check(const Options& options) {
    std::string text;
    if (const std::optional<int> exit_code = read_input(options, text)) {
        return *exit_code;
    }
    const CertificateCheck check = options.number.has_value()
                                       ? prime_capacitor::check_primality_certificate(text, *options.number)
                                       : prime_capacitor::check_primality_certificate(text);
    if (check.valid) {
        std::cout << "The certificate proves that this number is prime:\n"
                  << check.n.to_decimal() << "\n"
                  << "result=valid\n";
    } else {
        if (check.line == 0) {
            std::cout << "The certificate: ";
        } else {
            std::cout << "Line " << check.line << ": ";
        }
        std::cout << prime_capacitor::certificate_problem_message(check.problem)
                  << " The certificate does not prove that the number is prime.\n"
                  << "result=invalid problem=" << prime_capacitor::certificate_problem_name(check.problem)
                  << " line=" << check.line << "\n";
    }
    std::cout.flush();
    if (!std::cout) {
        std::cerr << "Error: the verdict could not be written to standard output." << std::endl;
        return exit_check_failed;
    }
    return check.valid ? exit_valid : exit_rejected;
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
            return std::cout ? exit_valid : exit_check_failed;
        }
        return run_check(options);
    } catch (const std::bad_alloc&) {
        std::cerr << "Error: the computer does not have enough free memory to check the certificate. Close other "
                     "programs, then run the tool again."
                  << std::endl;
    } catch (const std::exception& error) {
        std::cerr << "Error: the check stopped because of an unexpected problem: " << error.what()
                  << " Please report it." << std::endl;
    }
    return exit_check_failed;
}
