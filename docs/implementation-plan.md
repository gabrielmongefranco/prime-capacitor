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

> **Status:** phases 1 and 2 are done. Phase 3a is built and in review. Phases
> 3b and 4 are planned. The [status table](#status) at the end of the plan is
> updated with each phase.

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

Each phase is one pull request, except phase 3, which the project owner split
into two pull requests, 3a and 3b. A phase is done when its code, tests, and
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
`BigInteger` class. A `BigInteger` now holds up to 2,097,152 bits (2^21) for
arithmetic and factoring. "Is prime", next prime, and previous prime still
accept up to 131,072 bits. The [usage page](usage.md#arithmetic-on-large-numbers)
shows how to call the new functions.

| Operation | What it returns | Source |
|---|---|---|
| `BigInteger` arithmetic: `+`, `-`, `*`, `/`, `%`, `<<`, `>>`, and `divide` | Sums, differences, products, quotients with remainders, and shifts | This plan |
| `gcd`, `inverse_modulo`, `integer_square_root`, `power_modulo` | The greatest common divisor, an inverse and a power modulo a number, and the integer square root | This plan |
| `factor_with_bound(n, bound)` and `SmallPrimeProducts` | Every prime factor of n up to the bound, with its exponent, and the cofactor that is left | #12 |
| `factor(n, options)` for a `BigInteger` | Parts of n, each with an exponent and a status: prime, composite, or unknown | This plan |
| `find_factor_p_minus_1`, `find_factor_p_plus_1`, `find_factor_ecm` | One factor of n, or no value | #11 |
| `factor_from_lambda_multiple(n, m)` | The prime factors of n, given a multiple m of lambda(n) | #11 |
| `sqrt_mod_prime(a, p)` for a `BigInteger` | The smaller square root of a modulo a large prime p | #11 |
| `two_squares_of_prime(p)` | x and y with x^2 + y^2 = p for a large prime p | #8 |
| `pc_factor_decimal` | The parts of a large number given as decimal text, for C | This plan |

#### Design

- **Arithmetic.** `src/big-number-arithmetic.cpp` multiplies with the
  schoolbook method and switches to the Karatsuba method at 32 words for
  products and 64 words for squares. Both thresholds were measured with the
  MULX, ADCX, and ADOX loop and with the portable loop, and they keep both
  loops within about 5 percent of their best. Division uses Knuth's algorithm
  D, the greatest common divisor uses Lehmer's method, roots use Newton's
  method, and powers modulo an odd number use Montgomery multiplication.
- **Factoring up to a bound.** A number of fewer than 96 words is divided by
  each prime in turn. A larger number uses a tree of products of the primes up
  to the bound. The greatest common divisor of the number and the product of
  all those primes holds every prime that divides it, and a walk down the tree
  finds them. A cofactor of 2^64 to 8,192 bits gets the strong probable-prime
  test to base 2.
- **Factor finding.** The p - 1, p + 1, and elliptic curve methods each have a
  second stage, the standard continuation. ECM uses Montgomery curves chosen
  with Suyama's parametrization, with sigma = 6, 7, 8, and so on, so every run
  gives the same answer.
- **The driver.** `factor` removes the primes up to
  `trial_division_bound`, which is 2^20 by default. It writes each part that
  is left as a perfect power when it is one, tests it, and proves it prime
  with "is prime" when it is at most `maximum_proof_bits`, which is 1,024 by
  default. A part proven composite is searched with p - 1 once, p + 1 three
  times, and then the ECM curves of each row of Table 1 in the
  [GMP-ECM README](https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/README)
  up to `search_digits`, which is 20 by default. These are the counts that
  the README advises. Each factor found splits its part, and the new parts go
  through the same steps.
- **Helpers.** Square roots use the Tonelli-Shanks method, two squares use
  Cornacchia's algorithm, and Miller's method tries prime bases up to Bach's
  bound, which the 2026 proof made unconditional.

The [architecture page](architecture.md#factoring-large-numbers) describes the
driver in more detail.

#### Changes from the plan

- **Size limit.** The plan proposed the 2^21-bit limit for
  `factor_with_bound` and the recognizer only. The limit now covers all
  `BigInteger` arithmetic as well, as decision 1 below records.
- **Public arithmetic.** The plan proposed keeping the arithmetic inside the
  library. It is public, as decision 2 below records.
- **A shorter product tree.** The tree stops at nodes of 4,096 words, and the
  library combines those top nodes modulo n. For the bound 2^24, the whole
  tree took 2.1 seconds to build and 83 MB of memory, against 0.22 seconds and
  65 MB for the shorter tree. The product of every prime is only needed modulo
  n, which the top nodes give directly.
- **Exact division.** Each prime that the tree finds is divided out with
  exact division, which also gives its exponent. This replaces the step of
  repeated squaring in Bernstein's method for smooth parts, which #12 cites.
- **Statuses.** The three statuses are the plan's: prime, composite, and
  unknown. A part that passes the base-2 test but is larger than
  `maximum_proof_bits` gets the status unknown, so the caller can limit the
  time spent on proofs without the library ever calling a part "probably
  prime". Before that, such a part also gets the test to base 3, because
  every composite Mersenne number 2^p - 1 passes the test to base 2.
- **Cofactor kinds.** `CofactorKind::prime` exists for a cofactor below the
  square of the bound, but `factor_with_bound` cannot return it. With bounds
  up to 2^24, such a cofactor is below 2^64, so the library factors it
  completely and returns `CofactorKind::one`.

#### Done when

- [x] The new arithmetic matches separate reference arithmetic in the tests:
  `test-big-arithmetic`, `test-big-integer`, and the `big-factor` check of the
  verification tool.
- [x] `factor_with_bound` matches `factor` below 2^64, in `test-big-factor`.
- [x] Each factor-finding method finds a prime that was built so that only
  that method's group order is smooth, which is the test that #11 suggests.
  `test-factor-finding` builds primes whose p - 1 or p + 1 has only small
  prime factors, and curves whose point orders it confirms with its own
  arithmetic.
- [x] The verification tool has a `big-factor` check, and the benchmark has a
  section for the arithmetic and factoring of large numbers.

### Phase 3: structured numbers and the RSA key audit

The project owner split phase 3 into two pull requests. Phase 3a builds the
recognizer for combinatorial numbers, the prime exponents, the split of
4y^4 + 1, the module for numbers of the form b^n + c, and the RSA key audit.
Phase 3b holds the work that phase 2 left with known limits. The
[usage page](usage.md#combinatorial-numbers) shows how to call the functions of
phase 3a, and the [how-to page](how-to/audit-rsa-keys.md) shows how to run the
key audit tool.

| Operation | What it returns | Source |
|---|---|---|
| `recognize_combinatorial_number`, `factor_combinatorial_number`, `combinatorial_factors`, `combinatorial_value`, `combinatorial_factor_bound`, `maximum_combinatorial_index` | The central binomial coefficients, Catalan numbers, and ternary Fuss-Catalan numbers that equal a value, the factors of any member, and the prime factors of a value up to twice its bit length | #12 |
| `split_sophie_germain` | The two parts of a number 4y^4 + 1 | #12 |
| `factorial_exponent`, `binomial_exponent`, `q_factorial_exponent`, `q_binomial_exponent`, `multiplicative_order_modulo_prime` | The exponent of a prime in n!, C(n, k), and their q-analogs, and the order of a number modulo a prime | #8 |
| `power_plus_constant_remainder`, `divides_power_plus_constant`, `exponent_in_power_minus_one`, `exponent_in_power_plus_one`, `find_small_factors_of_power` | Remainders, exact prime exponents, and small prime factors of b^n + c, without building it | The [side research](research-factoring.md#divisibility-of-bn--c-without-expanding-it) |
| `read_moduli`, `parse_modulus`, `audit_moduli`, `batch_gcd`, `has_roca_fingerprint`, `find_close_prime_factor`, and the tool `prime-capacitor-audit-keys` | Public RSA moduli read from text, and the known weaknesses found in them | #11 |

#### Phase 3a: built and in review

- [x] **Recognizing combinatorial numbers.** From #12, recognize central
  binomial coefficients, Catalan numbers, and ternary Fuss-Catalan numbers
  from their value alone. A match counts only when the product of its
  predicted prime powers equals the input exactly. When no family matches,
  `factor_combinatorial_number` uses `factor_with_bound` with a bound of twice
  the bit length, which #12 proves is enough for these families.
- [x] **Prime exponents without expanding.** From #8, compute the exponent of a
  prime in n!, in binomial coefficients, and in their q-analogs, without
  building the numbers.
- [x] **An algebraic split.** From #12, split 4y^4 + 1 into
  (2y^2 - 2y + 1)(2y^2 + 2y + 1). Each part has the status prime, composite,
  or unknown, and only the first two are proven.
- [x] **RSA key audit.** From #11, a library module and a command-line tool
  that read public RSA moduli and look for known weaknesses. The checks are
  - batch greatest common divisors across many moduli,
  - primes that are too close together,
  - smooth p - 1, p + 1, and ECM group orders,
  - the ROCA fingerprint, with its parameters taken from the published paper and
    checked before use.

  The tool reads only public values. The library does not run in constant
  time, so it must never be given private keys.
- [x] **Divisibility of numbers of the form b^n + c without expanding them.**
  From the side research that the
  [research page](research-factoring.md#divisibility-of-bn--c-without-expanding-it)
  records, a module that works on b^n + c without building the number, so n
  can be far larger than the capacity of a `BigInteger`.
  - Test whether a 64-bit number divides b^n + c, with arithmetic modulo that
    number.
  - Give the exact exponent of a prime p in b^n - 1 and in b^n + 1 with the
    lifting-the-exponent lemma.
  - Search for small factors of b^n + 1 and b^n - 1 only in the residue classes
    that their prime factors must lie in. For example, every prime factor of
    2^p - 1, with p an odd prime, has the form 2kp + 1 and leaves a remainder of
    1 or 7 when divided by 8.

  These checks find factors and exponents. They cannot prove that b^n + c is
  prime, or that all its factors were found.

#### Design

- **Combinatorial numbers.** The exponent of each prime in a member comes from
  Legendre's formula, over the primes up to 2n or 3n from a segmented sieve.
  The recognizer estimates the index of each family from the bit length, tries
  the estimate and its two neighbors, and screens each one with the exponents
  of 2, 3, 5, 7, 11, and 13 before it builds the member and compares it.
- **Prime exponents.** The exponents in q-factorials and q-binomials use the
  order of q modulo p, which comes from the 64-bit `factor` of p - 1, and the
  lifting-the-exponent lemma. `binomial_exponent` also counts the carries of
  Kummer's theorem and checks that both answers agree.
- **b^n + c.** An odd modulus uses Montgomery arithmetic. An even modulus is
  split into a power of two and an odd part, and the two remainders are joined
  with the Chinese remainder theorem.
- **Key audit.** The batch greatest common divisors use a product tree and a
  remainder tree, by Algorithm 1 of "Mining Your Ps and Qs". The ROCA test
  finds, for each prime up to 167, the exponent of 65537 that gives the
  modulus, and checks that one exponent fits them all.

The [architecture page](architecture.md#structured-numbers-and-the-key-audit)
describes the modules in more detail.

#### Changes from the plan

- **More audit checks.** Besides the four checks the plan listed, the audit
  reports moduli that appear more than once, moduli with a small prime factor,
  and moduli that it could not show to be composite.
- **More functions.** The plan named the exponent in b^n - 1 and a divisor
  test for primes. The multiplicative order modulo a prime, the exponent in
  b^n + 1, and the remainder of b^n + c modulo any 64-bit number are public
  too.
- **No C functions.** The functions of phase 3a have no C interface.

#### Done when

- [x] The recognizer agrees with enumerated values for indices 1 to 128 and
  rejects their neighbors, in `test-structured-numbers`. The long tier goes
  up to index 1,024.
- [x] The exponents match expanded products for small inputs, in
  `test-valuations`.
- [x] The divisibility checks agree with the expanded numbers, in
  `test-power-forms`, which compares them with b^n + c built in full and with
  a separate modular power.
- [x] Each audit check finds the weak keys in a set generated by the tests, in
  `test-key-audit`. The CTest run `prime-capacitor-audit-keys-example` checks
  that the tool finds the 4 weak moduli of `tools/audit-keys-example.txt`.

#### Phase 3b: planned

These parts of phase 2 work but have known limits.

- [ ] **ECM.** ECM has no Brent-Suyama extension and no fast second stage based
  on polynomial arithmetic (the FFT stage 2 of GMP-ECM). Its second stage costs
  about one multiplication for each prime up to B2, so it takes longer than
  the first stage with the B2 values of the GMP-ECM table. The B2 values of
  the rows for 60 and 65 digits are above the limit of the prime sieve, so
  the driver lowers them.
- [ ] **Fast paths near the capacity.** The internal k-th root,
  `inverse_modulo`, and `power_modulo` with an even modulus have no fast paths
  for numbers near the capacity of 2,097,152 bits.
- [ ] **Perfect powers above 131,072 bits.** The driver skips the check for
  perfect powers above 131,072 bits, because that check, which takes k-th
  roots, took 55 seconds on a number of 2^21 - 1 bits.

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

### Decisions

The project owner made the first three decisions during phase 2 and the fourth
during phase 3.

1. **Size limit for factoring large numbers.** Decided. The examples in #12
   have about a million bits, while the primality functions accept up to
   131,072 bits. A `BigInteger` now has a separate capacity of 2^21 bits
   (2,097,152) for arithmetic, for bounded factoring, and for the recognizer in
   phase 3. "Is prime", next prime, previous prime, and
   `is_prime_bounded_base` stay at 131,072 bits and throw `std::length_error`
   above it. The plan had proposed the larger limit for `factor_with_bound`
   and the recognizer only.
2. **Public arithmetic on `BigInteger`.** Decided. The arithmetic is public:
   the operators, `divide`, `gcd`, `inverse_modulo`, `integer_square_root`,
   and `power_modulo`. The plan had recommended keeping it inside the library,
   and the project owner chose to make it public.
3. **Faster multiplication.** Decided. The Karatsuba method is written in this
   repository, with thresholds of 32 words for products and 64 words for
   squares, both measured. Toom-3, FFT multiplication, or GMP as an optional
   backend stay out unless measurements show the need. This follows open
   decision 4 of the [plan for the exact library](exact-library-plan.md).
4. **Input format for the key audit.** Decided. The tool reads moduli in
   decimal or as `0x` followed by hexadecimal digits, one per line. The
   [how-to page](how-to/audit-rsa-keys.md#step-2-extract-moduli-with-openssl)
   shows how to extract a modulus with `openssl`, and the tool has no parser
   for PEM or DER files. This was the recommendation.

### Status

| Phase | Status |
|---|---|
| 1. Factoring and helpers for 64-bit numbers | Done. See the [usage page](usage.md#factoring-and-helpers). |
| 2. Arithmetic and factor finding for large numbers | Done, merged in pull request 16. See the [usage page](usage.md#arithmetic-on-large-numbers). |
| 3a. Structured numbers, b^n + c, and the RSA key audit | Built and in review. See the [usage page](usage.md#combinatorial-numbers) and the [how-to page](how-to/audit-rsa-keys.md). |
| 3b. Faster ECM and fast paths near the capacity | Not started |
| 4. Exact proofs carried over from the earlier plan | Not started |

### Conclusion

Phase 1 gives the library exact factoring and a set of exact helpers for 64-bit
numbers. Phase 2 extends arithmetic and factoring to large numbers of up to
2,097,152 bits. Phase 3a adds the structured tools from #12, the prime exponents
from #8, the divisibility checks for b^n + c, and the key audit from #11. Phase
3b will make ECM and some arithmetic near the capacity faster. Phase 4 finishes
the exact proofs that the earlier plan left open. To follow the work, read the [roadmap](roadmap.md) and
the issues linked below.

### Additional resources

- [Research on factoring](research-factoring.md)
- [Plan for the exact library](exact-library-plan.md)
- [Roadmap](roadmap.md)
- [Usage of the C++ library](usage.md)
- [Auditing RSA public keys](how-to/audit-rsa-keys.md)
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
- [GMP-ECM README](https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/README): the
  source of the ECM bounds and curve counts that `factor` follows

[Back to project README](../README.md)
