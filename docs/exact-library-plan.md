<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Plan for the exact library

[Back to project README](../README.md)

This page is the plan for the first work area: a library that tells whether an
integer is prime and finds the previous and next prime, with exact answers. It
covers the design, the evidence behind each answer, the milestones, and the
decisions still open. It is for the people who will build and review the library.
The [roadmap](roadmap.md) describes the other three work areas.

> **Status:** the C++ library is built. It covers inputs below 2^64
> and large numbers of up to 131,072 bits. It also has the first prime
> counting functions from work area 3 of the [roadmap](roadmap.md). The other
> languages and the reference implementation are still planned. The section "Status of the C++ library" near
> the end lists what exists.

### Goals

- Give exact answers. The library never returns "probably prime".
- Answer quickly, with a table lookup for small inputs and a deterministic test
  for larger ones.
- State what the correctness of each answer rests on, so users can judge it.
- Run in many places: a C++ core with a C interface, and versions for Python,
  JavaScript, Rust, R, and Lua.

### Out of scope

- Counting primes or finding the n-th prime. That is work area 3 in the
  [roadmap](roadmap.md).
- Factoring integers. This plan leaves it out, and the
  [implementation plan](implementation-plan.md) covers it instead.
- Work with secret values. The code is not written to run in constant time, so do
  not use it on numbers that must stay secret, such as cryptographic keys.

### Operations

| Operation | Result | Special cases |
|---|---|---|
| Is prime | True when n is prime | 0, 1, and negative numbers are not prime. |
| Next prime | The smallest prime greater than n | For n below 2 the result is 2. The 64-bit version reports "no result" for n of 18,446,744,073,709,551,557 or more, because the next prime does not fit in 64 bits. |
| Previous prime | The largest prime less than n | There is no result for n of 2 or less. |

The two searches use strict comparisons, so the next prime after 7 is 11. Open
decision 1 covers this choice.

### Design

The library has two ways to answer: look the number up in a prime table, or run a
primality test. Small inputs use the table, and larger inputs use a test.

#### Prime table

The prime table is a bitmap of the primes below a table limit. It stores one byte
for every 30 integers. Each bit stands for one of the 8 numbers in that block that
are not divisible by 2, 3, or 5.

- A small table is always present. The proposed table limit is 2^20, which takes
  about 35 KB.
- A larger table is optional, and the caller chooses its limit. A limit of 10^9
  takes 33 MB, and a limit of 2^32 takes 143 MB.
- A sieve builds the table in memory when it is first needed. Packages do not ship
  table data, and the first version does not write tables to disk.
- Inside the table, "is prime" is one lookup, and the two searches scan for the
  nearest bit that is set.

#### Fixed-base test for inputs below 2^64

Above the table limit, inputs below 2^64 use the Miller-Rabin test with seven fixed
bases: 2, 325, 9375, 28178, 450775, 9780504, and 1795265022. This set gives the
correct answer for every input below 2^64.

- Trial division by a few small primes runs first and rejects most composite
  numbers.
- The test multiplies two 64-bit numbers into a 128-bit result. Standard C++ has
  no 128-bit type, so the core has three code paths: the `unsigned __int128` type
  in GCC and Clang, intrinsics in MSVC, and a portable fallback. Tests cover all
  three.
- For inputs below 4,759,123,141 the three bases 2, 7, and 61 are enough. Using
  them is an optional speedup.
- The searches step through the numbers not divisible by 2, 3, or 5 and test each
  one. The largest gap between primes below 2^64 is 1,550, so a search that goes
  further than that stops and reports an internal error.

#### Bounded-base test for inputs of any size

The bounded-base test is the Miller-Rabin test with every prime base up to
`ln(n)^2`, where `ln` is the natural logarithm, for n of at least 3,000, and up
to `2 * ln(n)^2` below 3,000. Eric Bach proved in 1990 that the larger bound is
correct for every n if the generalized Riemann hypothesis (GRH) is true.
Lamzouri, Li, and Soundararajan proved in 2015 (Mathematics of Computation 84,
Theorem 1.1(2)), under the same condition, that for n of at least 3,000 with no
prime factor up to `ln(n)^2`, every proper subgroup of the units modulo n misses
some prime up to `ln(n)^2`. The bases that a composite n passes lie in a proper
subgroup, so n fails one of the bases. If n has a prime factor up to `ln(n)^2`,
that prime is a base, and a base that shares a factor with n always fails. The
2026 proof of GRH for Dirichlet L-functions removes the condition from both
theorems.

The test has two uses in this library:

1. It proves primality for integers of 2^64 and above.
2. It is an independent check on the fixed-base test. The test suite uses it, and
   the library offers it as an optional strict mode for 64-bit inputs.

The number of bases grows with the size of the input. The library computes the
limit from the bit length of n, as `bits^2 * 0.480453014` rounded down, where
0.480453014 is `ln(2)^2` rounded up. The table shows the limit and the number of
prime bases, counting base 2, for each size. Bach's bound is shown for
comparison; the library uses it only below 3,000.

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

#### Evidence behind each answer

| Method | Inputs | Correctness rests on |
|---|---|---|
| Prime table | Below the table limit | The sieve of Eratosthenes, which has an elementary proof, and tests of this implementation |
| Fixed-base test | Below 2^64 | A complete list of base-2 pseudoprimes below 2^64, computed by Jan Feitsma and arranged by William Galway |
| Bounded-base test | Any size | The theorem of Lamzouri, Li, and Soundararajan for n of at least 3,000, Bach's theorem below that, and the 2026 proof of GRH. The GRH proof is checked in Lean. An outside project reports a Lean proof of Bach's theorem, which this project has not yet reviewed. This project has not checked whether a Lean proof of the sharper theorem exists. |
| Lucas-Lehmer test and Proth's theorem | Mersenne numbers and Proth numbers of 2^64 and above | Proven theorems that need no unproven hypothesis |
| Search limit of 1,550 | Below 2^64 | An exhaustive search for prime gaps below 2^64 |

The pseudoprime list was checked in 2009 with independently written code that used
the same algorithm, and the work was never formally published. The seven-base set
is widely used and no error is known. The bounded-base test rests on different
evidence, which is why this plan uses it as a second check.

#### Big integers

The C++ library handles large numbers of up to 131,072 bits for these three
questions. An earlier release stopped at 4,096 bits. The `BigInteger` class
itself now holds up to 2,097,152 bits, for the arithmetic and factoring that
the [implementation plan](implementation-plan.md) adds.

- Python and JavaScript have big integers built in. C++ does not, so the core
  has its own implementation in `src/big-integer.cpp`,
  `src/big-number-arithmetic.cpp`, and `src/big-arithmetic.hpp`. Open
  decision 4 explains the choice.
- Numbers below 2^64 that arrive as large numbers use the 64-bit code.
- "Is prime" runs trial division, then the exact tests for Mersenne numbers
  (the Lucas-Lehmer test) and Proth numbers (Proth's theorem), and then the
  bounded-base test, or APR-CL from 768 to 4,096 bits in standard mode, where
  it is faster. Almost every composite number fails at the first base, so
  composites are rejected quickly. The tests for special forms are the
  practical way to prove a prime above about 4,096 bits. In strict mode the
  library uses APR-CL and ECPP instead of the bounded-base test, as the
  [architecture page](architecture.md#proofs-for-large-numbers) explains.
- The bounded-base test makes its list of bases in chunks with 64-bit values,
  so it stays exact at every size up to 131,072 bits. Callers can spread it
  over several threads, and the answer is the same for every thread count. On
  x86-64 processors with the AVX-512 IFMA instructions, it tests 8 bases at
  once, which made primes of 128 to 2,048 bits about 5 times as fast on the
  test computer.
- "Next prime" sieves a range of candidates with the odd primes below 4,096 and
  tests the survivors with base 2. The first survivor that passes then goes
  through the full proof of its mode and size. A candidate that fails a later base is
  composite, and the search continues. Every number skipped on the way is proven
  composite, either by the sieve or by a failed test.
- The search always ends because primes are unbounded. For n of at least 3,
  set `x = n + 1`. There is a prime in the interval from x to
  `x + (22/25) * sqrt(x) * ln(x)`, including its endpoints, for every x of at least 4.
  Starting at n + 1 ensures that the result is greater than n. Handle smaller
  inputs separately. This bound was proven in 2019 on the condition that the
  Riemann hypothesis (RH) is true; the 2026 proof removes the condition.
  Observed gaps are much smaller than that limit.
- Cost grows quickly with size, because both the number of bases and the cost of
  each base grow. The [usage page](usage.md) has the measured times.
- Callers choose a maximum input size, with a default of 1,024 bits, so that one
  huge input cannot keep a service busy for hours.
- The plan included a benchmark of elliptic curve primality proving (ECPP), so
  the documentation can say when another method is the better choice. It has
  run: the library now has its own APR-CL and ECPP proofs, and the
  [benchmarks page](benchmarks.md#primality-proofs) compares them with the
  bounded-base test by input size.

#### Languages

| Language | Role | Exact input range | Notes |
|---|---|---|---|
| C++17 | Core library, with a C interface that other languages can call | Below 2^64 first, big integers later | No required dependencies |
| Python | Reference implementation and a pure Python package | Any size | Has built-in big integers. Defines the expected results. |
| JavaScript | Pure package for browsers and Node.js | Any size, through BigInt | Ordinary numbers are exact only up to 2^53 - 1, so larger inputs must be BigInt values. |
| Rust | Native version | Below 2^64 first, big integers later | Has a built-in 128-bit integer type |
| R | Proposed as a wrapper around the C++ core | Up to 2^53 as ordinary numbers | R has no built-in 64-bit integer type. Open decision 5 covers larger inputs. |
| Lua | Proposed for standard Lua 5.3 or later | Up to 2^63 - 1 | Lua integers are signed 64-bit values. Open decision 5 covers the choice between pure Lua and a C module. |

#### C interface

The C interface has these functions for the three operations. The searches return a
status instead of true or false, so that a caller can tell "no result" apart from
a null pointer and from an internal error. The [usage page](usage.md) lists the
rest of the interface.

```c
bool pc_is_prime_u64(uint64_t n);

/* Returns PC_NO_RESULT when no prime above n fits in 64 bits. */
pc_status pc_next_prime_u64(uint64_t n, uint64_t *result);

/* Returns PC_NO_RESULT when there is no prime below n. */
pc_status pc_prev_prime_u64(uint64_t n, uint64_t *result);
```

### Verification

Each item below becomes an automated test.

- Edge values: 0, 1, 2, 3, and the values next to 2^32, 2^53, 2^63, and 2^64.
- Every integer below 2^32: the fixed-base test must agree with a sieve.
- Table and test: both must give the same answer wherever both apply.
- Fixed-base and bounded-base tests: both must give the same answer on random
  64-bit inputs and on known hard inputs.
- Every base-2 strong pseudoprime below 2^64 from the Feitsma and Galway list: the
  fixed-base test must reject each one. The list has 31,894,014 of them.
- Known prime gaps, including the gap of 1,550 after 18,361,375,334,787,046,697.
- Shared test vectors: one file of inputs and expected results, produced by the
  reference implementation, that every language version must pass.
- Invalid input: every language version must reject non-integers and out-of-range
  values with a clear error.
- C++ builds run with sanitizers for memory errors and undefined behavior, and
  with a fuzzer.

### Security and limits

- Treat every input as untrusted. Each language version checks type and range
  before doing any work, and rejects values it cannot represent exactly.
- The limit for the larger table is checked against a maximum. A failed memory
  request is reported as an error.
- Big-integer calls accept a maximum input size. A service that takes numbers
  from users then cannot be made to run for hours by one huge input.
- The code is not constant time. See "Out of scope".
- The first version has no network access, reads no files, and writes no files.
- The core has no required dependencies. Any optional dependency is reviewed for
  maintenance status and known vulnerabilities before it is added.

### Measurements

The early measurements that were on this page came from scratch programs. They
are replaced by the benchmark program in the repository. The
[verification and benchmarks page](verification.md) has the current numbers and
the command that repeats them.

### Milestones

1. **Reference implementation.** Write the Python version of all three operations
   for integers of any size, and produce the shared test vectors. Done when the
   vectors cover the edge values and known hard inputs, and a separate sieve
   confirms every expected result that falls below its limit.
2. **C++ core for inputs below 2^64.** Build the fixed-base test, the three
   multiply code paths, the two searches, and the C interface. Done when the core
   passes the test vectors on GCC, Clang, and MSVC, with sanitizers on where the
   compiler supports them.
3. **Prime table and benchmarks.** Build the small table, the optional larger
   table, and the benchmark programs. Done when the benchmarks are in the
   repository and the measurements on this page are replaced by ones that anyone
   can reproduce.
4. **Full verification.** Run the complete comparison below 2^32, the pseudoprime
   list check, the bounded-base check, and fuzzing. Done when all of them run from
   one documented command and pass.
5. **JavaScript and Rust versions.** Done when both pass the test vectors and
   reject invalid input.
6. **Big integers.** Add the bounded-base path to the reference implementation
   first and then to the other versions, and run the ECPP benchmark. Done when
   every version passes the big-integer test vectors and the documentation states
   measured costs by input size.
7. **Packages and wrappers.** Publish packages for PyPI, npm, and crates.io, add
   the R and Lua versions, and write a usage page. Done when a new user can
   install each package and run the three operations by following the usage page.

### Status of the C++ library

The first release was the C++ core for inputs below 2^64. Later releases added
large numbers of up to 4,096 bits and then prime counts. The library now also
uses the sharper `ln(n)^2` bound, has the tests for Mersenne and Proth numbers
and the optional use of several threads, accepts large numbers of up to
131,072 bits, uses the AVX-512 IFMA instructions on processors that have
them, and proves large numbers with APR-CL and ECPP.

| Milestone | Status |
|---|---|
| 1. Reference implementation | Not started. It will live in its own repository. Until then, the scripts `tools/generate-test-vectors.py` and `tools/generate-big-test-vectors.py` produce the test vectors. They are independent of the C++ code. |
| 2. C++ core for inputs below 2^64 | Done in the first release. The tests pass with GCC, Clang, the Microsoft compiler, and Apple Clang, and with sanitizers on GCC and Clang. |
| 3. Prime table and benchmarks | Done in the first release. |
| 4. Full verification | Done in the first release. The [verification page](verification.md) lists the runs. |
| 5. JavaScript and Rust versions | Not started. |
| 6. Big integers | Done for C++, up to 4,096 bits at first and now up to 131,072 bits, with measured costs by input size on the [usage page](usage.md#time-by-size). The ECPP benchmark has run in phase 4 of the [implementation plan](implementation-plan.md), which is in review; the [benchmarks page](benchmarks.md#primality-proofs) has the results. Not started for the other versions. |
| 7. Packages and wrappers | Not started. |

The other language versions will be separate repositories that reuse
[the test vectors](datasets.md).

The [implementation plan](implementation-plan.md) tracks the milestones that are
not finished. Its phase 4 ran the ECPP benchmark from milestone 6, and it lists
milestones 1, 5, and 7 as work outside this repository.

The C++ library follows the recommendation for open decisions 1, 2, 3, and 6, and
the choice described under open decision 4. The owner can still change them.
Changing decision 1 would change the expected results in the test vectors.

### Open decisions

Each item gives a recommendation. The project owner makes the final choice.

1. **Strict or inclusive searches.** Strict searches never return the input
   itself. Inclusive searches return the input when it is prime. Recommendation:
   strict, which matches the behavior of the GMP library.
2. **Size of the small table.** Recommendation: a limit of 2^20, confirmed by
   measurement in milestone 3.
3. **Ownership of the larger table.** One shared table for the whole process is
   simpler to call. A table object that the caller creates and frees is safer with
   threads and easier to test. Recommendation: a table object.
4. **Big-integer backend for C++.** The choices are GMP as an optional dependency
   or a small implementation in this repository. The earlier recommendation was
   optional GMP. The library uses a small implementation in this repository
   instead. It keeps the core free of dependencies, and it could be built and
   tested on every platform in the continuous integration workflow. GMP is
   still possible later as an optional, faster backend.
5. **R and Lua.** Each can be a wrapper around the core or a native port.
   Recommendation: a wrapper for R, and a pure Lua port limited to 2^63 - 1 if its
   speed is acceptable. Decide at milestone 7.
6. **Default test for 64-bit inputs.** Recommendation: the fixed-base test by
   default, with the bounded-base test as an optional strict mode. For a prime
   near 2^64 the strict mode took roughly 70 times as long in early measurements.
7. **Package names.** Prime Capacitor is the project name. Confirm package
   identifiers and their availability before publishing.
8. **License and wide use.** The repository is licensed under the GNU General
   Public License (GPL), version 3 or later. Under that license, software that
   includes the library and is distributed must also be released under the GPL.
   That can limit adoption by projects that use other licenses. If wide use is a
   goal, the owner may want to review the license before the first release. This
   plan does not change it.

### Conclusion

You now have the design, the evidence each answer rests on, and the order of the
work. The C++ library covers inputs below 2^64 and large numbers of
up to 131,072 bits. The next steps are the reference implementation and the other
language versions.

### Additional resources

- [Roadmap](roadmap.md)
- [Implementation plan for factoring, modular helpers, and exact proofs](implementation-plan.md)
- [Usage of the C++ library](usage.md)
- [Architecture of the C++ library](architecture.md)
- [Verification and benchmarks](verification.md)
- [Datasets](datasets.md)
- [Documentation index](README.md)
- [Explicit bounds for primality testing and related problems](https://doi.org/10.1090/S0025-5718-1990-1023756-8):
  Bach's 1990 paper with the `2 * ln(n)^2` bound.
- [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/pdf/1309.3595):
  the paper by Lamzouri, Li, and Soundararajan with the `ln(n)^2` bound that the
  bounded-base test uses.
- [Lean verification of the Riemann Hypothesis](https://leanprover-community.github.io/blog/posts/riemann-hypothesis/):
  the statement from the Lean and Mathlib communities certifying the 2026 proof.
- [grh-miller](https://github.com/amrehan/grh-miller): the outside Lean project
  that reports a proof of Bach's theorem.
- [Site that records the best known Miller-Rabin base sets](https://miller-rabin.appspot.com/):
  the source of the seven-base set.
- [Article on deterministic Miller-Rabin](https://www.jeremykun.com/2026/04/07/deterministic-miller-rabin):
  a readable explanation of fixed base sets.
- [Tables of pseudoprimes and related data](https://www.cecm.sfu.ca/Pseudoprimes):
  the Feitsma and Galway list of base-2 pseudoprimes below 2^64.
- [Strengthening the Baillie-PSW primality test](https://arxiv.org/pdf/2006.14425):
  a paper that gives the counts of base-2 pseudoprimes below 2^64.
- [Note on the history of the pseudoprime list](https://pari.math.u-bordeaux.fr/archives/pari-dev-1008/msg00000.html):
  a mailing list message describing how the list was checked.
- [Paper on searching for large prime gaps](https://www.arxiv.org/pdf/2012.03771):
  it summarizes the exhaustive prime gap search below 2^64.
- [Fourier optimization and prime gaps](https://arxiv.org/pdf/1708.04122): the
  paper with the distance limit used for big integers.

[Back to project README](../README.md)
