<!--
Prime Capacitor research report, 2026-12-07.
Project documentation license: GNU Free Documentation License 1.3 or later.
See https://www.gnu.org/licenses/fdl-1.3.html and the linked project README.
-->
# Prime Capacitor

## Seven experiments in finding and proving larger primes

[Back to the project README](../../README.md)

December 7, 2026. All project source references use main commit `b4341a6b8fca82a14298eb451000bf624de26d46`. A candidate can be easy to *generate* because we choose its form, yet hard to *prove* when somebody else supplies it. An exact *next-prime* search has a third obligation. It must also dispose of every intervening candidate. The results below keep those three jobs distinct. [Project README](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/README.md)

### Implementation decisions

| Idea | Decision | What changed the decision |
|---|---|---|
| 1. Fixed-witness prime generation | Prototype as an opt-in generator for primes with a specified root of unity. | Large CPU savings immediately beyond the existing Proth cutoff. A composite passed the single power in the correctness test, making the final factor check essential. |
| 2. Exact neighboring primes | Implement cheap recognition of special forms. Leave parallel screening off by default. | Public next/previous calls became much faster on known special neighbors. Parallel screening spent more CPU on ordinary candidates and did little for the final proof. |
| 3. Elliptic-curve proofs | Try an optional second search after the fixed table fails. | A wider search produced a certificate for a known failure. It cost more CPU on two ordinary controls the current prover could already handle. |
| 4. Recursive proven-prime generation | Prototype a generator using the existing certificate format. | The bundled checker accepted small transferable proofs. The generator can choose a prime together with the evidence needed to prove it. |
| 5. Giant Mersenne primes | Implement scratch-reusing Karatsuba squaring with a measured crossover. | A full proof above the current public size ceiling succeeded. Small operands still favored the existing square. |
| 6. Fewer Miller–Rabin bases | Review the new mathematical argument independently before changing any cutoff. | A proper divisor could justify a shorter finite bound. The potential saving shrinks sharply with input size. |
| 7. Exact next prime by interval bisection | Keep the paper as a research reference. | Two executable versions of the interval test lost badly to direct search. The paper's own counting engine has no numerical benchmark here. |

The largest full Mersenne proof took 63.61 CPU seconds with reused Karatsuba workspace, versus 170.17 seconds with the current square. The hardest negative result was general-purpose ECPP at 3,072 bits: the wider table built a complete plan, but the CPU budget expired before a certificate existed. These results warrant different implementation decisions even though both prototypes reached further internally.

### Measurement conditions

Experiments ran in isolated checkouts or scratch programs on one shared Linux VM. It exposed five AMD EPYC 9V74 virtual CPUs with a quota equivalent to four CPUs. The host supports ADX and AVX-512 IFMA. Native builds used GCC 14.2, C++17 and Release optimization. Some controls used GNU MP (GMP) 6.3, Python 3.12 or PARI/GP 2.19.1. Those dependencies belong to the experiments. CPU time measures processor work; elapsed time includes scheduling delays. Several studies ran concurrently, so small timing differences and single-run wall times deserve little weight. RSS means the peak resident memory of the measured process. It includes the executable and runtime. Comparisons below name the unit, workload and baseline individually.

The original Lean release proves a statement about zeros of Dirichlet L-functions. The shorter release includes an eventual bound on a weighted prime sum. Neither statement supplies the next integer candidate or a practical threshold for a specific search. Ideas 1 and 6 use explicit published consequences of Dirichlet GRH. The other experiments stand on their own. I inspected the formal statements and used the published independent verification record. I did not rebuild either full proof. [Original Lean theorems](https://github.com/leanprover-community/riemann-hypothesis/blob/original/src/Main.lean#L4-L12) · [Shorter proof's estimate](https://github.com/lsernau/grh-lean/blob/main/grh-compact/src/New/Main.lean#L147-L154) · [Independent verification](https://www.math.uwaterloo.ca/~mrubinst/alpoge_claude_grh/)

### 1. Generate a prime and a root of unity together

Choose `F = 2^m`, with `m ≥ 2`. Search `N = 1 + kF` with `N ≡ 5 (mod 12)`. Every prime in this class has 3 as a quadratic nonresidue. If `3^((N−1)/2) mod N` differs from `N−1`, the candidate is composite. If it equals `N−1`, then for **every** prime divisor `r` of `N`, the element `3^k` has exact order `F` modulo `r`. Thus `r = jF + 1`. Testing those values up to the integer square root completes the proof. On acceptance the same `3^k mod N` is a primitive root of unity of order `F`, useful for exact number-theoretic transforms.

The congruences define one reduced class modulo `3F`. Corollary 1.2 of Lamzouri, Li and Soundararajan guarantees a prime by `F² ln²(3F)` because `φ(3F) = F`. Up to this endpoint fewer than `ln(3F)` possible divisors need testing per candidate that passes the power. This is a bound on the first prime from the start of the class. It gives no guarantee for a requested bit length or a search begun at an arbitrary offset. Each individual verdict follows from elementary arithmetic regardless of the existence bound. [Least-prime bound](https://arxiv.org/pdf/1309.3595#page=3) · [Current Proth cutoff](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/special-forms.cpp#L289-L351)

**Same-candidate experiment.** Two C++ generators used the same sieve, same candidate order and same big-integer library. One called stock `is_prime(N, Mode::standard, 1)`. The other used the fixed power and possible-divisor check. Each timed batch included construction of the sieve plan and five searches. It excluded starting the process and reading expected results. The table gives median process CPU milliseconds over five fresh runs with alternating execution order. Both paths returned the same five primes in every row.

| m | Starting k before alignment | Candidates reaching a proof in five searches | Stock CPU ms | Fixed-witness CPU ms |
|---:|---|---:|---:|---:|
| 64 | Near F/2 | 26 | 0.372 | 0.323 |
| 128 | Near F/2 | 54 | 1.021 | 0.980 |
| 256 | Near F/2 | 116 | 6.979 | 6.515 |
| 64 | Near F | 39 | 13.554 | 0.518 |
| 128 | Near F | 112 | 156.775 | 2.048 |
| 256 | Near F | 102 | 2,623.680 | 6.899 |

For even `m` in this test, begin at `F/2 + 6000s` or `F + 6000s`, for `s = 0…4`. Round up to `k ≡ 1 (mod 6)`, then advance by six. Sieve 128 positions per block with primes from 5 through 4093. Since `k` is odd, the first three rows exercise the existing Proth path. The last three lie just outside it and need at most one possible-divisor check per passing power. At `m = 256` outside the cutoff, median elapsed time was 3,498 ms for stock and 6.92 ms for the prototype. The process memory readings did not distinguish them. The large ratio measures the choice of proof for these deliberately structured inputs. It does not predict ordinary prime-search speed.

**Correctness check.** An independent sieve agreed for all 6,205 candidate occurrences in the stated progression up to its theoretical endpoint for `m = 2…8`, including 1,494 prime occurrences. Some integers occur at more than one exponent. Every accepted root passed the exact-order check. At `F = 16`, the composite `3281 = 17 × 193` passed the power and failed the divisor check. At `F = 64`, the prime `4289 = 67F + 1` lies beyond the Proth cutoff and passed both checks.

**Harder positions in the same class.** I repeated the live-sieve experiment near the existence bound, starting from `k = F floor(ln(3F))² + 6000s` before alignment. A third version used the classical cubic factor test. If `N < F³` and the power passes, any composite has two factors `1+uF` and `1+vF`. Their sum of coefficients is `S = k mod F` and their product is `T = floor(k/F)`. Indeed, three factors would exceed `F³`, and two with `u+v ≥ F` give `N ≥ F³+1`. Checking whether `S²−4T` yields two positive integral roots decides the remaining case. For 6,196 small candidates within both the cubic range and the analytic endpoint, this version also agreed exactly with an independent sieve. Guard the cubic range explicitly. A zero product cannot give two positive roots. [Brillhart, Lehmer and Selfridge](https://doi.org/10.1090/S0025-5718-1975-0384673-1)

| m | Survivors in five searches | Stock CPU ms | Fixed power and divisor loop, CPU ms | Fixed power and quadratic check, CPU ms |
|---:|---:|---:|---:|---:|
| 64 | 44 | 22.390 | 0.756 | 0.717 |
| 128 | 54 | 171.360 | 1.191 | 1.101 |
| 256 | 157 | 2,425.990 | 12.460 | 11.821 |

Both exact methods returned the same five primes at each size. The cheaper proof selection accounts for most of the gain. The quadratic check made a much smaller difference. A public generator would need a precise contract for requested size, allowed progression and effort limit. This experiment establishes no claim about uniform prime sampling.

### 2. Use known special forms in exact neighbor searches

Standard large-number neighbor search skipped the special-form dispatch used by `is_prime`. The prototype checked for a Mersenne number and cheaply recognized a possible Proth number before the normal fallback. It capped the optional Proth witness hunt at base 257 and delayed allocating a copy of `N−1`. Exhausting this optional budget continued the exact search. The fixture put the known prime immediately next to the starting number in each direction. Each cell spans the forward and backward medians of eight timed calls per direction after one warm-up. [Current search routing](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/big-primality.cpp#L619-L640) · [Special-form tests](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/special-forms.cpp#L274-L354)

| Exact neighbor | Stock thread CPU ms | Prototype thread CPU ms |
|---|---:|---:|
| 2¹²⁷−1 | 0.496–0.523 | 0.0089–0.0097 |
| 2⁵²¹−1 | 133.3–138.5 | 0.0765–0.0858 |
| 21 × 2¹²⁸+1 | 7.69–7.73 | 0.0145–0.0155 |
| 223 × 2⁵¹²+1 | 957.8–979.3 | 0.1215–0.1222 |

All 48 cases agreed in both builds. They included eight special cases, ten edge cases and 30 ordinary inputs from 64 to 1,024 bits. Four targeted CTest tests passed. Ordinary-input CPU fell 1.4% in one run and rose 2.3% on repetition. A later alternating stock/prototype/prototype/stock run yielded 13.39 versus 13.53 CPU seconds on average (+1.0% for the prototype). Peak RSS was around 3 MiB in both. Those controls give no dependable ordinary-input speed or memory gain. They justify a quiet-machine regression test before merging.

**Parallel candidate screening.** Five ordinary starts each at 256 and 512 bits were generated by SplitMix64, seed `17 + 256b + i`, for bit length `b` and `i = 0…4`. The prototype filtered sieved candidates by base 2 and consumed results in ascending offset order. A passing candidate still went through an exact test. The 512-bit screen took 3.58 ms elapsed and 1.66 ms process CPU per search with one worker. Four workers took 2.61 ms elapsed and 2.01 ms CPU, testing an average of 24.12 candidates instead of 21.60. At 256 bits four workers increased both elapsed and CPU time. Full 512-bit searches used about 111–116 ms CPU with the prototype versus 116 ms stock. Elapsed-time ranges overlapped substantially. All ten exact results agreed. A separate test placed the base-2 pseudoprime 318665857834031151167461 before a prime; every worker count discarded it after exact checking. The filter timings exclude preparation of the common sieve list. Strict-mode error ordering was outside this prototype. Preserve the first undecided candidate's error in any production implementation.

### 3. Extend elliptic-curve proofs when the existing table fails

Elliptic curve primality proving (ECPP) builds a chain of progressively smaller numbers. The current prover tries curve orders from a fixed table of 1,225 discriminants. The prototype appended 7,988 fundamental discriminants of absolute value at most 50,000 and class number 17–64. It kept the existing choices first, reused the existing root cache and generated a class polynomial only when needed for the chosen chain. It used the project's polynomial generator and the ordinary certificate checker. These measurements isolate increased discriminant coverage; they do not measure a full parallel fastECPP rewrite. [Current ECPP descent](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/ecpp.cpp#L342-L398) · [Morain's fastECPP](https://arxiv.org/abs/math/0502097) · [Enge's implementation and 50,001-digit certificate](https://www.multiprecision.org/cm/)

| Input | Stock result and CPU s | Expanded result and CPU s | Certificate bytes, stock → expanded |
|---|---|---|---:|
| 2¹⁵³⁶−3453, known table failure | Unknown, 0.335 | Prime, 12.79 | none → 79,515 |
| 2¹⁵³⁶−1,001,775, control | Prime, 9.00 | Prime, 10.10 | 81,171 → 95,027 |
| 2¹⁵³⁶−2,000,409, control | Prime, 8.49 | Prime, 15.05 | 99,740 → 92,219 |

One thread, seed 1, default work budget and backtrack limit. Expanded CPU includes the child polynomial generator. The first input produced a 59-step certificate in 16.79 seconds elapsed. A smaller expansion of 1,357 entries and a separate fourfold increase in the factor-stripping bound both returned `unknown`. The big expansion added 133,840 executable bytes. This proof needed three new polynomials, totaling 10,389 bytes in the disk cache. The parent and generator separately peaked at about 8.9 and 9.3 MiB; simultaneous peak memory was not measured. One preselected failure and two controls cannot estimate the completion rate of a random population.

On the failed stock case, PARI/GP 2.19.1 independently produced a certificate in 10.339 CPU seconds and checked it in 0.773 seconds. It also proved and checked `2^3072−47` in 83.172 and 4.565 CPU seconds, respectively. Those times separate proof creation and verification. Prime Capacitor's successful ECPP call includes checking its own certificate. A separate experiment optimizing small-factor removal agreed on all 76 sampled curve orders, but failed to produce a repeatable speedup. The evidence favors a retry with new discriminants, keeping a short budget for inputs where the fixed table works.

**The 3,072-bit stress case.** Stock exhausted its 16 backtracks in 53.67 CPU seconds on `2^3072−47`. Two expanded variants reached a 130-second wall cap without a verdict. A longer run with the wider table found a 127-step descending plan and began curve construction. It hit the 210-second prover CPU cap before producing a checked certificate. Total CPU including child generators was 220.27 seconds. This is an incomplete proof. PARI's completed proof on the same input makes it a useful future acceptance test. A held-out success rate under a fixed budget matters more than the largest table that fits.

### 4. Generate a proven prime from a smaller proven prime

Start by recursively proving a prime `q` of just over half the requested bit length. Draw `k` in a range that makes `N = 2kq+1` the requested size and `(q+1)² > N`. Sieve small factors, then find a base satisfying the two Pocklington checks in the existing format. They force every prime divisor of `N` to be 1 modulo `q`, which excludes a divisor through the square root. A deterministic 64-bit leaf ends the chain. This prototype uses a known method and adds a producer for certificates the library already understands. [Library checker](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/certificate-check.cpp#L659-L689) · [Maurer's recursive generation method](https://crypto.ethz.ch/pubs/Maurer95a)

| Output bits | Generation CPU ms | Certificate bytes | Pinned C++ checker CPU ms |
|---:|---:|---:|---:|
| 128 | 1.37 | 263 | 0.029 |
| 256 | 2.46 | 444 | 0.060 |
| 512 | 7.66 | 783 | 0.295 |
| 1,024 | 42.07 | 1,428 | 0.769 |
| 2,048 | 511.30 | 2,689 | 4.240 |
| 4,096 | 4,814 | 5,182 | 54.095 |
| 8,192 | 24,337 | 10,145 | 235.687 |

Through 4,096 bits the cells are medians from five seeds. At 8,192 bits the three generation CPU times were 24.228, 24.337 and 58.705 seconds; the individual nine-step certificates were 10,143–10,147 bytes. The last row shows medians. Generation used Python and GMP 6.3, sieving by odd primes through 4093, `ceil(b/2)+1` bits for the child prime, and at most eight witness bases per candidate. Seeds were 314159, 271828, 1618033, 1414213 and 1732051. The generator, a packaged C checker and a command-line checker verified fixture handling. To check compatibility at the report's exact commit, a separate C++ harness read each expected modulus and called the pinned library's two-argument checker. All 33 generated Pocklington chains verified against their expected integers at the pinned revision. The last column measures that call, with file I/O excluded. The packaged control used a build from revision `1b16e24`; the table uses the fresh current-revision verification for every size. Through 4,096 bits, peak RSS of the Python/GMP generator and its loaded checker stayed below 19 MiB. The older checker/prover source differences relevant here were comments. Wrong claimed moduli and invalid witness values were rejected in the negative controls. At 4,096 bits, generation ranged from 0.625 to 27.150 CPU seconds. A 16,384-bit attempt reached its 180-second wall limit without a result.

**Two different comparisons matter.** On the *same* generated primes at 128, 256 and 512 bits (seed 314159), ECPP produced certificates of 657, 2,084 and 6,911 bytes. ECPP took 26.6, 36.0 and 193.2 ms of CPU to obtain the proofs. The recursive method has extra information about `N−1` at creation time. On an independent 2,048-bit generation workload, the median CPU cost for a 32-round probable-prime result was 219 ms, compared with 511 ms for the transferable Pocklington proof. That result has a different guarantee. At 8,192 bits the fixed-seed 314159 probable-prime control took 6.69 CPU seconds, compared with 24.23 seconds to generate the proven prime from that seed. Input distributions differ. Measurements using Python/GMP generation cannot establish an exact C++ implementation speedup.

**Prefix reuse was cheap in this sample.** Five 2,048-bit primes shared one 1,025-bit certified `q`. Building the prefix once cost 7.66 ms of CPU; independently rebuilding the identical prefix five times cost 39.78 ms. The five terminal searches alone took about 1.5 seconds CPU. Each standalone certificate still needed its full prefix. Caching verification of a shared prefix was not benchmarked. The useful first feature is producing a small portable proof; a new shared-certificate format has less evidence behind it.

**A cheaper check for the existing format.** Define `z = a^((N−1)/q) mod N`. The other power required by Pocklington is exactly `z^q mod N`. The current checker computes the two powers independently. Reusing `z` reduced native CPU time for the top certificate step from 3.921 to 2.542 ms at 2,048 bits, 24.676 to 16.508 ms at 4,096 bits, and 188.916 to 126.181 ms at 8,192 bits. Seven repetitions alternated the order and kept the prime, witness and child prime identical. This measures the arithmetic of one step, excluding parsing and the rest of the chain. It is a small, separately reviewable improvement for existing certificates. Preserve the checker’s diagnostics and work-budget behavior.

A cube-root certificate could admit larger growth per level by checking the only possible quadratic factorization. Section 1 tested the corresponding arithmetic for powers of two. Extending the certificate grammar to a general prime `q` would require separate checker review and negative fixtures. The current format already delivers the generation results in the table.

### 5. Speed up the square in the Lucas–Lehmer loop

For prime exponent `p`, the Lucas–Lehmer test starts at four and performs `p−2` modular square-and-subtract steps. The current Mersenne path uses a quadratic schoolbook square for every step. A scratch, exponent-based harness called the repository's existing Karatsuba square, allocated its scratch space once, and used the existing Mersenne reduction and subtraction. The public API still enforces its original input limit; the research harness accepts a known prime exponent directly. [Current loop](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/special-forms.cpp#L141-L157) · [Karatsuba implementation](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/big-number-arithmetic.cpp#L416-L437)

**Full proof.** For the known Mersenne prime `2^132049−1`, both methods completed all 132,047 rounds and returned zero. Schoolbook used 170.17 CPU seconds and Karatsuba used 63.61, a factor of 2.68 on this machine. These were single full runs. Elapsed times were 336.27 and 67.52 seconds under different host loads. Six alternating pairs of shorter windows at the same size independently gave a median CPU speedup of 2.46×. Full tests at 4,423, 9,941 and 19,937 bits gave median speedups of 0.93×, 1.12× and 1.45×. Both versions also produced the expected nonzero residue for the composite `2^67−1`. [Known prime exponents](https://www.mersenne.org/primes/)

| Exponent or operand bits | Rounds per paired window | Median paired CPU speedup | Extra scratch bytes |
|---:|---:|---:|---:|
| 44,497 | 220 | 1.70× | 20,928 |
| 86,243 | 60 | 2.23× | 41,896 |
| 132,049 | 30 | 2.46× | 65,104 |
| 216,091 | 12 | 3.24× | 106,544 |
| 1,000,003 | 2 | 6.19× | 498,304 |

Each pair used identical inputs, six alternating-order pairs and the existing 64-word recursion threshold. GMP independently checked the window endpoint. At 1,000,003 bits, fresh-process peak RSS increased from 2,256 to 2,744 KiB. A separate single-step test on a dense 2,976,221-bit operand agreed with GMP and used roughly 1.42 MiB of extra scratch. Neither large-operand test establishes primality for its exponent. Keep a schoolbook cutoff and tune the crossover on more than one processor. A specialized exponent API would allow full larger tests without changing size contracts for arbitrary integers. Transform-based squaring remains a separate, unmeasured project.

### 6. A smaller finite Miller–Rabin bound

The tempting shortcut is to multiply the library's cutoff by 0.8. Theorem 1.2 of Lamzouri, Li and Soundararajan gives that coefficient with an asymptotic error term for an index-two subgroup. It supplies no finite input threshold for making that substitution. A different argument from this study uses their already explicit Theorem 1.1(2) and gives a candidate bound that can be checked. I would submit the following deduction for independent number-theory review before relying on it for a public primality verdict. [Theorems 1.1 and 1.2](https://arxiv.org/pdf/1309.3595#page=2) · [Library's bounded-base implementation](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/big-primality.cpp)

**Proposed lemma.** Let `N` be an odd composite that is not a perfect square. There is a proper divisor `d > 1` of `N` and a proper subgroup of the invertible residues modulo `d` that contains every base passing the strong Miller–Rabin test for `N`, after reduction modulo `d`. The proof needs the existence of `d` only. The implementation never factors `N`.

- If `p² | N`, use `d = p² < N`. Every passing base satisfies the Fermat congruence modulo `d`. The subgroup satisfying it is proper because `1+p` has order `p` and `p` does not divide `N−1`.
- If `N = pq` for distinct primes `p < q`, use `d = q`. The same subgroup is proper because the group modulo `q` is cyclic and `N−1 ≡ p−1 (mod q−1)`.
- Otherwise `N` has at least three distinct prime factors. For any passing base, the power of two in its multiplicative order is the same at every prime factor. This follows directly from the strong test: the odd part of the exponent gives 1 everywhere, or the same squaring step gives −1 everywhere. For two factors `p,q` with different powers of two in `p−1,q−1`, every passing base is a square modulo the factor with the larger power. If those powers are equal, its two Legendre symbols agree. In that case the kernel of their product is a proper subgroup modulo `pq < N`, by the Chinese remainder theorem.

If every prime base through `X` passes, no prime through `X` divides `N`. Hence `N/d > X` and `d < N/X`. With `X ≥ 3000` and `ln²(N/X) ≤ X`, the hypotheses of Theorem 1.1(2) hold for `d`. It supplies a prime base outside the subgroup by `X`, a contradiction. For a `b`-bit input it suffices that `sqrt(X) + ln(X) ≥ b ln(2)`. A production implementation should retain the current small-input bound, check squares exactly and use conservative integer or directed rounding. It can cheaply exclude most squares by their residue modulo eight.

| Input bits | Current prime bases | Proposed prime bases | Reduction | Median CPU saved in prime pilot |
|---:|---:|---:|---:|---:|
| 128 | 993 | 833 | 16.1% | 11.2% |
| 256 | 3,388 | 3,051 | 9.9% | 9.1% |
| 512 | 11,816 | 11,115 | 5.9% | 5.1% |
| 2,048 | 149,999 | 147,136 | 1.9% | Unmeasured |
| 131,072 | 378,921,402 | 378,739,440 | 0.048% | Unmeasured |

**Checks.** Exhaustive enumeration through 5,000 considered 1,797 odd composite nonsquares and 3,473,606 coprime base/modulus pairs. All 17,630 passing pairs landed in the predicted subgroup. The proposed cutoffs at 128, 256 and 512 bits were 6,394, 27,959 and 117,797. Interval arithmetic checked the rounding inequality. The timing pilot used the actual single-thread IFMA kernel with an adjustable bound and square check, two primes per size, and twelve paired timing blocks. One prime per size required the square-root check. CPU time favored the new path in 8, 7 and 9 of the 12 blocks, respectively. In a repeat linked to the fresh stock archive on another pinned core, median savings were 14.5%, 13.4% and 2.4%, with 9, 11 and 10 favorable blocks. The variation limits precision, especially at 512 bits. Early composite rejection, APR-CL and ECPP get no direct gain from reducing this sweep.

There is also a useful negative result. Prechecking a roughly 1.51-million-bit product of small primes via a greatest common divisor cost about 0.390 ms per 128-bit survivor. The entire original 128-bit proof in that run cost about 0.47 ms. A deeper presieve might pay when amortized across many candidates. Adding this operation to every individual test has little support. A separate corpus included the first 10,000 base-2 strong pseudoprimes from OEIS A001262, ten distinct published record values from A014233, and 3,398 distinct labeled odd composites of at least 3,000 from the repository vectors. Their largest observed first witnesses were 11, 43 and 79, respectively. These are overlapping finite samples. [OEIS A001262](https://oeis.org/A001262) · [OEIS A014233](https://oeis.org/A014233)

The general guarantee rests on the subgroup argument, its analytic hypotheses and correct handling of integer boundaries and squares.

### 7. Find the next prime by ruling out whole intervals

Jiayan Ni's December 1 preprint asserts that a deterministic machine can find a prime in `(N,2N]` in `2^{O(b/sqrt(log b))}` time for bit length `b`. Its bisection has a stronger property. Let `S(x)` be the sum of primes through `x`. It keeps `S(lo) = S(N) < S(hi)`. When the endpoints are adjacent, `hi` is the *least* prime above `N`. The verified source release formalizes machine existence and supplies proof-checking scripts. I found no numerical program for the proposed counting engine, did not replay its Lean build, and have no timings or memory estimates for that engine. The author describes the bound as theoretical and reports the status of peer checking. [Preprint and provenance](https://hexagonmath.org/2612.00123v1) · [Bisection argument](https://hexagonmath.org/pdf/2612.00123v1#page=28) · [Pinned Lean invariant](https://github.com/6teamFurina/prime-algorithm/blob/febd5a596af595db5d91495d110c92bcc827f66d/formal/unified/PrimeAlgorithm/PrimeFinding.lean#L38-L56)

**Executable comparison.** I tested bisection with two available exact interval queries: the library's prime count and a conventional exact prime-sum sieve. Both answer whether the prefix increased. The controls used fresh prefix computations, halted at width one, and compared against stock `next_prime`. Results are median CPU time per query across five processes, each averaged over eight starting points.

| Start | Direct next prime | Count bisection | Sum bisection | Mean prefix queries |
|---|---:|---:|---:|---:|
| Near 10⁷ | 0.509 µs | 3.639 ms | 7.827 ms | 24.375 |
| Near 10⁸ | 0.521 µs | 22.352 ms | 43.289 ms | 27.375 |
| At 47,326,693, verified gap of 220 | 2.71 µs | 19.62 ms | 29.47 ms | 26 |

Offsets for the first two rows were 0, 1, 7, 61, 252, 742, 2399 and 8111. Warm direct calls repeated each input 20,000 times. In the single-gap control, five process runs repeated direct search 40,000 times each and independently verified that both endpoints were prime and all intermediate integers composite. The conventional sum oracle matched an independent sieve on 1,878 inputs. Bisection matched direct search on all starts from 0 through 1,000. The two numeric work arrays for the sum sieve reserved about 0.118 MiB near 10⁷ and 0.374 MiB near 10⁸. All sixteen ordinary answers agreed.

On the 10⁸ sample, matching the direct method would leave about 19 nanoseconds per prefix query, before any bisection overhead. These finite results argue against substituting the library's existing count routine for direct search. The theoretical research question remains interesting for enormous inputs and adversarial gaps. A runnable implementation of the proposed counting engine, a finite cost model and independently verified interval outputs would materially change the evidence.

### Review order

Start with the neighbor routing and Mersenne square changes. Both reuse working arithmetic and have direct public-call or full-proof comparisons. Evaluate the two generators against the output the caller needs: a specified root of unity for idea 1, a documented certificate for idea 4. For general-purpose ECPP, track certificate success within fixed CPU and memory budgets on a held-out corpus. Give the proposed Miller–Rabin lemma an independent mathematical review and check the integer rounding at every supported bit length. Revisit prime-sum bisection when an executable counting engine has a credible finite cost.


### Evidence for replication

The accompanying evidence directory contains raw timing rows, candidate fixtures, selected scratch drivers, the experimental neighbor-routing diff and one complete 8,192-bit certificate with its expected integer. The report can be shared on its own. The evidence README explains the data fields, units and selected reproduction commands. The SHA-256 digest of the 8,192-bit certificate for seed 314159 is `141f069f1dc9cf5ae6827d92770d288a8c1ca1a9e19b38146ada6ae966dfd247`. [Experiment evidence](experiment-evidence/README.md)

[Back to the project README](../../README.md)
