<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Finding and proving large prime factors

[Back to project README](../../README.md)

A large input can have a small factor, a large factor that is easy to prove, or two large factors that are both hard to find. This study looks at all three cases. On the unchanged library, a standalone primality call settled a 9,941-bit cofactor that the factoring interface returned as unknown. For the search itself, the strongest mathematical result came from retaining what is known about every divisor of a structured number.

The source examined on December 7, 2026 was [main at b4341a6][source]. The timings below come from that source. Exact examples, counts from a finite census, published benchmarks and proposed experiments are identified separately. The experiments establish neither a general speedup for unrelated inputs nor a new record for the size of a factor found. The [evidence guide][evidence] gives the inputs, reproduction commands and unpacked results.

### Decisions on the nine proposals

| Research question | Evidence and decision |
| --- | --- |
| 1. Prove a large cofactor of known form | Reproduced through two public interfaces. Let an eligible Mersenne or Proth cofactor reach its specialized test when it fits the caller's proof budget. |
| 2. Keep a divisor exposed by a primality test | An exact 121-bit example and the factoring code show where a divisor is lost. Reusing a completed test also saves work on inputs whose witness yields no divisor. |
| 3. Share elliptic curve setup | The prime power schedule and some transform tables repeat across independent curves. The cost of rebuilding them still needs profiling. [Curve experiments][curves] |
| 4. Choose Williams seeds using the input family | An exact first-stage census found a larger gain for factors in a known residue class than for unrestricted prime pairs. Both comparisons used three seeds. |
| 5. Retry Pollard's method with more bases | A small base can separate factors that the fixed base always misses. A deterministic bound is useful when coverage matters. Random retries already work well on the family covered by the argument below. |
| 6. Retain multiplicative orders after a split | A checked order restricts every prime divisor of a cofactor. A second congruence can reduce a balanced divisor search to one square test. [Order proof and example][orders] |
| 7. Narrow the progression for Fermat factors | The stronger congruence eliminates half the candidate progression before sieving. Elapsed time still depends on the existing filters. [Fermat factor progression][orders] |
| 8. Split powers symbolically | Certain families admit an exact split even when the original value is inconvenient to expand. Both resulting parts may need further factoring. [Cyclotomic identities][orders] |
| 9. Preserve the original formula for the special number field sieve | A hard cofactor inherits a common polynomial root from the original number. Two related cofactors can even share the algebraic side of the sieve. Relation yield and end-to-end cost need measurement. [Polynomial pairs][orders] |

### A prime cofactor that the library can already prove

Set $M=2^{9941}-1$ and factor $3M$. With the default trial bound and search size and a proof budget of 9,941 bits, the public C factoring call reported 3 as prime and $M$ as unknown. The worker checked the 8,192-bit cofactor screening limit before the proof budget. A separate call to the public primality test returned true for $M$. Three original process CPU times were 72.076, 72.524 and 66.013 milliseconds. Their median was 72.076 milliseconds. The evidence file records a separate rerun. These timings measure the standalone proof only. [Factoring cutoff][cutoff] · [Special-form dispatch][forms] · [Baseline evidence][baseline]

The narrow change described here is now in the library. The worker recognizes nothing itself: a part above the screening limit and within the proof budget is handed to the same pair of shape deciders that the primality test uses, and a part of any other shape still comes back unknown. The same call now reports 3 as prime and $M$ as prime. On one cloud container the call took 0.022 seconds before the change and 0.064 seconds after it, against 0.047 seconds for the standalone proof on that machine; the measurements above remain the baseline from the original run. The cost of proving a large cofactor of arbitrary form is still a separate decision, and such a cofactor is still reported as unknown. [Issue #86 record](open-questions-factoring.md)

### Divisors exposed during a compositeness check

For the odd integer $N=(2^{122}-1)/3$, write $N-1=4d$. The base-2 test reaches $x=2^d\bmod N=2^{61}$, then $x^2=1\bmod N$. Taking the GCD with each sign gives two proper divisors.

$$
\gcd(x-1,N)=2305843009213693951,\qquad
\gcd(x+1,N)=768614336404564651.
$$

The factors are prime, multiply to $N$, and exceed the default trial bound. With generic search disabled, the current worker returns the unsplit composite. The primality loop has already computed the residue that would supply the split. Most Miller-Rabin failures do not expose such a root. For those cases, passing the original screening result into the worker could still avoid a second test on the same cofactor. Any implementation would have to define whether keeping a divisor changes the contract when the caller disables search. [Squaring loop][squaring] · [Initial cofactor and second test][worker] · [Baseline evidence][baseline]

A related observation applies if a calculation encounters two square roots of minus one modulo the same odd integer. Modulo 65, both $2^3=8$ and $7^3=18$ square to $-1$. Together they give $\gcd(18-8,65)=5$. For odd $N$, two roots that differ even after identifying opposite signs give a proper divisor because $N$ divides their difference times their sum. Recording one root up to sign might reuse work across bases. Its frequency on large inputs remains unmeasured. [Known-exponent splitter][splitter]

### Williams seeds on an exhaustive set of prime pairs

Williams's method raises an element to a smooth exponent. A smooth exponent here is $M=\operatorname{lcm}(1,\ldots,B)$, built from small prime powers. For an odd prime $p$ and a nonzero discriminant $P^2-4\bmod p$, its quadratic character determines which group the trace $P$ uses. A square leads to a group of order $p-1$. A nonsquare leads to a group of order $p+1$. The element's own order must divide the exponent to reach the stage-one endpoint. For a product $pq$, the final GCD splits it when at least one seed reaches that endpoint at exactly one of the two primes. [Seed definitions][seeds] · [Endpoint test][lucas]

The library's first three traces are $2/7$, $6/5$ and 3. Their discriminants have square classes $-3,-1,5$. All are squares for primes in the classes 1 and 49 modulo 60, two of the 16 invertible classes. Three independent quadratic characters already attain the smallest possible all-square density, one eighth, among unrestricted primes for this criterion. Knowing a factor's possible residue classes changes which discriminants are useful. Trace 6, already available later in the implementation, has discriminant 32 and square class 2. Among primes congruent to 1 modulo 60 it distinguishes 61 from 1 modulo 120. The current configuration can still find factors in either class by its other methods. [Williams seeds][seeds]

The census used $B=100$ and all 68,906 primes strictly between 100,000 and 1,000,000. Each row counts unordered pairs of distinct primes. The last two rows use subsets of the first. Both configurations keep the first two traces. The replacement moves trace 6 into the third position. [Exact counts and code][evidence]

| Conditions on both primes | Prime pairs | Splits with trace 3 | Splits with trace 6 |
| --- | ---: | ---: | ---: |
| All primes in the interval | 2,373,983,965 | 647,819,334 (27.29%) | 653,333,298 (27.52%) |
| Each prime is 1 modulo 60 | 9,152,781 | 3,689,736 (40.31%) | 3,977,001 (43.45%) |
| Each is 1 modulo 60 and its successor divides $M$ | 3,916 | 1,240 (31.66%) | 2,520 (64.35%) |

The calculation groups primes by which seeds reach 2 in their Lucas sequences. Two primes give a split if their patterns differ. Direct matrix powers modulo whole products provided 256 independent cross-checks. Across the full set the replacement gained 33,224,940 pairs and lost 27,710,976 pairs that the original three seeds split. Its net gain was 5,513,964. This isolates one final GCD. Intermediate GCDs, checkpoint replay, stage two, trial division and elliptic curves can all change the production result. The primes in this census are small enough for default trial division. No giant-factor throughput or speed claim follows from the percentages. [Stage-one checkpoints][checkpoints]

A general way to choose a trace is to select the discriminant first. Where the denominator is invertible, $P=2(t^2+D)/(t^2-D)$ has discriminant $16t^2D/(t^2-D)^2$. Thus nonzero unit $t$ gives the square class of $D$. A failed inverse may itself give a proper divisor. Under Dirichlet GRH the least quadratic nonresidue modulo a prime $p\ge5$ lies below $(\ln p)^2$. For a squarefree semiprime, a Jacobi symbol of $-1$ guarantees opposite signs at the two factors. Neither statement determines the order of the chosen element. For example, take $N=65$, $D=3$ and exponent 6. Traces 14 and $-4$ give final GCDs 65 and 5 respectively. A useful experiment would select seeds for known input families and compare full runs at equal CPU cost. [Explicit nonresidue bound][lls]

### Fixed and random bases in Pollard's method

The current first stage uses base 3. For $N=88573=23\cdot3851$ and $B=11$, the relation $3^{11}-1=2N$ gives order 11 at both primes. Each stage-one power of 3 reaches 1 at the two factors together. With the same $M=27720$, base 2 instead gives $\gcd(2^M-1,N)=23$. This illustrates the arithmetic of the method. Trial division would find 23 in the normal driver. [Fixed-base implementation][pollard]

For distinct primes dividing $N=pq$, suppose $p-1$ divides $M$ and $q-1$ does not. All units raised to $M$ are 1 modulo $p$. Only $\gcd(M,q-1)$ of the $q-1$ units do so modulo $q$. A uniformly chosen unit therefore separates the factors with probability at least one half, giving at most two independent trials in expectation. For $q\ge3000$, the explicit Dirichlet-GRH theorem for proper subgroups supplies a prime separating base at most $(\ln q)^2$ in this case. This provides a finite retry budget if a bound for $q$ is available. It gives no reason for the hidden $p-1$ to be smooth. [Subgroup theorem][lls] · [Earlier deterministic smoothness algorithm][zralek]

### Experiments for larger inputs

For a residual cofactor with a known order, try the exact congruence on factor sums before a general search. On $4033=\Phi_{12}(8)$ it reduces the balanced interval considered to one sum and returns 37 and 109. For a generic composite, the first engineering comparison would measure elliptic curves completed at fixed CPU and memory budgets, then check how many proper splits and proven prime factors they produced. A hard residual part from a power expression also warrants a special number field sieve comparison. [Orders and power forms][orders] · [Elliptic curve experiments][curves]

The analytic and geometric questions have different success criteria. The principal Dirichlet function encodes the factors in its missing Euler factors. For two distinct primes, a sufficiently accurate residue at 1 would yield their sum. The integer hull of the factor hyperbola also identifies the divisors exactly, and a weighted lattice count recovers that same sum. The open question is the cost of extracting that information for a single input. [Analytic and geometric methods][geometry]

### Conclusion

Special-form cofactor proofs have a demonstrated use through the existing public interfaces. Retaining order information offers an exact search applicable to certain families of large numbers. The Williams census supports an input-dependent comparison at realistic sizes. For future performance studies, report time to first proper divisor and time to a proven prime factor separately, together with CPU spent on unsuccessful runs, elapsed time and peak memory.

### Additional resources

- [Pinned source tree][source], [earlier project factoring work][earlier] and [the separate prime-search study][prime-study].
- [Reproduction commands and data][evidence] and [baseline transcript][baseline].
- [Orders and power forms][orders], [elliptic curve experiments][curves] and [analytic and geometric methods][geometry].
- [Cofactor cutoff][cutoff], [large-number primality tests][forms], [Miller-Rabin squaring][squaring], [factoring worker][worker] and [known-exponent splitter][splitter].
- [Williams seed definitions][seeds], [Lucas endpoint test][lucas], [stage-one checkpoints][checkpoints] and [Pollard starting base][pollard].
- [Lamzouri, Li and Soundararajan on explicit GRH bounds][lls] and [Żrałek on deterministic Pollard factoring][zralek].

[source]: https://github.com/gabrielmongefranco/prime-capacitor/tree/b4341a6b8fca82a14298eb451000bf624de26d46
[earlier]: ../research-factoring.md
[prime-study]: prime-capacitor-research.md
[evidence]: factor-evidence/factor-reproduction.md
[baseline]: factor-evidence/factor-baseline.txt
[orders]: factor-orders-and-power-forms.md
[curves]: factor-curve-experiments.md
[geometry]: factor-geometry.md
[cutoff]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/big-number-theory.cpp#L265-L301
[forms]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/include/prime-capacitor/big-integer.hpp#L290-L305
[squaring]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/big-primality.cpp#L495-L514
[worker]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/big-number-theory.cpp#L279-L309
[splitter]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/big-modular.cpp#L320-L346
[seeds]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/factor-finding.hpp#L339-L352
[lucas]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/factor-finding.cpp#L426-L440
[checkpoints]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/factor-finding.cpp#L344-L393
[pollard]: https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/factor-finding.cpp#L1036-L1046
[lls]: https://arxiv.org/pdf/1309.3595#page=2
[zralek]: https://arxiv.org/abs/0707.4102

[Back to project README](../../README.md)
