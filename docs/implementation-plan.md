<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Implementation plan for factoring, modular helpers, and exact proofs

[Back to project README](../README.md)

This page is the plan for the next part of the C++ library. It covers factoring,
helpers that work modulo a prime, tools for numbers with a known structure, and the
exact proofs that the earlier plan left unfinished. The work comes from issues
[#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8),
[#11](https://github.com/gabrielmongefranco/prime-capacitor/issues/11), and
[#12](https://github.com/gabrielmongefranco/prime-capacitor/issues/12). It is for
maintainers and contributors who want to know what is built, what comes next, and
why some ideas from those issues were left out.

> **Status:** phase 1 is built. Phases 2 to 4 are planned. The
> [status table](#status) at the end of the plan is updated with each phase.

### Background

The [plan for the exact library](exact-library-plan.md) covered three questions:
whether a number is prime, and what the previous and next primes are. It listed
factoring as out of scope. Three issues then studied factoring and the 2026 proof of
the generalized Riemann hypothesis (GRH). The
[research page on factoring](research-factoring.md) summarizes what they found.

In short, none of the experiments found a faster way to factor large numbers in
general, such as the moduli of RSA keys. They did find several exact, useful
operations that fit this library, and this plan builds those. It also carries over
the items that the earlier plan left unfinished.

Each phase is one pull request. A phase is done when its code, tests, and
documentation are merged and its "done when" list is met.

### Phase 1: factoring and helpers for 64-bit numbers

Phase 1 adds the operations below. All of them work on unsigned 64-bit integers, and
every answer is exact. The [usage page](usage.md#factoring-and-helpers) shows how to
call them.

| Operation | What it returns | Source |
|---|---|---|
| `factor(n)` | The prime factors of n, in ascending order, with their exponents | #8 |
| `factor_range(first, last, visit)` | The factors of every number in a range, one number at a time | #8 |
| `prime_power(n)` | The prime p and exponent e when n is p^e with e of at least 2 | #8 |
| `smallest_nonresidue(p)` | The smallest number that is not a square modulo the prime p | #11 |
| `sqrt_mod_prime(a, p)` | The smaller square root of a modulo p | #11 |
| `kth_root_mod_prime(a, k, p)` | A k-th root of a modulo p | #11 |
| `primitive_root(p)` | The smallest number whose powers give every nonzero value modulo p | #11 |
| `two_squares(n)` | x and y with x^2 + y^2 = n, with the largest x | #8, #11 |
| `four_squares(n)` | Four numbers whose squares add up to n | #11 |
| `least_prime_in_progression(a, q)` | The least prime that leaves the remainder a when divided by q | #11 |
| `next_prime_in_progression(n, a, q)` | The next prime after n that leaves the remainder a | #11 |
| `prime_count_bounds(x)` | Proven lower and upper bounds on the number of primes up to x | #11 |
| `nth_prime_bounds(n)` | Proven lower and upper bounds on the n-th prime | #11 |

#### Design

- `factor` divides out the primes below 1,024. It then splits what is left with
  Pollard's rho method in Brent's form, which uses the existing Montgomery
  arithmetic. If the rho method fails 16 times, the library uses trial division
  instead, which always finds a factor. The tests turn the rho method off to
  check that path.
- Before returning, `factor` checks that each prime passes "is prime" and that the
  factors multiply back to the input. A failed check throws an error that marks a
  defect in the library.
- `factor_range` sieves the range in blocks of 65,536 numbers. Up to about 10^12
  it sieves with every prime up to the square root of the last number, so every
  number is fully factored by the sieve. Above that it sieves with the primes in
  the built-in table and finishes what is left with `factor`.
- The helpers modulo a prime check that the modulus is prime, and check each answer
  before returning it.

#### Proven limits on the searches

Three of the helpers search for their answer. The 2026 proof makes two published
limits on those searches unconditional. Lamzouri, Li, and Soundararajan proved both
under GRH, and the proof of GRH for Dirichlet L-functions removes that condition.

- The smallest non-residue modulo a prime p of at least 5 is below ln(p)^2
  (their Corollary 1.1). For a 64-bit prime that is at most 1,967.
- The least prime that leaves the remainder a when divided by q is at most
  (phi(q) * ln(q))^2, for every q above 3 (their Corollary 1.2). Here phi(q) is the
  number of integers from 1 to q that share no factor with q.

No answer depends on these limits. Every search runs until it finds its answer,
and the answer always exists. The limits only bound how long the search can take.
The tests check both limits on every case they try. The paper has no limit for
primitive roots, so the documentation does not claim one.

#### Smallest-factor index

Issue #8 proposed an optional table that stores the smallest prime factor of
each number below the table limit. The plan was to add it only if it made
factoring at least twice as fast, with the time to build the table included.

A prototype with one byte per number was measured on all 1,048,589 numbers below
the table limit, in shuffled order. It took 0.9 milliseconds to build. With the
same result checks as `factor`, it took 91 nanoseconds per number, against 118
nanoseconds for `factor`. That is 1.3 times as fast, which is below the target, so
the index is not part of the library. `factor_range` already takes 90 nanoseconds
per number over the same numbers.

#### Done when

- [x] Every operation above has a C++ function, a C function, and documentation.
- [x] `tests/test-factor.cpp` compares `factor` and `factor_range` with a sieve
  written for the tests for every number up to 10^6, and up to 10^7 in the long
  tier.
- [x] `tests/test-modular.cpp` checks every helper by its definition, with
  arithmetic written for the tests.
- [x] The verification tool has a `factor` check, and the benchmark has rows for
  the new operations.
- [x] The smallest-factor index was measured and the result recorded.

### Phase 2: arithmetic and factor finding for large numbers

Phase 2 brings factoring to large numbers, which the library holds in the
`BigInteger` class.

- **Arithmetic.** Add full multiplication, with the Karatsuba method above a
  measured size, division with remainder, the greatest common divisor, the modular
  inverse, and the integer square root. These stay inside the library at first.
- **Factoring up to a bound.** Add `factor_with_bound(n, bound)`, from #12. It
  returns every prime factor of n up to the bound, and the part of n that is left.
  It reports that part as 1, as a prime when it is below the square of the bound,
  as fully factored when it fits in 64 bits, or as unknown. A reusable table of
  products of small primes, the product tree that #12 describes, finds the factors
  with a few greatest common divisors.
- **Factor finding.** Add Pollard's p - 1 method, Williams' p + 1 method, and the
  elliptic curve method (ECM), each with a second stage, from #11. The curves are
  chosen in a fixed order, so the results can be repeated.
- **A driver.** Add `factor` for large numbers. It runs the methods in order
  within limits that the caller sets, and marks each part of the answer as proven
  prime, composite, or unknown. The documentation will say that numbers above about
  100 digits with no small factor need the general number field sieve, and will
  point to [CADO-NFS](https://gitlab.inria.fr/cado-nfs/cado-nfs).
- **Helpers for large numbers.** Add square roots modulo a large prime, the split
  of a large prime into two squares (the Gaussian split from #8), and Miller's
  method to factor n from a known multiple of lambda(n), from #11.

**Done when** the new arithmetic matches separate reference arithmetic in the
tests, `factor_with_bound` matches `factor` below 2^64, and each factor-finding
method finds a prime that was built so that only that method's group order is
smooth, which is the test that #11 suggests.

### Phase 3: structured numbers and the RSA key audit

- **Recognizing combinatorial numbers.** From #12, recognize central binomial
  coefficients, Catalan numbers, and ternary Fuss-Catalan numbers from their value
  alone. A match counts only when the product of its predicted prime powers equals
  the input exactly. When no family matches, use `factor_with_bound` with a bound
  of twice the bit length, which #12 proves is enough for these families.
- **Prime exponents without expanding.** From #8, compute the exponent of a prime
  in n!, in binomial coefficients, and in their q-analogs, without building the
  numbers.
- **An algebraic split.** From #12, split 4y^4 + 1 into
  (2y^2 - 2y + 1)(2y^2 + 2y + 1). The parts are reported as cofactors until they
  are proven prime or factored further.
- **RSA key audit.** From #11, add a library module and a command-line tool that
  read public RSA moduli and look for known weaknesses. The checks are
  - batch greatest common divisors across many moduli,
  - primes that are too close together,
  - smooth p - 1, p + 1, and ECM group orders,
  - the ROCA fingerprint, with its parameters taken from the published paper and
    checked before use.

  The tool will read only public values. The library does not run in constant
  time, so it must never be given private keys.

**Done when** the recognizer agrees with enumerated values for indices 1 to 128
and rejects their neighbors, the exponents match expanded products for small
inputs, and each audit check finds the weak keys in a set generated by the tests.

### Phase 4: exact proofs carried over from the earlier plan

These items were open in the [roadmap](roadmap.md) and in milestone 6 of the
[plan for the exact library](exact-library-plan.md).

- **APR-CL in strict mode.** The Adleman-Pomerance-Rumely test, as improved by
  Cohen and Lenstra, proves primality without GRH.
- **ECPP certificates and a checker.** Elliptic curve primality proving can write
  a certificate that a separate, much simpler program checks. The elliptic curve
  arithmetic from phase 2 will be reused.
- **The ECPP benchmark.** Milestone 6 asked for it and it has not been run. Issue
  #11 estimates that APR-CL and ECPP are 30 to 70 times as fast as the bounded-base
  test at 1,024 to 2,048 bits. The benchmark will measure that instead of quoting
  it.

**Done when** both tests agree with the bounded-base test, the large test vectors,
and the known Mersenne and Proth primes, and the checker rejects certificates that
were changed.

### Work outside this repository

These milestones of the [plan for the exact library](exact-library-plan.md) are
not finished. Each belongs in its own repository or involves publishing, so no
phase of this plan does them.

| Milestone | Status |
|---|---|
| 1. Reference implementation in Python | Not started |
| 5. JavaScript and Rust versions | Not started |
| 7. Packages and wrappers | Not started |

Work areas 2 to 4 of the [roadmap](roadmap.md) also stay there: the verified
library, the prime database, and the research on next-prime search.

### Ideas left out

Each idea below was left out for a reason other than the amount of work. The
[research page](research-factoring.md) has the details.

- **The RSA-factoring experiments in #11.** Every method that worked took time
  that grows exponentially with the size of the factor, or was an existing method.
  They are results to record, and the research page records them.
- **Factoring with class groups, from #11.** It takes about N^(1/4) steps, which
  is slower than the rho method and ECM at every size the library accepts.
- **A cross-check of prime counts with the explicit formula, from #11.** It would
  need about 10^21 zeros of the zeta function for 64-bit inputs, so it cannot check
  anything that `count_primes` does not already count exactly.
- **A helper that finds a Jacobi symbol of -1, from #11.** It is used to choose
  parameters for Lucas tests, and the library has no Lucas test.
- **The cone calculation and the zeta-zero scores, from #8.** The cone calculation
  applies only to its one given product, and #8 itself calls the zeta-zero scores
  research only.
- **The cross-base repunit greatest common divisor, from #8.** A later comment in
  #8 says that the identity reduces to a simple greatest common divisor.
- **The smallest-factor index, from #8.** It was built and measured, and it was 1.3
  times as fast where the target was 2 times. The measurement is
  [above](#smallest-factor-index).
- **More Mersenne tests, from #5.** The tests already cover Mersenne exponents up
  to 4,423, and the verification tool covers them up to 19,937. See the
  [verification page](verification.md).

### Open decisions

Each item gives a recommendation. The project owner makes the final choice.

1. **Size limit for factoring large numbers.** The examples in #12 have about a
   million bits, and `BigInteger` accepts up to 131,072 bits. Recommendation: a
   separate limit of 2^21 bits for `factor_with_bound` and the recognizer only,
   since neither runs a primality test on the input.
2. **Public arithmetic on `BigInteger`.** Recommendation: keep the general
   arithmetic inside the library, and make public only what the factoring results
   need.
3. **Faster multiplication.** Recommendation: the Karatsuba method in this
   repository. Look at Toom-3, FFT multiplication, or GMP as an optional backend
   only if measurements show the need. This follows open decision 4 of the
   [plan for the exact library](exact-library-plan.md).
4. **Input format for the key audit.** Recommendation: moduli in decimal or
   hexadecimal, one per line. The documentation will show how to extract a
   modulus from a PEM file with `openssl`, so the tool needs no parser for that
   format.

### Status

| Phase | Status |
|---|---|
| 1. Factoring and helpers for 64-bit numbers | Done. See the [usage page](usage.md#factoring-and-helpers). |
| 2. Arithmetic and factor finding for large numbers | Not started |
| 3. Structured numbers and the RSA key audit | Not started |
| 4. Exact proofs carried over from the earlier plan | Not started |

### Conclusion

Phase 1 gives the library exact factoring and a set of exact helpers for 64-bit
numbers. Phases 2 and 3 extend factoring to large numbers and add the structured
tools from #12 and the key audit from #11. Phase 4 finishes the exact proofs that
the earlier plan left open. To follow the work, read the [roadmap](roadmap.md) and
the issues linked below.

### Additional resources

- [Research on factoring](research-factoring.md)
- [Plan for the exact library](exact-library-plan.md)
- [Roadmap](roadmap.md)
- [Usage of the C++ library](usage.md)
- [Architecture of the C++ library](architecture.md)
- [Verification and benchmarks](verification.md)
- [Issue #5: Mersenne tests](https://github.com/gabrielmongefranco/prime-capacitor/issues/5)
- [Issue #8: exact factoring](https://github.com/gabrielmongefranco/prime-capacitor/issues/8)
- [Issue #11: factoring experiments and the 2026 proof](https://github.com/gabrielmongefranco/prime-capacitor/issues/11)
- [Issue #12: factoring numbers whose prime factors are small](https://github.com/gabrielmongefranco/prime-capacitor/issues/12)
- [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/abs/1309.3595):
  the paper by Lamzouri, Li, and Soundararajan, version 3
- [CADO-NFS](https://gitlab.inria.fr/cado-nfs/cado-nfs): an implementation of the
  general number field sieve

[Back to project README](../README.md)
