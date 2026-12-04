<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Roadmap

[Back to project README](../README.md)

Prime Capacitor is organized into four work areas. This page describes the goal of
each one, the order they come in, and how each one uses the 2026 proof of the
Riemann hypothesis. It is for maintainers and contributors who want to know where
the project is going.

> **Status:** the C++ library is built. It covers work area 1 and
> the first part of work area 3. Everything else on this page is planned. Each
> section will be updated when its work area produces something that can be
> checked.

### Work areas at a glance

| Work area | Goal | Status |
|---|---|---|
| 1. Exact library | Tell whether an integer is prime, and find the previous and next prime, with exact answers | The C++ library is built for inputs below 2^64 and large numbers of up to 131,072 bits. It also factors 64-bit numbers, and does arithmetic on and finds factors of numbers of up to 2,097,152 bits. It also handles combinatorial numbers, prime exponents, numbers of the form b^n + c, and an audit of public RSA keys, and has a fast second stage for the elliptic curve method (ECM). Phase 4 of the [implementation plan](implementation-plan.md), in review, adds the APR-CL and ECPP proofs, primality certificates with an independent checker, and strict mode without the bounded-base test for large numbers. See the [usage page](usage.md). The other languages are planned in the [plan for the exact library](exact-library-plan.md), and the next C++ work in the [implementation plan](implementation-plan.md). |
| 2. Verified library | Tie the primality test to a machine-checked proof | Starts with a review of existing outside work |
| 3. Prime database | Exact prime counts, "the n-th prime" queries, and compact storage of primes | Started. The C++ library counts primes up to 10^14, counts primes in any 64-bit range, and finds the n-th prime. Stored counts and storage formats are not built yet. |
| 4. Research on next-prime search | Study whether the next prime can be found in provably fast time | Not started |

### Order of work

Work area 1 comes first because the others reuse it. Work area 3 extends its prime
table and sieve to larger ranges. Work area 2 needs a finished algorithm to compare
against. Work area 4 is reading and analysis, so it can run at any time without
holding up the code.

### The 2026 proof and its effect on this project

On November 20, 2026, Levent Alpöge released a formal proof of the Riemann
hypothesis (RH). It is written in Lean, a language in which a computer checks each
logical step. The proof also covers the generalized Riemann hypothesis (GRH) for
Dirichlet L-functions. The Lean and Mathlib communities certified the statement and
the proof the next day.

Many older results were proven "if RH is true" or "if GRH is true". Four of them
matter here, and they no longer need that condition. In the formulas below, `ln` is
the natural logarithm and `sqrt` is the square root.

- **A primality test that is correct for every integer.** Eric Bach showed in 1990
  that a composite number n always fails the Miller-Rabin test for some prime base
  below `2 * ln(n)^2`. This project calls the test that tries all of those bases the
  bounded-base test.
- **A sharper limit for that test.** Lamzouri, Li, and Soundararajan showed in
  2015 that for n of at least 3,000, prime bases up to `ln(n)^2` are enough.
  The bounded-base test now uses this limit, and Bach's limit only
  below 3,000. For a 64-bit input that means at most 297 bases instead of 546.
- **A limit on the distance to the next prime.** Carneiro, Milinovich, and
  Soundararajan showed in 2019 that there is always a prime between x and
  `x + (22/25) * sqrt(x) * ln(x)`, for every x of at least 4.
- **A limit on the error of a prime-count estimate.** The function li(x) estimates
  how many primes there are up to x. Lowell Schoenfeld showed in 1976 that the
  estimate is off by less than `sqrt(x) * ln(x) / (8 * pi)`, for every x of at
  least 2,657.

The proof leaves other things as they were.

- Exact primality tests that work at any size already existed without RH. Two
  examples are the Agrawal-Kayal-Saxena (AKS) test and elliptic curve primality
  proving (ECPP).
- No faster algorithm follows directly from the proof. It settles where the zeros
  of the zeta function lie. It does not give a shortcut for locating one prime.
- The distance limit above is far wider than real gaps between primes. Near 10^100
  it allows a search range of about 2 x 10^52 integers.

### Work area 1: exact library

The first work area is a library that answers three questions exactly: whether an
integer is prime, what the previous prime is, and what the next prime is. It uses a
prime table for small inputs and deterministic primality tests for larger ones. The
[plan for the exact library](exact-library-plan.md) has the design, the milestones,
and the open decisions.

The library is written in C++17, with a C interface, for inputs below 2^64 and for
large numbers of up to 131,072 bits. The
[usage page](usage.md) shows how to build and call it, the
[architecture page](architecture.md) describes how it works, and the
[verification and benchmarks page](verification.md) lists the checks and the
measured speed.

#### Finished

- The bounded-base test uses the `ln(n)^2` limit of Lamzouri, Li, and
  Soundararajan for n of at least 3,000, and Bach's `2 * ln(n)^2` below that.
- The bounded-base test for large numbers can use several threads when the
  caller asks. The answer is the same for every thread count.
- "Is prime" proves Mersenne numbers with the Lucas-Lehmer test and Proth
  numbers with Proth's theorem, which covers Pepin's test for Fermat numbers.
- Large numbers can have up to 131,072 bits instead of 4,096. The bounded-base
  test stays exact at every size, but above about 4,096 bits it takes from many
  minutes to many hours for a prime.
- On x86-64 processors with the AVX-512 integer fused multiply-add (IFMA)
  instructions, the bounded-base test for large numbers runs 8 bases at once
  in 512-bit registers. The library checks the processor and the
  operating system when it runs, and uses the 64-bit arithmetic otherwise. On
  the test computer, primes of 128 to 2,048 bits were proven 5 to 6.4 times as
  fast. The [architecture page](architecture.md#arithmetic-with-avx-512-ifma)
  describes it, and the [benchmarks page](benchmarks.md#effect-of-ifma) has the
  measurements.
- The tests have a quick tier that runs on every commit and a long tier that
  runs every week. The continuous integration workflow also builds a 32-bit
  program.
- Factoring of 64-bit numbers, one at a time and over a range, and exact helpers
  modulo a prime: the smallest non-residue, square and k-th roots, primitive
  roots, sums of two and four squares, primes in a progression, and proven bounds
  on prime counts and the n-th prime. This is phase 1 of the
  [implementation plan](implementation-plan.md), from issues
  [#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8) and
  [#11](https://github.com/gabrielmongefranco/prime-capacitor/issues/11). The
  [research page](research-factoring.md) summarizes what those issues found.
- Arithmetic on large numbers of up to 2,097,152 bits, factoring up to a bound,
  the p - 1, p + 1, and elliptic curve methods, a factoring driver that gives
  each part a status, and helpers modulo a large prime. This is phase 2 of the
  [implementation plan](implementation-plan.md), merged in pull request 16.
- Recognizing central binomial coefficients, Catalan numbers, and ternary
  Fuss-Catalan numbers, splitting 4y^4 + 1, finding the exponent of a prime in
  factorials, binomials, and their q-analogs, and working on numbers of the
  form b^n + c without building them. It also adds an audit of public RSA
  moduli, with the command-line tool that the
  [how-to page on auditing RSA keys](how-to/audit-rsa-keys.md) describes. This
  is phase 3a of the [implementation plan](implementation-plan.md), merged in
  pull request 17.
- A second stage based on polynomial arithmetic for the p - 1, p + 1, and
  elliptic curve methods, so `factor` runs the full bounds of the GMP-ECM
  table up to 65 digits, and fast paths for arithmetic near the capacity of
  2,097,152 bits. This is phase 3b of the
  [implementation plan](implementation-plan.md), merged in pull request 18.

#### Built and in review

Phase 4 of the [implementation plan](implementation-plan.md) is built and in
review.

- **APR-CL.** The Adleman-Pomerance-Rumely test, as improved by Cohen and
  Lenstra, proves numbers of up to 4,096 bits prime or composite without
  depending on GRH. Standard mode also uses it from 768 to 4,096 bits, where
  it was faster than the bounded-base test.
- **ECPP certificates.** Elliptic curve primality proving (ECPP) proves numbers
  of up to 16,384 bits prime and writes a certificate in the project's own
  [format](certificate-format.md), which a separate checker and the tool
  `prime-capacitor-check-certificate` verify. With its current table it
  usually answers unknown above about 3,000 bits.
- **Strict mode for large numbers** uses only these proofs and the tests for
  special forms, and throws `ProofNotFoundError` when none decides.
- **The benchmark** of the proofs has run. The
  [benchmarks page](benchmarks.md#primality-proofs) has the measured times,
  which replace the estimate of issue #11.

#### Open items

- **ECPP above about 3,000 bits.** A larger table of class polynomials, other
  class invariants, or discriminants built from products of small prime
  discriminants would let ECPP reach further.
- **A checker in a proof assistant.** The certificate format has one fixed
  grammar with no options, so a checker written in Lean could read it. That
  belongs to work area 2.

### Work area 2: verified library

The goal is a primality test whose correctness is proven in a proof assistant. The
result then does not depend on trusting a paper proof or a large computation.

#### Existing outside work

An independent project, [grh-miller](https://github.com/amrehan/grh-miller),
published a release on November 23, 2026. Its release notes describe these
results:

- A Lean 4 proof of Bach's theorem with the constant 2, which holds without
  conditions because of the 2026 proof.
- A proven statement that every odd composite n has a Miller-Rabin witness below
  `2 * ln(n)^2`.
- A verified program for the test, which checks at most 4,050 bases for 64-bit
  inputs.
- A proof inside the Lean kernel that 2^64 - 59 is prime, which takes about 37
  seconds.

The same notes mention [PseudoPrimeLean](https://github.com/mizar/PseudoPrimeLean),
which formalizes a sharper bound with GRH as an assumption.

This project has not yet reviewed the code, the license, or the claims of either
project.

#### Remaining work

1. Review grh-miller: read the formal statements, rebuild the proof, and record the
   license.
2. Check that testing only prime bases, as work area 1 does, follows from the
   formal statement. Write the argument down and formalize it if that is practical.
3. State and prove the search results. The value that "next prime" returns is
   prime, and no prime lies between the input and that value. The same holds for
   "previous prime".
4. Compare the verified test with the work area 1 versions on the shared test
   vectors.
5. Decide whether to contribute to the outside project or keep separate proof
   files in this repository.
6. The library relies on the `ln(n)^2` limit of Lamzouri,
   Li, and Soundararajan for n of at least 3,000. The formal statement in
   grh-miller is Bach's `2 * ln(n)^2` limit. A verified test must either
   formalize the sharper limit or use Bach's limit.

A practical first step is a Lean program that checks primality certificates,
such as the ECPP certificates planned for work area 1. Checking a certificate is
much simpler than proving the test that produced it, and a verified checker
would confirm each prime it accepts without trusting the C++ code.

#### Limits

A proof about a Lean program does not prove the C++, Python, or other versions of
the library. Shared test vectors connect them, and testing can miss errors. Formal
verification of the C++ code is out of scope.

### Work area 3: prime database

The goal is exact answers to two more questions, for ranges larger than a table in
memory can cover: how many primes there are up to x, and what the n-th prime is.
This work area also covers compact ways to store primes.

#### Approach

Store the exact prime count at regular checkpoints. To answer a query, start from
the nearest checkpoint and sieve the short block between the checkpoint and the
query. For the n-th prime, use li(x) and its proven error limit to choose the block
to start in.

#### Built so far

The C++ library has three functions for this work area. The
[usage page](usage.md) shows how to call them.

- `count_primes(x)` counts the primes up to x, for x up to 10^14. It uses a
  combinatorial method instead of stored counts, so it needs no data files. It
  takes about half a second for 10^12 and about 20 seconds for 10^14.
- `count_primes_between(low, high)` counts the primes in any range below 2^64 by
  sieving it. This is the second half of the approach above: with stored counts,
  a query is the nearest stored count plus one short sieved range.
- `nth_prime(n)` finds the n-th prime as described above. It counts the primes
  up to a point that the proven error limit of li(x) places below the answer, and
  sieves forward. The limit keeps the sieved range short: for the 10^12-th prime,
  near 3 * 10^13, it is about 200 million numbers, which take under half a second
  to sieve. Most of the time goes to the count.

Stored counts are still needed for x above 10^14, where the combinatorial method
becomes too slow. The [benchmarks page](benchmarks.md) gives the time to sieve
one block of each length, which is the main input for choosing their spacing.

#### Known costs

- Sieving a block near x needs every prime up to `sqrt(x)`. Near 2^64 that is all
  203,280,221 primes below 2^32.
- The checkpoints must be computed once. That means counting primes across the
  whole range the database covers.
- [primesieve](https://github.com/kimwalisch/primesieve) and
  [primecount](https://github.com/kimwalisch/primecount) already do this work well.
  Whether to build on them or write new code is an open decision. Check their
  licenses before reusing any code.

#### Storage formats measured so far

Early measurements compared ways to store every prime below 10^9, which is
50,847,534 primes, so that exact lookups are still possible.

| Encoding | Size | Bits per prime |
|---|---|---|
| Decimal text, one prime per line | 502 MB | 79.0 |
| Elias-Fano code, size taken from its formula | 44.5 MB | 7.0 |
| Dictionary of repeated digit chunks, best layout | 41.9 MB | 6.6 |
| Bitmap with one bit for each number not divisible by 2, 3, or 5 | 33.3 MB | 5.2 |
| Gaps between primes, compressed with xz | 28.3 MB | 4.5 |
| The same bitmap, compressed with xz | 23.9 MB | 3.8 |
| Coin-flip estimate for that bitmap | 23.4 MB | 3.7 |
| Coin-flip estimate after also removing multiples of 7, 11, 13, 17, and 19 | 18.8 MB | 3.0 |

The coin-flip estimate is the smallest size possible if each remaining bit were an
independent random bit with the same share of ones.

The digit-chunk dictionary is an exact index and is 12 times smaller than text. It
is larger than the plain bitmap. Sharing stops after two digits: two-digit endings
had 2,887,919 distinct patterns across 10,000,000 blocks, and all 1,000,000
three-digit patterns were distinct.

The compressed bitmap came within 2% of its coin-flip estimate. A model that used
the previous 16 candidates to predict the next one improved on coin flips by 0.05%.
These results suggest that little structure is left to use once divisibility by
small primes is removed. They cover these methods at this range only, and they do
not prove that no better method exists.

A table of every prime below 2^64 is not practical. The bitmap would take about
615 petabytes, and the coin-flip estimate is still about 200 petabytes.

The script `tools/measure-storage.py` reproduces every row above except the
digit-chunk dictionary, whose layout is not recorded. It stores each gap as half
its size in one byte and compresses with xz preset 9. To repeat a run, build the
project and run:

```sh
python3 tools/measure-storage.py --limit 1000000000
```

The same comparison for every prime below 10^10, which is 455,052,511 primes,
gave these results:

| Encoding | Size | Bits per prime |
|---|---|---|
| Decimal text, one prime per line | 4,948 MB | 87.0 |
| Gaps between primes, half of each gap in one byte | 455 MB | 8.0 |
| Elias-Fano code, size taken from its formula | 398 MB | 7.0 |
| Bitmap with one bit for each number not divisible by 2, 3, or 5 | 333 MB | 5.9 |
| Gaps between primes, compressed with xz | 263 MB | 4.6 |
| The same bitmap, compressed with xz | 225 MB | 3.9 |
| Coin-flip estimate for that bitmap | 220 MB | 3.9 |
| Coin-flip estimate after also removing multiples of 7, 11, 13, 17, and 19 | 179 MB | 3.1 |

At 10^10 the compressed bitmap is still smaller than the compressed gaps. The
bitmap grows by one bit for every 3.75 numbers, while the primes thin out, so its
cost per prime rose from 5.2 to 5.9 bits. The gap formats stayed near the same
cost per prime. Gap formats are expected to pass the bitmap at larger ranges, but
these runs do not reach that point.

#### Next steps

1. Repeat the storage comparison above 10^10, where gap-based formats are
   expected to become smaller than the bitmap. The script accepts limits up to
   10^11.
2. Choose the spacing of stored counts from the block times on the
   [benchmarks page](benchmarks.md), and decide how to compute and ship them.
3. Compare the speed of `count_primes` with primecount, which uses faster and more
   complex methods.

### Work area 4: research on next-prime search

The question is whether the next prime after a number with k digits can be found by
a method that is guaranteed to finish in time polynomial in k. This work area is
reading and analysis. It may not produce a result.

#### Current knowledge

- In practice the search is fast. Primes near n are about `ln(n)` apart on average,
  and the largest gap between primes below 2^64 is 1,550.
- A proof about the worst case is missing. The distance limit that follows from RH
  grows like `sqrt(n)`, which is not polynomial in the number of digits.
- A gap limit of the size Harald Cramér conjectured, about `ln(n)^2`, would be
  enough. It is unproven. It is also not known to be required, because a method
  could skip long stretches without primes in some other way.
- A related problem asks for a deterministic method that finds a prime between
  N and 2N in time polynomial in `ln(N)`. The Polymath4 paper studied this problem
  and discussed an existing method taking roughly `sqrt(N)` time.

#### First steps

1. Collect the readable accounts of the 2026 proof. The page of
   [collected links on the Riemann hypothesis claims](https://mathandcobb.org/rh-claims/)
   tracks them.
2. Record any explicit statement they contain about primes in short intervals.
3. Write the findings as a notes page under `/docs`.

### Conclusion

You now know the four work areas and their status. For the design and milestones
of the current work, read the [plan for the exact library](exact-library-plan.md).

### Additional resources

- [Plan for the exact library](exact-library-plan.md)
- [Implementation plan for factoring, modular helpers, and exact proofs](implementation-plan.md)
- [Research on factoring](research-factoring.md)
- [Usage of the C++ library](usage.md)
- [Auditing RSA public keys](how-to/audit-rsa-keys.md)
- [Architecture of the C++ library](architecture.md)
- [Verification and benchmarks](verification.md)
- [Documentation index](README.md)
- [Lean verification of the Riemann Hypothesis](https://leanprover-community.github.io/blog/posts/riemann-hypothesis/):
  the statement from the Lean and Mathlib communities certifying the 2026 proof.
- [Wikipedia article on Alpöge's proof of the Riemann hypothesis](https://en.wikipedia.org/wiki/Alp%C3%B6ge's_proof_of_the_Riemann_hypothesis)
- [Collected links on the Riemann hypothesis claims](https://mathandcobb.org/rh-claims/):
  guides, verification reports, and talks about the proof.
- [Explicit bounds for primality testing and related problems](https://doi.org/10.1090/S0025-5718-1990-1023756-8):
  Bach's 1990 paper.
- [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/abs/1309.3595):
  the paper by Lamzouri, Li, and Soundararajan with the `ln(n)^2` limit.
- [Issue #11: factoring experiments and what the Riemann hypothesis proof changes for RSA](https://github.com/gabrielmongefranco/prime-capacitor/issues/11)
- [Issue #8: factoring](https://github.com/gabrielmongefranco/prime-capacitor/issues/8)
- [Fourier optimization and prime gaps](https://arxiv.org/pdf/1708.04122): the
  paper by Carneiro, Milinovich, and Soundararajan with the distance limit.
- Lowell Schoenfeld, "Sharper bounds for the Chebyshev functions theta(x) and
  psi(x). II", Mathematics of Computation 30 (1976), pages 337 to 360.
- [Wikipedia article on the AKS primality test](https://en.wikipedia.org/wiki/AKS_primality_test)
- [grh-miller](https://github.com/amrehan/grh-miller): Lean 4 formalization of
  Bach's theorem and a verified primality test.
- [PseudoPrimeLean](https://github.com/mizar/PseudoPrimeLean): Lean formalization
  of a sharper bound under GRH.
- [primesieve](https://github.com/kimwalisch/primesieve): a fast prime generator.
- [primecount](https://github.com/kimwalisch/primecount): a fast exact prime
  counter.
- [Paper on searching for large prime gaps](https://www.arxiv.org/pdf/2012.03771):
  it summarizes the exhaustive prime gap search below 2^64.
- [Deterministic methods to find primes](https://arxiv.org/pdf/1009.3956): the
  Polymath4 paper.

[Back to project README](../README.md)
