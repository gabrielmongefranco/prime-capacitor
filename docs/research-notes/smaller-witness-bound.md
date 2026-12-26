<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## A smaller witness bound, written up but not used

[Back to project README](../../README.md)

The bounded-base test tries every prime base up to a limit. A smaller limit
would mean fewer bases and a faster test. Two studies derived the same smaller
limit independently, it was built and measured, and the library does **not**
use it. This page records the mathematics, the measurements and the reason, so
that the work is not lost and can be picked up if the open question below is
ever settled. It tracks [issue #80](https://github.com/gabrielmongefranco/prime-capacitor/issues/80).

### Why the library does not use it

Three reasons together, in order of weight.

1. **It would rest on an unreviewed lemma.** The derivation needs one claim
   that no number theorist has checked, stated in full below. The library's
   whole promise is that every answer is exact, and that promise should not
   come to depend on a step that has had no expert eye on it.
2. **No test can confirm it.** The test suite catches a limit that is grossly
   wrong: forcing it down to 5 makes five test programs fail, among them the
   one built from known strong pseudoprimes. It cannot show that a limit is
   right. A limit too small by a modest factor would only reveal itself on a
   composite that passes every base below it, and no such number is known at
   these sizes, so none appears in any test.
3. **The gain is small.** Measured on a 4-core Intel Xeon, "is prime" on a
   prime took 0.089 milliseconds at 65 bits before and 0.078 after, 0.204 and
   0.178 at 96 bits, 0.597 and 0.557 at 128 bits, and 30.3 and 28.2 at 384
   bits. At some sizes the difference is inside the noise. The saving is
   smaller than the drop in the number of bases, because the base-2 test and
   the setup cost the same either way, and above 768 bits APR-CL usually
   answers first in standard mode, so the limit rarely applies there.

A separate public function with the smaller limit was considered and dropped.
The library already offers `is_prime_bounded_base` as a second opinion whose
evidence is *stronger* than the usual path, so a function whose evidence is
weaker would invert that pattern, and a caller who chose this library for
exactness has little reason to trade it for a tenth of the time.

### The mathematics

The limit in use applies the theorem of Lamzouri, Li and Soundararajan to n
itself. The smaller one applies it to a proper divisor of n, which is
smaller, so fewer bases are needed.

Suppose every prime base up to X passes. Then n has no prime factor up to X.
The strong liars of n lie in a proper subgroup of the units modulo some
proper divisor d of n, and that same assumption forces d < n / X. Applying
Theorem 1.1(2) to d gives a witness of at most `(ln d)^2`, which is below
`(ln n - ln X)^2`. So any X with `X >= (ln n - ln X)^2` is enough, and the
smallest such X is the limit. Written as a power of two the test becomes
whole-number arithmetic: the limit is the smallest value of
`max(2^j, bits_limit(b - j))` over j, where `bits_limit(b)` is
`b^2 * ln(2)^2` rounded down, the bound already in the library.

| Input size | Limit in use | Smaller limit | Fewer bases |
|---|---|---|---|
| 65 bits | 2,029 | 1,453 | 28.4% |
| 96 bits | 4,427 | 3,471 | 21.6% |
| 128 bits | 7,871 | 6,464 | 17.9% |
| 256 bits | 31,486 | 28,137 | 10.6% |
| 512 bits | 125,947 | 118,199 | 6.2% |
| 1,024 bits | 503,791 | 486,235 | 3.5% |
| 4,096 bits | 8,060,663 | 7,974,307 | 1.1% |

The two studies published slightly different limits because they solved the
condition in different ways. Working with real numbers, the least X with
`X >= (ln n - ln X)^2` is 1,428.1 at 65 bits, so the limit is 1,429, and the
same calculation gives 3,412 at 96 bits, 6,394 at 128 and 7,970,682 at 4,096.
The table above instead takes the smallest `max(2^j, bits_limit(b - j))` over
whole j, which is what an implementation would compute, so it lands a little
higher. Either form is valid; neither is in the library.

### The step that needs review

Everything above is standard except one claim:

> For every odd composite n of at least 65 bits that is not a perfect square,
> and every X such that n has no prime factor up to X, there is a proper
> divisor d of n with d >= 3,000 such that every strong liar of n lies in a
> proper subgroup of the units modulo d.

The argument runs by cases on the shape of n.

- If a prime p has p^2 dividing n, and n is not p^2 itself, take d = p^2.
- If n = pq for two distinct primes, take d to be the larger of p and q.
- If n has three or more distinct prime factors, take d = pq for two of them.
  When the powers of two in p - 1 and q - 1 differ, every passing base is a
  square modulo the prime with the larger power, and the inverse image of that
  subgroup in the units modulo pq is proper. When the powers agree, use the
  kernel of the product of the two Legendre symbols.

Since every prime factor of n is above X, the first and third cases give
d > X^2, and the second gives d > sqrt(n) >= 2^32 for n of at least 65 bits.
Each is above the 3,000 that Theorem 1.1(2) requires. Two independent
derivations agree, which raises confidence but is not a review.

**Perfect squares have to be excluded.** For n = p^2 the only proper divisor
is p, and the strong liars fill the whole group of units modulo p, so no
proper subgroup exists and the lemma fails. Any implementation must reject a
perfect square by its own square root first. The library does not do that
today, because the limit it uses needs no such step.

### What a future implementation would need

The work was built once and measured, so the shape is known.

1. A whole-number limit function, as above, and a test that it never exceeds
   the limit in use, never grows when the size shrinks, and satisfies the
   inequality that defines it.
2. A perfect-square rejection on the standard path, before the bases run.
3. The limit applied only to "is prime", leaving `is_prime_bounded_base` on
   the published bound so it stays an independent check.
4. The lemma above reviewed by a number theorist, and the exactness page
   updated to say what the answers now rest on.

### Additional resources

- [Research index](README.md)
- [Second review of the seven prime-finding experiments](second-review.md)
- [Second round of questions between the two studies](round-two.md)
- [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/pdf/1309.3595)
- [What makes the library exact](../exact-library.md)

[Back to project README](../../README.md)
