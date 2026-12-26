/*
This file is part of Prime Capacitor
big-primality.cpp
Author(s): Gabriel Mongefranco
Created: 2026-11-29
Last Modified: 2026-12-26
Summary: Is prime, next prime, and previous prime for numbers of up to
         131,072 bits. Numbers of 2^64 and above are proven prime with the
         tests for Mersenne and Proth numbers when they have one of those
         forms. Otherwise standard mode uses APR-CL for the sizes where it
         is faster and the bounded-base test, whose bases can be spread over
         several threads, for the rest; strict mode uses APR-CL and then ECPP
         and never the bounded-base test. A failing test to base 2 can also
         report the divisor of n that its own sequence of squares exposes.
         The searches sieve a range of candidates first and test each
         survivor in the same way.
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
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#if defined(PRIME_CAPACITOR_THREADS)
#  include <atomic>
#  include <system_error>
#  include <thread>
#endif

#include "apr-cl.hpp"
#include "big-arithmetic.hpp"
#include "big-number-arithmetic.hpp"
#include "big-primality.hpp"
#include "ifma-arithmetic.hpp"
#include "primality-tests.hpp"
#include "prime-table.hpp"
#include "small-tables.hpp"
#include "special-forms.hpp"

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
// every base that it does not divide; a base that n divides leaves 0 and
// fails. A failure for a base that n does not divide proves that n is
// composite.

/// The values that every Miller-Rabin test of one number shares.
/// How many of the squarings after the shared power stay with each base.
/// The rest move into the shared exponent, where one iteration serves every
/// base of a group. A value of t leaves at most t - 1 squarings per base and
/// makes about one base in 2^t need a repeat, which costs one power for that
/// base alone, so a larger t trades shared work for repeats. Eight keeps the
/// repeats near one base in 256 while removing nearly all of the per-base
/// squarings.
constexpr unsigned shared_tail_rounds = 8;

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

        // The squarings that follow the shared power run one base at a time,
        // so a number with many twos in n - 1 spends most of its time there.
        // Moving all but the last few into the shared exponent costs one
        // extra iteration of the shared loop each, which serves every base of
        // a group at once, and leaves at most shared_tail_rounds - 1 of them
        // per base. With few twos the shift is zero and nothing changes.
        tail_rounds_ = twos_ < shared_tail_rounds ? twos_ : shared_tail_rounds;
        shared_shift_ = twos_ - tail_rounds_;
        shared_exponent_ = odd_part_;
        if (shared_shift_ != 0) {
            const std::size_t words = shared_shift_ / 64;
            const unsigned bits = static_cast<unsigned>(shared_shift_ % 64);
            shared_exponent_.insert(shared_exponent_.begin(), words, 0);
            if (bits != 0) {
                shared_exponent_.push_back(0);
                for (std::size_t i = shared_exponent_.size(); i-- > words;) {
                    const Word low = shared_exponent_[i] << bits;
                    const Word carry = i > words ? (shared_exponent_[i - 1] >> (64 - bits)) : 0;
                    shared_exponent_[i] = low | carry;
                }
                while (shared_exponent_.size() > 1 && shared_exponent_.back() == 0) {
                    shared_exponent_.pop_back();
                }
            }
        }
        shared_exponent_bits_ = odd_part_bits_ + shared_shift_;
        value_.resize(n.size());
    }

    /// The Miller-Rabin test with base 2.
    ///
    /// Multiplying by 2 is one doubling, so this test needs only squarings: it
    /// reads the exponent from its highest bit down, squares, and doubles when
    /// the bit is set.
    /// When divisor is not null and the test fails on a value whose square
    /// is 1, the divisor of n that this value exposes is written there; see
    /// finishes. A null pointer asks for no divisor and costs nothing.
    bool passes_base_2(Words* divisor = nullptr) {
        value_ = modulus_.one();
        modulus_.double_value(value_.data());
        for (std::size_t bit = odd_part_bits_ - 1; bit-- > 0;) {
            modulus_.square(value_.data(), value_.data());
            if (exponent_bit(bit)) {
                modulus_.double_value(value_.data());
            }
        }
        two_to_odd_part_ = value_;
        return finishes(modulus_, value_, divisor);
    }

    /// The Miller-Rabin test with every odd prime base up to bound. Returns
    /// true when n passes for all of them. passes_base_2 must have run first.
    ///
    /// The bases are listed and tested in chunks of at most chunk_size
    /// primes, which must be at least 1, so the memory they take stays small
    /// even when the bound is in the billions. The first group of bases
    /// always runs on the calling thread, because a composite number that
    /// passes base 2 nearly always fails there. With a thread_count above 1,
    /// the remaining groups of each chunk are shared among that many threads,
    /// counting the calling thread. The answer is the same for every
    /// thread_count and chunk_size, because n passes only when every base
    /// passes.
    ///
    /// The bases run on the arithmetic that choose_base_kernel picks: the
    /// scalar arithmetic in groups of four, or the IFMA kernels in groups of
    /// eight. With the IFMA kernels, the first group is also run with the
    /// scalar arithmetic, and the two must agree.
    bool passes_odd_prime_bases(std::uint64_t bound, unsigned thread_count, std::size_t chunk_size) {
        // Each multiplication by the base divides by 2^64, and every later
        // squaring squares that factor too. A step at exponent bit j is
        // followed by j squarings, so the factors multiply to 2^(-64 * j)
        // summed over the set bits, which is 2^(-64 * odd_part). Multiplying
        // by the Montgomery form of 2^(64 * odd_part) at the end removes it.
        // That value is (2^odd_part)^64, and the base-2 test has already
        // computed 2^odd_part, so six squarings give it.
        odd_part_correction_ = two_to_odd_part_;
        for (int round = 0; round < 6; ++round) {
            modulus_.square(odd_part_correction_.data(), odd_part_correction_.data());
        }

        // The shared loop raises to (n - 1) / 2^tail_rounds_, so its factor
        // is 2^(-64 * that exponent) and the value that removes it is
        // 2^odd_part squared shared_shift_ times and then six more.
        Words two_to_shared = two_to_odd_part_;
        for (std::size_t round = 0; round < shared_shift_; ++round) {
            modulus_.square(two_to_shared.data(), two_to_shared.data());
        }
        Words correction = two_to_shared;
        for (int round = 0; round < 6; ++round) {
            modulus_.square(correction.data(), correction.data());
        }

        // ### Choose The Arithmetic For The Bases ###
        // The IFMA constants are prepared only here, after base 2 has passed,
        // so the many candidates of a search that fail base 2 never pay for
        // them. Every thread shares them read-only.
        static_assert(bounded_base_limit_for_bit_length(maximum_ifma_bits) < (std::uint64_t{1} << 51),
                      "the IFMA kernels need every base below 2^51");
        const BaseKernel kernel = choose_base_kernel(bit_length_of_words(modulus_.modulus(), modulus_.size()));
        group_size_ = lanes_of(kernel);
        if (kernel == BaseKernel::ifma) {
            ifma_modulus_.emplace(modulus_);
            ifma_correction_ = IfmaModulus::correction_for_bases(modulus_, two_to_shared);
        }

        OddPrimeGenerator generator(3, bound);
        std::vector<std::uint64_t> bases;
        bool first_chunk = true;
        while (generator.next(bases, chunk_size)) {
            if (!passes_chunk(bases, correction, first_chunk, thread_count)) {
                return false;
            }
            first_chunk = false;
        }
        return true;
    }

private:
    static_assert(bounded_base_chunk_size % lanes_of(BaseKernel::scalar) == 0 &&
                      bounded_base_chunk_size % lanes_of(BaseKernel::ifma) == 0,
                  "a chunk must hold a whole number of groups for every kernel");

    /// Tests one chunk of bases, as passes_odd_prime_bases describes. When
    /// first_chunk is true, its first group runs on the calling thread before
    /// any other thread starts, and with the IFMA kernels it is also run with
    /// the scalar arithmetic as a check.
    bool passes_chunk(const std::vector<std::uint64_t>& bases, const Words& correction, bool first_chunk,
                      unsigned thread_count) {
        const std::size_t group_count = (bases.size() + group_size_ - 1) / group_size_;
        std::size_t next_group = 0;
        std::size_t end_group = first_chunk ? std::min<std::size_t>(1, group_count) : 0;
        const auto next_serial_group = [&next_group, &end_group]() noexcept {
            return next_group < end_group ? next_group++ : end_group;
        };

        // ### First Group On The Calling Thread ###
        if (end_group > 0 &&
            !passes_groups(modulus_, bases, correction, end_group, next_serial_group, ifma_modulus_.has_value())) {
            return false;
        }

        // ### Remaining Groups ###
#if defined(PRIME_CAPACITOR_THREADS)
        // A thread for which no group is left would do nothing, so the count
        // never exceeds the number of remaining groups.
        const std::size_t useful_threads = std::min<std::size_t>(thread_count, group_count - end_group);
        if (useful_threads > 1) {
            return passes_groups_on_threads(bases, correction, end_group, group_count,
                                            static_cast<unsigned>(useful_threads - 1));
        }
#else
        static_cast<void>(thread_count); // Without thread support every group runs on the calling thread.
#endif
        end_group = group_count;
        return passes_groups(modulus_, bases, correction, group_count, next_serial_group);
    }

    bool exponent_bit(std::size_t bit) const noexcept { return ((odd_part_[bit / 64] >> (bit % 64)) & 1u) != 0; }

    bool shared_exponent_bit(std::size_t bit) const noexcept {
        return ((shared_exponent_[bit / 64] >> (bit % 64)) & 1u) != 0;
    }

    /// Tests groups of bases, using modulus for the scalar arithmetic.
    /// next_group() returns the index of the next group to test, or a value
    /// of at least group_count when no group is left. Returns false as soon as
    /// a base fails, and true when no group is left and every base tested
    /// passed. With compare_with_scalar, each group that the IFMA kernels ran
    /// is run again with the scalar arithmetic, and a difference throws
    /// InternalError.
    ///
    /// Group g holds the bases at indexes g * group_size_ to
    /// (g + 1) * group_size_ - 1. The powers of its bases share one loop over
    /// the exponent bits, so they run side by side. Several threads can run
    /// this at once when each has its own modulus. They share the IFMA
    /// constants, which are read-only, and each makes its own workspace.
    template <typename NextGroup>
    bool passes_groups(const BigMontgomery& modulus, const std::vector<std::uint64_t>& bases, const Words& correction,
                       std::size_t group_count, NextGroup&& next_group, bool compare_with_scalar = false) const {
        // One word more than n, because the IFMA results are below 2n.
        std::vector<Words> values(group_size_, Words(modulus.size() + 1));
        std::vector<Word*> lanes(group_size_);
        for (std::size_t lane = 0; lane < group_size_; ++lane) {
            lanes[lane] = values[lane].data();
        }
        std::vector<Word> group_bases(group_size_);
        std::optional<IfmaWorkspace> workspace;
        if (ifma_modulus_) {
            workspace.emplace(*ifma_modulus_);
        }
        for (std::size_t group = next_group(); group < group_count; group = next_group()) {
            const std::size_t first = group * group_size_;
            // A short last group repeats its last base, which changes nothing.
            for (std::size_t lane = 0; lane < group_size_; ++lane) {
                group_bases[lane] = bases[std::min(first + lane, bases.size() - 1)];
            }
            if (ifma_modulus_) {
                ifma_modulus_->power_of_small_bases(group_bases.data(), shared_exponent_.data(),
                                                    shared_exponent_bits_, ifma_correction_.data(), lanes.data(),
                                                    *workspace);
                // The comparisons in finishes need values below n.
                for (Word* lane : lanes) {
                    modulus.finish(lane, lane);
                }
                if (compare_with_scalar) {
                    check_with_scalar_arithmetic(modulus, group_bases, correction, values);
                }
            } else {
                scalar_powers(modulus, group_bases, correction, lanes);
            }
            for (std::size_t lane = 0; lane < group_size_; ++lane) {
                if (!finishes_shared(modulus, values[lane], group_bases[lane])) {
                    return false;
                }
            }
        }
        return true;
    }

    /// lanes[l] = group_bases[l]^odd_part in Montgomery form, below n, for
    /// each lane of a group, with the scalar arithmetic.
    ///
    /// The squarings of four bases share one loop, as square_lanes allows, so
    /// a group of eight runs as two sets of four. Each multiplication by a
    /// base divides by 2^64, and the multiplication by correction at the end
    /// removes those factors, as passes_odd_prime_bases explains.
    void scalar_powers(const BigMontgomery& modulus, const std::vector<Word>& group_bases, const Words& correction,
                       const std::vector<Word*>& lanes) const {
        constexpr std::size_t width = BigMontgomery::maximum_lanes;
        for (std::size_t first = 0; first < group_size_; first += width) {
            Word* const* set = lanes.data() + first;
            for (std::size_t lane = 0; lane < width; ++lane) {
                std::copy(modulus.one().begin(), modulus.one().end(), set[lane]);
            }
            for (std::size_t bit = shared_exponent_bits_; bit-- > 0;) {
                modulus.square_lanes<width>(set);
                if (shared_exponent_bit(bit)) {
                    for (std::size_t lane = 0; lane < width; ++lane) {
                        modulus.multiply_small(set[lane], group_bases[first + lane]);
                    }
                }
            }
            for (std::size_t lane = 0; lane < width; ++lane) {
                modulus.multiply(set[lane], correction.data(), set[lane]);
            }
        }
    }

    /// Runs one group again with the scalar arithmetic and throws
    /// InternalError when any base gets a different power from the one in
    /// ifma_values.
    ///
    /// Both kinds of arithmetic give the fully reduced Montgomery form of
    /// base^odd_part, so they must agree word for word. The first group of
    /// every number is checked this way, so a defect that affects every base,
    /// such as a lane that uses the wrong base, stops the test with an error
    /// instead of letting a composite number pass. Such a defect could come
    /// from the IFMA kernels, the compiler, or the processor. The check costs
    /// one group of bases with the scalar arithmetic, which is a small part
    /// of the test of a prime.
    void check_with_scalar_arithmetic(const BigMontgomery& modulus, const std::vector<Word>& group_bases,
                                      const Words& correction, const std::vector<Words>& ifma_values) const {
        const std::size_t k = modulus.size();
        std::vector<Words> expected(group_size_, Words(k + 1));
        std::vector<Word*> expected_lanes(group_size_);
        for (std::size_t lane = 0; lane < group_size_; ++lane) {
            expected_lanes[lane] = expected[lane].data();
        }
        scalar_powers(modulus, group_bases, correction, expected_lanes);
        for (std::size_t lane = 0; lane < group_size_; ++lane) {
            if (compare_words(expected[lane].data(), ifma_values[lane].data(), k) != 0) {
                throw InternalError("Prime Capacitor's AVX-512 IFMA arithmetic and its scalar arithmetic gave "
                                    "different results for the same Miller-Rabin base. This is a defect in the "
                                    "library. Please report it. To keep working, build the library with "
                                    "PRIME_CAPACITOR_NO_IFMA defined.");
            }
        }
    }

#if defined(PRIME_CAPACITOR_THREADS)
    /// Joins every thread in a list when it goes out of scope, after asking
    /// them to stop, so that no thread outlives the values it reads, even when
    /// an exception leaves the function that started them.
    class ThreadJoiner {
    public:
        ThreadJoiner(std::vector<std::thread>& threads, std::atomic<bool>& stop) noexcept
            : threads_(threads), stop_(stop) {}
        ThreadJoiner(const ThreadJoiner&) = delete;
        ThreadJoiner& operator=(const ThreadJoiner&) = delete;
        ~ThreadJoiner() { join_all(); }

        void join_all() noexcept {
            stop_.store(true, std::memory_order_relaxed);
            for (std::thread& thread : threads_) {
                if (thread.joinable()) {
                    thread.join();
                }
            }
        }

    private:
        std::vector<std::thread>& threads_;
        std::atomic<bool>& stop_;
    };

    /// Tests the groups first_group to group_count - 1 on the calling thread
    /// and up to helper_count extra threads. Returns false when any base
    /// fails.
    ///
    /// Each thread takes the next untested group from a shared counter, so a
    /// thread that finishes early takes more groups. A thread that finds a
    /// failing base sets a stop flag, and every thread checks it before each
    /// group. Each thread uses its own copy of the Montgomery constants,
    /// because their working memory must not be shared. An exception in any
    /// thread stops the others and is thrown again here once every thread
    /// has been joined.
    bool passes_groups_on_threads(const std::vector<std::uint64_t>& bases, const Words& correction,
                                  std::size_t first_group, std::size_t group_count, unsigned helper_count) const {
        // The copies are made before any thread starts, because the calling
        // thread later writes to the working memory of modulus_.
        const std::vector<BigMontgomery> helper_moduli(helper_count, modulus_);
        std::vector<std::exception_ptr> errors(std::size_t{helper_count} + 1);
        std::atomic<std::size_t> shared_next_group{first_group};
        std::atomic<bool> stop{false};
        std::atomic<bool> base_failed{false};

        // The flags only signal; the results are read after the joins, which
        // order every write before the read, so relaxed operations suffice.
        const auto next_shared_group = [&stop, &shared_next_group, group_count]() noexcept {
            if (stop.load(std::memory_order_relaxed)) {
                return group_count;
            }
            return shared_next_group.fetch_add(1, std::memory_order_relaxed);
        };
        const auto work = [&](const BigMontgomery& modulus, std::exception_ptr& error) noexcept {
            try {
                if (!passes_groups(modulus, bases, correction, group_count, next_shared_group)) {
                    base_failed.store(true, std::memory_order_relaxed);
                    stop.store(true, std::memory_order_relaxed);
                }
            } catch (...) {
                error = std::current_exception();
                stop.store(true, std::memory_order_relaxed);
            }
        };

        // ### Start The Extra Threads ###
        std::vector<std::thread> threads;
        threads.reserve(helper_count);
        ThreadJoiner joiner(threads, stop);
        for (unsigned helper = 0; helper < helper_count; ++helper) {
            try {
                threads.emplace_back(work, std::cref(helper_moduli[helper]), std::ref(errors[helper + 1]));
            } catch (const std::system_error&) {
                // The system has no more threads to give. The threads that did
                // start, and the calling thread, test every remaining group.
                break;
            }
        }

        // ### Test On The Calling Thread And Collect The Results ###
        work(modulus_, errors[0]);
        joiner.join_all();
        for (const std::exception_ptr& error : errors) {
            if (error) {
                std::rethrow_exception(error);
            }
        }
        return !base_failed.load(std::memory_order_relaxed);
    }
#endif

    /// The end of a Miller-Rabin test, once value holds base^odd_part in
    /// Montgomery form, using modulus for the arithmetic. The value is changed.
    /// The tail for a value that the shared loop raised to
    /// (n - 1) / 2^tail_rounds_, which is the element of the Miller-Rabin
    /// sequence at index shared_shift_ rather than at index 0.
    ///
    /// A value of -1 passes, as it would at any index below twos_. A value of
    /// anything but 1 means no earlier element was -1 and the first was not
    /// 1, because either of those would have made this one 1, so the
    /// remaining squarings decide it exactly as before. A value of 1 says
    /// only that some earlier element was a square root of 1, without saying
    /// which, so that base is raised again over the odd part alone. For a
    /// prime n that happens for about one base in 2^tail_rounds_.
    bool finishes_shared(const BigMontgomery& modulus, Words& value, std::uint64_t base) const {
        const std::size_t k = modulus.size();
        if (compare_words(value.data(), modulus.minus_one().data(), k) == 0) {
            return true;
        }
        if (compare_words(value.data(), modulus.one().data(), k) == 0) {
            return shared_shift_ == 0 ? true : repeats_over_odd_part(modulus, base);
        }
        for (unsigned round = 1; round < tail_rounds_; ++round) {
            modulus.square(value.data(), value.data());
            if (compare_words(value.data(), modulus.minus_one().data(), k) == 0) {
                return true;
            }
            // Once the value is 1, every later square is 1, so -1 never comes.
            if (compare_words(value.data(), modulus.one().data(), k) == 0) {
                return false;
            }
        }
        return false;
    }

    /// Raises one base over the odd part alone and runs the ordinary tail,
    /// for the rare value that the shared tail cannot judge.
    bool repeats_over_odd_part(const BigMontgomery& modulus, std::uint64_t base) const {
        Words value = modulus.one();
        for (std::size_t bit = odd_part_bits_; bit-- > 0;) {
            modulus.square(value.data(), value.data());
            if (exponent_bit(bit)) {
                modulus.multiply_small(value.data(), base);
            }
        }
        modulus.multiply(value.data(), odd_part_correction_.data(), value.data());
        return finishes(modulus, value);
    }

    /// The ordinary end of a Miller-Rabin test, once value holds
    /// base^odd_part in Montgomery form. The value is changed.
    ///
    /// Each element of the sequence that the test squares again is neither 1
    /// nor -1, because both of those end the test. So whenever a square turns
    /// out to be 1, the value that was squared is a square root of 1 other
    /// than 1 and -1, and such a root splits n. When divisor is not null, that
    /// divisor is taken and written there; see take_divisor_from_root. A null
    /// divisor leaves the work and the memory of the test exactly as they are.
    bool finishes(const BigMontgomery& modulus, Words& value, Words* divisor = nullptr) const {
        const std::size_t k = modulus.size();
        if (compare_words(value.data(), modulus.one().data(), k) == 0 ||
            compare_words(value.data(), modulus.minus_one().data(), k) == 0) {
            return true;
        }
        // Without a sink each square is written over the value it came from.
        // With one it goes to a buffer instead, so that the value that was
        // squared is still there to be read when its square is 1.
        Words squared(divisor == nullptr ? 0 : k);
        Word* const result = divisor == nullptr ? value.data() : squared.data();
        for (unsigned round = 1; round < twos_; ++round) {
            modulus.square(value.data(), result);
            const bool reached_minus_one = compare_words(result, modulus.minus_one().data(), k) == 0;
            // Once the value is 1, every later square is 1, so -1 never comes.
            const bool reached_one = !reached_minus_one && compare_words(result, modulus.one().data(), k) == 0;
            if (reached_one && divisor != nullptr) {
                take_divisor_from_root(modulus, value.data(), *divisor);
            }
            if (divisor != nullptr) {
                std::copy(squared.begin(), squared.end(), value.begin());
            }
            if (reached_minus_one) {
                return true;
            }
            if (reached_one) {
                return false;
            }
        }
        if (divisor != nullptr) {
            // The loop stops one squaring short of base^(n - 1). That square
            // decides nothing, since the test has already failed, but when it
            // is 1 the value before it is again a square root of 1 that is
            // neither 1 nor -1. This is the case of a base that n is a Fermat
            // pseudoprime to without being a strong pseudoprime to it.
            modulus.square(value.data(), squared.data());
            if (compare_words(squared.data(), modulus.one().data(), k) == 0) {
                take_divisor_from_root(modulus, value.data(), *divisor);
            }
        }
        return false;
    }

    /// Writes to out the divisor of n that a square root of 1 exposes. root
    /// holds that root in Montgomery form: a residue whose square is 1 modulo
    /// n and which is neither 1 nor -1.
    ///
    /// For such a residue n divides (root - 1) * (root + 1) while dividing
    /// neither factor on its own, so gcd(root - 1, n) is above 1 and below n.
    /// The result is also divided into n before it is stored. A result that
    /// fails either check means the library computed something it should not
    /// have, so it stops the call rather than taking part in an answer.
    void take_divisor_from_root(const BigMontgomery& modulus, const Word* root, Words& out) const {
        const Words n(modulus.modulus(), modulus.modulus() + modulus.size());
        const Words plain_root = from_montgomery(modulus, root);
        Words divisor = gcd(subtract(plain_root, Words{1}), n);
        if (compare(divisor, Words{1}) == 0 || compare(divisor, n) == 0 ||
            !divide(n, divisor).remainder.empty()) {
            throw InternalError("Prime Capacitor computed a result that failed its own check. This is a defect "
                                "in the library. Please report it.");
        }
        out = std::move(divisor);
    }

    BigMontgomery modulus_;
    Words odd_part_;
    std::size_t odd_part_bits_ = 0;
    unsigned twos_ = 0;
    /// The exponent of the shared power, (n - 1) / 2^tail_rounds_, and the
    /// squarings left for each base afterwards.
    Words shared_exponent_;
    std::size_t shared_exponent_bits_ = 0;
    std::size_t shared_shift_ = 0;
    unsigned tail_rounds_ = 0;
    /// The correction for a power taken over odd_part_, which the rare repeat
    /// of a single base needs.
    Words odd_part_correction_;
    Words value_;           // The value of the test in progress, in Montgomery form.
    Words two_to_odd_part_; // 2^odd_part in Montgomery form, from the base-2 test.

    // The arithmetic for the bases after base 2, set by passes_odd_prime_bases
    // before any extra thread starts and only read afterwards.
    std::size_t group_size_ = lanes_of(BaseKernel::scalar); // The number of bases that run side by side.
    std::optional<IfmaModulus> ifma_modulus_;               // Set when the IFMA kernels run the bases.
    Words ifma_correction_;                                 // The correction for ifma_modulus_.
};

} // namespace

// Base 2 runs first because it rejects nearly every composite number.
bool passes_bounded_base_test(const std::vector<Word>& n, unsigned thread_count, std::size_t chunk_size) {
    if (chunk_size == 0) {
        throw std::invalid_argument("The chunk size of the bounded-base test is 0. Use a chunk size of 1 or more.");
    }
    MillerRabinSetup setup(n);
    if (!setup.passes_base_2()) {
        return false;
    }
    const std::uint64_t bound = bounded_base_limit_for_bit_length(bit_length_of_words(n.data(), n.size()));
    return setup.passes_odd_prime_bases(bound, thread_count, chunk_size);
}

bool passes_strong_test_to_base_2(const std::vector<Word>& n, std::vector<Word>* divisor) {
    if (divisor != nullptr) {
        divisor->clear();
    }
    MillerRabinSetup setup(n);
    return setup.passes_base_2(divisor);
}

/// Checks a thread count from a caller and returns the number of threads to
/// use, from 1 to maximum_thread_count.
unsigned threads_to_use(unsigned thread_count) {
    if (thread_count > maximum_thread_count) {
        throw std::invalid_argument("The thread count " + std::to_string(thread_count) +
                                    " is more than the library supports. Use a count from 1 to " +
                                    std::to_string(maximum_thread_count) +
                                    ", or 0 to use one thread for each processor.");
    }
#if defined(PRIME_CAPACITOR_THREADS)
    if (thread_count == all_processors) {
        // The system reports 0 when it cannot tell how many processors it has.
        const unsigned processors = std::thread::hardware_concurrency();
        return processors == 0 ? 1u : std::min(processors, maximum_thread_count);
    }
    return thread_count;
#else
    // Without thread support every test runs on the calling thread.
    return 1;
#endif
}

// ### Routing For Numbers Of 2^64 And Above ###

namespace {

static_assert(maximum_apr_cl_bits == 4096 && maximum_certificate_bits == 16384,
              "update the bit counts in the messages of throw_proof_not_found");

/// Standard mode proves numbers of at least this many bits, and at most
/// maximum_apr_cl_bits, with APR-CL instead of the bounded-base test, because
/// APR-CL was faster from this size on with and without the IFMA kernels. At
/// 512 bits the bounded-base test with the IFMA kernels was faster.
/// docs/benchmarks.md has the measured times.
constexpr std::size_t standard_apr_cl_minimum_bits = 768;

/// Standard mode for n of 2^64 and above, after trial division and the tests
/// for special forms: APR-CL for the sizes where it is faster, with the
/// bounded-base test when APR-CL answers unknown, and the bounded-base test
/// for every other size. n is odd.
bool passes_standard_test(const Words& n, unsigned thread_count) {
    const std::size_t bits = bit_length_of_words(n.data(), n.size());
    if (bits >= standard_apr_cl_minimum_bits && bits <= maximum_apr_cl_bits) {
        switch (prove_apr_cl(n, thread_count, nullptr)) {
        case ProofResult::prime:
            return true;
        case ProofResult::composite:
            return false;
        case ProofResult::unknown:
            break;
        }
    }
    return passes_bounded_base_test(n, thread_count);
}

[[noreturn]] void throw_proof_not_found(std::size_t bits) {
    const std::string size = "The number has " + std::to_string(bits) + " bits. ";
    if (bits <= maximum_apr_cl_bits) {
        throw ProofNotFoundError(size + "Strict mode could not prove whether it is prime: APR-CL and ECPP both "
                                        "ended without an answer. Use standard mode for this number.");
    }
    if (bits <= maximum_certificate_bits) {
        throw ProofNotFoundError(size + "Strict mode could not prove whether it is prime: ECPP ended without an "
                                        "answer, and APR-CL accepts at most 4,096 bits. Above about 3,000 bits "
                                        "this is the usual outcome. Use standard mode for this number.");
    }
    throw ProofNotFoundError(size + "Strict mode has no proof for numbers of more than 16,384 bits that are not "
                                    "Mersenne or Proth numbers, and the number passed the strong test to base 2. "
                                    "Use standard mode for this number.");
}

/// Decides a survivor of the sieve in a search: is_prime_strict in strict
/// mode, and the standard test without the special forms otherwise.
bool decide_candidate(const Words& candidate, Mode mode, unsigned thread_count, StrictRoutingHooks* hooks) {
    if (mode == Mode::strict) {
        return is_prime_strict(candidate, thread_count, hooks);
    }
    // Mersenne and Proth numbers have their own exact tests, which cost about
    // as much as one base of the bounded-base test. Almost no candidate of a
    // search has either form, and one that does is decided here instead of
    // going through every base.
    if (const std::optional<bool> special = decide_special_form(candidate)) {
        return *special;
    }
    return passes_standard_test(candidate, thread_count);
}

} // namespace

// The steps are ordered by cost, so the cheap ones decide most numbers before
// a proof starts. A step that returns unknown passes the number on.
bool is_prime_strict(const std::vector<Word>& n, unsigned thread_count, StrictRoutingHooks* hooks) {
    // ### Small Factors And Special Forms ###
    if ((n[0] & 1u) == 0 || has_small_factor(n.data(), n.size())) {
        return false;
    }
    if (const std::optional<bool> special = decide_special_form(n)) {
        return *special;
    }
    if (!passes_strong_test_to_base_2(n)) {
        return false;
    }
    const std::size_t bits = bit_length_of_words(n.data(), n.size());

    // ### APR-CL ###
    if (bits <= maximum_apr_cl_bits) {
        ProofResult answer = ProofResult::unknown;
        if (hooks != nullptr) {
            ++hooks->apr_cl_calls;
        }
        if (hooks == nullptr || !hooks->force_apr_cl_unknown) {
            answer = prove_apr_cl(n, thread_count, nullptr);
        }
        if (answer != ProofResult::unknown) {
            return answer == ProofResult::prime;
        }
    }

    // ### ECPP With A Checked Certificate ###
    // prove_prime_ecpp returns prime only after the library's checker has
    // accepted its certificate.
    if (bits <= maximum_certificate_bits) {
        ProofResult answer = ProofResult::unknown;
        if (hooks != nullptr) {
            ++hooks->ecpp_calls;
        }
        if (hooks == nullptr || !hooks->force_ecpp_unknown) {
            EcppOptions options;
            options.thread_count = thread_count;
            answer = prove_prime_ecpp(BigInteger::from_words(n), options).result;
        }
        if (answer != ProofResult::unknown) {
            return answer == ProofResult::prime;
        }
    }
    throw_proof_not_found(bits);
}

namespace {

// ### Searches ###

constexpr std::size_t maximum_words = maximum_big_integer_bits / 64;
static_assert(maximum_big_integer_bits == 131072,
              "update the bit count in throw_next_prime_too_large and check_input_size");
static_assert(bounded_base_limit_for_bit_length(maximum_big_integer_bits) < odd_prime_generator_limit,
              "the odd prime generator must reach the largest base of the bounded-base test");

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
    throw std::length_error("The next prime has more than 131,072 bits, which is more than the library supports. "
                            "Use a smaller number.");
}

/// Refuses an input with more bits than the primality functions accept. A
/// BigInteger can hold more, for arithmetic, but the bounded-base test needs
/// every prime base up to ln(n)^2, and the odd prime generator lists bases
/// only up to the bound for maximum_big_integer_bits.
void check_input_size(const BigInteger& n) {
    if (n.bit_length() > maximum_big_integer_bits) {
        throw std::length_error("The number has more than 131,072 bits, which is the largest size that the prime "
                                "tests and prime searches accept. Use a number of at most 131,072 bits.");
    }
}

/// Searches odd candidates first, first + 2, first + 4, ... (upward) or first,
/// first - 2, ... (downward) for the first prime. first must be odd and at
/// least 2^64. A downward search returns no value once the candidates fall
/// below 2^64.
///
/// Each range of candidates is sieved with the odd primes below 4,096. Each
/// survivor is decided by decide_candidate in the mode of the search, on
/// thread_count threads. A candidate is skipped only when it is proven
/// composite, so no prime is skipped. In strict mode a candidate that no
/// proof decides throws ProofNotFoundError, which ends the search, because
/// skipping it could skip the answer.
std::optional<Words> search_for_prime(Words first, bool upward, Mode mode, unsigned thread_count,
                                      StrictRoutingHooks* hooks) {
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
            if (decide_candidate(candidate, mode, thread_count, hooks)) {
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

bool is_prime(const BigInteger& n, Mode mode, unsigned thread_count) {
    const unsigned threads = detail::threads_to_use(thread_count);
    detail::check_input_size(n);
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        return is_prime(*small, mode);
    }
    const detail::Words& words = detail::words_of(n);
    if ((words[0] & 1u) == 0 || detail::has_small_factor(words.data(), words.size())) {
        return false;
    }
    if (mode == Mode::strict) {
        return detail::is_prime_strict(words, threads, nullptr);
    }
    // Mersenne and Proth numbers have their own exact tests, which cost about
    // as much as one base of the bounded-base test. A number of neither form
    // gets no answer from them.
    if (const std::optional<bool> special = detail::decide_special_form(words)) {
        return *special;
    }
    return detail::passes_standard_test(words, threads);
}

bool is_prime(const BigInteger& n, Mode mode) {
    return is_prime(n, mode, 1);
}

bool is_prime(const BigInteger& n) {
    return is_prime(n, Mode::standard, 1);
}

bool is_prime_bounded_base(const BigInteger& n, unsigned thread_count) {
    const unsigned threads = detail::threads_to_use(thread_count);
    detail::check_input_size(n);
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        return is_prime_bounded_base(*small);
    }
    const detail::Words& words = detail::words_of(n);
    if ((words[0] & 1u) == 0) {
        return false;
    }
    return detail::passes_bounded_base_test(words, threads);
}

bool is_prime_bounded_base(const BigInteger& n) {
    return is_prime_bounded_base(n, 1);
}

namespace detail {

BigInteger next_prime_routed(const BigInteger& n, Mode mode, unsigned thread_count, StrictRoutingHooks* hooks) {
    const unsigned threads = threads_to_use(thread_count);
    check_input_size(n);
    Words first;
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        if (const std::optional<std::uint64_t> found = prime_capacitor::next_prime(*small, mode)) {
            return BigInteger(*found);
        }
        // No prime lies between the largest 64-bit prime and 2^64, so the
        // search continues at 2^64 + 1, the first odd number above 2^64.
        first = {1, 1};
    } else {
        first = n.plus(1).words();
        if ((first[0] & 1u) == 0) {
            first = add_small(first, 1);
        }
    }
    const std::optional<Words> found = search_for_prime(std::move(first), true, mode, threads, hooks);
    if (!found) {
        throw InternalError("Prime Capacitor finished a search for the next prime without a result. "
                            "This is a defect in the library. Please report it.");
    }
    return BigInteger::from_words(*found);
}

std::optional<BigInteger> previous_prime_routed(const BigInteger& n, Mode mode, unsigned thread_count,
                                                StrictRoutingHooks* hooks) {
    const unsigned threads = threads_to_use(thread_count);
    check_input_size(n);
    if (const std::optional<std::uint64_t> small = n.to_uint64()) {
        const std::optional<std::uint64_t> found = prime_capacitor::previous_prime(*small, mode);
        return found ? std::optional<BigInteger>(BigInteger(*found)) : std::nullopt;
    }
    Words first = n.minus(1).words();
    if ((first[0] & 1u) == 0) {
        first = subtract_small(first, 1);
    }
    if (first.size() >= 2) {
        if (const std::optional<Words> found = search_for_prime(std::move(first), false, mode, threads, hooks)) {
            return BigInteger::from_words(*found);
        }
    }
    // No prime lies between 2^64 and n, so the answer is the largest prime
    // below 2^64. 2^64 - 1 is composite, so it is the previous prime of 2^64 - 1.
    return BigInteger(*prime_capacitor::previous_prime(UINT64_MAX, mode));
}

} // namespace detail

BigInteger next_prime(const BigInteger& n, Mode mode, unsigned thread_count) {
    return detail::next_prime_routed(n, mode, thread_count, nullptr);
}

BigInteger next_prime(const BigInteger& n, Mode mode) {
    return next_prime(n, mode, 1);
}

BigInteger next_prime(const BigInteger& n) {
    return next_prime(n, Mode::standard, 1);
}

std::optional<BigInteger> previous_prime(const BigInteger& n, Mode mode, unsigned thread_count) {
    return detail::previous_prime_routed(n, mode, thread_count, nullptr);
}

std::optional<BigInteger> previous_prime(const BigInteger& n, Mode mode) {
    return previous_prime(n, mode, 1);
}

std::optional<BigInteger> previous_prime(const BigInteger& n) {
    return previous_prime(n, Mode::standard, 1);
}

} // namespace prime_capacitor
