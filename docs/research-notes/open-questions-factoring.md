<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Open research questions on factoring

[Back to project README](../../README.md)

Factoring is a later phase of this project. Several of the ideas below are now in the
library and the rest are unbuilt; the evidence column of
[the table at the end of this page](#issue-status-and-prerequisites) says which is
which, issue by issue, and is the one place that count is kept. The section for
[#86](https://github.com/gabrielmongefranco/prime-capacitor/issues/86) also records what
was built and what it cost. This page records what each factoring issue adds on top of
the four factoring reports: the proofs that were only sketched there, the worked
examples, the exact
costs, the work that has to come first, and the parts nobody has measured. Read it
when you are about to pick one of these issues up, so you start from what is already
settled instead of rediscovering it.

### Scope of this page

The four reports are the place to read an idea's background. The
[factoring report](prime-factor-research.md) covers the leftover-factor and seed
work, [curve experiments](factor-curve-experiments.md) covers the elliptic-curve
methods and the factor certificate,
[orders and power forms](factor-orders-and-power-forms.md) covers certified orders
and numbers given by a formula, and
[the geometry of a factor pair](factor-geometry.md) covers the analytic and
geometric methods. This page does not repeat them. Where a point is already on one
of those pages, there is a link instead.

A cofactor is the part of a number that is left once the factors found so far have
been divided out. The greatest common divisor of two numbers, written `gcd` here, is
the largest number that divides both.

Each issue below, and the table at the end, carries one of these labels for how
strong its evidence is.

- Measured: somebody ran it and recorded numbers.
- Prototyped: the mathematics is checked by a small program, with no timing.
- Derived only: the mathematics is proved on paper, with no program and no timing.
- Speculative: the idea rests on published work that nobody here has tried.
- In the library: the idea is built, and the row is kept so it is not lost.

### Cofactors and divisors that appear on the way

#### Issue #86: proving a leftover factor of known shape

[#86](https://github.com/gabrielmongefranco/prime-capacitor/issues/86) would let a
leftover Mersenne or Proth factor reach the fast test built for that shape, instead
of being reported as unknown. Both tests are short to state. For an odd prime
exponent `p`, the Lucas-Lehmer residue after `p - 2` rounds decides `2^p - 1`. For a
Proth number `N = 1 + k * 2^m` with odd `k < 2^m`, any base `a` with
`a^((N - 1) / 2)` congruent to `-1` modulo `N` proves `N` prime. The issue states
that both routes can be built from arithmetic the library already has.

The [factoring report](prime-factor-research.md) gives the first set of timings for
the `3 * M9941` example. The saved rerun's three standalone processor samples,
recorded in `factor-evidence/factor-baseline.txt`, were 88.165, 99.785 and 90.868
milliseconds, with a median of 90.868. That median is
about 26 percent above the first run's, so neither figure should be used as a
baseline on its own. The failing factoring call itself took 32.698 milliseconds of
processor time and 32.866 milliseconds of elapsed time, and returned 3 as prime and
`M9941` as unknown. The whole job would therefore cost about 125 milliseconds at the
rerun's median. The options used were a trial bound of 1,048,576, 20 search digits,
a proof budget of 9,941 bits and a single thread.

The reason the library gave up was in `work_on` in `src/big-number-theory.cpp`,
which tested `bits > maximum_tested_cofactor_bits` and returned an unknown status
before it ever read the caller's proof budget. That limit is 8,192, set in
`include/prime-capacitor/number-theory.hpp`. The same worker already reasoned about
Mersenne numbers in one place: a part that passes base 2 but exceeds the proof
budget is retested to base 3, because every composite `2^p - 1` passes the base-2
test. That path sits below the 8,192-bit gate, so `M9941` never reached it.

**What was built.** `work_on` now has one more branch, placed between the
perfect-power step and that gate. A part larger than
`maximum_tested_cofactor_bits` but within `maximum_proof_bits` is offered to
`detail::decide_special_form`, the same pair of deciders that `is_prime` already
uses. Each decider checks the shape of the number itself and answers only when it
can prove the answer, so a part of any other shape falls through to the unchanged
unknown path. A part proven composite there is settled rather than searched,
because `search_for_factor` is built for parts of at most 8,192 bits. With the
default proof budget of 1,024 bits the branch can never fire, so the default
answers did not move.

**What it cost, measured on one container with a Release build of the library
before and after the change.** These numbers come from a shared cloud machine, not
the project's reference Xeon, so read the ratios rather than the absolute times.

| Input | Proof budget | Before | After |
|---|---|---|---|
| `3 * M9941` | 9,941 bits | 0.022 s, unknown | 0.064 s, prime |
| `3 * M9941` | 9,940 bits | 0.017 s, unknown | 0.017 s, unknown |
| `3 * M9941` | default, 1,024 bits | 0.017 s, unknown | 0.017 s, unknown |
| `7 * M9689^2` | 9,689 bits | 0.019 s, unknown | 0.066 s, prime, exponent 2 |
| `3 * M8209` | 9,000 bits | 0.016 s, unknown | 0.046 s, composite |
| `5 * (2^8192 + 1)` | 9,000 bits | 0.016 s, unknown | 0.102 s, composite |
| `3 * (13011 * 2^8200 + 1)` | 8,214 bits | 0.016 s, unknown | 0.107 s, prime |
| `3 * (13011 * 2^8200 + 1)` | 8,213 bits | 0.016 s, unknown | 0.016 s, unknown |
| `M4423 * M4253 * M2281` | 131,072 bits | 0.017 s, unknown | 0.017 s, unknown |
| `3 * M10007` | 10,007 bits | 0.017 s, unknown | 0.017 s, unknown |

The last two rows are the guards. A number of neither shape costs nothing extra
even with the largest budget, and `2^10007 - 1` loses its shape to the small
factor 240,169, so what is left stays unknown.

The test matrix the issue proposed is in `tests/test-big-number-theory.cpp`, in
`check_special_form_parts`, with one case for each row above, and in
`tests/test-c-interface.c`, in `test_special_form_parts`, which runs the same path
through the C interface at 9,689 and 9,688 bits. Evidence: measured and built.

#### Issue #87: keeping a divisor found during a primality check (in the library)

[#87](https://github.com/gabrielmongefranco/prime-capacitor/issues/87) is built. The
strong test to base 2 that `factor` uses to screen a part now keeps the divisor that
its own squaring step exposes, and the factoring worker splits the part with it
before any search. The notes below are what the work found; they correct two claims
that were written before it. The
[factoring report](prime-factor-research.md) gives the 121-bit example. The general
identity behind it is short: for odd `N`, `N` divides `(x - 1)(x + 1)` and
`gcd(x - 1, x + 1)` divides 2, so a residue `x` that is neither `+1` nor `-1` spreads
the odd prime powers of `N` across the two sides and `1 < gcd(x - 1, N) < N`.

The honest limit is that most Miller-Rabin failures produce no nontrivial square
root of 1 at all. Those still prove the number composite but give no divisor. The
counts, taken while the work was done and reproducible from the definition of the
test:

- Of the 421,502 odd composites below 10^6, 421,257 fail the Fermat test to base 2
  and so can never expose a square root of 1. Of the 245 that are Fermat
  pseudoprimes to base 2, 46 pass the strong test, 96 expose a root inside the loop
  of squarings, and 103 expose one only on the squaring that follows the loop. Every
  base-2 Fermat pseudoprime that fails the strong test gives a divisor, which is what
  the identity predicts, but only about half of them give it without that last
  squaring, which is why the library takes it.
- Of 20,000 random odd 128-bit numbers with no factor below 2^20, 5,579 are prime and
  none of the 14,421 composites exposed a root. At that size the divisor is a windfall
  on a path that has already failed, not a factoring method.
- Of the first 300 Carmichael numbers of Chernick's form above 2^64, 42 pass the
  strong test to base 2 and all 258 that fail it expose a root inside the loop.

The negative baseline used a trial bound of 1,048,576, a proof budget of 1,024 bits
and no elective factor search. That call cost 2.026 milliseconds of processor time
and returned the single composite part
1772303994379887830538409413707126101. A separate exact primality call on the same
fixture cost 14.5 microseconds. The same call on the machine the work was done on,
with a release build, took 1.81 milliseconds before the change and 1.80
milliseconds after it, and now returns the two primes 768614336404564651 and
2305843009213693951. With the default search switched on, the same call fell from
131 milliseconds to 1.8 milliseconds, because the split arrives before the search
starts. Reproduce the identity by running the test
`test_m121_square_root` from
`docs/research-notes/factor-evidence/factor-identities.py`. It asserts that
`N - 1 = 4d` with `d` odd, that `2^d` is `2^61`, that `(2^61)^2` is 1, and that the
two greatest common divisors multiply back to `N`.

Three practical points sit outside the report. The residue is held in Montgomery
form, a representation that speeds up repeated multiplication, so it has to be
converted back before any greatest common divisor is taken. Each proposed divisor
is verified by division before both parts go to the existing worker. The pattern came
from `factor_from_base` in `src/big-modular.cpp`: square into a separate buffer,
convert the previous value out of Montgomery form when the new one is 1, take the
greatest common divisor, and treat a trivial result as an internal defect. The cost
is one extra buffer and one copy per squaring, and only for a caller that asks for a
divisor. One detail does not carry over: `factor_from_base` swaps its two buffers,
while the screen copies the square back instead. It has to, because the sink needs
the residue that was squared, so the square goes to the second buffer and is copied
back once that residue has been read, which leaves `value` the same vector the
caller handed in. The buffer that lanes alias is a separate matter: `finishes_shared`
is handed `values[lane]` while `lanes[lane]` points into it, so that path cannot
exchange buffers at all.

An earlier version of this section said that the shared-tail work from issue
[#82](https://github.com/gabrielmongefranco/prime-capacitor/issues/82) hides the
residue. Reading the code settled it the other way. The screen this issue is about,
`passes_base_2` in `src/big-primality.cpp`, raises 2 over the odd part and calls
`finishes` directly, so it never uses the shared exponent, whatever the number of
factors of two in `N - 1`. On the path that does use it, `finishes_shared` already
raises the base over the odd part again whenever its shift is not zero, so the tail
that `finishes` runs sees the whole sequence there too. The only case with no residue
at all is a shift of zero with an entering value of 1, and then the whole sequence is
1 and no square root of 1 exists to find.

The contract question the issue left open was whether a divisor found during screening
should be kept when the caller has switched the elective search off. It is kept, always.
The arithmetic has already been done, the result is checked by division, and the issue's
own reproduction switches the search off. The documented sentence that 0 finds "only the
primes up to `trial_division_bound`" was reworded for it, and a caller with the search
off can now get two parts where one composite part came back before. Evidence: in the
library.

#### Issue #88: reusing the first screening result

[#88](https://github.com/gabrielmongefranco/prime-capacitor/issues/88) would stop the
library testing the same cofactor to base 2 twice. The reuse is sound because for
`N - 1 = 2^s * d` with `d` odd, the value `2^d mod N` and the whole squaring sequence
are fixed by `N` and the base. It is sound for the same number and the same base
only, and it does not transfer to a divisor, to a quotient, or to a part already
recorded as unknown. It also does not transfer to the divisor that the base-2 test now
exposes: a cache that records only the true-or-false answer would throw that divisor
away, and the work of issue #87 with it, so any cache has to carry the divisor too.

Two states have to stay apart. A base-2 pass proves nothing above the fixed-base
range, so an unknown status can mean either that the number was tested and passed
without being proved, or that it was never tested because it exceeded the screening
limit. Merging the two would be a correctness regression in the public contract.

The first screen, `finish_bounded_factorization` in `src/big-factor.cpp`, classifies
a cofactor as fully factored when it fits in one 64-bit word, as an internal defect
when it is even, as prime when it is below `(bound + 1)^2`, as composite when it is
at most 8,192 bits and fails the base-2 strong test, and as unknown otherwise. The
code comment gives the reason for the last branch: the test's time grows with the
cube of the length and soon far exceeds the factoring itself. That function calls
`passes_strong_test_to_base_2`, and `work_on` in `src/big-number-theory.cpp` then
calls it again on the same value.

The duplication only happens in the band where both screens run, meaning above 64
bits, at or below 8,192 bits, and above `(trial bound + 1)^2`. The saving is one
base-2 strong test per factored input inside that band.

The record is in the library. `CofactorScreen` in `src/big-factor.hpp` holds whether
the test ran, its answer, and the divisor it exposed, and
`factor_with_bound_screened` fills it; `factor` puts it on the one part the bounded
factorization hands over and `work_on` reads it instead of testing that number again.
The first screen now takes the divisor sink as well, so the reuse keeps what issue #87
added rather than throwing it away. The public `factor_with_bound` passes no record, so
nothing about its result or its cost changes.

Measured end to end, with the search off and no proofs allowed, on numbers whose
cofactor is the whole input: 2^7823 - 1 went from 0.264 to 0.184 seconds, 2^8191 - 1
from 0.292 to 0.206, 2^4099 - 1 from 0.046 to 0.035, and 2^4253 - 1 from 0.052 to
0.039. That is about three tenths of the screening cost, which is what one of two
equal tests is worth.

Two things the issue asks for are worth recording as they turned out. The two states
do stay apart: a cofactor above the screening limit reports that the test never ran,
which is a different record from one that ran and passed, and a test covers both. And
the invalidation after a perfect-power root is not theoretical. Writing the record
without it made `factor` report the square of a 89-bit prime as composite, because the
record for the square was read against the root; the suite caught it at once.
Evidence: in the library, measured.

#### Issue #89: two square roots of minus one

[#89](https://github.com/gabrielmongefranco/prime-capacitor/issues/89) would keep one
square root of minus one per modulus and compare later roots against it. The
[factoring report](prime-factor-research.md) gives the example modulo 65, where
`2^3 = 8` and `7^3 = 18` both square to 64, which is `-1`, and where
`gcd(18 - 8, 65) = 5` and `gcd(18 + 8, 65) = 13`. Reproduce it by running the test
`test_two_roots_of_minus_one` from
`docs/research-notes/factor-evidence/factor-identities.py`.

The report states the conclusion; the issue states why the condition is exactly
right. For any prime dividing odd `N`, both roots are units and their ratio is a
square root of 1. If every prime power chose the same sign, the two global residues
would be equal up to sign and both greatest common divisors would be trivial. So
"the roots differ by more than a sign" is the precise dividing line rather than a
convenient sufficient condition. The argument needs `N` odd and says nothing about
powers of two. Neither greatest common divisor can equal `N`, while `N` divides
`(x - y)(x + y)`, so a proper divisor follows.

The proposed design keeps one normalized root per modulus, skips the greatest common
divisor when a new root is equal or opposite, and verifies each recovered divisor.
The measurement proposed is to compare the search time saved against the storage and
comparison cost in the two cases where nothing is gained, namely prime inputs and
composites whose bases all give the same sign class.

Measured, which the issue asks for and nobody had done. The script is
[two-roots-of-minus-one.py](factor-evidence/two-roots-of-minus-one.py), and it runs in
a few seconds with nothing but the standard library. What it counts is not whether the
split can happen but how often it happens to a number the library is actually testing,
under the rules the library follows.

Two of those rules do most of the work. A strong test passes through a square root of
minus one only when it reaches minus one at a squaring step; a base whose first power is
already 1 gives no root at all, and that is the common case. And the library stops at
the first base that fails, except that the odd bases run in groups the size of its
arithmetic lanes, four with the scalar kernel and eight with AVX-512 IFMA, so a group
holding a failure still yields the roots of the bases beside it.

| Population | Bases 2 and 3 | 4 a group | 8 a group |
|---|---|---|---|
| The 32 strong pseudoprimes to base 2 below 500,000 | 0 | 1 | 3 |
| 60 Chernick Carmichael numbers | 0 | 1 | 3 |

The first column is the one that matters most, and it is empty. Bases 2 and 3 are the
only two the factoring worker runs on a part of its own, and on both populations they
never give inequivalent roots. The Carmichael row is the friendliest population the
idea could be given, since those numbers pass the Fermat test to every base prime to
them, and it reads the same.

So the split only ever comes from inside the bounded-base test, at three in a hundred
with the scalar kernel and nine with IFMA, on numbers that got past the base-2 screen
in the first place. Of the seven known strong pseudoprimes to the first few prime bases,
which are the only numbers for which the library keeps more than one root, one splits:
341,550,071,728,321 at 32,010,157. Every one of those seven is below 2^64, where the
64-bit factor takes them apart before any of this code runs.

That puts the cost in the wrong place. The roots appear inside the vectorized,
multi-threaded bounded-base test, the hottest path in the library, where a shared store
of roots needs per-thread state. The gain is a few in a hundred on a population that is
itself vanishingly rare among the parts the driver screens, and those parts are within
`maximum_proof_bits` by definition, so the elliptic curve search is already looking for
the same factor. Recommended: leave it unbuilt, and keep the measurement rather than
the machinery. Evidence: measured, not built.

#### Issue #90: sharing setup across elliptic curves

[#90](https://github.com/gabrielmongefranco/prime-capacitor/issues/90) would build the
prime-power schedule and the polynomial-stage tables once and reuse them across
curves with the same bounds and modulus. The
[curve experiments](factor-curve-experiments.md) page covers the duplication and the
256 MiB budget for the polynomial stage. Two things it does not give are the exponent
rule and the reason sharing is safe.

For each prime `l` at most `B1`, the first stage applies `l` raised to the floor of
`log_l B1`. These multipliers depend only on `B1` and not on the curve, so applying
the same schedule to a different point is valid. Sharing supplies no additional curve
orders, so it cannot change the hit rate; it is a cost idea only. The chance of
success still depends on the order of the point modulo the hidden prime, and the
second stage can still succeed when one remaining prime divisor of that order lies
between `B1` and `B2`.

The proposed cache keys are a bounded immutable schedule keyed by `B1` and the
checkpoint grouping, and transform roots, scales, inverses and reconstruction
constants keyed by the modulus together with the applicable plan parameters. Point
coordinates and the product tree over curve points stay per curve. The experiment has
to show identical stage endpoints, identical greatest common divisors and identical
verified factors between shared and unshared runs, and has to account for plan
lifetime and peak memory rather than construction time alone.

The duplication is real in the current source. `run_stage_one` in
`src/factor-finding.cpp` constructs a fresh odd-prime generator from 3 to `B1` on
every call, prepends 2 to the first chunk, and multiplies largest prime powers
together until the next one would overflow 64 bits. `ecm` in the same file calls it
once per curve. The checkpoint rule, which restores the saved state and reapplies the
chunk one prime power at a time when a greatest common divisor returns the whole
modulus, is in the code comments but is not written up anywhere in the research
notes.

Measured, which is what the issue asks for first. The program is
[ecm-shared-setup.cpp](factor-evidence/ecm-shared-setup.cpp); it reads the library's
internal headers, so it is built against a build tree, and the file's own comment
gives the command. Taken on an Intel Xeon processor with ADX and AVX-512 IFMA, built
with GCC 13 at -O2.

| B1 | Schedule of the first stage | Multipliers it builds |
|---|---|---|
| 11,000 | 0.017 ms | 279 |
| 250,000 | 0.409 ms | 6,770 |
| 3,000,000 | 4.84 ms | 75,854 |
| 11,000,000 | 17.5 ms | 330,767 |
| 43,000,000 | 67.5 ms | 1,269,898 |

| Modulus | Transform tables, block 1,920 | Transform primes |
|---|---|---|
| 256 bits | 0.172 ms | 9 |
| 512 bits | 0.346 ms | 17 |
| 1,024 bits | 0.782 ms | 34 |

| Modulus | One whole curve at B1 = 11,000 | One whole curve at B1 = 250,000 |
|---|---|---|
| 128 bits | 12.5 ms | 217 ms |
| 256 bits | 16.4 ms | 337 ms |
| 512 bits | 30.3 ms | 716 ms |

Put the two together against the third. At 512 bits and B1 = 250,000, which is the
30-digit row and the first row where the polynomial stage runs, a curve takes 716
milliseconds, of which the schedule is 0.409 and the transform tables 0.346: eleven
parts in ten thousand. At the 20-digit default the standard second stage builds no
transform tables at all, and the schedule alone is 0.017 of 30.3 milliseconds, six
parts in ten thousand. The fraction is largest where the modulus is smallest, because
the schedule does not depend on the modulus at all, and even at 128 bits and
B1 = 250,000 it is 0.409 of 217 milliseconds, under two parts in a thousand.

Memory is not the argument either. The transform tables for a 512-bit modulus take
about 300 kibibytes against the planner's budget of 256 mebibytes for the second
stage, and more to the point only one curve runs at a time, so sharing them would not
lower the peak at all. It would save the rebuilding, not the holding.

So the duplicated setup is between six parts in ten thousand and two parts in a
thousand of elliptic-curve time, everywhere in the range the library uses. A shared
schedule keyed by `B1` and the checkpoint grouping, and shared tables keyed by the
modulus and the plan, would each need a lifetime rule and a story for several threads
calling at once, in exchange for a saving that does not clear the noise of the
measurement that found it. Recommended: leave it unbuilt. The reasoning in the issue
is right, and the one thing it was missing is now here. Evidence: measured, not
built.

#### Issue #91: running curves in batches

[#91](https://github.com/gabrielmongefranco/prime-capacitor/issues/91) would run
several curves at once while keeping today's answer. A curve succeeds at a divisor
`p` in the first stage when the order of the point modulo `p` divides
`M = lcm(1, ..., B1)`. Smoothness of the whole curve order is sufficient but not
necessary, because the point's own order is the actual test. Which curves were
examined decides the union of hits; how they were scheduled does not.

There is a named confound. Comparing an unlimited parallel search against a shorter
serial seed list mixes coverage with scheduling. Any measurement has to hold the seed
range, thread count and memory limit equal on both sides, and has to include the
curves that failed. The metrics to record are the input bit length and the
target-factor digits separately, the earliest winning seed, the number of discarded
later results, the time to the first verified split, the processor time per verified
prime factor, and the peak resident memory.

Today's search is deterministic, and that is the property a batch scheduler has to
preserve. `search_for_factor` in `src/big-number-theory.cpp` starts at `sigma = 6`,
walks the schedule rows in order, and advances `sigma` by the expected curve count
after each row, with a code comment saying the search always gives the same answer.
The issue leaves one design question open: what happens to later in-flight work once
an earlier seed produces a split.

One claim in the issue does not hold against the source. It names "the existing
parallel work on independent factor parts" as a comparison point, and there is no
such work. `work_on` is called from a plain serial loop over parts, and the thread
count option reached only the primality proof. Factoring was single-threaded, so that
control did not exist to compare against.

Measured and built. Curves of one row now run on `thread_count` threads, and the
design question the issue left open is answered by taking curves in batches of
neighbouring starting values: every curve of a batch finishes before the next batch
starts, and the batch's answer is read off in order of starting value. The factor is
therefore always the one the smallest starting value found, which is the factor one
thread returns, so the answer does not depend on the thread count. Later in-flight
work is not cancelled, it is finished and then discarded in favour of the earlier
seed. That discarded work is the cost of the threads: at most one batch beyond what
one thread would have run, against a row of 74 to tens of thousands of curves.

Curves scale almost perfectly, because they share nothing. Eight curves at
B1 = 11,000 on a 384-bit modulus took 0.184 s on one thread, 0.092 s on two (2.00
times) and 0.047 s on four (3.91 times). Through the public `factor`, a product of
two 73-digit primes with `search_digits` at 25 took 1.896 s on one thread, 1.091 on
two, 0.822 on three and 0.696 on four, with the same answer every time.

Memory is the limit that decides how many curves a row may really run at once. A
polynomial second stage plans for up to 256 MiB by itself, and the planned figure
climbs with both the row and the modulus: 4.6 MiB at the 30-digit row for a 256-bit
modulus, 77.2 MiB for an 8,192-bit one, and 181.4 MiB at the 40-digit row for a
2,048-bit modulus. Four of those at once would be most of a gibibyte, so the batch
size is cut to keep the planned memory of the curves running together within what one
stage is allowed. The default 20-digit row uses the standard second stage, which
plans no such block, so there the threads alone decide. Measured peak memory for
concurrent curves at the 30-digit row on a 512-bit modulus: 10.4 MiB for one, 16.5
for two, 28.5 for four, all four finishing in the time one took. Evidence: measured
and built.

#### Issue #92: ordering Williams seeds by residue class

[#92](https://github.com/gabrielmongefranco/prime-capacitor/issues/92) would reorder
the Williams seeds when the possible residue classes of a hidden factor are known.
The [factoring report](prime-factor-research.md) holds the census table and all its
counts. What it does not hold is the derivation, the method and the per-cohort prime
counts.

For a good prime `p` and a trace `P`, a root of `X^2 - PX + 1` lies in the
multiplicative group of order `p - 1` when `P^2 - 4` is a square, and in the
norm-one subgroup of order `p + 1` otherwise. The first-stage endpoint is
`V_M(P)`, the sum of the root and its inverse raised to `M`, and it equals 2 exactly
when the root raised to `M` is 1. A final greatest common divisor splits `pq` when
some seed reaches that endpoint at exactly one of the two primes. The values are
computed by binary doubling with `V_2k = V_k^2 - 2` and
`V_(2k+1) = V_k * V_(k+1) - P`, starting from `V_0 = 2` and `V_1 = P`, with the
exponent reduced modulo `p - 1` or `p + 1` according to the quadratic character
before the ladder runs. Any prime whose discriminant is zero is rejected, because the
argument needs distinct roots. The census itself groups primes by the bit mask of
which traces hit, then counts unordered pairs whose masks differ.

The report documents 68,906 primes in the unrestricted cohort. The other two cohorts
hold 4,279 primes congruent to 1 modulo 60, and 89 primes in the selected subgroup
where the successor divides the smooth exponent. Only their pair counts were written
up.

The result has stated limits. The cohorts overlap, the default trial bound would
already find factors this small, and the measurement isolates the endpoint alone. An
unconditional reorder would lose pairs that the current order splits, which is why
the proposal is conditional on a certified factor progression. The experiment should
compare tailored seed orders against unrestricted controls at equal processor
budgets, with full first-stage checkpoints, the second stage and the ordinary
fallback all running, and should gather realistic target-factor sizes separately from
the tiny exhaustive census.

The seed list in `src/factor-finding.hpp` is `2/7`, `6/5`, 3, 4, 5, 6, 8, 9, 10, 11,
with square-free parts `-3`, `-1`, 5, 3, 21, 2, 15, 77, 6, 13, so trace 6 is already
the sixth seed with square-free part 2, and the seed limit is 10.

Reviewed against the source, and not built. Three things stop it.

The census the issue rests on is measured in a weaker model than the code it would
change. It scores one final greatest common divisor at the end of the first stage,
while `run_stage_one` in `src/factor-finding.cpp` takes one every 4,096 primes and,
when the result is the whole modulus, rewinds to its checkpoint and replays the chunk
one prime power at a time. That replay splits exactly the ties the census counts as
failures, and the second stage then runs on top. So both the gains and the losses in
the census are of a quantity the implementation already handles differently.

Taken at face value the number is below this project's bar anyway: the endpoint split
rate moves from 27.29% to 27.52% over all 2,373,983,965 pairs, which is +0.23
percentage points, and it is bought by losing 27,710,976 pairs the present order
splits. That is the scale that closed [#89](https://github.com/gabrielmongefranco/prime-capacitor/issues/89)
and [#90](https://github.com/gabrielmongefranco/prime-capacitor/issues/90), for a step
that runs three times before thousands of curves.

The scale gap is about 550 times. The census uses `B = 100`. The driver runs p + 1 at
`B1 = 55,000` with a second stage to 1,900,000, after a p - 1 run at 110,000 has
already failed. The one group where the issue's effect is large is 89 primes below a
million whose successor divides `lcm(1, ..., 100)`, and ordinary trial division finds
every one of those before this code is reached.

The conditional form cannot be plumbed as written. Nothing tells the method which
residue classes are permitted: `search_for_factor` takes the number, the digit target
and the thread count, and the one residue fact the library derives, the common order
from certified orders, is a local variable in the part worker that is dropped before
the search runs. Where such an order is known and large enough to matter, the square
and cube bounds usually settle the part outright instead. A caller who does know the
family can already reach trace 6 today by asking for six seeds, which both
`find_factor_p_plus_1` and `KeyAuditOptions` accept. Evidence: measured, not built.

#### Issue #93: building a trace with a chosen discriminant

[#93](https://github.com/gabrielmongefranco/prime-capacitor/issues/93) would construct
a Williams seed by choosing the discriminant first. The
[factoring report](prime-factor-research.md) gives the formula, the discriminant and
the counterexample. The proof is one line: expanding
`(t^2 + D)^2 - (t^2 - D)^2 = 4Dt^2` shows that the square class of `P^2 - 4` is that
of `D` wherever the numerator multiplier and the denominator factors are units.

The construction buys one thing and not another. The quadratic character chooses
between the two possible ambient orders `p - 1` and `p + 1`. It gives neither
smoothness of that order nor the order of the chosen element. The `N = 65` pair is the
counterexample: two traces with the same discriminant square class behave completely
differently, so opposite local characters alone do not ensure a split. The exact
check computes `V_3 = P^3 - 3P` and then `V_6 = V_3^2 - 2`, and asserts that
`gcd(V_6 - 2, 65)` is 65 for trace 14 and 5 for trace `-4`. Reproduce it by running
the test `test_trace_choice_with_one_discriminant` from
`docs/research-notes/factor-evidence/factor-identities.py`.

The `(ln p)^2` bound the report quotes is the Dirichlet GRH result of Lamzouri, Li
and Soundararajan, and it holds only under those hypotheses. The experiment would try
small values of `D` and `t` whose local conditions are known or cheap to test, handle
all three denominator cases, keep the original seed budget, compare factors obtained
per processor second, and vary `t` within a fixed `D` to separate choosing a group
from choosing an element with a useful order. No timing against the library's fixed
traces exists.

Reviewed against the source, and not built. The algebra is right, and every
engineering part of the proposal is either already in the library or already measured
as too small.

The two concrete asks are done. Traces are already rational: the seed table is an
array of numerator and denominator pairs, and the loop inverts the denominator before
multiplying. The three outcomes of that inversion are each handled already, because
`ModularContext::invert` returns the common factor when it fails and the caller turns
a proper divisor into the answer and the whole modulus into the next seed.

The construction needs no new code even for a new discriminant. `P = 2(t^2 + D) /
(t^2 - D)` is a small rational, and the table takes exactly a numerator and a
denominator, so prescribing a square class is a two-number edit rather than a feature.
`D = 3` with `t = 3` gives `24/6 = 4`, which is already the fourth row.

The nearest measurement exists and came out small. The census compares the first three
traces against `2/7`, `6/5`, 6, which is precisely a swap of square class 5 for class
2 in third position, and moves the endpoint split rate by +0.23 percentage points.

The issue's own counterexample undoes its premise. Traces 14 and -4 share a square
class and behave differently modulo 65. Choosing the discriminant fixes which ambient
group the trace lives in; it does not fix the order of the element, and only the
smoothness of that order finds a factor. There is also no shortage to solve: three of
ten distinct square classes are used by default, and the method does not run at all
unless a caller sets a bound. Evidence: measured, not built.

#### Issue #94: retrying Pollard's method with another base

[#94](https://github.com/gabrielmongefranco/prime-capacitor/issues/94) would add a
small retry budget of extra bases. The
[factoring report](prime-factor-research.md) gives the 88573 example, the base-2
rescue and the probability argument. Four points sit outside it.

The explicit subgroup theorem under Dirichlet GRH supplies a separating prime below
`(ln q)^2` only when `q` is at least 3,000, and the report omits that condition. More
bases cannot do two things: retrying the same base cannot change its order, and no
choice of base can make either hidden group order smooth, so a separating base helps
only when one of `p - 1` and `q - 1` already divides the smooth exponent. The kernel
size is exact: for `N = pq` with `p - 1` dividing `M` and `q - 1` not, the kernel at
`q` has size `gcd(M, q - 1)`, so a uniformly sampled unit separates the factors with
probability at least one half, which is at most two independent trials in
expectation.

The fixture has a caveat the report does not state. With `B1 = 11` and
`lcm(1..11) = 27720`, `gcd(3^27720 - 1, N)` is `N` while `gcd(2^27720 - 1, N)` is 23.
Both 23 and 3851 have order 11 for base 3, and `3^11 - 1 = 2N` exactly. The issue is
explicit that ordinary trial division already solves this input, so the fixture shows
the failure mode rather than a case the library mishandles. Reproduce it by running
the test `test_pollard_base_choice` from
`docs/research-notes/factor-evidence/factor-identities.py`.

The retry is in the library. `pollard_p_minus_1` in `src/factor-finding.cpp` takes a
count of starting values, from 1 to 8, which are 3 and then the small primes other than
3; the driver's search gives it three. Two choices are worth recording, because they are
not in the issue.

The retry fires only when a run ends with the greatest common divisor equal to `N`, the
case the issue is about. A run that simply reaches the end of its bounds is not retried:
another starting value would run the same bounds again, and its order at each prime is a
divisor of the same `p - 1`, so it is no more likely to be smooth. That is what makes a
count above 1 free. Nothing changes for the ordinary run, which is why the driver can
carry the budget without a measurement to justify it.

The greatest common divisor of a starting value with `N`, which the issue asks for, is
taken only from the second starting value on. Taking it for the first would change what
a single run answers: for `N = 15` the method returns 5 today, and the first starting
value, 3, shares a factor with 15, so checking it first would answer 3 instead. Reaching
a later starting value means the method has nothing else to go on, so the free answer is
taken there and the published contract of a single run is left alone.

No comparison at a fixed total budget on synthetic cohorts was run. There is nothing to
compare: the retry costs nothing unless the first run ends in the case it is for, so it
cannot lose against the elliptic curves it precedes. Evidence: in the library.

#### Issue #103: genus-two curves against two ordinary curves

[#103](https://github.com/gabrielmongefranco/prime-capacitor/issues/103) would check
whether one genus-two curve beats two ordinary curves at equal cost. The
[curve experiments](factor-curve-experiments.md) page gives Cosset's published ratios
and the comparison design. Four points are not there.

Written as probabilities, the pair succeeds at a chosen prime with
`Pr(A) + Pr(B) - Pr(A and B)` for the two hit indicators, and the joint rate has to
be measured rather than assumed to be zero. The isogeny limit is sharper than the
page states: sweeping an isogeny class alone cannot create independent smooth group
orders, because Tate's theorem forces equal group orders within the class, and the
isogeny that matters in Cosset's construction is the one from the Jacobian to the
product rather than one between the two components. A decomposable Jacobian is
essential, because a generic Jacobian over the field of `p` elements has about `p^2`
elements and the comparison only makes sense on one deliberately chosen to split into
a product of two elliptic curves.

The issue supplies a counting helper that returns the union rate from the left, right
and joint hit counts over a number of trials, and asserts that the joint count lies
between zero and the smaller of the two, and that the union does not exceed the trial
count. It is a fixture for evaluating counts from a future trial, not a measured
genus-two result.

There is also an axis mismatch. Cosset's figures are historical first-stage times
indexed by the digits of the number being factored, while the library's schedule in
`src/factor-finding.hpp` labels its ten rows by the digits of the target factor, from
20 to 65. The two are not comparable without a conversion, which is why the experiment
has to vary modulus size and hidden factor size independently. No end-to-end
comparison has been run here, and the library has no genus-two arithmetic.
Evidence: derived only.


Reviewed, and not worth building. The published ratio of one genus-two first
stage to two ordinary first stages is 1.15 at 100 digits, 1.00 at 250 and 0.89
at 1,000, and it covers the first stage only, while the schedule the library
runs spends most of its time in the second. The control the issue asks for now
exists, since curves run in bounded batches on several threads, and it is
cheaper than the thing being proposed. Evidence: derived only.
### Certified common orders and structured numbers

#### Issue #95: carrying a certified order through a split

[#95](https://github.com/gabrielmongefranco/prime-capacitor/issues/95) is the
foundation of this group, and it is the one idea in it that is built. What follows is
the mathematics, then what the library does with it and what that cost. The
[orders and power forms](factor-orders-and-power-forms.md) page proves the
certificate for one cofactor `C`: if `b^d` is 1 modulo `C`, and `gcd(b^(d/l) - 1, C)`
is 1 for each prime `l` dividing `d`, then `b` has order exactly `d` at every prime
dividing `C`, so `d` divides `p - 1` for each such prime.

Inheritance is the actual proposal, and the derivation pages stop short of it. Every
divisor of the same `C`, including each piece produced by a later split, still has all
its prime factors congruent to 1 modulo `F`, the least common multiple of the certified
orders for `C`, and products of such primes are themselves 1 modulo `F`. That
carried-forward constraint is what can narrow a later search or prove a small enough
residual prime.

A second worked certificate uses base 8. For `C = 4033`, `b = 8` and `d = 12`,
`8^12` is 1 modulo 4033, and `gcd(8^6 - 1, 4033)` and `gcd(8^4 - 1, 4033)` are both
1 for the two prime divisors 2 and 3 of 12. Both factors, 37 and 109, are 1 modulo
12. The pages give the same number through residues rather than as a per-prime check.

This idea is in the library on branch `feature/certified-common-orders`. `FactorOptions`
takes up to eight claims, each a base, an order and the distinct prime divisors of that
order, in a new `CertifiedOrder` struct. `src/certified-order.cpp` holds the two checks,
and the worker in `src/big-number-theory.cpp` runs them on every part between the
perfect-power reduction and the two size limits.

The design departs from the plan above on one point, and the departure is deliberate.
The plan said to store which cofactor the claim was proved against. The library stores
nothing of the kind: it re-proves each claim against the part it holds, every time, with
arithmetic on that part alone. Re-proving is strictly stronger than remembering. It is
immune to a wrong carry through a split, to a wrong merge when two parts turn out to
share a factor, and to a caller who simply supplies a false claim. What is copied to the
parts of a split is a list of positions, which says which checks to run again, and never a
result the answer rests on. Part exponents are preserved, as the plan asked: both
parts of a certified split take the parent's exponent, exactly as an elliptic-curve
split does. The multiplicities inside the order's own factorization are not stored
either; completeness is proved by dividing the order by the listed primes until nothing
is left, which carries the same information with less stored state to get wrong.

The one input the worker cannot derive from the part is whether the list of prime
divisors is complete, and it is not believed. Every listed number is proven prime with
the library's exact `is_prime`, and the list is proven complete by that division. An
incomplete list is refused with `std::invalid_argument` before any factoring starts. A
shared factor equal to the whole part is never read as a certified order, which is the case
this page warns about with 91.

The measurements below were taken on one core of the shared cloud computer with an
Intel Xeon processor, built with GCC 13.3 in a Release build. Each figure is the
median of three runs of processor time.

| Call | Without a claim | With the claim |
|---|---|---|
| `factor(2^1001 - 1)` with `search_digits = 0` | 0.0036 s, 8 parts, one composite of 929 bits | 0.0054 s, 12 parts; the 929-bit part becomes 27, 35, 60, 100 and 709 bits |
| `factor(2^1001 - 1)` with the default options | 9.55 s, 13 parts | 3.98 s, the same 13 parts |
| A prime of 161 bits with `maximum_proof_bits = 0` | 0.0019 s, status unknown | 0.0020 s, proven prime |
| A prime of 9,700 bits, above the screening limit | 0.017 s, status unknown | 0.237 s, proven prime |

The claim for 2^1001 - 1 is base 2, order 1,001, prime divisors 7, 11 and 13. The split
it finds includes a factor of 100 bits, about 31 decimal digits, which is well past the
20 digits the default search is set up for. This is a capability gain, not only a speed
gain. The default-options row was expected to show no difference and did not: the
claim finds in a few modular powers what the elliptic curve search then does not have to
look for, and the answer is identical either way.

The 161-bit fixture is `p = q^2 + q + 1` with `q` prime of 81 bits, so `p` is at least
`q^2` and below `(q + 1)^2`: the tightest size at which the square bound can fire, and a
bound of `F^2` rather than `(F + 1)^2` would miss it. A full `is_prime` proof of the same
number takes 0.0029 s, so at this size the rule saves nothing worth having. The 9,700-bit
fixture is where the rule is worth having: `p = 1746 * (2^9689 - 1) + 1`, which the library
otherwise returns as unknown because it is above `maximum_tested_cofactor_bits`, and
which the claim proves prime in a quarter of a second. That 0.237 s includes proving the
listed prime divisor `2^9689 - 1` prime, which the Lucas-Lehmer test does in 0.045 s.

The empty-list path costs nothing, as it must. Factoring 2^67 - 1, 2^128 + 1 and
2^256 - 1 with no claim took 0.0044, 0.3310 and 0.3583 s, and with one claim that has
nothing to do with those numbers took 0.0044, 0.3314 and 0.3567 s.

Evidence: measured, and in the library.

#### Issue #96: a longer stride in Fermat's factor search

[#96](https://github.com/gabrielmongefranco/prime-capacitor/issues/96) would use a
certified common order to step Fermat's search by `F^2` instead of 1. The
[orders and power forms](factor-orders-and-power-forms.md) page gives the derivation,
the stride and the full 4033 example.

Three things are not there. The consistency identity `(P - 1)(Q - 1) = C + 1 - s` is
directly testable, and for the 4033 example it reads `36 * 108 = 4033 + 1 - 146`. The
congruence should be checked on both sides separately, since `s mod F^2` and
`(C + 1) mod F^2` are both 2 and comparing them is what catches a wrongly set `F`.
Failing a limited run with a wide factor ratio proves only that the searched interval
holds no such pair, and it is not a statement about primality.

The engineering requirements are to use integer endpoints for the sum interval, to allow
a square factor where the two factors are equal, to stop at the caller's work bound, and
to run this only when the worker already holds verified order evidence and a bounded
search interval. The comparison should run against ordinary Fermat search on both
balanced and unbalanced controls, and should time the order verification itself, because
the certificate is not free. The issue also points back to issue
[#11](https://github.com/gabrielmongefranco/prime-capacitor/issues/11), earlier
factor-sum research that none of the research pages cites.

One phrase in the issue needed qualifying, and the answer changed where the work went.
The only Fermat search in the library was `fermat_search` in `src/key-audit.cpp`, which
starts just above the integer square root, steps by one, and prefilters with square
tables modulo 64, 63, 65 and 11. The general factoring worker had no Fermat stage, and
the issue read as though one had to be built. It did not: with the stride in hand the
search belongs beside the certified orders, because that is the only place the stride
exists. `fermat_split_with_order` in `src/certified-order.cpp` is that search, and the
driver runs it after the cube bound. The square tables moved to `src/square-filter.hpp`
so that both searches share them rather than keeping two copies.

Three measurements settle the engineering questions the issue raised. The budget of 128
sums costs 0.39 milliseconds on a part of 8,192 bits, 2.3 at 32,768, 18 at 131,072 and
149 at 524,288. In the regime the derivation names, an order near the fourth root of the
part, the first sum worth testing is already the right one, so the search succeeds in a
single step rather than in a run; the end-to-end test splits a 326-bit product that
nothing else in the library can name a factor of, and the cube bound then proves both
163-bit factors prime. The comparison against ordinary Fermat search was run only at the
sizes where a stride of 1 finishes: on 4,033 an ordinary search from the square root
tests ten values of x and the strided one tests one, and on 3,277 it is fourteen against
one. At the sizes the library cares about a stride of 1 does not finish at all, so there
is no larger comparison to give.

One thing the derivation does not say, and which a review of the first attempt caught,
is how far the run reaches when the order is small. A first version spent the budget only
when the order was near the fourth root of the part, on the reasoning that a smaller
order could not cover a useful band of factor ratios. That reasoning measured the wrong
thing. The sums run from twice the square root of the part upward, and a gap of `g`
between the two factors needs the sum to reach about `g^2 / (4 sqrt(C))` past that start,
so the run finds every split with

    g  <  2 F sqrt(step_limit) C^(1/4),

whatever `F` is. At `F = 2` that is still a gap near the fourth root of the part. And
`F = 2` is free: the claim `{base C - 1, order 2, order_primes {2}}` passes for every odd
number, because `(C - 1)^2` is 1 modulo `C` and `C - 2` shares no factor with an odd `C`.
So any caller can turn the step into a bounded Fermat search for two close factors, and
the budget is now spent on every part that holds a proved order. The test for it is two
neighbouring 256-bit primes, which nothing else in the library reaches with the search
off. Evidence: in the library, measured.

#### Issue #97: deciding a cofactor below the cube bound

[#97](https://github.com/gabrielmongefranco/prime-capacitor/issues/97) would settle a
residual cofactor with one square-root test when all its prime factors are 1 modulo
`F` and the cofactor is below `F^3`. The
[orders and power forms](factor-orders-and-power-forms.md) page carries the whole
derivation and both worked examples.

Four points are new. The split is automatically complete: if roots exist, neither
recovered factor can itself be composite, because three prime factors would force `C`
to be at least `(F + 1)^3`. The page proves the two-prime bound but never draws that
conclusion, so no recursion into the children is needed. For the 3277 example with
`F = 28`, the certificate checks are `gcd(2^14 - 1, C)` and `gcd(2^4 - 1, C)`, both 1,
which are the primes 2 and 7 of `F` taken one at a time. For the 2047 example, both
23 and 89 inherit the order-11 evidence from the parent, which is the carry-forward of
#95 being used in practice.

The fourth point is scope. The rule applies to certified orders of any base and to a
general `F`, which is wider than a test aimed at Proth inputs, and that contrast is
why the idea is not made redundant by the widened Proth proof that shipped for issue
#64. The test plan is repeated primes, small primes, a cofactor where a greatest
common divisor exposes a split instead, and out-of-range cofactors that must be
refused rather than answered.

The rule is in the library. `decide_below_cube_bound` in `src/certified-order.cpp`
runs it right after the square bound, and the driver reports both recovered factors as
proven prime, which is the first of the four points above put to use. Two guards the
page does not mention were needed in practice: the cube is compared by dividing twice,
never formed, and a common order large enough that squaring the sum would overrun the
`BigInteger` capacity is left undecided instead. The test sweeps every value below the
cube for each order from 2 to 60 whose prime factors are all 1 modulo that order,
which is 14,148 primes and 437 splits, and compares each answer with trial division of
its own. No timing was taken: the test costs one square root where the alternative is
a full primality proof or no answer at all, so there was nothing to compare against.
Evidence: in the library.

#### Issue #98: listing divisors in a certified class

[#98](https://github.com/gabrielmongefranco/prime-capacitor/issues/98) would try the
published lattice method that lists all divisors in a given remainder class. The
[orders and power forms](factor-orders-and-power-forms.md) page covers the method, its
threshold and its citations.

Three points are new. This is the backup for the case where a bounded, balanced Fermat
search misses a lopsided pair, so
[#96](https://github.com/gabrielmongefranco/prime-capacitor/issues/96) and
[#98](https://github.com/gabrielmongefranco/prime-capacitor/issues/98) complement each
other rather than compete. The residue-class input has to be justified for each prime
divisor separately, because the order of a base modulo `C` as a whole can overstate its
order at an individual prime. And there is a correctness oracle for small controls: for
`C = 4033` with `F = 12`, an exhaustive loop over divisors of `C` of the form `12k + 1`
above `F` returns exactly 37 and 109.

The measurement plan is to record `log F / log C` for each cofactor as the key
parameter, compare the constructive method against trial progression and against the
factor-sum search of
[#96](https://github.com/gabrielmongefranco/prime-capacitor/issues/96), verify every
reported divisor by division, and measure lattice setup, enumeration and failed cases
separately.

The issue states outright that no implementation and no end-to-end timing exists, and
that the 4033 example gives no performance evidence for the lattice method, since one
square test already settles its balanced pair. The research pages do not record that
gap. Evidence: speculative.


Reviewed against the source, and not built. The threshold is never met by the
cofactors this library holds. A certified order comes from the caller, and for
the structured inputs that supply one the order is the cyclotomic index while
the cofactor is about `b^phi(n)`, so the ratio of their logarithms reaches the
one quarter the method needs only for cofactors of about 24 bits with base 2,
which trial division settles anyway. The library's own measured case, the
929-bit part of `2^1001 - 1` with order 1001, gives 0.0107, short of 0.25 by a
factor of 23.

The window it could serve is also only one exponent step wide, because the
square bound already decides below `(F + 1)^2` and the cube bound below `F^3`.
Extending the cube bound's own arithmetic to a budget of `k` candidate
quadratics reaches `k * F^3`, which buys about six bits of cofactor for 64 extra
square roots, and that is not worth building either. Finally the component does
not exist: there is no lattice reduction anywhere in the library, and no
rational or big-float type to build one on. Evidence: prototyped.
#### Issue #99: doubling the trial stride for Fermat numbers, now in the library

[#99](https://github.com/gabrielmongefranco/prime-capacitor/issues/99) asked the search
to skip half the trial candidates for `2^(2^j) + 1` when `j` is at least 2. It shipped,
so it is no longer an open question here. The
[settled questions](settled-questions.md) page records what was built, the proof it
rests on, and the candidate counts that were measured. The
[orders and power forms](factor-orders-and-power-forms.md) page gives the derivation.

#### Issue #100: splitting a cyclotomic family without expanding it

[#100](https://github.com/gabrielmongefranco/prime-capacitor/issues/100) would
recognize the family `Phi_5(5u^2)` and split it by formula. The
[orders and power forms](factor-orders-and-power-forms.md) page gives the identity,
the coprimality argument and the order consequence.

The regrouping that makes the split checkable with plain integer arithmetic is not
there. Writing `A = 25u^4 + 15u^2 + 1` and `B = 25u^3 + 5u`, the two children are
`A - B` and `A + B`. That form was verified for every `u` from 1 to 100, along with
the product equalling the cyclotomic value and the greatest common divisor of the two
children equalling 1 at each `u`. The matching check for the Sophie Germain companion
at powers of two is also absent: with a base of `2^e`,
`(2 * base^2 + 1 - 2 * base) * (2 * base^2 + 1 + 2 * base) = 2^(4e + 2) + 1`, checked
for `e` from 0 to 7. That is the form the existing recognizer actually meets on binary
inputs.

An implementation would have to recognize the family with integer arithmetic only,
validate the symbolic identity before trusting it, propagate multiplicities, and
expose the two children as unproved factors until they are classified. The output
contract should keep an expression and an expanded integer distinct, and the cost of
expanding the parent should be compared against evaluating only the children the
caller asked for.

`src/structured-numbers.cpp` does contain a Sophie Germain split for `4y^4 + 1`, with
a product recheck that throws on mismatch, so the issue's claim about the existing
recognizer holds. When that paragraph was written, a search of that file found no
cyclotomic family recognizer, and the identity verification was all that existed.
It is now in the library as `split_aurifeuillean`, described below, for the
expanded integer rather than for an expression. No cost comparison between
expanding the parent and evaluating only the children was made, because without an
expression type there is nothing to compare. Evidence: built for the expanded
value, with the part of the issue about expressions not attempted.


Built, as `split_aurifeuillean` in `src/structured-numbers.cpp`. One part of the
issue was dropped: it asks to keep an expression distinct from an expanded
integer, and the library has no expression type, so the recognizer reads the
expanded integer, as `split_sophie_germain` does. A second family came in at the
same time, because the same few lines cover it: the sixth cyclotomic polynomial
at three times a square, `y^2 - y + 1` with `y = 3u^2`, which splits into
`3u^2 - 3u + 1` and `3u^2 + 3u + 1`. Each family meets a Cunningham column in
one special case. When `u` is itself a power of five, `u = 5^j`, the fifth
family's value is `(5^(5(2j+1)) - 1) / (5^(2j+1) - 1)`, which is a `5^n - 1`
entry; when `u` is a power of three the sixth family's value is
`(3^(3(2j+1)) + 1) / (3^(2j+1) + 1)`, a `3^n + 1` entry. Most members have
neither form, since `u` is any whole number.

Recognition is exact. For the fifth family the fourth root recovers `x` exactly,
because the value exceeds `x^4` by `x^3 + x^2 + x + 1`, which is less than the
`4x^3 + 6x^2 + 4x + 1` separating consecutive fourth powers. For the sixth, the
square root gives `y - 1`, since the value sits `y` above `(y - 1)^2` and
`y - 1` below `y^2`. Both identities were checked for every `u` to 599 before
anything was written, including that the parts are coprime. The fifth family
starts at `u = 1` and the sixth at `u = 2`, because `u = 1` in the sixth leaves
the smaller part equal to 1; the recognizer rejects that case. The Cunningham
link was checked for the first four exponents of each column.

The capability claim in the issue needed correcting downwards. At 98 bits
`factor` settles such a value completely in under a millisecond, so the split
adds nothing there. Two larger inputs were measured:

| Value | `factor` on the whole value | Split first, then factor each part |
|---|---|---|
| 266 bits, `u = 2^32 + 1` | 1,306 ms, one part of 164 bits left unsettled | 234 ms, every part settled |
| 394 bits, `u = 2^48 + 1` | 1,665 ms, one part of 312 bits left unsettled | 158 ms, every part settled |

Those are two particular inputs, not a rule about width. The parts of a large
member can still have small prime divisors that the search finds at once, so
whether `factor` settles a member on its own depends on the number rather than
on its size. What the split always gives is the algebraic factorization, at
about 0.05 milliseconds, whatever the parts cost afterwards. The reason nothing
else finds it is that every prime factor of these numbers has order 5 or 6 for
its base, so a certified order is far too small for the square and cube bounds, and
the two parts are a balanced pair, which is the worst case for the curve search.
Evidence: built.
### Number field sieve selection

#### Issue #101: keeping a power formula alongside the residual

[#101](https://github.com/gabrielmongefranco/prime-capacitor/issues/101) would keep
the original formula of a number such as `2^1009 - 1` next to the hard leftover, so a
special number field sieve inherits a ready-made polynomial pair. The number field
sieve is the fastest known general factoring method for large numbers, and the special
variant exploits a number given by a formula. The
[orders and power forms](factor-orders-and-power-forms.md) page gives the pair, the
identity behind it and the irreducibility argument.

Norm balance is the open question, and the issue names why. Evaluating a relation at
the rational root is what makes the rational and algebraic constructions agree modulo
the residual. The algebraic side looks favorable because the quintic has tiny
coefficients, but the rational root stays at `2^201` even after most of the parent has
been removed, so the rational norms do not shrink as the residual shrinks. Whether
retaining the formula pays is therefore a question of norm balance rather than of
validity, and the pages say only that performance needs measurement.

Three further points are new. Both polynomial evaluations should be checked modulo the
residual before a pair is offered to a sieve, rather than trusting the inherited pair.
A run has to record sieve norms, useful relations, filtering cost, matrix cost,
square-root cost and verified factors. The control arm is fresh polynomial selection
run on the same public mathematical cofactor, and the pages propose no baseline at
all.

The premise holds against the source. The bounded factorization result in
`include/prime-capacitor/number-theory.hpp` carries only the factors, the cofactor and
its kind, with no field for the parent expression, and the formula-aware surface in
`include/prime-capacitor/power-forms.hpp` takes its arguments as 64-bit values and
returns small prime factors only. Keeping the pair would be new structure rather than
a small change. The identity `16 * (2^201)^5 - 1 = 2^1009 - 1` was checked
independently and is exact. No sieve has been run, so there are no norm sizes,
relation counts, matrix sizes or timings anywhere. Evidence: derived only.


Reviewed against the source, and the premise does not hold. There is no sieve.
The library's big-number factoring is bounded trial division, Pollard p - 1,
Williams p + 1, the elliptic curve search, the lambda-multiple route and the
certified-order rules. A polynomial pair cannot be handed to a special number
field sieve that is not there, so nothing is lost by not keeping one.
Evidence: closed, premise does not hold.
#### Issue #102: sharing one algebraic side between two sieves

[#102](https://github.com/gabrielmongefranco/prime-capacitor/issues/102) would sieve
the shared quartic of the two Aurifeuillean children once and test both rational
values. The [orders and power forms](factor-orders-and-power-forms.md) page gives the
polynomial, the two rational polynomials, the irreducibility argument and the
comparison design.

Four points are new. The norm written as an explicit homogeneous form is
`25a^4 + 25a^3 b + 15a^2 b^2 + 5a b^3 + b^4`, which is what an implementation would
evaluate per relation; the pages give it only as a product over conjugates. The limit
on sharing is sharper than the pages state, and it is the main risk: only the
smoothness of the algebraic value is automatically reusable between the two jobs, and
filtering a relation for one rational side does not qualify it for the other. The
square-root stage and the final greatest common divisor have to stay separate per
modulus. A shared algebraic relation on its own cannot certify a split.

Benchmark targets should be confirmed composite children, or their residual divisors,
drawn from a published mathematical family, and the counting should be of useful
distinct relations per rational side both before and after filtering. For `u` from 1
to 200, the two polynomial values equal the two children and their product equals the
cyclotomic value exactly; the repository's own identity test covers `u` from 1 to 100
and also checks that both children exceed 1 and are coprime.

The issue makes no claim about the library's code, and nothing in the repository
sieves or does polynomial selection, so this work stays outside the library whatever
the outcome. No relation sieving has been attempted, so there are no relation counts,
matrix sizes, memory figures or timings for the shared quartic. Evidence: derived
only.


Reviewed, and nothing in it is false, which is why it is recorded differently
from #101. The identity and the shared norm form both check out, and the sharing
is better founded than the issue claims. It needs a special number field sieve,
and the library has none, so this cannot be built or measured until that exists.
Evidence: needs a component the library does not have.
### Certificates for a recovered factor

#### Issue #104: a two-point certificate for a recovered factor

[#104](https://github.com/gabrielmongefranco/prime-capacitor/issues/104) would prove a
recovered factor prime using two independent points on a curve with complex
multiplication, which needs a much smaller helper prime than the usual one-point rule.
The [curve experiments](factor-curve-experiments.md) page gives the whole worked
example for 113.

Two steps of the argument are new. Hasse's bound gives `q^2 <= (sqrt(p) + 1)^2` and
hence `p >= (q - 1)^2`, so the candidate is prime when `(q - 1)^2 > sqrt(N)`; the page
states the final test but not the step that produces it, and not that the point must
have exact order `q` modulo every divisor prime for the argument to avoid assuming `N`
prime. The impossibility step is algebraic: if the complex multiplication map sends
`P` to `aP` at a divisor prime, applying it again gives `a^2` congruent to `-1` modulo
`q`, which cannot happen for `q` congruent to 3 modulo 4. That congruence is exactly
why the rule needs a proven prime `q` congruent to 3 modulo 4.

The machine-checked fixture asserts more than the prose example gives: that the curve
has good reduction, that 15 squares to `-1`, that `P` satisfies the curve equation,
that all three denominators together are coprime to 113, that the map sends `P` to
`(111, 35)` and then to `(2, 73)`, that `q - 1 = 6` is not a square modulo 7, and that
`(q - 1)^4 > N`. Reproduce it by running the test `test_rank_two_curve` from
`docs/research-notes/factor-evidence/factor-identities.py`.

A prototype would have to search suitable curves and points for recovered cofactors,
check denominators, good reduction, exact order and the integer size bound, compare
generation plus independent checking against existing elliptic-curve primality
proving, and treat the certificate change as a format review with work limits and a
negative case for every prerequisite. The project's
[certificate format](../certificate-format.md) defines exactly three step kinds, and
its elliptic-curve step takes a single point, so the issue's claim about the current
grammar holds. The size and frequency of useful certificates are unknown, and the
construction cost could exceed the existing primality proof. Evidence: prototyped.


Reviewed, and not worth building. The mathematics is right, and the worked
example checks out, but it is also what sinks it: because the two points
generate a subgroup of `q^2` points, the order of the curve must be divisible by
`q^2`, and the pairing forces `q` to divide `p - 1`. Curves with that much
torsion are rare enough that finding one costs more than proving the factor by
the routes already in the library. Evidence: prototyped.
### Analytic and geometric approaches

#### Issue #105: the cost of reading boundary zeros

[#105](https://github.com/gabrielmongefranco/prime-capacitor/issues/105) asks what it
costs to recover a divisor from the zeros that the missing Euler factors leave on the
edge of the critical strip. The
[geometry of a factor pair](factor-geometry.md) page gives the Euler product, the
location of the boundary zeros and the 15 against 45 example.

Several points are new. Solving `exp(-s log p) = 1` gives the zero set directly, and
the sign of the progression does not matter because the index runs over all integers.
The quantity an experiment would have to estimate is the spacing rather than any one
zero: consecutive boundary zeros for the prime `p` are `2 * pi / log p` apart, so the
spacing determines `p`. The central failure mode is that the progressions overlap. At
a zero the finite factors meet, so one observed zero does not say which prime supplied
it, and separating interleaved progressions is part of the cost. There is also no
multiplicity information at all: the product runs over distinct prime divisors, so
even a perfect reading of every spacing returns the radical of `N` and never the
exponents.

For the small control `N = 77`, the principal character coefficients agree with zeta
at `n` from 1 through 6, and the least prime divisor is 7, where `gcd(7, 77) = 7`.
The [earlier factoring research](../research-factoring.md) says a zeta-density scan
found the true factors of a small example and also false pairs next to it, without
giving numbers. They are `211 * 307 = 64,777` for the true pair and
`239 * 271 = 64,769` for a false pair eight away, which is how close a wrong answer
can land. Those zeta-only runs never implemented the principal-character boundary
method, so none of their measurements counts as evidence either way.

An experiment on small controls with known factors has to state the sampling oracle,
the truncation point, the working precision and the rule for telling overlaid
progressions apart. It has to return a proper divisor verified by exact division,
count every oracle evaluation in the cost, compare against plain greatest common
divisor sampling, and report how the cost scales with the smaller factor. The honest
framing the issue asks for is that this records an extraction problem and does not
claim a fast general factoring method.

Evaluating the principal character is cheap, since `gcd` is public in
`include/prime-capacitor/big-integer.hpp` using Lehmer's method. The library has no
Dirichlet L-function evaluator and no numerical zero finder, and its only character
code is the Jacobi-sum machinery that serves APR-CL, so an experiment starts from zero
on the oracle side. Evidence: derived only.


Reviewed, and not worth building. The mathematics holds and was confirmed
numerically, but every route to the measurement is either circular or costs more
than factoring the number outright. The one continuation that uses only
computable character values needs a sum over the residues coprime to `N`, which
is the thing being looked for. Evidence: prototyped.
#### Issue #106: the precision needed at the residue

[#106](https://github.com/gabrielmongefranco/prime-capacitor/issues/106) asks what
precision it takes to recover a factor sum from the residue of the principal
L-function at 1, which equals Euler's totient of `N` divided by `N`. The
[geometry of a factor pair](factor-geometry.md) page gives the residue, the target
accuracy of `1 / (2N)` and the recovery `p + q = N + 1 - phi(N)`.

The worked example runs end to end for `N = 15`. The residue is `8 / 15`, so
`phi(N) = 8` and `p + q = 8`; the discriminant is `64 - 60 = 4`, and the roots of
`z^2 - 8z + 15` are 3 and 5. The geometry page reaches the same sum for 15 by a
different route, through the divisor sum. The bound is strict enough at a rounding
boundary: perturbing the true residue by `1 / (3N)`, which is inside the tolerance,
still rounds to the right integer, so the guarantee does not degrade near a
half-integer.

The sharpest point is the failure mode for repeated factors, and it appears nowhere in
the pages. For `N = 45` the distinct prime support is the same as for 15, so the
residue is the identical `8 / 15`. The rounding step still returns `phi(45) = 24`
correctly, but the semiprime sum formula does not apply, because `46 - 24 = 22` is not
a factor sum. Prime powers and repeated factors therefore have to be screened and
tested separately from products of two distinct primes.

The circularity trap is worth stating plainly: the Euler product that contains the two
primes is an oracle for checking an experiment, and evaluating it from divisors you
already know is not a factoring method. A candidate evaluator has to deliver a
rigorous two-sided error bound for a single input, computed from `N` and computable
character values alone, and the cost accounting has to include working precision, the
truncation point of the series and bit complexity rather than the number of terms
alone. Before rounding, check that the certified interval around the scaled estimate
contains exactly one integer; afterwards, validate that the discriminant is a perfect
square and multiply the two roots back to `N`.

The earlier Ramanujan-sum experiment in the
[earlier factoring research](../research-factoring.md) stayed at its prime-input value
until the smaller factor entered the summation, which is the behavior this experiment
would need to avoid. There is no totient function in the public headers and no
numerical L-function evaluator, so the recovery step has no library support.
Evidence: derived only.


Reviewed, and the premise is off by one step. Precision is not the binding
constraint: about `log2(N) + 1` bits suffice, which is free in any
arbitrary-precision float, so measuring the precision would answer nothing. What
costs is the evaluator, and any estimate accurate enough determines the totient
exactly, which is equivalent to factoring. Evidence: prototyped.
#### Issue #109: certifying where two integer hulls differ

[#109](https://github.com/gabrielmongefranco/prime-capacitor/issues/109) would walk
two consecutive integer hulls together and try to prove long stretches identical,
since the vertices that vanish between them are exactly the factor pairs of `N`. The
[geometry of a factor pair](factor-geometry.md) page gives the inequality, the hull
size and both citations.

Three points are new. The converse step closes the argument: a vertex with `xy > N`
belongs to the integer set at level `N + 1`, and an extreme point that survives into a
convex subset stays extreme, so the disappearing vertices are exactly the factor pairs
with none unaccounted for. The output cost argument matters in bit terms: a hull of
about `N^(1/3) log N` vertices is exponential in the bit length of `N`, so even
logarithmic time per vertex leaves a full walk unusable, and that holds even when `N`
has only two prime factors. And the sampling trap is sharp: agreement at two sampled
slopes does not certify the interval between them, so a candidate walk has to emit a
checkable certificate for each skipped interval of supporting directions.

The experiment needs two separate exact hull enumerations as controls, and should
count vertices visited, certified angle ranges, failures to skip and the final exact
products, over primes as well as balanced, unbalanced and repeated-factor inputs. The
pages mention counting directions and visited vertices but not that control set.

The checked-in test `test_hull_supporting_lines` passes. It checks `N` from 2 to 24 on
a brute-force grid, verifying that the difference between the two levels equals the
factor pairs and that the supporting line exposes exactly the pair in question. It
implements no hull walk, no skipping certificate and none of the control set.
Evidence: prototyped for the identity, speculative for the method.


Reviewed, and the open part is the whole factoring problem rather than an
engineering gap. Two hulls share a support value in a direction exactly when the
minimizer at that level is not a factor pair, which was checked on a small
semiprime across every coprime direction. Certifying where they agree therefore
needs what the method was meant to find. Evidence: prototyped.
#### Issue #110: a weighted lattice count at two levels

[#110](https://github.com/gabrielmongefranco/prime-capacitor/issues/110) asks whether
two consecutive levels of the weighted count `H(N)`, the sum of `x` times the floor of
`N / x`, can be evaluated jointly and cheaply, since its first difference is the
divisor sum. The [geometry of a factor pair](factor-geometry.md) page gives the count,
the difference, the recovery of the factor sum and the published methods.

The reason the weight works is one sentence that is not on the page: the difference of
floors at `x` is the indicator of `x` dividing `N`, and the weight `x` multiplies that
indicator by the divisor itself, which is why the weighted count returns the divisor
sum while the unweighted one returns the divisor count.

Both discriminant computations are new too. For `N = 15` the discriminant is
`8^2 - 4 * 15 = 4`, giving roots 3 and 5. For `N = 25` the difference is
`1 + 5 + 25 = 31`; subtracting `N + 1 = 26` leaves 5, and `5^2 - 4 * 25 = -75`, so the
negative discriminant is the detectable failure signal for a prime square. The page
says the formula changes for a prime square but gives no numbers and does not note
that signal.

There is also a cross-reference nobody has drawn. The earlier Ramanujan-sum experiment
recorded in the [earlier factoring research](../research-factoring.md) also targeted
the divisor sum, and its partial sums first distinguished a composite only at the
smaller prime factor, which is the same cost as trial division. The geometry page does
not mention that a previous route to the divisor sum already failed on cost.

The issue says plainly that the proposal still needs its own running-time evidence and
that the cost of proving which weighted edges can be shared is open. The experiment
has to compare direct summation, grouped floor quotients, two independent weighted
walks and a joint computation on equal terms, reporting edge visits, integer
operations and memory. The checked-in test `test_weighted_divisor_sum` passes; it
verifies the first difference for every `N` from 1 to 100 by brute force and then the
two cases above. No walk is implemented and nothing is timed. The published checks
through `10^18` are reported second-hand and cover isolated values of `H(N)`, not the
joint two-level evaluation. Evidence: derived only for the cost question.


Reviewed, and the cost settles it. The identity is right, and the difference of
the weighted counts at consecutive levels is the sum of divisors, which for a
semiprime is the factorization itself: any method extracting it in some time is
a factoring method of that time, so the proposal assumes its own conclusion.
Evidence: prototyped; the cost derived only.
#### Issue #111: rational slopes over a short interval

[#111](https://github.com/gabrielmongefranco/prime-capacitor/issues/111) would choose
weights `u` and `v` so that the integer levels `s = ud + vN/d` over a short interval
are few, keeping the ones whose discriminant `s^2 - 4uvN` is a square. The
[geometry of a factor pair](factor-geometry.md) page gives the convexity argument, the
square test and the full example for 77.

Two points are new. The quadratic comes from multiplying `s = ud + vN/d` through by
`d`, which gives `ud^2 - sd + vN = 0` and explains why the roots carry a division by
`2u`. A square discriminant alone can therefore produce extraneous levels that are not
divisors, which is why the integrality, interval and division checks are all required
rather than optional. The endpoints also have exact integer formulas, and the page
asserts the answer without showing them. For `N = 77`, `u = v = 1` and the interval
from 7 to 9, the bottom is the integer square root of `4N` plus 1, which is 18, and the
top is the larger of `7 + 77 // 7` and `9 + 77 // 9`, which is also 18. The range is a
single level.

The honest negative belongs on the record. The issue states there is no measured
speedup over known short-interval methods, and adds that wide or poorly placed
intervals can erase any saving. The pages call unfavorable intervals important but
never say that no speedup has been measured. A comparison has to score the number of
levels left after exact square-residue filters, include the cost of finding the slope
and computing safe integer endpoints, and run against Lehman's and Hiary's methods on
favorable and unfavorable intervals at equal total cost.

The library has neither of those methods. The nearest baseline is `fermat_search` in
`src/key-audit.cpp`, public as `find_close_prime_factor`, whose header gives its reach
in terms of the square root of eight times the step budget, multiplied by the fourth
root of the input, with the budget defaulting to `2^20`. Any comparison would have to
bring its own implementations. The checked-in test `test_rational_slope` passes and
covers one input with `u = v = 1`; no other weight pair has been tried and nothing has
been timed. Evidence: prototyped.


Reviewed, and it is the method it proposes to be compared against. Substituting
`d' = ud` and `M = uvN` turns the weighted level into `d' + M/d'` and the
discriminant into `(d' - M/d')^2`, both checked over 2,000 random inputs, so the
weighted search is Fermat's difference of squares on `uvN`, which is Lehman's
method with multiplier `uv`. Evidence: prototyped.
#### Issue #113: restricted Fourier sums over the product

[#113](https://github.com/gabrielmongefranco/prime-capacitor/issues/113) asks what a
restricted or non-separable exponential sum over `xy mod N` could reveal. The
[geometry of a factor pair](factor-geometry.md) page gives the complete sum, its
derivation and the `k`-fold version.

The first new point is that this is an exact negative result rather than an untested
idea. For the separable, complete proposal the answer is settled: every dimension
returns the same divisor information that one ordinary greatest common divisor gives.
The pages state the identity but never label the dimensional variant as closed. A
second point follows from it: a more pronounced Fourier peak on its own yields no
exact divisor, so any variant has to end with an integer that splits `N`. For `N = 15`
and `t = 3`, the complete two-dimensional sum is 45 and the four-dimensional
counterpart is 2,025, while `gcd(3, 15) = 3` already supplies the divisor.

The reason exactly `gcd(t, N)` residues qualify is that the inner geometric series
over `y` is `N` when `N` divides `tx` and zero otherwise, and the count of qualifying
`x` is precisely `gcd(t, N)`. With independent coordinate pairs the whole sum factors
into identical copies, which is where the power comes from. The verification counted
those residues exactly and compared `N` times the count against `N * gcd(t, N)`, which
avoids the floating-point cancellation that would otherwise dominate near the peak. It
covered `N` in 15, 17, 45 and 77, over every residue `t` from 0 to `N - 1`, including
the prime 17 and the non-squarefree 45.

A restricted variant has to specify the weights, the allowable inputs, a precision
guarantee and the explicit rule that turns a measurement into a proper divisor. The
complete sum and the single greatest common divisor both serve as controls, the cost
has to include choosing the frequencies and every unsuccessful query, and the integer
split has to be verified independently before a hit is reported. The repository's
earlier higher-dimensional experiments used a different mechanism and measured the
cost of recovering an actual factor, so they are not evidence about this proposal.

The identity and both worked values reproduce exactly. The control the issue leans on
exists, since `gcd` is public in `include/prime-capacitor/big-integer.hpp`, but there
is no exponential-sum or discrete Fourier machinery anywhere in the repository, so the
complete-sum control would have to be written. Evidence: prototyped.


Reviewed, and measured, and it moves the wrong way. Summing the exponential over
a restricted square for `N = 10403 = 101 * 103` gives magnitude 33 at the
genuine factor 101 and 1,347 at 7, which shares no factor. Restriction does not
sharpen the peak, it destroys it, which closes the one case the geometry page
left open. Evidence: closed, premise does not hold.
### Issue status and prerequisites

This page keeps the research result for every idea studied, whether or not its issue is
still open, so nothing is lost when one is closed. For the current state of an issue,
open it on GitHub; this table records evidence and decisions, not issue status. The
evidence column says which ideas are built in the library, which were prototyped or
derived only, and which were measured. "None" in the last column means
the issue needs nothing from another issue, which is not the same as needing nothing
at all; several still need code or an outside tool that the project does not have.

| Issue | Short name | Evidence | Prerequisites |
|---|---|---|---|
| [#86](https://github.com/gabrielmongefranco/prime-capacitor/issues/86) | Proving a leftover factor of known shape | Built and measured | None |
| [#87](https://github.com/gabrielmongefranco/prime-capacitor/issues/87) | Keeping a divisor found during a primality check | In the library, measured | None; shares a contract question with [#88](https://github.com/gabrielmongefranco/prime-capacitor/issues/88) |
| [#88](https://github.com/gabrielmongefranco/prime-capacitor/issues/88) | Reusing the first screening result | In the library, measured | None; shares a contract question with [#87](https://github.com/gabrielmongefranco/prime-capacitor/issues/87) |
| [#89](https://github.com/gabrielmongefranco/prime-capacitor/issues/89) | Two square roots of minus one | Measured, not built | Nothing blocks it; the measurement says not to build it |
| [#90](https://github.com/gabrielmongefranco/prime-capacitor/issues/90) | Sharing setup across elliptic curves | Measured, not built | None; pairs with [#91](https://github.com/gabrielmongefranco/prime-capacitor/issues/91) |
| [#91](https://github.com/gabrielmongefranco/prime-capacitor/issues/91) | Running curves in batches | Measured and built | [#90](https://github.com/gabrielmongefranco/prime-capacitor/issues/90) shares the setup; [#103](https://github.com/gabrielmongefranco/prime-capacitor/issues/103) depends on this one |
| [#92](https://github.com/gabrielmongefranco/prime-capacitor/issues/92) | Ordering Williams seeds by residue class | Measured, not built | A certified factor progression, which [#95](https://github.com/gabrielmongefranco/prime-capacitor/issues/95) now supplies; [#99](https://github.com/gabrielmongefranco/prime-capacitor/issues/99) is in the library too |
| [#93](https://github.com/gabrielmongefranco/prime-capacitor/issues/93) | Building a trace with a chosen discriminant | Measured, not built | None for the construction; useful with [#92](https://github.com/gabrielmongefranco/prime-capacitor/issues/92) |
| [#94](https://github.com/gabrielmongefranco/prime-capacitor/issues/94) | Retrying Pollard's method with another base | In the library | None |
| [#95](https://github.com/gabrielmongefranco/prime-capacitor/issues/95) | Carrying a certified order through a split | In the library, measured | None; the worker now carries the claims and re-proves each one per part |
| [#96](https://github.com/gabrielmongefranco/prime-capacitor/issues/96) | A longer stride in Fermat's factor search | In the library | None; the search it needed turned out to belong with the certified orders rather than in the general worker |
| [#97](https://github.com/gabrielmongefranco/prime-capacitor/issues/97) | Deciding a cofactor below the cube bound | In the library | None; it sits straight after the square bound that [#95](https://github.com/gabrielmongefranco/prime-capacitor/issues/95) added, which is the lower half of the same rule |
| [#98](https://github.com/gabrielmongefranco/prime-capacitor/issues/98) | Listing divisors in a certified class | Prototyped | Not built: the ratio of logarithms reaches a quarter only for cofactors of about 24 bits. A lattice implementation, and [#96](https://github.com/gabrielmongefranco/prime-capacitor/issues/96) as baseline. [#95](https://github.com/gabrielmongefranco/prime-capacitor/issues/95) is in the library |
| [#99](https://github.com/gabrielmongefranco/prime-capacitor/issues/99) | Doubling the trial stride for Fermat numbers | In the library | None |
| [#100](https://github.com/gabrielmongefranco/prime-capacitor/issues/100) | Splitting a cyclotomic family without expanding it | Built, for an expanded value | None; shares the structured-number recognizer. The split itself is in the library as `split_aurifeuillean`, for both the fifth and sixth families, but it takes an expanded `BigInteger`: splitting before expansion would need an expression type the library does not have |
| [#101](https://github.com/gabrielmongefranco/prime-capacitor/issues/101) | Keeping a power formula alongside the residual | Derived only | Closed: the premise needs a sieve the library has no equivalent of. An outside research sieve, and a place to hold the formula |
| [#102](https://github.com/gabrielmongefranco/prime-capacitor/issues/102) | Sharing one algebraic side between two sieves | Derived only | Not built: needs a number field sieve the library does not have. [#100](https://github.com/gabrielmongefranco/prime-capacitor/issues/100), plus a sieve that can reuse one factor base |
| [#103](https://github.com/gabrielmongefranco/prime-capacitor/issues/103) | Genus-two curves against two ordinary curves | Derived only | Not built: the published ratio covers the first stage only, while the schedule spends most of its time in the second. [#91](https://github.com/gabrielmongefranco/prime-capacitor/issues/91) for the control, plus genus-two arithmetic |
| [#104](https://github.com/gabrielmongefranco/prime-capacitor/issues/104) | A two-point certificate for a recovered factor | Prototyped | Not built: the curve must carry the full torsion, which costs more to find than the routes already here. A certificate-format extension and its review |
| [#105](https://github.com/gabrielmongefranco/prime-capacitor/issues/105) | The cost of reading boundary zeros | Prototyped | Not built: every route to the continuation needs the quantity being sought. A certified L-function evaluator near the imaginary axis |
| [#106](https://github.com/gabrielmongefranco/prime-capacitor/issues/106) | The precision needed at the residue | Prototyped | Not built: precision is not the constraint, and an accurate enough estimate is equivalent to factoring. A certified evaluator at 1 with a two-sided error bound |
| [#109](https://github.com/gabrielmongefranco/prime-capacitor/issues/109) | Certifying where two integer hulls differ | Prototyped | Not built: the hulls agree exactly where the minimizer is not a factor pair. An exact hull enumerator for the two control walks |
| [#110](https://github.com/gabrielmongefranco/prime-capacitor/issues/110) | A weighted lattice count at two levels | Prototyped; the cost derived only | Not built: no walk was implemented or timed, and the difference of the counts is itself the factorization. An implementation of the published weighted walk |
| [#111](https://github.com/gabrielmongefranco/prime-capacitor/issues/111) | Rational slopes over a short interval | Prototyped | Not built: the substitution shows it is Lehman’s method with a multiplier. Lehman and Hiary implementations for the comparison |
| [#113](https://github.com/gabrielmongefranco/prime-capacitor/issues/113) | Restricted Fourier sums over the product | Measured | Closed: restriction destroys the peak rather than sharpening it. None |

### Conclusion

Most of the ideas still open are proved on paper and unmeasured in practice, so the next
step for almost all of them is a measurement rather than an implementation. The three
that stood alone, [#86](https://github.com/gabrielmongefranco/prime-capacitor/issues/86),
[#94](https://github.com/gabrielmongefranco/prime-capacitor/issues/94) and
[#99](https://github.com/gabrielmongefranco/prime-capacitor/issues/99), are built. The
certified-order group is almost done:
[#95](https://github.com/gabrielmongefranco/prime-capacitor/issues/95),
[#96](https://github.com/gabrielmongefranco/prime-capacitor/issues/96) and
[#97](https://github.com/gabrielmongefranco/prime-capacitor/issues/97) are all in the
library, and the claims that
[#98](https://github.com/gabrielmongefranco/prime-capacitor/issues/98) needs are
validated and carried through every split. Open the issue you pick, read the report section this page
links to, and record the numbers in `factor-evidence/` so the next person can trace
them.

### Additional resources

- [Research index](README.md)
- [Finding and proving large prime factors](prime-factor-research.md)
- [Elliptic curves for finding and proving factors](factor-curve-experiments.md)
- [Factor orders and numbers given by a formula](factor-orders-and-power-forms.md)
- [The geometry of a factor pair](factor-geometry.md)
- [Reproduction commands and data](factor-evidence/factor-reproduction.md)
- [Earlier project factoring work](../research-factoring.md)
- [Certificate format](../certificate-format.md)
- [Factoring and proofs guide](../factoring-and-proofs.md)

[Back to project README](../../README.md)
