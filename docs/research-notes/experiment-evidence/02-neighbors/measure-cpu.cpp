#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <sys/resource.h>

#include <prime-capacitor/prime-capacitor.hpp>

int main(int argc, char* argv[]) {
    using namespace prime_capacitor;
    if (argc != 4) {
        return EXIT_FAILURE;
    }
    std::ifstream cases(argv[1]);
    if (!cases) {
        return EXIT_FAILURE;
    }
    const std::string wanted_group = argv[2];
    const std::string variant = argv[3];
    const std::clock_t start = std::clock();
    std::string group, label, direction, input_text, expected_text;
    while (cases >> group >> label >> direction >> input_text >> expected_text) {
        if (group != wanted_group) {
            continue;
        }
        const BigInteger input = BigInteger::from_decimal(input_text, 2048);
        const BigInteger expected = BigInteger::from_decimal(expected_text, 2048);
        const auto find_neighbor = [&]() -> std::optional<BigInteger> {
            if (direction == "+") {
                return next_prime(input, Mode::standard, 1);
            }
            return previous_prime(input, Mode::standard, 1);
        };
        const std::size_t bits = input.bit_length();
        const int repetitions = group == "special" ? 8 : (bits <= 64 ? 500 :
            bits <= 135 ? 16 : bits <= 257 ? 8 : bits <= 521 ? 4 : 2);
        for (int iteration = -1; iteration < repetitions; ++iteration) {
            timespec cpu_before{};
            timespec cpu_after{};
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu_before);
            const auto before = std::chrono::steady_clock::now();
            const auto result = find_neighbor();
            const auto after = std::chrono::steady_clock::now();
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu_after);
            if (result != expected) {
                std::cerr << "Wrong result for " << label << '\n';
                return EXIT_FAILURE;
            }
            if (iteration >= 0) {
                std::cout << variant << ',' << group << ',' << label << ',' << bits << ',' << iteration << ','
                          << std::chrono::duration_cast<std::chrono::nanoseconds>(after - before).count() << ','
                          << ((cpu_after.tv_sec - cpu_before.tv_sec) * 1000000000LL +
                              cpu_after.tv_nsec - cpu_before.tv_nsec) << '\n';
            }
        }
    }
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return EXIT_FAILURE;
    }
    const double cpu_seconds = static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC;
    std::cerr << variant << ',' << wanted_group << ',' << cpu_seconds << ',' << usage.ru_maxrss << '\n';
}
