<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Open research questions on finding and proving primes

[Back to project README](../../README.md)

This page collects the research questions about finding and proving primes that
are still open. Each one has a GitHub issue, and each is open because the thing
it asks for has not been built or has not been measured. The page records the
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
to be built, though the two remain linked. That issue has now been measured: an
untuned exact transform loses to the shipped square at every width the library
can hold, and at the public input limit it loses even against a transform five
times faster. So an entry point could be built today on the square that is
already there. What a faster transform would change is how far past the limit
the entry point stays practical, which is why the two still belong together.

What it would cost is now known too. A square at 1,048,576 bits takes 9.08
milliseconds, so an exponent near a million needs about a million of them, which
is two and a half hours on one core, strictly sequential. The widest value the
library can hold is `big_integer_capacity_bits`, 2,097,152, so exponents up to
about two million are within reach of the storage that exists; the ordinary
input ceiling of 131,072 bits is the only thing in the way, which is exactly
what this issue proposes to lift.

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
outside it. It should report setup cost, CPU for each complete round, scratch
bytes, and the final residues for both a prime and a composite exponent, on
identical dense states, paired with the same starting value and round count. The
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
existing transform at all. Nothing blocks the measurement. Issue #77 is what
would let any win be used above 131,072 bits.

Measured, and the crossover is above everything the library can hold. The
program is [transform-against-karatsuba.cpp](transform-against-karatsuba.cpp),
which squares a dense value both ways and first checks that the two agree, so
the timings are of a transform that is right. It uses two 31-bit transform
primes with precomputed roots and Shoup multipliers, and 16-bit coefficients,
which keeps every product coefficient below the pair's product. Taken on an
Intel Xeon processor, built with GCC 13 at -O2.

Both sides produce a whole integer. The transform's time includes the Chinese
remainder step for every coefficient and the carry pass that follows it, not
only the two convolutions, because the library's square returns a whole integer
too and a comparison that left those out would be of different amounts of work.
The program checks the rebuilt integer against the library's square before
timing anything, over the same code path it then times.

| Width | Transform | The library's square | Transform cost |
|---|---|---|---|
| 131,072 bits | 2.40 ms | 0.33 ms | 7.27 times |
| 262,144 bits | 4.92 ms | 1.03 ms | 4.78 times |
| 524,288 bits | 10.63 ms | 3.07 ms | 3.46 times |
| 1,048,576 bits | 22.08 ms | 9.38 ms | 2.35 times |

The library's square really is of the Karatsuba shape: dividing its time by the
word count raised to 1.585 gives 1.86, 1.85, 1.91, 1.91 and 1.91 nanoseconds
across those widths, which is flat. The transform's lead grows by about a factor
of 1.4 for each doubling, so this implementation would draw level near 6 million
bits.

That is above `big_integer_capacity_bits`, which is 2,097,152, so this
transform loses at every width the library can represent, and at the public
input limit of 131,072 bits it loses by a factor of 6.6.

How far that carries depends on how well a transform is written, and the honest
answer is: not as far as the paragraph above would suggest on its own. A
transform built for speed, with a higher radix and vector instructions, is
usually three to five times faster than this one. Dividing the measured ratios
by that factor:

| Width | As measured | Three times faster | Four times | Five times |
|---|---|---|---|---|
| 131,072 bits | 7.27 | 2.42 | 1.82 | 1.45 |
| 262,144 bits | 4.78 | 1.59 | 1.19 | 0.96 |
| 524,288 bits | 3.46 | 1.15 | 0.87 | 0.69 |
| 1,048,576 bits | 2.35 | 0.78 | 0.59 | 0.47 |

A ratio below one means the transform wins. So a transform three times faster
than this one would overtake the shipped square between 524,288 and 1,048,576
bits, and one five times faster between 131,072 and 262,144. Only the figure at
the public input limit survives whatever the implementation: even a fivefold
transform is about half as fast again there, so for the inputs the library
accepts today the shipped square is the right one.

Above that limit the question is open and turns on the implementation, which is
the opposite of what a first reading of the measured column suggests. That also
restores the pairing the issue asserts: a transform becomes interesting exactly
in the range that [#77](https://github.com/gabrielmongefranco/prime-capacitor/issues/77)
would open up, so the two belong together after all. Settling it needs a
transform written for speed and measured, not this one.

The reconstruction question the issue raises does not arise here. Two transform
primes of 31 bits cover every product coefficient exactly, checked against the
library's own square at 1,024, 4,096 and 16,384 bits, so nothing is rounded and
no floating-point bound is needed. Evidence: measured, not built.

### Issue #81: a deeper GCD presieve across a stream of candidates

Issue [#81](https://github.com/gabrielmongefranco/prime-capacitor/issues/81) asks
whether removing candidates with a single greatest common divisor against a large
product of small primes pays once the cost is spread over a whole stream of
candidates. The documented conclusion covers one candidate at a time, at one
candidate size and two product sizes, and it is negative.

The raw file holds a second, much cheaper tier that changes the conclusion.
`experiment-evidence/06-miller-rabin/sieve-overhead.tsv` holds 60 rows, not one
set: 30 at a product of 94,027 bits and 30 at 1,510,928 bits, all for 128-bit
candidates. The shallow tier costs a median of 0.0256 milliseconds, with a
minimum of 0.0198 and a maximum of 0.0568, which is roughly 5% of the 0.47
millisecond proof rather than 83%. Only the deep tier is mentioned in the
research page, so the documented conclusion rests on the worse of the two
measurements.

Measured against what a presieve would actually replace, at the widths where
both sides have numbers, and it loses at every one of them.

The shallow tier of `experiment-evidence/06-miller-rabin/sieve-overhead.tsv`
holds medians by candidate width, not one figure: 0.022195 milliseconds at 128
bits, 0.025405 at 256 and 0.035310 at 512, with no samples at 768. Those are the
only presieve costs that can be used, and only at those three widths.

Against them stand two things measured here. A candidate that survives the sieve
to 4,096 and is then rejected costs 0.0068 milliseconds at 128 bits, 0.0144 at
256 and 0.0504 at 512. And a search reaches 7.0 such survivors at 128 bits, 10.1
at 256 and 33.5 at 512, counted over twenty searches at each width.

A deeper sieve would pay its own cost on every survivor and save the rejection
of about two in five of them, since survival runs with the reciprocal of the
logarithm of the sieve bound. That gives:

| Width | Survivors | Rejections saved | Presieve cost | Net | Share of the search |
|---|---|---|---|---|---|
| 128 bits | 7.0 | 0.019 ms | 0.155 ms | -0.136 ms | -12.7% |
| 256 bits | 10.1 | 0.058 ms | 0.257 ms | -0.198 ms | -2.3% |
| 512 bits | 33.5 | 0.675 ms | 1.183 ms | -0.508 ms | -0.4% |

So it is a loss at every width that has been measured, and worst where the
headroom is largest. For the presieve to break even it would have to cost less
than two fifths of the rejection it replaces, and at 512 bits, where it is
closest, it costs 0.035 against a rejection of 0.050.

The headroom explains why the loss shrinks rather than turning into a gain.
Everything other than the proof of the answer is 24.0% of `next_prime` at 128
bits, 6.1% at 192, 4.0% at 256, 1.3% at 512 and 1.4% at 768. The proof of the
one number that turns out to be prime is the rest, and no screening change can
reach it, so by 512 bits even a presieve that cost nothing could win only about
one part in two hundred.

The batch case the issue actually asks about is bounded by the same table
without needing its own measurement. Amortizing the product across a stream can
only reduce the presieve column; it cannot raise the column of rejections
saved. So the best a batch presieve could possibly do is the saving with a
presieve that costs nothing at all, which is 0.019 milliseconds at 128 bits,
0.058 at 256 and 0.675 at 512: **1.78%, 0.66% and 0.51%** of the searches those
widths take. A presieve that was free, perfectly amortized and instant would
still win under two per cent, and less as the numbers grow.

That also corrects a looser bound given earlier. Taking the screening share of
a search, 24.0% at 128 bits, and removing two candidates in five from it
suggests a ceiling near a tenth of a search, but that treats the whole
non-proof share as rejections. It is not: at 128 bits the rejections measure
0.048 milliseconds of the 0.26 that the non-proof share covers, the rest being
the sieving itself. The free-presieve figures above are the real ceiling.

One thing is deliberately not claimed: there is no 768-bit presieve sample, so
no net figure is given at that width.
The shape of the result matches
[#66](https://github.com/gabrielmongefranco/prime-capacitor/issues/66), screening
candidates in parallel, which was closed for the same reason: the screening is
not where the time goes. Evidence: measured, not built.

One quoted figure also does not reconcile. For the 1,510,928-bit
product the file's 30 rows give a minimum of 0.313, a median of 0.469, a mean of
0.493 and a maximum of 0.853 milliseconds. The quoted 0.390 milliseconds is none
of these, and no page records how it was derived, so anyone writing this up
should recompute it from the file or say which subset it summarizes.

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

Nothing blocks the experiment. The segmented sieve and the prime tables are in
the library, and the batch remainder tree the issue proposes comparing is not
hypothetical either. `src/batch-gcd.cpp` provides `batch_gcd_words`, with a
product tree, Newton reciprocals and Barrett remainders on unbounded `Words`
values, and its header records its own measured crossover. A batch experiment can
reuse it rather than build one.

### Issue summary

| Issue | Prerequisites | Evidence status |
|---|---|---|
| [#67](https://github.com/gabrielmongefranco/prime-capacitor/issues/67) | #68 before shipping; #70 is the remaining limit at 3,072 bits | Prototyped and measured on three chosen inputs and one stress case; no population success rate |
| [#68](https://github.com/gabrielmongefranco/prime-capacitor/issues/68) | None; it blocks #67 | Derived only, with cost context from the #67 runs; nothing written or timed |
| [#69](https://github.com/gabrielmongefranco/prime-capacitor/issues/69) | A held-out corpus and independent certification; wide-table columns need #67 and #68 | Measured in simulation; speculative for real inputs, none of which reached a terminal result |
| [#70](https://github.com/gabrielmongefranco/prime-capacitor/issues/70) | Realistic workload needs #67 and #68; the 1,536-bit cases and the PARI control do not | Measured from one instrumented replay on one machine; no prototype |
| [#84](https://github.com/gabrielmongefranco/prime-capacitor/issues/84) | The 76-order corpus from #71 as oracle; workload from #67 and #68; behind #70 | Derived only; the 8.725 of 108.394 CPU seconds is measured, the speedup is not |
| [#85](https://github.com/gabrielmongefranco/prime-capacitor/issues/85) | Workload from #67 and #68; a fixed retirement order and a serial trace; behind #70 | Derived only; the 73.243 / 23.217 / 3.006 CPU second split is measured, nothing parallel is |
| [#63](https://github.com/gabrielmongefranco/prime-capacitor/issues/63) | #64 and #72, both in the library; no library work blocks it | Measured, but against the library before #64 merged; the generator itself is unbuilt |
| [#114](https://github.com/gabrielmongefranco/prime-capacitor/issues/114) | #63, which does not exist yet; #72 is already in the library and shows the exact-size contract works | Derived only |
| [#74](https://github.com/gabrielmongefranco/prime-capacitor/issues/74) | #72, which is in the library | Measured for construction; the verification cache has never been measured |
| [#75](https://github.com/gabrielmongefranco/prime-capacitor/issues/75) | #64, in the library; a checker prototype and a format version before shipping | Derived only; nothing measured for a general `q` |
| [#77](https://github.com/gabrielmongefranco/prime-capacitor/issues/77) | #78 is what makes the larger sizes worth reaching | Measured for the arithmetic; speculative for the interface, which was never built |
| [#78](https://github.com/gabrielmongefranco/prime-capacitor/issues/78) | None to measure; #77 to use a win above 131,072 bits | Derived only; no transform was ever timed against the recurrence |
| [#81](https://github.com/gabrielmongefranco/prime-capacitor/issues/81) | None; the sieve, the prime tables and `src/batch-gcd.cpp` are in the library | Measured for one candidate at a time only; the batch case is unmeasured |

### Conclusion

Thirteen questions remain open. Six concern elliptic-curve proofs, where the
largest measured cost is polynomial powering in issue #70 and the hardest
blocking piece of work is class polynomials inside the library in issue #68. Four
concern prime generation, where the pieces exist in the library and what is
missing is a generator layer. Three concern arithmetic and bounds, where the
cheapest open measurement is the presieve in issue #81. To pick one up, open its
issue, read the matching section above, and re-measure against the current
library before trusting any figure that predates pull requests #117 to #122.

### Additional resources

- [Research index](README.md)
- [Seven experiments in finding and proving larger primes](prime-capacitor-research.md)
- [Second review of the seven prime-finding experiments](second-review.md)
- [Second round of questions between the two studies](round-two.md)
- [A smaller witness bound, written up but not used](smaller-witness-bound.md)
- [Orders and power forms in factoring](factor-orders-and-power-forms.md)
- [Certificate format](../certificate-format.md)
- [What makes the library exact](../exact-library.md)
- [Fast elliptic curve primality proving (Morain)](https://arxiv.org/abs/math/0502097)

[Back to project README](../../README.md)
