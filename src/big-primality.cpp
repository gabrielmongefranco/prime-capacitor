/*
This file is part of Prime Capacitor
big-primality.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-11-29
Summary: Is prime, next prime, and previous prime for numbers of up to 4,096
         bits. Numbers of 2^64 and above are proven prime with the
         bounded-base test; the searches sieve a range of candidates first.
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

#include "prime-capacitor/prime-capacitor.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <utility>

#include "big-arithmetic.hpp"
#include "primality-tests.hpp"
#include "prime-table.hpp"
#include "small-tables.hpp"

namespace prime_capacitor {
namespace detail {
namespace {

using Words = std::vector<Word>;

// ### Small Prime Groups ###

// The remainders of a large number modulo many small primes are computed in
// groups. One pass over the number gives its remainder modulo the product of
// a group, and that remainder then gives the remainder modulo each prime of
// the group. Each product stays below 2^32 for the 32-bit remainder routine.

struct PrimeGroup {
    std::uint32_t product;
    std::size_t first_index; // Index in small_prime_list of the first prime.
    std::size_t prime_count;
};

/// Groups the odd primes of small_prime_list below end_index.
std::vector<PrimeGroup> make_prime_groups(std::size_t end_index) {
    std::vector<PrimeGroup> groups;
    std::size_t index = 1; // Skip 2. Even numbers are handled before any group is used.
    while (index < end_index) {
        PrimeGroup group{1, index, 0};
        std::uint64_t product = 1;
        while (index < end_index && product * small_prime_list.values[index] <= UINT32_MAX) {
            product *= small_prime_list.values[index];
            ++index;
            ++group.prime_count;
        }
        group.product = static_cast<std::uint32_t>(product);
        groups.push_back(group);
    }
    return groups;
}

/// Trial division of a single large number tries the odd primes below 1,024.
/// Larger trial primes remove few more composite numbers than the
/// Miller-Rabin test with base 2, which follows, removes anyway.
constexpr std::uint32_t trial_division_limit = 1024;

std::size_t index_of_first_prime_at_or_above(std::uint32_t value) noexcept {
    std::size_t index = 0;
    while (index < small_prime_count && small_prime_list.values[index] < value) {
        ++index;
    }
    return index;
}

const std::vector<PrimeGroup>& trial_division_groups() {
    static const std::vector<PrimeGroup> groups =
        make_prime_groups(index_of_first_prime_at_or_above(trial_division_limit));
    return groups;
}

/// The searches sieve with every odd prime below small_prime_limit (4,096).
const std::vector<PrimeGroup>& sieve_groups() {
    static const std::vector<PrimeGroup> groups = make_prime_groups(small_prime_count);
    return groups;
}

/// Returns true when the number of count words has a divisor among the trial
/// primes. The number must be larger than every trial prime, so that a divisor
/// proves it composite.
bool has_small_factor(const Word* words, std::size_t count) {
    for (const PrimeGroup& group : trial_division_groups()) {
        const std::uint32_t remainder = remainder_of_words(words, count, group.product);
        for (std::size_t i = 0; i < group.prime_count; ++i) {
            if (remainder % small_prime_list.values[group.first_index + i] == 0) {
                return true;
            }
        }
    }
    return false;
}

// ### Miller-Rabin Test for Large Numbers ###

// A Miller-Rabin test of an odd number n writes n - 1 as odd_part * 2^twos.
// n passes for a base when base^odd_part is 1 or -1 modulo n, or when
// squaring that value up to twos - 1 times reaches -1. A prime passes for
// every base, and a failure for any base proves that n is composite.

/// The values that every Miller-Rabin test of one number shares.
class MillerRabinSetup {
public:
    /// n must be odd, at least 3, and given with no zero word at the top.
    explicit MillerRabinSetup(const Words& n) : modulus_(n.data(), n.size()) {
        Words n_minus_one = n;
        n_minus_one[0] -= 1; // n is odd, so this never borrows.
        std::size_t zero_words = 0;
        while (n_minus_one[zero_words] == 0) {
            ++zero_words;
        }
        const unsigned zero_bits = count_trailing_zeros(n_minus_one[zero_words]);
        twos_ = static_cast<unsigned>(zero_words * 64 + zero_bits);

        // odd_part = (n - 1) >> twos.
        odd_part_.assign(n_minus_one.begin() + static_cast<std::ptrdiff_t>(zero_words), n_minus_one.end());
        if (zero_bits != 0) {
            for (std::size_t i = 0; i < odd_part_.size(); ++i) {
                const Word next = i + 1 < odd_part_.size() ? odd_part_[i + 1] : 0;
                odd_part_[i] = (odd_part_[i] >> zero_bits) | (next << (64 - zero_bits));
            }
        }
        while (odd_part_.back() == 0) {
            odd_part_.pop_back();
        }
        odd_part_bits_ = bit_length_of_words(odd_part_.data(), odd_part_.size());
        value_.resize(n.size());
    }

    /// The Miller-Rabin test with base 2.
    ///
    /// Multiplying by 2 is one doubling, so this test needs only squarings: it
    /// reads the exponent from its highest bit down, squares, and doubles when
    /// the bit is set.
    bool passes_base_2() {
        value_ = modulus_.one();
        modulus_.double_value(value_.data());
        for (std::size_t bit = odd_part_bits_ - 1; bit-- > 0;) {
            modulus_.square(value_.data(), value_.data());
            if (exponent_bit(bit)) {
                modulus_.double_value(value_.data());
            }
        }
        two_to_odd_part_ = value_;
        return finishes(value_);
    }

    /// The Miller-Rabin test with every odd prime base in bases. Returns true
    /// when n passes for all of them. passes_base_2 must have run first.
    bool passes_bases(const std::vector<std::uint32_t>& bases) {
        // Each multiplication by the base divides by 2^64, and every later
        // squaring squares that factor too. A step at exponent bit j is
        // followed by j squarings, so the factors multiply to 2^(-64 * j)
        // summed over the set bits, which is 2^(-64 * odd_part). Multiplying
        // by the Montgomery form of 2^(64 * odd_part) at the end removes it.
        // That value is (2^odd_part)^64, and the base-2 test has already
        // computed 2^odd_part, so six squarings give it.
        Words correction = two_to_odd_part_;
        for (int round = 0; round < 6; ++round) {
            modulus_.square(correction.data(), correction.data());
        }

        // The bases are tested in groups that share one loop over the
        // exponent bits, so that their squarings run side by side.
        constexpr std::size_t group_size = BigMontgomery::maximum_lanes;
        std::vector<Words> values(group_size, Words(modulus_.size()));
        Word* lanes[group_size];
        for (std::size_t lane = 0; lane < group_size; ++lane) {
            lanes[lane] = values[lane].data();
        }
        for (std::size_t first = 0; first < bases.size(); first += group_size) {
            // A short last group repeats its last base, which changes nothing.
            Word group_bases[group_size];
            for (std::size_t lane = 0; lane < group_size; ++lane) {
                group_bases[lane] = bases[std::min(first + lane, bases.size() - 1)];
                values[lane] = modulus_.one();
            }
            for (std::size_t bit = odd_part_bits_; bit-- > 0;) {
                modulus_.square_lanes<group_size>(lanes);
                if (exponent_bit(bit)) {
                    for (std::size_t lane = 0; lane < group_size; ++lane) {
                        modulus_.multiply_small(lanes[lane], group_bases[lane]);
                    }
                }
            }
            for (std::size_t lane = 0; lane < group_size; ++lane) {
                modulus_.multiply(lanes[lane], correction.data(), lanes[lane]);
                if (!finishes(values[lane])) {
                    return false;
                }
            }
        }
        return true;
    }

private:
    bool exponent_bit(std::size_t bit) const noexcept { return ((odd_part_[bit / 64] >> (bit % 64)) & 1u) != 0; }

    /// The end of a Miller-Rabin test, once value holds base^odd_part in
    /// Montgomery form. The value is changed.
    bool finishes(Words& value) const {
        const std::size_t k = modulus_.size();
        if (compare_words(value.data(), modulus_.one().data(), k) == 0 ||
            compare_words(value.data(), modulus_.minus_one().data(), k) == 0) {
            return true;
        }
        for (unsigned round = 1; round < twos_; ++round) {
            modulus_.square(value.data(), value.data());
            if (compare_words(value.data(), modulus_.minus_one().data(), k) == 0) {
                return true;
            }
            // Once the value is 1, every later square is 1, so -1 never comes.
            if (compare_words(value.data(), modulus_.one().data(), k) == 0) {
                return false;
            }
        }
        return false;
    }

    BigMontgomery modulus_;
    Words odd_part_;
    std::size_t odd_part_bits_ = 0;
    unsigned twos_ = 0;
    Words value_;           // The value of the test in progress, in Montgomery form.
    Words two_to_odd_part_; // 2^odd_part in Montgomery form, from the base-2 test.
};

/// Every odd prime up to bound, in ascending order.
std::vector<std::uint32_t> odd_primes_up_to(std::uint64_t bound) {
    std::vector<std::uint32_t> primes;
    // 3 and 5 have no bit in a prime table.
    for (const std::uint32_t small : {3u, 5u}) {
        if (small <= bound) {
            primes.push_back(small);
        }
    }

    TableView table = built_in_table();
    std::unique_ptr<std::uint8_t[]> larger_bytes;
    if (bound >= table.limit()) {
        const std::size_t byte_count = static_cast<std::size_t>(bound / wheel_size + 1);
        larger_bytes.reset(new std::uint8_t[byte_count]);
        sieve_prime_table(larger_bytes.get(), byte_count);
        table = TableView{larger_bytes.get(), byte_count};
    }

    for (std::size_t byte_index = 0; byte_index < table.byte_count; ++byte_index) {
        const std::uint8_t bits = table.bytes[byte_index];
        for (unsigned bit = 0; bit < 8; ++bit) {
            if (((bits >> bit) & 1u) == 0) {
                continue;
            }
            const std::uint64_t value = std::uint64_t{byte_index} * wheel_size + wheel.residues[bit];
            if (value > bound) {
                return primes;
            }
            primes.push_back(static_cast<std::uint32_t>(value));
        }
    }
    return primes;
}

/// The bounded-base test after trial division: base 2 first, because it
/// rejects nearly every composite number, then every other prime base up to
/// the bound. n must be odd and at least 2^64.
bool passes_bounded_base_test(const Words& n) {
    MillerRabinSetup setup(n);
    if (!setup.passes_base_2()) {
        return false;
    }
    const std::uint64_t bound = bounded_base_limit_for_bit_length(bit_length_of_words(n.data(), n.size()));
    return setup.passes_bases(odd_primes_up_to(bound));
}

// ### Searches ###

constexpr std::size_t maximum_words = maximum_big_integer_bits / 64;

/// The number of odd candidates that the searches sieve at a time. The
/// average gap between primes near n is about ln(n), which is 0.69 times the
/// bit length, so a range of 4 times the bit length in odd numbers usually
/// holds several primes.
std::size_t window_size_for(std::size_t bits) noexcept {
    return std::max<std::size_t>(256, 4 * bits);
}

/// value + amount, for amount below 2^63.
Words add_small(const Words& value, Word amount) {
    Words result = value;
    Word carry = amount;
    for (std::size_t i = 0; i < result.size() && carry != 0; ++i) {
        result[i] += carry;
        carry = static_cast<Word>(result[i] < carry);
    }
    if (carry != 0) {
        result.push_back(carry);
    }
    return result;
}

/// value - amount, for amount below 2^63 and at most value.
Words subtract_small(const Words& value, Word amount) {
    Words result = value;
    Word borrow = amount;
    for (std::size_t i = 0; i < result.size() && borrow != 0; ++i) {
        const Word before = result[i];
        result[i] = before - borrow;
        borrow = static_cast<Word>(before < borrow);
    }
    while (!result.empty() && result.back() == 0) {
        result.pop_back();
    }
    return result;
}

[[noreturn]] void throw_next_prime_too_large() {
    throw std::length_error("The next prime has more than 4,096 bits, which is more than the library supports. "
                            "Use a smaller number.");
}

/// Searches odd candidates first, first + 2, first + 4, ... (upward) or first,
/// first - 2, ... (downward) for the first prime. first must be odd and at
/// least 2^64. A downward search returns no value once the candidates fall
/// below 2^64.
///
/// Each range of candidates is sieved with the odd primes below 4,096. The
/// survivors are tested with base 2, and the first one that passes is proven
/// prime with the rest of the bounded-base test. A candidate that fails any
/// step is proven composite, so no prime is skipped.
std::optional<Words> search_for_prime(Words first, bool upward) {
    const std::vector<PrimeGroup>& groups = sieve_groups();

    // remainders[i] is first modulo the prime small_prime_list.values[i].
    std::vector<std::uint32_t> remainders(small_prime_count, 0);
    for (const PrimeGroup& group : groups) {
        const std::uint32_t remainder = remainder_of_words(first.data(), first.size(), group.product);
        for (std::size_t i = 0; i < group.prime_count; ++i) {
            const std::size_t index = group.first_index + i;
            remainders[index] = remainder % small_prime_list.values[index];
        }
    }

    const std::size_t window = window_size_for(bit_length_of_words(first.data(), first.size()));
    std::vector<std::uint8_t> composite(window);

    for (;;) {
        // ### Sieve One Range ###
        std::fill(composite.begin(), composite.end(), std::uint8_t{0});
        for (std::size_t index = 1; index < small_prime_count; ++index) {
            const std::uint32_t prime = small_prime_list.values[index];
            const std::uint32_t remainder = remainders[index];
            const std::uint32_t half = (prime + 1) / 2; // The inverse of 2 modulo the prime.
            // Candidate i is first + 2i or first - 2i. It is divisible by the
            // prime when 2i is -remainder or +remainder modulo the prime.
            const std::uint32_t target = upward ? (prime - remainder) % prime : remainder;
            std::size_t i = static_cast<std::size_t>(std::uint64_t{target} * half % prime);
            for (; i < window; i += prime) {
                composite[i] = 1;
            }
        }

        // ### Test The Survivors ###
        for (std::size_t i = 0; i < window; ++i) {
            if (composite[i] != 0) {
                continue;
            }
            const Word offset = 2 * static_cast<Word>(i);
            Words candidate = upward ? add_small(first, offset) : subtract_small(first, offset);
            if (candidate.size() > maximum_words) {
                throw_next_prime_too_large();
            }
            if (candidate.size() < 2) {
                return std::nullopt; // The candidate is below 2^64.
            }
            if (passes_bounded_base_test(candidate)) {
                return candidate;
            }
        }

        // ### Move To The Next Range ###
        const Word step = 2 * static_cast<Word>(window);
        if (upward) {
            first = add_small(first, step);
            if (first.size() > maximum_words) {
                throw_next_prime_too_large();
            }
        } else {
            first = subtract_small(first, step);
            if (first.size() < 2) {
                return std::nullopt;
            }
        }
        for (std::size_t index = 1; index < small_prime_count; ++index) {
            const std::uint32_t prime = small_prime_list.values[index];
            const std::uint32_t step_remainder = static_cast<std::uint32_t>(step % prime);
            remainders[index] = upward ? (remainders[index] + step_remainder) % prime
                                       : (remainders[index] + prime - step_remainder) % prime;
        }
    }
}

/// The words of a value known to be at least 2^64.
const Words& words_of(const BigInteger& n) noexcept {
    return n.words();
}

} // namespace
} // namespace detail

// ### Public Functions ###

bool is_prime(const BigInteger& n, Mode mode) {
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        return is_prime(*small, mode);
    }
    const detail::Words& words = detail::words_of(n);
    if ((words[0] & 1u) == 0 || detail::has_small_factor(words.data(), words.size())) {
        return false;
    }
    return detail::passes_bounded_base_test(words);
}

bool is_prime(const BigInteger& n) {
    return is_prime(n, Mode::standard);
}

bool is_prime_bounded_base(const BigInteger& n) {
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        return is_prime_bounded_base(*small);
    }
    const detail::Words& words = detail::words_of(n);
    if ((words[0] & 1u) == 0) {
        return false;
    }
    return detail::passes_bounded_base_test(words);
}

BigInteger next_prime(const BigInteger& n, Mode mode) {
    detail::Words first;
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        if (const std::optional<std::uint64_t> found = next_prime(*small, mode)) {
            return BigInteger(*found);
        }
        // No prime lies between the largest 64-bit prime and 2^64, so the
        // search continues at 2^64 + 1, the first odd number above 2^64.
        first = {1, 1};
    } else {
        first = n.plus(1).words();
        if ((first[0] & 1u) == 0) {
            first = detail::add_small(first, 1);
        }
    }
    const std::optional<detail::Words> found = detail::search_for_prime(std::move(first), true);
    if (!found) {
        throw InternalError("Prime Capacitor finished a search for the next prime without a result. "
                            "This is a defect in the library. Please report it.");
    }
    return BigInteger::from_words(*found);
}

BigInteger next_prime(const BigInteger& n) {
    return next_prime(n, Mode::standard);
}

std::optional<BigInteger> previous_prime(const BigInteger& n, Mode mode) {
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        const std::optional<std::uint64_t> found = previous_prime(*small, mode);
        return found ? std::optional<BigInteger>(BigInteger(*found)) : std::nullopt;
    }
    detail::Words first = n.minus(1).words();
    if ((first[0] & 1u) == 0) {
        first = detail::subtract_small(first, 1);
    }
    if (first.size() >= 2) {
        if (const std::optional<detail::Words> found = detail::search_for_prime(std::move(first), false)) {
            return BigInteger::from_words(*found);
        }
    }
    // No prime lies between 2^64 and n, so the answer is the largest prime
    // below 2^64. 2^64 - 1 is composite, so it is the previous prime of 2^64 - 1.
    return BigInteger(*previous_prime(UINT64_MAX, mode));
}

std::optional<BigInteger> previous_prime(const BigInteger& n) {
    return previous_prime(n, Mode::standard);
}

} // namespace prime_capacitor
