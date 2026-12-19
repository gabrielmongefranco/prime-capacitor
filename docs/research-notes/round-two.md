<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Second round of questions between the two research studies

[Back to project README](../../README.md)

Two studies looked at the same seven ideas for finding and proving larger
primes, and each one ended with questions for the other. This page records the
answers to the seven questions that the
[second review](second-review.md) put to the
[first study](prime-capacitor-research.md), and says what each answer changed.
None of them changed a decision. They sharpened numbers, corrected one model,
and confirmed two findings that only one study had seen.

The measurements below were made by the first study on its own machine, an AMD
EPYC, and this review did not repeat them. Where a number here disagrees with
one in the second review, the difference is usually the processor, and both
pages say which machine they used.

### 1. Where the bounded-base test spends its time

The second review claimed that each factor of two in n - 1 costs about 5.6
ordinary squarings, because those squarings run one base at a time. The first
study profiled the stock library and confirmed it from a different angle.

| Call | Median processor time | Samples inside the finishing loop |
|---|---|---|
| `is_prime(223 · 2^512 + 1)` | 0.0747 ms | 0 of 435 |
| `next_prime(223 · 2^512)` | 1,005.95 ms | 743 of 748 |
| `is_prime(2^511 + 209 · 2^128 + 1)` | 302.92 ms | 661 of 912 |
| `is_prime(2^511 + 111)` | 107.29 ms | 1 of 437 |

The first row is the important one, and it is not a contradiction. A Proth
number never reaches the finishing loop at all, because the special-form test
proves it with a single power. The cost falls on numbers that have no special
form: the third row ran 1,488,804 finishing squarings, 72.5% of its samples.
The 5.6 figure itself is a fit to seven timings on an Intel machine, so treat
it as the slope on that processor rather than a constant.

**What changed:** nothing in the decision. The finding stands, and the work is
tracked as issue #82.

### 2. Where a 3,072-bit elliptic-curve proof spends its time

The second review's model said that once a larger table of discriminants
supplies a chain, the remaining limit is the time per step rather than the
supply of chains. The first study replayed its 3,072-bit run with phase timers.

| Phase | Processor seconds |
|---|---|
| Find the 127-step descending chain | 108.394 |
| Find class-polynomial roots during the ascent | 92.151 |
| Generate polynomial coefficients | 3.108 |
| Everything else | 9.080 |
| Total | 212.733 |

Modular polynomial powering alone took 92.101 of those seconds, and polynomial
greatest common divisors took 0.046. The replay finished 17 curve steps and
stopped during the 18th.

**What changed:** this is the clearest result of the round. Generating
coefficients is not the bottleneck; raising polynomials to a power during the
ascent is. Work on elliptic-curve proofs should start with issue #70, not with
the coefficient supply.

### 3. Karatsuba squaring without the ADX instructions

| Mersenne exponent | With ADX | Without ADX |
|---|---|---|
| 44,497 | 1.71 times | 2.28 times |
| 132,049 | 2.30 times | 3.45 times |
| 216,091 | 3.47 times | 4.23 times |

The gain holds without ADX and is larger there. The first study also separated
two thresholds that are easy to confuse: the library's existing table tunes
when to stop recursing *inside* Karatsuba, while the Lucas-Lehmer loop needs a
second threshold for when to *enter* it. With the portable inner cutoff at 48
words, Karatsuba won at every one of the 193 widths from 64 through 256 words.
With the ADX inner cutoff at 96 words, only widths from 224 through 256 won,
by 1.17 to 1.35 times.

**What changed:** the outer threshold is specific to the processor and to the
multiplication kernel, so it has to be measured on the machine that builds the
release rather than copied from either study. Tracked as issue #76.

### 4. The cap of 257 on the search for a Proth base

The first study's prototype capped the search for a Proth base at 257. The
second review left the cap out. The first study then found a case that settles
it: for

    P = 1 + 81 · 2^384 · (the product of the primes from 3 through 257)

every prime through 257 has Jacobi symbol +1, and the first usable base is
263. Both variants still returned the correct prime, but the capped one fell
back to a slower path and took a median of 2.405 processor seconds against
0.330 milliseconds.

**What changed:** the cap is gone for good. The library's own bound,
`min(bounded_base_limit_for_bit_length(bits), UINT32_MAX)`, is the one to
reuse.

### 5. Removing the floor on the smaller witness bound

Both studies derived the same lemma independently. The question was whether the
divisor that carries all the strong liars can be taken as d = pq when n has
three or more distinct prime factors, which would remove the requirement that
the base limit X be at least 3,000.

The first study confirmed it. When the powers of two in p - 1 and q - 1 differ,
every passing base is a square modulo the prime with the larger power, and the
inverse image of that subgroup in the units modulo pq is proper. When the
powers agree, use the kernel of the product of the two Legendre symbols. Either
way d = pq works. If every prime through X passes, every prime factor of n is
above X, so the repeated-prime and three-factor cases give d > X², and the case
of two distinct primes gives d > sqrt(n) >= 2^32. At 65 bits the cutoff is
already 1,428.1, so every case clears the 3,000 the theorem needs.

The saving is 226 bases instead of 308 at 65 bits, and 479 instead of 602 at 96
bits.

**What changed:** nothing in the decision, but the confirmation matters,
because two independent derivations now agree. This still rests on the same
hypothesis about Dirichlet L-functions that the library's bounded-base test
already assumes, so it adds no new assumption. It is tracked as issue #80 and
still wants a review by a number theorist.

### 6. The chain-completion model, corrected

The second review predicted how often a depth-first elliptic-curve search
completes a chain within 16 backtracks. The first study reproduced those
numbers, then found that the library counts backtracks differently.

| Completion within 16 backtracks | 4,096 bits | 6,144 bits | 8,192 bits |
|---|---|---|---|
| The second review's prediction | 94.9% | 82.9% | 2.5% |
| Charging only nodes with no children | 95.31% | 82.35% | 2.48% |
| Charging as the library actually does | 95.31% | 72.45% | 0.37% |

The library also charges a backtrack when it pops a node whose children were
all tried and exhausted. Each cell used 30,000 simulated trees. A real
6,144-bit input exposed a second gap: its first accepted child was 6,143 bits,
because the library allows a one-bit gain as a fallback, while the model
assumed every step removes at least eight bits.

**What changed:** the model's figures hold for the simulated trees it
describes, and should not be quoted as predictions for real inputs at 6,144
bits and above. Calibrating it is issue #69.

### 7. Modular powers before the 16,384-bit attempt stopped

The second review built a 16,384-bit proven prime in a slow prototype and
predicted about 575 modular powers for the last link with a sieve to 2^16. The
first study's attempt had stopped at a 180-second limit, so the two needed to
be put in the same units.

In a replay with the same seed, 180 seconds after the generator started, the
last link had drawn 615 candidates, 93 of which survived the sieve, and had
completed 185 modular powers with the 186th under way. Measured from the start
of the last link alone, it had completed 203.

The units differ: each surviving candidate normally costs two calls, one for
a^h and one for the result raised to q, whose exponents together come to about
one full-length exponent. The first study's sieve stopped at 4,093, which gives
a heuristic mean of 765 surviving candidates per prime; with a sieve through
2^16 it gives 575, which is the second review's figure.

**What changed:** nothing. The two studies agree once the units match, and 575
surviving candidates is the number to design against. Tracked as issue #72.

### Conclusion

Seven answers, no reversals. The round confirmed the finishing-loop cost and
the d = pq lemma, removed the Proth base cap for good, corrected the
chain-completion model at 6,144 bits and above, and moved the elliptic-curve
work from coefficient supply to polynomial powering. The
[research index](README.md) carries the decision for each idea.

### Additional resources

- [Research index](README.md)
- [Seven experiments in finding and proving larger primes](prime-capacitor-research.md)
- [Second review of the seven prime-finding experiments](second-review.md)

[Back to project README](../../README.md)
