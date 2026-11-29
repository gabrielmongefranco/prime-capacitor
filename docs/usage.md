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
covers the three operations, strict mode, large numbers, prime counts, the
larger prime table, and the errors you can get. It is for developers who want to use the library in
their own program.

### Requirements

- A C++17 compiler. The library is tested with GCC 13 and Clang 18 on Linux.
  The continuous integration workflow also builds with the Microsoft compiler
  and on macOS.
- [CMake](https://cmake.org/) 3.16 or later.
- Nothing else. The library has no dependencies.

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

The library file is `build/libprime-capacitor.a` on Linux and macOS. To build a
shared library instead, add `-DBUILD_SHARED_LIBS=ON` to the first command.

### Build options

| Option | Default | Effect |
|---|---|---|
| `PRIME_CAPACITOR_BUILD_TESTS` | `ON` | Builds the test programs. |
| `PRIME_CAPACITOR_BUILD_BENCHMARKS` | `ON` | Builds the benchmark program. |
| `PRIME_CAPACITOR_BUILD_TOOLS` | `ON` | Builds the full verification tool. |
| `PRIME_CAPACITOR_BUILD_FUZZERS` | `OFF` | Builds the fuzz target. It needs Clang. |
| `PRIME_CAPACITOR_SANITIZERS` | empty | Builds with the listed sanitizers, such as `address,undefined`. GCC and Clang only. |
| `PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY` | `OFF` | Uses the portable 128-bit multiplication on every compiler, so you can test that path. |
| `PRIME_CAPACITOR_WARNINGS_AS_ERRORS` | `OFF` | Stops the build on any compiler warning. |

The first three options default to `OFF` when another CMake project includes
this one.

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

The `BigInteger` class holds a non-negative integer of up to 4,096 bits, which is
up to 1,234 decimal digits. The three operations accept it.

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
  as its second argument, up to 4,096. A larger number throws
  `std::length_error`.
- `power_of_two`, `plus`, and `minus` build inputs such as 2^100 + 7.
- Numbers below 2^64 give the same answers as the 64-bit functions, and strict
  mode works the same way for them.
- Numbers of 2^64 and above always use the bounded-base test, because the
  fixed-base test is proven only below 2^64. Standard and strict mode give the
  same result there.

#### Time by size

A composite number is usually rejected after one test, in well under a
millisecond. A prime takes much longer, because every base up to `2 * ln(n)^2`
must be tried. The next and previous prime cost about the same as one prime,
because the search ends with one. These times come from one core of a shared
cloud computer with GCC 13.

| Size of the number | Is prime, prime input | Is prime, composite input | Next prime |
|---|---|---|---|
| 128 bits | 6 ms | under 0.1 ms | 6 ms |
| 256 bits | 72 ms | under 0.1 ms | 73 ms |
| 384 bits | 0.39 s | under 0.1 ms | 0.38 s |
| 512 bits | 1.3 s | under 0.1 ms | 1.3 s |
| 768 bits | 8.2 s | under 0.1 ms | 8.1 s |
| 1,024 bits | 29 s | under 0.1 ms | 29 s |

Doubling the size of a prime makes it take about 20 times as long. By that rule
a 2,048-bit prime would take about 10 minutes and a 4,096-bit prime several
hours. Those two sizes were not measured. That is
the reason for the default maximum. If your program reads numbers from untrusted
users, keep the maximum as small as your purpose allows.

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
  cloud computer with GCC 13. The memory column is computed from the size of the
  working arrays, except for the last row, which was measured.

| Call | Time | Memory |
|---|---|---|
| `count_primes(10^12)` | 0.5 s | 12 MB |
| `count_primes(10^13)` | 2.4 s | 38 MB |
| `count_primes(10^14)` | 20 s | 120 MB |
| `nth_prime(10^11)` | 1.1 s | under 40 MB |
| `nth_prime(10^12)` | 6 s | under 120 MB |
| `count_primes_between` over 10^9 numbers near 10^12 | 1.6 s | under 10 MB |
| `count_primes_between` over 10^9 numbers just below 2^64 | 17 s | about 400 MB |

`count_primes_between` needs every prime up to the square root of `high`. Just
below 2^64 that is about 200 million primes, which take about 4 seconds to
collect, so even a short range there costs about 4 seconds.

If a count comes from a user of your program, check it against a maximum of your
own first, because the time and memory grow with it.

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

| Function | Purpose |
|---|---|
| `pc_is_prime_u64`, `pc_next_prime_u64`, `pc_prev_prime_u64` | The three operations in standard mode |
| `pc_is_prime_strict_u64`, `pc_next_prime_strict_u64`, `pc_prev_prime_strict_u64` | The three operations in strict mode |
| `pc_table_create`, `pc_table_destroy`, `pc_table_limit` | Create and free a larger prime table, and read its limit |
| `pc_table_is_prime_u64`, `pc_table_next_prime_u64`, `pc_table_prev_prime_u64` | The three operations with a larger table |
| `pc_is_prime_decimal`, `pc_next_prime_decimal`, `pc_prev_prime_decimal` | The three operations for large numbers given as decimal text |
| `pc_count_primes_u64`, `pc_count_primes_between_u64`, `pc_nth_prime_u64` | Prime counts and the n-th prime |
| `pc_status_message` | A sentence that explains a status |
| `pc_version_string` | The version of the library that the program is linked with, as text |

### Status codes and errors

| Status | Meaning | Action |
|---|---|---|
| `PC_OK` | The call succeeded and the result was stored. | None. |
| `PC_NO_RESULT` | The answer does not exist or does not fit in 64 bits. | Treat it as a normal outcome for inputs of 2 or less, or at the top of the 64-bit range. |
| `PC_INVALID_ARGUMENT` | A required pointer was null. | Pass the address of a variable that can receive the result. |
| `PC_LIMIT_TOO_LARGE` | The table limit is above 2^40, or too large for the address space of a 32-bit program. | Use a smaller limit. |
| `PC_OUT_OF_MEMORY` | The memory for the table could not be allocated. | Use a smaller limit or free memory. |
| `PC_INTERNAL_ERROR` | The library found a defect in itself. | Report it as a GitHub issue with the input. |
| `PC_INVALID_NUMBER` | The text is not a decimal integer. | Pass only the digits 0 to 9, with no sign, spaces, or separators. |
| `PC_NUMBER_TOO_LARGE` | The number has more bits than the maximum you passed, or the next prime has more than 4,096 bits. | Use a smaller number, or a larger maximum if your program allows it. |
| `PC_BUFFER_TOO_SMALL` | The result does not fit in your buffer. | Pass a buffer of `PC_DECIMAL_BUFFER_SIZE` characters. |

A result variable is changed only when the status is `PC_OK`.

In C++, the searches throw `prime_capacitor::InternalError` in the one case
that maps to `PC_INTERNAL_ERROR`: a search that passes the largest gap between
64-bit primes without finding a prime. A correct build never does that.

### Threads

Every function can be called from several threads at once. A `PrimeTable` is
read-only after it is created, so threads can share one table. Do not destroy a
table while another thread is using it.

### Limits

- Inputs are unsigned 64-bit integers or large numbers of up to 4,096 bits.
  Negative numbers are not accepted as large numbers.
- The code does not run in constant time. Do not use it on numbers that must
  stay secret, such as cryptographic keys.
- The library reads no files, writes no files, and uses no network.

### Conclusion

You can now build the library, call the three operations from C++ or C, and
choose between standard and strict mode. To learn how the answers are computed
and what their correctness rests on, read the
[architecture page](architecture.md). For measured speed and the checks behind
this version, read the [verification and benchmarks page](verification.md).

### Additional resources

- [Architecture](architecture.md)
- [Verification and benchmarks](verification.md)
- [Plan for the exact library](exact-library-plan.md)
- [Documentation index](README.md)
- [CMake](https://cmake.org/): the build tool the project uses.

[Back to project README](../README.md)
