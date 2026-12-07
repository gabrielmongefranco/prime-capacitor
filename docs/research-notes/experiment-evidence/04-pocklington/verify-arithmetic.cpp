#include <prime-capacitor/big-integer.hpp>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pc = prime_capacitor;

struct Step {
    pc::BigInteger n;
    pc::BigInteger q;
    pc::BigInteger a;
};

Step read_top_step(const char* path) {
    std::ifstream input(path);
    std::string line;
    for (int index = 0; index < 4; ++index) {
        std::getline(input, line);
    }
    if (line != "step pocklington") {
        throw std::runtime_error("Expected a Pocklington root step");
    }
    const auto read_number = [&]() {
        std::getline(input, line);
        return pc::BigInteger::from_decimal(line.substr(2), 16384);
    };
    return {read_number(), read_number(), read_number()};
}

bool current_witness(const Step& step) {
    const auto exponent = step.n.minus(1);
    const pc::BigInteger one(1);
    if (pc::power_modulo(step.a, exponent, step.n) != one) {
        return false;
    }
    const auto z = pc::power_modulo(step.a, exponent.divided_by(step.q), step.n);
    const auto difference = z.is_zero() ? exponent : z.minus(1);
    return pc::gcd(difference, step.n) == one;
}

bool reduced_witness(const Step& step) {
    const auto exponent = step.n.minus(1);
    const pc::BigInteger one(1);
    const auto z = pc::power_modulo(step.a, exponent.divided_by(step.q), step.n);
    if (pc::power_modulo(z, step.q, step.n) != one) {
        return false;
    }
    const auto difference = z.is_zero() ? exponent : z.minus(1);
    return pc::gcd(difference, step.n) == one;
}

std::pair<double, double> measure(bool (*accept)(const Step&), const Step& step) {
    using Clock = std::chrono::steady_clock;
    const auto wall_start = Clock::now();
    const auto cpu_start = std::clock();
    if (!accept(step)) {
        throw std::runtime_error("Valid root step was rejected");
    }
    const auto cpu = 1000.0 * (std::clock() - cpu_start) / CLOCKS_PER_SEC;
    const auto wall = std::chrono::duration<double, std::milli>(Clock::now() - wall_start).count();
    return {cpu, wall};
}

int main(int argc, char** argv) {
    for (int index = 1; index < argc; ++index) {
        const Step step = read_top_step(argv[index]);
        std::vector<std::pair<double, double>> current;
        std::vector<std::pair<double, double>> reduced;
        for (int repetition = 0; repetition < 7; ++repetition) {
            if (repetition % 2 == 0) {
                current.push_back(measure(current_witness, step));
                reduced.push_back(measure(reduced_witness, step));
            } else {
                reduced.push_back(measure(reduced_witness, step));
                current.push_back(measure(current_witness, step));
            }
        }
        std::sort(current.begin(), current.end());
        std::sort(reduced.begin(), reduced.end());
        std::cout << step.n.bit_length() << " " << current[3].first << " " << current[3].second
                  << " " << reduced[3].first << " " << reduced[3].second << "\n";
    }
}
