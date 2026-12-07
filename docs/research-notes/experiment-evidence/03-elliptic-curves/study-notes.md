## General-purpose ECPP proof search

The experiment used main b4341a6b8fca82a14298eb451000bf624de26d46, GCC 14.2 (-O3, -DNDEBUG), Linux x86-64 on an AMD EPYC 9V74 (4 aggregate CPU quota). Each ECPP invocation used one thread, seed 1, original work/backtrack/small-factor limits, and the library's unchanged certificate checker before reporting prime. Wall measurements overlapped other experiments. CPU is user plus system, including the generator subprocess on cache misses. Ordinary baseline and prototype share all arithmetic; PARI/GP is an external comparison with its own certificate format and different runtime setup.

### On-demand discriminants

Leave the original list of 1,225 class polynomials first. Append descriptors for the 7,988 negative fundamental discriminants of absolute value at most 50,000 with class numbers 17 through 64, sorted by class number then absolute value. Search using the same cached square roots, genus and Cornacchia tests. Compute no new class polynomials until a completed descending chain has actually selected them. At that point use the repository's Python coefficient generator (all of its per-polynomial checks enabled) and cache the integer words per discriminant. The checker only validates the curve and point data using its existing implementation. A smaller variant adds 1,357 descriptors (absolute value at most 12,000, class number 17 through 36); a factor-bound variant keeps the original table but raises 2^20 to 2^22.

| Number | Fixed table, CPU s | Large on-demand table, cold CPU s | Result |
| --- | ---: | ---: | --- |
| 2^1536 − 3453 | 0.335, unknown | 12.786, prime | 59 steps, 79,515 bytes; 3 new polynomials |
| 2^1536 − 1001775 | 8.995, prime | 10.096, prime | 59 → 65 steps; 81,171 → 95,027 bytes |
| 2^1536 − 2000409 | 8.486, prime | 15.053, prime | 71 → 63 steps; 99,740 → 92,219 bytes |
| 2^3072 − 47 | 53.665, unknown | 220.273 total CPU s, interrupted | 127 descending steps found; prover hit its 210 CPU-second limit during curve construction, before checker (229.925 wall s, 13,220 KiB peak, 11 more polynomials generated) |

The first 1,536-bit number was a documented failure chosen in advance. The controls were the preceding probable primes of 2^1536 − 1000000 and 2^1536 − 2000000 (GMP); the returned certificates verified both. These are three selected cases, not an estimate of success rates across 1,536-bit primes. In the failure case |D|=11048, 12323 and 11747 alone needed new polynomials. The prototype binary grew 133,840 bytes, and the three coefficient files added 10,389 bytes as decimal text. The parent and generator had separate peak RSS measurements of 8.88 and 9.25 MiB; simultaneous combined RSS was not recorded. A warm repeat of the successful case cost 12.120 CPU s. The small table and the larger smoothness cutoff both returned unknown (1.075 and 0.606 CPU s).

With Debian PARI/GP 2.19.1, GMP 6.3.0, one thread, seed 20261207, 128 MiB GP stack configuration, primecert and primecertisvalid cost 10.339 + 0.773 CPU s on 2^1536 − 3453 and 83.172 + 4.565 CPU s on 2^3072 − 47; both returned true. Peak RSS was 87.3 and 97.9 MiB respectively (one GP subprocess per case). No byte compatibility claim between systems.

Recommendation: retain the existing table as the initial attempt and offer the extension on exhaustion. The extra table supplied a proof previously unavailable but increased CPU time on the two successful controls. A probability or broad speed claim needs a predeclared larger corpus. Batch remainder trees/parallel discrimination are separate, untested algorithmic changes in this experiment. The Python subprocess and disk cache are research instrumentation, not a proposal to execute Python in the production library.

### Cofactor-only factor stripping

Strip powers of 2, compute the small odd prime support once as a gcd against the prime product, divide it out, repeat gcd against that support until no factor remains. This avoids constructing the factor list discarded by ECPP. All 76 actual curve orders drawn from the first-level 1536 failure matched existing cofactor results. Five interleaved CPU samples, 608 removals each, CPU pinned, medians 0.412 s original vs 0.474 s alternative. A short unpinned one-pass benchmark reversed the ranking. Full 1536-bit holdout at offset 1001775: 8.995 vs 9.028 CPU s, same certificate size and chain. No convincing end-to-end speed advantage.
