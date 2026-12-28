<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Factoring, modular tools, and proofs

[Back to project README](../README.md)

This page explains how the library factors numbers, what its modular tools do, and how it
proves that a large number is prime. It covers the methods behind each operation and the
reason each one was chosen. It is written for maintainers and contributors. The
[usage page](usage.md) shows how to call these functions, and the
[architecture page](architecture.md) shows how the code is laid out.

Every answer here is exact. The library reports a number as prime, composite, or unknown, and
never as "probably prime".

### Factoring and helpers for 64-bit numbers

These operations work on unsigned 64-bit integers.

| Operation | What it returns |
|---|---|
| `factor(n)` | The prime factors of n, in ascending order, with their exponents |
| `factor_range(first, last, visit)` | The factors of every number in a range, one number at a time |
| `prime_power(n)` | The prime p and exponent e when n is p^e with e of at least 2 |
| `smallest_nonresidue(p)` | The smallest number that is not a square modulo the prime p |
| `sqrt_mod_prime(a, p)` | The smaller square root of a modulo p |
| `kth_root_mod_prime(a, k, p)` | A k-th root of a modulo p |
| `primitive_root(p)` | The smallest number whose powers give every nonzero value modulo p |
| `two_squares(n)` | x and y with x^2 + y^2 = n, with the largest x |
| `four_squares(n)` | Four numbers whose squares add up to n |
| `least_prime_in_progression(a, q)` | The least prime whose remainder modulo q is `a % q` |
| `next_prime_in_progression(n, a, q)` | The least prime above n whose remainder modulo q is `a % q` |
| `prime_count_bounds(x)` | Proven lower and upper bounds on the number of primes up to x |
| `nth_prime_bounds(n)` | Proven lower and upper bounds on the n-th prime |

#### The factoring method

`factor` divides out the primes below 1,024. It then splits what is left with Pollard's rho
method in Brent's form, which reuses the library's Montgomery arithmetic. If the rho method
fails 16 times, the library switches to trial division, which always finds a factor. The tests
turn the rho method off so that this fallback path is covered.

Before returning, `factor` checks that each prime passes "is prime" and that the factors
multiply back to the input. A failed check throws an error that marks a defect in the library.

`factor_range` sieves the range in blocks of 65,536 numbers. Up to about 10^12 it sieves with
every prime up to the square root of the last number, so the sieve alone factors every number.
Above that it sieves with the primes in the built-in table and finishes what is left with
`factor`.

The helpers modulo a prime check that the modulus is prime, and check each answer before
returning it.

#### Proven limits on the searches

Two published bounds apply to these helpers. Lamzouri, Li, and Soundararajan
proved both under the generalized Riemann hypothesis (GRH), and the 2026
proof of GRH for Dirichlet L-functions removes that condition.

- The smallest non-residue modulo a prime p of at least 5 is below ln(p)^2, their Corollary 1.1.
  For a 64-bit prime that is at most 1,967.
- The least prime in the progression is at most (phi(q) * ln(q))^2 when q is
  above 3 and a and q share no factor, by their Corollary 1.2. Here phi(q) is
  the count of integers from 1 to q that share no factor with q.

The bounds limit how far the searches need to look. Correctness comes from
testing each candidate directly. The tests check both bounds where they apply.
The paper gives no limit for primitive roots, so this documentation claims none.

Both progression functions require a positive q and no common factor between
a and q. A progression can have primes beyond the 64-bit range. Both
functions return `std::nullopt` when no answer fits.
For example, `least_prime_in_progression(6, 5)` returns 11, and
`least_prime_in_progression(1, UINT64_MAX)` returns `std::nullopt`.

### Arithmetic and factoring for large numbers

The `BigInteger` class holds up to 2,097,152 bits for arithmetic and factoring. "Is prime",
next prime, and previous prime accept up to 131,072 bits, which is a separate, smaller limit.

| Operation | What it returns |
|---|---|
| `BigInteger` arithmetic: `+`, `-`, `*`, `/`, `%`, `<<`, `>>`, and `divide` | Sums, differences, products, quotients with remainders, and shifts |
| `gcd`, `inverse_modulo`, `integer_square_root`, `power_modulo` | The greatest common divisor, an inverse and a power modulo a number, and the integer square root |
| `factor_with_bound(n, bound)` and `SmallPrimeProducts` | Every prime factor of n up to the bound, with its exponent, and the cofactor that is left |
| `factor(n, options)` for a `BigInteger` | Parts of n, each with an exponent and a status of prime, composite, or unknown |
| `find_factor_p_minus_1`, `find_factor_p_plus_1`, `find_factor_ecm` | One factor of n, or no value |
| `factor_from_lambda_multiple(n, m)` | The prime factors of n, given a multiple m of lambda(n) |
| `sqrt_mod_prime(a, p)` for a `BigInteger` | The smaller square root of a modulo a large prime p |
| `two_squares_of_prime(p)` | x and y with x^2 + y^2 = p for a large prime p |
| `pc_factor_decimal` | The parts of a large number given as decimal text, for C |

#### Arithmetic

`src/big-number-arithmetic.cpp` multiplies with the schoolbook method and switches to the
Karatsuba method at 32 words for products and 64 words for squares. Both thresholds were
measured with the MULX, ADCX, and ADOX loop and with the portable loop, and they keep both
loops within about 5 percent of their best. Division uses Knuth's algorithm D, the greatest
common divisor uses Lehmer's method, roots use Newton's method, and powers modulo an odd number
use Montgomery multiplication.

#### Factoring up to a bound

A number of fewer than 96 words is divided by each prime in turn. A larger number uses a tree
of products of the primes up to the bound. The greatest common divisor of the number and the
product of all those primes holds every prime that divides it, and a walk down the tree finds
them. Each prime found is divided out with exact division, which also gives its exponent. A
cofactor of 2^64 to 8,192 bits gets the strong probable-prime test to base 2.

The tree stops at nodes of 4,096 words, and the library combines those top nodes modulo n. The
product of every prime is only needed modulo n, and the top nodes give that directly. For the
bound 2^24, the shorter tree took 0.22 seconds to build and 65 MB of memory, against 2.1
seconds and 83 MB for a full tree.

#### Finding a factor

The p - 1, p + 1, and elliptic curve methods each have a second stage. The elliptic curve
method uses Montgomery curves chosen with Suyama's parametrization, with sigma = 6, 7, 8, and
so on, so every run gives the same answer.

The driver `factor` removes the primes up to `trial_division_bound`, which is 2^20 by default.
It writes each part that is left as a perfect power when it is one, applies any certified orders
the caller supplied, tests it, and proves it prime with "is prime" when it is at most
`maximum_proof_bits`, which is 1,024 by default. A part above the 8,192-bit screening limit
that no certified order settled is normally left unknown, but when it is a Mersenne number
2^p - 1 or a Proth number k * 2^m + 1 and is within `maximum_proof_bits`, the exact test for
its shape settles it; a part settled composite there is not searched, because the search is
built for parts of at most 8,192 bits. A part that fails the test to base 2 is split
right there when that test exposed a divisor of it: the sequence of squares the test computes
sometimes reaches 1 from a square root of 1 that is neither 1 nor -1, and such a root splits
the part. That costs one greatest common divisor on a part the library has already given up
on, so it happens whatever `search_digits` says. The first part is the cofactor that
`factor_with_bound` returns, and that function has already run the same test on it, so its
answer and any divisor it exposed travel with the part instead of being paid for twice. The
record describes that exact number, so it is dropped as soon as the number changes, which is
when a part is replaced by its perfect-power root. A part proven composite that is still whole
is searched with p - 1, allowed three starting values, p + 1 three times, and then the elliptic
curve method with the
curve counts of each row of Table 1 in the
[GMP-ECM README](https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/README) up to
`search_digits`, which is 20 by default. Each factor found splits its part, and the new parts
go through the same steps.

A part that passes the base-2 test but is larger than `maximum_proof_bits` gets the status
unknown, so a caller can limit the time spent on proofs without the library ever calling a part
"probably prime". Such a part also gets the test to base 3, because every composite Mersenne
number 2^p - 1 with an odd prime exponent p passes the test to base 2. The exponent has to be
an odd prime: 15 = 2^4 - 1 and 511 = 2^9 - 1 both fail the test to base 2. A certified order
is the one way a part above either limit can still be settled, and it settles it as proven,
never as probable.

#### Certified orders

A caller who knows a number's shape often knows the order of a base before knowing any factor:
the smallest power of the base that leaves the remainder 1 at every prime factor. `FactorOptions`
takes up to eight such claims, each a base, the claimed order, and the distinct prime divisors
of that order. The research note on
[factor orders and numbers given by a formula](research-notes/factor-orders-and-power-forms.md)
derives the four rules the driver uses, and gives worked examples.

Against each part, the driver checks that the base raised to the order leaves the remainder 1,
and then, for each listed prime l, that the base raised to the order divided by l shares no factor
with the part. A shared factor strictly between 1 and the part splits it. That split is the cheap
outcome, and it reaches factors far larger than the search is set up for. When every listed prime
passes, each prime factor p of the part has the base at order exactly the claimed order, so that
order divides p - 1 and p is 1 more than a multiple of it. A part below the square of one more than
the order then has no room for two such primes, so it is prime.

Between that square and the cube of the order, one square root decides the part instead. Three
prime factors would not fit below the cube, so a composite part there is the product of exactly
two primes, and the pair is the root of one quadratic built from the part and the order. If the
roots exist, are whole numbers, and give two factors whose product is the part, the part is that
product and both factors are prime. In every other case there is no such pair, so the part is
prime. Multiplying the two factors back is what makes the primality half safe: a prime part whose
quadratic happens to have whole roots is caught there and reported prime.

Above the cube nothing is decided, but the order still narrows the possible splits. If the part is
P times Q, then P + Q leaves the same remainder as the part plus 1 when divided by the square of
the order, so only one sum in every square of the order is worth a test. A short run of Fermat's
method walks exactly those sums and looks for a difference of two squares. It splits a part whose
two factors lie close together, which is the case the elliptic curve search is worst at. The run
is 128 sums, measured at 0.39 milliseconds on a part of 8,192 bits, and it is spent on every part
that holds a proved order. The run finds a split whose two factors differ by less than about twice
the order times the square root of 128 times the fourth root of the part, so even an order of 2,
which a caller may claim for any odd number, already reaches a gap near that fourth root; a larger
order widens it in proportion. A wider gap than that belongs to the elliptic curve search. Finding
nothing proves nothing.

Nothing a caller supplies is trusted. Each claim is proved again against the part the driver holds,
with arithmetic on that part alone, before anything is concluded; the claims are copied to the
parts of every split only so the driver knows which check to run there. A claim that is wrong for
the number costs a few modular powers and changes no answer. The one input the driver cannot
derive from the part is whether the list of prime divisors is complete, and that is not trusted
either: every listed number is proven prime with "is prime", and the list is proven complete by
dividing the order by its entries until nothing is left. An incomplete list is refused with
`std::invalid_argument` before any factoring starts, because it is the single place a wrong answer
could otherwise begin. Those primality proofs run before any factoring and are not bounded by the
option that limits how large a part the driver will prove prime, so a claim whose order has a large
prime divisor is slow to accept even when the number itself is easy.

A claim that can never work on a part is dropped there and in the parts of every later split, which
only saves work and cannot change an answer. That happens when the base raised to the order shares
no factor with the part, since then no divisor of the part can satisfy the first check either, and
when a later check gives back the whole part. A shared factor equal to the whole part proves nothing and is never read as
a certified order: 2 has order 12 modulo 91, yet only order 3 at the factor 7.

Square roots use the Tonelli-Shanks method, two squares use Cornacchia's algorithm, and
Miller's method tries prime bases up to Bach's bound, which the 2026 proof made unconditional.

### Fast arithmetic for large numbers

These methods keep the cost of the large-number operations in line as the inputs grow.

- **Polynomial arithmetic.** `src/polynomial-arithmetic.cpp` works on polynomials whose
  coefficients are numbers modulo n, in Montgomery form. A product whose shorter factor has 32
  or more coefficients uses a number-theoretic transform modulo up to 288 primes between 2^61
  and 2^62, with up to 2^18 points, and Garner's method rebuilds each coefficient from its
  remainders. Shorter products use the schoolbook method. On top of the product, the module
  builds product trees by halving the list of roots, computes reciprocals with Newton's method,
  takes remainders, and evaluates a polynomial at every root of a tree.
- **The polynomial second stage.** It follows sections 8.2 and 8.3 of "FFT extension for
  algebraic-group factorization algorithms" by Brent, Kruppa, and Zimmermann, and the file
  `stage2.c` of GMP-ECM. The step is d = 2,310 * 2^a for a level a from 0 to 8, and the baby
  steps are the dF = 240 * 2^a numbers j below d / 2 that share no factor with d. The stage
  builds F, the product of X - x_j over the baby steps, and for each block of dF giant steps
  the product G of X - y_i. It keeps the product of G - F modulo F over the blocks, and
  evaluates it at every x_j at the end. A plan takes the smallest level that needs at most 8
  blocks, or the highest level allowed when none does. A level is allowed while d / 2 is at
  most B1, the memory estimate stays at or below 256 MiB (mebibytes; one MiB is 1,048,576
  bytes), and at most 288 transform primes are needed. A plan needs B1 of at least 1,155 and n
  of at most 137 words, which is about 8,700 bits, and accepts B2 up to 2^50.
- **The choice of second stage.** A B2 at or above the limit of the prime sieve always takes
  the polynomial stage. A smaller B2 takes it when B2 - B1 reaches a minimum range that grows
  with the size of n, and the standard continuation otherwise.
- **Division.** A division whose divisor and quotient both have at least 48 words uses the
  divide-and-conquer method of Algorithms 1.8 and 1.9 of "Modern Computer Arithmetic" by Brent
  and Zimmermann, which takes about as long as a few Karatsuba products. A divisor much longer
  than the quotient uses a short path that divides the top words and corrects the quotient by
  at most 1 in each direction.
- **Powers modulo a number.** An odd modulus of 192 words or more uses Montgomery reduction
  with Karatsuba products. An even modulus 2^s * m is split into its power of two and its odd
  part m. The power modulo 2^s uses products cut to s bits, and the two results are joined with
  the Chinese remainder theorem and checked.
- **Greatest common divisors and inverses.** Lehmer's method applies its quotients to both
  numbers in one pass, in place and without allocating memory. An inverse modulo a power of two
  uses Newton's iteration. An inverse modulo an even number 2^s * m joins the inverses modulo
  2^s and modulo m. Every inverse is checked before it is returned.
- **Exact roots and perfect powers.** For an odd exponent k, the library finds the only
  candidate root modulo a power of two with Newton's method, by Algorithm N2 of Bernstein's
  paper "Detecting perfect powers in essentially linear time", then checks it. The quick filter
  by remainders runs first when k is below 127 or the number has fewer than 3,584 bits, where
  it was measured to be faster. Every root the library returns is checked by raising it to the
  k-th power.

### Structured numbers and the key audit

| Operation | What it returns |
|---|---|
| `recognize_combinatorial_number`, `factor_combinatorial_number`, `combinatorial_factors`, `combinatorial_value`, `combinatorial_factor_bound`, `maximum_combinatorial_index` | The central binomial coefficients, Catalan numbers, and ternary Fuss-Catalan numbers that equal a value, the factors of any member, and the prime factors of a value up to twice its bit length |
| `split_sophie_germain` | The two parts of a number 4y^4 + 1 |
| `split_aurifeuillean` | The two parts of an Aurifeuillean number: the fifth cyclotomic polynomial at five times a square, or the sixth at three times a square |
| `factorial_exponent`, `binomial_exponent`, `q_factorial_exponent`, `q_binomial_exponent`, `multiplicative_order_modulo_prime` | The exponent of a prime in n!, C(n, k), and their q-analogs, and the order of a number modulo a prime |
| `power_plus_constant_remainder`, `divides_power_plus_constant`, `exponent_in_power_minus_one`, `exponent_in_power_plus_one`, `find_small_factors_of_power` | Remainders, exact prime exponents, and small prime factors of b^n + c, without building it |
| `read_moduli`, `parse_modulus`, `audit_moduli`, `batch_gcd`, `has_roca_fingerprint`, `find_close_prime_factor`, and the tool `prime-capacitor-audit-keys` | Public moduli read from text, and the known weaknesses found in them |

- **Combinatorial numbers.** The exponent of each prime in a member comes from Legendre's
  formula, over the primes up to 2n or 3n from a segmented sieve. The recognizer estimates the
  index of each family from the bit length, tries the estimate and its two neighbors, and
  screens each one with the exponents of 2, 3, 5, 7, 11, and 13 before it builds the member and
  compares it.
- **Prime exponents.** The exponents in q-factorials and q-binomials use the order of q modulo
  p, which comes from the 64-bit `factor` of p - 1, and the lifting-the-exponent lemma.
  `binomial_exponent` also counts the carries of Kummer's theorem and checks that both answers
  agree. The [derivations](derivations.md#prime-exponents-of-q-factorials-and-q-binomials) page
  works the formula out in full.
- **Numbers of the form b^n + c.** An odd modulus uses Montgomery arithmetic. An even modulus
  is split into a power of two and an odd part, and the two remainders are joined with the
  Chinese remainder theorem.
- **Key audit.** The batch greatest common divisors use a product tree and a remainder tree, by
  Algorithm 1 of "Mining Your Ps and Qs". The ROCA test finds, for each prime up to 167, the
  exponent of 65537 that gives the modulus, and checks that one exponent fits them all. The
  audit reports moduli that appear more than once, moduli with a small prime factor, moduli it
  could not show to be composite, shared primes, close primes, and the ROCA fingerprint. The
  [how-to page](how-to/audit-public-keys.md) shows how to run the tool.

The library does not run in constant time, so give the audit public values only.

### Primality proofs

For large numbers the library has two proofs that need no unproven hypothesis.

- **APR-CL.** `prove_prime_apr_cl` proves numbers of up to 4,096 bits prime or composite with
  the Jacobi sum test of Cohen and Lenstra. It uses a fixed list of 26 values of t from 60 to
  21,621,600, shrinks s for each number by the cost per bit of each prime q, multiplies in the
  rings of roots of unity with lazy reduction in a Montgomery context with one spare word, and
  follows the 1984 paper of Cohen and Lenstra for condition L_p, p = 2 included. It runs the
  pairs on threads, checks the norm of every Jacobi sum, and computes every composite answer of
  a pair a second way. It answers unknown only when its search for an extra prime runs out.
- **ECPP.** `prove_prime_ecpp` proves numbers of up to 16,384 bits prime by the method of Atkin
  and Morain and returns a certificate. Its discriminants come from a table of 1,225 class
  polynomials with class number at most 16, generated offline by
  `tools/generate-class-polynomials.py`. The down-run backtracks when a number cannot continue,
  and the up-run finds the curves and points on threads. Every step is checked with exact
  affine arithmetic before it is kept. The proof does not depend on the table being complete.

#### Certificates and the checker

A certificate uses the project's own versioned text format, described on the
[certificate format page](certificate-format.md). It stores every value, has one fixed grammar,
and defines the order of the checks, so two checkers report the same problem on the same line.

`check_primality_certificate` and the tool `prime-capacitor-check-certificate` check
certificates of version 1. The checker implements its own proof checks using the library's
arithmetic. The format also lets you write a checker with its own arithmetic. `prove_prime_ecpp`
returns prime only after the library's checker has accepted the certificate it wrote.

The checker treats a certificate as untrusted input. It enforces the size, line, digit, and
work limits before it converts a number, never echoes input bytes, and maps every arithmetic
error to a failed check. Its work limit of 2^28 units keeps a valid certificate from running
for hours; the worst case, estimated from measured step times, is about 19 minutes on the
computer used for the measurements. The [how-to page](how-to/check-a-certificate.md) shows how
to run the tool.

#### Order of the proofs

In strict mode, `detail::is_prime_strict` in `src/big-primality.cpp` runs trial division, the
tests for special forms, the strong test to base 2, APR-CL up to 4,096 bits, and ECPP up to
16,384 bits, in that order. When none of them decides, it throws `ProofNotFoundError` with a
message naming the methods it tried. It never uses the bounded-base test for a number of 2^64
or above. The strict searches sieve as before and send every survivor through the same steps. C
callers have three strict decimal functions that return `PC_NO_PROOF`.

Standard mode uses APR-CL from 768 to 4,096 bits, where it is faster, and falls back to the
bounded-base test when APR-CL answers unknown.

### Measured results

These numbers come from the benchmark program in this repository. The
[benchmarks page](benchmarks.md) gives the machine and the full tables.

- **APR-CL earns its place from 768 bits.** At 768 bits APR-CL took 0.42 seconds against 0.50
  seconds for the bounded-base test with the AVX-512 IFMA instructions, and 2.85 seconds
  without them. At 512 bits it was slower with those instructions, so the bounded-base test
  stays below 768 bits.
- **APR-CL needs no IFMA kernels.** Scalar APR-CL took 1.33 seconds at 1,024 bits against 1.77
  seconds for the bounded-base test with IFMA, so no vector kernels were written for it.
- **The gain over the bounded-base test is real but modest.** At 1,024 to 2,048 bits, APR-CL
  was 1.3 to 2.4 times as fast as the bounded-base test with IFMA, and ECPP 1.0 to 2.1 times.
  Without IFMA, APR-CL was 7.3 to 12.9 times as fast.
- **ECPP stops at about 3,000 bits.** With the table of class number up to 16, ECPP proved 10
  of 10 random primes at 1,024 bits, 9 of 10 at 1,536 bits, and 7 of 10 at 2,048 bits, and
  usually answers unknown above about 3,000 bits. Strict mode therefore throws
  `ProofNotFoundError` for most primes between 4,097 and 16,384 bits that have no special form.
  Nearly every composite number of that size fails trial division or the strong test to base 2
  before ECPP runs, so strict mode still answers for it.
- **A smallest-factor index did not pay off.** A prototype storing one byte per number was
  measured on all 1,048,589 numbers below the table limit, in shuffled order. It took 0.9
  milliseconds to build, and with the same result checks as `factor` it took 91 nanoseconds per
  number against 118 for `factor`. That is 1.3 times as fast, below the 2 times that would have
  justified it, so the library does not include it. `factor_range` already takes 90 nanoseconds
  per number over the same numbers.

### Ideas left out

Each idea below was left out for a reason other than the amount of work. The
[research page](research-factoring.md) has the details.

- **Experiments on factoring public moduli.** Every method that worked took time that grows
  exponentially with the size of the factor, or was an existing method.
- **Factoring with class groups.** It takes about N^(1/4) steps, which is slower than the rho
  method and the elliptic curve method at every size the library accepts.
- **A cross-check of prime counts with the explicit formula.** It would need about 10^21 zeros
  of the zeta function for 64-bit inputs, so it cannot check anything that `count_primes` does
  not already count exactly.
- **A helper that finds a Jacobi symbol of -1.** It is used to choose parameters for Lucas
  tests, and the library has no Lucas test.
- **The cone calculation and the zeta-zero scores.** The cone calculation applies only to the
  one product it was given, and the zeta-zero scores are research only.
- **The cross-base repunit greatest common divisor.** The identity reduces to a simple greatest
  common divisor.
- **The Brent-Suyama extension to the second stage.** Its gain is small next to its cost.

### Conclusion

You now know which methods the library uses to factor numbers and to prove large numbers prime,
and why each was chosen. To call these functions, read the [usage page](usage.md). To see where
the code lives, read the [architecture page](architecture.md). To read what the exploratory work
found, read the [research page](research-factoring.md).

### Additional resources

- [Usage of the C++ library](usage.md)
- [Architecture of the C++ library](architecture.md)
- [Design of the exact library](exact-library.md)
- [Research on factoring](research-factoring.md)
- [Derivations behind the structured-number results](derivations.md)
- [Benchmarks](benchmarks.md)
- [Verification and benchmarks](verification.md)
- [Primality certificate format](certificate-format.md)
- [Checking a primality certificate](how-to/check-a-certificate.md)
- [Auditing public keys](how-to/audit-public-keys.md)
- [Roadmap](roadmap.md)
- [Documentation index](README.md)
- [GMP-ECM README](https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/README): the curve counts
  and B1 values that the factor search follows.
- [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/pdf/1309.3595):
  the paper by Lamzouri, Li, and Soundararajan with the limits on the searches.

[Back to project README](../README.md)
