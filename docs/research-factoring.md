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
scripts and their full output are in the issues and are not copied here.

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
  is the same operation as `two_squares` for a prime. The exponents of q-factorials
  are planned for phase 3. A later comment in #8 says that the repunit identity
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
| Factoring large numbers up to a bound, and the tree of prime products | Planned for phase 2 |
| Pollard p - 1, Williams p + 1, and ECM | Planned for phase 2 |
| Recognizing combinatorial numbers, and exponents of q-factorials | Planned for phase 3 |
| An audit of RSA public keys | Planned for phase 3 |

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

[Back to project README](../README.md)
