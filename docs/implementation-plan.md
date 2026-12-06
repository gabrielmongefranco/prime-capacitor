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

> **Status:** phases 1, 2, 3a, and 3b are done. Phase 4 is built and in
> review. The [status table](#status) at the end of the plan is updated with
> each phase.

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
key audit tool. Phase 3b adds no public functions, and the
[architecture page](architecture.md#factor-finding) describes its second stage.

| Operation | What it returns | Source |
|---|---|---|
| `recognize_combinatorial_number`, `factor_combinatorial_number`, `combinatorial_factors`, `combinatorial_value`, `combinatorial_factor_bound`, `maximum_combinatorial_index` | The central binomial coefficients, Catalan numbers, and ternary Fuss-Catalan numbers that equal a value, the factors of any member, and the prime factors of a value up to twice its bit length | #12 |
| `split_sophie_germain` | The two parts of a number 4y^4 + 1 | #12 |
| `factorial_exponent`, `binomial_exponent`, `q_factorial_exponent`, `q_binomial_exponent`, `multiplicative_order_modulo_prime` | The exponent of a prime in n!, C(n, k), and their q-analogs, and the order of a number modulo a prime | #8 |
| `power_plus_constant_remainder`, `divides_power_plus_constant`, `exponent_in_power_minus_one`, `exponent_in_power_plus_one`, `find_small_factors_of_power` | Remainders, exact prime exponents, and small prime factors of b^n + c, without building it | The [side research](research-factoring.md#divisibility-of-bn--c-without-expanding-it) |
| `read_moduli`, `parse_modulus`, `audit_moduli`, `batch_gcd`, `has_roca_fingerprint`, `find_close_prime_factor`, and the tool `prime-capacitor-audit-keys` | Public RSA moduli read from text, and the known weaknesses found in them | #11 |

#### Phase 3a: done, merged in pull request 17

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

#### Phase 3b: done, merged in pull request 18

Phase 3b removes the known limits that phase 2 left. No public function was
added and no signature changed.

- [x] **A fast second stage for ECM, p - 1, and p + 1.** The three methods now
  have a second stage based on polynomial arithmetic, the fast Fourier transform
  (FFT) continuation of Montgomery that GMP-ECM uses. For one curve on a number
  of 287 bits, the second stage of the 30-digit row of the GMP-ECM table took
  0.20 seconds instead of 0.58, and that of the 40-digit row 1.9 seconds instead
  of 22.5. From 35 digits on, the second stage now takes less time than the
  first.
- [x] **The full B2 of the table.** The rows for 60 and 65 digits ask for B2
  values above the limit of the prime sieve. The polynomial second stage
  accepts them, so `factor` now runs every row with the B2 of the table.
- [x] **Fast paths near the capacity.** Division, greatest common divisors,
  inverses, k-th roots, and powers modulo odd and even numbers have new
  methods for large numbers. At 2^21 - 1 bits, a power with a 64-bit exponent
  modulo an even number took 8.9 seconds instead of 115, and the perfect-power
  check of a random odd number took 0.16 seconds instead of 55.
- [x] **Perfect powers at every size.** `factor` checks every part for perfect
  powers, up to the capacity of 2,097,152 bits. It found that
  (2^1048573 - 1)^2, a number of 2,097,146 bits, is a square in about 2
  seconds. Before, it skipped the check above 131,072 bits and reported the
  number as one part with exponent 1.

#### Design

- **Polynomial arithmetic.** `src/polynomial-arithmetic.cpp` works on
  polynomials whose coefficients are numbers modulo n, in Montgomery form. A
  product whose shorter factor has 32 or more coefficients uses a
  number-theoretic transform modulo up to 288 primes between 2^61 and 2^62,
  with up to 2^18 points, and Garner's method rebuilds each coefficient from
  its remainders. Shorter products use the schoolbook method. On top of the product, the
  module builds product trees by halving the list of roots, computes
  reciprocals with Newton's method, takes remainders, and evaluates a
  polynomial at every root of a tree.
- **The polynomial second stage.** It follows sections 8.2 and 8.3 of "FFT
  extension for algebraic-group factorization algorithms" by Brent, Kruppa, and
  Zimmermann, and the file `stage2.c` of GMP-ECM. The step is d = 2,310 * 2^a
  for a level a from 0 to 8, and the baby steps are the dF = 240 * 2^a numbers j
  below d / 2 that share no factor with d. The stage builds F, the product of
  X - x_j over the baby steps, and for each block of dF giant steps the product
  G of X - y_i. It keeps the product of G - F modulo F over the blocks, and
  evaluates it at every x_j at the end. A plan takes the smallest level that
  needs at most 8 blocks, or the highest level allowed when none does. A level
  is allowed while d / 2 is at most B1, the memory estimate stays at or below
  256 MiB (mebibytes; one MiB is 1,048,576 bytes), and at most 288 transform
  primes are needed. A plan needs B1 of at least 1,155 and n of at most 137
  words (about 8,700 bits), and accepts B2 up to 2^50.
- **The choice of second stage.** A B2 at or above the limit of the prime
  sieve always takes the polynomial stage. A smaller B2 takes it when
  B2 - B1 reaches a minimum range that grows with the size of n, which the
  table under "Changes from the plan" gives, and the standard continuation
  otherwise.
- **Division.** A division whose divisor and quotient both have at least 48
  words uses the divide-and-conquer method of Algorithms 1.8 and 1.9 of
  "Modern Computer Arithmetic" by Brent and Zimmermann (MCA), which takes
  about as long as a few Karatsuba products. A divisor much longer than the
  quotient uses a short path that divides the top words and corrects the
  quotient by at most 1 in each direction.
- **Powers modulo a number.** An odd modulus of 192 words or more uses
  Montgomery reduction with Karatsuba products (MCA Algorithm 2.7). An even
  modulus 2^s * m is split into its power of two and its odd part m. The
  power modulo 2^s uses products cut to s bits, and the two results are
  joined with the Chinese remainder theorem and checked.
- **Greatest common divisors and inverses.** Lehmer's method now applies its
  quotients to both numbers in one pass, in place and without allocating
  memory. An inverse modulo a power of two uses Newton's iteration (MCA
  section 2.5). An inverse modulo an even number 2^s * m joins the inverses
  modulo 2^s and modulo m. Every inverse is checked before it is returned.
- **Exact roots and perfect powers.** For an odd exponent k, the library
  finds the only candidate root modulo a power of two with Newton's method,
  by Algorithm N2 of Bernstein's paper "Detecting perfect powers in
  essentially linear time", then checks it. The quick filter by remainders
  runs first when k is below 127 or the number has fewer than 3,584 bits,
  where it was measured to be faster. Every root that the library returns is
  checked by raising it to the k-th power.

#### Changes from the plan

- **No Brent-Suyama extension.** The plan listed it as missing. It was left
  out because its gain is small. Table 1 of the GMP-ECM README shows 5 to 12
  percent fewer curves for the rows from 30 to 65 digits. It needs the
  curves in Weierstrass form with affine additions, which the x-only
  arithmetic of this library cannot do. An estimate based on the measured
  time of one product put its cost at about 20 percent more second-stage time,
  and about 27 percent for the 65-digit row, so the net gain is close to zero.
  The project owner has not yet confirmed this choice, which is open decision
  5 below.
- **A number-theoretic transform for polynomial products.** Decision 3 keeps
  FFT multiplication out unless measurements show the need. The products of
  polynomials inside the second stage use a transform modulo several primes,
  and nothing else does: `BigInteger` multiplication still uses the Karatsuba
  method. Measured at 287 bits, a product of two polynomials of 16,384
  coefficients took 0.039 seconds with the transform, against 0.575 seconds
  with the Karatsuba product of the packed coefficients. The design
  projected about 785 seconds for the second stage of the 65-digit row with
  the transform, against about 9,300 seconds with the Karatsuba product and
  about 632 seconds for the first stage. Whether this counts as the measured
  need is open decision 6 below.
- **A minimum range for each size of n.** The polynomial stage costs more
  next to the standard continuation as n grows, so the automatic choice uses
  it only when B2 - B1 is at least the range in this table. Each range was
  measured with the p - 1 method and checked with one ECM curve.

  | Size of n, in 64-bit words | Smallest B2 - B1 for the polynomial stage |
  |---|---:|
  | Up to 5 (320 bits) | 10,000,000 |
  | 6 and 7 | 15,000,000 |
  | 8 to 12 | 30,000,000 |
  | 13 to 16 | 40,000,000 |
  | 17 to 24 | 50,000,000 |
  | 25 to 137 | 70,000,000 |

  So the 25-digit row of the table uses the polynomial stage only for n of up
  to 5 words, and every row from 30 digits on uses it at every size. For n of
  up to 5 words, `factor` with 25 digits can give a different factor than
  before phase 3b, because its second stage tries the primes in another
  order.
- **The public bound stays.** `find_factor_p_minus_1`, `find_factor_p_plus_1`,
  and `find_factor_ecm` still refuse a B2 of `maximum_search_bound`
  (1,099,540,988,100) or more, as their documentation states, although the
  internal methods accept up to 2^50. Only `factor` uses the larger bounds.
  This is open decision 7 below.
- **A memory limit of 256 MiB.** The plan of a second stage keeps its memory
  estimate at or below 256 MiB. The largest plans come closest to the limit
  at 8 words (512 bits), estimated at 255.4 MiB, and at 100 words (6,400
  bits), estimated at 255.8 MiB. For a whole program running one curve with
  the largest plan at 512 bits, the measured peaks were 220 to 228 MiB in 3
  runs, and 214 MiB for p - 1. At 6,400 bits they were 222 MiB for one curve
  and 214 MiB for p - 1. The peaks at other sizes were lower: 155 MiB at 287
  bits and 182 MiB at 1,024 bits. This is open decision 8 below.
- **No half-gcd.** Lehmer's method still takes time that grows with the square
  of the size: at 2^21 - 1 bits, a greatest common divisor took 3.2 seconds
  and an inverse modulo an odd number 6.7 seconds. A subquadratic half-gcd
  (MCA section 1.6.3) is left as a `TODO` in the code. This is open decision
  9 below.

#### Done when

- [x] The second stage met the targets set before the work, for one curve on
  a number of 287 bits. It took 0.20 seconds at 30 digits (target 0.25), 0.67
  at 35 (0.8), 1.9 at 40 (2.5), 4.9 at 45 (8), and 13 at 50 (25). The rows
  for 55 to 65 digits were not run whole. Their second stage is estimated from
  the measured time per block at 0.42 to 0.93 times their first stage, where
  the target was 1.5 times.
- [x] The polynomial products, trees, reciprocals, remainders, and
  evaluations match slow reference methods and values computed independently
  with exact integers, in `test-polynomial-arithmetic`.
- [x] The polynomial second stage finds exactly the primes that the test
  predicts with its own arithmetic, in the sweeps of `test-factor-finding`,
  and the rows for 60 and 65 digits have plans for the numbers that `factor`
  searches.
- [x] The fast paths match slow arithmetic written for the tests, at sizes up
  to the capacity, in `test-large-numbers`. Their measured times met the
  targets set before the work, such as 2.0 seconds for the perfect-power check
  and 13 seconds for a power modulo an even number at 2^21 - 1 bits.
- [x] `factor` finds the exponent of a perfect power above 131,072 bits, in
  `test-large-numbers`.
- [x] The benchmark has rows for the new paths.

### Phase 4: exact proofs carried over from the earlier plan

These items were open in the [roadmap](roadmap.md) and in milestone 6 of the
[plan for the exact library](exact-library-plan.md). The plan said:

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

#### Phase 4: built and in review

- [x] **APR-CL.** `prove_prime_apr_cl` proves numbers of up to 4,096 bits
  prime or composite with the Jacobi sum test of Cohen and Lenstra. It answers
  unknown only when its search for an extra prime runs out.
- [x] **ECPP with certificates.** `prove_prime_ecpp` proves numbers of up to
  16,384 bits prime by the method of Atkin and Morain and returns a
  certificate in the project's own [format](certificate-format.md). It
  returns prime only after the independent checker has accepted that
  certificate.
- [x] **The checker.** `check_primality_certificate` and the tool
  `prime-capacitor-check-certificate` check certificates of version 1. The
  checker shares no code with the prover, and a CTest test enforces that.
- [x] **Strict mode for large numbers.** For a `BigInteger` of 2^64 and above,
  strict mode uses the tests for special forms, APR-CL and ECPP, and throws
  `ProofNotFoundError` when none decides. It never uses the bounded-base test
  there. C has three strict decimal functions that return `PC_NO_PROOF`.
- [x] **The benchmark has run.** The
  [benchmarks page](benchmarks.md#primality-proofs) has the measured times of
  the bounded-base test, APR-CL, ECPP and the certificate check at 256 to
  2,048 bits, with and without IFMA, on one thread and on four.

#### Design

- **Strict routing.** `detail::is_prime_strict` in `src/big-primality.cpp`
  runs trial division, the special forms, the strong test to base 2, APR-CL up
  to 4,096 bits and ECPP up to 16,384 bits, in that order, and throws
  `ProofNotFoundError` with a message that names the methods it tried. The
  strict searches sieve as before and send every survivor through the same
  steps. A set of test settings, `StrictRoutingHooks`, can force either proof
  to answer unknown and counts the calls, so the tests reach
  `ProofNotFoundError` without minutes of work.
- **APR-CL** uses a fixed list of 26 values of t from 60 to 21,621,600. It
  shrinks s for each number by the cost per bit of each prime q, multiplies
  in the rings of roots of unity with lazy reduction in a Montgomery context
  with one spare word, follows the 1984 paper of Cohen and Lenstra for
  condition L_p, p = 2 included, and runs the pairs on threads. It checks the
  norm of every Jacobi sum and computes every composite answer of a pair a
  second way.
- **ECPP** takes its discriminants from a table of 1,225 class polynomials
  with class number at most 16, generated offline by
  `tools/generate-class-polynomials.py`. Its down-run backtracks when a
  number cannot continue, and its up-run finds the curves and points on
  threads. Every step is checked with exact affine arithmetic before it is
  kept.
- **Certificates** use the project's own text format, version 1, defined on
  the [certificate format page](certificate-format.md). It stores every value,
  has one fixed grammar, and defines the order of the checks, so two checkers
  report the same problem on the same line.
- **The checker** treats a certificate as untrusted input. It enforces the
  size, line, digit and work limits before it converts a number, never echoes
  input bytes, and maps every arithmetic error to a failed check. It may
  include only public headers.
- **Tests.** `test-apr-cl`, `test-ecpp`, `test-primality-certificate` and
  `test-primality-proof` are new, with quick and long tiers. The fuzz target
  `prime-capacitor-fuzz-certificate` and its standalone program feed changed
  certificates to the checker. The new file `data/test-vectors-proofs.csv`
  holds large primes with Pocklington certificates and composite numbers
  that pass base 2, and the long tier checks every row in C++.

#### Changes from the plan

- **Standard mode uses APR-CL from 768 to 4,096 bits.** The plan kept the
  bounded-base test in standard mode unless the benchmark showed APR-CL
  faster at a size with and without IFMA. It was: at 768 bits APR-CL took
  0.42 seconds against 0.50 seconds for the bounded-base test with IFMA and
  2.85 seconds without it. At 512 bits it was slower with IFMA, so the
  bounded-base test stays below 768 bits. When APR-CL answers unknown,
  standard mode falls back to the bounded-base test.
- **No IFMA kernels for APR-CL.** The plan allowed them only if scalar APR-CL
  did not beat the bounded-base test with IFMA at 1,024 bits. It did, with
  1.33 seconds against 1.77.
- **The 30 to 70 times of issue #11 do not hold.** At 1,024 to 2,048 bits,
  APR-CL was 1.3 to 2.4 times as fast as the bounded-base test with IFMA, and
  ECPP 1.0 to 2.1 times. Without IFMA, APR-CL was 7.3 to 12.9 times as fast.
  Issue #11 had estimated the bounded-base test at 33 seconds for 1,024 bits
  and 790 seconds for 2,048 bits, about 20 times the measured times.
- **ECPP stops at about 3,000 bits.** With the table of class number up to 16,
  ECPP proved 10 of 10 random primes at 1,024 bits, 9 of 10 at 1,536 bits and
  7 of 10 at 2,048 bits, and usually answers unknown above about 3,000 bits.
  Strict mode therefore throws `ProofNotFoundError` for most primes between
  4,097 and 16,384 bits that have no special form. Nearly every composite
  number of that size fails trial division or the strong test to base 2
  before ECPP runs, so strict mode answers for it.
- **The proof test vectors** include composite numbers of 256, 512 and 768
  bits as well as the planned ones of 1,024 to 2,048 bits, so that the
  benchmark takes its composite inputs of every size from the file.
- **The research notes on PARI/GP** are a section of the
  [research page](research-factoring.md#primality-proofs-in-other-libraries)
  instead of a page of their own.

#### Decisions for phase 4

The project owner answered four questions on 2026-12-01:

1. **Strict mode for numbers of 2^64 and above.** Answer: run APR-CL up to
   4,096 bits, then ECPP up to 16,384 bits, then throw `ProofNotFoundError`;
   never fall back to the bounded-base test; give C callers strict decimal
   functions that can return `PC_NO_PROOF`.
2. **Certificate format.** Answer: the project's own versioned text format,
   version 1, with no PARI/GP or Primo output.
3. **A Python checker.** Answer: none. Only the C++ checker and its tool.
   Offline Python generators that use only the standard library stay allowed,
   and C++ tests check their output.
4. **IFMA for APR-CL.** Answer: build scalar APR-CL first and measure; add
   IFMA kernels only if it does not beat the bounded-base test with IFMA at
   1,024 bits. It did, so there are none.

Where the owner did not decide, these defaults were taken, each for the
reason given:

- Strict mode below 2^64 is unchanged, because the 64-bit functions cannot
  fail and cannot run APR-CL.
- Standard mode uses APR-CL only where it was faster with and without IFMA,
  which is 768 to 4,096 bits.
- The class polynomial table stops at class number 16, is computed offline,
  and is checked by tests; the proof does not depend on it.
- The certificate checker has a work limit of 2^28 units, so that a valid
  certificate cannot keep it busy for hours; the worst case, estimated from
  measured step times, is about 19 minutes on the computer used for the measurements, below the 30 minutes that the design allowed. `FactorOptions::maximum_proof_bits` stays 1,024.
- The checker ships as the separate tool `prime-capacitor-check-certificate`.
- Nobody contacts the PARI/GP developers; the findings are recorded on the
  research page.
- "Rejects changed certificates" means every change to what a certificate
  proves and to every value that is not interchangeable. Replacing y by
  n - y, x by another root, or a Pocklington base by another valid base still
  gives a correct proof, and the tests expect the checker to accept it.
- The version stays 0.4.0.

On 2026-12-06 the owner reviewed these defaults after pull request 19 merged and
kept two that change behavior: standard mode goes on using APR-CL from 768 to
4,096 bits, and the class polynomial table stays at class number 16, so strict
mode throws `ProofNotFoundError` for most primes from 4,097 to 16,384 bits that
have no special form.

#### Done when

- [x] APR-CL and ECPP agree with the bounded-base test on random primes and
  composite numbers from 65 to 1,024 bits, on the large test vectors, and on
  the proof test vectors up to 1,024 bits, in `test-apr-cl`, `test-ecpp` and
  `test-primality-proof`. Every row of `data/test-vectors-proofs.csv`, up to
  2,048 bits, is checked in C++ in the long tier.
- [x] Both proofs agree with the known Mersenne and Proth primes, called
  directly without the tests for special forms, in `test-apr-cl` and
  `test-ecpp`. ECPP may answer unknown above the size it reaches, and never
  gives a wrong answer.
- [x] The checker rejects changed certificates, in the owner's meaning, in
  `test-primality-certificate`: every single change to every number of the
  committed certificates, every structural change, and the forged
  certificate for a composite number. The interchangeable changes are
  accepted, as the [format page](certificate-format.md#changed-certificates)
  explains.
- [x] The ECPP benchmark has run, and the [benchmarks page](benchmarks.md#primality-proofs)
  states the measured times and ratios.
- [x] Results are exact. Each proof returns prime, composite, or unknown, and
  no function, comment or page describes a number in any other way.
- [x] Strict mode does not depend on GRH for 2^64 and above.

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

### Decisions from phase 3b

These questions came up while building phase 3b. The project owner decided each
one on 2026-12-06, in every case the recommendation given during phase 3b.

5. **Brent-Suyama extension.** Decided against, not left as unfinished work, for
   the reasons under [changes from the plan](#changes-from-the-plan-2). It needs
   5 to 12 percent fewer curves but adds about 20 percent to the second stage
   and needs Weierstrass arithmetic, so the net gain is close to zero.
6. **Transform for polynomial products.** Decided. The number-theoretic
   transform stays inside the polynomial module, and the measurement is taken as
   the need that decision 3 asks for. The other choice, a Karatsuba product of
   the packed coefficients, would leave the second stage of the 45 to 65 digit
   rows 3 to 15 times as slow as their first stage.
7. **Larger B2 for the public functions.** Decided. The current limit stays. The
   three public methods could accept B2 up to 2^50 when the polynomial second
   stage has a plan, which would stay source compatible but relax a documented
   rule; that change waits for a later change of its own, if a caller needs it.
8. **Memory of the second stage.** Decided. The fixed limit of 256 MiB stays.
   Every measured peak stayed below it; the worst case measured was about 228
   MiB, for one curve on a number of 512 bits. A limit that the caller sets
   would need a new public option.
9. **Half-gcd.** Decided. It is left for later. Lehmer's method met the targets
   at the capacity, and a half-gcd would only make the largest sizes faster.
10. **A shorter perfect-power check inside `factor`.** Decided. It is left for
    later. Every part that `factor` checks has no prime factor below the
    trial-division bound T, 2^20 by default, so it can only be a k-th power for k
    up to log_T of the part (Bernstein, section 22). A check that takes T into
    account would try about 20 times fewer exponents, but the full check already
    takes about 0.2 seconds at the capacity.

### Status

| Phase | Status |
|---|---|
| 1. Factoring and helpers for 64-bit numbers | Done. See the [usage page](usage.md#factoring-and-helpers). |
| 2. Arithmetic and factor finding for large numbers | Done, merged in pull request 16. See the [usage page](usage.md#arithmetic-on-large-numbers). |
| 3a. Structured numbers, b^n + c, and the RSA key audit | Done, merged in pull request 17. See the [usage page](usage.md#combinatorial-numbers) and the [how-to page](how-to/audit-rsa-keys.md). |
| 3b. Faster ECM and fast paths near the capacity | Done, merged in pull request 18. See the [architecture page](architecture.md#factor-finding) and the [benchmarks page](benchmarks.md#arithmetic-and-factoring-of-large-numbers). |
| 4. Exact proofs carried over from the earlier plan | Built and in review. See the [architecture page](architecture.md#proofs-for-large-numbers), the [usage page](usage.md#primality-proofs-and-certificates), and the [certificate format page](certificate-format.md). |

### Conclusion

Phase 1 gives the library exact factoring and a set of exact helpers for 64-bit
numbers. Phase 2 extends arithmetic and factoring to large numbers of up to
2,097,152 bits. Phase 3a adds the structured tools from #12, the prime exponents
from #8, the divisibility checks for b^n + c, and the key audit from #11. Phase
3b gives ECM, p - 1, and p + 1 a fast second stage and makes arithmetic near
the capacity faster. Phase 4 finishes the exact proofs that the earlier plan
left open: APR-CL, ECPP with certificates and an independent checker, strict
mode without the bounded-base test for large numbers, and the benchmark. To follow the work, read the [roadmap](roadmap.md) and the issues
linked below.

### Additional resources

- [Research on factoring](research-factoring.md)
- [Primality certificate format](certificate-format.md)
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
- [FFT extension for algebraic-group factorization algorithms](https://maths-people.anu.edu.au/brent/pd/rpb264.pdf):
  the chapter by Brent, Kruppa, and Zimmermann that the polynomial second
  stage follows
- [GMP-ECM stage 2 source](https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/stage2.c):
  the second stage of GMP-ECM
- [Modern Computer Arithmetic](https://members.loria.fr/PZimmermann/mca/mca-cup-0.5.9.pdf):
  the book by Brent and Zimmermann with the division, reduction, and inverse
  algorithms of phase 3b
- [Detecting perfect powers in essentially linear time](https://cr.yp.to/papers/powers-ams.pdf):
  the paper by Bernstein behind the exact roots

[Back to project README](../README.md)
