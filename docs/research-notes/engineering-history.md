<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Measurements and ideas from the project's history

[Back to project README](../../README.md)

This page is a record of work the project did and then dropped, replaced or never
finished. Three passes over all 188 commits in the repository collected what each
idea was, what was measured, and the reason written down at the time. Read it when
you want to know whether something has already been tried, or why a part of the
library looks the way it does.

This page is a record of past work, not a description of current behavior. For current
behavior, read the [architecture page](../architecture.md) and the
[usage page](../usage.md). Some of the measurements below were taken on an early
version of the code and have not been repeated since, so treat a number here as a
record of what one run showed on one machine, not as a current benchmark.

Short commit identifiers appear in parentheses. To read the full message for one of
them, run `git show <identifier>` in a clone of this repository. Two studies looked
at the same seven ideas for finding and proving primes; where this page has to tell
them apart it calls them the first report and the second review, and both are
linked from the [research index](README.md).

### Ideas that were removed

These were built, lived in the repository for a while, and were then taken out.

#### The Prime Year unit

The two small test datasets once carried a made-up unit of distance. One Prime Year
was 31,557,600 units, the number of seconds in a Julian year, chosen by analogy with
a light-year, so that one step between consecutive whole numbers counted as one
Prime Year. The file `data/prime-tests-small.csv` held two extra columns,
`previous-prime-distance` and `next-prime-distance`, each storing the gap to the
nearest prime multiplied by 31,557,600. The page `docs/datasets.md` had a section
explaining the unit, and the documentation index advertised it.

It was added in 2219264, used in 4d6b589 and removed a day later in cbe7dfc, which
dropped the two columns from a file of 100,002 rows and 16 lines from
`docs/datasets.md`. The dataset test and `tools/generate-test-vectors.py` now work
out the previous and next prime from the `isprime` column instead. No commit
message, pull request or page gives a reason for the removal. Outside this page and the
commit history, a search of the working tree for "prime year" returns nothing.

#### The "probable prime" status

The factoring driver once had a fourth status. A part that passed a strong
probable-prime test to base 2 but was larger than `maximum_proof_bits` was labeled
"probable prime" (8267377). Commit eb92869 removed that label, because the project
rule is that the library never reports a number as probably prime, and because every
composite Mersenne number of the form 2^p - 1 passes that test. Such a part is now
also tested to base 3 and, if it passes, reported as unknown. The three statuses
that remain, prime, composite and unknown, are described in the architecture and
factoring pages. That a fourth one existed and was deliberately dropped is recorded
only here.

#### The perfect-power filter that primorials passed

`perfect_power` decides whether a number is an exact power. Its first filter tested
the remainder of n against the smallest primes q with q = 1 (mod 2k) and treated a
remainder of 0 as a pass (901ab4d). Primorials, factorials, and those numbers plus
or minus 1 leave 0, 1 or -1 modulo every small prime, so they passed for every
exponent and the check then took a full k-th root for each one. On the product of
the primes up to 100,000 the check took 2.2 seconds. Commit fce9853 replaced the
filter with `may_be_kth_power`, which starts its primes above the bit length of n
and rules n out when q divides n but q squared does not. The same input then took
0.33 seconds, and the commit notes that the gap grew with size. The current filter
is described in the source header. The failure shape and these two timings are
recorded nowhere else under `docs/`.

#### The README's claim about key security

The README once said what the library's factoring means for the security of public
keys. The sentence changed three times as factoring grew: first that the library
proves primes but does not factor numbers, then that it factors only 64-bit
numbers, then that it finds factors of up to about 20 digits by default (a2ce280,
0f633ba). Commit fcb8066 removed it, with one insertion and three deletions, and
recorded only the effect, that the README no longer says how large a factor the
library finds or what that means for key security. No current page makes or
withdraws such a claim, which was the point of removing it. The factoring timings
it pointed at are still in [the benchmarks page](../benchmarks.md).

#### The term RSA, and the four literals that keep it

Commit 4c94385 removed the term RSA from the pages, the code comments and the test
identifiers, because it named the setting rather than the operation: the audit works
on any public modulus. The how-to page `audit-rsa-keys.md` became
[`audit-public-keys.md`](../how-to/audit-public-keys.md), the heading "RSA key
audit" became "Public key audit", the test helper `check_issue_8_table` became
`check_large_q_exponents`, and `tools/check-valuation-values.py` renamed its
independent method from "issue-8" to "closed-form". Four kinds of literal keep the
term, because changing them would make them wrong: the title of the ROCA paper, the
PEM label, the challenge names RSA-260 and RSA-896, and the `openssl` command a
reader types. The result is visible in the file tree. The decision and its four
exceptions are written down only here.

#### The 275 MB table of prime bases

The bounded-base primality test tries every prime base up to a limit. Those bases
once came from a precomputed table, which large inputs could not afford and which
cut off bases above 2^32. Commit 17301dc replaced it with a segmented sieve working
in chunks of at most 65,536 and producing 64-bit values, and raised the input limit
from 4,096 to 131,072 bits in the same change. The sieve and the chunk size are
described in several pages. The size of the table it replaced, 275 MB, appears
nowhere else under `docs/`.

#### The doubling Montgomery setup inside power_modulo

Montgomery arithmetic is a way of multiplying modulo n without dividing, and it
needs a setup value R mod n before the first multiplication. The original
constructor found that value by doubling 1 a total of 64 * k times, which for a
modulus of 2,097,152 bits took about 26 seconds even when the exponent was 1.
Commit 9a0fc21 added a second constructor that takes R mod n, found with one
division, and `power_modulo` switched to it. The same modulus with an exponent of 2
then took about 2 seconds in an optimized build. The primality tests deliberately
kept the doubling constructor, since their many multiplications outweigh the setup
cost. No page records that two constructors exist or why each is used where it is.
The same commit also repaired `maximum_digits_for_bits`, which overflowed a 32-bit
`std::size_t` above 142,676 bits and refused valid decimal inputs of more than about
30,000 digits.

#### The low-word lookup in the key audit

The public key audit keeps a window of stored powers and looks each one up while it
works. The first version keyed that lookup on the lowest machine word alone
(7860219). For a modulus close to a power of two almost every stored power matched,
so nearly every candidate was tried. The audit of 2^4097 - 1 took about 110 seconds.
Commit 648e893 replaced the key with a fingerprint of all the words and a comparison
of the whole value, which brought the same input to about 0.3 seconds, and added a
quick-tier test that counts the candidates for three such moduli. The window is
described in several pages. The 110-second case is not on any of them.

#### The first ECPP prover's three faults

ECPP, the elliptic curve primality proving method, landed in bbdffbc and had three
parts replaced soon after in 2a236ca. `prime_discriminants` removed only factors of
4, so a discriminant divisible by 8 was split into numbers that are not prime
discriminants, and D = -8 was split as [-2, 4]. The search for a quadratic
non-residue stopped at 1,000, so the prover could never prove a prime that is a
square modulo every number up to 1,000, such as 79 * 8 * (the product of the odd
primes below 1,000) + 1. A step that failed at a later level always searched the
same number again even when it had found a factor of it, so a composite number in
the chain could use up every backtrack. After the repair the limit is a shared
100,000, which admits the 1,388-bit prime whose least non-residue is 1013; a number
is given up when a step finds a factor of it or when its steps fail twice; and the
prover proves 2^2048 - 1557, whose first step uses D = -2280 and which it answered
unknown before. The current behavior is documented. That these three were built
wrong first is not.

#### Copying in division, roots and the four-squares search

Three pieces of needless copying were built and then taken out, each found by
measuring again rather than by a failing test.

Unbalanced long division copied every dividend word above the current block before
keeping that block's own words, so dividing a long number by a divisor of 48 words
or more took time growing with the square of the dividend's length (901ab4d).
Commit 307050d gave each block its own copy. Dividing a 2,097,151-bit number by a
3,072-bit one went from 4.1 to about 2.3 milliseconds.

`perfect_power` called `exact_root` once per prime exponent, and `exact_root` copied
the whole value each time. That copy made the check 10 to 19 percent slower at 128
to 256 bits and took most of the time at the largest sizes. Commit 2647bda added an
internal form that takes the value without copying: 1.73 microseconds instead of
2.19 at 128 bits, and 0.16 seconds instead of about 1.0 second on a random odd
number of 2,097,151 bits.

`four_squares` did not use the fact that four squares sum to a multiple of 8 only
when all four are even, so an input such as 7 * 4^30 made it try about 2^30
candidates for each workable one, which would have taken days. Commit fc69e50
divides the factors of 4 out first and doubles the roots back, which brings that
input to about 0.15 milliseconds and keeps the documented order of the answer.
Tests now cover 7 * 4^k for every k up to 30.

#### The stricter second-stage step rule

The second stage of the p-1, p+1 and elliptic curve factoring methods walks through
primes in steps of size D. The first version required D to be at most B1, the first
stage bound, which forced D down to 2, 6, 30 or 210 long before the cost of the
small steps called for it, and made the second stage up to about 3.6 times slower.
Commit f4a6689 relaxed the rule to D/2 at most B1 and gives the correctness argument
in full: every prime of the second stage is then above D/2, which keeps the large
step index at 1 or more, and above every prime factor of D, which keeps the small
step prime to D. With n = 2^255 - 19 and B2 = 10^8, one elliptic curve at B1 = 15
then took 2.0 seconds instead of 7.3, and the p-1 method 0.68 instead of 1.37. The
same commit corrected a comment that called the cost of a greatest common divisor "a
few" multiplications; it is about 40 to 140. The current rule is documented. The
3.6-times figure and the two timings are not.

#### Smaller removals

Three more things were taken out and are recorded only in the history. The version
number used to appear as macros in the public C header and in `CITATION.cff`; commit
7367ad5 removed both so the build script is the one place that states it (4d6b589
added the originals). The test `test-factor-finding` used to compile a few library
sources into itself to reach internal functions that a shared library does not
export; because some of those sources also define exported functions, which the
headers mark as imported on Windows, the shared-library build failed with
inconsistent linkage, so 075eab7 marked the three tests that call only internal code
`USES_INTERNAL_CODE` and gave them a copy of every library source. On 32-bit x86,
the first call of `prime_count_bounds` counted the built-in table in the middle of
its calculation, which spilled floating-point values out of registers and rounded
them, so the first call could return a bound a few units away from later calls with
the same input; 66b8d1e reordered the work so every call rounds the same way. Both
answers were valid bounds, and the four-thread check in `test-factor` caught the
difference in the 32-bit job.

### Ideas that were measured and rejected

These were costed or prototyped, found wanting against a number set in advance, and
left out.

#### A Karatsuba product of packed coefficients

The second stage multiplies polynomials. Two ways of doing that were compared when
the polynomial module was added (f110086, decision recorded in 833dce2). The chosen
method is a number-theoretic transform modulo several small primes. The alternative
was a Karatsuba product of the packed coefficients, which is the general method the
library already uses for whole numbers. At 287 bits, a product of two polynomials of
16,384 coefficients took 0.039 seconds with the transform and 0.575 seconds with the
packed Karatsuba product. Projected over a whole run, the second stage of the
65-digit row would take about 785 seconds with the transform and about 9,300 seconds
with the alternative, against about 632 seconds for its own first stage, so the
second stage would have been 3 to 15 times slower than the first for the 45 to
65-digit rows. Whole-number multiplication still uses Karatsuba. The transform is
documented; the comparison and these timings are not.

#### The Brent-Suyama extension

The Brent-Suyama extension reduces the number of elliptic curves the second stage
needs. It was costed rather than built, listed as missing during the phase 3b work
(971d6af, b10e90a), and decided against by the owner on 2026-12-06 (833dce2). Table
1 of the GMP-ECM README gives 5 to 12 percent fewer curves for the rows from 30 to
65 digits. Against that it adds about 20 percent to the second stage, about 27
percent for the 65-digit row, and it needs Weierstrass arithmetic, which this
library's x-only arithmetic cannot do because it has no affine addition in that
form. The net gain is close to zero. The current factoring page keeps one line
saying the gain is small next to the cost. The percentages and the arithmetic
obstacle are only here, although `src/weierstrass-curve.cpp` is named in the component
table of the architecture page.

#### Removing two APR-CL checks that no test reached

A prime answer from the APR-CL proof depends on two checks of condition L_p: that
q^((n-1)/2) = -1 mod n in step (h3), and that a candidate extra prime q does not
divide n. Removing either one broke no test, so both looked like dead code
(7fea460). Rather than remove them, commit 8fed190 built tests that reach both
branches. A probe ran every strong pseudoprime to base 2 below 2 * 10^8 with every
forced t up to 2,520 that is a multiple of 4, and every odd composite below 200,000
at t = 12 and t = 24, and found no natural composite that reaches the (h3) branch,
so a test hook named `square_extra_check_base` uses q squared in place of q to reach
it. The tests use four strong pseudoprimes to base 2 with a forced t: 4,033 and
314,821 at t = 48, 29,341 at t = 24, and 5,310,721 at t = 60. After the work,
removing the (h3) check fails 6 checks and removing the divisibility check fails 4.
The probe also found that a forced t with a prime power above 64, such as 128 or
134, read and wrote past the end of the quotient table; that now throws
`InternalError`. The verification page describes the APR-CL tests but does not record
that these two checks were once unreachable, and the test hook appears on no page.

#### More Mersenne tests

Adding further Mersenne number tests, proposed in issue
[#5](https://github.com/gabrielmongefranco/prime-capacitor/issues/5), was listed
among the ideas left out, because
coverage already reached exponent 4,423 in the tests and 19,937 in the verification
tool. The other items on that list survive in the factoring pages. This one is not
recorded as a rejected idea anywhere, although the coverage that justified dropping
it is in the verification page.

### Ideas that were never started

These were written down as plans or milestones and then dropped without being built.

#### The two planning pages

`docs/implementation-plan.md` (821 lines) and `docs/exact-library-plan.md` (392
lines) were the project's plan of record (a2ce280, 1911a7f). Commit 4c94385 deleted
both and replaced them with ordinary documentation,
[`factoring-and-proofs.md`](../factoring-and-proofs.md) at 335 lines and
[`exact-library.md`](../exact-library.md) at 231 lines. The rewrite deliberately
dropped the phase numbering for phases 1, 2, 3a, 3b and 4, the status tables, the
"done when" checklists, the per-phase "Changes from the plan" sections, 10 numbered
decisions, the "Ideas left out" list, the "Work outside this repository" table and 7
milestones. The commit says plainly that comments and documentation no longer refer
to issues, pull requests, phases or decisions. The technical outcomes survive in the
successor pages. The plan structure, and the record of which pull request built
which part, exist nowhere under `docs/`. The research index restores that pattern
for issues from [#63](https://github.com/gabrielmongefranco/prime-capacitor/issues/63)
onward only. To read the deleted text, run
`git show 4c94385^:docs/implementation-plan.md`.

#### The eight open decisions and the seven milestones

The exact library plan carried an "Open decisions" section of eight questions, each
with a recommendation: strict or inclusive searches, the size of the small table,
ownership of the larger table, the big-integer backend for C++, R and Lua support,
the default test for 64-bit inputs, package names, and the license. Their outcomes
were folded into the behavior descriptions without labels, so the current pages
record strict searches, the 1,048,590 table limit, the caller-owned larger table and
the dependency-free core, but not that each was a decision. Two outcomes are gone
entirely: the package-name question, and the early measurement behind the default
test for 64-bit inputs, which found strict mode roughly 70 times slower than the
fixed-base test for a prime near 2^64.

The same plan set seven milestones with "done when" criteria. Milestones 1, 5 and 7,
a reference implementation in Python, versions in JavaScript and Rust, and published
packages and wrappers, were marked not started because each belongs in its own
repository or involves publishing. A per-language table gave each version's role and
exact input range, including an R wrapper limited to 2^53 and a Lua port limited to
2^63 - 1. The exact library page still says that versions for Python, JavaScript,
Rust, R and Lua are planned as separate repositories and that the roadmap tracks
that work, but [the roadmap](../roadmap.md) does not: its four work areas are the
exact library, the verified library, the prime database and the next-prime research.
The per-language limits are gone. Milestone 7 was partly met outside the plan by the
package builds of 6d4620f, which [the packaging page](../packaging.md) now covers.

#### The license question

Open decision 8 noted that the GNU GPL v3-or-later license requires distributed
software that includes this library to be released under the GPL as well, and
suggested the owner may want to review the license before the first release if wide
use is a goal. The plan declined to act on it, and dual licensing and the commercial
inquiry route were documented separately (916328c). The license and that route are
in the README. The question about adoption, and the recommendation to settle it
before a first release, are recorded only here.

#### Toom-3, transform multiplication and GMP as a backend

Decision 3 of the implementation plan settled large-number multiplication on the
Karatsuba method written in this repository, with measured thresholds, and held
Toom-3, transform-based multiplication and GMP as an optional backend out "unless
measurements show the need". Decision 4 of the earlier plan had recommended optional
GMP and was overruled in favor of a small implementation here, which keeps the core
free of dependencies and can be built and tested on every platform in the continuous
integration workflow; an optional faster backend was left possible later. The word
Toom appears nowhere else under `docs/`, and the condition for revisiting these choices is
recorded only on this page.

#### A shorter perfect-power check inside factor

Every part that `factor` examines has no prime factor below the trial-division
bound T, which is 2^20 by default, so it can only be a k-th power for k up to the
logarithm of the part to base T. A check that took T into account would try about 20
times fewer exponents, following section 22 of Bernstein's paper on detecting
perfect powers. It was deferred in 833dce2 because the full check already takes about
0.2 seconds at the capacity of 2,097,152 bits. The factoring page describes the
check that exists and cites the same paper, but neither the shorter variant nor the
reason for deferring it appears elsewhere under `docs/`.

#### A subquadratic half-gcd

Lehmer's method for greatest common divisors and inverses could be replaced at the
largest sizes by the subquadratic half-gcd of section 1.6.3 of Modern Computer
Arithmetic. It was never written. Commit 901ab4d made Lehmer's method single-pass
and in place, and 833dce2 left the half-gcd for later because Lehmer's method met the
targets at the capacity and a half-gcd would only help the largest sizes. At
2^21 - 1 bits before that rework, a greatest common divisor took 3.2 seconds and an
inverse modulo an odd number 6.7 seconds; the comments after 2647bda give 0.013 and
0.027 seconds at 131,072 bits. The architecture page says the faster method is not
built, and `src/big-number-arithmetic.hpp` keeps a TODO naming it. The two
measurements that justified the deferral are only here.

#### A larger B2 for the three public factor-finding functions

`find_factor_p_minus_1`, `find_factor_p_plus_1` and `find_factor_ecm` refuse a
second-stage bound B2 of `maximum_search_bound` (1,099,540,988,100) or more, although
the internal methods accept up to 2^50 and `factor` itself uses the larger bounds.
Raising the public limit was considered in 833dce2 and deferred: it would stay source
compatible but relax a documented rule, so it waits for a change of its own if a
caller needs it. The 2^50 internal limit is documented. That the question was raised
and deferred is not.

#### Two processor paths left as comments

Two paths named in the code were never built, and exist only as TODO comments:
four lanes in 256-bit registers for processors that lower their clock for 512-bit
work (`src/ifma-arithmetic.cpp`), and building the IFMA kernels with the Microsoft
compiler (`src/big-arithmetic.hpp`). IFMA here means the AVX-512 integer
fused-multiply-add instructions, which the library uses to run eight Miller-Rabin
bases at once in 52-bit limbs; that path made proving a large prime about five times
faster from 128 to 2,048 bits, and every first group of bases is also run with the
64-bit arithmetic so that any difference stops the test with an `InternalError`. The
IFMA path and the `PRIME_CAPACITOR_NO_IFMA` build option are documented. Neither
unbuilt path is mentioned on any page.

#### IFMA kernels for APR-CL, and a wider ECPP table

The phase 4 plan allowed hand-written AVX-512 IFMA kernels for the APR-CL proof, but
only if scalar APR-CL failed to beat the bounded-base test with IFMA at 1,024 bits.
It did beat it, 1.33 seconds against 1.77, so the condition was never met and the
kernels were never written. The same review kept the ECPP class-polynomial table at
class number 16, which is why strict mode raises `ProofNotFoundError` for most
primes between 4,097 and 16,384 bits that have no special form. The main decision and
those two figures are documented. Three further measurements are not: at 768 bits
APR-CL took 0.42 seconds against 0.50 with IFMA and 2.85 without, at 512 bits the
bounded-base test with IFMA still wins, and the estimate of 30 to 70 times from issue
[#11](https://github.com/gabrielmongefranco/prime-capacitor/issues/11) did not hold,
since APR-CL measured 1.3 to 2.4 times the bounded-base test with IFMA and 7.3 to
12.9 times without it.

### Constants chosen by measurement

Several constants were picked by timing the alternatives. The decision tables live
in source comments beside the constant, and the pages under `docs/` usually give the
chosen value without the alternatives. Each entry below names the file that holds
the table, the value that was chosen and what it beat. Read the file for the full
table.

#### Karatsuba thresholds, in src/big-number-arithmetic.hpp

Products switch from the schoolbook method to Karatsuba at 32 words and squares at
64 words (90bfbe5, re-checked in 2647bda). Thresholds from 16 to 96 words were timed
over 15 balanced sizes from 100 to 618 words, once with the MULX, ADCX and ADOX loop
and once with the portable loop. The two loops prefer different values, and the
library picks the loop at run time, so one value was chosen that keeps both within
about 4 percent of their best for products and about 5 percent for squares. The
schoolbook method alone took 2.40 and 2.04 times as long.

The repeated square of the Lucas-Lehmer recurrence crosses over elsewhere, so it has
its own pair of thresholds, 96 words with the ADX loop and 64 words with the portable
loop (5cada1a). A single value would have made some exponents slower. With the
scratch buffer allocated once, 2^9941 - 1 fell from 0.062 to 0.049 seconds,
2^44497 - 1 from 4.730 to 2.392 seconds, and 2^86243 - 1 from 33.819 to 13.309
seconds, while sizes below the threshold stayed within half a percent of the old
code.

Division switches to the divide-and-conquer method of Brent and Zimmermann when the
divisor and the quotient both have at least 48 words (901ab4d). Thresholds from 32
to 192 words were timed on divisions of 2n by n and 3n by n words for 20 sizes from
50 to 32,768 words; 48 keeps both loops within 2 percent of their best. Against
Knuth's algorithm D alone with the MULX loop, the new method took 0.6 of the time at
200 words, 0.45 at 400 and 0.18 at 3,200. Dividing 4,194,302 bits by 2,097,151 bits
fell from 1.16 to 0.08 seconds.

Powers modulo an odd number switch to the large-modulus Montgomery class at 192
words (901ab4d), where it is at least as fast with both loops; at 128 words it was
still 1.24 times slower with the ADX loop. A 64-bit exponent modulo 2,097,151 bits
fell from 65 to 8.9 seconds for odd moduli and from 115 to 8.9 for even ones.

#### The Proth crossover, in src/special-forms.hpp

The Proth test runs a single modular exponentiation, and it used the schoolbook
Montgomery class at every size while ordinary powers had already moved to the
large-modulus class at 192 words. The crossover is not the same, because the
schoolbook class squares in place while the large-modulus class reduces a whole
product and returns a new value, so a loop of one squaring per exponent bit pays for
an allocation each round. Timing both on Proth-shaped squaring loops put the
crossover at 320 words, which is 20,480 bits, rather than 192 (ea8d39e). Measured
end to end, `is_prime` on a Proth number fell from 1.326 to 1.219 seconds at 20,480
bits, 2.314 to 1.940 at 24,578 bits and 3.680 to 2.857 at 28,673 bits. The research
index records this as issue
[#79](https://github.com/gabrielmongefranco/prime-capacitor/issues/79) with the last
of those figures. The equivalent in bits, 20,480, appears nowhere else under `docs/`.

The fixture the study used is `3 * 2^20909 + 1`, a real Proth prime with k = 3 and
m = 20909, so the exponent (N - 1) / 2 is `3 * 2^20908`. It is the only concrete fixture
offered and it appears nowhere else. The reason a Proth power can cross over somewhere
different from a general power is the shape of the exponent: for N = 1 + k * 2^m the
exponent is a short odd part, here only two bits, followed by m - 1 plain squarings, while
a general modular exponent has no such shape, so the 192-word crossover tuned for
`power_odd` carries no authority here. A repeat is easy to get wrong: time the form-aware
path at the same base, because hunting for a nonresidue or converting the number to
decimal will swamp the difference, and check that both arms agree exactly, since Euler's
criterion fixes the reference residue as `a^((N - 1) / 2) mod N` and changing the
Montgomery representation cannot change it. The negative controls are a composite with
Jacobi symbol -1 and a failed power. No directory under `experiment-evidence/` holds this
run.

#### The perfect-power screens, in src/big-modular.hpp

`perfect_power` rules exponents out either with a cheap remainder screen or with
Bernstein's 2-adic Newton root, and two constants decide which runs first. The
screen is used for odd exponents below `two_adic_screen_exponent`, set to 127, and
for every odd exponent when n has fewer than `two_adic_screen_bits` bits, set to 3,584
(901ab4d,
307050d, re-measured in 2647bda). Before the size threshold existed, the 2-adic root
ran first for every odd exponent, and `perfect_power` on random numbers of 192 to
2,048 bits had become up to twice as slow as before. At 2,097,151 bits the exponent
constant was timed at values 3, 7, 17, 31, 61 and 127, where the times fall from
0.300 to 0.160 seconds, so 127 was chosen. The size threshold was timed from 512 to
5,120 bits, and 3,584 bits is where the two orders cross, at about 161 and 164
microseconds per number.

#### The polynomial second stage, in src/factor-finding.hpp

The automatic choice of second stage first used one fixed rule, taking the
polynomial stage whenever B2 - B1 was at least 10,000,000, a value measured only at
287 bits (971d6af). For larger numbers the polynomial stage was slower near that
range, which made the 25-digit row of `factor` run its p-1, p+1 and curve second
stages 30 to 74 percent slower from 512 bits up. Commit b26b865 replaced the rule
with a six-row table indexed by the word length of n, running from 10,000,000 up to
5 words to 70,000,000 above 24 words, each row measured with the p-1 method and
checked with one elliptic curve. The pages give the range of values. That the first
rule was wrong above 512 bits, and by how much, is recorded only in the source
comment and here.

Within that choice, the polynomial stage is taken only from plan level a = 1
(971d6af). At level 0, with dF = 240, it costs about as much as the standard
continuation: 4.24 to 4.41 seconds against 4.11 to 4.43 over four runs each at
B1 = 1,155 and B2 = 10^9. At B1 = 2,310, which reaches level 1, it took 2.41 to 2.44
seconds against 4.12.

#### Two more measured limits

The polynomial second stage plans within a fixed memory limit of 256 MiB rather than
one the caller sets (833dce2). Every measured peak stayed below it: 220 to 228 MiB in
three runs at 512 bits, 214 MiB for p-1 and 222 MiB for one curve at 6,400 bits, 155
MiB at 287 bits and 182 MiB at 1,024 bits, against plan estimates of 255.4 MiB at 8
words and 255.8 MiB at 100 words. A caller-set limit was rejected because it would
need a new public option. The limit and the 228 MiB worst case are documented; the
plan estimates, the per-size peaks and the rejected option are not.

The ECPP class-polynomial table stays at class number 16, covering the 1,225
fundamental discriminants with class number at most that (bbdffbc, confirmed in
833dce2). The cost of that choice was measured in bytes: 644,656 bytes of
coefficients, a source file of 1.83 MB, and a static library growing from 1,521,040
to 2,473,078 bytes. The table and its class-number limit are documented. The byte
figures are not. Widening it is tracked as issues
[#67](https://github.com/gabrielmongefranco/prime-capacitor/issues/67) and
[#68](https://github.com/gabrielmongefranco/prime-capacitor/issues/68).

The bounded-base test shares its tail squarings across bases, cutting the shared part
eight factors of two before the end of n - 1 (4ee764b). Eight was the tuned quantity,
and below eight factors of two nothing changes. On 512-bit primes, before and after,
the times by the count of twos in n - 1 were 79.0 and 79.3 milliseconds for 1 two,
105.1 and 87.1 for 32, 131.1 and 87.0 for 64, 182.7 and 86.3 for 128, and 215.6 and
85.6 for 170. The architecture page describes the shared exponent and the last eight
twos, and the research index gives the earlier estimate of about 5.6 ordinary
squarings per factor of two, recorded as issue
[#82](https://github.com/gabrielmongefranco/prime-capacitor/issues/82). The measured
table is only in the commit and here.

Four further details belong with it. The highest-valuation case measured was a direct
`is_prime(2^511 + 143 * 2^250 + 1)` at a median of 454.50 milliseconds, with 810 of 921
samples inside the finishing routine or its callees; the 128-zero fixture gave 661 of 912,
or 72.5 percent. The correctness argument is short: the sequence doubles its exponent from
the odd part upward, and once a term is -1 the next is 1, so a shared checkpoint that is
neither 1 nor -1 proves no earlier term was either, and only the tail can still pass. A
checkpoint equal to 1 destroys that history, because it cannot tell an earlier -1 from a
nontrivial square root of 1, and the base is replayed over the odd part alone. For a
uniformly sampled unit modulo a prime the chance of that ambiguous state is exactly 2^-t,
with t = 8 as shipped, but the library's bases are a fixed list rather than uniform
samples, so the real replay fraction has to be measured rather than assumed. Two numbers
remain unmeasured after the merge and are worth treating as open measurement questions
rather than as settled: the retention target the change was to be judged against, which
was 1.5 times at 512 bits with 128 trailing zeros and no measurable regression on ordinary
inputs, and that replay fraction. The control fixture `2^511 + 209 * 2^128 + 1` was
independently proven prime with PARI/GP's `isprime(n, 2)`, and its odd multiplier has 384
bits, so it stays outside even the widened Proth range and cannot be short-circuited by
the special-form test.

The means of reproducing the sample attribution are not in the repository.
`experiment-evidence/02-neighbors/` holds only `cases.tsv`, `cap-check.cpp`,
`measure-cpu.cpp`, `prototype.patch`, `summarize.py` and the CSV files. The base-counting
script, which runs SymPy over the primes up to the library's own bound of bits squared
times 480453014 divided by 10^9 and counts the round at which each base finishes with
padding to a multiple of eight lanes, and the profiling harness `probe.cpp` with its
`classify.py` companion, are not there.

### Detail that reached no other page

Four changes were kept and are named elsewhere, but the reasoning behind them is only in
commit messages, source comments and the issues. It is written out here.

#### Why the widened Proth proof reaches k < 2^(2m)

The research pages derive the cube-root form of the Proth rule: three factors would exceed
F cubed, and two factors with u + v at least F would give N of at least F cubed plus one.
The shipped code relies on a tighter version, which is worth writing out because it is
what makes the range sound. Write N = 1 + kF with F a power of two. If a composite N has
the two factors 1 + Fu and 1 + Fv, then k = u + v + Fuv. If u + v is at least F, then uv
is at least u + v - 1, which is at least F - 1, so k is at least F squared. For k below F
squared, therefore, u + v is below F, which makes S = k mod F and T = k / F rounded down
the only candidate pair, and the whole test is one quadratic.

The acceptance condition is a checklist, and all five parts are needed: T greater than 0,
the discriminant S squared minus 4T not negative, that discriminant a perfect square, the
root r smaller than S, and S - r even. The research pages say only "two positive integral
roots".

Two by-products belong with it. The reference routine `split_after_proth_power` returns
the pair 1 + ((S - r) / 2) * 2^m and 1 + ((S + r) / 2) * 2^m, so the test can hand back
the factorization and not just a verdict; the shipped `divisor_pair_exists` returns only a
yes or no, so that is an unused by-product. And a base whose Jacobi symbol is 0 is itself
a divisor; the shipped code returns composite in that case, but no research page records
it as part of the method.

The test matrix the issue asked for was both range boundaries, a zero discriminant, a
negative discriminant, perfect squares, and a composite that passes the power.

#### The cap of 257 that was left out, and why

The neighbor search now tries the special-form tests first. The study also proposed
capping the extra bases at 257, and that part was deliberately left out. The adversary is
worth recording, because it is the reason. Take P = 1 + 81 * (the product of the odd
primes from 3 through 257) * 2^384. Its multiplier is below 2^384 and P has 733 bits.
P is 1 modulo 8r for every odd prime r up to 257, so reciprocity forces the Jacobi symbol
to be +1 for each of those bases and none of them can prove anything. Base 263 is the
first usable one, and it satisfies the Euler congruence. The shipped `decide_proth_number`
therefore uses `min(bounded_base_limit_for_bit_length(bits), UINT32_MAX)` instead of a
fixed cap.

One measured count from the same study is the link to issue
[#82](https://github.com/gabrielmongefranco/prime-capacitor/issues/82): the stock
`next_prime(223 * 2^512 - 1 + 1)` ran 6,198,311 scalar finishing squarings, counting the
padded lane.

Two controls belong with any repeat. For every special-form fixture, check that
`next_prime(p - 1, Mode::standard, 1)` returns p and that the matching backward call does
too. Use 2^67 - 1 as the composite control for the search routing; the research page uses
it for the Lucas-Lehmer test but not for this path. The study also stated plainly that the
change gives no dependable speed gain on ordinary inputs, which is worth carrying as its
own conclusion.

#### The Pocklington check with one modular power

The checker now computes the partial power `a^((N - 1) / q) mod N` once and reuses it, in
`check_pocklington_expensive` in `src/certificate-check.cpp`. The published timings start
at 2,048 bits. The 512-bit row never reached a page: 0.120802 milliseconds of elapsed time
and 0.12 milliseconds of processor time before, against 0.068553 and 0.069 after. It is in
`experiment-evidence/04-pocklington/arithmetic.log`.

The substitution is safe for a reason worth stating: z^q is congruent to a^(N - 1) modulo
N for every integer modulus, not only for primes, so it cannot change any verdict. The
saved exponent bits are exactly those of the quotient (N - 1) / q, which would otherwise
be evaluated twice. A worked example small enough to check by hand is N = 23, q = 11,
a = 5, h = 2 and z = 2, giving z^11 congruent to 1 modulo 23 and a greatest common
divisor of 1. When z is zero the reference code takes the difference as N - 1 rather than
computing z - 1, so the greatest common divisor stays defined; the shipped checker
expresses the same thing with `subtract_modulo`. Both failure causes still report
`pocklington_failed` at the witness line, so the diagnostic is unchanged, and malformed
input still stops before the arithmetic runs.

#### The 8,192-bit cap on the cofactor test

Bounded factoring once ran the base-2 strong test on a cofactor of any size, and two cases
forced a limit. A random 131,072-bit number with a trial bound of 2^24 spent about 0.9
seconds factoring and over 7 minutes in the test; after the cap the whole call took about
0.9 seconds. A cofactor of about 70,000 bits at bound 3 took 68 seconds before and 0.02
seconds after. The limit was set at 8,192 bits, where the test takes about 0.1 seconds or
less, and it is `maximum_tested_cofactor_bits` in
`include/prime-capacitor/number-theory.hpp`. The constant is named on the architecture
page; these two measurements are only in the commit message and the header comment.

The same commit corrected the documented trial-division threshold from "below 6,144 bits"
to "fewer than 96 words", which is at most 6,080 bits, and dropped the claim that trial
division always measured faster than the product tree. It also left two base-2 screens on
the same cofactor, one in `finish_bounded_factorization` and one in `work_on`, which is
the duplication that issue
[#88](https://github.com/gabrielmongefranco/prime-capacitor/issues/88) proposes removing.

### Findings already documented elsewhere

These were found in the history as well. Each is written up on the page named in the last
column, which is where to read the detail. Three rows are an exception: the rows for
issues [#64](https://github.com/gabrielmongefranco/prime-capacitor/issues/64),
[#65](https://github.com/gabrielmongefranco/prime-capacitor/issues/65) and
[#73](https://github.com/gabrielmongefranco/prime-capacitor/issues/73) point at a one-line
status in the research index, and the sections above carry the parts of those three that
are not recorded anywhere else.

| Finding | Outcome | Written up in |
|---|---|---|
| Smallest-factor index for 64-bit factoring, 1.3 times as fast against a target of 2 | Dropped | [factoring-and-proofs.md](../factoring-and-proofs.md), [research-factoring.md](../research-factoring.md) |
| Six factoring ideas from issues [#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8) and [#11](https://github.com/gabrielmongefranco/prime-capacitor/issues/11), dropped for reasons other than effort | Dropped | [factoring-and-proofs.md](../factoring-and-proofs.md), [research-factoring.md](../research-factoring.md) |
| The 30-to-70-times estimate for APR-CL and ECPP from issue [#11](https://github.com/gabrielmongefranco/prime-capacitor/issues/11), refuted by measurement | Corrected | [research-factoring.md](../research-factoring.md), [benchmarks.md](../benchmarks.md) |
| A smaller finite witness bound, derived twice by the first report and the second review, built, measured and left out, issue [#80](https://github.com/gabrielmongefranco/prime-capacitor/issues/80) | Measured, not implemented | [smaller-witness-bound.md](smaller-witness-bound.md) |
| Halving the base limit of the bounded-base test to ln(n)^2 for n of at least 3,000 | Kept | [exact-library.md](../exact-library.md), [architecture.md](../architecture.md) |
| ADX row kernel for Montgomery multiplication, chosen at run time | Kept | [architecture.md](../architecture.md), [usage.md](../usage.md) |
| APR-CL replacing the bounded-base test in standard mode from 768 bits | Replaced | [benchmarks.md](../benchmarks.md), [usage.md](../usage.md) |
| ECPP certificate work limit of 2^28 units, about 19 minutes in the worst case | Kept | [certificate-format.md](../certificate-format.md) |
| ECPP proving 10 of 10 primes at 1,024 bits, 9 of 10 at 1,536 and 7 of 10 at 2,048, and usually stopping above about 3,000 bits | Kept | [roadmap.md](../roadmap.md), [architecture.md](../architecture.md) |
| APR-CL parameter shrinking by estimated cost per bit, holding the discrete-log table at 17.3 MB | Kept | [architecture.md](../architecture.md), [verification.md](../verification.md) |
| Number-theoretic transform for polynomial products from 32 coefficients | Kept | [architecture.md](../architecture.md), [factoring-and-proofs.md](../factoring-and-proofs.md) |
| Trial division against a product tree from 96 words, with a 4,096-word node cap | Kept | [architecture.md](../architecture.md), [factoring-and-proofs.md](../factoring-and-proofs.md) |
| Capping the base-2 cofactor test in bounded factoring at 8,192 bits | Kept | [architecture.md](../architecture.md) |
| Decimal conversion split at powers of 10^9, 7.7 seconds down to about 0.6 | Replaced | [usage.md](../usage.md), [verification.md](../verification.md) |
| Key audit: capped related lists and a coprime base in place of pairwise comparison | Replaced | [audit-public-keys.md](../how-to/audit-public-keys.md), [verification.md](../verification.md) |
| Pocklington certificate checking with one power instead of two, issue [#73](https://github.com/gabrielmongefranco/prime-capacitor/issues/73) | Kept | [research-notes/README.md](README.md), [verification.md](../verification.md) |
| Special-form tests moved ahead of the bounded-base test in neighbor searches, issue [#65](https://github.com/gabrielmongefranco/prime-capacitor/issues/65) | Kept | [research-notes/README.md](README.md) |
| Widened Proth proof for k of up to 2m bits, issue [#64](https://github.com/gabrielmongefranco/prime-capacitor/issues/64) | Kept | [research-notes/README.md](README.md) |
| Eight storage formats compared for the prime database at 10^9 and 10^10 | Research only | [roadmap.md](../roadmap.md) |
| The storage comparison above 10^10, with the digit-chunk layout that was never written down | Open | [roadmap.md](../roadmap.md) |
| Comparing count_primes with primecount, and whether to reuse primesieve or primecount | Open | [roadmap.md](../roadmap.md) |
| Prime counting cost growing with about x^(3/4), checked by an exact count | Kept | [architecture.md](../architecture.md), [benchmarks.md](../benchmarks.md) |
| Spreading the bounded-base test across up to 64 threads with a thread-independent answer | Kept | [usage.md](../usage.md), [verification.md](../verification.md) |
| Test suite split into tiers, with per-test time budgets | Kept | [verification.md](../verification.md) |
| Package builds moved off every change, then one package restored per pull request | Replaced | [packaging.md](../packaging.md), [verification.md](../verification.md) |
| The packaging script's build-folder delete, replaced by a refusal and a marker file | Replaced | [packaging.md](../packaging.md) |
| The cross-build emulator dropped by a test rewrite and put back | Restored | [packaging.md](../packaging.md), [verification.md](../verification.md) |
| Microcontroller memory measurement behind the Arduino guidance | Kept | [packaging.md](../packaging.md) |
| Whole-benchmark cost, 12 minutes with IFMA and 34 without | Kept | [benchmarks.md](../benchmarks.md) |
| The template attribution note moved into the README's hidden header and credits | Replaced | [README.md](../../README.md) |
| The research archive and the index that gives every idea a status | Kept | [research-notes/README.md](README.md) |

### Conclusion

You now have a place to look before proposing something the project has already
tried. If an idea appears above under a section other than the last one, its
reasoning is recorded here and in the commit history and nowhere else, so start by
reading the commit named beside it. The research index covers the ideas raised from
issue [#63](https://github.com/gabrielmongefranco/prime-capacitor/issues/63) onward
and gives each one a status; this page covers what came before it and what fell out
of the planning pages when they were deleted.

### Additional resources

- [Research index](README.md)
- [Seven experiments in finding and proving larger primes](prime-capacitor-research.md)
- [Second review of the seven prime-finding experiments](second-review.md)
- [A smaller witness bound, written up but not used](smaller-witness-bound.md)
- [Architecture](../architecture.md)
- [Factoring and proofs](../factoring-and-proofs.md)
- [Research on factoring](../research-factoring.md)
- [The exact library](../exact-library.md)
- [Usage](../usage.md)
- [Project roadmap](../roadmap.md)
- [Verification](../verification.md)
- [Certificate format](../certificate-format.md)
- [Packaging](../packaging.md)
- [Benchmarks](../benchmarks.md)
- [Public key audit](../how-to/audit-public-keys.md)

[Back to project README](../../README.md)
