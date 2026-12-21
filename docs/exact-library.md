<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Design of the exact library

[Back to project README](../README.md)

This page explains how the exact library answers three questions about an integer: whether it
is prime, what the previous prime is, and what the next prime is. It covers the two ways the
library finds an answer, the evidence each answer rests on, how large numbers are handled, and
the C interface. It is written for people who build on the library or review it. The
[roadmap](roadmap.md) covers the project's other work areas.

### The three operations

Every answer is exact. The library never returns a "probably prime" guess.
The 64-bit C++ functions take `std::uint64_t`. If you pass a negative integer,
C++ converts it to an unsigned value before the call. The decimal functions in
the C interface return `PC_INVALID_NUMBER` for text with a leading minus sign.

| Operation | Result | Special cases |
|---|---|---|
| Is prime | True when n is prime | 0 and 1 give false. |
| Next prime | The smallest prime greater than n | For n below 2 the result is 2. The 64-bit version reports "no result" for n of 18,446,744,073,709,551,557 or more, because the next prime does not fit in 64 bits. |
| Previous prime | The largest prime less than n | There is no result for n of 2 or less. |

The two searches use strict comparisons, which matches the GNU Multiple Precision library
(GMP), so the next prime after 7 is 11 and the previous prime before 7 is 5.

The library does not run in constant time. Do not use it on numbers that must stay secret,
such as cryptographic keys.

### Two ways to answer

For small inputs the library looks the number up in a prime table. For larger inputs it runs a
primality test.

#### Prime table

The prime table is a bitmap of the primes below a table limit. It stores one byte for every 30
integers, where each bit stands for one of the 8 numbers in that block that are not divisible
by 2, 3, or 5.

- The built-in table has a limit of 1,048,590, which is 2^20 rounded up to a
  multiple of 30. It covers values below that limit and takes about 35 KB.
- A larger table is optional, and the caller chooses its limit. A limit of 10^9 takes 33 MB,
  and a limit of 2^32 takes 143 MB.
- A sieve builds the table in memory the first time it is needed. The library ships no table
  data and writes no tables to disk.
- Inside the table, "is prime" is one lookup, and the two searches scan for the nearest set bit.

#### Fixed-base test for inputs below 2^64

At or above the table limit, the standard 64-bit test uses seven fixed Miller-Rabin bases: 2,
325, 9375, 28178, 450775, 9780504, and 1795265022. This set gives the correct answer for every
input below 2^64.

- Trial division by a few small primes runs first and rejects most composite numbers.
- The test multiplies two 64-bit numbers into a 128-bit result. Standard C++ has no 128-bit
  type, so the core has three code paths: the `unsigned __int128` type in GCC and Clang,
  intrinsics in the Microsoft compiler, and a portable fallback. Tests cover all three.
- For inputs below 4,759,123,141 the three bases 2, 7, and 61 are enough, which is an optional
  speedup.
- The searches step through the numbers not divisible by 2, 3, or 5 and test each one. The
  largest gap between primes below 2^64 is 1,550, so a search that goes further stops and
  reports an internal error.

#### Bounded-base test for inputs of any size

The bounded-base test is the Miller-Rabin test with every prime base up to `ln(n)^2`, where
`ln` is the natural logarithm, for n of at least 3,000, and up to `2 * ln(n)^2` below 3,000.
Eric Bach proved in 1990 that the larger bound is correct for every n if the generalized
Riemann hypothesis (GRH) is true. Lamzouri, Li, and Soundararajan proved in 2015 (Mathematics
of Computation 84, Theorem 1.1(2)), under the same condition, that for n of at least 3,000 with
no prime factor up to `ln(n)^2`, every proper subgroup of the units modulo n misses some prime
up to `ln(n)^2`. The bases that a composite n passes lie in a proper subgroup, so n fails one
of the bases. If n has a prime factor up to `ln(n)^2`, that prime is a base, and a base that
shares a factor with n always fails. The 2026 proof of GRH for Dirichlet L-functions removes
the condition from both theorems.

The test has two uses. It proves primality for integers of 2^64 and above, and it serves as an
independent check on the fixed-base test. The test suite uses it this way, and the library
offers it as an optional strict mode for 64-bit inputs.

The number of bases grows with the size of the input. The library computes the limit from the
bit length of n, as `bits^2 * 0.480453014` rounded down, where 0.480453014 is `ln(2)^2`
rounded up. The table shows the limit and the number of prime bases, counting base 2, for each
size. Bach's bound is shown for comparison; the library uses it only below 3,000.

| Input size | Limit from `ln(n)^2` | Prime bases to try | Limit from `2 * ln(n)^2` | Prime bases with Bach's bound |
|---|---|---|---|---|
| 64 bits | 1,967 | 297 | 3,935 | 546 |
| 128 bits | 7,871 | 993 | 15,743 | 1,836 |
| 256 bits | 31,486 | 3,388 | 62,973 | 6,316 |
| 512 bits | 125,947 | 11,816 | 251,895 | 22,194 |
| 1,024 bits | 503,791 | 41,816 | 1,007,582 | 79,060 |
| 2,048 bits | 2,015,165 | 149,999 | 4,030,331 | 285,150 |
| 4,096 bits | 8,060,663 | 543,589 | 16,121,327 | 1,038,400 |

The sharper bound cuts the number of bases by a little less than half.

### Evidence behind each answer

| Method | Inputs | Correctness rests on |
|---|---|---|
| Prime table | Below the table limit | The sieve of Eratosthenes, which has an elementary proof, and tests of this implementation |
| Fixed-base test | Below 2^64 | A complete list of base-2 pseudoprimes below 2^64, computed by Jan Feitsma and arranged by William Galway |
| Bounded-base test | Any size | The theorem of Lamzouri, Li, and Soundararajan for n of at least 3,000, Bach's theorem below that, and the 2026 proof of GRH. The GRH proof is checked in Lean. An outside project reports a Lean proof of Bach's theorem, which this project has not yet reviewed. This project has not checked whether a Lean proof of the sharper theorem exists. |
| Lucas-Lehmer test, Proth's theorem and the pair check | Mersenne numbers of 2^64 and above, and k * 2^m + 1 with k odd and k < 2^(2m) | Proven theorems that need no unproven hypothesis. Proth's theorem covers k < 2^m. Above it the same power shows every prime factor is 1 modulo 2^m, and the pair check of Brillhart, Lehmer and Selfridge (1975) rules out the one factorization that leaves |
| APR-CL and ECPP | Large numbers, in strict mode and for certificates | Proven theorems that need no unproven hypothesis |
| Search limit of 1,550 | Below 2^64 | An exhaustive search for prime gaps below 2^64 |

The pseudoprime list was checked in 2009 with independently written code that used the same
algorithm, and the work was never formally published. The seven-base set is widely used and no
error is known. The bounded-base test rests on different evidence, which is why the library uses
it as a second check.

### Large numbers

The library answers the three questions for large numbers up to 131,072 bits. The `BigInteger`
class itself holds up to 2,097,152 bits, which the arithmetic and factoring tools use.

- C++ has no built-in big integers, so the core has its own in `src/big-integer.cpp`,
  `src/big-number-arithmetic.cpp`, and `src/big-arithmetic.hpp`. This keeps the library free of
  dependencies and lets the continuous integration workflow build and test it on every platform.
- Numbers below 2^64 that arrive as large numbers use the 64-bit code.
- "Is prime" runs trial division, then the exact tests for Mersenne numbers (the Lucas-Lehmer
  test) and numbers k * 2^m + 1 with k < 2^(2m) (Proth's theorem and the pair check), and then
  the bounded-base test, or APR-CL from 768
  to 4,096 bits in standard mode, where it is faster. Almost every composite number fails at the
  first base, so composites are rejected quickly. In strict mode the library proves large numbers
  with APR-CL and ECPP instead of the bounded-base test, as the
  [architecture page](architecture.md) explains.
- The bounded-base test builds its list of bases in chunks of 64-bit values, so it stays exact
  at every size up to 131,072 bits. Callers can spread it over several threads, and the answer is
  the same for every thread count. On x86-64 processors with the AVX-512 IFMA instructions, it
  tests 8 bases at once, which makes primes of 128 to 2,048 bits about 5 times as fast.
- "Next prime" sieves a range of candidates with the odd primes below 4,096 and tests the
  survivors with base 2. The first survivor that passes then goes through the full proof for its
  mode and size. Every number skipped on the way is proven composite, by the sieve or by a failed
  test. The search always ends because primes are unbounded.
- Cost grows quickly with size, because both the number of bases and the cost of each base grow.
  The [usage page](usage.md) has the measured times.
- Callers choose a maximum input size, with a default of 1,024 bits, so one huge input cannot
  keep a service busy for hours.

### C interface

The C interface has these functions for the three operations. The searches return a status
instead of true or false, so a caller can tell "no result" apart from a null pointer and from an
internal error. The [usage page](usage.md) lists the rest of the interface.

```c
bool pc_is_prime_u64(uint64_t n);

/* Returns PC_NO_RESULT when no prime above n fits in 64 bits. */
pc_status pc_next_prime_u64(uint64_t n, uint64_t *result);

/* Returns PC_NO_RESULT when there is no prime below n. */
pc_status pc_prev_prime_u64(uint64_t n, uint64_t *result);
```

### Automated checks

- Edge values: 0, 1, 2, 3, and the values next to 2^32, 2^53, 2^63, and 2^64.
- Every integer below 2^32: the fixed-base test must agree with a sieve.
- Table and test: both must give the same answer wherever both apply.
- Fixed-base and bounded-base tests: both must give the same answer on random 64-bit inputs and
  on known hard inputs.
- Every base-2 strong pseudoprime below 2^64 from the Feitsma and Galway list, all 31,894,014 of
  them: the fixed-base test must reject each one.
- Known prime gaps, including the gap of 1,550 after 18,361,375,334,787,046,697.
- Shared test vectors: one file of inputs and expected results that every language version must
  pass.
- Invalid input: non-integers and out-of-range values are rejected with a clear error.
- C++ builds run with sanitizers for memory errors and undefined behavior, and with a fuzzer.

The [verification page](verification.md) lists the runs and the command that repeats them.

### Security and limits

- Treat every input as untrusted. The library checks type and range before doing any work, and
  rejects values it cannot represent exactly.
- The larger table's limit is checked against a maximum, and a failed memory request is reported
  as an error.
- Big-number calls accept a maximum input size, so a service that takes numbers from users cannot
  be made to run for hours by one huge input.
- The code is not constant time.
- The library has no network access, reads no files, and writes no files.
- The core has no required dependencies.

### Other language versions

The C++ core defines the behavior, and the Python scripts `tools/generate-test-vectors.py` and
`tools/generate-big-test-vectors.py` produce the shared [test vectors](datasets.md) that every
language version must pass. Versions for Python, JavaScript, Rust, R, and Lua are planned as
separate repositories that reuse those vectors. The [roadmap](roadmap.md) tracks that work.

### Conclusion

You now know how the library answers the three questions, the evidence each answer rests on, and
how it handles large numbers. To use the library, read the [usage page](usage.md). To see how the
code is laid out, read the [architecture page](architecture.md).

### Additional resources

- [Roadmap](roadmap.md)
- [Factoring, modular tools, and proofs](factoring-and-proofs.md)
- [Usage of the C++ library](usage.md)
- [Architecture of the C++ library](architecture.md)
- [Verification and benchmarks](verification.md)
- [Datasets](datasets.md)
- [Documentation index](README.md)
- [Explicit bounds for primality testing and related problems](https://doi.org/10.1090/S0025-5718-1990-1023756-8):
  Bach's 1990 paper with the `2 * ln(n)^2` bound.
- [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/pdf/1309.3595):
  the paper by Lamzouri, Li, and Soundararajan with the `ln(n)^2` bound that the bounded-base
  test uses.
- [Lean verification of the Riemann Hypothesis](https://leanprover-community.github.io/blog/posts/riemann-hypothesis/):
  the statement from the Lean and Mathlib communities certifying the 2026 proof.
- [grh-miller](https://github.com/amrehan/grh-miller): the outside Lean project that reports a
  proof of Bach's theorem.
- [Site that records the best known Miller-Rabin base sets](https://miller-rabin.appspot.com/):
  the source of the seven-base set.
- [Tables of pseudoprimes and related data](https://www.cecm.sfu.ca/Pseudoprimes): the Feitsma
  and Galway list of base-2 pseudoprimes below 2^64.
- [Paper on searching for large prime gaps](https://www.arxiv.org/pdf/2012.03771): it summarizes
  the exhaustive prime gap search below 2^64.

[Back to project README](../README.md)
