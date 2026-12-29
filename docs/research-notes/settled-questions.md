<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Research questions already settled

[Back to project README](../../README.md)

This page records eleven research questions that are now closed. Eight of them were
measured or worked out far enough to show that the library should not change, and
three closed because the work shipped. Each section says what was asked, what was
measured, and how far the answer really reaches. Read it before you reopen any of
these ideas, because most of the measuring has already been done.

### Exact-size prime generation, now in the library

Issue [#72](https://github.com/gabrielmongefranco/prime-capacitor/issues/72) asked for
a function that builds a prime of exactly the requested number of bits by growing it
from a smaller proven prime, and returns a certificate that the library's own checker
already reads. A certificate is a short record that lets a second program confirm the
number is prime without redoing the search. This one shipped, so the issue closes for
the opposite reason to the rest of the page.

What shipped differs from what the issue proposed. The issue asked for
`build_proven_prime(bit_length, options)` with a seed and a thread count, and asked
that ordered batches give the same result at one thread and at four. The library has
`construct_prime(bits, seed)`, declared in
`include/prime-capacitor/primality-proof.hpp` and implemented in
`src/prime-construction.cpp`, plus the C adapter `pc_construct_prime_decimal` in
`src/c-interface.cpp`. There is no thread count and no options structure, so the
one-thread against four-thread equivalence was never exercised.

The parameters the shipped generator uses, read from the source:

| Parameter | Value in the library |
|---|---|
| Bases for each link | The eight fixed bases 2, 3, 5, 7, 11, 13, 17 and 19 |
| Small-prime sieve | Trial division by every prime below 4,096 |
| Chain step sizes | `(bits + 1) / 2 + 1` at each step, down to a leaf prime of at most 64 bits |
| Supported sizes | 2 bits up to 16,384 bits |
| Self-check | The generator checks its own certificate before returning it |

Two cautions belong with that list. The bases are fixed rather than random, and a
seeded result is meant for repeatable computation, so it is not key material. Secret
key generation would need its own design.

The one timing worth repeating has a limit on it. A 16,384-bit run took 925 seconds to
build, produced a 20,100-byte certificate and took 1.358 seconds to check. The whole
nine-link chain uses 7.5 percent of the checker's work limit. That was a separate
completed run by the second review's prototype. The figure of five to eight minutes
sometimes quoted for a single-threaded C++ generator is an extrapolation, and no
end-to-end C++ generation at
16,384 bits was ever timed.

Two loose ends from the issue live on as their own issues. Threads and batching belong
to [#74](https://github.com/gabrielmongefranco/prime-capacitor/issues/74), and a
guaranteed search window for an exact size belongs to
[#114](https://github.com/gabrielmongefranco/prime-capacitor/issues/114). For how to
call the function, see [the usage guide](../usage.md).

### The Karatsuba square in the Lucas-Lehmer loop, now in the library

Issue [#76](https://github.com/gabrielmongefranco/prime-capacitor/issues/76) asked for the
Lucas-Lehmer loop to use the library's Karatsuba square with one scratch buffer allocated
for the whole run, instead of a schoolbook square every round. It shipped in pull request
[#119](https://github.com/gabrielmongefranco/prime-capacitor/pull/119), so it closes for
the same reason as the exact-size generator above. `passes_lucas_lehmer_test` in
`src/special-forms.cpp` picks the outer threshold by arithmetic kernel, allocates the
product and scratch buffers once outside the loop, calls the Karatsuba square above the
threshold and the schoolbook square below it, and keeps the existing Mersenne reduction
and the subtraction of two. The short-input schoolbook path the issue asked for is still
there.

Three things from the measurement are worth keeping. The sweep ran five blocks of six
paired comparisons at every width, with a prime exponent at each width from 64 to 256
words, and took five median ratios per width. With the portable inner cutoff of 48 words,
all 193 median ratios came out above one, and the smallest was 1.041 times. That minimum
is what makes the claim that the change won at every width mean anything. At 194 words the
median ratio moved from 0.976 to 1.117 once longer windows were used, so a repeat that
measures near parity should use long windows. A timed window gives a residue rather than a
complete proof, so every endpoint was checked against GMP.

One number is still unsettled, and it is a tuning choice rather than open research. The
library ships `repeated_square_karatsuba_threshold_rows = 96` and
`repeated_square_karatsuba_threshold_portable = 64` in `src/big-number-arithmetic.hpp`,
with the inner `karatsuba_square_threshold_words` left at 64. The follow-up study on an
AMD host suggested 224 words for the outer threshold with ADX, 64 without it, and 48 for
the portable inner cutoff. Neither study claimed a value that holds on every processor, so
the shipped values are the ones the release build uses, and the difference is recorded
here rather than treated as a defect. Note also that `PRIME_CAPACITOR_NO_ADX` still uses
the compiler's own 128-bit product, so a build without ADX is not the same as a build with
portable multiplication.

The follow-up harness is only partly reproducible. `experiment-evidence/05-mersenne/`
holds `bench.cpp`, `run.py` and the CSV files, but not the follow-up's `build.sh`,
`build_paired.sh`, `paired.cpp`, `validate.py` or `analyze_validation.py`, nor the third
build mode `PRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY`, the `taskset` run recipe, or the
macro dump that records which multiplication kernel each build selected. Anyone repeating
the sweep has to rebuild those parts.

### A doubled trial stride for Fermat numbers, now in the library

Issue [#99](https://github.com/gabrielmongefranco/prime-capacitor/issues/99) asked the
small-factor search to try half as many numbers for a Fermat number, that is a number
2^(2^j) + 1. It shipped, so it closes for the same reason as the two changes above.

The argument is short. If an odd prime p divides 2^(2^j) + 1, then the order of 2
modulo p is exactly 2^(j+1). For j of at least 2 that order is a multiple of 8, so p is
1 modulo 8, and the supplementary law of quadratic reciprocity then says 2 is a square
modulo p. The order therefore divides half of p - 1, which makes p equal to 1 modulo
2^(j+2). The [orders and power forms](factor-orders-and-power-forms.md) page carries the
same derivation. `plan_search` in `src/power-forms.cpp` pushes twice the order as the
step for base 2 with the plus-one form, and keeps the order itself in every other case.

The condition was later widened, which is
[#131](https://github.com/gabrielmongefranco/prime-capacitor/issues/131). The argument
above never reads the odd part of the exponent: it needs the order of 2 to be a
multiple of 8, and that follows from 4 dividing the exponent alone, because a prime
factor of 2^n + 1 has exactly one more factor of two in its order than n has. So every
exponent that is a multiple of 4 takes the doubled step, not only the powers of two.
That doubled the stride for 2^68 + 1, 2^204 + 1 and the rest, halving their search:
2^68 + 1 up to 2^30 fell from 70.1 to 35.4 milliseconds, and 2^204 + 1 from 87.4 to
43.9, with the same factors found.

Three details are worth keeping.

- The saving is exact rather than statistical. For 2^64 + 1 up to a limit of 2^30, the
  search used to walk 8,388,607 numbers at a step of 128 and now walks 4,194,303 at a
  step of 256. The numbers that survive division by 3, 5, 7, 11 and 13, and so cost a
  modular power, fall from 3,218,008 to 1,609,005. Elapsed time was measured on a shared
  container rather than the project's reference machine, so the candidate count is the
  figure to quote and no timing is recorded here.
- The condition that j be at least 2 is the precondition of the proof, not a reachable
  branch. For j = 1 the number is 5 and its factor 5 is 5 modulo 8, so the stronger
  stride would be wrong there. Every Fermat number with j below 6 is small enough that
  the library factors it outright, so no call through the public interface can reach the
  condition. It is written down because the direct-factoring threshold could move.
- Base 4 and the other powers of two are left on the generic path. 4^(2^j) + 1 is a
  Fermat number too, but the proof above is written about the order of 2, so widening
  the case carries its own proof obligation.

### Parallel screening before the exact neighbor proof

Issue [#66](https://github.com/gabrielmongefranco/prime-capacitor/issues/66) asked
whether several workers could sieve and run a quick base-2 test on candidates at the
same time, with the answers consumed in order so that only survivors reach the exact
proof. Today the library screens one candidate at a time: `search_for_prime` in
`src/big-primality.cpp` sieves a window and then calls `decide_candidate` for each
candidate in turn, and the thread count is passed into the proof rather than into
screening.

Both studies measured it. At 512 bits, one worker took 3.58 milliseconds of elapsed
time and 1.66 milliseconds of processor time; four workers took 2.61 and 2.01, and
tested 24.12 candidates on average instead of 21.60. At 256 bits four workers raised
both elapsed time and processor time. Complete searches came out at 111 to 116
milliseconds with screening in parallel, against 116 without it.

The reason the answer is no is arithmetic rather than a detail of the prototype. Call
f the fraction of a search spent outside the final proof. Even a screen that cost
nothing can speed a search up by at most 1 / (1 - f). The second review measured f at
3.4, 2.2, 1.4, 1.3, 0.2 and 2.2 percent at 192, 256, 384, 512, 1,024 and 1,536 bits.
At 512 bits, f = 0.013 caps the whole gain at 1.013 times. Meanwhile the final proof
already uses the threads, at 3.2 to 3.5 times on four of them.

The ceiling has one gap. It assumes the final proof is routed the same way either
way, so it says nothing about a design where screening changes which proof runs. The
adversarial ordering case was checked and behaved: at one, two and four workers, the
base-2 pseudoprime 318665857834031151167461 came back as the first survivor and was
discarded only after exact checking, with 2^89 - 1 returned second.

A repeat would reopen this only by reporting startup cost, processor time, elapsed
time and wasted work on held-out inputs, with workers reserved for the final proof and
overshoot counted, or by showing that screening changes how the final proof is routed.

### Small-prime removal variants in the elliptic-curve prover

Issue [#71](https://github.com/gabrielmongefranco/prime-capacitor/issues/71) covers two
separate changes to how small primes are divided out of a candidate curve order during
an elliptic-curve primality proof. One prototype divided out the small-prime support of
the cofactor directly. The other raised the stripping bound from 2^20 to 2^22 so that
more candidate cofactors would be admitted. Neither improved any end-to-end result. The
stock path is unchanged: `src/ecpp.cpp` still calls
`small_prime_tree().remove_small_primes(q)` on each candidate order, with
`small_prime_bound` set to `1 << 20`.

On correctness the cofactor-only version is a tie. Across 76 real curve orders it
returned exactly the same residual values as stock, with the same checksum
11198979444294943824.

On speed stock won, but not cleanly. Five pinned timing blocks of 608 removals each had
a median of 0.412 seconds for stock against 0.474 seconds for the alternative, so stock
was about 15 percent faster. An unpinned short run reversed the ranking, which is why
the result counts as unrepeatable rather than as a measured loss. The end-to-end control
on 2^1536 - 1,001,775 was a wash at 8.995 processor seconds for stock against 9.028,
with the same chain and the same certificate size. The raised stripping bound on its own
still returned unknown on 2^1536 - 3453.

The limits here are real. The timing comparison is unstable, and there is a single
end-to-end control at one size. A fair re-test would have to charge the cost of building
the prime product and of every repeated greatest common divisor, including memory,
compare residuals value by value, and then compare checked certificates and time to an
unknown answer under the same work budget. A re-test that did all of that and showed a
repeatable gain would reopen the question.

### A smaller witness bound for the exact Miller-Rabin test

Issue [#80](https://github.com/gabrielmongefranco/prime-capacitor/issues/80) asked for a
smaller limit on the prime bases of the exact Miller-Rabin test, justified by applying a
conditional theorem to a proper divisor of the candidate instead of to the candidate
itself. It was derived twice, built and measured, and then left out on purpose, because
it would make the library's exactness depend on a lemma that no number theorist has
reviewed, no test can confirm such a limit, and the saving is 7 to 13 percent. The
mathematics, the measurements and the four things a future attempt would need are in
[a page of its own](smaller-witness-bound.md). What remains is an outside review of the
lemma rather than repository work, which is why the issue closes rather than staying
open for someone to measure again.

### Exact interval queries for the least prime above an integer

Issue [#83](https://github.com/gabrielmongefranco/prime-capacitor/issues/83) asked
whether the least prime above an integer could be found by halving an interval and
asking an exact prime count, or an exact prime sum, whether any prime lies in the left
half. The comparison used a real library routine rather than a toy one: `count_primes`
and its neighbors in `src/prime-count.cpp` provide the exact prefix counts.

Bisection lost by four to five orders of magnitude. Near 10^7, direct search took 0.509
microseconds, count bisection 3.639 milliseconds and sum bisection 7.827 milliseconds,
over 24.375 queries on average. Near 10^8 the same three were 0.521 microseconds,
22.352 milliseconds and 43.289 milliseconds, over 27.375 queries. On the verified
220-wide gap starting at 47,326,693, where direct search has the most work to do, it
still took 2.71 microseconds against 19.62 and 29.47 milliseconds over 26 queries. To
match direct search, a prefix query would have to cost about 19 nanoseconds.

Two limits are worth stating. The measurement harness refuses inputs above 200,020,000,
so these numbers speak only for inputs up to about 2 x 10^8. More importantly, the
published algorithm behind the idea was never implemented here: its claimed cost is
explicitly asymptotic, no finite operation or memory estimate exists for it, and nothing
in this repository can produce one. The question reopens if somebody publishes a
counting engine with finite estimates over a useful input range. Any such engine would
have to be tested against independently verified prime gaps, and compared with
`next_prime` including the cost of setting the engine up, not just the cost of the
queries.

### A deeper greatest common divisor presieve across a stream of candidates

Issue [#81](https://github.com/gabrielmongefranco/prime-capacitor/issues/81) asked
whether removing candidates with a single greatest common divisor against a large
product of small primes pays once the cost is spread over a whole stream. The library
already screens: `search_for_prime` in `src/big-primality.cpp` marks multiples of every
odd prime below 4,096, and the public `is_prime` tries odd primes below 1,024. The
question was whether going deeper, to 65,536 or to 1,048,576, earns its cost.

The raw file, `experiment-evidence/06-miller-rabin/sieve-overhead.tsv`, holds 60 rows:
three candidate widths by two product sizes by ten observations. The two products are
the two sieve bounds, 94,027 bits for every prime through 65,536 and 1,510,928 bits for
every prime through 1,048,576. Median cost per candidate is 0.022195, 0.025405 and
0.035310 milliseconds for the shallower product at 128, 256 and 512 bits, and 0.390413,
0.367475 and 0.669143 for the deeper one.

Each bound has to be paired with its own yield. Among candidates that already survive
screening to 4,096, extending to 65,536 removes 24.86 percent and extending to
1,048,576 removes 39.87 percent, each being one minus the product of (1 - 1/p) over the
primes that extension adds. Paired that way, a presieve charged to every candidate
loses at every width measured: 13.4, 2.5 and 0.6 percent of a search for the shallower
product, and 253.6, 41.6 and 16.5 percent for the deeper one. To break even the
shallower tier would have to cost under 0.0017 milliseconds a candidate at 128 bits,
0.0036 at 256 and 0.0125 at 512. It costs 0.022, 0.025 and 0.035.

The reason is headroom rather than the price of a division. Everything other than the
proof of the answer is 24.0 percent of `next_prime` at 128 bits, 6.1 at 192, 4.0 at
256, 1.3 at 512 and 1.4 at 768. The proof of the one candidate that turns out to be
prime is the rest, and no screening change reaches it. That is the same arithmetic that
closed [#66](https://github.com/gabrielmongefranco/prime-capacitor/issues/66).

The batch case the issue asks about was not measured, and the answer there is weaker.
Amortizing the product can only lower the cost column, never raise what is saved, so
the figure to compare a batch against is the saving with a presieve that cost nothing:
1.11 percent at 128 bits and 0.32 at 512 for the shallower product, 1.77 and 0.51 for
the deeper one. Those are model estimates for one candidate stream rather than a
ceiling, because the hit fraction is the expected rate for uniform residues rather than
the hits a stream actually has, and the cost charged to a removed candidate is the mean
cost of all rejections rather than of the candidates a presieve removes. An independent
batch replay on other hardware found the shallower product a small win at 512 bits,
worth 0.103 percent of search processor time in 15 of 15 paired blocks, and a loss at
128 and 256.

Anyone building the batch case should know that `batch_gcd_words` does not answer this
question. It gives, for each value, the greatest common divisor of that value with the
product of all the other values in the batch, which is the weak-key problem it cites. A
presieve needs every candidate against one fixed product of small primes. The
`reciprocal_of` and `remainder_by_reciprocal` routines beside it are reusable, but the
product tree and the descent over it would have to be written.

The full measurement, including the tables above and what the earlier analysis got
wrong, is in
[Open research questions on finding and proving primes](open-questions-primes.md).

### Factor extraction from the unit slice of a quadratic cone

Issue [#107](https://github.com/gabrielmongefranco/prime-capacitor/issues/107) proposed
rewriting xy = N as u^2 - v^2 = 4N, treating that as the cone u^2 - v^2 = 4Nz^2, and
asking whether the integer points on the slice z = 1 can be found cheaply enough to
split N.

For odd N the slice is not a new search. Both members of a factor pair are odd, so u
and v are both even. Writing u = 2a and v = 2b turns the slice condition into
a^2 - b^2 = N, which is Fermat's method of differences of squares. The library already
has that search as `fermat_search` in `src/key-audit.cpp`, reached through the public
`find_close_prime_factor`. It filters squares by the moduli 64, 63, 65 and 11, defaults
`fermat_steps` to 2^20 with a cap of 2^32, and its header states the success condition
as |q - p| < sqrt(8 * fermat_steps) * n^(1/4).

The part that is not Fermat's method is the hope of using integer points above the
slice, at z > 1, and a worked counterexample closes it. For N = 15, the point
(19, -11, 2) lies on the cone, since 19^2 - (-11)^2 = 361 - 121 = 240 = 4 x 15 x 2^2.
Dehomogenizing gives (u + v) / (2z) = 8 / 4 = 2 and (u - v) / (2z) = 30 / 4, which is
not a whole number. Any implementation would therefore have to require that 2z divide
both u + v and u - v. A count of rational directions proves nothing on its own, because
every positive rational r gives a direction from (r, N/r), so rational directions are
dense on the cone.

The evidence is exact but small. `FactorIdentities.test_cone_and_integer_slice` in
`docs/research-notes/factor-evidence/factor-identities.py` checks the identities on
small examples and passes. Nothing was timed, nothing was run on a large input, and no
cost comparison against `fermat_search` was made. The question would reopen if someone
showed a way to produce integer points at z > 1 that dehomogenize to whole numbers, at a
cost below `fermat_search` on the same inputs.

### Exact lattice counts in the one-unit hyperbola shell

Issue [#108](https://github.com/gabrielmongefranco/prime-capacitor/issues/108) asked
about counting integer points in the thin shell between xy = N - 1 and xy = N over an
interval. The count is positive exactly when the interval holds a divisor of N, so the
question was whether a fast method for counting points in polyhedra could do it more
cheaply than dividing.

Term by term, the count is trial division. Each term of
sum over d from A to B of floor(N / d) - floor((N - 1) / d) equals 1 exactly when d
divides N, so computing the sum directly does the same work as testing each divisor and
can never beat it. The only escape is to replace the curved shell with straight-sided
regions, and the issue's own tangent bound rules that out near the interesting range.
The bound |h| < x / sqrt(N) evaluates to |h| < 1 at the balanced point x = sqrt(N), so
each piece covers about one column of integers and replaces about one division.
Barvinok's complexity bound cannot simply be quoted here either, because it is stated
for rational polyhedra given by linear inequalities, not for a curved shell.

The evidence is a derivation plus a two-value sanity check.
`FactorIdentities.test_hyperbola_shell` in
`docs/research-notes/factor-evidence/factor-identities.py` checks only that the count is
1 for N = 15 and 0 for N = 17, with x from 2 to 4. No counting oracle was built and
nothing was timed, so the answer rests on the derivation rather than on measurement. It
would reopen if someone built a certified interval-count oracle that beats direct
divisibility on the same endpoints, charged for generating and refining the regions and
for boundary points, and charged for locating and verifying the actual divisor when the
count is positive.

### Square roots from a quadratic-form topograph walk

Issue [#112](https://github.com/gabrielmongefranco/prime-capacitor/issues/112) proposed
walking Conway's topograph of x^2 - Ny^2 in search of a Pell solution x^2 - Ny^2 = 1.
A topograph is a picture of how a quadratic form's values change as the basis changes.
When such a solution is found, x is a square root of 1 modulo N, and gcd(x - 1, N)
splits N whenever x is neither 1 nor minus 1.

The reason the greatest common divisor is a proper factor is worth recording. For odd N,
gcd(x - 1, x + 1) divides 2, so a square root of 1 other than 1 and minus 1 forces
different odd prime powers of N into x - 1 and x + 1.

The walk itself adds nothing. An integral change of basis has determinant 1 or minus 1,
and it multiplies a form's discriminant by the square of that determinant, so every basis
the walk visits carries the same discriminant 4N. Visiting many bases therefore produces
no new arithmetic information, and the only thing that can split N is the Pell solution
the walk eventually reaches. Pell solutions are already the engine of Shanks' square form
factorization, which is a known and analyzed method.

The evidence here is thinner than anywhere else on this page. There is no checked-in
test, no walk was implemented, and no step counts or timings exist. The record holds two
hand-checked cases: N = 15 with (4, 1), where gcd(3, 15) = 3 splits it, and N = 65 with
(129, 16), where 129 is minus 1 modulo 65 and the greatest common divisor returns 1. A
related class-group method was measured at roughly N^(1/4) work on 32- to 80-bit inputs
and is recorded in [the factoring research page](../research-factoring.md), but that is
a different algorithm and counts as a separate baseline, not as evidence for this one.
The question would reopen if someone measured steps to a useful relation against Shanks'
square form factorization on the same inputs and came in below N^(1/4).

### Settled questions at a glance

| Issue | Question | Answer | Conditions to reopen it |
|---|---|---|---|
| [#66](https://github.com/gabrielmongefranco/prime-capacitor/issues/66) | Screen candidates in parallel before the exact neighbor proof? | No. Only 0.2 to 3.4 percent of a search sits outside the final proof, so the ceiling is about 1.013 times at 512 bits, and complete searches were no faster. | A design where screening changes how the final proof is routed, or a repeat reporting startup cost, processor time, elapsed time and wasted work with workers reserved for the proof. |
| [#71](https://github.com/gabrielmongefranco/prime-capacitor/issues/71) | Remove small primes from the cofactor only, or raise the stripping bound to 2^22? | No. Residuals matched on 76 curve orders, stock was about 15 percent faster at a median of 0.412 against 0.474 seconds, the end-to-end control was a wash, and the raised bound proved nothing new. | A re-test that charges the prime-product build and every repeated greatest common divisor, including memory, and still shows a repeatable gain. |
| [#72](https://github.com/gabrielmongefranco/prime-capacitor/issues/72) | Generate an exact-size prime with a transferable certificate? | Yes, and it shipped as `construct_prime`, with fixed bases, a 4,096 sieve bound and sizes from 2 to 16,384 bits. | Nothing. Threads and batching are [#74](https://github.com/gabrielmongefranco/prime-capacitor/issues/74); a guaranteed search window is [#114](https://github.com/gabrielmongefranco/prime-capacitor/issues/114). |
| [#76](https://github.com/gabrielmongefranco/prime-capacitor/issues/76) | Square with Karatsuba and one shared scratch buffer in the Lucas-Lehmer loop? | Yes, and it shipped in pull request [#119](https://github.com/gabrielmongefranco/prime-capacitor/pull/119). All 193 median ratios beat the schoolbook square, the smallest by 1.041 times. | Nothing. Which outer threshold to ship on a given processor is a release tuning choice, not research. |
| [#99](https://github.com/gabrielmongefranco/prime-capacitor/issues/99) | Step by twice the order when searching for factors of a Fermat number? | Yes, and it shipped. Every prime factor of 2^(2^j) + 1 with j of at least 2 is 1 modulo 2^(j+2), so half the candidates can never be factors. For 2^64 + 1 up to 2^30 the candidate count falls from 8,388,607 to 4,194,303. | Nothing for base 2. Widening it to base 4, or to any other power of two, needs its own proof and its own measurement. |
| [#80](https://github.com/gabrielmongefranco/prime-capacitor/issues/80) | Use a smaller witness bound for the exact Miller-Rabin test? | No. Built and measured, then left out, because the exactness would rest on an unreviewed lemma and the saving is 7 to 13 percent. See [the page on it](smaller-witness-bound.md). | A number theorist's review of the containment lemma. |
| [#83](https://github.com/gabrielmongefranco/prime-capacitor/issues/83) | Find the least prime above an integer by bisection on exact prime counts? | No. Bisection lost to direct search by four to five orders of magnitude, and a prefix query would have to cost about 19 nanoseconds to match it. | A published counting engine with finite operation and memory estimates over a useful input range. |
| [#81](https://github.com/gabrielmongefranco/prime-capacitor/issues/81) | Remove candidates with one greatest common divisor against a large product of small primes? | No for an ordinary search. Paired with its own yield, each bound loses at every width measured, from 13.4 down to 0.6 percent of a search for the shallower product and 253.6 down to 16.5 for the deeper one, because everything outside the final proof is at most 24 percent of a search. | An end-to-end measurement of a named workload, with the product build, boundary primes and failed-batch cleanup charged, showing a repeatable gain of a few percent. |
| [#107](https://github.com/gabrielmongefranco/prime-capacitor/issues/107) | Split N from the integer points on the unit slice of the cone u^2 - v^2 = 4Nz^2? | No. For odd N the slice is Fermat's difference of squares, which the library already has, and points above the slice such as (19, -11, 2) for N = 15 dehomogenize to fractions such as 30 / 4. | A cheap way to produce integer points at z > 1 that dehomogenize to whole numbers, beating `fermat_search` on the same inputs. |
| [#108](https://github.com/gabrielmongefranco/prime-capacitor/issues/108) | Count lattice points in the one-unit hyperbola shell instead of dividing? | No. Each term of the count is 1 exactly when d divides N, so it is trial division, and the tangent bound is 1 column at the balanced point. | A certified interval-count oracle that beats direct divisibility on the same endpoints with region building and divisor verification charged. |
| [#112](https://github.com/gabrielmongefranco/prime-capacitor/issues/112) | Produce useful square roots of 1 by walking the topograph of x^2 - Ny^2? | No. Every basis the walk visits has discriminant 4N, so the walk adds no information, and the Pell solution it waits for already drives Shanks' square form factorization. | Measured steps to a useful relation, below N^(1/4), against Shanks' square form factorization on the same inputs. |

### Conclusion

Eight of these eleven questions were answered no, and the library stays as it is. Three
shipped, and their real parameters are recorded above. If you are thinking about any of
them again, start from the last column of the table above, because the rest of the work
has already been done and repeating it will not change the answer. The scripts and raw
measurements behind the numbers live in `experiment-evidence/` for the prime work and
`factor-evidence/` for the factoring work. Three of the sections above have a folder of
their own. Parallel screening before the neighbor proof is
`experiment-evidence/02-neighbors/`, with `cases.tsv`, `measure-cpu.cpp` and the measured
prototype diff in `prototype.patch`. Small-prime removal in the elliptic-curve prover is
`experiment-evidence/03-elliptic-curves/`, whose `study-notes.md` describes the
discriminant ordering and the budgets and whose `results.tsv` holds the per-case verdicts,
timings and certificate sizes. Exact interval queries are
`experiment-evidence/07-intervals/`, where `interval.cpp` drives the direct, count and sum
comparisons and `method.md` gives the input list and the sum-sieve recurrence. The
folder's own [README](experiment-evidence/README.md) explains the column layouts and the
build revision.

### Additional resources

- [Research index](README.md)
- [A smaller witness bound, written up but not used](smaller-witness-bound.md)
- [Seven experiments in finding and proving larger primes](prime-capacitor-research.md)
- [Second review of the seven prime-finding experiments](second-review.md)
- [Second round of questions between the two studies](round-two.md)
- [Experiments on finding and proving large prime factors](prime-factor-research.md)
- [Geometry of factoring](factor-geometry.md)
- [Factoring research in the library today](../research-factoring.md)
- [Usage of the C++ library](../usage.md)

[Back to project README](../../README.md)
