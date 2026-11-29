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
covers the three operations, strict mode, the larger prime table, and the
errors you can get. It is for developers who want to use version 0.1 in their
own program.

### Requirements

- A C++17 compiler. Version 0.1 is tested with GCC 13 and Clang 18 on Linux.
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

### Larger prime table

The built-in prime table covers inputs below 1,048,590. It is built in memory
the first time you call the library, which took about 0.14 milliseconds in
the measurements for version 0.1. If you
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

Link a C program with the C++ runtime as well, because the library is written
in C++. With GCC, link with `g++` or add `-lstdc++`.

| Function | Purpose |
|---|---|
| `pc_is_prime_u64`, `pc_next_prime_u64`, `pc_prev_prime_u64` | The three operations in standard mode |
| `pc_is_prime_strict_u64`, `pc_next_prime_strict_u64`, `pc_prev_prime_strict_u64` | The three operations in strict mode |
| `pc_table_create`, `pc_table_destroy`, `pc_table_limit` | Create and free a larger prime table, and read its limit |
| `pc_table_is_prime_u64`, `pc_table_next_prime_u64`, `pc_table_prev_prime_u64` | The three operations with a larger table |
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

A result variable is changed only when the status is `PC_OK`.

In C++, the searches throw `prime_capacitor::InternalError` in the one case
that maps to `PC_INTERNAL_ERROR`: a search that passes the largest gap between
64-bit primes without finding a prime. A correct build never does that.

### Threads

Every function can be called from several threads at once. A `PrimeTable` is
read-only after it is created, so threads can share one table. Do not destroy a
table while another thread is using it.

### Limits

- Inputs are unsigned 64-bit integers. Larger integers are planned and not
  available in version 0.1.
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
