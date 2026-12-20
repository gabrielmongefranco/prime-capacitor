#include <cstdlib>
#include <iostream>

#include <prime-capacitor/prime-capacitor.hpp>
#include "special-forms.hpp"

int main() {
    const auto p = prime_capacitor::BigInteger::power_of_two(128).times(21).plus(1);
    const auto& words = p.words();
    const auto no_witness = prime_capacitor::detail::decide_proth_number(words.data(), words.size(), 3);
    const auto with_witness = prime_capacitor::detail::decide_proth_number(words.data(), words.size(), 5);
    if (no_witness.has_value() || with_witness != true) {
        return EXIT_FAILURE;
    }
    std::cout << "Proth base cap returned no result at 3 and proved the prime at 5.\n";
}
