<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Architecture of the C++ library

[Back to project README](../README.md)

This page describes how the C++ library is built: its parts, the
path an input takes through them, and the reasons for the main design choices.
It also covers the primality proofs for large numbers (APR-CL and ECPP) with
their certificates, and the modules for combinatorial numbers, prime exponents,
numbers of the form b^n + c, and the public key audit.
It also states what the correctness of each answer rests on. It is for
maintainers, reviewers, and anyone who wants to judge the answers.

### Parts of the library

| Part | Files | Role |
|---|---|---|
| C++ interface | `include/prime-capacitor/prime-capacitor.hpp` | The functions and the `PrimeTable` class that C++ programs call. It includes every other public header. |
| C interface | `include/prime-capacitor/prime-capacitor.h`, `src/c-interface.cpp` | The same operations for C and for other languages. It turns every C++ exception into a status code. |
| Operations | `src/search.cpp` | Is prime, next prime, and previous prime. Chooses between a table and a test. |
| Prime table | `src/prime-table.cpp`, `src/prime-table.hpp` | The sieve, the built-in table, and the larger table that the caller owns |
| Primality tests | `src/primality-tests.cpp`, `src/primality-tests.hpp` | The fixed-base test and the bounded-base test |
| Arithmetic | `src/montgomery.hpp`, `src/bit-operations.hpp` | Multiplication modulo n and the 128-bit product |
| Small tables | `src/small-tables.hpp` | The primes below 4,096, the trial division constants, and the bitmap layout |
| Large numbers | `include/prime-capacitor/big-integer.hpp`, `src/big-integer.cpp` | The `BigInteger` class: reading and writing decimal text, and its public arithmetic |
| Large-number arithmetic | `src/big-number-arithmetic.cpp`, `src/big-number-arithmetic.hpp` | Arithmetic on vectors of words: schoolbook and Karatsuba products, division by Knuth's algorithm D and by divide and conquer, greatest common divisors, inverses, roots, Montgomery reduction for large moduli, and powers modulo odd and even numbers |
| Polynomial arithmetic | `src/polynomial-arithmetic.cpp`, `src/polynomial-arithmetic.hpp` | Polynomials whose coefficients are numbers modulo n: products by a number-theoretic transform, product trees, reciprocals, remainders, and evaluation at many points, for the second stage of factor finding |
| Large-number tests and searches | `src/big-primality.cpp`, `src/big-primality.hpp`, `src/big-arithmetic.hpp` | The bounded-base test, the choice of test for each mode, and the two searches for numbers of 2^64 and above, the arithmetic on arrays of words, and the checks of the processor features |
| Primality proofs | `include/prime-capacitor/primality-proof.hpp`, `src/primality-proof.cpp` | The public APR-CL and ECPP functions. The ECPP function writes a certificate and returns prime only after the checker accepts it. |
| Constructed primes | `src/prime-construction.cpp` | Builds a prime of a requested size together with its certificate, by growing a chain in which each prime proves the next through Pocklington's theorem. It returns only after the library's checker accepts the certificate. |
| APR-CL | `src/apr-cl.cpp`, `src/apr-cl-parameters.cpp`, `src/cyclotomic-ring.cpp`, `src/jacobi-sums.cpp` and their headers | The Jacobi sum test of Cohen and Lenstra: the choice of t and s, the Jacobi sums, the arithmetic in the rings of roots of unity, condition L_p, and the final trial division |
| ECPP | `src/ecpp.cpp`, `src/weierstrass-curve.cpp`, `src/quadratic-forms.cpp`, `src/polynomial-roots.cpp`, `src/class-polynomials.cpp`, `src/modular-context.hpp`, `src/certificate-writer.cpp` and their headers | Elliptic curve primality proving by the method of Atkin and Morain, its table of class polynomials, and the writer of certificates |
| Certificate checker | `src/certificate-check.cpp` | Reads a certificate of version 1 as untrusted input and checks every step using the library's arithmetic. |
| Certificate tool | `tools/check-certificate.cpp` | The command-line tool `prime-capacitor-check-certificate`. It links to the library and calls its public checker. |
| IFMA arithmetic | `src/ifma-arithmetic.cpp`, `src/ifma-arithmetic.hpp` | Montgomery arithmetic that uses the AVX-512 IFMA instructions to test 8 bases at once, and the choice between it and the 64-bit arithmetic |
| Special forms | `src/special-forms.cpp`, `src/special-forms.hpp` | The Lucas-Lehmer test for Mersenne numbers and Proth's theorem for Proth numbers |
| Prime counts | `src/prime-count.cpp` | The count of primes up to x, the count in a range, the n-th prime, and the proven bounds on both |
| Factoring | `include/prime-capacitor/number-theory.hpp`, `src/factor.cpp`, `src/factor.hpp` | Factoring of 64-bit numbers, one at a time and over a range, and the test for prime powers. The header also declares the functions for large numbers below. |
| Helpers modulo a prime | `src/modular.cpp`, `src/modular-arithmetic.hpp` | Square and k-th roots, primitive roots, sums of squares, and primes in a progression |
| Bounded factoring | `src/big-factor.cpp`, `src/big-factor.hpp` | The tree of prime products, trial division of large numbers, and the test of the cofactor |
| Factor finding | `src/factor-finding.cpp`, `src/factor-finding.hpp` | Pollard's p - 1 method, Williams' p + 1 method, the elliptic curve method (ECM), their two second stages, and the table of ECM bounds from GMP-ECM |
| Helpers for large numbers | `src/big-modular.cpp`, `src/big-modular.hpp` | Exact roots and perfect powers, square roots modulo a prime, two squares, Miller's method, and Bach's bound |
| Factoring large numbers | `src/big-number-theory.cpp` | The factoring driver, and the public forms of the methods and helpers for large numbers |
| Certified orders | `src/certified-order.cpp`, `src/certified-order.hpp` | The checks for a caller's claim that a base has a given order at every prime factor: the shape and completeness checks, and the check of one claim against one part, which proves the order, splits the part, or concludes nothing |
| Combinatorial numbers | `include/prime-capacitor/structured-numbers.hpp`, `src/structured-numbers.cpp` | Recognizing central binomial coefficients, Catalan numbers, and ternary Fuss-Catalan numbers, factoring them, and splitting 4y^4 + 1 |
| Prime exponents | `include/prime-capacitor/valuations.hpp`, `src/valuations.cpp` | The exponent of a prime in n!, C(n, k), and their q-analogs, and the order of a number modulo a prime |
| Numbers of the form b^n + c | `include/prime-capacitor/power-forms.hpp`, `src/power-forms.cpp` | Remainders, exact prime exponents, and the search for small prime factors of b^n + c, without building it |
| Shared exponent helpers | `src/prime-exponents.hpp` | Legendre's formula and the lifting-the-exponent lemma, used by the three modules above |
| Public key audit | `include/prime-capacitor/key-audit.hpp`, `src/key-audit.cpp` | Reading moduli from text, the ROCA fingerprint, Fermat's method and the exponent window, and the audit that runs every check |
| Batch greatest common divisors | `src/batch-gcd.cpp`, `src/batch-gcd.hpp` | The product tree and remainder tree of the key audit, with Newton's method for reciprocals and Barrett's method for remainders by large divisors |
| Key audit tool | `tools/audit-keys.cpp` | The command-line tool `prime-capacitor-audit-keys`. It uses only the public interface. |

### Path of an input

The diagram shows how "is prime" answers for a 64-bit input n. The text after
it gives the same information. Large numbers take the path in the section on
[large numbers](#large-numbers).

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

- It works through the bitmap in segments of 128 KiB (kibibytes; one KiB is
  1,024 bytes), so the part being written stays in the processor cache.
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
value up to s - 1 times gives n - 1. A prime passes for every base that it
does not divide. A base that n divides leaves a remainder of 0 and fails the
test, so 7 does not pass for base 7. A number that fails for a base it does
not divide is composite, and the failure is a proof. The bounded-base test
uses only bases smaller than n, and the checker of the certificates skips a
base that leaves 0.

#### Fixed-base test

The fixed-base test uses the seven bases 2, 325, 9375, 28178, 450775, 9780504,
and 1795265022. No composite number below 2^64 passes all seven. Inputs below
4,759,123,141 use the three bases 2, 7, and 61, which are enough in that range.

#### Bounded-base test

The bounded-base test uses base 2 and then every odd prime base up to
`ln(n)^2`, where `ln` is the natural logarithm. For n below 3,000 it uses the
larger bound `2 * ln(n)^2` instead. A composite n fails for one of these bases,
for three reasons.

- Lamzouri, Li, and Soundararajan proved in 2015 (Mathematics of Computation
  84, Theorem 1.1(2)) that when n is at least 3,000 and has no prime factor up
  to `ln(n)^2`, then for every proper subgroup of the units modulo n, some
  prime up to `ln(n)^2` lies outside it.
- The bases that an odd composite n passes all lie in a proper subgroup of the
  units modulo n, so a prime outside that subgroup is a base that n fails.
  Bach's 1990 proof of his `2 * ln(n)^2` bound uses the same fact.
- If n does have a prime factor up to `ln(n)^2`, that prime is one of the
  bases, and a base that shares a factor with n always fails.

Below 3,000 the library uses Bach's theorem, which covers every n. Both
theorems were proven on the condition that the generalized Riemann hypothesis
is true, and the [roadmap](roadmap.md) describes the 2026 proof that removed
the condition.

The library does not compute a logarithm. It uses the number of bits of n times
`ln(2)`, which is never smaller than `ln(n)`. The limit is `bits^2 * 0.480453014`,
rounded down, where 0.480453014 is `ln(2)^2` rounded up. Bach's bound uses
0.960906028 in the same way. The limit is therefore never too small, and it is
computed with whole numbers only. A 64-bit input uses at most 297 bases, the
primes up to 1,967.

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

### Large numbers

Large numbers are stored as arrays of 64-bit words, lowest word first. "Is
prime" and the two searches accept numbers of up to 131,072 bits, while a
`BigInteger` can hold up to 2,097,152 bits for arithmetic and factoring, as
the section on [factoring large numbers](#factoring-large-numbers) explains.
Numbers below 2^64 go to the 64-bit code, so only numbers of 2^64 and above
use the steps below.

1. An even number is composite.
2. Trial division by the odd primes below 1,024 rejects many composite numbers.
3. A Mersenne number or a Proth number is decided by its own test, described
   below. Every other number goes on to step 4.
4. A Miller-Rabin test with base 2 rejects nearly all the rest.
5. In standard mode, a number of 768 to 4,096 bits is proven prime or
   composite with APR-CL, which was faster than the bounded-base test at
   those sizes. Every other size, and the rare number for which APR-CL
   answers unknown, is tested with every other prime base up to `ln(n)^2`,
   computed from the bit length as for 64-bit numbers. If it passes every
   base, it is prime. This is the bounded-base test, and the fixed-base test
   is never used here, because its proof covers only numbers below 2^64.
6. In strict mode, the number goes to APR-CL up to 4,096 bits and then to
   ECPP up to 16,384 bits, and never to the bounded-base test. If neither
   decides, strict mode throws `ProofNotFoundError`. The section on
   [proofs for large numbers](#proofs-for-large-numbers) describes both
   proofs.

The test makes its list of prime bases in chunks, and holds each base and the
limit as 64-bit values, so it stays exact at every size up to 131,072 bits.
The number of bases grows almost as fast as the square of the bit count:
41,816 at 1,024 bits and 543,589 at 4,096 bits. Above about 4,096 bits a prime
takes from many minutes to many hours, so the tests for special forms are the
practical way to prove a prime that large.

#### Tests for special forms

Each of these tests costs about as much as one base of the bounded-base test,
and none of them depends on an unproven hypothesis. Each one checks the form of
the number itself and gives no answer for any other form, so a mistake in
detecting the form can only send a number to the bounded-base test.

- **Mersenne numbers.** Every bit of n = 2^p - 1 is set. If p is composite, so
  is n. Otherwise the Lucas-Lehmer test starts with s = 4 and repeats
  s = s^2 - 2 modulo n, p - 2 times. n is prime exactly when the result is 0.
  Each square is a product of p-bit numbers: the schoolbook square for small
  exponents, and the Karatsuba square from about 6,100 bits up, where it
  becomes faster. The recurrence squares the same size every round, so its
  working memory is allocated once. Because 2^p is 1 modulo n, the bits of the
  product at p and above are shifted down and added to the low bits, so the
  reduction needs no division.
- **Proth numbers.** n - 1 = k * 2^m with k odd and k < 2^(2m). A perfect square is
  composite and is rejected first, using an exact integer square root. The test
  then searches the primes a = 3, 5, 7, ... for one with Jacobi symbol
  (a / n) = -1, computed from n mod a by the reciprocity law. A symbol of 0
  means that a divides n. With such an a, one exponentiation decides: if
  a^((n - 1) / 2) is -1 modulo n and k < 2^m, n is prime by Proth's theorem, and any other
  value proves n composite by Euler's criterion. The search stops at the base
  limit of the bounded-base test and then leaves the number to that test. That
  one exponentiation uses the schoolbook Montgomery arithmetic, which squares
  in place, up to 320 words, and the large-modulus arithmetic above it, where
  reducing a whole product at once wins even though it allocates each
  result.

The searches for the next and previous prime use these tests in both modes.
Almost no candidate of a search has a special form, so the two cheap checks
cost nothing measurable; the gain comes when a search does reach such a
number, because proving it then costs one exponentiation instead of every
base of the bounded-base test. In strict mode every candidate goes through
the same steps as "is prime", so a candidate of a special form uses its test
there as well.

The squarings that follow the shared power would otherwise run one base at a
time, which costs a number with many twos in n - 1 far more than the shared
loop does. All but the last eight move into the shared exponent, where one
iteration serves every base of a group at once. A value of 1 at that point
does not say which earlier element was a square root of 1, so that base alone
is raised again over the odd part; for a prime that happens for about one base
in 256. On a 512-bit prime whose n - 1 has 128 twos the test fell from 183 to
86 milliseconds, and with one two it is unchanged.

#### Searches for large primes

The searches sieve a range of odd candidates with every odd prime below 4,096.
The range holds 4 times as many odd numbers as the number has bits, which is
several times the average gap between primes of that size. In standard mode
the survivors are tested with base 2, and the first one that passes goes
through APR-CL or the rest of the bounded-base test, as in step 5 above. In
strict mode each survivor goes through the steps of strict mode. If no proof
decides a candidate, the search throws `ProofNotFoundError`, because skipping
the candidate could skip the true answer. Remainders by the sieve primes are
computed once and then updated as the search moves to the next range.

#### Speed of the large-number tests

These choices make the large-number tests faster:

- **Montgomery multiplication** on whole arrays of words, as for 64-bit numbers.
  Squaring computes each cross product once and doubles the sum.
- **A multiply loop for newer x86-64 processors.** With GCC or Clang on
  x86-64, the library includes an inline assembly loop that uses the MULX,
  ADCX, and ADOX instructions. It checks once whether the processor has the
  BMI2 and ADX features and uses the portable loop when it does not. The
  [usage page](usage.md) explains how to build without it.
- **Small bases.** Every base fits in one 64-bit word, so multiplying by the
  base costs one pass over the words instead of a full multiplication. This step divides by
  2^64 instead of by the Montgomery constant. The extra factor is the same for
  every base of one number, and it equals a power of 2 that the base 2 test
  has already computed, so one multiplication at the end corrects it.
- **Four bases side by side.** With the 64-bit arithmetic, the squarings of
  four bases run in one loop, so the processor can overlap their
  multiplications.
- **Eight bases at once with AVX-512 IFMA.** On a processor with the AVX-512
  IFMA (integer fused multiply-add) instructions, the bases after base 2 run in
  groups of 8 instead, as the next section describes.
- **Several threads, when the caller asks.** The functions for large numbers
  take an optional thread count. Base 2 and the first group of bases, 4 bases
  or 8 with IFMA, always run on the calling thread, because nearly every
  composite number fails there, so a composite number almost never starts a
  thread. The other groups go to the threads one at a time from a shared
  counter, so a thread that finishes early takes the next group. Each thread has its own copy of
  the Montgomery constants and working memory. A thread that finds a failing
  base sets a flag, and the other threads stop before their next group. The
  answer is the same for every thread count, because n is prime only when
  every base passes.

The library uses no outside big-number package. The
[exact library design](exact-library.md) explains why.

#### Arithmetic with AVX-512 IFMA

The IFMA instructions multiply 52-bit numbers in every 64-bit lane of a vector
register at once. The library uses them only for the Miller-Rabin bases after
base 2 in the bounded-base test.

- **Layout.** Each of the 8 lanes of a 512-bit register holds the value for
  one base, split into pieces of 52 bits. The modulus and the exponent are the
  same in every lane. The values stay below twice the modulus during the
  exponentiation. At the end the 64-bit code converts each result back to
  64-bit words, reduces it below the modulus, and does the remaining
  squarings and the comparisons with 1 and n - 1, so both kinds of arithmetic
  end in the same code. The arrays that the IFMA code reads and writes as
  whole registers, including the copies of the modulus, start on 64-byte
  boundaries, so that no 512-bit load or store spans two cache lines.
- **Choice at run time.** The library is built for the baseline x86-64
  instruction set, so it checks the processor when it first needs the IFMA
  code. The CPUID instruction must report AVX-512F, AVX-512 IFMA, and
  AVX-512VL, and the XGETBV instruction must show that the operating system
  saves the 512-bit registers when it switches between threads. If either
  check fails, the bases run on the 64-bit arithmetic in groups of 4. The
  result of the check is kept for the rest of the program.
- **Builds that include it.** The IFMA code is built only with GCC or Clang for
  x86-64 with 64-bit pointers, so the Microsoft compiler and the x32 ABI leave
  it out. The macros `PRIME_CAPACITOR_NO_IFMA` and
  `PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY` also leave it out. The
  [usage page](usage.md) shows how to set them.
- **Check against the 64-bit arithmetic.** For every number, the first group of
  8 bases also runs on the 64-bit arithmetic, and the two results must agree
  word for word. A difference throws `InternalError`. A defect that affects
  every base, in the IFMA code, the compiler, or the processor, therefore stops
  the test with an error instead of letting a composite number pass. The check
  costs one group of bases, which is a small part of the time for a prime of
  256 bits or more.
- **Parts that do not use it.** Base 2 always runs on the 64-bit arithmetic,
  so rejecting a composite number and the base 2 tests of search candidates
  take the same time with or without IFMA. Numbers below 2^64, the tests for
  Mersenne and Proth numbers, and the prime counts do not use it either. A
  number of more than 53,194 bits uses the 64-bit arithmetic, because above
  that size the sums of products in the IFMA code could exceed 64 bits.
- **Speed.** On the test computer, the bounded-base test ran 5 to 6.4 times
  as fast with IFMA for the measured primes of 128 to 2,048 bits. The
  [benchmarks page](benchmarks.md#effect-of-ifma) has the table.

### Prime counts

`count_primes(x)` does not visit every number up to x. It uses the method that
Lucy Hedgehog described in 2013, which is a form of Legendre's method. It keeps
one count for each distinct value of x / i, rounded down. That is about
2 * sqrt(x) counts. For each prime p up to sqrt(x), it removes the multiples of p
from every count at once, using the counts it already has. The work grows as
about x^(3/4), and the memory as sqrt(x). Below 1,048,590 it counts the set bits
of the built-in table instead.

`count_primes_between(low, high)` sieves the range in segments of odd numbers,
using every odd prime up to sqrt(high). Those primes are stored as half the gap
between neighbors, one byte each, because just below 2^64 there are about 200
million of them. Segments are longer when there are more of these primes, so the
loop over them does not dominate.

`nth_prime(n)` combines the two. The logarithmic integral li(x) estimates how
many primes lie below x, and Schoenfeld's limit says how far the true count can
be from it. The library finds the largest x where li(x) plus the limit is still
below n, so fewer than n primes lie below that x. It counts those primes exactly,
then sieves forward to the n-th one. The estimate decides only where to start.
If a floating-point error put the start too high, the exact count would show it
and the library would start lower, so the answer never depends on the estimate.

`prime_count_bounds(x)` and `nth_prime_bounds(n)` use the same estimate and limit
without any exact count, so they take microseconds at any 64-bit size. Their
answers do depend on floating-point arithmetic, so the library widens each bound by
10^-12 of its value plus 64. That is more than ten times the largest rounding
error of the li(x) series and of turning x into a floating-point number. The tests
check that the bounds contain the published prime counts up to 10^19, the count
below 2^64, and the published n-th primes up to the 10^17-th.

### Factoring

`factor(n)` works in three steps.

1. It removes the factors of 2 with one count of trailing zero bits, then divides
   by each odd prime below 1,024. Each division is a multiplication by the prime's
   inverse modulo 2^64, which gives the exact quotient when the prime divides n.
   The loop stops once the square of the prime is above what is left, because what
   is left is then 1 or a prime.
2. A part that is left and below 1,024^2 is prime. A larger part that "is prime"
   accepts is prime. A part that is a square, cube, or fifth power is split by
   taking the root.
3. Any other part is split with Pollard's rho method in Brent's form. It iterates
   y to y^2 + c in Montgomery form and takes one greatest common divisor for every
   128 steps. Each attempt has a limit of 2^22 steps, and the library makes 16
   attempts, with c = 1, 2, and so on, so the results are the same on every run.
   If every attempt fails, trial division by every number that 2, 3, and 5 do not
   divide finds the smallest factor. That has not happened in any test, so the
   tests turn the rho method off to check that path.

The factors are then sorted, and repeated primes are merged. Before returning,
the library checks that every prime passes "is prime" and that the factors
multiply back to n without overflow. A failed check throws `InternalError`.

`factor_range(first, last, visit)` sieves blocks of 65,536 numbers. For each
block it keeps the part of each number that is not yet factored. It divides the
even numbers by their factors of 2 and, for each sieving prime, divides every
multiple of that prime in the block, recording the prime and its exponent. Up to
about 10^12, the sieving primes go up to the square root of the last number, so
any part left over is prime. Above that, the sieving primes stop at the built-in
table limit, because collecting every prime below 2^32 takes about 4 seconds. A
part left over that is below the square of the largest sieving prime is prime, and
a larger part goes to `factor`. A counting sort groups the factors by number in
the order they were found, which is ascending. Each number's factors must
multiply back to it before the library calls `visit`.

### Helpers modulo a prime

Each helper first checks that its modulus is prime with "is prime", which is exact
for every 64-bit input.

- `smallest_nonresidue(p)` tries the primes 2, 3, 5, and so on with Euler's
  criterion: a is a non-residue when a^((p - 1) / 2) is -1 modulo p. Only primes
  need to be tried, because a product of residues is a residue.
- `sqrt_mod_prime(a, p)` uses the Tonelli-Shanks method, with the smallest
  non-residue as its starting point, and returns the smaller of the two roots.
- `kth_root_mod_prime(a, k, p)` splits the group of units modulo p, which has
  p - 1 elements, into its parts of prime-power order. In the part for a prime r
  that divides k, it finds the root with a discrete logarithm, one base-r digit at
  a time, with the baby-step giant-step method. That prime r divides p - 1 at
  least twice, so r is below 2^32 and each digit takes at most about 65,536
  steps. In the rest of the group, raising a to the inverse of k gives the root.
  This is the approach of Adleman, Manders, and Miller.
- `primitive_root(p)` factors p - 1 and tries g = 2, 3, 4, and so on. g is a
  primitive root when g^((p - 1) / q) is not 1 for each prime q that divides
  p - 1.
- `two_squares(n)` factors n. A prime that leaves a remainder of 3 when divided by
  4 must divide n an even number of times. For each prime that leaves a remainder
  of 1, Cornacchia's algorithm finds x and y with x^2 + y^2 = p. The library tries
  every way to combine these Gaussian factors and keeps the result with the largest
  x.
- `four_squares(n)` takes the largest a for which n - a^2 is a sum of three
  squares, which the three-square theorem decides, and then the largest b for which
  what is left is a sum of two squares.
- `least_prime_in_progression(a, q)` and `next_prime_in_progression(n, a, q)` test
  the numbers of the progression in order with "is prime".

Every answer is checked against its definition before the function returns it.
The page on [factoring, modular tools, and proofs](factoring-and-proofs.md)
describes the proven limits on the searches.

### Factoring large numbers

The functions for factoring large numbers are built in layers. Each layer uses
only the ones below it.

1. **Word arithmetic** in `src/big-number-arithmetic.cpp` works on vectors of
   64-bit words, lowest word first.
2. **`BigInteger`** in `src/big-integer.cpp` wraps that arithmetic, checks the
   capacity, and turns it into the public operators and functions.
3. **Bounded factoring** in `src/big-factor.cpp`, **factor finding** in
   `src/factor-finding.cpp`, and the **helpers for large numbers** in
   `src/big-modular.cpp` each use the word arithmetic. Factor finding also
   uses the **polynomial arithmetic** in `src/polynomial-arithmetic.cpp` for
   its second stage.
4. **Certified orders** in `src/certified-order.cpp` use the public
   `BigInteger` operations, "is prime", and the square filter in
   `src/square-filter.hpp`, which the key audit shares. The module has no
   state: it answers one question about one value at a time.
5. **The driver** in `src/big-number-theory.cpp` combines bounded factoring,
   certified orders, the base-2 test, "is prime", and factor finding into
   `factor`. The same file has the public forms of the factor-finding
   methods, Miller's method, and the helpers modulo a large prime.

Inside the driver, each part the search still holds carries the positions of
the certified orders still worth checking against it. The list is copied to
the parts of every split, but it records only which checks to run, never
their results: the driver proves each claim again against the part's own
value before it concludes anything. So a list that is too long only wastes a
little time, and a list that is too short only misses an opportunity. Neither
can change an answer. The step runs between the perfect-power reduction and
the two size limits below, because a claim settles a part from a handful of
modular powers and so works at sizes where the tests below are far too slow.

#### Two size limits

A `BigInteger` holds up to 2,097,152 bits (2^21), which is its capacity.
Arithmetic, `factor_with_bound`, `SmallPrimeProducts`, and `factor` accept any
`BigInteger`. "Is prime", next prime, previous prime, `is_prime_bounded_base`,
and the helpers modulo a large prime accept up to 131,072 bits and throw
`std::length_error` above that, because a proof of primality above about 4,096
bits takes from many minutes to many hours. Some combinatorial numbers have
about a million bits and only small prime factors, which is why the capacity is
larger than the limit of the primality functions.

Inside `factor`, two smaller limits keep the time bounded. The check for
perfect powers has no such limit: it took about 0.2 seconds on a random odd
number of 2^21 - 1 bits.

- A part of more than 8,192 bits (`maximum_tested_cofactor_bits`) is not
  tested or searched, and gets the status unknown. The base-2 test takes one
  modular squaring per bit, so its time grows with the cube of the length:
  about 0.1 seconds at 8,192 bits and 6 seconds at 32,768 bits.
- A part above that limit is still decided when it is a Mersenne number
  2^p - 1 or a Proth number k * 2^m + 1 and is within `maximum_proof_bits`.
  Those shapes have exact tests of their own. Each costs about one modular
  exponentiation, the same order of work as the base-2 test above, and the
  Mersenne reduction is a shift and an add, so that test is the cheaper of the
  two. What these tests follow is the caller's proof size rather than the
  screening limit, because they are exact where the screen is not. A part of
  any other shape gets no answer from them and stays unknown.
- A part above `maximum_proof_bits`, 1,024 by default, that passes the base-2
  test is also given the test to base 3, which every composite Mersenne number
  2^p - 1 fails. One that passes both is not proven, and gets the status
  unknown.

A certified order that passes can settle a part that either limit would leave
unknown, because it works from a few modular powers rather than from a test
whose time grows with the size. Write F for the least common multiple of the
orders that passed on the part. Below (F + 1)^2 the part is prime, because
every prime factor is 1 modulo F and two of them would not fit. From there up
to F^3 one square root decides it: three prime factors would not fit either,
so a composite part is the product of exactly two primes, and that pair is
the root of the quadratic z^2 - Sz + T built from (part - 1) / F. Either the
roots give two factors whose product is the part, and both are prime, or
there is no such pair and the part is prime. Above F^3 nothing is decided,
but the order still fixes the remainder of any factor sum P + Q modulo F^2,
so a short run of Fermat's method tries only those sums and splits a part
whose two factors lie close together. It tries 128 sums, which was measured
at 0.39 milliseconds on a part of 8,192 bits, and it is tried on every part
that holds a proved order: a split is found when the two factors differ by
less than about 2 F sqrt(128) C^(1/4), so even an order of 2 reaches a gap
near the fourth root of the part.

#### Arithmetic

- **Products.** The schoolbook method multiplies each row with the MULX, ADCX,
  and ADOX loop when the processor has it, or with the portable loop. The
  Karatsuba method splits each factor in half and replaces four half-size
  products with three. It takes over when the shorter factor has 32 words, or
  64 words for a square, which does about half of the multiplications of a
  product. Both thresholds were measured on balanced products of 100 to 618
  words with each loop, and keep both loops within about 5 percent of their
  best.
- **Division.** Division uses Knuth's algorithm D, with a 128-by-64-bit
  division written in portable code. When the divisor and the quotient both
  have at least 48 words, it uses the divide-and-conquer method of
  Algorithms 1.8 and 1.9 of "Modern Computer Arithmetic" by Brent and
  Zimmermann (MCA), which splits the work into Karatsuba products. A divisor
  much longer than the quotient takes a short path: the library divides the
  top words, multiplies back once, and corrects the quotient by at most 1. The
  threshold of 48 words was measured with both loops.
- **Greatest common divisor.** Lehmer's method finds the quotients of many
  steps of Euclid's algorithm from the leading 60 bits, then applies them to
  both whole numbers in one pass, in place, without allocating memory. Its
  time still grows with the square of the size. A faster half-gcd method
  (MCA section 1.6.3) is not built.
- **Inverses.** An inverse modulo an odd number comes from the same Lehmer
  pass. An inverse modulo a power of two uses Newton's iteration
  (MCA section 2.5), which takes about as long as a few products. An inverse
  modulo an even number 2^s * m joins the inverses modulo 2^s and modulo m
  with the Chinese remainder theorem. Every inverse is checked before it is
  returned, and a failed check throws `InternalError`.
- **Roots.** Square roots and k-th roots use Newton's method, whose last steps
  each take one division. For a number above 64 bits, a final check
  confirms that the root is not too small.
- **Powers modulo a number.** An odd modulus uses Montgomery multiplication.
  The library finds the Montgomery constant with one division instead of by
  repeated doubling, which would cost more than a power with a short exponent
  near the capacity. From 192 words on, the Montgomery reduction uses
  Karatsuba products (MCA Algorithm 2.7). Both thresholds were measured with
  both loops. An even modulus 2^s * m is split into its power of two and its
  odd part m. The power modulo 2^s uses products cut to s bits, the power
  modulo m uses Montgomery multiplication, and the two results are joined
  with the Chinese remainder theorem and checked. So an even modulus costs
  about as much as an odd one of the same size.

#### Bounded factoring

`factor_with_bound` divides a number of fewer than 96 words (6,080 bits or
fewer) by each prime up to the bound in turn, with about one multiplication
per word for each prime. A larger number, and every number of 2^64 or more
given to `SmallPrimeProducts::factor`, uses a tree of prime products:

1. The bottom of the tree packs as many consecutive primes into each 64-bit
   word as fit. Each node above holds the product of two nodes below it. The
   tree stops at nodes of 4,096 words. For the bound 2^24, the whole tree took
   2.1 seconds and 83 MB to build, against about 0.2 seconds and 65 MB for the
   shorter tree.
2. The factors of 2 are removed with a count of trailing zero bits.
3. The product of the top nodes is formed modulo the odd part of n, and its
   greatest common divisor with n is the product of the distinct odd primes up
   to the bound that divide n.
4. The library walks down the tree with greatest common divisors and skips
   every branch that holds none of those primes.
5. Each prime found is divided out with exact division, the method of
   Jebelean and Montgomery, which also gives its exponent.

A cofactor below 2^64 is factored completely with the 64-bit `factor`. A
larger cofactor of up to 8,192 bits gets the strong probable-prime test to
base 2. A failure proves it composite. A pass leaves it unknown. Before
returning, the library checks that the factors and the cofactor multiply back
to n.

#### Factor finding

Each method looks for a prime p of n for which a group with about p elements
has an order made only of small primes. The first stage uses every prime power
up to B1. The second stage allows one more prime from B1 to B2, and has two
forms.

- **The standard continuation** writes each prime q from B1 to B2 as
  q = m * D plus or minus j, with D the largest of 2, 6, 30, 210, 2,310, and
  30,030 that suits the bounds, and compares m * D times the starting value
  with j times it. It costs about one multiplication modulo n for each prime,
  and needs B2 below the limit of the prime sieve, about 1.1 * 10^12. The
  methods check the greatest common divisor with n after every few thousand
  primes. If a check finds all of n at once, the method repeats those primes
  one at a time so that the primes of n can come out separately.
- **The polynomial second stage**, Montgomery's fast Fourier transform (FFT)
  continuation, follows sections 8.2 and 8.3 of "FFT extension for
  algebraic-group factorization algorithms" by Brent, Kruppa, and Zimmermann,
  and the file `stage2.c` of GMP-ECM. With the step d = 2,310 * 2^a, for a
  level a from 0 to 8, it takes as baby steps the dF = 240 * 2^a numbers j
  below d / 2 that share no factor with d. It builds the polynomial F whose
  roots are the values at the baby steps, and for each block of dF giant steps
  the polynomial G whose roots are the values at the giant steps. It keeps the
  product of G - F modulo F over all the blocks, then evaluates that product
  at every root of F with a tree of remainders. Each value is then the product
  of every difference between a giant step and that baby step, so one greatest
  common divisor covers every prime up to B2. The products use a
  number-theoretic transform modulo up to 288 primes between 2^61 and 2^62.
  When the product of all the values gives n, the method looks at the values
  one at a time in a fixed order, so that the primes of n can still come out
  separately.

The plan of a polynomial second stage takes the smallest level that needs at
most 8 blocks, or the highest level allowed when none does. A level is allowed
while d / 2 is at most B1, the memory estimate is at most 256 MiB (mebibytes;
one MiB is 1,048,576 bytes), and at most 288 transform primes are needed. A
plan exists when B1 is at least 1,155 and n has at most 137 words (about 8,700
bits), for B2 up to 2^50.

A B2 at or above the limit of the prime sieve always uses the polynomial
stage. A smaller B2 uses it when B2 - B1 is at least a minimum range that
grows with the size of n, from 10,000,000 for n of up to 5 words to 70,000,000
above 24 words, and the plan has a level of at least 1. Otherwise it uses the
standard continuation. Each range was measured, and the page on
[factoring, modular tools, and proofs](factoring-and-proofs.md) has the table.
For one curve on a number of 287 bits, the second stage of the 30-digit
row of the GMP-ECM table took 0.20 seconds on the polynomial stage, against
0.58 seconds on the standard continuation.

- **Pollard's p - 1 method** starts from 3 and works in the units modulo p,
  which have p - 1 elements. It may be given more than one starting value.
  A second one is reached only when the first raised its power to 1 modulo
  every prime factor at once, so that the greatest common divisor was the
  whole number: that finds nothing and says nothing. Another starting value
  usually has a larger order at one of the primes, and separates two of them
  with probability at least one half. A run that simply reaches the end of
  its bounds is not retried, because another starting value would run the
  same bounds again for a smaller chance.
- **Williams' p + 1 method** uses Lucas sequences, with up to 10 starting
  values. The first two, 2/7 and 6/5, come first because the GMP-ECM README
  notes that they give a group order divisible by 6 and by 4.
- **The elliptic curve method (ECM)** uses curves in Montgomery form with only
  the x coordinate, and the Montgomery ladder in the first stage. Suyama's
  parametrization gives a curve for each sigma from 6 up, and the order of
  each such curve is divisible by 12.

#### The driver

```mermaid
flowchart TD
    A[Input n] --> B{n below 2^64?}
    B -- yes --> C[64-bit factor: every part prime]
    B -- no --> D[Bounded factoring up to trial_division_bound]
    D --> E[Each part left over]
    E --> H{Part below 2^64?}
    H -- yes --> C
    H -- no --> F{Perfect power?}
    F -- yes --> G[Replace the part by its root and multiply the exponent]
    G --> E
    F -- no --> I{More than 8,192 bits?}
    I -- yes --> S{Within maximum_proof_bits and of Mersenne or Proth form?}
    S -- no --> J[Status unknown]
    S -- yes --> T{Does the exact test for the form answer?}
    T -- no --> J
    T -- prime --> O
    T -- composite --> R
    I -- no --> K{Passes the base-2 test?}
    K -- yes --> L{At most maximum_proof_bits?}
    L -- no --> M{Passes the base-3 test?}
    M -- yes --> J
    M -- no --> P
    L -- yes --> N{is_prime?}
    N -- yes --> O[Status prime]
    N -- no --> P[Search: p - 1, p + 1, ECM]
    K -- no --> S{Did the base-2 test expose a divisor?}
    S -- yes --> Q
    S -- no --> P
    P -- factor found --> Q[Split the part and make the parts coprime]
    Q --> E
    P -- nothing found --> R[Status composite]
```

The diagram shows how `factor` handles a `BigInteger` n. In words:

1. An n below 2^64 is factored with the 64-bit `factor`, and every part is
   prime.
2. Otherwise, bounded factoring finds every prime up to
   `trial_division_bound`, 2^20 by default.
3. A part left over that is below 2^64 is factored with the 64-bit `factor`.
   Any other part is replaced by its root when it is a perfect power, and its
   exponent is multiplied.
4. A part of more than 8,192 bits is offered to the exact test for its form
   when it is a Mersenne number 2^p - 1 or a Proth number k * 2^m + 1 and is
   within `maximum_proof_bits`: the Lucas-Lehmer test or Proth's theorem. An
   answer gives the part the status prime or composite, and a part composite
   here is not searched, because the search is built for parts of at most
   8,192 bits. The Proth test gives no answer in the rare case where it finds
   no usable base, which the header for `decide_proth_number` describes. Any
   other part of more than 8,192 bits, and any part the test leaves open,
   gets the status unknown.
5. A part gets the strong probable-prime test to base 2, except the first
   one: `factor_with_bound` already ran that test on the cofactor it handed
   over, with the same divisor sink, so its answer travels with that part and
   is used instead of running the test twice on one number. The record is
   about that exact value, so it is dropped the moment the value changes,
   which is when the part is replaced by a perfect-power root. Every part
   that comes out of a split is a number the first screen never saw and gets
   its own test. A part that passes the test and is larger
   than `maximum_proof_bits` is also tested to base 3. If it passes, it gets
   the status unknown; if it fails, it is composite and goes to step 6. A part
   that is not larger is proven prime or composite with "is prime". A part
   that fails the test to base 2 is split at once when that test exposed a
   divisor of it, which costs one greatest common divisor and skips the
   search; the two new parts go to step 7.
6. A composite part of at most 8,192 bits that is still whole is searched, following the GMP-ECM
   README for factors of `search_digits` digits: the p - 1 method with 10
   times B1, allowed three starting values, the p + 1 method three times with
   5 times B1, and then the curves
   of each row of Table 1 of that README up to that size, smaller rows first.
   Every row uses the B2 of the table, including the rows for 60 and 65 digits,
   whose B2 is above `maximum_search_bound`, because the polynomial second stage
   accepts it. The curves use sigma = 6, 7, 8, and so on, so the same n and
   options always give the same answer.
7. A factor found by the search, or a divisor exposed by the test to base 2,
   splits its part into two. Parts that share a factor are
   split by greatest common divisors until no two share one, and the new parts
   go back to step 3. A part in which the search found nothing gets the status
   composite.

At the end the library checks that the parts, each raised to its exponent,
multiply back to n, and throws `InternalError` if they do not.

#### Helpers for large numbers

- **Perfect powers.** For each prime exponent k that the size allows, the
  library looks for an exact k-th root. It first removes the factors of 2,
  whose count k must divide. For an odd k, it finds the only possible root
  modulo a power of two with Newton's method, by Algorithm N2 in section 21 of
  Bernstein's paper "Detecting perfect powers in essentially linear time",
  and rejects it when it is too long. An even k uses the integer root. A
  quick filter checks the remainders of n modulo a few primes q that leave a
  remainder of 1 when divided by 2k first, when k is below 127 or n has fewer
  than 3,584 bits, where it was measured to be faster. Every root that the
  library returns is checked by raising it to the k-th power.
- **Square roots modulo a prime.** The library uses the Tonelli-Shanks method.
  It looks for a non-residue among 2, 3, 4, and so on up to Bach's bound.
- **Two squares.** Cornacchia's method finds a square root of -1 modulo p,
  then runs Euclid's algorithm on p and that root until the remainder drops
  below the square root of p.
- **Miller's method.** With m = 2^s * t and t odd, each prime base a gives the
  values a^t, a^(2t), and so on up to a^m modulo a part. A value other than 1
  and -1 whose square is 1 gives a factor. When a part has two different prime
  factors, the bases that fail to split it lie in a proper subgroup of the
  units, so by Bach's theorem a prime base up to 2 * ln(part)^2 splits it. A
  part counts as a prime power once every base up to that bound has failed.
  Each base must also give a^m = 1, so a wrong m cannot make a composite part
  look like a prime power.

### Structured numbers and the key audit

Four modules sit on top of the factoring code. None of them changes how the
earlier parts work. Each has its own public header, which `prime-capacitor.hpp`
includes, and none has a C function.

```mermaid
flowchart TD
    T[Tool prime-capacitor-audit-keys] --> K[Public key audit]
    K --> G[Batch greatest common divisors]
    K --> BF[Bounded factoring]
    K --> FF[Factor finding]
    K --> B2[Base-2 test for large numbers]
    G --> W[Word arithmetic]
    S["Combinatorial numbers and 4y^4 + 1"] --> E[Shared exponent helpers]
    S --> BF
    S --> PT[Prime table sieve]
    S --> B2
    V[Prime exponents] --> E
    V --> F[64-bit factor and is prime]
    P["Numbers of the form b^n + c"] --> E
    P --> F
    P --> M[Montgomery arithmetic for 64-bit moduli]
    E --> BI[BigInteger]
```

The diagram shows which parts each new module uses. In words:

1. The command-line tool `prime-capacitor-audit-keys`, in `tools/audit-keys.cpp`,
   uses only the public interface of the public key audit.
2. The public key audit, in `src/key-audit.cpp`, uses the batch greatest common
   divisors in `src/batch-gcd.cpp`, which work on the word arithmetic directly.
   It also uses bounded factoring, the factor-finding methods, and the base-2
   test for large numbers.
3. The combinatorial numbers, in `src/structured-numbers.cpp`, use the shared
   exponent helpers, bounded factoring, the sieve of the prime table, and the
   base-2 test.
4. The prime exponents, in `src/valuations.cpp`, and the module for b^n + c, in
   `src/power-forms.cpp`, use the shared exponent helpers and the 64-bit
   `factor` and "is prime". The module for b^n + c also uses the Montgomery
   arithmetic for 64-bit moduli.
5. The shared exponent helpers, in `src/prime-exponents.hpp`, hold Legendre's
   formula and the lifting-the-exponent lemma. The lemma uses `BigInteger` to
   compute powers modulo p^2, p^4, and so on.

#### Combinatorial numbers

- **Factors.** The exponent of a prime p in a member comes from Legendre's
  formula for the exponent of p in a factorial. For example, the central
  binomial coefficient C(2n, n) = (2n)! / (n!)^2 has the exponent
  L(2n) - 2 L(n), where L(m) is the exponent of p in m!. The primes up to 2n
  or 3n come from a segmented sieve.
- **Values.** Consecutive prime powers are packed into 64-bit words, and the
  words are multiplied in a balanced tree, so that the large products are of
  numbers of about the same size.
- **Recognition.** For each family, the library estimates the index from the
  bit length with Stirling's series for the logarithm of a factorial, and
  tries the estimate and its two neighbors. Each candidate must first have the
  same exponents of 2, 3, 5, 7, 11, and 13 as the value. A candidate that
  passes this screen is built and compared with the value, and only an exact
  match is returned.
- **Bound.** Every prime factor of a member above 1 is at most twice its bit
  length. `factor_combinatorial_number` uses that bound with `factor_with_bound`
  when no family matches.
- **4y^4 + 1.** A value must leave a remainder of 1 when divided by 4, and
  (value - 1) / 4 must be a possible fourth power modulo 16, 5, and 13, before
  the library takes the fourth root. It then builds the two parts, checks that
  they multiply back to the value, and gives each part only the status it can
  prove.

#### Prime exponents

- **Factorials and binomials.** `factorial_exponent` uses Legendre's formula.
  `binomial_exponent` subtracts the exponents in k! and (n - k)! from the
  exponent in n!. It also counts the carries when k and n - k are added in base
  p, which Kummer's theorem says gives the same answer, and checks that the two
  agree.
- **Order modulo a prime.** The library factors p - 1 with the 64-bit `factor`,
  starts from r = p - 1, and divides r by each prime factor f of p - 1 as long
  as a^(r / f) is still 1 modulo p.
- **q-analogs.** When p does not divide q, p divides R_j(q) = 1 + q + ... +
  q^(j - 1) only when j is a multiple of a block length r, which is 2 for
  p = 2, 1 when p divides q - 1, and otherwise the order of q modulo p. With
  m = floor(n / r) and e the exponent of p in R_r(q), the exponent in the
  q-factorial is m * e plus the exponent of p in m!.

#### Numbers of the form b^n + c

- **Remainders.** An odd modulus uses Montgomery arithmetic. An even modulus
  is split into a power of two, where the power is taken with 64-bit
  arithmetic that wraps, and an odd part. The Chinese remainder theorem joins
  the two remainders.
- **Exponents.** For an odd prime p that does not divide b, the library writes
  n = p^s * m with p not dividing m. By the lifting-the-exponent lemma, the
  exponent of p in b^n - 1 is the exponent in b^m - 1 plus s, and the same
  holds for b^n + 1. The exponent in b^m - 1 is read from b^m modulo p^2, p^4,
  p^8, and so on. The prime 2 has its own form of the lemma.
- **Search.** An odd prime p that does not divide b has an order o modulo p
  that divides p - 1. For b^n - 1, o must divide n. For b^n + 1, o must divide
  2n but not n. When b^o - 1 fits in 64 bits, the library factors it to find
  the primes of that order. For each larger order, it tries p = 1 + k * s,
  with s the least common multiple of 2 and o, and skips a step that is a
  multiple of another step. For 2^n + 1 whose exponent is a multiple of 4,
  every prime factor is 1 modulo twice the order, so the step is twice the
  order and half as many numbers are tried. That covers the Fermat numbers
  2^(2^j) + 1 with j of at least 2, and every other such exponent as well:
  2^68 + 1 and 2^204 + 1 take the doubled step too. For b = 2 and an odd n, it also
  skips the numbers outside the two classes modulo 8 that a factor must lie
  in. Each number left is divided by 3, 5, 7, 11, and 13, then gets one
  modular power. A number that passes is proven prime with the 64-bit "is
  prime" before it is returned.

#### Public key audit

`audit_moduli` runs its steps in this order, each over the whole list.

1. Equal moduli are found by sorting. The later steps run once, on the first
   copy, and every copy gets the same findings.
2. `factor_with_bound` looks for small prime factors.
3. A modulus below 2^64 gets the exact "is prime". An odd modulus from 2^64 to
   8,192 bits gets the strong probable-prime test to base 2.
4. Batch greatest common divisors look for shared primes. The values are
   sorted by bit length, multiplied in a product tree, and reduced in a
   remainder tree modulo the square of each value, by Algorithm 1 of
   Heninger, Durumeric, Wustrow, and Halderman. Divisors of 128 words or more
   use a reciprocal found with Newton's method and remainders with Barrett's
   method, which were up to 4 times as fast as plain division at 4,096 words.
   When the answers of some moduli share a prime with each other, as in a chain
   p1 * p2, p2 * p3, and so on, the library splits those answers into parts
   that share no prime, so that it can name the moduli that share each one.
5. The ROCA test finds, for each prime p from 2 to 167, the exponent t_p with
   65537^t_p equal to the modulus modulo p, from a table built at the first
   call. One exponent fits every prime at once exactly when t_p and t_q agree
   modulo the greatest common divisor of the orders of 65537 modulo p and q,
   for every pair. The first call also checks that the order of 65537 modulo
   the product of those primes is the value that section 2.2.1 of the ROCA
   paper gives, and throws `InternalError` if not. The
   [research page](research-factoring.md#parameters-of-the-roca-fingerprint)
   explains that value.
6. Fermat's method tries a = isqrt(n) + 1, isqrt(n) + 2, and so on, and takes a
   square root only when a^2 - n can be a square modulo 64, 63, 65, and 11. The
   exponent window uses 2^(n + 1) = 2^(p + q) modulo n, and looks for p + q
   with baby steps and giant steps. It stops at once when the order of 2 modulo
   n is too small to tell p + q apart from other values.
7. The p - 1, p + 1, and elliptic curve methods run with the bounds that the
   options give, on odd moduli that no earlier step found a factor of.

Every factor is checked to divide its modulus before it is stored.
`read_moduli` and `parse_modulus` check the length of each line and the number
of digits before they build a value. Their messages give the line number and the
position and value of a byte that is not allowed, and never any part of the line.

### Three paths for the 128-bit product

Standard C++17 has no 128-bit integer type, and the tests need the full product
of two 64-bit numbers. `src/bit-operations.hpp` has three paths:

| Path | Used when |
|---|---|
| The `unsigned __int128` type | GCC and Clang |
| Compiler intrinsics | The Microsoft compiler on x64 and ARM64 |
| Portable code that splits each number into 32-bit halves | Any other compiler, or when `PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY` is set |

The library never divides a 128-bit number.

### Proofs for large numbers

Two proofs decide large numbers without the generalized Riemann hypothesis
(GRH): APR-CL up to 4,096 bits and elliptic curve primality proving (ECPP) up
to 16,384 bits. Both are public (`prove_prime_apr_cl` and `prove_prime_ecpp`),
and strict mode uses them for every number of 2^64 and above that has no
special form. Each returns prime, composite, or unknown. Unknown means only
that the method ran out of its built-in limits; it says nothing about the
number.

#### Path of a large number in strict mode

The diagram shows how strict mode answers for a number n of 2^64 and above.
The numbered list after it gives the same information.

```mermaid
flowchart TD
    A[n of 2^64 or more] --> B{Even, or a factor below 1,024?}
    B -- yes --> C[Composite]
    B -- no --> D{Mersenne or Proth number?}
    D -- yes --> E[Answer of the Lucas-Lehmer test or Proth's theorem]
    D -- no --> F{Passes the strong test to base 2?}
    F -- no --> C
    F -- yes --> G{At most 4,096 bits?}
    G -- yes --> H[APR-CL]
    H -- prime or composite --> I[That answer]
    H -- unknown --> J{At most 16,384 bits?}
    G -- no --> J
    J -- yes --> K[ECPP, certificate checked]
    K -- prime or composite --> I
    K -- unknown --> L[ProofNotFoundError]
    J -- no --> L
```

1. An even number, or one with a prime factor below 1,024, is composite.
2. A Mersenne or Proth number gets the answer of its own test, at any size.
3. A number that fails the strong test to base 2 is composite.
4. A number of at most 4,096 bits goes to APR-CL. A prime or composite answer
   is final. Unknown moves on to step 5.
5. A number of at most 16,384 bits goes to ECPP. ECPP returns prime only after
   the library's checker has accepted its certificate. A prime or composite
   answer is final. Unknown moves on to step 6.
6. Strict mode throws `ProofNotFoundError`, and the message names the methods
   it tried. In C the strict decimal functions return `PC_NO_PROOF`.

Step 4 decides most large numbers, because APR-CL has answered every number
of up to 4,096 bits in the tests. For the 3,072-bit prime 2^3072 - 47, strict
mode returns true, and APR-CL gives that answer. A number only reaches ECPP
when it has more than 4,096 bits or APR-CL answers unknown. With the current
table of class polynomials, ECPP usually answers unknown above about 3,000
bits, so a number that reaches step 5 above that size usually ends at step 6,
after the time of the attempt. The
[usage page](usage.md#strict-mode-for-large-numbers) gives the measured times.

#### APR-CL

APR-CL is the test of Adleman, Pomerance and Rumely in the form of Cohen and
Lenstra, which uses Jacobi sums. It picks two numbers, t and s, and it needs
s^2 > n. The number t comes from a fixed list of 26 values from 60 to
21,621,600. Section 4 of the Cohen and Lenstra paper defines e(t) as 2 times
the product of q^(v_q(t) + 1) over the primes q for which q - 1 divides t,
where v_q(t) counts how many times q divides t. The leading 2 raises the
exponent of the prime 2 to v_2(t) + 2. The test takes the first listed t whose
e(t) squared is larger than n and starts from s = e(t). It then removes whole
odd prime powers from s, in order of their estimated cost per bit of size,
most expensive first. It removes a power only while s^2 > n still holds, and
it always keeps the power of 2. The t that the test works with afterwards is
the smallest t for which s divides e(t), computed from the prime powers that
are left.

For n = 2^64 + 13 the chosen t is 60 and
e(60) = 2^4 * 3^2 * 5^2 * 7 * 11 * 13 * 31 * 61 = 6,814,407,600. Nothing can
be removed there, because dividing s by any of its odd primes would bring s^2
below n, so s stays 6,814,407,600. The product of the distinct primes alone is
56,786,730, and its square is smaller than n, so that product would not serve
as s.

For each pair of a prime p dividing t and a prime q dividing s, it checks a
power of a Jacobi sum in the ring of p^k-th roots of unity modulo n. A
composite n fails one of these checks, fails condition L_p, or shows a factor
in the final trial division by the numbers n^i mod s. The answer for a prime
rests on the theorems of Cohen and Lenstra (1984) and needs no unproven
hypothesis.

- **Unknown.** Condition L_p can need an extra prime q, which the test
  searches for. The search stops after 50 candidates, and then the answer is
  unknown. This is the only way to get unknown, and the tests reach it only
  through a setting that makes the search fail.
- **Speed.** Each ring product adds up its partial products without reducing
  them and reduces once at the end, in a Montgomery context with one spare
  word. The pairs run on threads, with the answers combined in pair order, so
  the answer does not depend on the thread count. APR-CL uses no IFMA code.
- **Checks of itself.** Every Jacobi sum S must satisfy S times its conjugate
  equals q. Every composite answer of a pair is computed again with plain
  Montgomery products. A failed check throws `InternalError`.
- **Memory.** The largest q is 4,324,321, so its table of discrete logarithms
  takes 17.3 MB. A program that proved a 4,096-bit prime used at most 31 MB.

#### ECPP

ECPP follows Atkin and Morain. The down-run looks for a chain of numbers
n = N_0 > N_1 > ... in which each N_(i+1) is a large factor of the number of
points of an elliptic curve modulo N_i, with complex multiplication by a
discriminant D. It tries the discriminants of its table in order of class
number, solves 4N = u^2 + |D|v^2 with the modified Cornacchia method, removes
the primes below 2^20 from each candidate order, and keeps a cofactor that
passes the strong test to base 2. A number that cannot continue sends the
down-run back to the number before. The up-run then finds a root of the class
polynomial modulo each N_i, builds the curve and its twists, and finds a
point whose multiples prove the step. The up-run runs on threads, with the
steps stored by index, so the same number, seed and library version give the
same certificate for every thread count.

- **Class polynomials.** `src/class-polynomials.cpp` holds one polynomial for
  each of the 1,225 fundamental discriminants with class number at most 16,
  in gamma2 when 3 does not divide D and in j otherwise. The offline script
  `tools/generate-class-polynomials.py` writes it, and its `--check` option
  and the tests of `test-ecpp` check it. The source file has 1.83 MB, and
  the compiled table adds about 0.66 MB to the library.
- **Reach.** With this table ECPP proved 10 of 10 random primes at 1,024 bits,
  9 of 10 at 1,536 bits and 7 of 10 at 2,048 bits, and none above about 3,000
  bits. Other class invariants would reach further. A larger table would too,
  but it buys less than it costs: see design decision 7 below.
- **Soundness.** A step proves its number prime from the curve, the point, m
  and q alone. The discriminant, the class polynomial and the claim that m is
  the number of points are not part of the proof, so an error in any of them
  can only make a step fail, never prove a composite number prime.
- **Answers.** Prime comes with a certificate that the checker has accepted.
  Composite comes with an empty certificate, because `EcppProof` holds only
  the answer and the certificate. A number below 2^64 gets the exact answer of
  the fixed-base test, and a larger even number or one that fails the strong
  test to base 2 is composite from that test alone. When the chain of curves
  reports a composite number instead,
  `confirmed_ecpp_composite` checks its evidence before the function returns:
  a reported factor must be a proper divisor of n, and a reported base must be
  one to which n fails the strong test. A missing or wrong one throws
  `InternalError`. Unknown means that the down-run ran out of discriminants,
  backtracks or work.

#### Certificates and the checker

The [certificate format page](certificate-format.md) defines the text format,
version 1, and is normative. The checker in `src/certificate-check.cpp`
treats a certificate as untrusted input: it enforces the size, line, digit and
work limits before it converts any number, it reports a problem name and a
line instead of echoing bytes, and any arithmetic error counts as a failed
check.

The checker implements its own proof checks and uses the library's public
`BigInteger` arithmetic. The CTest test `test-certificate-check-includes`
checks its source against lists of allowed headers and forbidden text. The
format page gives the rules for a checker that uses its own arithmetic.

#### Decisions for the proofs

This section lists the main design choices for the proofs, each with its reason.

1. **Strict mode for numbers of 2^64 and above** runs APR-CL up to 4,096
   bits, then ECPP up to 16,384 bits, then throws `ProofNotFoundError`. It
   never falls back to the bounded-base test. C callers get strict decimal
   functions that can return `PC_NO_PROOF`.
2. **The certificate format** is this project's own versioned text format.
   The library writes no PARI/GP or Primo output.
3. **There is no Python checker.** Only the C++ checker and its tool check
   certificates. Offline Python scripts that use only the standard library
   generate tables and test data, and C++ tests check their output.
4. **APR-CL uses scalar arithmetic.** It took 1.33 seconds for a 1,024-bit
   prime, against 1.77 seconds for the bounded-base test with IFMA, so the
   IFMA kernels for APR-CL were not built.
5. **Strict mode below 2^64 uses the bounded-base test.** The 64-bit functions
   cannot fail and allocate no memory, so they cannot run APR-CL.
6. **Standard mode uses APR-CL from 768 to 4,096 bits.** Standard mode switches
   to APR-CL only at sizes where it is faster than the bounded-base test in both
   builds. APR-CL is faster at 768 bits and above, and slower at 512 bits with
   IFMA. ECPP is never the standard choice, because its time varies with the
   number and it can answer unknown.
7. **The class polynomial table stops at class number 16.** It is computed
   offline and checked by tests, and the proof does not depend on it. The limit
   is a size decision rather than a mathematical one. Raising it to class
   number 29, which is what one real 1,536-bit proof needed, would take the
   compiled table from 0.64 MB to 4.91 MB and the source file from 1.83 MB to
   13.7 MB, and the cost per added class number keeps growing: class number 28
   alone adds more coefficient words than the whole present table. Since the
   class polynomials are already about two thirds of the library, a table large
   enough to matter would make the library several times its size and still
   leave a ceiling.
8. **Limits.** APR-CL accepts 4,096 bits and ECPP 16,384 bits. A certificate
   has lines of at most 5,000 bytes, numbers of at most 4,933 digits, at most
   32 MiB and at most 2^28 units of work, so that a valid certificate cannot
   keep the checker busy for hours. `FactorOptions::maximum_proof_bits` stays
   1,024.
9. **Certificate checking from the command line.** The tool
   `prime-capacitor-check-certificate` uses the library's checker.
10. **Changed certificates.** "Rejects changed certificates" means that the
    checker rejects every change to what a certificate proves and to every
    value that is not interchangeable. Replacing y by n - y, x by another
    root of the curve equation, or the base of a Pocklington step by another
    valid base still gives a correct proof, and the checker may accept it.

### Evidence behind each answer

| Method | Inputs | Correctness rests on |
|---|---|---|
| Prime table | Below the table limit | The sieve of Eratosthenes, which has an elementary proof, and the tests of this implementation |
| Trial division, and any failed Miller-Rabin base | Composite answers | Elementary arithmetic. A divisor or a failed base is a proof that the number is composite. |
| Fixed-base test | Prime answers below 2^64 in standard mode | The list of every base-2 pseudoprime below 2^64, computed by Jan Feitsma and arranged by William Galway. The [verification page](verification.md) describes this project's own run against that list. |
| Bounded-base test | Prime answers in strict mode below 2^64, and prime answers of 2^64 and above in standard mode below 768 bits, above 4,096 bits, and when APR-CL answers unknown | The theorem of Lamzouri, Li, and Soundararajan (Bach's theorem below 3,000) and the 2026 proof of the generalized Riemann hypothesis |
| APR-CL | Prime and composite answers of 2^64 and above in strict mode up to 4,096 bits, and in standard mode from 768 to 4,096 bits | The Jacobi sum theorems of Cohen and Lenstra (1984), which need no unproven hypothesis. The hypothesis affects only how long the search for an extra prime takes, and that search has a fixed limit. |
| ECPP and its certificates | Prime answers of `prove_prime_ecpp`, and strict-mode answers that APR-CL leaves open, up to 16,384 bits | The theorem of Goldwasser and Kilian as refined by Atkin and Morain, Pocklington's theorem, and the fixed-base test below 2^64, checked step by step by the library's checker |
| Lucas-Lehmer test and Proth's theorem | Mersenne numbers and Proth numbers of 2^64 and above | Proven theorems that need no unproven hypothesis |
| Search limit of 1,550 | Both searches below 2^64 | An exhaustive search by others for prime gaps below 2^64 |
| Prime counts and the n-th prime | All three counting functions | Exact counting and sieving. The proven limit on the error of li(x) affects only where the search for the n-th prime starts. |
| Factors of large numbers, and parts with the status composite | `factor_with_bound`, `factor` for a `BigInteger`, and the factor-finding methods | Elementary arithmetic. Each factor is checked by division or by multiplying the parts back to n, and a failed base-2 test is a proof that a part is composite. |
| Parts with the status prime | `factor` for a `BigInteger` | The 64-bit `factor`, or "is prime" with the evidence in the rows above. A part with the status unknown has no proof. |
| Prime powers from Miller's method | `factor_from_lambda_multiple` | Bach's theorem and the 2026 proof of the generalized Riemann hypothesis |
| Matches of combinatorial numbers | `recognize_combinatorial_number` | Each match is built from its prime powers and compared with the value, so only an exact match is returned. The prime powers come from Legendre's formula, which has an elementary proof. |
| Prime exponents | The functions of `valuations.hpp` and `power-forms.hpp` | Legendre's formula, Kummer's theorem, and the lifting-the-exponent lemma, which have elementary proofs. `binomial_exponent` checks its answer both ways. |
| Primes from `find_small_factors_of_power` | The search for factors of b^n - 1 and b^n + 1 | Each prime returned comes from the exact 64-bit `factor`, or passes the exact 64-bit "is prime". The list is complete only up to the limit. |
| Findings of the key audit | `audit_moduli` | A factor is checked to divide its modulus. The ROCA test is an exact test of the fingerprint condition. A modulus with no finding is not proven safe, and `not_proven_composite` can mark a valid modulus. |
| End of a large-number search | Searches above 2^64 | A prime always exists above any number. The 2019 bound by Carneiro, Milinovich, and Soundararajan, which no longer needs the Riemann hypothesis, says how far away it can be. |

The search limit does not affect any answer. It only stops a search that would
otherwise show a defect in the library by running too far.

Testing shows that this implementation matches these methods on the inputs
tested. It is not a formal proof of the C++ code. The
[verification page](verification.md) lists what was run.

### Errors and threads

- The C++ functions that can fail throw exceptions. The C interface catches
  every exception and returns a status code.
- `InternalError` means that the library found a defect in itself, such as a
  search that passed the largest gap between 64-bit primes, or IFMA results
  that differ from the 64-bit arithmetic. A correct build on a working
  processor never throws it.
- The 64-bit `is_prime` overload allocates no memory and never throws. The
  `BigInteger` overload throws `std::length_error` for an input above
  131,072 bits. In strict mode it can also throw `ProofNotFoundError`.
- The library keeps no state that changes after the built-in table is built.
  The C++ language guarantees that the table is built once even if several
  threads make the first call together.
- A call for a large number with a thread count above 1 starts its extra
  threads itself and joins them all before it returns, even when it throws.
  The library keeps no pool of threads between calls. If the system cannot
  start a thread, the call uses the threads that did start. An exception in
  any thread stops the others, and the call throws it once every thread has
  been joined.
- When the library is built with `PRIME_CAPACITOR_ENABLE_THREADS=OFF`, it does
  not use threads at all, and every thread count runs on the calling thread.

### Conclusion

You now know the parts of the library, the path an input takes, how large
numbers are factored, how the modules for structured numbers and the key audit
fit together, and the evidence behind each kind of answer. To call the
library, read the [usage page](usage.md). For the checks and the measured speed, read the
[verification and benchmarks page](verification.md).

### Additional resources

- [Usage of the C++ library](usage.md)
- [Primality certificate format](certificate-format.md)
- [Factoring, modular tools, and proofs](factoring-and-proofs.md)
- [Verification and benchmarks](verification.md)
- [Exact library design](exact-library.md)
- [Roadmap](roadmap.md)
- [Documentation index](README.md)
- [Primality testing and Jacobi sums](https://doi.org/10.1090/S0025-5718-1984-0726006-X):
  the paper by H. Cohen and H. W. Lenstra behind APR-CL.
- [Elliptic curves and primality proving](https://www.ams.org/journals/mcom/1993-61-203/S0025-5718-1993-1199989-X/):
  the paper by Atkin and Morain behind ECPP.
- [Explicit bounds for primality testing and related problems](https://doi.org/10.1090/S0025-5718-1990-1023756-8):
  Bach's 1990 paper with the `2 * ln(n)^2` bound.
- [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/abs/1309.3595):
  the paper by Lamzouri, Li, and Soundararajan with the `ln(n)^2` bound.
- [Site that records the best known Miller-Rabin base sets](https://miller-rabin.appspot.com/):
  the source of the seven-base set and of the three-base limit.
- [Tables of pseudoprimes and related data](https://www.cecm.sfu.ca/Pseudoprimes):
  the Feitsma and Galway list of base-2 pseudoprimes below 2^64.
- [Wikipedia article on Montgomery modular multiplication](https://en.wikipedia.org/wiki/Montgomery_modular_multiplication)
- [GMP-ECM README](https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/README):
  Table 1 gives the ECM bounds and curve counts that `factor` follows.
- [FFT extension for algebraic-group factorization algorithms](https://maths-people.anu.edu.au/brent/pd/rpb264.pdf):
  the chapter by Brent, Kruppa, and Zimmermann that the polynomial second
  stage follows.
- [GMP-ECM stage 2 source](https://gitlab.inria.fr/zimmerma/ecm/-/raw/master/stage2.c):
  the second stage of GMP-ECM.
- [Modern Computer Arithmetic](https://members.loria.fr/PZimmermann/mca/mca-cup-0.5.9.pdf):
  the book by Brent and Zimmermann with the division, reduction, and inverse
  algorithms for large numbers.
- [Detecting perfect powers in essentially linear time](https://cr.yp.to/papers/powers-ams.pdf):
  the paper by Bernstein behind the exact roots.
- [Auditing public keys](how-to/audit-public-keys.md)
- [Research on factoring](research-factoring.md)
- [Mining Your Ps and Qs](https://factorable.net/paper.html): the paper whose
  Algorithm 1 the batch greatest common divisors follow.
- [The Return of Coppersmith's Attack: Practical Factorization of Widely Used RSA Moduli](https://crocs.fi.muni.cz/_media/public/papers/nemec_roca_ccs17_preprint.pdf):
  the ROCA paper.

[Back to project README](../README.md)
