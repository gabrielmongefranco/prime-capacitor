<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Architecture of the C++ library

[Back to project README](../README.md)

This page describes how version 0.1 of the C++ library is built: its parts, the
path an input takes through them, and the reasons for the main design choices.
It also states what the correctness of each answer rests on. It is for
maintainers, reviewers, and anyone who wants to judge the answers.

### Parts of the library

| Part | Files | Role |
|---|---|---|
| C++ interface | `include/prime-capacitor/prime-capacitor.hpp` | The functions and the `PrimeTable` class that C++ programs call |
| C interface | `include/prime-capacitor/prime-capacitor.h`, `src/c-interface.cpp` | The same operations for C and for other languages. It turns every C++ exception into a status code. |
| Operations | `src/search.cpp` | Is prime, next prime, and previous prime. Chooses between a table and a test. |
| Prime table | `src/prime-table.cpp`, `src/prime-table.hpp` | The sieve, the built-in table, and the larger table that the caller owns |
| Primality tests | `src/primality-tests.cpp`, `src/primality-tests.hpp` | The fixed-base test and the bounded-base test |
| Arithmetic | `src/montgomery.hpp`, `src/bit-operations.hpp` | Multiplication modulo n and the 128-bit product |
| Small tables | `src/small-tables.hpp` | The primes below 4,096, the trial division constants, and the bitmap layout |

### Path of an input

The diagram shows how "is prime" answers for an input n. The text after it
gives the same information.

```mermaid
flowchart TD
    A[Input n] --> B{n below the table limit?}
    B -- yes --> C[Look up one bit in the prime table]
    B -- no --> D{n even, or divisible by a small prime?}
    D -- yes --> E[Composite]
    D -- no --> F{Passes Miller-Rabin with base 2?}
    F -- no --> E
    F -- yes --> G{Mode}
    G -- standard --> H[Fixed-base test: remaining fixed bases]
    G -- strict --> I[Bounded-base test: every prime base up to the bound]
    H --> J[Prime or composite]
    I --> J
```

1. If n is below the table limit, the library looks up one bit in the prime
   table. The built-in table has a limit of 1,048,590.
2. Otherwise, an even n is composite.
3. Trial division checks whether n is divisible by 3, 5, or one of the next 48
   primes. Inputs of 2^40 and above try 96 primes. A divisor proves that n is
   composite.
4. A Miller-Rabin test with base 2 runs next. It rejects nearly every composite
   number that is left.
5. In standard mode, the rest of the fixed-base test runs. In strict mode, the
   rest of the bounded-base test runs. If n passes every base, n is prime.

The two searches use the same parts. Below the table limit they scan the table
for the nearest bit that is set. Above it they step through the numbers that are
not divisible by 2, 3, or 5, drop the ones that fail trial division, and test
the rest. When a search that started above the table reaches it, the search
continues in the table.

### Prime table

The prime table is a bitmap. Each byte covers 30 consecutive integers and has
one bit for each of the 8 that are not divisible by 2, 3, or 5. Those are the
numbers that leave a remainder of 1, 7, 11, 13, 17, 19, 23, or 29 when divided
by 30. The primes 2, 3, and 5 have no bit, so the code handles inputs below 30
separately.

A sieve of Eratosthenes fills the bitmap. Three choices make it fast:

- It works through the bitmap in segments of 128 KiB, so the part being written
  stays in the processor cache.
- It copies a repeating pattern into each segment that already has the
  multiples of 7, 11, 13, and 17 removed.
- For every larger prime p, the multiples that have a bit fall into 8 series.
  Inside a series, the next multiple is always exactly p bytes further and uses
  the same bit. Each series is one short loop.

The built-in table is built in memory the first time it is needed. It lives in
fixed storage inside the library, so building it allocates no memory and cannot
fail. A larger table is a `PrimeTable` object that the caller creates. The
library takes the primes it needs for sieving from the built-in table, which is
enough for any limit up to the maximum of 2^40.

### Miller-Rabin tests

Both primality tests are Miller-Rabin tests. They differ only in the bases.

To test an odd number n, write n - 1 as d * 2^s with d odd. The number n passes
for a base a when a^d leaves a remainder of 1 or n - 1, or when squaring that
value up to s - 1 times gives n - 1. Every prime passes for every base. A
number that fails for one base is composite, and the failure is a proof.

#### Fixed-base test

The fixed-base test uses the seven bases 2, 325, 9375, 28178, 450775, 9780504,
and 1795265022. No composite number below 2^64 passes all seven. Inputs below
4,759,123,141 use the three bases 2, 7, and 61, which are enough in that range.

#### Bounded-base test

The bounded-base test uses every prime base up to `2 * ln(n)^2`, where `ln` is
the natural logarithm. Bach's theorem says that a composite n fails for one of
them. The theorem was proven in 1990 on the condition that the generalized
Riemann hypothesis is true, and the [roadmap](roadmap.md) describes the 2026
proof that removed the condition.

The library does not compute a logarithm. It uses the number of bits of n times
`ln(2)`, which is never smaller than `ln(n)`. The bound it uses is therefore
never too small, and it is computed with whole numbers only. A 64-bit input
uses at most 546 bases, up to the prime 3,931.

### Design choices for speed

- **Multiplication without division.** The tests multiply modulo n thousands of
  times. The library uses Montgomery multiplication, which replaces the division
  by n with two more multiplications.
- **Base 2 first.** Almost every composite number fails for base 2, so that test
  runs alone. The other bases run only for numbers that pass it.
- **Several bases side by side.** One chain of squarings cannot go faster,
  because each squaring waits for the one before. Chains for different bases do
  not wait for each other, so the library runs the remaining bases together and
  the processor overlaps them.
- **Several candidates side by side.** The searches do the same with
  candidates. They collect 4 candidates that passed trial division and run
  their base 2 tests together.
- **No unpredictable branches.** The bits of the exponent are as random as coin
  flips. The code selects values with arithmetic instead of branching on them.
- **Trial division by multiplication.** A divisibility check by a small prime
  is one multiplication and one comparison.

### Three paths for the 128-bit product

Standard C++17 has no 128-bit integer type, and the tests need the full product
of two 64-bit numbers. `src/bit-operations.hpp` has three paths:

| Path | Used when |
|---|---|
| The `unsigned __int128` type | GCC and Clang |
| Compiler intrinsics | The Microsoft compiler on x64 and ARM64 |
| Portable code that splits each number into 32-bit halves | Any other compiler, or when `PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY` is set |

The library never divides a 128-bit number.

### Evidence behind each answer

| Method | Inputs | Correctness rests on |
|---|---|---|
| Prime table | Below the table limit | The sieve of Eratosthenes, which has an elementary proof, and the tests of this implementation |
| Trial division, and any failed Miller-Rabin base | Composite answers | Elementary arithmetic. A divisor or a failed base is a proof that the number is composite. |
| Fixed-base test | Prime answers below 2^64 in standard mode | The list of every base-2 pseudoprime below 2^64, computed by Jan Feitsma and arranged by William Galway. The [verification page](verification.md) describes this project's own run against that list. |
| Bounded-base test | Prime answers in strict mode | Bach's theorem and the 2026 proof of the generalized Riemann hypothesis |
| Search limit of 1,550 | Both searches | An exhaustive search by others for prime gaps below 2^64 |

The search limit does not affect any answer. It only stops a search that would
otherwise show a defect in the library by running too far.

Testing shows that this implementation matches these methods on the inputs
tested. It is not a formal proof of the C++ code. The
[verification page](verification.md) lists what was run.

### Errors and threads

- The C++ functions that can fail throw exceptions. The C interface catches
  every exception and returns a status code.
- "Is prime" cannot fail and allocates no memory.
- The library keeps no state that changes after the built-in table is built.
  The C++ language guarantees that the table is built once even if several
  threads make the first call together.

### Conclusion

You now know the parts of the library, the path an input takes, and the
evidence behind each kind of answer. To call the library, read the
[usage page](usage.md). For the checks and the measured speed, read the
[verification and benchmarks page](verification.md).

### Additional resources

- [Usage of the C++ library](usage.md)
- [Verification and benchmarks](verification.md)
- [Plan for the exact library](exact-library-plan.md)
- [Roadmap](roadmap.md)
- [Documentation index](README.md)
- [Explicit bounds for primality testing and related problems](https://doi.org/10.1090/S0025-5718-1990-1023756-8):
  Bach's 1990 paper with the `2 * ln(n)^2` bound.
- [Site that records the best known Miller-Rabin base sets](https://miller-rabin.appspot.com/):
  the source of the seven-base set and of the three-base limit.
- [Tables of pseudoprimes and related data](https://www.cecm.sfu.ca/Pseudoprimes):
  the Feitsma and Galway list of base-2 pseudoprimes below 2^64.
- [Wikipedia article on Montgomery modular multiplication](https://en.wikipedia.org/wiki/Montgomery_modular_multiplication)

[Back to project README](../README.md)
