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
covers the three operations, strict mode, large numbers with their primality
proofs and certificates, threads, prime counts, factoring, arithmetic,
combinatorial numbers, prime exponents, numbers of the form b^n + c, the public
key audit, the larger prime table, and the errors you can get. It is for
developers who want to use the library in their own program.

### Requirements

- A C++17 compiler. The library is tested with GCC 13 and Clang 18 on Linux.
  The continuous integration workflow also builds with the Microsoft compiler
  and on macOS.
- [CMake](https://cmake.org/) 3.16 or later.
- Nothing else. The library has no dependencies. A build with threads uses
  the thread library that comes with the compiler.

### Build and test

You can skip this section if you downloaded a ready-made package. The
[install guide](how-to/install-a-prebuilt-package.md) covers Linux, macOS and
Windows, on Intel and on ARM.

Run these commands from the repository folder.

1. Configure an optimized build.

   ```sh
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   ```

2. Build the library, the tests, the benchmark, the verification tool, and the
   key audit tool.

   ```sh
   cmake --build build --config Release --parallel
   ```

3. Run the tests.

   ```sh
   cmake -E chdir build ctest -C Release --output-on-failure
   ```

The tests run their quick tier by default. In an optimized build on a computer
with 4 cores, it took about 37 seconds one test at a time, or about 10 seconds
with `ctest -j4`, measured on 2026-12-01. To run the long tier, which adds the
large sweeps, configure with `-DPRIME_CAPACITOR_LONG_TESTS=ON`. The
[verification page](verification.md#quick-and-long-tiers) describes both tiers.

With a generator that builds one configuration at a time, the static library
file on Linux and macOS is `build/libprime-capacitor.a` and the programs are
in `build/bin`. With a generator that builds several configurations, such as
Visual Studio, the programs are in `build/bin/Release`. On Windows, the
program names end in `.exe`. To build a shared library, add
`-DBUILD_SHARED_LIBS=ON` to the first command.

### Build options

| Option | Default | Effect |
|---|---|---|
| `PRIME_CAPACITOR_BUILD_TESTS` | `ON` | Builds the test programs. |
| `PRIME_CAPACITOR_BUILD_BENCHMARKS` | `ON` | Builds the benchmark program. |
| `PRIME_CAPACITOR_BUILD_TOOLS` | `ON` | Builds the full verification tool and the key audit tool, `prime-capacitor-audit-keys`. |
| `PRIME_CAPACITOR_LONG_TESTS` | `OFF` | Makes the tests that have a long tier run it, and adds a longer run of the verification tool. The long tier does every quick check and adds the large sweeps. |
| `PRIME_CAPACITOR_BUILD_FUZZERS` | `OFF` | Builds the fuzz programs. The two libFuzzer targets, `prime-capacitor-fuzz` and `prime-capacitor-fuzz-certificate`, need Clang with libFuzzer. The two standalone programs, `prime-capacitor-fuzz-standalone` and `prime-capacitor-fuzz-certificate-standalone`, run the same checks on fixed inputs and build with any compiler. |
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

An installed copy works the same way, whether you built it yourself with
`cmake --install` or unpacked a release archive. Ask for the package by name
instead of adding the folder:

```cmake
find_package(PrimeCapacitor 0.5 REQUIRED)
target_link_libraries(my-program PRIVATE PrimeCapacitor::prime-capacitor)
```

Point CMake at the folder with `-DCMAKE_PREFIX_PATH=/path/to/the/folder`. A
build system that is not CMake can read `lib/pkgconfig/prime-capacitor.pc`
instead. The package also sets `PrimeCapacitor_LIBRARY_KIND`, which is
`static` or `shared`, and `PrimeCapacitor_HAS_THREADS`.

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

Every answer is exact. These operations prove each result rather than guess it.
The factoring of large numbers labels a part it could not prove either way as
unknown, as the section on
[factoring large numbers](#full-factoring-with-statuses) explains, and so do
the [primality proofs](#primality-proofs-and-certificates).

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

#### Strict mode for large numbers

For a `BigInteger` of 2^64 and above, strict mode uses only proofs that do not
depend on the generalized Riemann hypothesis:

1. Trial division by the primes below 1,024, the Lucas-Lehmer test for
   Mersenne numbers and Proth's theorem for Proth numbers, at any size.
2. The strong test to base 2, which proves most composite numbers composite.
3. APR-CL for numbers of up to 4,096 bits.
4. ECPP for numbers of up to 16,384 bits, with its certificate checked.

When none of these decides a number, strict mode throws
`prime_capacitor::ProofNotFoundError`, and the message names the methods it
tried. It never falls back to the bounded-base test. The searches throw it
too, because skipping a candidate could skip the true answer.

```cpp
try {
    bool answer = prime_capacitor::is_prime(value, Mode::strict, prime_capacitor::all_processors);
} catch (const prime_capacitor::ProofNotFoundError& error) {
    // No proof decided the number. Standard mode still gives an exact answer.
    bool answer = prime_capacitor::is_prime(value, Mode::standard);
}
```

What this costs, measured on one core of the 4-core cloud computer with the
AVX-512 IFMA instructions:

- **Up to 4,096 bits** APR-CL decided every number tested. A prime took 0.42
  seconds at 768 bits, 1.3 seconds at 1,024 bits, 17 seconds at 2,048 bits,
  102 seconds at 3,072 bits, and 337 seconds at 4,096 bits. A composite
  number usually fails the strong test to base 2 at once.
- **From 4,097 to 16,384 bits** only ECPP can prove a prime, and with its
  current table of class polynomials it usually answers unknown above about
  3,000 bits. Strict mode then throws after the time of that attempt: 87
  seconds for an 8,192-bit number and 240 seconds for a 16,384-bit number in
  the tests of ECPP.
- **Above 16,384 bits** strict mode throws right after the strong test to
  base 2, which took 0.7 seconds at 16,410 bits.
- **Mersenne and Proth numbers** are decided at every size, as in standard
  mode.

Use strict mode when an answer must not depend on the generalized Riemann
hypothesis, and be ready to catch `ProofNotFoundError` above 4,096 bits. Below
2^64, strict mode uses the bounded-base test, whose proof uses the hypothesis,
as the [architecture page](architecture.md#decisions-for-the-proofs) explains.

### Large numbers

The `BigInteger` class holds a non-negative integer of up to 2,097,152 bits
(2^21), which is up to 631,306 decimal digits. The three operations accept
numbers of up to 131,072 bits, which is up to 39,457 decimal digits, and throw
`std::length_error` for a larger one. The section on
[arithmetic on large numbers](#arithmetic-on-large-numbers) shows the rest of
the class.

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
  as its second argument, up to 2,097,152. A larger number throws
  `std::length_error`. On one core, writing the text of a 131,072-bit number
  took 0.002 seconds, and reading it took 0.0006 seconds. A number of
  2,097,152 bits took about 0.11 seconds to write and 0.05 seconds to read,
  with the maximum set to 2,097,152.
- `power_of_two` and the arithmetic operators build inputs such as 2^100 + 7.
- Numbers below 2^64 give the same answers as the 64-bit functions, and strict
  mode works the same way for them.
- "Is prime" checks numbers of 2^64 and above for two special forms first, as
  the next section describes. In standard mode, every other number of 768 to
  4,096 bits uses APR-CL, which is faster there, and every other size uses the
  bounded-base test, because the fixed-base test is proven only below 2^64.
  Strict mode uses only proofs, as
  [strict mode for large numbers](#strict-mode-for-large-numbers) describes.
  Both modes give the same answer whenever strict mode gives one.

#### Mersenne and Proth numbers

"Is prime" has a fast exact test for two kinds of numbers. Each test costs
about as much as one base of the bounded-base test, so these are the practical
way to prove that a number of more than about 4,096 bits is prime.

| Form | Example | Test |
|---|---|---|
| Mersenne number 2^p - 1 | 2^521 - 1 | If p is not prime, the number is composite. Otherwise the Lucas-Lehmer test decides. |
| k * 2^m + 1, with k odd and k < 2^(2m) | 3 * 2^534 + 1, and the Fermat numbers 2^(2^j) + 1 | Proth's theorem with one base a for which the Jacobi symbol (a / n) is -1. With k above 2^m the same power leaves one possible factorization, and a check on k mod 2^m and k div 2^m rules it out |

```cpp
// 2^44497 - 1 has 13,395 digits. Reading it with from_decimal would need a
// maximum of at least 44,497 bits, but power_of_two needs none.
BigInteger m44497 = BigInteger::power_of_two(44497).minus(1);
bool answer = prime_capacitor::is_prime(m44497);  // true, in about 2.4 seconds
```

- The tests check the form of the number themselves. A number of any other form
  goes to the next test, so the answer is always exact.
- None of these proofs depends on an unproven hypothesis.
- The Proth test looks for its base among the primes up to the base limit of
  the bounded-base test, and below 2^32. A perfect square is rejected before
  the search. For any other Proth number, the 2026 proof of the generalized
  Riemann hypothesis means that the search finds a base, or a prime factor,
  whenever the base limit is below 2^32, which holds up to 94,548 bits. Above
  that size the 2^32 cap could end the search without a base, and the number
  then goes to the next test, so the answer is still exact.
- The next prime and previous prime searches use these tests in both modes, in
  C++ and in C, so a search that reaches a Mersenne or Proth number proves it
  with one exponentiation. `is_prime_bounded_base` still does not use them,
  because its whole purpose is to run the bounded-base test alone.
- The special-form tests run on the calling thread, whatever thread count you
  pass.

These times come from one core of a shared cloud computer with an Intel Xeon
processor and GCC 13.3, measured on 2026-11-29:

| Number | Size | Is prime |
|---|---|---|
| 2^9941 - 1 | 9,941 bits | 0.05 s |
| 2^19937 - 1 | 19,937 bits | 0.30 s |
| 2^44497 - 1 | 44,497 bits | 2.4 s |
| 2^86243 - 1 | 86,243 bits | 13 s |
| 3 * 2^3189 + 1 | 3,191 bits | 5 ms |
| 2^8192 + 1 (composite) | 8,193 bits | 0.08 s |
| 2^16384 + 1 (composite) | 16,385 bits | 0.68 s |
| 3 * 2^32766 + 1 (composite) | 32,768 bits | 5.4 s |

#### Time by size

A composite number is usually rejected after one test, in well under a
millisecond. A prime takes much longer, because every prime base up to
`ln(n)^2` must be tried, or APR-CL must run. The next and previous prime cost
about the same as one prime, because the search ends with one. These times come from one core of a shared
cloud computer with an Intel Xeon processor and GCC 13.3. That processor has
the AVX-512 IFMA instructions, which the bounded-base test uses when they are
present. Without them, the bounded-base test takes 5 to 6.4 times as long for
primes of 128 bits and more, as the
[benchmarks page](benchmarks.md#effect-of-ifma) shows. APR-CL takes the same
time with and without them.

| Size of the number | Test in standard mode | Is prime, prime input | Is prime, composite input | Next prime |
|---|---|---|---|---|
| 128 bits | Bounded-base | 0.53 ms | under 0.1 ms | 0.57 ms |
| 256 bits | Bounded-base | 5.8 ms | under 0.1 ms | 5.8 ms |
| 384 bits | Bounded-base | 35 ms | under 0.1 ms | 31 ms |
| 512 bits | Bounded-base | 98 ms | under 0.1 ms | 100 ms |
| 768 bits | APR-CL | 0.42 s | under 0.1 ms | not timed |
| 1,024 bits | APR-CL | 1.3 s | under 0.1 ms | not timed |
| 2,048 bits | APR-CL | 17 s | 0.19 ms | not timed |
| 4,096 bits | APR-CL | 337 s | not timed | not timed |

The rows up to 512 bits were measured on 2026-11-29, and the rows from 768
bits, which use APR-CL, on 2026-12-02. A search costs about one proof plus one
strong test to base 2 for each candidate that survives the sieve. Doubling the
size of a prime makes APR-CL take about 10 to 20 times as long: about 10
times from 512 to 1,024 bits, 13 times from 1,024 to 2,048 bits, and 20
times from 2,048 to 4,096 bits. Above 4,096
bits standard mode uses the bounded-base test again, which stays exact at
every size up to 131,072 bits, because it makes its list of bases in chunks
with 64-bit values. A prime that large takes from many minutes to many hours,
so the tests for Mersenne and Proth numbers are the practical way to prove a
prime of more than 4,096 bits. Even a composite number can take minutes near 131,072 bits:
2^131071 + 3, which has no prime factor below 1,000, took 5.9 minutes to reject
on one core. That is the reason for the default maximum. If your program reads
numbers from untrusted users, keep the maximum as small as your purpose allows.

### Primality proofs and certificates

The two proofs that strict mode uses are also public, in
`prime-capacitor/primality-proof.hpp`, which `prime-capacitor.hpp` includes.
Each returns `ProofResult::prime`, `ProofResult::composite`, or
`ProofResult::unknown`. Unknown means that the method could not finish within
its built-in limits, so you can try the other method. It says nothing about
whether the number is prime.

```cpp
using prime_capacitor::BigInteger;
using prime_capacitor::ProofResult;

BigInteger n = *prime_capacitor::previous_prime(BigInteger::power_of_two(512));

// APR-CL, up to 4,096 bits, on 4 threads.
ProofResult answer = prime_capacitor::prove_prime_apr_cl(n, 4);

// ECPP, up to 16,384 bits, with a certificate.
prime_capacitor::EcppOptions options;
options.thread_count = prime_capacitor::all_processors;
prime_capacitor::EcppProof proof = prime_capacitor::prove_prime_ecpp(n, options);
if (proof.result == ProofResult::prime) {
    // proof.certificate holds the text of the certificate, which has already
    // passed the checker. Save it, or check it again later:
    prime_capacitor::CertificateCheck check =
        prime_capacitor::check_primality_certificate(proof.certificate, n);
    if (!check.valid) {
        std::cout << "Line " << check.line << ": "
                  << prime_capacitor::certificate_problem_message(check.problem) << "\n";
    }
}
```

- `prove_prime_apr_cl(n)` and `prove_prime_apr_cl(n, thread_count)` accept
  numbers of up to 4,096 bits (`maximum_apr_cl_bits`). The answer is the same
  for every thread count. It returns unknown only when a search inside the
  test runs out of candidates, which no natural input has done in the tests.
- `prove_prime_ecpp(n)` and `prove_prime_ecpp(n, options)` accept numbers of
  up to 16,384 bits (`maximum_certificate_bits`). `EcppOptions::seed`
  chooses the curve points; the same number, seed and library version give
  the same certificate for every thread count. With the current table of class
  polynomials ECPP proved 10 of 10 random primes at 1,024 bits, 9 of 10 at
  1,536 bits and 7 of 10 at 2,048 bits, and usually answers unknown above
  about 3,000 bits.
- A prime answer of ECPP comes with a certificate that the checker accepted.
  A composite answer comes with an empty certificate. `EcppProof` holds the
  answer and the certificate, so a composite answer gives the caller no factor
  and no base. A number below 2^64 gets the answer of the fixed-base test, and a
  larger even number or one that fails the strong test to base 2 is composite
  from that test alone. When the chain of curves reports a composite number,
  the library checks the factor or the failed base itself before it returns.
- `check_primality_certificate(text, n)` checks that the text proves n prime.
  `check_primality_certificate(text)` checks the text without a number and
  puts the proven number in `CertificateCheck::n`; use it only when you do
  not know n beforehand, so that a valid certificate for another number is
  not taken for one for yours. The text is untrusted input: the checker
  never throws because of it, never copies its bytes into a message, and
  refuses any certificate that would take more than its work limit. The
  [certificate format page](certificate-format.md) defines the format and
  the measured time of the largest certificate that the limit allows.
- `certificate_problem_name(problem)` gives a name such as
  `point_not_on_curve`, and `certificate_problem_message(problem)` a sentence.

To check a certificate file from the command line, use
`prime-capacitor-check-certificate`, as the
[how-to page](how-to/check-a-certificate.md) shows.

These times are the means of four primes of each size on one core of the
4-core cloud computer with the AVX-512 IFMA instructions, measured on
2026-12-02. The [benchmarks page](benchmarks.md#primality-proofs) has every
row, the times on four threads, and the times without IFMA.

| Size | APR-CL | ECPP | ECPP proved | Certificate check | Bounded-base test, for comparison |
|---|---:|---:|---:|---:|---:|
| 256 bits | 8.3 ms | 37 ms | 4 of 4 | 13 ms | 5.7 ms |
| 512 bits | 0.12 s | 0.19 s | 4 of 4 | 0.07 s | 0.089 s |
| 768 bits | 0.42 s | 0.62 s | 4 of 4 | 0.19 s | 0.50 s |
| 1,024 bits | 1.3 s | 1.7 s | 4 of 4 | 0.47 s | 1.7 s |
| 1,536 bits | 5.1 s | 5.6 s | 3 of 4 | 1.4 s | 10.7 s |
| 2,048 bits | 17 s | 19 s | 4 of 4 | 3.6 s | 40 s |
| 3,072 bits | 102 s | not timed | | | not timed |
| 4,096 bits | 337 s | not timed | | | not timed |

The ECPP column counts only the primes that ECPP proved. Without the IFMA
instructions the bounded-base test took 9.6 seconds at 1,024 bits and 216
seconds at 2,048 bits, while APR-CL and ECPP took the same time as above. The
rows for 3,072 and 4,096 bits were timed once each, on 2^3072 - 47 and
2^4096 - 2549; the 4,096-bit proof used at most 31 MB of memory.

### Building a prime instead of proving one

Proving a prime that somebody else chose is expensive. Choosing a prime
together with the evidence that proves it is cheap, because you can pick a
number whose proof is easy. `construct_prime` does that: it builds a prime of
exactly the size you ask for and hands back a certificate that
`check_primality_certificate` accepts.

```cpp
using prime_capacitor::ConstructedPrime;

// A prime of exactly 2,048 bits, with the proof that it is prime.
ConstructedPrime made = prime_capacitor::construct_prime(2048, 20261219);

bool proven = prime_capacitor::check_primality_certificate(made.certificate, made.prime).valid;
```

The construction grows a chain of primes. It starts from a prime below 2^64
and, at each step, searches for an even h so that n = h * q + 1 has the next
size and Pocklington's theorem proves n from the prime q it already has. Every
step roughly doubles the size, so a 16,384-bit prime needs nine steps, and the
certificate is one line of three numbers per step.

| Size | Build | Certificate | Check |
|---|---|---|---|
| 256 bits | 0.4 ms | 477 B | under 1 ms |
| 512 bits | 2.1 ms | 814 B | under 1 ms |
| 1,024 bits | 83 ms | 1,461 B | 1 ms |
| 2,048 bits | 160 ms | 2,722 B | 3 ms |
| 4,096 bits | 0.86 s | 5,219 B | 22 ms |
| 8,192 bits | 116 s | 10,182 B | 180 ms |

An elliptic-curve certificate for a 2,048-bit prime is about 134,000 bytes and
takes seconds to check, so a constructed prime is the cheaper choice whenever
you are free to pick the number.

Most of the build time is the modular powers that test each candidate, and the
count of candidates grows with the size, so the cost climbs steeply above
4,096 bits. The search runs on the calling thread.

**A constructed prime is a public value.** It depends only on the size and the
seed, so anyone who knows the seed can build the same prime. Never use one as
a secret key, as a factor of an RSA modulus, or as anything else that must
stay secret. The library does not read the operating system's generator for
cryptographic use and makes no claim of secrecy. A program that needs a secret
prime must use a library written for key generation.

In C the same work is one call, which writes the prime into your buffer and
passes the certificate to a visitor:

```c
char digits[PC_DECIMAL_BUFFER_SIZE];
pc_status status = pc_construct_prime_decimal(2048, 20261219, save_certificate, &store,
                                              digits, sizeof digits);
```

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
| `count_primes(1'000'000'000'000)` | 0.59 s | 12 MB |
| `count_primes(10'000'000'000'000)` | 2.8 s | 38 MB |
| `count_primes(100'000'000'000'000)` | 22 s | 120 MB |
| `nth_prime(100'000'000'000)` | 1.2 s | under 40 MB |
| `nth_prime(1'000'000'000'000)` | 7.1 s | under 120 MB |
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

The page on [factoring, modular tools, and proofs](factoring-and-proofs.md)
describes the design, and the [research page](research-factoring.md) explains
where these functions came from.

### Arithmetic on large numbers

`BigInteger` has the arithmetic of the whole numbers from 0 up. It works on
numbers of up to 2,097,152 bits (2^21), which is up to 631,306 decimal digits.
Every result is exact.

```cpp
#include <iostream>
#include <optional>

#include <prime-capacitor/prime-capacitor.hpp>

using prime_capacitor::BigInteger;

int main() {
    const BigInteger m127 = BigInteger::power_of_two(127) - 1;  // 2^127 - 1, a prime
    const BigInteger b = BigInteger::from_decimal("1000000007");
    const BigInteger product = m127 * b;

    // The quotient and the remainder in one call.
    const BigInteger::DivisionResult division = product.divide(BigInteger(1000));
    std::cout << division.remainder.to_decimal() << '\n';  // Prints 89

    std::cout << prime_capacitor::gcd(product, m127 * 3).to_decimal() << '\n';  // 2^127 - 1

    // inverse * b leaves the remainder 1 when divided by 2^127 - 1.
    const std::optional<BigInteger> inverse = prime_capacitor::inverse_modulo(b, m127);
    std::cout << (*inverse * b % m127).to_decimal() << '\n';  // Prints 1

    std::cout << prime_capacitor::integer_square_root(BigInteger(1000000)).to_decimal() << '\n';  // Prints 1000

    // 3^(p - 1) leaves the remainder 1 modulo a prime p.
    std::cout << prime_capacitor::power_modulo(BigInteger(3), m127 - 1, m127).to_decimal() << '\n';  // Prints 1

    std::cout << ((BigInteger(5) << 100) >> 98).to_decimal() << '\n';  // Prints 20
}
```

| Operation | Result |
|---|---|
| `a + b`, `a - b`, `a * b` | The sum, difference, and product. The right side can also be a 64-bit integer. |
| `a / b`, `a % b`, `a.divide(b)` | The quotient rounded down, the remainder, or both at once |
| `a << k`, `a >> k` | a times 2^k, and a divided by 2^k and rounded down |
| `gcd(a, b)` | The greatest common divisor. `gcd(a, 0)` is a. |
| `inverse_modulo(a, m)` | The x from 0 to m - 1 with a * x = 1 (mod m), or no value when a and m share a factor |
| `integer_square_root(a)` | The largest x with x * x at most a |
| `power_modulo(base, exponent, m)` | base^exponent modulo m |
| `a.is_zero()`, `a.is_even()`, `a.bit_length()` | Simple facts about a |

- The member functions `plus`, `minus`, `times`, `divided_by`, `modulo`,
  `shifted_left`, and `shifted_right` do the same as the operators.
- A result above 2,097,152 bits throws `std::length_error`. A product that is
  surely too large is refused before any arithmetic.
- A negative result, such as 3 - 5, throws `std::domain_error`, and so does a
  division by zero or a modulus of zero.
- Products whose shorter factor has 32 words (2,048 bits) or more use the
  Karatsuba method, so the time grows with about the 1.6th power of the size.
  Quotients whose divisor and quotient both have 48 words (3,072 bits) or
  more use a divide-and-conquer method built on those products. Measured on
  one core, a product of two 4,096-bit numbers took 1.7 microseconds, and a
  quotient of 8,192 by 4,096 bits took 5.4 microseconds. The
  [benchmarks page](benchmarks.md#arithmetic-and-factoring-of-large-numbers)
  has the other times.
- Near the capacity, the slowest operations are `gcd`, `inverse_modulo`, and
  `power_modulo`. Measured on one core for numbers of 2,097,151 bits, `gcd`
  took about 3.2 seconds, `inverse_modulo` with an odd modulus about 6.7
  seconds, and `power_modulo` with a 64-bit exponent about 8.9 seconds, for
  odd and even moduli alike. A quotient of 2,097,151 by 1,048,576 bits took
  about 0.026 seconds, and `integer_square_root` about 0.1 seconds.
- Like the rest of the library, the arithmetic does not run in constant time.
  Do not use it on secret values in cryptography.

### Factoring large numbers

The functions below find the factors of a `BigInteger` of up to 2,097,152 bits.
They come in three levels, from the cheapest to the most complete.

| Function | What it finds |
|---|---|
| `factor_with_bound(n, bound)` | Every prime factor of n up to the bound, and the part left over. Exact. |
| `factor(n, options)` | The bounded factors, then a search for larger factors, with a status for each part |
| `find_factor_p_minus_1`, `find_factor_p_plus_1`, `find_factor_ecm` | One factor of n with one method, or no value |

Factoring a number with no small factors is hard. The search finds factors of
up to about 20 digits by default, and larger ones only by luck. A number above
about 100 digits made of two large primes of similar size needs the general
number field sieve, such as the [CADO-NFS](https://gitlab.inria.fr/cado-nfs/cado-nfs)
program, which this library does not have.

#### Small prime factors

`factor_with_bound` finds every prime up to a bound that divides n, with its
exponent. The bound can be from 2 to 2^24 (16,777,216). The answer is exact.

```cpp
using prime_capacitor::BigInteger;
using prime_capacitor::BoundedFactorization;
using prime_capacitor::CofactorKind;

// 2^64 * 3 * 1,000,003 * 1,000,033 * (2^61 - 1)
const BigInteger n =
    BigInteger::power_of_two(64) * 3 * 1000003 * 1000033 * (BigInteger::power_of_two(61) - 1);

const BoundedFactorization small = prime_capacitor::factor_with_bound(n, 1000);
// small.factors holds {2, 64} and {3, 1}.
// small.cofactor is 1,000,003 * 1,000,033 * (2^61 - 1), and
// small.cofactor_kind is CofactorKind::composite.

// Build the products once to factor many numbers with the same bound.
const prime_capacitor::SmallPrimeProducts products(std::uint64_t{1} << 20);
const BoundedFactorization all = products.factor(n);
// The bound 2^20 finds 2, 3, 1,000,003, and 1,000,033. The rest, 2^61 - 1, is
// below 2^64, so it is factored completely: all.factors holds 5 primes, the
// cofactor is 1, and the kind is CofactorKind::one.
```

The `cofactor_kind` says what is known about the part left over.

| Kind | Meaning |
|---|---|
| `CofactorKind::one` | The cofactor is 1, so the factors are the whole factorization. |
| `CofactorKind::composite` | The cofactor failed the strong probable-prime test to base 2, so it is proven composite. All its prime factors are above the bound. |
| `CofactorKind::unknown` | The cofactor passed the base-2 test or exceeded the 8,192-bit limit for that test. You can call `is_prime` if it has at most 131,072 bits. |
| `CofactorKind::prime` | A proven prime. With the bounds that the library accepts, such a cofactor is below 2^64 and is factored completely instead, so this kind is not returned. |

- Any n below 2^64 is factored completely with the 64-bit `factor`, whatever
  the bound.
- A `SmallPrimeProducts` object takes time and memory to build: about 13
  milliseconds and 4 MB for the bound 2^20, and about 0.2 seconds and 65 MB
  for 2^24, on one core. Copies share the same products and can be used by several threads.
- `factor_with_bound` with the bound 2^20 took about 3.6 milliseconds for a
  random 1,024-bit number. With the bound 2^24 and a `SmallPrimeProducts`,
  finding the primes of a random number of 131,072 bits took about 0.4
  seconds. The base-2 test of a
  large cofactor adds about 0.1 seconds at 8,192 bits.
- n of 0 and a bound outside its range throw `std::invalid_argument`.

#### Full factoring with statuses

`factor` for a `BigInteger` returns parts in ascending order. Each part has a
value, an exponent, and a status, and the values multiplied together, each
raised to its exponent, give n. No two values share a factor.

```cpp
using prime_capacitor::BigInteger;
using prime_capacitor::FactorOptions;
using prime_capacitor::FactorPart;
using prime_capacitor::PartStatus;

const BigInteger m67 = BigInteger::power_of_two(67) - 1;

// (2^67 - 1) * 3^5
for (const FactorPart& part : prime_capacitor::factor(m67 * 243)) {
    std::cout << part.value.to_decimal() << '^' << part.exponent << '\n';
}
// Prints 3^5, 193707721^1, and 761838257287^1. Each has PartStatus::prime.

FactorOptions options;
options.search_digits = 0;  // Do not search for a factor.
const std::vector<FactorPart> parts = prime_capacitor::factor(m67, options);
// One part: 147573952589676412927 (2^67 - 1), exponent 1, PartStatus::composite.
```

| Status | Meaning |
|---|---|
| `PartStatus::prime` | The part is proven prime. |
| `PartStatus::composite` | The part is proven composite, but neither the base-2 test nor the search exposed a divisor to split it with. |
| `PartStatus::unknown` | The part can be prime or composite. It is above the 8,192-bit screening limit and is not a Mersenne or Proth number within `maximum_proof_bits`, or it passed the tests to bases 2 and 3 and exceeds `maximum_proof_bits`, and no certified order settled it. The factor search skips it. You can call `is_prime` if it has at most 131,072 bits. |

Only the `prime` and `composite` statuses are proven. `FactorOptions` sets how
much work `factor` does.

| Option | Default | Meaning |
|---|---|---|
| `trial_division_bound` | 2^20 (1,048,576) | The primes up to this bound are found exactly, as by `factor_with_bound`. From 2 to 2^24. |
| `search_digits` | 20 | The size, in decimal digits, of the factors that the search is set up to find. 0 turns the search off, so no time is spent looking for a factor; a part is still split when the base-2 test exposes a divisor of it as a by-product of work already done. The divisor itself is nearly free, but the two new parts go through the rest of the steps, so a part that splits can cost one or two primality proofs of parts no larger than `maximum_proof_bits`. Other values up to 65 are rounded up to 20, 25, 30, and so on. |
| `maximum_proof_bits` | 1,024 | The largest part that is proven prime with `is_prime`. It also decides whether a part above the 8,192-bit screening limit that is a Mersenne number 2^p - 1 or a Proth number k \* 2^m + 1 is settled by the exact test for its shape. From 0 to 131,072. |
| `thread_count` | 1 | The threads for the proofs and for the search, as for `is_prime`. The search runs the curves of each step on these threads and returns the same factor whatever the count is. See "Threads in the search" below. |
| `certified_orders` | empty | Claims you supply about the order of a base at every prime factor of n. Each one is proved again against every part before it is used. See "Certified orders" below. |

- The search runs the p - 1 method with three starting values, of which it
  uses the second and third only when the first leaves nothing to go on, the
  p + 1 method three times, and
  then the curves of the elliptic curve method (ECM), with the bounds and
  curve counts that the GMP-ECM program advises. The same n and options
  always give the same answer.
- A part with no factor found costs the whole search. On one core, the search
  with the default 20 digits took about 1.3 seconds for a 256-bit part, 2.3
  seconds at 512 bits, 6 seconds at 1,024 bits, 19 seconds at 2,048 bits, and
  73 seconds at 4,096 bits. With 25 digits it took about 15 times as long.
  Parts that are found prime, and parts too large to test, are not searched.
- From 30 digits on, and for 25 digits on parts of up to 320 bits, the search
  uses a second stage based on polynomial arithmetic, which plans for at most
  256 MiB (mebibytes; one MiB is 1,048,576 bytes) of memory. The largest peak
  measured was about 228 MiB, on a part of 512 bits. The rows for 60 and 65
  digits use the full bounds of the GMP-ECM table. On a part of 287 bits, one
  curve of the 65-digit row takes about 20 minutes, partly estimated, and the
  row has 77,666 curves, so a search with 65 digits that finds nothing would
  take years on one core.
- Any part, up to the capacity, is written as a perfect power when it is
  one. For example, `factor` gives (2^1048573 - 1)^2, a number of 2,097,146
  bits, as one part with exponent 2 and the status unknown, in about 2
  seconds.
- A part that is proven prime at 1,024 bits takes about 2 seconds with the
  AVX-512 IFMA instructions and about 10 seconds without them. Raise
  `maximum_proof_bits` only when you can wait for larger proofs.
- n of 0, an option outside its range, and a malformed certified order throw
  `std::invalid_argument`. If the parts do not multiply back to n, the library
  throws `InternalError`.

#### Threads in the search

The search for a factor tries one elliptic curve after another. Curves do not
depend on each other, so `thread_count` runs several at a time.

The answer does not change. Curves are taken in batches of neighbouring
starting values, every curve of a batch finishes before the next batch
starts, and the factor you get is always the one the smallest starting value
found. That is the same factor one thread would have returned, so a result
you recorded on one machine still matches on another with a different number
of processors.

What changes is how long it takes. Factoring a product of two 73-digit primes
with `search_digits` set to 25 took 1.90 seconds on one thread and 0.70 on
four.

Two things keep the gain below the thread count. Some steps need a large
working set, and the library holds the number of curves running at once down
so their memory together stays within the budget one step is allowed; a high
`thread_count` then runs fewer curves at a time than you asked for. And when
a curve succeeds, the curves that started beside it finish anyway, so a
search that ends early does a little work it did not need. A step runs from
74 to tens of thousands of curves, so that extra work is a small share of a
step that finds something, and none at all of one that does not.

#### Certified orders

Sometimes you know something about a number's factors before you know the
factors. A number written as a formula often tells you the *order* of a base:
the smallest power of that base that leaves the remainder 1 when divided by a
prime factor. If you know that order, `factor` can use it.

You pass what you know as a `CertifiedOrder`: a base, the order you claim it
has at every prime factor of n, and the distinct prime divisors of that order.

```cpp
// 2^1001 - 1. Every prime factor left after the smaller numbers 2^d - 1 are
// divided out has order 1,001 for base 2, and 1,001 is 7 * 11 * 13.
prime_capacitor::CertifiedOrder claim;
claim.base = BigInteger(2);
claim.order = BigInteger(1001);
claim.order_primes = {BigInteger(7), BigInteger(11), BigInteger(13)};

FactorOptions options;
options.search_digits = 0;          // No elliptic curve search at all.
options.certified_orders = {claim};
const std::vector<FactorPart> parts =
    prime_capacitor::factor(BigInteger::power_of_two(1001) - 1, options);
// With the claim the answer has 12 parts. Without it, the same call leaves
// one composite part of 929 bits that the search cannot reach.
```

A claim can do four things.

- **Split a part.** This is the common result. It costs a few modular powers and
  can find factors of 30 decimal digits and more, well past what the default
  20-digit search is set up for.
- **Prove a part prime.** When a claim passes, every prime factor of the part
  is 1 more than a multiple of the order. If the part is smaller than the
  square of one more than the order, there is no room for two such primes, so
  the part is prime. This proof does not use `is_prime`, so it works above the
  8,192-bit screening limit and above `maximum_proof_bits`.
- **Decide a part between the square and the cube.** A part that is too large
  for the rule above, but still smaller than the cube of the order, has no
  room for three prime factors either. So if it is composite it is the product
  of exactly two primes, and that pair is the answer to one quadratic. One
  square root settles it: either the part splits into two factors that are
  both proven prime, or there is no such pair and the part is prime. This also
  needs no `is_prime`.
- **Split a large part whose factors are close together.** Above the cube
  nothing is decided, but the order still narrows what the two factors can
  add up to: for any split into P times Q, the sum P + Q leaves the same
  remainder as the part plus 1 when divided by the square of the order. A
  short run of Fermat's method tries only those sums. It finds a pair of
  factors that lie close together, which is what the elliptic curve search is
  worst at, so the two cover different ground. It tries a fixed small number
  of sums, and it finds a split whose two factors differ by less than about
  the fourth root of the part, times the order. Even an order of 2, which you
  may claim for any odd number, already reaches that far.

Three things are worth knowing.

- **Your claim is never trusted.** `factor` proves it again against each part
  it holds, using arithmetic on that part alone. A claim that is wrong for your
  number costs a little time and changes no answer. The claims are copied to the
  parts of every split, and each one is proved again there from scratch.
- **The list of prime divisors is checked, not trusted.** `factor` proves every
  number you list prime, and proves the list complete by dividing the order by
  your entries until nothing is left. An incomplete list is refused with
  `std::invalid_argument`, because that is the one input that could otherwise
  lead to a wrong answer. Those proofs run with `is_prime` in standard mode on
  `thread_count` threads, before any factoring starts, and `maximum_proof_bits`
  does not limit them. A prime divisor of a few hundred bits adds a noticeable
  wait even to a call that has nothing to factor, so keep the order's prime
  divisors small.
- **The library will not find a claim for you.** You supply it. Pass at most 8,
  because each one that survives costs modular powers on every part visited.
  With the default empty list nothing changes and nothing is spent.

A C program gets the same option. Build a list with
`pc_certified_orders_create` and `pc_certified_orders_add`, name it in
`pc_factor_options`, and free it with `pc_certified_orders_destroy` after the
call returns. The [C section](#the-c-interface) has a worked example.

The research note [Factor orders and numbers given by a
formula](research-notes/factor-orders-and-power-forms.md) derives both rules
and works through small examples.

#### Finding one factor

Each of these functions runs one method on n and returns a factor d with
1 < d < n, or no value. No value proves nothing about n. A factor is not always
prime: when two primes of n are found in the same step, d is their product.

```cpp
const BigInteger m67 = BigInteger::power_of_two(67) - 1;

// 193707721 - 1 = 2^3 * 3^3 * 5 * 67 * 2677, which has no prime power above 3,000.
std::optional<BigInteger> d = prime_capacitor::find_factor_p_minus_1(m67, 3000, 0);  // 193707721

// B1 = 70,000, B2 = 1,500,000, and 3 starting values.
d = prime_capacitor::find_factor_p_plus_1(m67, 70000, 1500000, 3);  // 193707721

// B1 = 11,000, B2 = 1,900,000, and 74 curves from sigma = 6: the GMP-ECM row for 20 digits.
d = prime_capacitor::find_factor_ecm(m67, 11000, 1900000, 74, 6);  // 193707721
```

| Function | Finds a prime p of n when |
|---|---|
| `find_factor_p_minus_1(n, b1, b2)` | p - 1 is made of the prime powers up to b1 and at most one prime up to b2 |
| `find_factor_p_minus_1(n, b1, b2, bases)` | The same, allowed `bases` starting values, from 1 to 8. A second one is tried only when the first raised its power to 1 modulo every prime factor at once, which finds nothing. So a count above 1 costs nothing except in that case. |
| `find_factor_p_plus_1(n, b1, b2, seeds)` | p + 1 or p - 1, depending on the starting value, has that form. `seeds` is the number of starting values, from 1 to 10. |
| `find_factor_ecm(n, b1, b2, curve_count, first_sigma)` | The number of points of one of the curves modulo p has that form. Each new curve is a new chance. |

- n must be odd and at least 3. Remove small factors and perfect powers first,
  for example with `factor_with_bound`.
- b1 must be at least 2, and b1 and b2 below 1,099,540,988,100
  (`maximum_search_bound`). The second stage runs only when b2 is above b1.
  `first_sigma` must be at least 6.
- An argument outside these rules throws `std::invalid_argument`. The time
  grows with b1, b2, and the square of the length of n. One ECM curve with
  b1 = 11,000 and b2 = 1,900,000 took about 30 milliseconds on a 512-bit
  number.
- A large b2 needs much more memory. The second stage switches to polynomial
  arithmetic when b1 is at least 2,310, n has at most about 8,700 bits, and
  b2 - b1 is at least a minimum that grows with n: 10,000,000 for n of up to
  320 bits, up to 70,000,000 above 1,536 bits. That stage is much faster for
  a large b2 and plans for at most 256 MiB for each call. The largest peak
  measured was about 228 MiB, for one curve on a 512-bit number with
  b1 = 295,680 and b2 = 10^11. Each thread that runs a method at the same
  time can use that much. A smaller b2 - b1 needs only a few MiB.

#### Factoring from a multiple of lambda(n)

`factor_from_lambda_multiple(n, m)` factors n completely when m is a multiple
of lambda(n), the smallest e with a^e = 1 (mod n) for every a that shares no
factor with n. For a public key with public exponent e and private exponent d,
e * d - 1 is such a multiple, so a leaked private exponent reveals the primes.
This is Miller's method.

```cpp
// A test key. Never pass a real private key to the library, because it does not run in constant time.
const BigInteger p = BigInteger::power_of_two(61) - 1;
const BigInteger q = BigInteger::power_of_two(89) - 1;
const BigInteger e(65537);
const BigInteger private_exponent = *prime_capacitor::inverse_modulo(e, (p - 1) * (q - 1));

for (const FactorPart& part : prime_capacitor::factor_from_lambda_multiple(p * q, e * private_exponent - 1)) {
    std::cout << part.value.to_decimal() << '\n';
}
// Prints 2305843009213693951 (2^61 - 1), then 618970019642690137449562111 (2^89 - 1).
```

- Every part has `PartStatus::prime`. A large part counts as a prime power once
  every prime base up to Bach's bound, 2 * ln(part)^2, has failed to split it.
  That proof rests on the generalized Riemann hypothesis, which the 2026 proof
  made unconditional, as the [architecture page](architecture.md) explains.
- A part that is prime takes one power modulo the part for each prime base up
  to that bound, about 22,000 for a 512-bit part, so parts of thousands of
  bits take a long time.
- n or m of 0 throws `std::invalid_argument`, and so does an m that is not a
  multiple of lambda(n), when a base shows it.

#### Helpers modulo a large prime

`sqrt_mod_prime` and `two_squares_of_prime` take a `BigInteger` prime of up to
131,072 bits.

```cpp
const BigInteger m127 = BigInteger::power_of_two(127) - 1;

// 2^64 squared is 2^128, which leaves the remainder 2 modulo 2^127 - 1.
std::optional<BigInteger> root = prime_capacitor::sqrt_mod_prime(BigInteger(2), m127);  // 2^64

// 1,000,000,009 = 31400^2 + 3747^2
auto squares = prime_capacitor::two_squares_of_prime(BigInteger(1000000009));  // {31400, 3747}
```

| Function | Result |
|---|---|
| `sqrt_mod_prime(a, p)` | The smaller x of the two with x^2 = a (mod p), or no value when a is not a square modulo p |
| `two_squares_of_prime(p)` | x and y with x^2 + y^2 = p and x > y > 0, or no value when p leaves a remainder of 3 when divided by 4. For p = 2 the answer is {1, 1}. |

- Each function first proves that p is prime with `is_prime`, which takes most
  of the time for a large p: about 2 seconds for a 1,024-bit prime on one core
  with the AVX-512 IFMA instructions.
- A p that is not prime throws `std::invalid_argument`, and a p of more than
  131,072 bits throws `std::length_error`.
- Each answer is checked before it is returned.

### Combinatorial numbers

The header `prime-capacitor/structured-numbers.hpp`, which `prime-capacitor.hpp`
includes, knows three families of numbers. Each family is counted by an index n
that starts at 1.

| Family | Member with index n | First members |
|---|---|---|
| `CombinatorialFamily::central_binomial` | C(2n, n) = (2n)! / (n!)^2 | 2, 6, 20, 70, 252 |
| `CombinatorialFamily::catalan` | C(2n, n) / (n + 1) | 1, 2, 5, 14, 42 |
| `CombinatorialFamily::ternary_fuss_catalan` | C(3n, n) / (2n + 1) | 1, 3, 12, 55, 273 |

The library factors any member without a search, because Legendre's formula
gives the exponent of each prime. It can also tell from a value alone whether
the value is a member.

```cpp
#include <iostream>
#include <optional>

#include <prime-capacitor/prime-capacitor.hpp>

using prime_capacitor::BigInteger;
using prime_capacitor::CombinatorialFamily;

int main() {
    // 273 is the ternary Fuss-Catalan number with index 5.
    for (const prime_capacitor::CombinatorialMatch& match :
         prime_capacitor::recognize_combinatorial_number(BigInteger(273))) {
        std::cout << prime_capacitor::combinatorial_family_name(match.family) << ' ' << match.index << '\n';
    }
    // Prints "ternary_fuss_catalan 5". match.factors holds {3, 1}, {7, 1}, and {13, 1}.

    // The Catalan number with index 1,000, built from its prime powers, then recognized and factored.
    const BigInteger catalan = prime_capacitor::combinatorial_value(CombinatorialFamily::catalan, 1000);
    const prime_capacitor::CombinatorialFactorization member = prime_capacitor::factor_combinatorial_number(catalan);
    std::cout << catalan.bit_length() << " bits, " << member.matches.size() << " match, "
              << member.factorization.factors.size() << " distinct primes\n";
    // Prints "1985 bits, 1 match, 208 distinct primes".

    // 10,403 = 101 * 103 is not a member: 101 is above the bound of 28.
    const BigInteger other(10403);
    const prime_capacitor::CombinatorialFactorization result = prime_capacitor::factor_combinatorial_number(other);
    std::cout << result.matches.size() << " matches, bound " << prime_capacitor::combinatorial_factor_bound(other)
              << ", smallest prime " << result.factorization.factors.front().prime << '\n';
    // Prints "0 matches, bound 28, smallest prime 101".

    // 40,001 = 4 * 10^4 + 1 = (2 * 10^2 - 2 * 10 + 1)(2 * 10^2 + 2 * 10 + 1) = 181 * 221.
    const std::optional<prime_capacitor::SophieGermainSplit> split =
        prime_capacitor::split_sophie_germain(BigInteger(40001));
    std::cout << split->y.to_decimal() << ' ' << split->smaller.value.to_decimal() << ' '
              << split->larger.value.to_decimal() << '\n';
    // Prints "10 181 221". 181 has PartStatus::prime and 221 = 13 * 17 has PartStatus::composite.
}
```

| Function | Result |
|---|---|
| `recognize_combinatorial_number(value)` | Every member that equals the value, each with its family, its index, and its factorization. An empty list when there is none. |
| `combinatorial_factors(family, n)` | The factorization of the member with index n, found without building the member |
| `combinatorial_value(family, n)` | The member with index n, as a `BigInteger` |
| `combinatorial_factor_bound(value)` | Twice the bit length of the value, which is enough to factor any member completely |
| `factor_combinatorial_number(value)` | The matches and a factorization: the factors of the first match, or else `factor_with_bound` with the bound above |
| `maximum_combinatorial_index(family)` | The largest index whose member fits in a `BigInteger` |
| `combinatorial_family_name(family)` | The name of the family as text, such as `catalan` |
| `split_sophie_germain(value)` | The two parts of a value 4y^4 + 1, or no value. See the next section. |
| `split_aurifeuillean(value)` | The two parts of an Aurifeuillean value, or no value. See "Aurifeuillean numbers" below. |

- A match counts only when the member, built from its prime powers, equals the
  value exactly. So the recognizer never returns a wrong match.
- Each family has at most one member of each bit length. The value 1 is the
  Catalan and the ternary Fuss-Catalan number with index 1, and the value 2 is
  the central binomial coefficient with index 1 and the Catalan number with
  index 2. Among the indices up to 400, these are the only values with two
  matches.
- Every prime factor of a member above 1 is at most twice its bit length. So
  when `factor_combinatorial_number` returns a prime above
  `combinatorial_factor_bound(value)`, or a cofactor above 1, the value is
  proven not to be a member. The opposite does not hold: 10 = 2 * 5 has only
  small primes and is not a member.
- The largest index is 1,048,581 for central binomial coefficients, 1,048,591
  for Catalan numbers, and 761,259 for ternary Fuss-Catalan numbers. Each of
  those members has 2,097,152 bits, the capacity of a `BigInteger`.

The recognizer first compares the exponents of 2, 3, 5, 7, 11, and 13 in the
value with the exponents that each candidate member would have. This screen
rejects nearly every number that is not a member, so such a number costs only
microseconds. The table gives medians on one core of a 2026 Intel Xeon
processor, in a Release build with GCC 13.3, from the comments in the header.

| Call | Time |
|---|---|
| `recognize_combinatorial_number`, a random number of 1,000,000 bits that is not a member | 0.003 milliseconds |
| `recognize_combinatorial_number`, the ternary Fuss-Catalan number with index 400,000 (1,101,926 bits) | 20 milliseconds |
| `recognize_combinatorial_number`, any family at its largest index | 53 milliseconds |
| `recognize_combinatorial_number`, the slowest case measured: a value of 1,901,818 bits for which three candidates pass the screen | 125 milliseconds |
| `combinatorial_factors` at the largest index | 5 to 6 milliseconds |
| `combinatorial_value` at the largest index | About 50 milliseconds |
| `factor_combinatorial_number`, a random number of 1,000,000 bits that is not a member | About 1.8 seconds, and about 10 MB of memory beyond the number |

- A value of 0 throws `std::invalid_argument`. `recognize_combinatorial_number`
  never throws `std::length_error`, for any `BigInteger`.
- An index of 0, or a family that is not one of the three, throws
  `std::invalid_argument`. An index above `maximum_combinatorial_index(family)`
  throws `std::length_error`.

#### Numbers of the form 4y^4 + 1

Sophie Germain's identity splits 4y^4 + 1 into (2y^2 - 2y + 1)(2y^2 + 2y + 1), as
the [derivations](derivations.md#the-two-parts-of-4y4--1) page shows.
`split_sophie_germain(value)` returns y and the two parts when the value has this
form with y of at least 2. It returns no value for every other number, including
5, which is 4 * 1^4 + 1 but whose smaller part would be 1. The example above
splits 40,001.

The two parts share no factor, and the library checks that they multiply back to
the value. They are not proven prime. Each part has a status, as in `factor`:

| Size of the part | Status |
|---|---|
| Below 2^64 | `PartStatus::prime` or `PartStatus::composite`, from the exact 64-bit "is prime" |
| From 2^64 to 8,192 bits | `PartStatus::composite` when the part fails the strong probable-prime test to base 2, and `PartStatus::unknown` when it passes |
| Above 8,192 bits | `PartStatus::unknown` |

Pass a part with the status unknown to `is_prime` or `factor` to learn more.
The function throws only `std::bad_alloc` and `InternalError`. For y = 2^1024 + 1,
a value of 4,099 bits, the split took 3 milliseconds, with both parts tested. A
value near the capacity took about 0.7 seconds. Most other values are ruled out by
their remainders modulo 4, 16, 5, and 13, which took 0.1 milliseconds at 2,000,000
bits. The fourth root, which took 0.6 seconds at that size, is taken only for about
1.5 percent of the values that leave a remainder of 1 when divided by 4.

#### Aurifeuillean numbers

Some numbers factor for a purely algebraic reason, with no search at all,
because the polynomial they come from is a difference of two squares at that
argument. `split_aurifeuillean(value)` recognizes two such families from the
expanded integer and returns u and the two parts.

| Family | The value | Its two parts |
|---|---|---|
| `fifth_at_five` | x^4 + x^3 + x^2 + x + 1 with x = 5u^2 | (x^2 + 3x + 1) - 5u(x + 1) and (x^2 + 3x + 1) + 5u(x + 1) |
| `sixth_at_three` | y^2 - y + 1 with y = 3u^2 | 3u^2 - 3u + 1 and 3u^2 + 3u + 1 |

Each family meets a Cunningham column in one special case. When u is itself a
power of five, u = 5^j, the first family's value is
(5^(5(2j+1)) - 1) / (5^(2j+1) - 1), which is a 5^n - 1 entry; when u is a power
of three the second family's value is (3^(3(2j+1)) + 1) / (3^(2j+1) + 1), a
3^n + 1 entry. Most members have neither form, since u is any whole number. The
first family needs u of at least 1 and the second u of at least 2, since u = 1
there would make the smaller part 1.

This is worth doing because nothing else in the library finds these splits once
they grow. Every prime factor of such a number has order 5 or 6 for its base, so
a certified order is far too small for the square and cube bounds to fire, and
the two parts are a balanced pair, which is the case the elliptic curve search is
worst at. Measured on one core of a 2026 Intel Xeon processor:

| Value | `factor` on the whole value | Split first, then factor each part |
|---|---|---|
| 266 bits, first family, u = 2^32 + 1 | 1,306 ms, one part of 164 bits left unsettled | 234 ms, every part settled |
| 394 bits, first family, u = 2^48 + 1 | 1,665 ms, one part of 312 bits left unsettled | 158 ms, every part settled |

Those are two particular inputs, not a rule about width. The parts of a large
member can still have small prime divisors that the search finds at once, so
whether `factor` settles a member on its own depends on the number rather than
on its size. What the split always gives is the algebraic factorization, at a
cost that does not depend on how hard the parts are.

The split itself costs very little. A value is rejected by one division by
720,720 and six comparisons, which keeps about one odd number in 890 for the
first family and one in 250 for the second; only those reach a root. The two
parts share no factor, the library checks that they multiply back to the value,
and they carry the same statuses as the parts of `split_sophie_germain` above.
They are not proven prime: pass a part with the status unknown to `is_prime` or
`factor`. A part of a large member can be wider than `is_prime` accepts, so
check `part.value.bit_length()` against `maximum_big_integer_bits` first;
above that width `is_prime` throws `std::length_error`. `factor` takes a part
of any width, though it may leave it unresolved.

### Prime exponents of factorials and binomials

The header `prime-capacitor/valuations.hpp` gives the exponent of a prime p in a
number, which is the largest e for which p^e divides the number. It never builds
the number, so the number can be far too large to hold. Every input and answer
is an unsigned 64-bit integer.

```cpp
#include <cstdint>
#include <iostream>
#include <stdexcept>

#include <prime-capacitor/prime-capacitor.hpp>

int main() {
    std::cout << prime_capacitor::factorial_exponent(100, 5) << '\n';     // 24, so 100! ends in 24 zeros
    std::cout << prime_capacitor::binomial_exponent(100, 50, 3) << '\n';  // 4: 3^4 divides C(100, 50)
    std::cout << prime_capacitor::multiplicative_order_modulo_prime(2, 1093) << '\n';  // 364

    // [10^12]_3! has about 7.9 * 10^23 bits, but its exponent at 5 takes about a microsecond.
    std::cout << prime_capacitor::q_factorial_exponent(3, 1000000000000, 5) << '\n';  // 312499999997

    // The q-binomial coefficient with q = 2, n = 64, and k = 32 is a 1,026-bit number.
    std::cout << prime_capacitor::q_binomial_exponent(2, 64, 32, 7) << '\n';  // 2

    try {
        prime_capacitor::q_factorial_exponent(3, UINT64_MAX, 2);  // The answer does not fit in 64 bits.
    } catch (const std::overflow_error&) {
        std::cout << "overflow\n";
    }
}
```

| Function | Result |
|---|---|
| `factorial_exponent(n, p)` | The exponent of p in n!, by Legendre's formula |
| `binomial_exponent(n, k, p)` | The exponent of p in C(n, k), for k from 0 to n |
| `multiplicative_order_modulo_prime(a, p)` | The smallest r of at least 1 with a^r = 1 (mod p) |
| `q_factorial_exponent(q, n, p)` | The exponent of p in the q-factorial [n]_q! = R_1(q) R_2(q) ... R_n(q), where R_j(q) = 1 + q + ... + q^(j - 1) |
| `q_binomial_exponent(q, n, k, p)` | The exponent of p in the q-binomial coefficient [n]_q! / ([k]_q! [n - k]_q!) |

- Every function checks that p is prime with the exact 64-bit "is prime", and
  throws `std::invalid_argument` when it is not, including for 0 and 1. A k
  above n, a q below 2, and an a that p divides also throw
  `std::invalid_argument`.
- `q_factorial_exponent` throws `std::overflow_error` when the exact answer is
  above 2^64 - 1, as in the example. The answer of `q_binomial_exponent` always
  fits.
- The two q functions throw `std::length_error` only in an extreme case. It
  needs a power of p of more than 2^19 bits to divide q^r - 1, where r is the
  order of q modulo p, so it can happen only when r is above 8,192.
- For a large p, most of the time goes to factoring p - 1 to find an order.
  The table gives times on one core of a 2026 Intel Xeon processor, in a
  Release build with GCC 13, from the comments in the header.

| Call | Time |
|---|---|
| `factorial_exponent` | About 0.06 microseconds for p below 1,000, and 0.9 microseconds for p near 2^64 |
| `binomial_exponent` | About 0.14 microseconds for p below 1,000, and 0.9 microseconds for p near 2^64 |
| `multiplicative_order_modulo_prime`, p near 2^64 | A median of about 6 microseconds. The slowest of 20,000 calls took 1.9 milliseconds. |
| `q_factorial_exponent`, p near 2^64 | A median of about 9 microseconds. The slowest of 20,000 calls took 2.1 milliseconds. |
| `q_binomial_exponent`, p near 2^64 | A median of about 7 microseconds. The slowest of 20,000 calls took 0.8 milliseconds. |

The script `tools/check-valuation-values.py` recomputes the expected values that
the tests use for large inputs. The
[verification page](verification.md#check-script-for-the-prime-exponents) shows
how to run it.

### Numbers of the form b^n + c

The header `prime-capacitor/power-forms.hpp` works on b^n + c without building
the number. It uses arithmetic on 64-bit numbers only, so n can be any 64-bit
value, far beyond the capacity of a `BigInteger`.

```cpp
#include <cstdint>
#include <iostream>

#include <prime-capacitor/prime-capacitor.hpp>

using prime_capacitor::PowerFormSign;
using prime_capacitor::PrimeFactor;

int main() {
    // 2^3 - 10 = -2, which leaves the remainder 5 when divided by 7.
    std::cout << prime_capacitor::power_plus_constant_remainder(2, 3, -10, 7) << '\n';  // 5

    // 641 divides the Fermat number 2^32 + 1. The divisor comes first.
    std::cout << prime_capacitor::divides_power_plus_constant(641, 2, 32, 1) << '\n';  // 1

    // 10^(10^18) - 1 is written as 10^18 nines. It is divisible by 3^2 and not by 3^3.
    std::cout << prime_capacitor::exponent_in_power_minus_one(10, 1000000000000000000, 3) << '\n';  // 2

    // 1,093 is a Wieferich prime, so 1093^2 divides 2^364 - 1.
    std::cout << prime_capacitor::exponent_in_power_minus_one(2, 364, 1093) << '\n';  // 2

    // Every prime up to 2^28 that divides 2^67 - 1.
    for (const PrimeFactor& f :
         prime_capacitor::find_small_factors_of_power(2, 67, PowerFormSign::minus_one, std::uint64_t{1} << 28)) {
        std::cout << f.prime << '^' << f.exponent << '\n';  // 193707721^1
    }
}
```

| Function | Result |
|---|---|
| `power_plus_constant_remainder(b, n, c, m)` | (b^n + c) mod m, from 0 to m - 1, also when b^n + c is negative |
| `divides_power_plus_constant(m, b, n, c)` | `true` when m divides b^n + c. The divisor comes first, so the call reads "m divides b^n + c". |
| `exponent_in_power_minus_one(b, n, p)` | The exact exponent of the prime p in b^n - 1 |
| `exponent_in_power_plus_one(b, n, p)` | The exact exponent of the prime p in b^n + 1 |
| `find_small_factors_of_power(b, n, sign, limit)` | Every prime up to the limit that divides b^n - 1 (`PowerFormSign::minus_one`) or b^n + 1 (`PowerFormSign::plus_one`), with its exponent, in ascending order |

- These functions find factors and exact exponents. They never prove that
  b^n + c is prime, and they never show that every factor was found. The list
  from `find_small_factors_of_power` is complete for the primes up to the limit
  and says nothing about larger primes. Each prime in it is proven prime.
- c is a signed 64-bit integer. For the remainder and the divisibility check,
  b and n can be any value, b^0 is 1 even for b = 0, and m must be at least 1.
- The exponent functions need b of at least 2, n of at least 1, and a prime p.
  The search needs b of at least 2, n of at least 1, and a limit of at least 2.
  An argument outside these rules throws `std::invalid_argument`. The exponent
  functions and the search throw `std::length_error` only in the extreme case
  of an exponent above about 2^20 / log2(p).
- The exponents come from the lifting-the-exponent lemma, which the
  [derivations](derivations.md) page works out. The search tries only
  the numbers that a prime factor can be, from the order of b modulo the prime.
  For 2^n + 1 whose exponent is a multiple of 4, every prime factor is 1
  modulo twice the order, so the search steps by twice the order and tries
  half as many numbers. The Fermat numbers 2^(2^j) + 1 with j of at least 2
  are the best known of those exponents, not the only ones. For b = 2 and an odd n it also skips the numbers outside the two
  classes modulo 8 that a prime factor must lie in.

The times below come from the comments in the header, measured on one core of a
2026 Intel Xeon processor in a Release build with GCC 13.

| Call | Time |
|---|---|
| `power_plus_constant_remainder` with n = 2^64 - 1 | About 0.28 microseconds for the odd modulus 2^64 - 59, and 0.42 microseconds for the even modulus 2^64 - 2 |
| `exponent_in_power_minus_one` with n = 2^64 - 1 | 0.6 to 1.1 microseconds when p does not divide the number, and 2.5 to 4 microseconds when it does |
| `find_small_factors_of_power(2, 67, minus_one, 2^30)` | 0.058 seconds. It finds 193,707,721. |
| `find_small_factors_of_power(2, 67, minus_one, 10^12)` | 39 seconds. It finds both prime factors of 2^67 - 1. |
| `find_small_factors_of_power(2, 1277, minus_one, 2^36)` | 0.26 seconds. It finds no prime. |
| `find_small_factors_of_power(10, 15015, minus_one, 2^26)` | 0.29 seconds |

The time of the search grows with the limit, which can be any 64-bit value. If
the limit comes from a user of your program, check it against a maximum of your
own first. The [research page](research-factoring.md#divisibility-of-bn--c-without-expanding-it)
explains where these methods come from.

### Public key audit

The header `prime-capacitor/key-audit.hpp` looks for known weaknesses in public
moduli. The command-line tool `prime-capacitor-audit-keys` runs the same audit
on a file. The how-to page on [auditing public keys](how-to/audit-public-keys.md)
shows how to use the tool, and describes each check and what it costs.

> **Warning:** give these functions public values only. They do not run in
> constant time, so someone who measures the time could learn a private key or
> a prime factor of a modulus in use. A factor that a check finds reveals the
> private key of that modulus, so treat it as a secret.

```cpp
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include <prime-capacitor/prime-capacitor.hpp>

using prime_capacitor::BigInteger;

int main() {
    // Synthetic moduli for the example. The first two share the prime p.
    const BigInteger p = prime_capacitor::next_prime(BigInteger::power_of_two(256) / BigInteger(3));
    const BigInteger q = prime_capacitor::next_prime(BigInteger::power_of_two(256) / BigInteger(5));
    const BigInteger r = prime_capacitor::next_prime(BigInteger::power_of_two(256) / BigInteger(7));
    const BigInteger s = prime_capacitor::next_prime(BigInteger::power_of_two(256) / BigInteger(11));
    const BigInteger t = prime_capacitor::next_prime(BigInteger::power_of_two(256) / BigInteger(13));
    const std::string text =
        "# Public moduli, one per line\n" + (p * q).to_decimal() + "\n" + (p * r).to_decimal() + "\n" +
        (s * t).to_decimal() + "\n";

    const prime_capacitor::ModulusList list = prime_capacitor::read_moduli(text);
    for (const prime_capacitor::ModulusInputError& error : list.errors) {
        std::cerr << error.message << '\n';
    }
    std::vector<BigInteger> moduli;
    for (const prime_capacitor::ModulusLine& line : list.moduli) {
        moduli.push_back(line.modulus);
    }

    for (const prime_capacitor::ModulusAudit& audit : prime_capacitor::audit_moduli(moduli)) {
        for (const prime_capacitor::KeyFinding& finding : audit.findings) {
            std::cout << "line " << list.moduli[audit.index].line_number << ": "
                      << prime_capacitor::key_check_name(finding.check) << '\n';
        }
    }
    // Prints "line 2: shared_prime" and "line 3: shared_prime". The modulus on line 4 has no finding.

    // Two primes that differ by about 2^20 are found by Fermat's method.
    const BigInteger close = prime_capacitor::next_prime(p + BigInteger::power_of_two(20));
    const std::optional<BigInteger> factor = prime_capacitor::find_close_prime_factor(p * close, 1u << 20, 24);
    std::cout << (factor && *factor == p) << '\n';  // 1
    std::cout << prime_capacitor::has_roca_fingerprint(p * q) << '\n';  // 0
}
```

| Function | Result |
|---|---|
| `read_moduli(text)` | The moduli in the text, one per line, each with its line number, a message for each of the first 100 lines that could not be read, and a count of all the lines that could not be read |
| `parse_modulus(text)` | One modulus from the text of one line |
| `audit_moduli(moduli, options)` | One entry for each modulus, in the order of the list, with its findings. Without options it uses the defaults. |
| `batch_gcd(numbers)` | For each number, the greatest common divisor of it and the product of all the other numbers |
| `has_roca_fingerprint(modulus)` | `true` when the modulus has the fingerprint of the ROCA weakness (CVE-2017-15361) |
| `find_close_prime_factor(n, fermat_steps, exponent_window_bits)` | A factor of n when its two largest factors are close together, or no value |
| `key_check_name(check)` | The name of a check as text, such as `shared_prime` |

Each line of the text holds one modulus in decimal digits, or `0x` or `0X`
followed by hexadecimal digits. Spaces and tabs around the number are allowed,
and lines that are blank or start with `#` are skipped. The value must be at
least 3. A line that cannot be read adds an error of the form "line N: reason",
and reading goes on, so one pass reaches every bad line. `ModulusList::errors`
keeps the first `maximum_audit_stored_errors` messages, which is 100, and
`ModulusList::error_count` counts every bad line. No message holds any part of
the line.

A finding is a weakness that the library proved or recognized. A modulus with no
finding is not proven safe, because only the listed weaknesses are checked.

`KeyFinding::factor`, when the check set it, holds a divisor of the modulus
above 1 and below the modulus itself. It is not always prime. The `close_primes`
check returns the square root of a perfect square, so 81 gives 9, and the factor
of a `shared_prime` finding is a batch greatest common divisor, which is a
multiple of every prime the two moduli share. The moduli 105 and 165 give 15.

`KeyAuditOptions` sets which checks run and how much work each one does.

| Option | Default | Meaning |
|---|---|---|
| `small_factor_bound` | 65,536 | Trial division by the primes up to this bound. 0 turns it off; otherwise from 2 to 2^24. |
| `primality_check` | `true` | The test that shows that a modulus is composite |
| `shared_prime_check` | `true` | Batch greatest common divisors across the list |
| `roca_check` | `true` | The ROCA fingerprint, for moduli of 512 bits or more |
| `fermat_steps` | 2^20 (1,048,576) | Steps of Fermat's method, from 0 (off) to 2^32 |
| `exponent_window_bits` | 24 | The size of the exponent window, from 0 (off) to 40 bits. It takes 16 MiB of memory at 40 bits. |
| `p_minus_1_b1`, `p_minus_1_b2` | 0 (off) | The bounds of Pollard's p - 1 method |
| `p_plus_1_b1`, `p_plus_1_b2`, `p_plus_1_seeds` | 0 (off), 0, 3 | The bounds of Williams' p + 1 method, and its number of starting values, from 1 to 10 |
| `ecm_b1`, `ecm_b2`, `ecm_curves`, `ecm_first_sigma` | 0 (off), 0, 0, 6 | The bounds of the elliptic curve method, the number of curves, and the first curve parameter, which must be at least 6 |
| `progress` | Empty | A function that `audit_moduli` calls to report progress |

The bounds of the three searches follow the rules of
[finding one factor](#finding-one-factor): b1 of at least 2, and b1 and b2 below
`maximum_search_bound`. The second stage runs when b2 is above b1.

| Limit | Value |
|---|---|
| Bits in one modulus, `maximum_audit_modulus_bits` | 16,384 |
| Moduli in one text or one call, `maximum_audit_modulus_count` | 1,048,576 (2^20) |
| Sum of the bit lengths in one call, `maximum_audit_total_bits` | 2^28, for example 131,072 moduli of 2,048 bits |
| Bytes in one line, `maximum_audit_line_length` | 8,192, not counting the line ending |
| Other moduli that one finding lists, `maximum_audit_related_moduli` | 10 |
| Errors that `read_moduli` keeps, `maximum_audit_stored_errors` | 100. It counts the rest. |

- `read_moduli` throws only `std::bad_alloc`. A bad line becomes an error in its
  answer.
- `parse_modulus` throws `InvalidNumberError` for text that is not a modulus or
  a value below 3, and `std::length_error` for a line or a value above its limit.
- `audit_moduli` checks its options before it starts. It throws
  `std::invalid_argument` for an option outside its range, whose message names
  the option, or for a modulus below 3, and `std::length_error` when the list
  breaks a limit. It also passes on whatever the progress function throws.
- The settings of the p - 1, p + 1, and elliptic curve searches are checked
  only when that search is on, which means that its `b1` is not 0. Their bounds,
  `p_plus_1_seeds`, `ecm_curves`, and `ecm_first_sigma` are all in that group.
  With the default options and `p_plus_1_seeds` set to 0,
  `audit_moduli({BigInteger(15)}, options)` returns one entry and throws
  nothing, because the p + 1 method is off.
- Every factor is checked to divide its modulus before it is returned.
  `InternalError` means a defect in the library.

With the default options, a 2,048-bit modulus took about 0.03 seconds, plus its
share of the batch greatest common divisors, which took about 1 second for 1,000
such moduli and 37 seconds for 10,000. The
[how-to page](how-to/audit-public-keys.md#cost-and-limits) lists the other
measured times.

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
a status and store the prime through a pointer. The functions for combinatorial
numbers, prime exponents, numbers of the form b^n + c, and the public key audit
have no C functions.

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

Strict mode for large numbers has its own three functions, which take a
thread count like the `_threads` functions. They return `PC_NO_PROOF` when no
proof that strict mode allows decides the number, and then change no output.
The functions without `_strict` never return `PC_NO_PROOF`.

```c
status = pc_is_prime_strict_decimal(digits, strlen(digits), 4096, PC_ALL_PROCESSORS, &prime);
if (status == PC_NO_PROOF) {
    /* No proof decided the number. Standard mode still gives an exact answer. */
    status = pc_is_prime_decimal(digits, strlen(digits), 4096, &prime);
}
```

The proofs and the checker are in C too. `pc_prove_prime_ecpp_decimal` calls
your function once with the certificate when the answer is
`PC_PROOF_PRIME`; the text stays valid only during that call.

```c
static void save_certificate(const char *text, size_t text_length, void *user_data) {
    fwrite(text, 1, text_length, (FILE *)user_data);
}

pc_proof_result result = PC_PROOF_UNKNOWN;
FILE *file = fopen("certificate.txt", "wb");
if (file != NULL) {
    status = pc_prove_prime_ecpp_decimal(digits, strlen(digits), 4096, PC_ALL_PROCESSORS, 1, save_certificate,
                                         file, &result);
    fclose(file);
}

/* certificate_text and certificate_length hold a certificate that your program read. */
bool valid = false;
pc_certificate_problem problem = PC_CERTIFICATE_VALID;
uint64_t line = 0;
status = pc_check_certificate(certificate_text, certificate_length, digits, strlen(digits), 4096, &valid, &problem,
                              &line);
if (status == PC_OK && !valid) {
    printf("Line %" PRIu64 ": %s\n", line, pc_certificate_problem_message(problem));
}
```

`pc_check_certificate` returns `PC_OK` whenever the check ran, whatever the
verdict, and stores the verdict in `valid`, `problem` and `line`. A
certificate larger than `PC_CERTIFICATE_MAX_BYTES` (32 MiB) is a verdict too:
`valid` is false and `problem` is `PC_CERTIFICATE_TOO_LARGE`.

To factor a large number from C, call `pc_factor_decimal`. It factors the
number as the C++ `factor` does, then calls your function once for each part,
in ascending order, with the digits, the exponent, and the status. Fill a
`pc_factor_options` with `pc_factor_options_default` to change the options, or
pass `NULL` for the defaults. The largest number of bits you can accept is
`PC_BIG_INTEGER_CAPACITY_BITS` (2,097,152), and a buffer of
`PC_CAPACITY_DECIMAL_BUFFER_SIZE` characters holds any such number in decimal.

```c
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include <prime-capacitor/prime-capacitor.h>

static int print_part(const char *digits, size_t digit_count, uint32_t exponent, pc_part_status status,
                      void *user_data) {
    (void)digit_count;
    (void)user_data;
    printf("%s^%" PRIu32 " %s\n", digits, exponent, status == PC_PART_PRIME ? "prime" : "not proven prime");
    return 0; /* 0 asks for the next part, and any other value stops the run. */
}

int main(void) {
    const char *digits = "35860470479291368341261"; /* 3^5 * (2^67 - 1) */
    pc_factor_options options;
    pc_factor_options_default(&options);
    options.search_digits = 25;

    pc_status status = pc_factor_decimal(digits, strlen(digits), 1024, &options, print_part, NULL);
    if (status != PC_OK) {
        printf("%s\n", pc_status_message(status));
    }
    return 0;
}
```

The program prints `3^5 prime`, `193707721^1 prime`, and `761838257287^1 prime`.
The status is one of `PC_PART_PRIME`, `PC_PART_COMPOSITE`, and
`PC_PART_UNKNOWN`, with the meanings in the
[C++ section](#full-factoring-with-statuses). Your function is called only after
the whole factorization is done, and the digits stay valid only during the
call.

`pc_factor_options` carries its own size in `struct_size`, which
`pc_factor_options_default` writes for you. Always call that function before
you change a field. A struct whose size the library does not know is refused
with `PC_INVALID_ARGUMENT` rather than read as if it were this version's, so a
later release can add a field without any program reading the wrong bytes.

#### A certified order from C

A certified order is something you know about a number's prime factors before
you know the factors. The [C++ section](#certified-orders) says what a claim is
and what one is worth. In C you build a list, name it in the options, and free
it after the call.

```c
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include <prime-capacitor/prime-capacitor.h>

/* The same print_part as above. */
static int print_part(const char *digits, size_t digit_count, uint32_t exponent, pc_part_status status,
                      void *user_data) {
    (void)digit_count;
    (void)user_data;
    printf("%s^%" PRIu32 " %s\n", digits, exponent, status == PC_PART_PRIME ? "prime" : "not proven prime");
    return 0;
}

int main(void) {
    /* p is q * q + q + 1, and q and p are both prime. The base has order q
       modulo p, so every prime factor of p is 1 more than a multiple of q,
       and p is too small to hold two numbers like that. */
    const char *p = "1208925823378257479512657";
    const char *base = "514519148785336698796061";
    const char *q = "1099511629487";
    const char *order_primes[1] = {NULL}; /* q is prime, so it is its own only prime divisor. */
    pc_certified_orders *orders = NULL;
    pc_factor_options options;
    pc_status status;

    order_primes[0] = q;
    if (pc_certified_orders_create(&orders) != PC_OK) {
        return 1;
    }
    if (pc_certified_orders_add(orders, base, strlen(base), q, strlen(q), order_primes, NULL, 1) != PC_OK) {
        pc_certified_orders_destroy(orders);
        return 1;
    }

    pc_factor_options_default(&options);
    options.search_digits = 0;      /* No elliptic curve search at all. */
    options.maximum_proof_bits = 0; /* No primality proof either. */
    options.certified_orders = orders;

    status = pc_factor_decimal(p, strlen(p), 128, &options, print_part, NULL);
    if (status != PC_OK) {
        printf("%s\n", pc_status_message(status));
    }
    pc_certified_orders_destroy(orders);
    return 0;
}
```

The program prints `1208925823378257479512657^1 prime`. Nothing else in that
call could have proven it: the search is off and the proof budget is zero.

Pass the lengths of the prime divisors in a seventh argument when your text
does not end with a null character, in the same order as the texts. A list
holds at most `PC_MAX_CERTIFIED_ORDERS` claims. The library proves each claim
again against every part, so a claim that is wrong for your number costs a few
modular powers and changes no answer. A claim the library refuses, such as one
whose list of prime divisors is incomplete, makes `pc_factor_decimal` return
`PC_INVALID_ARGUMENT`; the list itself accepts it, because the one check runs
where the factoring runs.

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
| `pc_is_prime_strict_decimal`, `pc_next_prime_strict_decimal`, `pc_prev_prime_strict_decimal` | The three operations for large numbers in strict mode, with a thread count. They can return `PC_NO_PROOF`. |
| `pc_prove_prime_apr_cl_decimal`, `pc_prove_prime_ecpp_decimal` | The APR-CL and ECPP proofs, with results in a `pc_proof_result` |
| `pc_check_certificate`, `pc_certificate_problem_name`, `pc_certificate_problem_message` | The certificate checker and the name and sentence of each problem |
| `pc_threads_supported` | Whether the library was built with thread support |
| `pc_count_primes_u64`, `pc_count_primes_between_u64`, `pc_nth_prime_u64` | Prime counts and the n-th prime |
| `pc_factor_u64`, `pc_factor_range_u64`, `pc_prime_power_u64` | Factoring, with results in `pc_prime_factor` entries |
| `pc_factor_decimal`, `pc_factor_options_default` | Factoring of a large number given as decimal text, with options in a `pc_factor_options` |
| `pc_certified_orders_create`, `pc_certified_orders_add`, `pc_certified_orders_count`, `pc_certified_orders_destroy` | A list of certified orders for `pc_factor_decimal` |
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
| `PC_BUFFER_TOO_SMALL` | The result does not fit in your buffer. | For decimal text, pass a buffer of `PC_DECIMAL_BUFFER_SIZE` characters. For `pc_factor_u64`, pass an array with the number of `pc_prime_factor` entries reported in `*count`. |
| `PC_NO_PROOF` | Only from the three strict decimal functions: no proof that strict mode allows decided the number. | Use the function without `_strict` for an exact answer from standard mode, or accept that this number has no strict answer. |

Read the result variables on `PC_OK`. On `PC_BUFFER_TOO_SMALL`, `pc_factor_u64`
also sets `*count` to the number of factor entries needed. You can query that
count by passing a null factor array and zero capacity.

In C++, `prime_capacitor::ProofNotFoundError` maps to `PC_NO_PROOF`. Strict
mode throws it for a `BigInteger` of 2^64 and above when neither APR-CL nor
ECPP decides the number; the section on
[strict mode for large numbers](#strict-mode-for-large-numbers) says when
that happens. `prime_capacitor::InternalError` is the exception that maps to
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
- In the bounded-base test, base 2 and the first group of bases always run on
  the calling thread. The group holds the next 4 bases, or 8 on a processor
  with AVX-512 IFMA. Nearly every composite number fails one of them, so it
  never starts a thread. Numbers below 2^64 always run on the calling thread.
- APR-CL shares its pairs of primes among the threads, and ECPP shares the
  steps of its certificate. Both give the same answer, and ECPP the same
  certificate, for every thread count.
- The call starts its threads and stops them before it returns. If the system
  cannot start a thread, the call uses the threads it has.
- A library built with `-DPRIME_CAPACITOR_ENABLE_THREADS=OFF` runs every count
  on the calling thread. `pc_threads_supported()` returns `false` then.

On a shared cloud computer with 4 cores and the AVX-512 IFMA instructions,
measured on 2026-12-02, a 512-bit prime took 0.092 seconds with 1 thread and
0.029 seconds with 4 threads, with the bounded-base test. A 1,024-bit prime
took 1.34 seconds with 1 thread and 0.38 seconds with 4 threads, and a
2,048-bit prime 17 seconds and 4.5 seconds, with APR-CL. The
[benchmarks page](benchmarks.md) has the full table, and the times without
IFMA.

### Limits

- Inputs are unsigned 64-bit integers or large numbers. The three operations
  and the helpers modulo a large prime accept up to 131,072 bits. Arithmetic
  and factoring accept up to 2,097,152 bits. Negative numbers are not accepted
  as large numbers.
- The prime exponent functions take unsigned 64-bit inputs. For the remainder
  and divisibility functions on b^n + c, `b`, `n`, and `m` are unsigned 64-bit
  integers, and `c` is a signed 64-bit integer. The exponent `n` can be any
  unsigned 64-bit value. The key audit accepts moduli of up to 16,384 bits.
- APR-CL accepts up to 4,096 bits and ECPP up to 16,384 bits. A certificate
  may have at most 32 MiB, lines of at most 5,000 bytes, numbers of at most
  4,933 digits, and at most 2^28 units of work, as the
  [certificate format page](certificate-format.md#work-and-time) defines.
- The code does not run in constant time. Do not use it on numbers that must
  stay secret, such as cryptographic keys. This includes the factoring
  functions, the helpers modulo a prime, and the key audit, which must be given
  public moduli only.
- The library reads no files, writes no files, and uses no network.

### Conclusion

You can now build the library, call the three operations from C++ or C,
choose between standard and strict mode, prove large numbers prime with APR-CL
or ECPP and check their certificates, do arithmetic on and factor large
numbers, recognize combinatorial numbers, find prime exponents without building
a number, and audit public moduli. To audit keys from the command line, read
the how-to page on [auditing public keys](how-to/audit-public-keys.md). To learn
how the answers are computed and what their correctness rests on, read the
[architecture page](architecture.md). For measured speed and the checks behind
the library, read the [verification and benchmarks page](verification.md).

### Additional resources

- [Architecture](architecture.md)
- [Primality certificate format](certificate-format.md)
- [Checking a primality certificate](how-to/check-a-certificate.md)
- [Verification and benchmarks](verification.md)
- [Auditing public keys](how-to/audit-public-keys.md)
- [Research on factoring](research-factoring.md)
- [Factoring, modular tools, and proofs](factoring-and-proofs.md)
- [Exact library design](exact-library.md)
- [Documentation index](README.md)
- [CMake](https://cmake.org/): the build tool the project uses.

[Back to project README](../README.md)
