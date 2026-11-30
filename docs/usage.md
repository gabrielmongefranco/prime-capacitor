<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Usage of the C++ library

[Back to project README](../README.md)

This page shows how to build the library and call it from C++ and from C. It
covers the three operations, strict mode, large numbers, the use of several
threads for large numbers, prime counts, the larger prime table, and the errors
you can get. It is for developers who want to use the library in
their own program.

### Requirements

- A C++17 compiler. The library is tested with GCC 13 and Clang 18 on Linux.
  The continuous integration workflow also builds with the Microsoft compiler
  and on macOS.
- [CMake](https://cmake.org/) 3.16 or later.
- Nothing else. The library has no dependencies. A build with threads uses
  the thread library that comes with the compiler.

### Build and test

Run these commands from the repository folder.

1. Configure an optimized build.

   ```sh
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   ```

2. Build the library, the tests, the benchmark, and the verification tool.

   ```sh
   cmake --build build --parallel
   ```

3. Run the tests.

   ```sh
   ctest --test-dir build --output-on-failure
   ```

The tests run their quick tier by default, which takes about 13 seconds in an
optimized build on a computer with 4 cores. To run the long tier, which adds
the large sweeps, configure with `-DPRIME_CAPACITOR_LONG_TESTS=ON`. The
[verification page](verification.md#quick-and-long-tiers) describes both tiers.

The library file is `build/libprime-capacitor.a` on Linux and macOS. To build a
shared library instead, add `-DBUILD_SHARED_LIBS=ON` to the first command.

### Build options

| Option | Default | Effect |
|---|---|---|
| `PRIME_CAPACITOR_BUILD_TESTS` | `ON` | Builds the test programs. |
| `PRIME_CAPACITOR_BUILD_BENCHMARKS` | `ON` | Builds the benchmark program. |
| `PRIME_CAPACITOR_BUILD_TOOLS` | `ON` | Builds the full verification tool. |
| `PRIME_CAPACITOR_LONG_TESTS` | `OFF` | Makes the tests that have a long tier run it, and adds a longer run of the verification tool. The long tier does every quick check and adds the large sweeps. |
| `PRIME_CAPACITOR_BUILD_FUZZERS` | `OFF` | Builds the fuzz target. It needs Clang. |
| `PRIME_CAPACITOR_SANITIZERS` | empty | Builds with the listed sanitizers, such as `address,undefined`. GCC and Clang only. |
| `PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY` | `OFF` | Uses the portable 128-bit multiplication on every compiler, and leaves out the MULX, ADCX, and ADOX loop and the AVX-512 IFMA code described below, so you can test the code that a compiler without a 128-bit type would run. |
| `PRIME_CAPACITOR_WARNINGS_AS_ERRORS` | `OFF` | Stops the build on any compiler warning. |
| `PRIME_CAPACITOR_ENABLE_THREADS` | `ON` when CMake finds a thread library | Lets the tests for large numbers use several threads when you ask for them. A program that links the static library then needs the thread library too, as the section on the C interface explains. With `OFF`, the library does not use threads, and a thread count above 1 runs on the calling thread. |

The first three options default to `OFF` when another CMake project includes
this one.

On x86-64 with GCC or Clang, and 64-bit pointers, the large-number arithmetic
has two faster paths. The library checks when it runs whether the processor
can use each one, so the same build works on any x86-64 processor.

- **MULX, ADCX, and ADOX.** A multiply loop in inline assembly that uses these
  instructions, on processors with the BMI2 and ADX features. Otherwise the
  library uses the portable loop. Each instruction of the loop is written in
  both AT&T and Intel assembly syntax, so the loop builds with `-masm=intel` as
  well, however the flag is set.
- **AVX-512 IFMA.** Code that tests 8 Miller-Rabin bases at once in 512-bit
  registers, on processors with AVX-512F, AVX-512 IFMA, and AVX-512VL, when the
  operating system saves those registers. It proves large primes about 5 times
  as fast. It is used for the bases after base 2 on numbers of up to 53,194
  bits. Base 2, the tests for Mersenne and Proth numbers, and numbers below
  2^64 do not use it. The [architecture page](architecture.md#arithmetic-with-avx-512-ifma)
  explains the details.

To leave a path out, define its macro when you build the library. The
Microsoft compiler builds neither path, so these macros matter only with GCC
and Clang.

| Macro | Effect |
|---|---|
| `PRIME_CAPACITOR_NO_ADX` | Leaves out the MULX, ADCX, and ADOX loop. On a processor with IFMA, the bases after base 2 still use the IFMA code. |
| `PRIME_CAPACITOR_NO_IFMA` | Leaves out the AVX-512 IFMA code. The bases then run on the MULX, ADCX, and ADOX loop, or on the portable loop. |

For example, this build runs the portable large-number loops for every base:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-DPRIME_CAPACITOR_NO_ADX -DPRIME_CAPACITOR_NO_IFMA"
```

### Use from another CMake project

Put the repository in a folder of your project, such as
`external/prime-capacitor`, and add two lines to your `CMakeLists.txt`. The
target name `my-program` is an example.

```cmake
add_subdirectory(external/prime-capacitor)
target_link_libraries(my-program PRIVATE PrimeCapacitor::prime-capacitor)
```

### The three operations in C++

Include one header. Everything is in the `prime_capacitor` namespace.

```cpp
#include <cstdint>
#include <iostream>
#include <optional>

#include <prime-capacitor/prime-capacitor.hpp>

int main() {
    std::cout << prime_capacitor::is_prime(97) << '\n';  // Prints 1

    // The searches are strict, so the next prime after 7 is 11.
    std::optional<std::uint64_t> next = prime_capacitor::next_prime(7);
    std::cout << *next << '\n';  // Prints 11

    std::optional<std::uint64_t> previous = prime_capacitor::previous_prime(7);
    std::cout << *previous << '\n';  // Prints 5

    // There is no prime below 2, so the result is empty.
    std::cout << prime_capacitor::previous_prime(2).has_value() << '\n';  // Prints 0
}
```

| Function | Result | No result |
|---|---|---|
| `is_prime(n)` | `true` when n is prime | Never. 0 and 1 are not prime. |
| `next_prime(n)` | The smallest prime greater than n | When n is 18,446,744,073,709,551,557 or more. That is the largest 64-bit prime, and the next prime does not fit in 64 bits. |
| `previous_prime(n)` | The largest prime less than n | When n is 2 or less. |

Every answer is exact. The library never returns "probably prime".

### Strict mode

In standard mode, inputs of 1,048,590 and above use the fixed-base test. In
strict mode they use the bounded-base test, which rests on different evidence.
For a 64-bit input it tries up to 297 prime bases, every prime up to 1,967.
The [architecture page](architecture.md) explains both tests. Strict mode gives
the same answers and is much slower for prime inputs.

```cpp
using prime_capacitor::Mode;

bool answer = prime_capacitor::is_prime(18446744073709551557u, Mode::strict);
auto next = prime_capacitor::next_prime(1000000000000u, Mode::strict);
```

Two more functions run one test directly and never use a prime table:
`is_prime_fixed_base(n)` and `is_prime_bounded_base(n)`. They exist for testing
and for comparing the two tests.

### Large numbers

The `BigInteger` class holds a non-negative integer of up to 131,072 bits, which
is up to 39,457 decimal digits. The three operations accept it.

```cpp
using prime_capacitor::BigInteger;

// 2^127 - 1, a known prime.
BigInteger value = BigInteger::from_decimal("170141183460469231731687303715884105727");
bool answer = prime_capacitor::is_prime(value);                    // true

BigInteger next = prime_capacitor::next_prime(BigInteger::power_of_two(128));
std::string text = next.to_decimal();  // "340282366920938463463374607431768211507"

std::optional<BigInteger> previous = prime_capacitor::previous_prime(value);
```

- `BigInteger::from_decimal` reads digits 0 to 9 only, with no sign, spaces, or
  separators. Other text throws `prime_capacitor::InvalidNumberError`.
- `from_decimal` accepts at most 1,024 bits unless you pass a different maximum
  as its second argument, up to 131,072. A larger number throws
  `std::length_error`. Writing the text of a 131,072-bit number took 0.03
  seconds, and reading it took 0.003 seconds.
- `power_of_two`, `plus`, and `minus` build inputs such as 2^100 + 7.
- Numbers below 2^64 give the same answers as the 64-bit functions, and strict
  mode works the same way for them.
- "Is prime" checks numbers of 2^64 and above for two special forms first, as
  the next section describes. Every other number of 2^64 and above uses the
  bounded-base test, because the fixed-base test is proven only below 2^64.
  Standard and strict mode give the same result there.

#### Mersenne and Proth numbers

"Is prime" has a fast exact test for two kinds of numbers. Each test costs
about as much as one base of the bounded-base test, so these are the practical
way to prove that a number of more than about 4,096 bits is prime.

| Form | Example | Test |
|---|---|---|
| Mersenne number 2^p - 1 | 2^521 - 1 | If p is not prime, the number is composite. Otherwise the Lucas-Lehmer test decides. |
| Proth number k * 2^m + 1, with k odd and k < 2^m | 3 * 2^534 + 1, and the Fermat numbers 2^(2^j) + 1 | Proth's theorem with one base a for which the Jacobi symbol (a / n) is -1 |

```cpp
// 2^44497 - 1 has 13,395 digits. Reading it with from_decimal would need a
// maximum of at least 44,497 bits, but power_of_two needs none.
BigInteger m44497 = BigInteger::power_of_two(44497).minus(1);
bool answer = prime_capacitor::is_prime(m44497);  // true, in about 4.7 seconds
```

- The tests check the form of the number themselves. A number of any other form
  goes to the bounded-base test, so the answer is always exact.
- None of these proofs depends on an unproven hypothesis.
- The Proth test looks for its base among the primes up to the base limit of
  the bounded-base test, and below 2^32. A perfect square is rejected before
  the search. For any other Proth number, the 2026 proof of the generalized
  Riemann hypothesis means that the search finds a base, or a prime factor,
  whenever the base limit is below 2^32, which holds up to 94,548 bits. Above
  that size the 2^32 cap could end the search without a base, and the number
  then goes to the bounded-base test, so the answer is still exact.
- The next prime and previous prime searches and `is_prime_bounded_base` use
  the bounded-base test only, in C++ and in C.
- The special-form tests run on the calling thread, whatever thread count you
  pass.

These times come from one core of a shared cloud computer with an Intel Xeon
processor and GCC 13.3, measured on 2026-11-29:

| Number | Size | Is prime |
|---|---|---|
| 2^9941 - 1 | 9,941 bits | 0.05 s |
| 2^19937 - 1 | 19,937 bits | 0.42 s |
| 2^44497 - 1 | 44,497 bits | 4.7 s |
| 2^86243 - 1 | 86,243 bits | 34 s |
| 3 * 2^3189 + 1 | 3,191 bits | 5 ms |
| 2^8192 + 1 (composite) | 8,193 bits | 0.08 s |
| 2^16384 + 1 (composite) | 16,385 bits | 0.68 s |
| 3 * 2^32766 + 1 (composite) | 32,768 bits | 5.4 s |

#### Time by size

A composite number is usually rejected after one test, in well under a
millisecond. A prime takes much longer, because every prime base up to
`ln(n)^2` must be tried. The next and previous prime cost about the same as
one prime, because the search ends with one. These times come from one core of a shared
cloud computer with an Intel Xeon processor and GCC 13.3, measured on 2026-11-29.
That processor has the AVX-512 IFMA instructions, which the library uses when
they are present. Without them, primes of 128 bits and more take 5 to 6.4
times as long, as the [benchmarks page](benchmarks.md#effect-of-ifma) shows.

| Size of the number | Is prime, prime input | Is prime, composite input | Next prime |
|---|---|---|---|
| 128 bits | 0.53 ms | under 0.1 ms | 0.57 ms |
| 256 bits | 5.8 ms | under 0.1 ms | 5.8 ms |
| 384 bits | 35 ms | under 0.1 ms | 31 ms |
| 512 bits | 98 ms | under 0.1 ms | 100 ms |
| 768 bits | 0.58 s | under 0.1 ms | 0.49 s |
| 1,024 bits | 2.0 s | under 0.1 ms | 1.8 s |
| 2,048 bits | 44 s | 0.19 ms | 42 s |

Doubling the size of a prime makes it take 11 to 22 times as long, and the
factor grows with the size. A 4,096-bit prime was not measured. By the same
growth it would take about a quarter of an hour on one core, and more than an
hour without IFMA. The bounded-base test stays exact
at every size up to 131,072 bits, because it makes its list of bases in chunks
with 64-bit values. Above about 4,096 bits a prime takes from many minutes to
many hours, so the
tests for Mersenne and Proth numbers are the practical way to prove a prime
that large. Even a composite number can take minutes near 131,072 bits:
2^131071 + 3, which has no prime factor below 1,000, took 5.9 minutes to reject
on one core. That is the reason for the default maximum. If your program reads
numbers from untrusted users, keep the maximum as small as your purpose allows.

### Prime counts and the n-th prime

Three more functions count primes and find a prime by its position.

```cpp
std::uint64_t below_100 = prime_capacitor::count_primes(100);                // 25
std::uint64_t in_range = prime_capacitor::count_primes_between(90, 110);    // 5: 97, 101, 103, 107, 109
std::uint64_t hundredth = prime_capacitor::nth_prime(100);                   // 541
```

| Function | Result | Largest input |
|---|---|---|
| `count_primes(x)` | The number of primes less than or equal to x | 10^14 |
| `count_primes_between(low, high)` | The number of primes from low to high, both included | Any 64-bit range |
| `nth_prime(n)` | The n-th prime, where the 1st prime is 2 | 3,204,941,750,802, the number of primes up to 10^14 |

- An input above its largest value throws `std::length_error`. `nth_prime(0)`
  and a `low` above `high` throw `std::invalid_argument`.
- The time grows with the input. These times come from one core of a shared
  cloud computer with an Intel Xeon processor and GCC 13.3, measured on
  2026-11-29. The memory column is computed from the size of the working
  arrays, except for the last row, which was measured.

| Call | Time | Memory |
|---|---|---|
| `count_primes(10^12)` | 0.59 s | 12 MB |
| `count_primes(10^13)` | 2.8 s | 38 MB |
| `count_primes(10^14)` | 22 s | 120 MB |
| `nth_prime(10^11)` | 1.2 s | under 40 MB |
| `nth_prime(10^12)` | 7.1 s | under 120 MB |
| `count_primes_between` over 10^9 numbers near 10^12 | 1.7 s | under 10 MB |
| `count_primes_between` over 10^9 numbers just below 2^64 | 15 s | about 400 MB |

`count_primes_between` needs every prime up to the square root of `high`. Just
below 2^64 that is about 200 million primes, which take about 4 seconds to
collect, so even a short range there costs about 4 seconds.

If a count comes from a user of your program, check it against a maximum of your
own first, because the time and memory grow with it.

### Factoring and helpers

The header `prime-capacitor/number-theory.hpp`, which `prime-capacitor.hpp`
includes, factors 64-bit integers and has exact helpers that work modulo a prime.

```cpp
#include <prime-capacitor/prime-capacitor.hpp>

// 360 = 2^3 * 3^2 * 5. Each entry is a prime and its exponent, in ascending order.
for (const prime_capacitor::PrimeFactor& f : prime_capacitor::factor(360)) {
    std::cout << f.prime << '^' << f.exponent << '\n';
}

// Factor every number in a range. Return false from the function to stop early.
prime_capacitor::factor_range(1000, 1010, [](std::uint64_t n, const auto& factors) {
    std::cout << n << " has " << factors.size() << " distinct prime factors\n";
    return true;
});
```

| Function | Result |
|---|---|
| `factor(n)` | The prime factors of n with their exponents. `factor(1)` is an empty list. |
| `factor_range(first, last, visit)` | Calls `visit(n, factors)` for each n from first to last, in order |
| `prime_power(n)` | The prime p and exponent e when n = p^e with e of at least 2, or no value |
| `smallest_nonresidue(p)` | The smallest number that is not a square modulo the odd prime p |
| `sqrt_mod_prime(a, p)` | The smaller x with x^2 = a (mod p), or no value |
| `kth_root_mod_prime(a, k, p)` | An x with x^k = a (mod p), or no value |
| `primitive_root(p)` | The smallest primitive root modulo the prime p |
| `two_squares(n)` | x and y with x^2 + y^2 = n and the largest x, or no value |
| `four_squares(n)` | a, b, c, d in descending order with a^2 + b^2 + c^2 + d^2 = n |
| `least_prime_in_progression(a, q)` | The least prime p with p = a (mod q), or no value when it is above 2^64 |
| `next_prime_in_progression(n, a, q)` | The smallest prime above n with p = a (mod q), or no value |
| `prime_count_bounds(x)` | Proven bounds `lower` and `upper` on the number of primes up to x |
| `nth_prime_bounds(n)` | Proven bounds `lower` and `upper` on the n-th prime |

- Every answer is exact. `factor` checks its answer by multiplying the factors
  back together and testing each one with "is prime". Each helper checks its answer
  against its definition before returning it.
- `factor(0)` and `factor_range` starting at 0 throw `std::invalid_argument`,
  because every prime divides 0. A helper whose modulus is not prime, a
  progression whose remainder shares a factor with its modulus, and a k of 0 also
  throw `std::invalid_argument`. `nth_prime_bounds` throws `std::length_error` for
  an n above the number of primes below 2^64.
- Most calls take a few microseconds. These times come from one core of the same
  computer as the prime counts above, measured on 2026-11-30.

| Call | Time per number |
|---|---|
| `factor`, numbers just above 10^12 | 1.6 microseconds |
| `factor_range`, numbers just above 10^12 | 0.36 microseconds |
| `factor` or `factor_range`, numbers just above 2^63 | 15 to 17 microseconds |
| `factor`, products of two primes near 2^32 | 0.5 milliseconds |
| `sqrt_mod_prime`, 64-bit primes | 1.4 microseconds |
| `primitive_root`, 64-bit primes | 16 microseconds |
| `four_squares`, random 64-bit numbers | 1.7 microseconds |
| `prime_count_bounds`, random 64-bit numbers | 2.5 microseconds |
| `nth_prime_bounds`, random positions | 0.26 milliseconds |

Products of two primes near 2^32 are the slowest input for `factor`, because the
rho method needs about as many steps as the square root of the smaller prime. Near
2^64, `factor_range` gains little over `factor`, because most of the time goes to
those same splits.

The bounds functions are exact below the built-in table limit. Above it, they use
Schoenfeld's limit on the error of li(x), which the 2026 proof made unconditional.
Near 10^18 the two bounds are about 3.3 * 10^9 apart. Use `count_primes` or
`nth_prime` when you need the exact answer and the input is within their limits.

The [implementation plan](implementation-plan.md) describes the design, and the
[research page](research-factoring.md) explains where these functions came from.

### Larger prime table

The built-in prime table covers inputs below 1,048,590. It is built in memory
the first time you call the library, which took about 0.14 milliseconds in
our measurements. If you
ask about many numbers in a wider range, create a larger table. Inputs below
its table limit are then answered by a lookup.

```cpp
prime_capacitor::PrimeTable table(1000000000);  // Every integer below 10^9

bool answer = table.is_prime(999999937);
auto next = table.next_prime(500000000);
auto previous = table.previous_prime(500000000);
```

- The table uses one byte for every 30 integers: about 33 MB for a limit of
  10^9 and 143 MB for 2^32.
- A table helps only when its limit is above 1,048,590. Below that, the
  built-in table already covers the same inputs.
- The limit is rounded up to a multiple of 30. `table.limit()` returns the value
  in use.
- Inputs at or above the limit are answered as if there were no larger table,
  so the answers never depend on the table.
- The largest limit is 2^40. A larger limit throws `std::length_error`. If the
  memory cannot be allocated, the constructor throws `std::bad_alloc`.
- A table can be moved but not copied.

The limit decides how much memory and time the table takes. If the limit comes
from a user of your program, check it against a maximum of your own first.

### The C interface

The C header declares the same operations with a `pc_` prefix. Searches return
a status and store the prime through a pointer.

```c
#include <inttypes.h>
#include <stdio.h>

#include <prime-capacitor/prime-capacitor.h>

int main(void) {
    uint64_t result = 0;

    printf("%d\n", pc_is_prime_u64(97)); /* Prints 1 */

    pc_status status = pc_next_prime_u64(7, &result);
    if (status == PC_OK) {
        printf("%" PRIu64 "\n", result); /* Prints 11 */
    } else {
        printf("%s\n", pc_status_message(status));
    }

    pc_table *table = NULL;
    status = pc_table_create(1000000000, &table);
    if (status == PC_OK) {
        printf("%d\n", pc_table_is_prime_u64(table, 999999937)); /* Prints 1 */
        pc_table_destroy(table);
    }
    return 0;
}
```

For large numbers, pass the digits with their length and the largest number of
bits you accept. The searches write a decimal result with a closing null
character into your buffer. A buffer of `PC_DECIMAL_BUFFER_SIZE` characters
always suffices.

```c
const char *digits = "170141183460469231731687303715884105727";
bool prime = false;
pc_status status = pc_is_prime_decimal(digits, strlen(digits), 256, &prime);

char next[PC_DECIMAL_BUFFER_SIZE];
status = pc_next_prime_decimal(digits, strlen(digits), 256, next, sizeof(next));
```

Link a C program with the C++ runtime as well, because the library is written
in C++. With GCC, link with `g++` or add `-lstdc++`.

A library built with threads, which is the default when CMake finds a thread
library, also needs that thread library when you link the installed static
library. With GCC or Clang, add `-pthread`, as in
`gcc my-program.c -lprime-capacitor -lstdc++ -pthread`. In CMake, call
`find_package(Threads REQUIRED)` and add `Threads::Threads` to
`target_link_libraries`. When you include the repository with
`add_subdirectory`, the `PrimeCapacitor::prime-capacitor` target adds the
thread library for you.

| Function | Purpose |
|---|---|
| `pc_is_prime_u64`, `pc_next_prime_u64`, `pc_prev_prime_u64` | The three operations in standard mode |
| `pc_is_prime_strict_u64`, `pc_next_prime_strict_u64`, `pc_prev_prime_strict_u64` | The three operations in strict mode |
| `pc_table_create`, `pc_table_destroy`, `pc_table_limit` | Create and free a larger prime table, and read its limit |
| `pc_table_is_prime_u64`, `pc_table_next_prime_u64`, `pc_table_prev_prime_u64` | The three operations with a larger table |
| `pc_is_prime_decimal`, `pc_next_prime_decimal`, `pc_prev_prime_decimal` | The three operations for large numbers given as decimal text |
| `pc_is_prime_decimal_threads`, `pc_next_prime_decimal_threads`, `pc_prev_prime_decimal_threads` | The same three operations with a thread count before the output argument |
| `pc_threads_supported` | Whether the library was built with thread support |
| `pc_count_primes_u64`, `pc_count_primes_between_u64`, `pc_nth_prime_u64` | Prime counts and the n-th prime |
| `pc_factor_u64`, `pc_factor_range_u64`, `pc_prime_power_u64` | Factoring, with results in `pc_prime_factor` entries |
| `pc_smallest_nonresidue_u64`, `pc_sqrt_mod_prime_u64`, `pc_kth_root_mod_prime_u64`, `pc_primitive_root_u64` | The helpers modulo a prime |
| `pc_two_squares_u64`, `pc_four_squares_u64` | Sums of two and four squares |
| `pc_least_prime_in_progression_u64`, `pc_next_prime_in_progression_u64` | Primes in a progression |
| `pc_prime_count_bounds_u64`, `pc_nth_prime_bounds_u64` | Proven bounds on prime counts and on the n-th prime |
| `pc_status_message` | A sentence that explains a status |
| `pc_version_string` | The version of the library that the program is linked with, as text |

### Status codes and errors

| Status | Meaning | Action |
|---|---|---|
| `PC_OK` | The call succeeded and the result was stored. | None. |
| `PC_NO_RESULT` | The answer does not exist or does not fit in 64 bits. | Treat it as a normal outcome for inputs of 2 or less, or at the top of the 64-bit range. |
| `PC_INVALID_ARGUMENT` | A required pointer was null, or an argument was outside its range, such as a thread count above 64. | Pass the address of a variable that can receive the result, and keep each argument in the range that `prime-capacitor.h` gives. |
| `PC_LIMIT_TOO_LARGE` | The table limit is above 2^40, or too large for the address space of a 32-bit program. | Use a smaller limit. |
| `PC_OUT_OF_MEMORY` | The memory for the table could not be allocated. | Use a smaller limit or free memory. |
| `PC_INTERNAL_ERROR` | The library found a defect in itself. | Report it as a GitHub issue with the input. |
| `PC_INVALID_NUMBER` | The text is not a decimal integer. | Pass only the digits 0 to 9, with no sign, spaces, or separators. |
| `PC_NUMBER_TOO_LARGE` | The number has more bits than the maximum you passed, or the next prime has more than 131,072 bits. | Use a smaller number, or a larger maximum if your program allows it. |
| `PC_BUFFER_TOO_SMALL` | The result does not fit in your buffer. | Pass a buffer of `PC_DECIMAL_BUFFER_SIZE` characters. |

A result variable is changed only when the status is `PC_OK`.

In C++, `prime_capacitor::InternalError` is the exception that maps to
`PC_INTERNAL_ERROR`. The library throws it when it finds a defect in itself,
such as a search that passes the largest gap between 64-bit primes without
finding a prime. On a processor with AVX-512 IFMA, the test of a large number
also throws it if the IFMA code and the 64-bit arithmetic give different
results for the same base. A correct build never does either. If you get this
error, report it as a GitHub issue with the input. If the message names the
IFMA code, you can keep working by building the library with
`PRIME_CAPACITOR_NO_IFMA` defined.

### Threads

Every function can be called from several threads at once. A `PrimeTable` is
read-only after it is created, so threads can share one table. Do not destroy a
table while another thread is using it.

#### Several threads for one large number

Proving that a large number is prime can use several threads. In C++, pass a
thread count after the mode. In C, use the functions that end in `_threads`,
which take the thread count just before the output argument.

```cpp
using prime_capacitor::Mode;

// Use 4 threads, counting the thread that makes the call.
bool answer = prime_capacitor::is_prime(value, Mode::standard, 4);

// Use one thread for each processor.
BigInteger next = prime_capacitor::next_prime(value, Mode::standard, prime_capacitor::all_processors);
```

```c
bool prime = false;
pc_status status = pc_is_prime_decimal_threads(digits, strlen(digits), 1024, 4, &prime);
```

- The answer is the same for every thread count. Only the time changes.
- The count includes the calling thread. A count of 1 uses only the calling
  thread, which is what the functions without a count do.
- A count of 0 (`all_processors` in C++, `PC_ALL_PROCESSORS` in C) uses one
  thread for each processor that the system reports, and 1 if it reports none.
- The largest count is 64 (`maximum_thread_count`, `PC_MAX_THREAD_COUNT`). A
  larger count throws `std::invalid_argument` in C++ and returns
  `PC_INVALID_ARGUMENT` in C.
- Base 2 and the first group of bases always run on the calling thread. The
  group holds the next 4 bases, or 8 on a processor with AVX-512 IFMA. Nearly
  every composite number fails one of them, so it never starts a thread.
  Numbers below 2^64 always run on the calling thread.
- The call starts its threads and stops them before it returns. If the system
  cannot start a thread, the call uses the threads it has.
- A library built with `-DPRIME_CAPACITOR_ENABLE_THREADS=OFF` runs every count
  on the calling thread. `pc_threads_supported()` returns `false` then.

On a shared cloud computer with 4 cores and the AVX-512 IFMA instructions,
measured on 2026-11-29, a 512-bit prime took 0.10 seconds with 1 thread and
0.028 seconds with 4 threads. A 1,024-bit prime took 2.0 seconds with 1 thread
and 0.54 seconds with 4 threads. A 2,048-bit prime took 44 seconds with 1
thread and 11 seconds with 4 threads. The [benchmarks page](benchmarks.md) has
the full table, and the times without IFMA.

### Limits

- Inputs are unsigned 64-bit integers or large numbers of up to 131,072 bits.
  Negative numbers are not accepted as large numbers.
- The code does not run in constant time. Do not use it on numbers that must
  stay secret, such as cryptographic keys. This includes the factoring
  functions and the helpers modulo a prime.
- The library reads no files, writes no files, and uses no network.

### Conclusion

You can now build the library, call the three operations from C++ or C, and
choose between standard and strict mode. To learn how the answers are computed
and what their correctness rests on, read the
[architecture page](architecture.md). For measured speed and the checks behind
the library, read the [verification and benchmarks page](verification.md).

### Additional resources

- [Architecture](architecture.md)
- [Verification and benchmarks](verification.md)
- [Plan for the exact library](exact-library-plan.md)
- [Documentation index](README.md)
- [CMake](https://cmake.org/): the build tool the project uses.

[Back to project README](../README.md)
