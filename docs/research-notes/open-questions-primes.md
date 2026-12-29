<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Open research questions on finding and proving primes

[Back to project README](../../README.md)

This page collects the research questions about finding and proving primes, most
of which are still open because the thing each asks for has not been built or
has not been measured. It keeps the full measurement for a question even after
its issue closes, so nothing is lost; the decision for a closed one is in
[Research questions already settled](settled-questions.md), and the current
state of any issue is on GitHub rather than here. The page records the
mathematics, every figure that was measured, and what a person would have to
settle before starting. Nothing here is a promise about a release.

Several of these issues measured the library as it stood before pull requests
#117 to #122 merged. Where that is true, the section says so, because a new
attempt has to measure again against the current code.

Two terms appear throughout. ECPP is elliptic curve primality proving, the method
the library uses for general large numbers. A discriminant is the whole number
that selects which family of curves a proof step may use.

The sections below are grouped: elliptic-curve proofs first, then prime
generation, then arithmetic and bounds.

### Issue #67: second pass over a wider discriminant table

The library ships a fixed table of 1,225 discriminants whose class number is at
most 16. When a proof step runs out of them, the search gives up. Issue
[#67](https://github.com/gabrielmongefranco/prime-capacitor/issues/67) asks for a
second pass over a much larger list, so the step has more candidate curve orders
to choose from.

The experiment appended 7,988 descriptors with `|D|` at most 50,000 and class
number 17 to 64, for 9,213 descriptors in total. They were appended in
class-number order, then by `|D|` inside each class number. The order matters,
because the descent walks the table by index, so the order fixes the whole search
tree. The prototype wraps the stock table in an `available_entries()` function
that joins the stock array to a generated `extra-wide.inc`, and it replaces three
stock uses of `class_polynomial_entries()` and `class_polynomial_count`. Appended
entries carry `first_word = UINT32_MAX` as a marker meaning that the coefficients
are not compiled into the binary. When `class_polynomial_modulo` sees that marker
it looks for `cache/<discriminant>`, and runs `python3 setup.py <discriminant>`
through `std::system` when the file is missing. That run-time call into Python,
together with a plain-text cache on disk, is why the variant cannot ship as it
stands, and it is the link to issue #68.

The evidence is a working patched build, and the stock runs it is compared
against are in `experiment-evidence/03-elliptic-curves/`, whose `study-notes.md`
records the discriminant ordering, the generation policy and the budgets, whose
`results.tsv` and `long.tsv` hold the per-case verdicts, timings, memory, steps,
backtracks and certificate sizes, and whose `pari-results.txt` holds the PARI
control. The shared-prefix figures for issue #74 come from
`experiment-evidence/04-pocklington/reuse.jsonl` and `main.jsonl`. Three
1,536-bit inputs produced
certificates, and the successful proof of `2^1536 - 3453` used only three
discriminants from the extension, at `|D|` equal to 11048, 12323 and 11747.
Everything else in the 7,988 entries was unused on that input. The executable
grew by 133,840 bytes and the coefficient cache held 10,389 bytes. Peak resident
memory was 8.88 MiB in the parent and 9.25 MiB in the generator child, measured
separately, so no figure for simultaneous peak memory exists. On a 3,072-bit
stress case the stock build used up its 16 backtracks after 53.665 CPU seconds.
The wide run found 127 descending steps and then reached its 210-second cap on
parent CPU, for 220.273 combined CPU seconds and no checked certificate. A
complete list of candidate steps is an intermediate result, not a proof. PARI
proved the same input in 83.172 CPU seconds and checked its own certificate in
4.565 seconds. The build was pinned to commit
`b4341a6b8fca82a14298eb451000bf624de26d46`, compiled with `-O3 -DNDEBUG
-DPRIME_CAPACITOR_THREADS`, one thread and seed 1. The harness runs the base-2
strong test, calls `detail::prove_ecpp_unchecked`, and reports a prime only after
`detail::checked_ecpp_certificate` accepts the chain, sending a composite verdict
through `confirmed_ecpp_composite`. It records wall time, parent and child CPU
from `getrusage`, both peak memory figures, steps, backtracks, discriminants
tried, square roots, strong tests, the work counter and certificate bytes. Three
chosen inputs cannot estimate a success rate over a random population, and
nothing here measures one.

Before this can ship, issue #68 has to supply class-polynomial coefficients
inside the library, because the prototype calls Python while a proof is running.
The design the issue proposes is the fixed table first and then a second pass
under a stated budget, with failed searches charged against the work counter and
an `unknown` verdict still returned when curve construction or checking cannot
finish. Issue #70 is the limit that remains at 3,072 bits once a chain exists.

### Issue #68: class-polynomial coefficients computed in the library

Issue [#68](https://github.com/gabrielmongefranco/prime-capacitor/issues/68) asks
for the class polynomials that curve construction needs to be computed inside the
library, instead of shelling out to the repository's Python table tool during a
proof.

For a discriminant `D`, the Hilbert class polynomial is the product of
`(X - j(tau))` over the reduced ideal classes, and its degree is the class number
`h`. Where its conditions hold, the smaller gamma2 class invariant can be used
instead, which keeps the coefficients smaller. The generated include chose `j`
when the discriminant is divisible by 3 and gamma2 otherwise. That is a
mechanical rule rather than a proof that the invariant applies, so a provider
inside the library would have to justify it. The reference generator already runs
four checks that a native provider has to reproduce. It compares the coefficient
size against Enge's theorem, using `enge_bound_bits(discriminant) + 1`, and
treats a larger bound as a self-check failure. When gamma2 is selected, it checks
that the gamma2 polynomial divides the `j` polynomial under the cube
substitution. It checks that the polynomial is monic and of degree equal to the
class number. It checks distinct-root behavior modulo a prime. The experiment
enumerated fundamental discriminants by reduced forms and sorted each form set
consistently, which is what makes the table order reproducible.

The main mathematical risk is precision. Coefficients are recovered from
finite-precision complex evaluation, so an implementation inside the library
needs either a rounding guarantee or an independent exact check. No native
implementation has been written or timed, so everything about its cost is
unmeasured. The cost context from the issue #67 runs is small. In the successful
1,536-bit case only three polynomials beyond the stock table were needed, and a
repeat with a warm cache used 12.120 CPU seconds against 12.786 cold, so
generation cost about 0.67 seconds of a 12.8-second proof. In the profiled
3,072-bit replay the generator children used 3.108 of 212.733 combined CPU
seconds. On these inputs, coefficient supply is a question about coverage and
deployment rather than speed. Replay does not write a fixed number of files: the
historical stress run generated eleven new polynomials, while its instrumented
replay generated six, because a cold-cache run that hits a CPU cap stops in a
different place.

The issue asks for a cache keyed by discriminant and invariant, with bounded
memory and an encoding validated before use, every generated polynomial compared
against the pinned Python implementation, and the resulting certificate passed
through the ordinary checker. Compiling a precomputed subset into the binary is
offered as a useful comparison for size and startup time rather than the full
answer. This issue has no prerequisite of its own, and it blocks issue #67.

#### The precomputed subset, measured

The comparison the issue asks for has now been made, and the answer is that a
larger table is not the way to supply these coefficients.

Start with what the prover actually asked for. The three discriminants the
1,536-bit proof needed beyond the stock table are `|D| = 11048`, `11747` and
`12323`, with class numbers 26, 26 and 29. Those class numbers were checked
against Wolfram's `NumberFieldClassNumber`, along with the largest `|D|` found
at each class number from 17 to 29, and all ten agreed with the enumeration
here. So a table that covers that proof has to reach class number 29, not the
24 that a first guess suggested.

Enumerating every fundamental discriminant with `|D|` at most 300,000 gives
3,538 of them with class number at most 29. The counts by class number up to 16
match Watkins' Table 4, which the generator already checks. For class numbers 17
through 25 the same table as reproduced by Wolfram MathWorld, which cites page
907 of that paper, gives 45, 150, 47, 350, 85, 139, 68, 511 and 95, and all nine
agree with the enumeration here. Above class number 25 the paper itself was not
reachable, so those counts rest on this enumeration alone; the largest `|D|`
found at class number 29 is 166,147, which leaves a wide margin below the search
limit but is not a proof of completeness.

Generating all 3,538 polynomials with every self-check enabled took 551 seconds.
The result extends the shipped table rather than replacing it: the first 1,225
entries and all 80,582 of their coefficient words are identical, so no existing
proof or certificate changes. What it costs:

| Class number | Entries | Coefficient words | Compiled table | Against the shipped table |
|---|---|---|---|---|
| 16, as shipped | 1,225 | 80,582 | 0.64 MB | 1.0 |
| 24 | 2,620 | 354,501 | 2.84 MB | 4.4 |
| 26 | 2,905 | 421,125 | 3.37 MB | 5.2 |
| 29 | 3,538 | 614,265 | 4.91 MB | 7.6 |

The source file grows from 1.83 MB to 13.7 MB over the same range.

The cost grows faster than the coverage, which is what settles it. Class number
28 alone adds 151,164 words, more than the whole shipped table, and buys 457
discriminants. Paying 4.3 MB to raise the ceiling from 16 to 29 covers one
documented proof and leaves the next input to fail in the same way: the
experiment that motivated this issue carried descriptors for class numbers 17
through 64, and its 3,072-bit replay had generated eleven new polynomials before
it hit its own CPU limit. A table cannot follow that, so the remaining route is
to compute a polynomial when the prover selects a discriminant.

That leaves the method. Floating-point reconstruction, which is what the Python
tool does, would need a high-precision complex type that this library does not
have, and the rounding guarantee would become the whole correctness argument for
an exact library. Computing the polynomial modulo small primes and rebuilding it
with the Chinese remainder theorem keeps every step in exact integer arithmetic
and reuses the modular and polynomial code already here, so that is the route
worth trying next. Nothing of it is written, and none of its cost is measured.

Evidence: measured for the table, derived only for the method; nothing built.

### Issue #69: calibration of chain-completion estimates

Issue [#69](https://github.com/gabrielmongefranco/prime-capacitor/issues/69) asks
for the statistical model of how often a proof chain completes to be checked
against what the prover really does, instead of against a simplified backtrack
rule.

The model's constants come from a sum of `t_D/h_D` over class numbers, with
`t_3 = 3`, `t_4 = 2` and 1 otherwise. That sum is 141.7988 for the stock table
and 369.1486 for the wide table. Multiplying by `20e^gamma`, which is the 2^20
smoothness bound, gives mean numerators of 5,051.08 and 13,149.61, and the
smaller 1,357-entry expansion gives about 6,998. This is a first moment only, and
the independent Poisson law behind it is an assumption rather than a derived
fact. Conditioning on genus also changes the supply by residue class: for the
wide table the expected number of candidate orders runs from 228.71 at residue 23
modulo 24 to 619.54 at residue 1, so a single mean for each bit length hides a
factor of about 2.7.

Two checks exist beyond the 30,000-tree simulations already written up. An
independently coded 100,000-tree run, using the source's own counter, gave
95.316%, 72.732% and 0.349% at 4,096, 6,144 and 8,192 bits. A generating-function
check defines `H_b(z)` and `S_b(z)` for failure and success by the pops spent in
a subtree, with `Hbar` and `Sbar` averaging over the child-size decrement.
Writing `lambda = 13150/b` gives `H_b = exp(lambda(z*Hbar - 1))` and
`S_b = Sbar(1 - H_b)/(1 - z*Hbar)`, with `H = 0` and `S = 1` at a terminal leaf.
Truncating after `z^16` and summing the success coefficients at one-eighth-bit
resolution, with the decrement rounded each way, brackets the three rates at
95.3280% to 95.3281%, 72.4756% to 72.7039% and 0.3615% to 0.3822%. These are
convergence checks on the model and not bounds on the prover.

No real input at 4,096 bits or above has been run to a terminal result. The three
real inputs were stopped at 2,474, 6,065 and 8,094 bits, with 2, 1 and 0 pops
spent, and only the 4,096-bit input completed separate primality certification.
Their success rates are therefore unmeasured, and none of the model figures has a
counterpart from a real input. One piece of positive validation exists: the
accelerated descent matched native arithmetic on all 58 edges of a 1,536-bit
control. The wide-table figure of 64% at 8,192 bits with 256 backtracks belongs
beside the corrected rule, which lowers the 16-backtrack figure to 0.37%.

The study the issue proposes samples fixed-bit odd integers by rejection,
certifies them independently, and logs edges, fallback gains, exhausted pops,
wall time, CPU and the work budget. Completion of the descent and acceptance of a
checked certificate are reported separately, interrupted searches are treated as
censored, the exact table ordering is preserved, and the stock 16-pop rule is
modeled rather than the leaf-only rule. The issue includes a complete
100,000-trial simulator with fixed seed `2026120706 + b`, a 30,000-tree
comparison of the two conventions with its raw output (4,096 bits: 28,593 under
both rules; 6,144 bits: 21,734 against 24,706; 8,192 bits: 112 against 743), and
the generating-function program. A held-out corpus and independent certification
of the sampled inputs are what the work needs first. The wide-table columns are
only meaningful if issues #67 and #68 land.

Two details in the source matter for anyone picking this up. Both
`++statistics.backtracks` sites in `src/ecpp.cpp` fire on an exhausted pop,
including an internal level that once had options, and both compare against
`maximum_backtracks = 16`. The model's eight-bit minimum does not match the
source either, because `minimum_bits_gained = 8` is only a preference, and the
small-gain fallback accepts a `q` gaining as little as one bit once the whole
table has been tried.

### Issue #70: cost of modular polynomial powering

Issue [#70](https://github.com/gabrielmongefranco/prime-capacitor/issues/70) aims
at the single operation that dominated a 3,072-bit proof: raising a linear
polynomial to a large power while splitting the class polynomial.

The instrumented replay recorded 19 phases with inclusive and exclusive parent
CPU and call counts. The exclusive seconds and the number of calls entered were:
genus 0.107 with 95,314 calls, discriminant square roots 73.242 with 20,988,
Cornacchia 3.006 with 20,988, small-factor stripping 8.375 exclusive of 8.725
inclusive with 7,960, strong tests 23.217 with 6,400, load 0.008 with 18,
generate 0.006 with 6, polynomial powering 92.101 with 42, polynomial GCD 0.046
with 41, curves 0.008 with 17, `y` square roots 0.830 with 24, Jacobian
arithmetic 2.566 with 48, affine arithmetic 5.600 with 34, integer GCD 0.354 with
157,466, and other 0.044. The timers are nested, so inclusive rows must not be
added together, and generator CPU is measured in the child processes rather than
here. The call counts make the cost of one call visible: 42 powering calls cost
92.101 seconds, about 2.2 seconds each, while 41 polynomial GCDs cost 0.046
seconds in total. The replay stopped inside a powering call at `|D| = 823`, at
zero-based curve step 17.

Over an odd prime field, a split can be obtained from a power of `X + c` modulo
the current factor polynomial, followed by a GCD. The coefficients live modulo
the candidate integer, so during a primality proof a failed inverse can reveal
that the modulus is composite. Keeping that composite-detection behavior matters
as much as finding a root on prime inputs. One distinction the earlier write-up
blurs is worth keeping: the 73.243 seconds of descending discriminant square
roots and the 92.151 seconds of ascending root finding are different operations,
and pooling them would misdirect the work.

The issue proposes timing powering and reduction at the degrees and moduli the
ascent really selects, trying reused polynomial buffers or a precomputed modulus
reducer, verifying each returned root by polynomial evaluation, exercising the
factor-discovery exits on non-units, and comparing complete checked proofs
against the PARI control and the two successful 1,536-bit stock cases. The source
qualifies one of those suggestions. `power_of_linear` in
`src/polynomial-roots.cpp` already allocates its residue, product and scratch
coefficients once per call and reuses them across every exponent bit, so buffer
reuse is largely done at that level. What is not done is anything cheaper than
the current schoolbook square, which multiplies every pair of residue
coefficients at a cost quadratic in the degree for each bit, followed by a
coefficient-by-coefficient reduction against the monic modulus. A precomputed
reducer or a faster polynomial multiplication is where a speedup would come
from. The factor-discovery exits the issue wants preserved do exist:
`polynomial_gcd`, the
monic-multiple step and the division step each return a `factor` when a leading
coefficient has no inverse, and `RootSearch::Outcome::factor` returns it.

The evidence is one instrumented replay of one input on one machine, and no
prototype of a faster root finder exists. A realistic large workload for this
depends on issues #67 and #68, because the 3,072-bit case only reaches the ascent
with the wider table. The two successful 1,536-bit stock cases and the PARI
control can be used without them.

### Issue #84: batch remainder trees across candidate curve orders

Issue [#84](https://github.com/gabrielmongefranco/prime-capacitor/issues/84) asks
whether small primes can be stripped from many candidate curve orders at once
through one shared product tree, instead of one order at a time. The idea comes
from fastECPP (Morain, arXiv math/0502097) and was noted in the elliptic-curve
study notes, then deferred.

Two identities make the batch step exact. For an order `m_i` and a prime product
`P_B`, `gcd(m_i, P_B mod m_i) = gcd(m_i, P_B)`. If `m_i` divides a parent product
`M`, then `(P_B mod M) mod m_i = P_B mod m_i`. Together they justify propagating
remainders down a product tree even when two orders share primes. This method
has a limit: a squarefree prime product detects each small prime once only, so
removing
repeated valuations still has to finish on its own at each leaf. The batch step
replaces the detection, not the whole strip.

The saving is measured and small. In the 3,072-bit replay, small-factor stripping
used 8.725 of 108.394 descent CPU seconds, about 8%. A batch version would also
pay to prepare candidates that the serial search would never reach, because that
search stops as soon as a usable order appears. No prototype exists and no
speedup has been measured.

The 76-order cofactor-only experiment from issue #71 processed individual orders,
including repeated prime powers, so it gives a per-leaf oracle to compare a batch
result against. The proposed design builds a small product tree over a fixed
block of candidate orders, reduces the prime product down the tree, compares each
residual cofactor against the serial result, and varies block size and bound,
while preserving candidate order, the work counter and short-circuit behavior in
the exact search. It records tree memory, how many candidates went unused, CPU
and certificates per budget. The premise holds in the source: `src/ecpp.cpp`
strips each candidate order one at a time inside the per-discriminant loop, with
`small_prime_bound = 1 << 20`, and returns as soon as a usable `q` is found. The
profiled workload that makes the 8% figure meaningful comes from the wider table
in issues #67 and #68, and issue #70 is a much larger target in the same proof,
so this should not come first.

### Issue #85: parallel discriminant selection inside one descent level

Issue [#85](https://github.com/gabrielmongefranco/prime-capacitor/issues/85) asks
whether several discriminants can be tested at the same time inside one step of
the descent, rather than one after another in table order.

A level visits discriminants in a fixed order. Genus-character checks filter
them, modular square roots and Cornacchia's algorithm supply the traces, and
prospective curve orders are then screened for the next cofactor. The next level
depends on which cofactor is selected, so only the work inside one level can run
in parallel. When a discriminant gives a valid representation `4n = u^2 + |D|v^2`,
the candidate orders include `n + 1 + u` and `n + 1 - u`, with extra unit-related
traces for the exceptional discriminants. Different discriminants can yield
different viable children.

Of 108.394 CPU seconds of profiled descent, 73.243 went to discriminant square
roots, 23.217 to cofactor tests and 3.006 to Cornacchia. About two thirds of
descent time therefore sits in the one operation that parallel workers would
duplicate or share. Nothing parallel has been built or timed.

The real risk is determinism. Returning whichever thread finishes first changes
the deterministic search tree, so a single timing comparison against the serial
run becomes ambiguous, because a faster run may simply have found a different
chain. The root cache is a second complication: it already shares repeated
prime-discriminant roots within a level, so speculative duplicate roots across
workers can erase the parallel saving, and the issue asks for a comparison
against a run with independent per-worker caches to measure exactly that.
Accounting has to stay meaningful as well, since each new root is charged
`3 * exponentiation_work(level.n)` today and running out of budget returns
`out_of_work`. The proposed design has a small block of workers prepare
discriminants at one level and retire them in table order, preserving genuine
composite evidence, the small-gain fallback, replay after a pop and the work
limit, while counting elapsed time, total CPU, unused discriminants, peak memory
and checked certificates on new inputs.

The source agrees with the issue. `src/ecpp.cpp` takes `entries[level.next_entry++]`
in table order, skips on `genus_characters_allow`, calls
`level.roots.root_of(discriminant)` and charges `3 * exponentiation_work(level.n)`
for each new root. `DiscriminantRoots` is constructed for each level and caches
prime-discriminant roots. The exceptional traces are in `DownRun::curve_orders`,
where discriminant 4 adds `2v` and discriminant 3 adds `(u + 3v)/2` and
`|u - 3v|/2`. A realistic large workload depends on issues #67 and #68, and issue
#70 remains the larger measured cost in the same proof.

### Issue #63: a generator returning a prime and a root of unity together

Issue [#63](https://github.com/gabrielmongefranco/prime-capacitor/issues/63) asks
for a prime of the shape `N = 1 + k·2^m` in a fixed residue class, so that a
single modular power both proves the number prime, with a short follow-up check,
and hands back an element whose order is exactly `2^m`. An exact
number-theoretic transform needs such an element.

Three parts of this are not written up anywhere else. The first is a
normalization rule for the multiplier. For a requested root order the multiplier
`k` may be even, and the extra factors of two have to be moved out of `k` into
the exponent before the number is recognized as a classical Proth number. The
second is an acceptance test for the returned root that the caller can run
independently of the proof: for `w = 3^k mod N`, check that `w^F = 1` and that
`w^(F/2) = -1`. The research page records only that every accepted root passed
the exact-order check. The third is the interface. The generator would be opt-in,
take the order, a search interval and an effort limit, and return the prime and
the root together, with a stated way for the caller to learn that the interval
ran out before a prime was found. No policy for exhaustion is written down
anywhere. One obligation also sits with the caller rather than the library: the
measured classifier runs on preselected inputs, and its cubic branch requires the
caller to have established that `N < F^3`, so the size guard is not the
classifier's job.

The timing comparison in the issue measures the library as it was before the
widened Proth test merged. `src/special-forms.cpp` now carries
`divisor_pair_exists` and `decide_proth_number` for `k < 2^(2m)`, from issue #64
and pull request #118, so the cases the issue measured as 13.554 against 0.518,
156.775 against 2.048 and 2,623.680 against 6.899 CPU milliseconds, all with `k`
near `F`, are decided by the library's own Proth path today. The example
`4289 = 67·2^6 + 1`, described in the research page as beyond the Proth cutoff,
is inside the current range as well, because 67 is less than `2^12`. Any future
benchmark has to run against the merged test.

Nothing in the library returns a root of unity to a caller. The only
`root_of_unity` code is internal: `ntt_root_of_unity` in
`src/polynomial-arithmetic.cpp`, which has order `2^32` modulo fixed transform
primes, and `CyclotomicRing::root_of_unity_exponent`, used by APR-CL. Both
prerequisites, issue #64 for the widened Proth test and issue #72 for a
constructed prime with a certificate, are now in the library, so no library work
blocks this. What remains is the generator layer, which has never been built, and
a correction to the issue's own speed comparison.

### Issue #114: a guaranteed exact bit length for single-witness generation

Issue [#114](https://github.com/gabrielmongefranco/prime-capacitor/issues/114)
proposes a short window inside the requested bit range where a published theorem
guarantees enough primes of the right shape, so that a single-witness generator
can promise a prime of exactly the requested size instead of a prime somewhere in
the family. None of it is in the documentation today. The first study recorded
only that the Lamzouri, Li and Soundararajan bound applies from the start of the
class and gives no guarantee for a requested bit length or a search begun at an
arbitrary offset, and this issue is the proposed answer to that gap.

For a target bit length `b` of at least 84, the construction sets
`F = 2^ceil(b/3)`, `Q = 6F` and the center `x = 3·2^(b-2)`. The reduced class is
`n = 1 + F (mod 2F)` together with `n = 2 (mod 3)`. The odd multiplier fixes the
number of twos in `n - 1`, gives `n = 5 (mod 12)`, and keeps `n < F^3` across the
whole bit interval, which is what the quadratic factor test needs.

The guarantee is analytic. Here `phi(Q) = 2F`. With
`h = phi(Q)(2b + 16)ceil(sqrt(x))`, Theorem 1.1 of Dudek, Grenié and Molteni,
using the Table 1 row `(alpha, delta, rho, m') = (1, 0, 8, 46)`, gives at least
`sqrt(x)` primes in `|p - x| < h` in that class, provided
`x >= (46 phi(Q) log Q)^2` and `h >= phi(Q)(2 log x + 8)sqrt(x)`. The second
condition follows from `log x < b`. For the first,
`sqrt(x)/phi(Q) >= sqrt(3)·2^(b/6)/(4·2^(2/3))` while
`log Q <= log 6 + (b + 2)log 2/3`; at 84 bits the lower bound exceeds 4,400
against under 1,000 for `46 log Q`, and the ratio only grows. This rests on the
generalized Riemann hypothesis for Dirichlet L-functions. The window stays inside
the requested bit length because `h/x <= (2b + 16)(1 + 1/sqrt(x))/(sqrt(x)/phi(Q))`
is below `1/3` throughout the range, so the whole window sits inside
`[2^(b-1), 2^b)`. The window holds at most `2h/Q + 1 = O(b sqrt(x))` integers of
the class, which gives `O(b)` expected uniform draws with replacement. The issue
includes a short reference implementation of `window(bits)`, returning the low and
high endpoints, the modulus `Q` and the residue, with an assertion that the
window lies inside the bit interval.

The theorem controls availability and expected search only. Each individual
verdict still comes from the elementary fixed-witness power and the quadratic
factor test, neither of which needs any hypothesis. The issue also includes
timings that were never published: medians over five seeds in the GMP-backed
generator, cubic family against ordinary Proth family, of 0.428 against 0.490
milliseconds at 128 bits, 1.963 against 0.767 at 256, 2.102 against 1.828 at 512,
8.827 against 62.975 at 1,024, 192.337 against 240.358 at 2,048, and 4.335
seconds against 2.739 seconds at 4,096. The two families draw different
candidates, so these numbers rank nothing, and the issue says so itself.

In the library today, `construct_prime` already returns a prime of exactly the
requested size, but by the Pocklington route, and it rejects a candidate whose
bit length is wrong rather than appealing to a guarantee. No single-witness
generator exists, so this guarantee has nothing to attach to yet. The class here
has odd `k < F^2`, which the merged widened Proth test `decide_proth_number`,
with `k < 2^(2m)`, already decides, so the verdict for each candidate is library
behavior today even though the search guarantee is not. The prerequisite is issue
#63. If that generator is built, the rounding proof and the theorem's hypotheses
belong with any interface that claims a search guarantee.

### Issue #74: a shared certified prefix for several primes of one size

Issue [#74](https://github.com/gabrielmongefranco/prime-capacitor/issues/74) asks
whether several primes of the same size can share one proven child prime, so the
same certified chain is not rebuilt for each of them.

The raw experiment record adds detail to the one paragraph already written up.
The seeds were 314159, 271828, 1618033, 1414213 and 1732051, and the terminal
draws were 298, 203, 121, 1,103 and 1,228. That spread of roughly ten to one
across seeds is the real cost driver, and it is far larger than the prefix
saving. The shared prefix was 1,430 bytes and each full certificate 2,691 bytes,
identical for all five, so the prefix is about 53% of every standalone
certificate. Both runs produced the same prime and the same certificate bytes,
so the experiment repeats.

End to end the saving is about 2%. The shared-prefix extension work totaled 1.581
CPU seconds against 1.514 for the repeated-prefix arrangement; the extension work
is the same either way, and the 32 milliseconds saved on construction sit against
roughly 1.5 seconds of terminal search. The construction-only comparison
overstates what a caller would feel. A real saving may sit elsewhere. Native full
verification of one certificate took a median of 4.557 milliseconds, while
verifying the shared `q` on its own took 0.869 milliseconds, so re-checking an
identical prefix is about 19% of each full check. That is the figure a
verification cache would be competing for, and it is the only quantified case for
the idea. Of the three separate costs, which are constructing the prefix, writing
it into each proof, and verifying an identical prefix repeatedly, only
construction was benchmarked.

Any cache has to respect one correctness rule: a previously checked prefix
provides no evidence about the parent. For every result the checker must still
confirm that the immediate child proves the same `q`, that `q` divides
`N_i - 1`, and that the parent's own witness passes. Only the repeated work below
that point can be cached. There is also a distribution caveat, because fixing the
factor shared by every `N_i - 1` changes the distribution of the outputs, so
these primes are not drawn the same way as independently generated ones. Nothing
in the library can share a prefix today, since `construct_prime(bits, seed)`
rebuilds the whole chain on every call and exposes no batch entry point. The
prerequisite, issue #72, is in the library. This is worth keeping open at low
priority, with the writing and verification costs measured before any new
multi-proof format is designed.

### Issue #75: a cube-root certificate step

Issue [#75](https://github.com/gabrielmongefranco/prime-capacitor/issues/75) asks
whether one certified child prime `q` can prove a larger parent, with `N`
below `q^3` instead of `(q+1)^2`, by ruling out the only composite shape that can
survive in that wider range.

The step that connects the existing Pocklington witness to the wider bound is an
order hypothesis stated in certificate terms. For a prime `q`, `z^q = 1 mod N`
together with `gcd(z - 1, N) = 1` forces the order of `z` to be exactly `q` at
every prime divisor of `N`. Every divisor is then `1 mod q`, and a composite
below `q^3` has exactly two prime factors. The general-`q` arithmetic that
follows is already written up under "Exact decisions below the cube bound" in the
factoring notes, which derive it from a certified common order instead. The
powers-of-two version is library code today.

The size guard cannot be dropped. For `N = 91` and `q = 3`, both factors 7 and 13
are `1 mod 3`, but `91 > 27 = q^3`, so only the explicit size guard rejects the
number. A checker that applies the rule without the guard calls 91 prime. The
certificate format has no step of this kind: `docs/certificate-format.md` defines
exactly three kinds, `step ecpp`, `step pocklington` and `step small`, and the
Pocklington step's conditions are the square bound. Adding this rule means a new
versioned step with its own size and work limits, not a loosened Pocklington
step. The issue asks for negative fixtures covering square moduli, a passing
power on a composite, repeated factors, a zero remainder when `K` is reduced
modulo `q`, and an input above the cube bound, with every child bound to the
claimed `q` before the order witness is used.

Nothing is measured for a general `q`. The branch only checked the analogous
arithmetic for powers of two, and every completed Pocklington certificate, the
8,192-bit fixture included, used the ordinary square bound. The saving in links,
bytes, checking time or generation time is unknown. A cube bound would allow
roughly `3/2` as many bits of growth per link, which suggests fewer links, but no
run supports a figure. Issue #64 supplies the powers-of-two precedent and is in
the library. A separate checker prototype and a format version are needed before
anything ships, and the generator from issue #72 is the thing to compare against.
The decision needs a side-by-side comparison against unchanged version 1 chains
in a prototype checker before the certificate grammar is touched at all.

### Issue #77: a Mersenne exponent as a direct input

Issue [#77](https://github.com/gabrielmongefranco/prime-capacitor/issues/77) asks
for an entry point that takes the exponent `p` and runs Lucas-Lehmer on `2^p - 1`
directly, so proofs can go past the 131,072-bit limit that the ordinary integer
input imposes. That ceiling is real: `maximum_big_integer_bits` is
`PC_BIG_INTEGER_MAX_BITS` in `include/prime-capacitor/big-integer.hpp`,
documented as `2^17`.

Two arithmetic rules belong with such an entry point and appear on no research
page. A composite exponent can be rejected at once, because if `p = uv` with `u`
and `v` both above 1, then `2^u - 1` divides `2^p - 1`. A prime exponent proves
nothing on its own: `2^67 - 1` is composite although 67 is prime. The research
page records the nonzero residue for `2^67 - 1` as a correctness control but
never draws the rule from it. Treating a prefix of the recurrence as a verdict
would also be wrong, because only the final residue decides.

The measurement harness has two modes, which the research pages do not explain.
In `full`, the recurrence starts at 4 and runs `p - 2` rounds. In `window`, it
starts from a deterministic dense state, so the timing does not measure small
early values, and runs a fixed number of rounds. Both use the same recurrence and
the same GMP oracle, so either can be checked independently, and the harness
signature is `full|window p rounds threshold repeat check`. One measured figure
from above the ordinary capacity is not on any research page:
`experiment-evidence/05-mersenne/beyond-storage.csv` and `EXPERIMENT.md` give a
median of 0.668 CPU seconds with schoolbook against 0.0678 with Karatsuba for one
round at 2,976,221 bits, over three alternating pairs, with a Karatsuba workspace
of 1,486,864 bytes and the GMP check passing on all six rows. That is a ratio of
9.8 at that width. The pages carry only the agreement with GMP and the scratch
size.

The entry point itself was never built, so there is no evidence about its cost,
its error handling or its interface. It would have to validate the exponent and
the required allocation before starting, rather than failing part way, handle
`p = 2` as its own case, and define an outcome for a run that exhausts its
resources or is cancelled. Test coverage would need prime exponents giving both
prime and composite Mersenne numbers, composite exponents, and inputs on both
sides of the general interface's limit. The resource shape does not change: `O(p)`
bits of state and `p - 2` strictly sequential rounds for an odd prime `p`. The
existing exponent-based Mersenne reduction in `src/special-forms.cpp` is the
piece this would reuse.

This no longer waits on [#78](https://github.com/gabrielmongefranco/prime-capacitor/issues/78)
to be built, though the two remain linked. An entry point could be built today
on the square that is already there, and a faster square would change how long
it takes rather than whether it works. The two still belong together because a
transform is what makes the larger exponents bearable, not because one has to
come first.

What it would cost depends on which square is underneath, and the spread is
wide enough that a single figure would mislead. The shipped square takes about
13 milliseconds at 1,048,576 bits on the machine used below, so an exponent near
a million needs about a million of them: roughly three and a half hours on one
core, strictly sequential. The vector transform in the section on #78 does the
same square in about 3 milliseconds on the same machine, which would be closer
to an hour. Both are scenarios built from one square time and a round count,
not timings of a run that was made, and neither includes the reduction each
round needs. The widest value the library can hold is
`big_integer_capacity_bits`, 2,097,152, so exponents up to about two million are
within reach of the storage that exists; the ordinary input ceiling of 131,072
bits is the only thing in the way, which is exactly what this issue proposes to
lift.

So the open question is no longer arithmetic but interface: whether the library
should offer a call that runs for hours on one core, and what it reports when it
is cancelled or runs out of resources. That is a design decision rather than a
measurement, and it is the reason this is still open. Evidence: measured, not
built.

One sentence in the surrounding documentation is now stale, although the issue
does not repeat it. Section 5 of the first report still says that the Mersenne
path uses a quadratic schoolbook square for every step, while
`src/special-forms.cpp` now picks Karatsuba above a width threshold and allocates
its scratch once, from pull request #119. That sentence should be corrected.

### Issue #78: exact transform squaring against Karatsuba

Issue [#78](https://github.com/gabrielmongefranco/prime-capacitor/issues/78) asks
for a measurement of whether an exact convolution-based square beats the
Karatsuba square inside the Lucas-Lehmer loop at very large widths, and where the
crossover sits. Neither study benchmarked any transform, so the crossover is
genuinely unknown and the issue claims no number for it. The second review
withdrew its earlier estimate that no transform could win below 131,072 bits.

The coefficient bound that makes an exact transform provable is not written down
anywhere in the documentation. Write `s` as the sum of `d_i B^i` for `i` from 0
to `L-1`, with `0 <= d_i < B`. Every coefficient of the ordinary square is at
most `L(B-1)^2`. A set of CRT moduli whose product exceeds that bound recovers
every unsigned coefficient exactly before carrying. A centered or cyclic encoding
needs the matching signed or folded bound instead. A power-of-two transform must
first compute the linear convolution at length at least `2L - 1`, and only then
carry and reduce modulo `2^p - 1`. Mersenne reduction is cheap because
`2^p = 1 mod (2^p - 1)`, so the high half folds back into the low part. The pages
assume this and never state it.

A fair comparison has to put transform setup, carry propagation and exact
reconstruction inside the cost of one complete Lucas-Lehmer round rather than
outside it. It should report setup cost separately from the cost of a round
that reuses it, the cost of each complete round, and the final answers for both
a prime and a composite exponent, on dense states rather than on a value whose
bits are all set. The measurements below do all of that except scratch bytes,
with two limits on how they were taken. Every figure is elapsed time on an
otherwise idle pinned core, not process CPU time. And in the whole-recurrence
comparison the transform's clock starts after its own setup, while the
library's covers everything the public call does, so the transform column is
the rounds alone. The
GMP oracle already used for windows checks multiplication, subtraction of 2 and
the ordinary remainder, so it can validate a transform path unchanged, in
`experiment-evidence/05-mersenne/bench.cpp`. What decides whether a crossover
helps a caller is setup amortization and the cost of verification, not raw
asymptotics.

The project is not starting from nothing. The library already contains an exact
number-theoretic transform with CRT reconstruction, in
`src/polynomial-arithmetic.cpp`. It uses transform primes of the form
`c * 2^32 + 1`, each above `2^61`, so each contributes at least 61 bits, and
`ntt_primes_needed` sizes the modulus set from
`2 * modulus_bits + ceil(log2(length)) + 1` bits. That is the same bound shape the
issue derives, implemented and in use for polynomial products. The missing piece
is wiring an equivalent transform to integer squaring and measuring it, rather
than inventing the reconstruction argument. The issue describes that file only as
polynomial transform code for comparison, and no research page mentions the
existing transform at all. Nothing blocked the measurement, and it has now been
made twice. Issue #77 would let a win be used above 131,072 bits as well as at
it.

Measured twice, with two transforms, and the answer depends on which one.

Both programs square a dense value both ways and check the rebuilt integer
against the library's own square at every width they time, on every input they
time, over the same code path they then time. Both stop with a non-zero exit
code if any width disagrees. The runs below are on one Intel Xeon core at
2.60 GHz, pinned, with GCC 13.3.

Read each table against its own library column and not across the two. The two
programs time the same library square at 131,072 bits and get 0.47 and 0.61
milliseconds, because they do different things between timings and leave the
caches in different states. Within one program the three columns are paired on
the same input in the same loop, which is what the ratios rest on.

#### An ordinary transform

[transform-against-karatsuba.cpp](transform-against-karatsuba.cpp) is a plain
radix-2 transform over two 31-bit primes, with precomputed roots and Shoup
multipliers and 16-bit coefficients. Its time includes the Chinese remainder
step for every coefficient and the carry pass that follows it, because the
library's square returns a whole integer and a comparison that left those out
would be of different amounts of work. Milliseconds for one square with the
plan kept across squares, which is the figure a recurrence would see; building
the plan afresh each time adds about 0.8 milliseconds at 131,072 bits and 6.7
at a million:

| Width | All ones | Dense | The library's square | Dense ratio |
|---|---|---|---|---|
| 131,072 bits | 2.24 | 3.75 | 0.47 | 7.9 |
| 262,144 bits | 4.81 | 8.05 | 1.43 | 5.6 |
| 524,288 bits | 10.36 | 16.80 | 4.30 | 3.9 |
| 1,048,576 bits | 21.76 | 36.00 | 13.02 | 2.8 |

The two input columns matter more than they look. An earlier run of this
program used a value with every bit set, and that value is about 40 per cent
cheaper for this transform than a dense random one of the same width, because
the branches in its butterflies become predictable. A Lucas-Lehmer state is
dense and random after the first few rounds, so the dense column is the one
that describes the work. The all-ones column is kept because the earlier
figures quoted in this project were taken on it.

The library's square really is of the Karatsuba shape: dividing its time by the
count of 64-bit words raised to 1.585 gives 2.65, 2.69, 2.70 and 2.72
nanoseconds across those four widths, which is flat.

Taking the dense ratios alone, the lead shrinks by about a factor of 1.41 for
each doubling, which would put this implementation level with the shipped
square somewhere near eight million bits. That is a scenario, not a
measurement: it extrapolates four points three doublings past the last of them,
and four times past the widest value the library can hold.

#### A transform written for the processor

[ifma-square-and-recurrence.cpp](ifma-square-and-recurrence.cpp) is the same
idea built for one instruction: the AVX-512 integer multiply-add on 52-bit
lanes. It uses a single prime, q = 262131 * 2^32 + 1, which is below 2^50 and
large enough that one prime recovers every coefficient of a square exactly at
every width the library can hold. Products are reduced by Montgomery's method
with R = 2^52, and residues are kept below 2q so that a butterfly costs one
conditional subtraction rather than three. Median microseconds for one square
on a dense input, on the same machine and the same core:

| Width | The library's square | Transform, plan built each time | Transform, plan kept |
|---|---|---|---|
| 131,072 bits | 627 | 765 | 352 |
| 262,144 bits | 1,627 | 1,495 | 823 |
| 524,288 bits | 4,592 | 3,019 | 1,706 |
| 1,048,576 bits | 13,419 | 6,087 | 3,246 |

With the plan kept, which is what a recurrence does, this transform is 1.8
times faster than the shipped square at 131,072 bits, the widest input the
public interface accepts, and 4.1 times faster at 1,048,576. Built fresh for
each square it loses at the public limit and draws level just above it. It is
also far faster than the ordinary transform above. Comparing the two against
each program's own library column, which is the only sound way to compare them,
the ordinary one costs 7.9 times the shipped square at 131,072 bits on a dense
input and this one costs 0.56 times, so the gap between the two transforms is
about 14. That is the figure this project got wrong: an earlier version of this
page assumed a tuned transform would be three to five times faster, divided the
measured ratios by that, and concluded that no implementation could win at the
public limit. The assumption was the whole basis of the conclusion, and it was
low by a factor of three to five.

#### Whole recurrences

A square is not a round, so the same program runs the whole Lucas-Lehmer
recurrence both ways and compares the answers. Seconds on one core:

| Exponent | Public primality test | Transform recurrence | Answer |
|---|---|---|---|
| 86,243 | 20.04 | 27.76 | Prime, both ways |
| 131,071 | 61.65 | 48.38 | Composite, both ways |

At 131,071, the public limit, the transform finishes the whole recurrence 1.27
times faster. At 86,243 it loses, and the reason is padding rather than
arithmetic: a state of 86,243 bits is 5,390 places of 16 bits, and the next
power of two above twice that is 16,384, which is the same length the 131,071
state uses. The transform does identical work for both exponents while the
shipped square does less for the smaller one. A length that is not restricted
to powers of two, or a cyclic transform that halves the length, would remove
that; neither is in this prototype.

Two limits on all of these numbers. The public primality test includes
screening and wrapper work that the prototype does not, and the prototype's
clock starts after its own setup, so the recurrence column is not a measured
speedup of an integrated interface. The setup left out builds the same
16,384-point plan that the fresh-plan column above pays for, which is under a
millisecond against tens of seconds of rounds, so it does not explain the
difference either way.

And this prototype is not the fastest possible, nor even stable against its own
build. The [review of this work](https://github.com/gabrielmongefranco/prime-capacitor/pull/138#pullrequestreview-6537690492)
published a vector kernel of its own, which was rebuilt from that source and
rerun here on the same pinned core. Every square it produced agreed with the
library at 131,072, 262,144, 524,288 and 1,048,576 bits, on an all-ones input
and a dense one alike. Measured against its own library column, which is the
only sound way to compare two programs, it is 3.95 times faster than the
shipped square at 131,072 bits on a dense input, 585 microseconds against 148,
and 8.60 times faster at 1,048,576, 13,376 against 1,555. The same ratios for
this prototype are 1.78 and 4.13, so the published kernel is about twice as
fast as this one at both widths, on this machine.

That rerun needs describing, because the harness published beside the kernel
chooses a value with every bit set at every power-of-two width and so prints no
dense row at any of the four. What ran here was the kernel alone: the review's
`square.cpp` down to the end of its `Stock` structure, together with its
`dense` helper, with the single `#include <gmpxx.h>` dropped, since only the
oracle below those lines uses it. A driver timed `Transform<true>` the way the
program above times its own, taking the library's own multiplication as the
oracle and checking every result against it, with `dense(bits, bits * 130 + 7)`
for the dense input and `2^bits - 1` for the all-ones one, eleven samples at
each width and the median of those. It was built with
`-std=c++17 -O3 -DNDEBUG -DPRIME_CAPACITOR_THREADS -march=native` against the
static library and run under `taskset -c 2`. The clock is the review's own,
thread CPU time, which is why the library column there is not the one in the
table above; the ratios are taken within that single run.

The figure of 132.6 microseconds quoted in that review was taken on another
machine and on a value with every bit set. The second half of that is worth
separating out: this prototype costs 352 on that pattern as well as on a dense
one, because its butterflies are branch-free, so the input pattern does not
account for the difference. How much of the remainder is the machine and how
much is the kernel was not separated here. Splitting this
program's kernel into its own translation unit, with no change to the code, ran
the 131,071 recurrence in 38.4 seconds rather than 48.4. So the measured column
here is one build of one implementation's number, not a bound in either
direction.

What this settles and what it does not. It settles that the shipped square is
not the right one at every width the library accepts: on a processor with this
instruction, a transform beats it at the public input limit, by a factor of 1.8
on the square and 1.3 on a whole recurrence for this prototype, and 3.9 on the
square for the faster kernel measured beside it. It does not settle that
such a path should ship. That needs a runtime check for the instruction, a
scalar fallback, agreement with the existing path on a corpus rather than two
exponents, and a decision about carrying a second squaring route for one
processor family. Those are the questions the issue should now hold.

The reconstruction question the issue raises does not arise for either
program. Two 31-bit primes cover every product coefficient in the first, and
one 50-bit prime covers them in the second, both checked against the library's
own square at every width timed, so nothing is rounded and no floating-point
bound is needed. Evidence: measured, not built.

### Issue #81: a deeper GCD presieve across a stream of candidates, now closed

Issue [#81](https://github.com/gabrielmongefranco/prime-capacitor/issues/81) asks
whether removing candidates with a single greatest common divisor against a large
product of small primes pays once the cost is spread over a whole stream of
candidates. The documented conclusion covers one candidate at a time, at one
candidate size and one product size, and it is negative.

The raw file holds a second, much cheaper tier that the documented conclusion
never mentions. `experiment-evidence/06-miller-rabin/sieve-overhead.tsv` holds
60 rows, and they are three candidate widths by two product sizes by ten
observations each. The two products are the two sieve bounds: every prime
through 65,536, which is 94,027 bits, and every prime through 1,048,576, which
is 1,510,928 bits. The research page quotes only the deeper of the two, so the
documented conclusion rests on the worse of the two measurements.

Medians by candidate width, in milliseconds, straight from that file:

| Width | Shallow product, 94,027 bits | Deep product, 1,510,928 bits |
|---|---|---|
| 128 bits | 0.022195 | 0.390413 |
| 256 bits | 0.025405 | 0.367475 |
| 512 bits | 0.035310 | 0.669143 |

The 0.390 milliseconds quoted elsewhere in this project is the 128-bit deep
median and is correct. An earlier version of this page said that figure matched
nothing in the file; that was wrong, and came from pooling the deep rows across
all three widths instead of reading the 128-bit ones.

Against those costs stand two things measured here. A candidate that survives
the search's own screening to 4,096 and is then rejected costs 0.0068
milliseconds at 128 bits, 0.0144 at 256 and 0.0504 at 512. And a search reaches
7.0 such survivors at 128 bits, 10.1 at 256 and 33.5 at 512, counted over twenty
searches at each width. A whole `next_prime` call takes about 1.07, 8.79 and
132.0 milliseconds at those three widths.

Each bound removes a different share of what is left. Survival through a sieve
to bound B runs with the reciprocal of the logarithm of B, so among candidates
that already survived 4,096, extending to 65,536 removes 24.86% and extending to
1,048,576 removes 39.87%. Those two numbers are one minus the product of
(1 - 1/p) over the primes each extension adds, and they must be paired with the
cost of their own product. The earlier table paired the shallow cost with the
deep yield, which flattered the shallow tier.

Paired correctly, in milliseconds saved per search:

| Width | Shallow saved | Shallow cost | Shallow net | Deep saved | Deep cost | Deep net |
|---|---|---|---|---|---|---|
| 128 bits | 0.012 | 0.155 | -0.144 | 0.019 | 2.733 | -2.714 |
| 256 bits | 0.036 | 0.257 | -0.220 | 0.058 | 3.711 | -3.654 |
| 512 bits | 0.420 | 1.183 | -0.763 | 0.673 | 22.416 | -21.743 |

As a share of the search that is -13.4%, -2.5% and -0.6% for the shallow bound
and -253.6%, -41.6% and -16.5% for the deep one. So a presieve charged to every
candidate loses at every width measured, and the deeper bound loses by an order
of magnitude more. To break even the shallow tier would have to cost less than
0.0017 milliseconds a candidate at 128 bits, 0.0036 at 256 and 0.0125 at 512;
it costs 0.022, 0.025 and 0.035.

The headroom explains why the loss shrinks as the numbers grow rather than
turning into a gain. Everything other than the proof of the answer is 24.0% of
`next_prime` at 128 bits, 6.1% at 192, 4.0% at 256, 1.3% at 512 and 1.4% at 768.
The proof of the one number that turns out to be prime is the rest, and no
screening change can reach it.

That leads to an estimate for the batch case the issue actually asks about.
Amortizing the product across a stream can only reduce the cost column; it
cannot raise the column of what is saved. So the figure to compare a batch
presieve against is the saving with a presieve that cost nothing at all:

| Width | Shallow bound, free | Deep bound, free |
|---|---|---|
| 128 bits | 1.11% | 1.77% |
| 256 bits | 0.41% | 0.66% |
| 512 bits | 0.32% | 0.51% |

Read those as model estimates for this candidate stream and this machine, not
as a ceiling on anything. Two of the three inputs are modelled rather than
measured. The hit fraction is the expected one for uniform residues, 24.86% and
39.87%, while the hits actually seen on a stream differ from it; an independent
run on another machine saw 25.80%, 24.16% and 26.17% at the shallow bound. And
the cost charged to a removed candidate is the mean cost of all rejections, not
the cost of the particular candidates a presieve removes, which was never timed
on its own. Either input can move the figure in either direction, so it bounds
nothing. The survivor counts and rejection costs behind it also come from
ordinary `next_prime` calls at three widths, and a different workload changes
them: a stream with longer gaps reaches more survivors per answer, and a stream
of fixed-size candidates with no proof at the end has no proof to be dwarfed by.

An independent batch replay on another machine, charging for the product tree,
the greatest common divisors and the remaining rejections, found the shallow
bound a small win at 512 bits, worth 0.103% of search CPU in 15 paired blocks
out of 15, and a loss at 128 and 256. The same run's free estimate for its own
stream was 0.359%, so the measured saving is about a third of what the model
allows for that stream. The 0.32% above is this project's estimate for a
different stream, and the two are close, but a measured saving and a modelled
one are not the same quantity and neither limits the other.

That also corrects a looser figure given earlier. Taking the screening share of
a search, 24.0% at 128 bits, and removing two candidates in five from it
suggests something near a tenth of a search, but that treats the whole non-proof
share as rejections. It is not: at 128 bits the rejections measure 0.048
milliseconds of the 0.26 that the non-proof share covers. What the remaining
0.21 goes to was not timed here, so this page does not say.

Two things are deliberately not claimed. There is no 768-bit presieve sample, so
no net figure is given at that width. And none of this is a measurement of a
batch implementation: the batch columns here are what the per-candidate
measurements allow, and the one batch replay quoted above was run elsewhere.

The shape of the result matches
[#66](https://github.com/gabrielmongefranco/prime-capacitor/issues/66), screening
candidates in parallel, which was closed for the same reason: the screening is
not where the time goes. For an ordinary search the recommendation stands, which
is to skip the presieve, and the issue closed on that. Evidence: measured, not
built; the decision is recorded in
[Research questions already settled](settled-questions.md).


A presieve has two correctness traps. If `gcd(n, P_B)` equals `n`, the whole
candidate is built from small primes and needs separate handling. If `n` is
itself one of the sieve primes, divisibility cannot be used to reject it. The
worked example in the issue uses the primes 2, 3, 5, 7, 11 and 13 with `P` their
product: `gcd(101, P) = 1`, `gcd(35, P) = 35` and `gcd(13, P) = 13`. The idea is
also coupled to the smaller-witness-bound argument. If all prime bases through
`X` pass and a separate sieve has proved that every prime factor exceeds `T`,
then the proper-divisor argument uses `N/d > max(X, T)`, so the analytic side
only tightens when the presieve saves more than it costs.

A batch comparison has to include building the product, enumerating candidates,
handling boundary primes and cleaning up failed batches, measured against three
alternatives at the same bound: the existing segmented sieve, a reusable
prime-product plan, and a batch remainder tree. It should report proof survivors,
correct nearest-prime answers where those apply, CPU for each input and peak
memory, and it should start with workloads that keep many candidates, since those
are the only ones where amortization can pay. One limit remains: the
largest first witnesses seen in finite samples cannot bound witnesses for all
composites.

Nothing blocks the experiment, though it needs more writing than it first looks.
The segmented sieve and the prime tables are in the library, and so is the
arithmetic a batch remainder tree is built from: `src/batch-gcd.cpp` provides
Newton reciprocals and Barrett remainders on unbounded `Words` values through
`reciprocal_of` and `remainder_by_reciprocal`, and its header records its own
measured crossover. What it does not provide is the predicate a presieve needs.
`batch_gcd_words` answers a different question, the one from the weak-key paper
it cites: for each value, the greatest common divisor of that value and the
product of all the other values in the batch. A presieve wants each candidate
against one fixed product of small primes, the same divisor every time. So the
experiment can reuse the reciprocal and remainder routines, and must build its
own product tree and descent over them.

### Issue summary

| Issue | Prerequisites | Evidence status |
|---|---|---|
| [#67](https://github.com/gabrielmongefranco/prime-capacitor/issues/67) | #68 before shipping; #70 is the remaining limit at 3,072 bits | Prototyped and measured on three chosen inputs and one stress case; no population success rate |
| [#68](https://github.com/gabrielmongefranco/prime-capacitor/issues/68) | None; it blocks #67 | Measured for the precomputed subset, at four class-number cutoffs and against the discriminants the prover asked for; derived only for the method that would replace it, and nothing of that is written or timed |
| [#69](https://github.com/gabrielmongefranco/prime-capacitor/issues/69) | A held-out corpus and independent certification; wide-table columns need #67 and #68 | Measured in simulation; speculative for real inputs, none of which reached a terminal result |
| [#70](https://github.com/gabrielmongefranco/prime-capacitor/issues/70) | Realistic workload needs #67 and #68; the 1,536-bit cases and the PARI control do not | Measured from one instrumented replay on one machine; no prototype |
| [#84](https://github.com/gabrielmongefranco/prime-capacitor/issues/84) | The 76-order corpus from #71 as oracle; workload from #67 and #68; behind #70 | Derived only; the 8.725 of 108.394 CPU seconds is measured, the speedup is not |
| [#85](https://github.com/gabrielmongefranco/prime-capacitor/issues/85) | Workload from #67 and #68; a fixed retirement order and a serial trace; behind #70 | Derived only; the 73.243 / 23.217 / 3.006 CPU second split is measured, nothing parallel is |
| [#63](https://github.com/gabrielmongefranco/prime-capacitor/issues/63) | #64 and #72, both in the library; no library work blocks it | Measured, but against the library before #64 merged; the generator itself is unbuilt |
| [#114](https://github.com/gabrielmongefranco/prime-capacitor/issues/114) | #63, which does not exist yet; #72 is already in the library and shows the exact-size contract works | Derived only |
| [#74](https://github.com/gabrielmongefranco/prime-capacitor/issues/74) | #72, which is in the library | Measured for construction; the verification cache has never been measured |
| [#75](https://github.com/gabrielmongefranco/prime-capacitor/issues/75) | #64, in the library; a checker prototype and a format version before shipping | Derived only; nothing measured for a general `q` |
| [#77](https://github.com/gabrielmongefranco/prime-capacitor/issues/77) | None; #78 no longer has to come first | Measured for the arithmetic; the hours-per-exponent figures are scenarios from one square time, and the interface was never built |
| [#78](https://github.com/gabrielmongefranco/prime-capacitor/issues/78) | None to measure; #77 to use a win above 131,072 bits | Measured on one processor family: two transforms timed against the shipped square at four widths and against two whole recurrences, all checked for agreement; nothing built into the library |
| [#81](https://github.com/gabrielmongefranco/prime-capacitor/issues/81) | None; the sieve, the prime tables and the reciprocal and remainder routines of `src/batch-gcd.cpp` are in the library, but its `batch_gcd_words` answers a different question and a presieve tree would have to be written | Measured for one candidate at a time, at three widths and both sieve bounds; the batch case here is an estimate modelled from those measurements, not a measurement and not a bound |

### Conclusion

Twelve questions remain open. Six concern elliptic-curve proofs, where the
largest measured cost is polynomial powering in issue #70 and the hardest
blocking piece of work is class polynomials inside the library in issue #68. Four
concern prime generation, where the pieces exist in the library and what is
missing is a generator layer. Two concern arithmetic and bounds. The third one
there, the presieve of issue #81, has had its decision and its issue is closed:
skip it for an ordinary search. The transform of issue #78 was measured too and
still needs one, namely whether to carry a second squaring route for a single
processor family. To pick one up, open its issue, read the matching section
above, and re-measure against the current library before trusting any figure
that predates pull requests #117 to #122.

### Additional resources

- [Research index](README.md)
- [Seven experiments in finding and proving larger primes](prime-capacitor-research.md)
- [Second review of the seven prime-finding experiments](second-review.md)
- [Second round of questions between the two studies](round-two.md)
- [A smaller witness bound, written up but not used](smaller-witness-bound.md)
- [Orders and power forms in factoring](factor-orders-and-power-forms.md)
- [An ordinary transform against the shipped square](transform-against-karatsuba.cpp)
- [A vector transform against the shipped square and the whole recurrence](ifma-square-and-recurrence.cpp)
- [Certificate format](../certificate-format.md)
- [What makes the library exact](../exact-library.md)
- [Fast elliptic curve primality proving (Morain)](https://arxiv.org/abs/math/0502097)

[Back to project README](../../README.md)
