<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Research on factoring

[Back to project README](../README.md)

This page summarizes three issues that studied factoring:
[#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8),
[#11](https://github.com/gabrielmongefranco/prime-capacitor/issues/11), and
[#12](https://github.com/gabrielmongefranco/prime-capacitor/issues/12). It records
what was tried, what worked, and what the library built from it, so that the same
experiments are not repeated. It is for maintainers and for anyone who wonders
whether the 2026 proof of the Riemann hypothesis makes factoring easier. The
scripts and their full output are in the issues and are not copied here. The
page also records side research by this project on numbers of the form b^n + c.

> **Note:** the experiments were run outside this repository and are reported in
> the issues. This page repeats their results and does not check them again,
> except where it says so. Facts about outside events, such as factoring records,
> are claims made in the issues.

### Main finding

None of the experiments found a faster way to factor a large number in general,
such as the product of two large unknown primes that an RSA key uses. Every method
that worked either took time that grows exponentially with the size of the factor,
or was a method that was already known. The 2026 proof of the generalized Riemann
hypothesis (GRH) makes several algorithms provably correct or provably bounded, and
that is useful for an exact library. It does not make any of them faster.

### Questions from issue #11

Issue #11 asked whether the proof of GRH gives a faster classical way to factor RSA
moduli. It tested 11 approaches, each in its own script. A second reviewer re-ran
the scripts and checked the mathematics, according to the issue.

| Approach | Result reported in #11 |
|---|---|
| Recover prime powers from zeros of the zeta function | Telling n from n + 1 needs zeros up to a height proportional to n. That is about 10^620 zeros for a 2,048-bit number. |
| Scan for factor pairs with a density built from zeros | It found the true factors of a small example, and also false pairs next to it. It needs about N log N zeros. |
| Ramanujan sums | The partial sums only move once the sum reaches the smaller factor, the same as trial division. |
| Quaternions of norm N | A random pair gives a factor with probability about 1/(p + 1), which is worse than trial division. |
| Class groups of quadratic forms | It works for 32- to 80-bit numbers in about N^(1/4) steps. |
| Exponents and the baby-step giant-step method | It factors instantly when the two primes are very close, and takes about N^(1/4) steps otherwise. |
| Pollard p - 1, Williams p + 1, tori, and ECM | Each method finds primes whose group order is smooth. ECM found all of them. |
| Rebuilding the factors from their digits | The digits rule out nothing, and the number of partial answers grows like sqrt(N). |
| A leaked private key | A known multiple of lambda(N) factors N quickly, but only after the private key has leaked. |
| Batch greatest common divisor | It found every pair of 1,024-bit moduli that shared a prime, in a set of 4,000. |

The common limit behind every method is the same. A method that works either finds
a nontrivial square root of 1 modulo N, or uses a group whose order modulo p is
smooth or lies in a small known range. GRH describes how primes are spread out on
average. It says nothing about which primes divide one particular number.

### Experiments from issue #8

Issue #8 proposed exact factoring for 64-bit numbers and tested several ideas around
it.

- **Factoring a range.** Its prototype factored the 100,000 integers above 10^12 in
  about 11 milliseconds with a segmented sieve, against about 158 milliseconds with
  trial division one number at a time. The library's `factor_range` takes about 16
  milliseconds for the same numbers on the test computer of this project, against
  about 164 milliseconds for `factor` one number at a time.
- **A smallest-factor index.** It proposed storing the smallest prime factor of
  each number below the table limit. This project measured a version with one byte
  per number. It was 1.3 times as fast as `factor` with the same result checks,
  which was below the target of 2 times, so the library does not include it. The
  [implementation plan](implementation-plan.md#smallest-factor-index) has the
  numbers.
- **The cone calculation, Gaussian splits, repunit greatest common divisors, and
  q-factorials.** These either factor one given expression, split a prime that is
  already known, or compute exponents without building a number. The Gaussian split
  is the same operation as `two_squares` for a prime, and as
  `two_squares_of_prime` for a large prime. The exponents of q-factorials
  are built in phase 3a, as the
  [usage page](usage.md#prime-exponents-of-factorials-and-binomials) shows. A
  later comment in #8 says that the repunit identity
  reduces to a simple greatest common divisor.
- **Scores from zeros of the zeta function.** With 512 zeros, the score ranked the
  prime powers up to 100 perfectly, but fell to 53.4 percent correct from 1,001 to
  10,000. #8 itself calls this research only.

### Experiments from issue #12

Issue #12 asked whether a million-bit integer can be factored from its value alone.
It can, when every prime factor is small.

- **A tree of prime products.** Taking greatest common divisors with products of
  the primes up to a bound finds every prime factor up to that bound. On a
  1,101,926-bit input, it found all 58,360 distinct primes in about 213
  milliseconds, against about 2.2 seconds for trial division one prime at a time.
- **Recognizing a formula.** Central binomial coefficients, Catalan numbers, and
  ternary Fuss-Catalan numbers can be recognized from their size and their
  remainders modulo a few small primes. On the same input, a verified guess took
  about 19 milliseconds.
- **A proven bound.** For each of those three families, every prime factor of a
  member greater than 1 is at most twice its bit length. So the tree of prime
  products, with that bound, always finishes the factorization even when no formula
  is recognized.
- **The limit of the method.** The experiments give no evidence of fast factoring
  for numbers with large prime factors. The method finds small factors only.

### Divisibility of b^n + c without expanding it

After phase 2, this project studied numbers of the form b^n + c, such as
2^p - 1, that can be far too large to write out. The question was how much can
be learned about their factors with arithmetic on small numbers only, and
whether that could prove such a number prime. This project ran the checks below
itself. Phase 3a of the [implementation plan](implementation-plan.md) builds them
into the library, and the
[usage page](usage.md#numbers-of-the-form-bn--c) shows how to call them.

- **Divisibility from the order of b.** The order of b modulo a prime p is the
  smallest d of at least 1 for which b^d leaves a remainder of 1 when divided
  by p. For a prime p that does not divide b, p divides b^n - 1 exactly when
  the order of b modulo p divides n. A check against direct computation found
  0 mismatches for every prime below 2,000. For any c, p divides b^n + c
  exactly when b^n and -c leave the same remainder modulo p, and arithmetic
  modulo p finds b^n with one squaring for each bit of n.
- **The exact exponent.** The lifting-the-exponent lemma gives the exponent of
  p in b^n - 1 without building the number. For an odd prime p that does not
  divide b, with d the order of b modulo p and d dividing n, the exponent of p
  in b^n - 1 is the exponent of p in b^d - 1 plus the exponent of p in n. The
  prime 2 has its own form of the lemma. A check against direct computation
  also found 0 mismatches.
- **Where the factors of Mersenne numbers lie.** For an odd prime p, every
  prime factor of 2^p - 1 has the form 2kp + 1 and leaves a remainder of 1 or
  7 when divided by 8. A search can try only those numbers. An experiment found
  193,707,721 = 2 * 1,445,580 * 67 + 1, a factor of 2^67 - 1, with 64-bit
  arithmetic only. The Great Internet Mersenne Prime Search (GIMPS) uses this
  method for its trial factoring.
- **The limit of the method.** These checks find factors and their exact
  exponents. They cannot prove that a huge b^n + c is prime, and they cannot
  show that every factor was found, because they try only the primes below
  some limit. A proof of primality needs arithmetic modulo the number itself,
  as the library's Lucas-Lehmer test and its test with Proth's theorem do.
- **The 2026 proof.** The proof adds little here. It bounds how far some
  searches must run, as the limits in the section below show, but it says
  nothing about which primes divide one given number. Artin's conjecture says
  that a whole number b that is not -1 and not a perfect square is a primitive
  root modulo infinitely many primes, so its order modulo those primes is p - 1.
  Hooley proved it in 1967 ("On Artin's conjecture", Journal für die reine und
  angewandte Mathematik 225), on the condition that the Riemann hypothesis holds
  for the Dedekind zeta functions of the fields made by adjoining the k-th roots
  of unity and the k-th root of b to the rational numbers. In general these
  fields are not abelian extensions of the rational numbers, so their zeta
  functions are not built from Dirichlet L-functions. The [roadmap](roadmap.md)
  describes the 2026 proof as covering the generalized Riemann hypothesis for
  Dirichlet L-functions, so this page treats Hooley's result as still
  conditional. Even with it, the result describes how often b has a given order
  across all primes, and not which primes divide one given b^n + c.

These findings are now a module of the library, built in phase 3a of the
[implementation plan](implementation-plan.md). Its functions give the remainder
of b^n + c, the exact exponent of a prime in b^n - 1 and b^n + 1, and every
prime up to a limit that divides b^n - 1 or b^n + 1. Like the experiments, they
never prove that b^n + c is prime.

### Effect of the 2026 proof on RSA

The proof does not weaken RSA. The issues report these facts about the state of
RSA in practice.

- The records for factoring RSA challenge numbers use the general number field
  sieve. The issue reports that RSA-260 and RSA-896 were factored in September 2026
  with that method on graphics processors, with no new algorithm.
- The real attacks on RSA keys have come from bad key generation. Examples are keys
  that share a prime, which batch greatest common divisors find, keys from a
  generator with a known structure (ROCA, CVE-2017-15361), and keys whose two
  primes are too close together (CVE-2022-26320).

The library's [RSA key audit](usage.md#rsa-key-audit) checks public moduli for
these three weaknesses and a few others.

### Parameters of the ROCA fingerprint

The ROCA weakness (CVE-2017-15361) comes from an RSA library that made each
prime from a power of 65537 modulo M, a product of small primes. Nemec, Sys,
Svenda, Klinec, and Matyas describe it in "The Return of Coppersmith's Attack"
(ACM CCS 2017). For 512-bit keys, M is the product of the primes from 2 to 167.
The key audit checks its tables against the order of 65537 modulo M, which is
the number of different powers of 65537 modulo M.

The paper gives two values for this order.

- Section 2.2.1 writes it as the explicit product
  2^4 * 3^4 * 5^2 * 7 * 11 * 13 * 17 * 23 * 29 * 37 * 41 * 53 * 83 for 512-bit
  keys. That is 2,454,106,387,091,158,800, about 2^61.09.
- Section 2.2.2 gives the size of the same group as 2^62.09, which is twice as
  large.

The library uses the explicit product of section 2.2.1. It matches the order of
65537 modulo the product of the primes up to 167, computed independently as the
least common multiple of the orders of 65537 modulo each of those primes. The
library repeats that calculation when it first builds its tables and throws
`InternalError` if the result differs, and `test-key-audit` checks it again with
its own arithmetic. The fingerprint test itself uses the orders modulo each
prime, so its answers do not depend on which of the two values is right. The
paper's estimate that a random 512-bit modulus has the fingerprint with
probability 2^-154 uses 2^62 in its calculation. With the explicit product the
estimate is about 2^-155, which is still far too small to matter.

### Primality proofs in other libraries

The design of the APR-CL and ECPP proofs read the published papers and the
source of PARI/GP 2.19.1, FLINT and mpz_aprcl to understand the methods. No
code or table was copied from them. PARI/GP, built with GMP 6.3.0, was also
used as an outside check while the proofs were built; it is not a dependency
and does not run in continuous integration. Two findings about PARI/GP came
out of this work.

- **A certificate for a composite number was accepted.** A certificate in
  PARI/GP's format was built for n = 234916529273020644337, which is
  59617 × 3940428556838161. PARI/GP's `primecertisvalid` returned 1 (valid)
  for it, while its own `isprime` returned 0 for the number. Exact affine
  point addition rejects the certificate: one addition meets two points with
  the same x whose y values are neither equal nor opposite, which can only
  happen modulo a composite number. The same step, written in this project's
  format, is `data/certificates/forged-composite.txt`, and the checker of this
  library must reject it with `point_arithmetic_failed`. This is one reason
  the library has its own [certificate format](certificate-format.md), with
  exact point addition required.
- **APR-CL does not check condition L_2.** In PARI/GP's `aprcl.c`, the flag
  of condition L_p for p = 2 is never set by a test, and the final step starts
  from the next prime. The 1984 paper of Cohen and Lenstra needs L_p for
  every prime p that divides t, 2 included. FLINT and mpz_aprcl track L_2. No
  composite number that PARI/GP calls prime was found, and none was looked
  for, so this is an open question about PARI/GP, not a confirmed defect.
  This library checks L_2 as the paper says.

As the project owner decided, nobody contacted the PARI/GP developers about
either finding; they are recorded here only.

Two more facts shaped the design. mpz_aprcl returns a Baillie-PSW answer above
7,000 digits and when its search for an extra prime runs out, which is not a
proof, so this library answers unknown in those cases instead. And PARI/GP's
own measured times, which the [benchmarks page](benchmarks.md#primality-proofs)
lists next to this library's, showed that issue #11's estimate of APR-CL and
ECPP being 30 to 70 times as fast as the bounded-base test came from an
estimate of the bounded-base test that was about 20 times too slow.

### Results the library uses

The proof makes some older results unconditional, and the library uses them.

- The bounded-base test relies on the limit of Lamzouri, Li, and Soundararajan for
  Miller-Rabin bases. The [architecture page](architecture.md) explains it.
- The same paper bounds the smallest quadratic non-residue below ln(p)^2 for a prime
  p of at least 5 (Corollary 1.1), and the least prime in a progression modulo q by
  (phi(q) * ln(q))^2 for q above 3 (Corollary 1.2). This project read both
  statements in version 3 of the paper. The helpers `smallest_nonresidue` and
  `least_prime_in_progression` rely on these limits for their running time, and
  their tests check both limits on every case they try.
- Schoenfeld's 1976 limit on the error of li(x) gives the proven bounds in
  `prime_count_bounds` and `nth_prime_bounds`.

### Work built from this research

| Idea | Where it is |
|---|---|
| Exact factoring of 64-bit numbers and ranges | Built in phase 1. See the [usage page](usage.md#factoring-and-helpers). |
| Square roots, k-th roots, and primitive roots modulo a prime | Built in phase 1 |
| Sums of two and four squares | Built in phase 1 |
| Primes in a progression and proven bounds for prime counts | Built in phase 1 |
| Arithmetic on large numbers of up to 2,097,152 bits | Built in phase 2. See the [usage page](usage.md#arithmetic-on-large-numbers). |
| Factoring large numbers up to a bound, and the tree of prime products | Built in phase 2 |
| Pollard p - 1, Williams p + 1, ECM, and a factoring driver that combines them | Built in phase 2 |
| Miller's method, and square roots and two squares modulo a large prime | Built in phase 2 |
| Divisibility of b^n + c without expanding it | Built in phase 3a. See the [usage page](usage.md#numbers-of-the-form-bn--c). |
| Recognizing combinatorial numbers, and the split of 4y^4 + 1 | Built in phase 3a. See the [usage page](usage.md#combinatorial-numbers). |
| Exponents of primes in factorials, binomials, and their q-analogs | Built in phase 3a. See the [usage page](usage.md#prime-exponents-of-factorials-and-binomials). |
| An audit of RSA public keys | Built in phase 3a. See the [how-to page](how-to/audit-rsa-keys.md). |
| A faster second stage for ECM | Built in phase 3b, merged in pull request 18. See the [architecture page](architecture.md#factor-finding). |
| APR-CL and ECPP proofs, certificates and their checker | Built in phase 4, in review. See the [architecture page](architecture.md#proofs-for-large-numbers) and the [certificate format page](certificate-format.md). |

The [implementation plan](implementation-plan.md) lists the phases and the ideas
that were left out, with the reason for each.

### Conclusion

The 2026 proof makes some algorithms provably correct and gives exact limits on
some searches. It does not make factoring faster, and it does not change the
security of RSA keys that were generated correctly. The library builds the exact
operations that the research found useful. To read the details, open the issues
linked below.

### Additional resources

- [Implementation plan](implementation-plan.md)
- [Roadmap](roadmap.md)
- [Architecture of the C++ library](architecture.md)
- [Usage of the C++ library](usage.md)
- [Issue #8: exact factoring](https://github.com/gabrielmongefranco/prime-capacitor/issues/8)
- [Issue #11: factoring experiments and the 2026 proof](https://github.com/gabrielmongefranco/prime-capacitor/issues/11)
- [Issue #12: factoring numbers whose prime factors are small](https://github.com/gabrielmongefranco/prime-capacitor/issues/12)
- [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/abs/1309.3595):
  the paper by Lamzouri, Li, and Soundararajan
- [How to find smooth parts of integers](https://cr.yp.to/factorization/smoothparts-20040510.pdf):
  Daniel J. Bernstein's paper on trees of prime products, cited in #12
- [Mining your Ps and Qs](https://factorable.net/paper.html): the 2012 study of RSA
  keys that share primes, cited in #11
- [The Return of Coppersmith's Attack: Practical Factorization of Widely Used RSA Moduli](https://crocs.fi.muni.cz/_media/public/papers/nemec_roca_ccs17_preprint.pdf):
  the ROCA paper by Nemec, Sys, Svenda, Klinec, and Matyas, ACM CCS 2017
- [Auditing RSA public keys](how-to/audit-rsa-keys.md)
- [Primality certificate format](certificate-format.md)
- [Benchmarks](benchmarks.md#primality-proofs)
- [PARI/GP](https://pari.math.u-bordeaux.fr/): the computer algebra system
  whose APR-CL code and certificate check are described above
- [FLINT](https://flintlib.org/): the Fast Library for Number Theory, whose
  APR-CL code was read during the design
- [The mathematics behind GIMPS](https://www.mersenne.org/various/math.php): the
  page of the Great Internet Mersenne Prime Search that describes its trial
  factoring

[Back to project README](../README.md)
