<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Research index

[Back to project README](../../README.md)

This folder holds the project's research: the full reports, the scripts and data
behind every number in them, and a status for each idea. The index exists so
that an idea cannot quietly disappear. Each one has a GitHub issue, and this
page says what was decided, what the evidence was, and where to read more. If
you only want to know whether an idea is worth building, the tables below are
the short answer.

Nothing here is a promise about a future release. An idea marked "open" has not
been measured, and an idea marked "no code" was measured and did not pay.

### How the research was done

Two studies looked at the same seven ideas for finding and proving larger
primes, separately and without sharing working notes, and then compared
results. They agreed on all seven decisions.

- [Seven experiments in finding and proving larger primes](prime-capacitor-research.md)
  is the first study. It compiled and timed prototypes in C++.
- [Second review of the seven prime-finding experiments](second-review.md) is the
  second. It measured the existing library, prototyped in Python, and modelled
  the elliptic-curve search.
- [Second round of questions between the two studies](round-two.md) records the
  questions each put to the other and the answers.
- [A smaller witness bound, written up but not used](smaller-witness-bound.md)
  records one idea that was built, measured and then left out, with the open
  mathematical question that would have to be settled first.
- [Experiments on finding and proving large prime factors](prime-factor-research.md)
- [An ordinary transform against the shipped square](transform-against-karatsuba.cpp), the program behind the #78 figures
- [A vector transform against the shipped square and the whole recurrence](ifma-square-and-recurrence.cpp), which needs a processor with the AVX-512 52-bit multiply-add
  is the separate factoring study, with
  [curve experiments](factor-curve-experiments.md),
  [geometry](factor-geometry.md) and
  [orders and power forms](factor-orders-and-power-forms.md).

Four further pages hold the detail that used to live only in the issue tracker.

- [Open research questions on finding and proving primes](open-questions-primes.md)
  takes each prime-side idea and says what it is, what has been measured, and what
  a person would have to build or settle first. Most are still open, and it keeps
  the measurement for one after its issue closes.
- [Open research questions on factoring](open-questions-factoring.md) does the same
  for the factoring ideas, which are a later phase. The status column of the
  factoring table below says which of them are in the library.
- [Research questions already settled](settled-questions.md)
  records the ideas that were measured far enough to decide against them, and the
  three that shipped, with the evidence that would reopen each.
- [Measurements and ideas from the project's history](engineering-history.md)
  recovers the work the project tried and then dropped, replaced or never finished,
  including the constants chosen from benchmarks whose tables live in the source.

Supporting files live in `experiment-evidence/` for the prime work and
`factor-evidence/` for the factoring work. Each folder holds the scripts, the
raw measurements and the fixtures, so a number on a page can be traced to the
run that produced it.

### Finding and proving primes

Priority is the label on the issue. "Building now" means a branch exists in the
current round of work.

| Issue | Idea | Priority | Status | What the evidence showed |
|---|---|---|---|---|
| [#63](https://github.com/gabrielmongefranco/prime-capacitor/issues/63) | Generate a proven prime together with a root of unity of a requested order | medium | Open | A thin layer on the wider Proth proof (#64) and the constructed prime (#72); neither study found it needs new mathematics. [Detail](open-questions-primes.md). |
| [#64](https://github.com/gabrielmongefranco/prime-capacitor/issues/64) | Extend the Proth proof to candidates whose known power of two exceeds the cube root | high | In the library ([pull request #118](https://github.com/gabrielmongefranco/prime-capacitor/pull/118)) | The widened Proth proof, k below 2^(2m). Both studies agree on the mathematics; one measured 26 to 380 times against the current library just outside the old range. |
| [#65](https://github.com/gabrielmongefranco/prime-capacitor/issues/65) | Use the existing Mersenne and Proth proofs in neighboring-prime searches | high | In the library ([pull request #117](https://github.com/gabrielmongefranco/prime-capacitor/pull/117)) | Searches ask the special-form tests first. Measured 55 times faster at 89 bits and 15,028 times at 1,279 bits. |
| [#66](https://github.com/gabrielmongefranco/prime-capacitor/issues/66) | Evaluate ordered parallel screening before the exact neighbor proof | low | Closed | Both studies measured that proving the final answer is nearly all of a search, so screening candidates in parallel can only shrink a few percent. [Detail](settled-questions.md). |
| [#67](https://github.com/gabrielmongefranco/prime-capacitor/issues/67) | Retry ECPP with additional discriminants after the fixed table is exhausted | medium | Open | A wider discriminant table proves a number the library cannot, but the prototype calls a generator at run time. Needs #68 first. [Detail](open-questions-primes.md). |
| [#68](https://github.com/gabrielmongefranco/prime-capacitor/issues/68) | Supply verified class-polynomial coefficients for ECPP on demand | medium | Open | Class polynomials computed inside the library. The precomputed alternative is now measured and rejected: covering the three discriminants a real 1,536-bit proof asked for needs class number 29, which takes the table from 1,225 polynomials to 3,538 and the compiled data from 0.64 MB to 4.91 MB, and still leaves the ceiling in place. The route left is to compute each polynomial modulo small primes and rebuild it by the Chinese remainder theorem. This is the prerequisite for #67 and a project of its own. [Detail](open-questions-primes.md). |
| [#69](https://github.com/gabrielmongefranco/prime-capacitor/issues/69) | Calibrate ECPP chain-completion estimates against the actual backtrack rule | medium | Open | Round two produced the corrected figures: the library also charges a backtrack when a node's children are exhausted, which drops 6,144 bits to 72% and 8,192 bits to 0.4%. [Detail](open-questions-primes.md). |
| [#70](https://github.com/gabrielmongefranco/prime-capacitor/issues/70) | Reduce modular polynomial powering during ECPP curve construction | medium | Open, now the priority | Round two timed a 3,072-bit run: raising polynomials to a power during the ascent took 92 of 213 seconds, against 3 seconds to generate coefficients. [Detail](open-questions-primes.md). |
| [#71](https://github.com/gabrielmongefranco/prime-capacitor/issues/71) | Compare cofactor-only small-prime removal and larger stripping bounds in ECPP | low | Closed | Both variants were built and measured. The cofactor-only version gives the same residuals with no gain that survives a repeat run, so the library keeps the full removal. [Detail](settled-questions.md). |
| [#72](https://github.com/gabrielmongefranco/prime-capacitor/issues/72) | Generate an exact-bit-length prime with a transferable Pocklington certificate | medium | In the library ([pull request #120](https://github.com/gabrielmongefranco/prime-capacitor/pull/120)) | A constructed prime of an exact size with a Pocklington certificate. Two prototypes agreed, and the unmodified checker accepted every chain up to 16,384 bits. [Detail](settled-questions.md). |
| [#73](https://github.com/gabrielmongefranco/prime-capacitor/issues/73) | Reuse the partial modular power when checking each Pocklington step | high | In the library ([pull request #116](https://github.com/gabrielmongefranco/prime-capacitor/pull/116)) | Merged work on branch `perf/pocklington-check-one-power`. A 4,096-bit chain fell from 23 to 16 milliseconds of work. |
| [#74](https://github.com/gabrielmongefranco/prime-capacitor/issues/74) | Reuse a certified prefix when generating several primes at the same size | low | Open | A layer on #72 once that function exists. [Detail](open-questions-primes.md). |
| [#75](https://github.com/gabrielmongefranco/prime-capacitor/issues/75) | Evaluate a cube-root certificate step for larger growth between proven primes | low | Open | A layer on #64 once the widened proof exists. [Detail](open-questions-primes.md). |
| [#76](https://github.com/gabrielmongefranco/prime-capacitor/issues/76) | Reuse Karatsuba square workspace in the Lucas–Lehmer recurrence | high | In the library ([pull request #119](https://github.com/gabrielmongefranco/prime-capacitor/pull/119)) | Karatsuba squaring in the Lucas-Lehmer loop with the scratch allocated once. Round two: the gain holds without ADX and is larger there. [Detail](settled-questions.md). |
| [#77](https://github.com/gabrielmongefranco/prime-capacitor/issues/77) | Accept a Mersenne exponent directly for proofs above the ordinary input limit | low | Measured, not built | An entry point needs no new arithmetic and no longer waits on #78. Near a million bits one core needs roughly three and a half hours on the shipped square or about one on the vector transform; both are scenarios from one square time and a round count. What remains is an interface decision. [Detail](open-questions-primes.md). |
| [#78](https://github.com/gabrielmongefranco/prime-capacitor/issues/78) | Compare exact transform squaring with Karatsuba for giant Mersenne primes | low | Measured, not built | Two transforms measured, reconstruction included, each checked against the library at every width timed. An ordinary one costs 7.9 times the shipped square at the 131,072-bit input limit on a dense input. A vector one using the 52-bit multiply-add is 1.8 times faster than the shipped square at that same limit, and runs the whole recurrence at exponent 131,071 in 48.4 seconds against 61.7. So the shipped square is not the right one at every width the library accepts, on that processor family. What stays open is whether to carry a second squaring route for it. [Detail](open-questions-primes.md). |
| [#79](https://github.com/gabrielmongefranco/prime-capacitor/issues/79) | Use the large-modulus arithmetic for Proth powers when it wins | medium | In the library ([pull request #122](https://github.com/gabrielmongefranco/prime-capacitor/pull/122)) | Measured: the schoolbook arithmetic squares in place while the large-modulus one allocates, which puts the crossover at 320 words rather than the 192 that ordinary powers use. From there it wins, and `is_prime` on a 28,673-bit Proth number fell from 3.68 to 2.86 seconds. |
| [#80](https://github.com/gabrielmongefranco/prime-capacitor/issues/80) | Review a smaller finite witness bound for the exact Miller-Rabin test | medium | Closed | Built and measured, then left out on purpose: it would make the library's exactness rest on a lemma no number theorist has reviewed, no test can confirm such a limit, and the saving is 7 to 13 percent. The mathematics, the figures and what a future attempt would need are in [a page of its own](smaller-witness-bound.md). [Detail](settled-questions.md). |
| [#81](https://github.com/gabrielmongefranco/prime-capacitor/issues/81) | Measure when a deeper GCD presieve pays across many prime candidates | low | Closed | Measured at the three widths where the raw file has presieve costs, with each sieve bound paired to its own yield: a net loss at every width, -13.4% of a search at 128 bits, -2.5% at 256 and -0.6% at 512 for the shallower bound, and seventeen to twenty-nine times worse for the deeper one. A presieve costing nothing is estimated to win 1.11% at 128 bits and 0.32% at 512 with the shallower bound, or 1.77% and 0.51% with the deeper one, on this candidate stream; those are model estimates built from an expected hit rate and a mean rejection cost, so they are the figure to compare a batch against rather than a bound on it. Skip it for an ordinary search. [Detail](open-questions-primes.md), [decision](settled-questions.md). |
| [#82](https://github.com/gabrielmongefranco/prime-capacitor/issues/82) | Share Miller–Rabin tail squarings across lanes when the odd part is short | high | In the library ([pull request #121](https://github.com/gabrielmongefranco/prime-capacitor/pull/121)) | Each factor of two in n - 1 costs about 5.6 ordinary squarings, because the tail runs one base at a time. Kept only if a build confirms the gain. |
| [#83](https://github.com/gabrielmongefranco/prime-capacitor/issues/83) | Evaluate exact interval queries as a way to find the least prime above an integer | low | Closed | The published result is explicitly asymptotic, and bisection with the oracles available today loses to direct search by a factor of 10,000 or more. [Detail](settled-questions.md). |
| [#84](https://github.com/gabrielmongefranco/prime-capacitor/issues/84) | Evaluate batch remainder trees across candidate ECPP curve orders | low | Open | Elliptic-curve proofs. Not measured by either study. [Detail](open-questions-primes.md). |
| [#85](https://github.com/gabrielmongefranco/prime-capacitor/issues/85) | Evaluate parallel discriminant selection within one ECPP descent level | low | Open | Elliptic-curve proofs. Not measured by either study. [Detail](open-questions-primes.md). |
| [#114](https://github.com/gabrielmongefranco/prime-capacitor/issues/114) | Guarantee an exact-bit-length progression for single-witness prime generation | low | Open | A search window with a stated lower bound on how many primes it holds, so a generator can promise a prime of the exact size asked for. The constructed prime of #72 is in the library already, and the cubic classifier it uses is shared with #63. [Detail](open-questions-primes.md). |

### Factoring

This is a later phase. The ideas below are recorded so they are not lost.
Several are in the library and the rest are unbuilt; the status column of the
table below says which is which, issue by issue, and is the one place that
count is kept. The
[factoring research report](prime-factor-research.md) carries the detail. The
project's existing [factoring guide](../factoring-and-proofs.md) and
[factoring research page](../research-factoring.md) describe what the library
does today.

For what each idea would take, read
[Open research questions on factoring](open-questions-factoring.md). It carries
the mathematics, the worked examples and the parts nobody has measured. Three
geometric ideas are closed, and the reasons are in
[Research questions already settled](settled-questions.md).

#### Cofactors and divisors that appear on the way

| Issue | Idea | Priority | Status |
|---|---|---|---|
| [#86](https://github.com/gabrielmongefranco/prime-capacitor/issues/86) | Prove recognized Mersenne and Proth cofactors within the caller’s proof budget | high | In the library |
| [#87](https://github.com/gabrielmongefranco/prime-capacitor/issues/87) | Retain a proper divisor exposed by a Miller–Rabin squaring step | high | In the library |
| [#88](https://github.com/gabrielmongefranco/prime-capacitor/issues/88) | Carry the result of a cofactor’s first primality screen into the factoring worker | medium | In the library |
| [#89](https://github.com/gabrielmongefranco/prime-capacitor/issues/89) | Reuse inequivalent square roots of minus one to split an odd cofactor | low | Measured, not built |

#### Elliptic-curve, Williams and Pollard methods

| Issue | Idea | Priority | Status |
|---|---|---|---|
| [#90](https://github.com/gabrielmongefranco/prime-capacitor/issues/90) | Share the prime-power schedule and transform setup across ECM curves | medium | Measured, not built |
| [#91](https://github.com/gabrielmongefranco/prime-capacitor/issues/91) | Schedule independent ECM curves in bounded, repeatable batches | medium | Built |
| [#92](https://github.com/gabrielmongefranco/prime-capacitor/issues/92) | Choose the Williams p+1 seed order using known factor residue classes | medium | Measured, not built |
| [#93](https://github.com/gabrielmongefranco/prime-capacitor/issues/93) | Construct Williams traces with a prescribed discriminant square class | low | Measured, not built |
| [#94](https://github.com/gabrielmongefranco/prime-capacitor/issues/94) | Retry Pollard p−1 with additional bases when one base hits both factors | medium | In the library |
| [#103](https://github.com/gabrielmongefranco/prime-capacitor/issues/103) | Compare split genus-two ECM with two ordinary elliptic curves at equal cost | low | Derived only, not built |

#### Certified common orders and structured numbers

| Issue | Idea | Priority | Status |
|---|---|---|---|
| [#95](https://github.com/gabrielmongefranco/prime-capacitor/issues/95) | Carry certified common orders to the remaining cofactors of a structured number | high | In the library (branch `feature/certified-common-orders`) |
| [#96](https://github.com/gabrielmongefranco/prime-capacitor/issues/96) | Skip impossible factor sums in Fermat search using a certified common order | medium | In the library |
| [#97](https://github.com/gabrielmongefranco/prime-capacitor/issues/97) | Use a certified common order to prove or split residual cofactors below the cube bound | medium | In the library |
| [#98](https://github.com/gabrielmongefranco/prime-capacitor/issues/98) | Evaluate divisor enumeration in a certified residue class above the fourth-root threshold | low | Prototyped, not built |
| [#99](https://github.com/gabrielmongefranco/prime-capacitor/issues/99) | Double the trial-factor stride for Fermat numbers with index at least two | high | In the library |
| [#131](https://github.com/gabrielmongefranco/prime-capacitor/issues/131) | Double the trial-factor stride for any plus-one power of 2 whose exponent is a multiple of 4 | high | In the library |
| [#100](https://github.com/gabrielmongefranco/prime-capacitor/issues/100) | Split the cyclotomic family Φ₅(5u²) before expanding the full integer | medium | Built, with one part of the ask left out: `split_aurifeuillean` reads an expanded `BigInteger`, because the library has no expression type to split before expansion. A second family, Φ₆ at three times a square, came with it. [Detail](open-questions-factoring.md). |

#### Number field sieve selection

| Issue | Idea | Priority | Status |
|---|---|---|---|
| [#101](https://github.com/gabrielmongefranco/prime-capacitor/issues/101) | Preserve a power formula for special number field sieve selection after removing factors | medium | Derived only, closed |
| [#102](https://github.com/gabrielmongefranco/prime-capacitor/issues/102) | Share the algebraic side of two special number field sieves for conjugate cofactors | low | Derived only, not built |

#### Certificates for a recovered factor

| Issue | Idea | Priority | Status |
|---|---|---|---|
| [#104](https://github.com/gabrielmongefranco/prime-capacitor/issues/104) | Test a two-point elliptic certificate for proving a recovered prime factor | low | Prototyped, not built |

#### Analytic and geometric approaches

| Issue | Idea | Priority | Status |
|---|---|---|---|
| [#105](https://github.com/gabrielmongefranco/prime-capacitor/issues/105) | Determine the cost of recovering a divisor from principal L-function boundary zeros | low | Prototyped, not built |
| [#106](https://github.com/gabrielmongefranco/prime-capacitor/issues/106) | Test the precision required to factor a semiprime from a principal L-function residue | low | Prototyped, not built |
| [#107](https://github.com/gabrielmongefranco/prime-capacitor/issues/107) | Test factor extraction from the unit slice of a quadratic cone | low | Closed |
| [#108](https://github.com/gabrielmongefranco/prime-capacitor/issues/108) | Evaluate exact lattice counts in the one-unit hyperbola shell | low | Closed |
| [#109](https://github.com/gabrielmongefranco/prime-capacitor/issues/109) | Find factor pairs by certifying where two consecutive integer hulls differ | low | Prototyped, not built |
| [#110](https://github.com/gabrielmongefranco/prime-capacitor/issues/110) | Recover a semiprime’s factor sum from a weighted three-dimensional lattice count | low | Prototyped; cost derived only, not built |
| [#111](https://github.com/gabrielmongefranco/prime-capacitor/issues/111) | Choose rational slopes that minimize exact factor tests on a short interval | low | Prototyped, not built |
| [#112](https://github.com/gabrielmongefranco/prime-capacitor/issues/112) | Measure useful nontrivial square roots produced by a quadratic-form topograph walk | low | Closed |
| [#113](https://github.com/gabrielmongefranco/prime-capacitor/issues/113) | Determine what restricted multidimensional Fourier sums can reveal beyond a GCD | low | Measured, closed |

### Conclusion

Seven ideas for finding and proving primes were studied twice and decided.
Counted as issues, twenty-four sit on the prime side. Seven are now in the
library, five were measured and closed without a change, and twelve are still
open, each with its own section in
[Open research questions on finding and proving primes](open-questions-primes.md).
Twenty-nine factoring ideas are recorded for a later phase; the status column of
the factoring table above says which are in the library and which were closed
by a decision. Most of them are described in
[Open research questions on factoring](open-questions-factoring.md), which keeps
the research result whether or not the issue is still open. To pick up any one
of them, open its issue on GitHub for the current state and read the section the
table points to.

### Additional resources

- [Seven experiments in finding and proving larger primes](prime-capacitor-research.md)
- [Second review of the seven prime-finding experiments](second-review.md)
- [Second round of questions between the two studies](round-two.md)
- [A smaller witness bound, written up but not used](smaller-witness-bound.md)
- [Open research questions on finding and proving primes](open-questions-primes.md)
- [Open research questions on factoring](open-questions-factoring.md)
- [Research questions already settled](settled-questions.md)
- [Measurements and ideas from the project's history](engineering-history.md)
- [Experiments on finding and proving large prime factors](prime-factor-research.md)
- [Project roadmap](../roadmap.md)
- [What makes the library exact](../exact-library.md)

[Back to project README](../../README.md)
