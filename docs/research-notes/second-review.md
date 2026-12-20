<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Second review of the seven prime-finding experiments

[Back to project README](../../README.md)

This page is the second of two independent studies of the same seven ideas for
finding and proving larger primes. The first study is in
[Seven experiments in finding and proving larger primes](prime-capacitor-research.md).
This review repeated that work separately, compared the two sets of results, and
says where they agree, where one found something the other missed, and which
earlier conclusions it had to correct. Read the
[research index](README.md) first if you want the short version and the
decision for each idea.

2026-12-07. Prime Capacitor 0.5.0, built from `main` as of 2026-12-06. Its source differs from commit `b4341a6` only in comments.

### How this review was done

The session was read-only, so I could not compile new C++. Each number below carries one of these labels:

- **measured**: the existing library and its benchmark program, called through the C interface on a 4-core Intel Xeon with ADX and AVX-512 IFMA, one thread unless stated;
- **prototype**: a Python program whose output the library's unmodified checker or an exact test then judged;
- **model**: a statistical model of the ECPP search, or a cost estimate;
- **read**: the source code or a paper.

The first study compiled and timed C++ prototypes for all seven ideas. Where the first study timed a build and I only modelled, the first study's number is the better one.

### 1. Verdicts side by side

| Idea | The first study's decision | This review | Agreement |
|---|---|---|---|
| 1. One power nearly certifies a prime | Opt-in generator for primes with a root of unity | Put the cube-root rule inside the existing Proth test, so `is_prime` gains for every caller; a generator is then a thin optional layer | Same mathematics, different place |
| 2a. Searches recognize special forms | Implement | Implement | Same |
| 2b. Screen candidates in parallel | Leave off | Do not build | Same |
| 3. ECPP finds its next step | Second search with more discriminants after the table fails | Same direction, but it needs class polynomials computed in C++ first, so a later project | Same |
| 4. Grow primes from a proof | Prototype a generator on the existing format | Build the generator; adopt the first study's checker saving | Same |
| 5. Squaring for Mersenne numbers | Karatsuba with reused scratch and a measured crossover | Same | Same |
| 6. Fewer Miller–Rabin bases | Review the new argument before changing the limit | Same; we derived the same lemma and the same limits | Same |
| 7. Skip whole intervals | Keep the paper as a reference | Same | Same |

### 2. What the first study found that I had missed

1. **The checker does a third more work than it needs on a Pocklington step.** Confirmed by reading `check_pocklington_expensive` in `src/certificate-check.cpp`: it computes a^(n−1) and a^((n−1)/q) with two separate calls, although the first is the second raised to the power q. The first study measured 35% less time per step. My prototype used this shortcut when it built certificates, and I never checked whether the checker did. The change needs nothing else: the cheap check P5 has already confirmed that q divides n − 1, the work charge per step does not depend on the arithmetic, and `docs/certificate-format.md` already says "A Pocklington step is one modular power of the same order".
2. **Karatsuba is slower than the current square near the threshold**: 0.93 times at 70 words with the 64-word threshold. The crossover has to be measured, not taken from the existing constant.
3. **The gain just outside the Proth range is large**: 26 to 380 times against the current library for batches of five searches at 128 to 512 bits. I had only looked at the first prime of the family, which never leaves the range (section 3.2).
4. **A real ECPP run with 7,988 more discriminants** proves 2^1536 − 3453, which the library cannot, and at 3,072 bits it finds a 127-step chain but runs out of time building curves. I recounted both of the first study's discriminant sets independently: 7,988 and 1,357 are right, and the library's table is exactly the 1,225 fundamental discriminants with class number up to 16. I also ran the first study's three 1,536-bit inputs on the library as built here (measured): 2^1536 − 3453 is unknown after 0.23 s, and the two controls are proven in 6.0 and 6.3 s with certificates of 81,171 and 99,740 bytes, the same sizes as in the first study's table; 2^3072 − 47 is unknown after 34 s.
5. **An integer-only formula for the smaller base limit** that reuses the library's own function: the least value of max(2^j, B(b − j)) over j.
6. **Smaller points.** Deferring the copy of n − 1 in `decide_proth_number`. Ordinary searches are not slowed by the special-form check (+1.0%, within noise). A GCD presieve costs more than it saves. Bisection with the oracles available today loses to direct search by a factor of 10^4 to 10^5. I read the bisection argument in the preprint (Proposition 8.5, page 28): it keeps S(lo) = S(N) < S(hi), so it does return the least prime above N, as the first study says.

### 3. What this review adds

#### 3.1 Every factor of two in n − 1 costs 5.6 normal squarings in the bounded-base test (read, measured)

The shared, vectorized loop computes base^(odd part of n − 1) only. The remaining squarings, one per factor of two in n − 1, run in `finishes()` (`src/big-primality.cpp`) one base at a time in plain scalar arithmetic. `is_prime` on 512-bit primes n = k·2^m + 1 with k too large for the Proth test:

| m (factors of two in n − 1) | 1 | 32 | 64 | 128 | 170 | 200 | 250 |
|---|---|---|---|---|---|---|---|
| Time | 87.9 ms | 113.2 ms | 138.7 ms | 191.4 ms | 221.5 ms | 251.8 ms | 281.6 ms |
| Ratio | 1.00 | 1.29 | 1.58 | 2.18 | 2.52 | 2.86 | 3.20 |

The times fit a straight line in which one tail squaring costs 5.6 shared squarings. This is why the current library is so slow on the first study's inputs just outside the Proth range, and why 3·2^534 + 1 took 580 ms in a search.

A fix that needs no new vector code: give the shared loop the exponent (n − 1)/2^t instead of the odd part, for a small t such as 8. Only the last t − 1 squarings then run per base. A value of 1 at that point cannot be judged, so that base is repeated the present way; for a prime n this happens for about one base in 2^t. The answer is the same in every case. Not built yet. Once the Proth range is widened (section 5.1) it still matters for m below a third of the bits, where the table shows up to 2.5 times.

#### 3.2 A search from the start of the family never leaves the classical Proth range (prototype)

First prime N = k·2^m + 1 with N = 5 (mod 12), sieving k by the primes below 2^16:

| m | 64 | 128 | 256 | 512 | 1,024 | 2,048 | 3,072 | 4,096 |
|---|---|---|---|---|---|---|---|---|
| k of the first prime | 25 | 130 | 130 | 202 | 826 | 1,066 | 2,068 | 502 |
| Modular powers before it | 2 | 10 | 4 | 9 | 41 | 58 | 111 | 25 |

k stays below 2^12, so Proth's theorem already proves every one of these, and the divisor check is never used. This answers the first study's open question about how many candidates the sieve leaves. A generator therefore needs no new test. The new test matters for numbers that somebody else supplies, which is why I would put it inside `decide_proth_number`.

#### 3.3 Composites that pass the single power are easy to build at library sizes (prototype)

The first study's example is 3281 = 17 × 193. Products (1 + u·2^m)(1 + 2u·2^m) of two primes pass the power for the base the library would choose about once in ten: 7 of 72 such products did, at 72 to 114 bits. The smallest is 2377351727150467645441 = (1 + 2055·2^24)(1 + 4110·2^24), base 7. A widened test without the quadratic check would call all seven prime, so they are ready negative test vectors.

I also ran the rule with the library's choice of base (the smallest odd prime with Jacobi symbol −1) over every odd k < 2^(2m) for m = 3 to 10: 699,040 numbers, 0 wrong answers, 73,627 primes proven by the new part of the rule and 2 composites caught by the quadratic check.

#### 3.4 A model of the ECPP search that predicts both studies' observations (model)

A level of b bits has, on average, (expected candidate curve orders) × e^γ × ln(2^20) / ln(2^b) usable curve orders. The expected number of candidate orders comes from the class numbers: 141.80 for the library's table, 196.45 with the first study's small expansion, 369.15 with the large one. The average is 5,051/b for the library's table.

| Bits | Usable orders per level, table today | Small expansion | Large expansion |
|---|---|---|---|
| 1,536 | 3.29 (empty level 3.7%) | 4.56 (1.1%) | 8.56 (0.0%) |
| 2,048 | 2.47 (8.5%) | 3.42 (3.3%) | 6.42 (0.2%) |
| 3,072 | 1.64 (19.3%) | 2.28 (10.3%) | 4.28 (1.4%) |
| 4,096 | 1.23 (29.1%) | 1.71 (18.1%) | 3.21 (4.0%) |
| 8,192 | 0.62 (54.0%) | 0.85 (42.6%) | 1.61 (20.1%) |
| Average falls to 1 at | 5,051 bits | 6,998 bits | 13,150 bits |

Share of proofs that complete a chain in a simulated depth-first search (3,000 trials per cell; each step removes 8 + Exp(16) bits, which matches the 59 to 71 steps the first study saw at 1,536 bits and 127 at 3,072; at most 16 backtracks; time is not modelled):

| Bits | Table today | Small expansion | Large expansion |
|---|---|---|---|
| 1,024 | 99.4% | 99.8% | 100% |
| 1,536 | 96.1% | 98.8% | 100% |
| 2,048 | 89.1% | 95.9% | 99.8% |
| 3,072 | 65.6% | 86.5% | 98.5% |
| 4,096 | 3.1% | 63.7% | 94.9% |
| 6,144 | 0% | 0% | 82.9% |
| 8,192 | 0% | 0% | 2.5% |

What this matches:

- The library's documented rates: 10 of 10 at 1,024 bits, 9 of 10 at 1,536, 7 of 10 at 2,048, usually unknown above about 3,000.
- the first study's three results on 2^1536 − 3453, which fails at the first level. The model's chance that each variant still fails there: 28% for the small expansion (it failed), 72% for the bound raised to 2^22 (it failed), 0.5% for the large expansion (it proved the number).
- the first study's 3,072-bit run: with the large table a chain exists, so the limit that remains is time per step.

What it adds: with the library's table the limit of 16 backtracks is what stops 4,096-bit proofs (3% completes, 37% with 256 backtracks); with the first study's large table the backtrack limit matters again only from about 8,192 bits (2.5% with 16, 64% with 256). The figures at 3,072 and 4,096 bits for today's table depend on how a backtrack is counted; a stricter count gave 49% and 0.3%.

#### 3.5 The smaller base limit also holds from 65 bits, where it saves the most (read)

The first study's version needs X ≥ 3,000 (or 1,500 with an extra argument) so that the divisor d is at least 3,000. In the third case of the lemma (three or more distinct prime factors), take d = pq in both sub-cases; when the powers of two in p − 1 and q − 1 differ, use the subgroup of units that are squares modulo the prime with the larger power. Then d > X² in the first and third cases and d > √N ≥ 2^32 in the second, so d ≥ 3,000 holds for every N of 65 bits or more without a floor on X. The saving is 26.6% of the bases at 65 bits and 20.4% at 96 bits, where the floor would leave none.

Our limits agree exactly wherever both reports give one (6,394 at 128 bits, 27,959 at 256, 117,797 at 512; 833, 3,051 and 11,115 bases). I also checked all 2,179 odd composite non-squares below 6,000 for the containment, and every maximal subgroup modulo every prime below 3,000 for the least prime outside it.

#### 3.6 Proven primes at the format's maximum size (prototype)

My prototype is deterministic and written in plain Python without GMP. Every certificate was accepted by the unmodified checker, and a certificate with one altered q was rejected with `pocklington_failed`.

| Bits | Links | Certificate | Check time | Build (Python) | Library ECPP on the same number |
|---|---|---|---|---|---|
| 256 | 3 | 460 B | 0.2 ms | 0.19 s | prime, 0.0 s, 2,308 B |
| 512 | 4 | 805 B | 0.2 ms | 0.25 s | prime, 0.3 s, 10,299 B |
| 1,024 | 5 | 1,458 B | 0.6 ms | 0.36 s | prime, 1.4 s, 37,424 B |
| 2,048 | 6 | 2,727 B | 3.1 ms | 1.28 s | prime, 18.5 s, 134,364 B |
| 3,072 | 6 | 3,953 B | 9.3 ms | 5.19 s | unknown after 5.6 s |
| 4,096 | 7 | 5,230 B | 21.2 ms | 5.13 s | unknown after 3.2 s |
| 8,192 | 8 | 10,199 B | 168 ms | 95.7 s | not run |
| 16,384 | 9 | 20,100 B | 1,358 ms | 925 s | not run |

The first study's 16,384-bit attempt stopped at its time limit, so the last row is new. Certificate sizes agree with the first study's to within 1%.

My 16,384-bit run was lucky. A link of N needs ln N / (e^γ · ln B) modular powers on average when h is sieved by the primes below B. With B = 2^16 that is 72 at 2,062 bits, 144 at 4,108, 288 at 8,200 and 575 at 16,384; my run needed 50, 55, 243 and 94. The library's own note puts one modular power at 0.8 s at 16,384 bits, so a C++ generator should take 5 to 8 minutes on one thread at that size, which fits the first study's attempt stopping at 180 s. The whole 9-link chain uses 7.5% of the checker's work limit.

#### 3.7 How much the search fix is worth, and why parallel screening cannot pay (measured)

| Number | Bits | `is_prime` | `next_prime(n − 1)` | Ratio |
|---|---|---|---|---|
| 2^89 − 1 | 89 | 3.4 µs | 187.9 µs | 55 |
| 2^127 − 1 | 127 | 4.0 µs | 556.0 µs | 138 |
| 2^521 − 1 | 521 | 31.8 µs | 112.7 ms | 3,545 |
| 2^1279 − 1 | 1,279 | 219.1 µs | 3.29 s | 15,028 |
| 3·2^189 + 1 | 191 | 8.7 µs | 11.4 ms | 1,299 |
| 3·2^534 + 1 | 536 | 52.7 µs | 579.9 ms | 11,013 |

`previous_prime(n + 1)` gives the same times within 2%. From 2^4423 − 1 up, the search falls to the bounded-base test (hours by estimate) while `is_prime` takes 5 ms.

In an ordinary search, the proof of the final answer is nearly all of the time. The share spent on everything else was 3.4% at 192 bits, 2.2% at 256, 1.4% at 384, 1.3% at 512, 0.2% at 1,024 and 2.2% at 1,536 (1 to 30 searches per size). The proof itself already uses the threads: from 256 bits up, 4 threads gave 3.2 to 3.5 times. Screening candidates in parallel can only shrink those few percent, which is what the first study's prototype then showed.

#### 3.8 Two facts about the special-form code (read, measured)

- The Proth power (`power_is_minus_one`) uses the schoolbook Montgomery arithmetic at every size. `power_modulo` switches to `LargeMontgomery` from 192 words, where the library's own table shows 0.99 down to 0.70 of the time. Not measured for Proth numbers yet.
- The Lucas–Lehmer loop costs 0.22 ns × words² per round at every size from 35 to 1,348 words on this Intel machine (0.85 ms for p = 2,203, 5.1 ms for 4,423, 54 ms for 9,941, 437 ms for 19,937, 4.75 s for 44,497, 34.4 s for 86,243). The first study's ratios apply on top of this baseline.

### 4. Corrections to my first conclusions

1. I wrote that idea 1 brings "no speed gain for existing functions". That holds for the first prime of the family and is wrong for numbers just outside the Proth range supplied by a caller, where the first study measured 26 to 380 times.
2. My cost estimate for Karatsuba in the Lucas–Lehmer loop was too optimistic: 1.6 times at 256 words and 3 times at 1,348. The first study measured 1.45 at 312 words, 1.70 at 696 and 2.23 at 1,348. Use the first study's figures.
3. I assumed that class numbers up to 64 would multiply the supply of curve orders by 3.75. That would need every such discriminant. The first study's set stops at |D| = 50,000 and multiplies it by 2.64 (computed exactly).
4. I wrote that transform-based squaring cannot beat Karatsuba below 131,072 bits. That is an estimate for exact integer transforms only, and neither study measured it. A floating-point transform would be much faster at these sizes, but the library would need a proven bound on its rounding error to keep its answers exact.

### 5. Results by idea

#### 5.1 Idea 1

The mathematics is right, and the verdict on each number needs no hypothesis. I would implement it as a wider Proth test: for N = k·2^m + 1 with F = 2^m and k < F², after a^((N−1)/2) = −1, N is composite exactly when T = k div F is at least 1 and (k mod F)² − 4T is a perfect square. This is the first study's "quadratic check" and the cube-root method of Brillhart, Lehmer and Selfridge. I could not open that paper to confirm a theorem number. Evidence: sections 3.2 and 3.3, and the first study's timings.

#### 5.2 Idea 2

Implement the special-form check in searches (section 3.7). Do not build parallel screening.

#### 5.3 Idea 3

The prover fails because it runs out of usable curve orders, not because single steps are slow (section 3.4). The first study's large table fixes the supply up to about 6,000 bits. After that, the time per step at 3,072 bits and above is the next limit, as the first study's unfinished run shows. Shipping this needs class polynomials computed inside the library, because the prototype calls the Python generator while it runs.

#### 5.4 Idea 4

Works end to end with the existing format (section 3.6). The first study's seeded generator and my deterministic one differ only in how h is chosen. Add the first study's checker saving (section 2, point 1).

#### 5.5 Idea 5

Use Karatsuba in the Lucas–Lehmer loop with scratch allocated once and a measured crossover. The loop cannot call the existing Karatsuba square today because it is local to `src/big-number-arithmetic.cpp`, and the exported `square()` allocates on every call.

#### 5.6 Idea 6

Bases today and with the smaller limit (the least X with X ≥ (ln N − ln X)²):

| Bits | Limit today | Smaller limit | Bases today | Bases then | Fewer |
|---|---|---|---|---|---|
| 65 | 2,029 | 1,429 | 308 | 226 | 26.6% |
| 96 | 4,427 | 3,412 | 602 | 479 | 20.4% |
| 128 | 7,871 | 6,394 | 993 | 833 | 16.1% |
| 256 | 31,486 | 27,959 | 3,388 | 3,051 | 9.9% |
| 512 | 125,947 | 117,797 | 11,816 | 11,115 | 5.9% |
| 767 | 282,645 | 269,506 | 24,651 | 23,606 | 4.2% |
| 4,096 | 8,060,663 | 7,970,682 | 543,589 | 537,936 | 1.0% |

Two independent derivations agree, which raises confidence but is not a review. Perfect squares must be rejected directly, because for N = p² no proper divisor works. The published 0.8 constant cannot be used: it is asymptotic, and the arXiv version notes that an error in an earlier lemma changed the asymptotic constants.

#### 5.7 Idea 7

Read from the preprint itself: "Exact prime counting and deterministic prime finding in time N^o(1)", Jiayan Ni, dated November 21, 2026. The abstract says the theorems "are asymptotic statements, not practical algorithms" and that they rest on "the subexponential counting algorithm behind the recent refutation of the Exponential Time Hypothesis". No code follows from it today.

### 6. Suggested order of work

1. Searches use the special-form tests.
2. Karatsuba in the Lucas–Lehmer loop, with the crossover measured on two kinds of processor.
3. One power less per Pocklington step in the checker.
4. The wider Proth test.
5. The proven-prime generator, if the owner wants the new interface.
6. Shared tail squarings (section 3.1), kept only if a build confirms the gain.
7. Hold: the smaller base limit (needs a reviewer) and more discriminants for ECPP (needs class polynomials in C++).

### 7. Questions for the first study

1. Can you confirm section 3.1 with a profile of stock `is_prime` on 223·2^512 + 1 (time inside `finishes`)?
2. In your 3,072-bit ECPP run, how did the 220 CPU seconds divide between the descent, the polynomial generator and root finding? The model says the supply of chains is no longer the limit with your large table.
3. Does your Karatsuba crossover hold with the portable multiplication loop (`PRIME_CAPACITOR_NO_ADX`)? The library's own table puts the best square threshold at 80 to 96 words with ADX and 40 to 48 without.
4. Is the cap of 257 on the Proth base search in your neighbor patch needed? `is_prime` has none.
5. Do you agree that d = pq in the third case of the lemma removes the floor on X (section 3.5)?
6. A test of the model: with your large table and no time limit, about 95% of random 4,096-bit primes and about 83% of 6,144-bit primes should complete a chain within 16 backtracks, and about 2% of 8,192-bit primes.
7. How many modular powers did the last link of your 16,384-bit chain run before the 180 s limit? Section 3.6 predicts about 575 on average with a sieve to 2^16.

[Back to project README](../../README.md)
