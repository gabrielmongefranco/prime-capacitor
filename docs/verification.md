<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Verification and benchmarks

[Back to project README](../README.md)

This page lists the checks that were run on the C++ library, the
commands that repeat them, and the measured speed. It also says what was not
checked. It is for reviewers and for anyone who wants to repeat the results.

### Limits of this evidence

Testing shows that the library gave the right answer on the inputs tested. It
is not a formal proof of the C++ code. The
[architecture page](architecture.md) states what the correctness of each method
rests on.

### Automated tests

These run with `ctest` in about 60 seconds in an optimized build with GCC 13.3
on a 4-core cloud computer, one test at a time, measured on 2026-11-29. Most of
that time is spent in `test-prime-count` and `test-big-vectors`, which take 17
and 14 seconds, and in `test-threads`, which takes 8 seconds. The [usage page](usage.md) has the build commands.

| Test | Coverage |
|---|---|
| `test-arithmetic` | The three multiplication paths, Montgomery arithmetic against a slow independent version, trial division constants, and the bitmap layout |
| `test-datasets` | Every integer from 0 through 100,000, against the [datasets](datasets.md) |
| `test-vectors` | All 7,133 test vectors below 2^64, in standard and strict mode, through C++ and C |
| `test-big-vectors` | The 423 test vectors for large numbers. Rows of up to 320 bits get every check; larger rows get is prime and a sample of searches. |
| `test-edge-values` | 0 through 3, values next to 2^32, 2^53, 2^63, and 2^64, the largest 64-bit prime, the gap of 1,550, and the end of the built-in table |
| `test-prime-table` | Tables with 12 different limits against a simple sieve, prime counts, and the errors for limits that are too large |
| `test-cross-check` | The fixed-base test, the bounded-base test, and the table against each other, and against a reference test written only for the tests |
| `test-mersenne` | Every Mersenne number 2^p - 1 for p up to 128, and for p of 257, 521, and 607, against a Lucas-Lehmer test written for the tests; the primes next to each power of two from 2^21 to 2^64 |
| `test-tricky-composites` | Composite numbers that fool weaker tests: numbers that pass every prime base up to 31, 37, or 41, Carmichael numbers, squares of primes, and products such as p(2p - 1). Each is proven composite by multiplying its factors back. |
| `test-prime-count` | Prime counts and the n-th prime against published values up to 10^13 and the 10^11-th prime, against an independent sieve, and against `is_prime` on every number near 2^32, 2^53, 2^63, and the top of the 64-bit range |
| `test-big-integer` | Reading and writing decimal text, arithmetic, and every kind of invalid input, including a ten-million-digit number that must be rejected quickly |
| `test-special-forms` | The tests for Mersenne numbers and Proth numbers against the published lists of such primes, an independent Lucas-Lehmer test written with slow reference arithmetic, and the bounded-base test. It includes Fermat numbers, perfect squares, base-2 Fermat pseudoprimes of Proth form below and above 2^64, a Proth number that a small prime base divides, and numbers of neither form. It also checks the arithmetic modulo a Mersenne number where it wraps around. |
| `test-threads` | The same answers for every thread count on primes, composite numbers, and strong pseudoprimes of 78 to 700 bits, through C++ and C, plus the checks of the thread count and searches near 2^512 with four threads. The bounded-base test also runs with only 4 to 12 bases at a time, so numbers of a few hundred bits reach the later chunks of bases and leave fewer groups of bases than threads. |
| `test-size-limits` | The largest number of 131,072 bits is read, written, and tested, one bit more is refused, `from_decimal` still refuses 1,025 bits by default, and the C buffer holds the largest number in decimal |
| `test-c-interface` | Every C function and status, compiled as C, including the functions for large numbers |
| Smoke tests | Short runs of the benchmark program and of the verification tool |

The continuous integration workflow runs the tests on every pull request in
these configurations.

- GCC and Clang on Ubuntu, the Microsoft compiler on Windows, and Apple Clang
  on macOS, with compiler warnings treated as errors.
- GCC and Clang with the address and undefined-behavior sanitizers.
- GCC with the portable 128-bit multiplication, which also leaves out the
  MULX, ADCX, and ADOX loop.
- Clang with ThreadSanitizer, which looks for data races between threads.
- GCC with `PRIME_CAPACITOR_NO_ADX`, so the portable large-number loops run
  on processors that have the ADX feature.
- GCC with `PRIME_CAPACITOR_ENABLE_THREADS=OFF`, a build without threads.
- A 60-second run of the fuzz target with Clang and sanitizers.
- A check that `data/test-vectors.csv` matches what its script produces.

As a check of the tests themselves, 27 defects were put into a scratch copy of
the library, one at a time: 13 in the 64-bit code and 14 in the large-number
code. Each one made at least one test fail.

### Full verification

The program `prime-capacitor-verify` runs the long checks. Build it with the
library, then run it from the repository folder:

```sh
build/bin/prime-capacitor-verify
```

That command runs every check except the pseudoprime list, which needs a file.
It uses all processor cores, and took 68 seconds on a 4-core cloud computer. The
`counts` check uses up to 1.6 GB of memory, because each range near 2^64 needs
about 400 MB. The table shows the results with GCC 13.3 on a 4-core cloud
computer with an Intel Xeon processor, measured on 2026-11-29. The pseudoprimes
row was not measured again on that date, because that check needs a separate
file.

| Check | Sub-command | Result | Time |
|---|---|---|---|
| Fixed-base test against the sieve, for every integer below 4,759,123,141 | `exhaustive` | No mismatch. The range covers every input that uses the three-base path. | 37 seconds |
| The same below 2^32 | `exhaustive --limit 4294967296` | No mismatch. 203,280,221 primes, which matches the published count. | 33 seconds |
| Bounded-base test against the sieve, for every integer below 100,000,000 | `bounded` | No mismatch. 5,761,455 primes, which matches the published count. | 4.3 seconds |
| Fixed-base test against bounded-base test, on 20,000,000 pseudo-random inputs of 21 to 64 bits | `random` | No mismatch. Both tests found 761,860 primes. | 2.0 seconds |
| Gap of 1,550 after 18,361,375,334,787,046,697, and a walk down the 100,000 largest 64-bit primes | `gaps` | No problem found. | 0.7 seconds |
| Large-number functions against the 64-bit functions, on 2,002,048 values below 2^64 | `big-small` | No mismatch. | 1.3 seconds |
| Composite answers for 2,000 pseudo-random large numbers of 65 to 256 bits, against independent arithmetic | `big-random` | No mismatch. All 1,955 composite answers were confirmed by a factor or a failed Miller-Rabin test. The 45 prime answers pass bases 2, 3, and 5, which checks them only in part. | 0.1 seconds |
| Every Mersenne number 2^p - 1 with a prime p up to 4,423, against an independent Lucas-Lehmer test | `mersenne` | No mismatch in 602 exponents. Both tests found the 20 Mersenne primes in that range, which matches the published list. Measured with the version 0.4 code. | 4.7 seconds |
| Every Proth number k * 2^m + 1 with an odd k below 256 and m up to 600, against an independent Proth test | `proth` | No mismatch in 76,031 numbers. Both found 1,454 primes, and the answers for k = 1 and k = 3 match the published lists. Every answer was proven. Measured with the version 0.4 code. | 0.6 seconds |
| Prime counts up to 10^k for k from 0 to 14 and the 10^k-th prime for k from 0 to 12, against published values, and 100 ranges of 100,000 numbers spread over the 64-bit range against `is_prime` | `counts` | No problem found. The ranges held 468,476 primes. | 18 seconds |
| Every base-2 pseudoprime below 2^64 | `pseudoprimes --file` | All 118,968,378 numbers are reported composite. 31,894,014 of them are strong pseudoprimes, which matches the published count. | 44 seconds |

#### Pseudoprime list check

The fixed-base test relies on the list of base-2 pseudoprimes below 2^64 by Jan
Feitsma and William Galway. To repeat the check against that list:

1. Download `psps-below-2-to-64.txt.bz2` from the
   [tables of pseudoprimes and related data](https://www.cecm.sfu.ca/Pseudoprimes).
   The file is 884 MB.
2. Uncompress it. The text file is 2.35 GB. Keep it outside the repository.
3. Run the check with the path of the text file. The path below is an example.

   ```sh
   build/bin/prime-capacitor-verify pseudoprimes --file /path/to/psps-below-2-to-64.txt
   ```

A composite number that the fixed-base test called prime would have to pass
base 2 first, so it would be in this list. The check shows that the test
rejects every number in the list. This holds as long as the list is complete,
which this project has not checked.

### Fuzzing

The fuzz target in `fuzz/` checks that the operations agree with each other on
inputs that the fuzzer chooses. It needs Clang with libFuzzer:

```sh
cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang \
      -DPRIME_CAPACITOR_BUILD_FUZZERS=ON -DPRIME_CAPACITOR_SANITIZERS=address,undefined
cmake --build build-fuzz --parallel
build-fuzz/bin/prime-capacitor-fuzz -max_total_time=60
```

The program `prime-capacitor-fuzz-standalone` runs the same checks on 200,000
fixed pseudo-random inputs and builds with any compiler.

### Benchmarks

Run the benchmark from the repository folder. Add `--table-limit 4294967296` to
include the rows for a larger prime table.

```sh
build/bin/prime-capacitor-benchmark
```

The table shows nanoseconds (ns) per call for 64-bit numbers, on one core of a
shared cloud computer with an Intel Xeon processor. The GCC 13 column was
measured with version 0.4 and GCC 13.3 on 2026-11-29. The two Clang 18 columns
were measured with version 0.1 and have not been measured again. The textbook
column is a plain implementation of the same seven-base test, which is part of
the benchmark program. Your numbers will differ.

| Operation | GCC 13 | Clang 18 | Textbook test, Clang 18 |
|---|---|---|---|
| Is prime, built-in table, inputs below 10^6 | 1.7 ns | 1.6 ns | |
| Is prime, random inputs below 2^32 | 30 ns | 28 ns | 102 ns |
| Is prime, primes below 2^32 above the table | 301 ns | 298 ns | 1,533 ns |
| Is prime, random odd 64-bit inputs | 91 ns | 85 ns | 268 ns |
| Is prime, random 64-bit inputs | 49 ns | 45 ns | 134 ns |
| Is prime, 64-bit primes spread over the range | 782 ns | 765 ns | 3,170 ns |
| Is prime, primes just below 2^64 | 852 ns | 822 ns | 3,631 ns |
| Is prime in strict mode, primes just below 2^64 | 21,302 ns | 38,857 ns | |
| Next prime, built-in table, inputs below 10^6 | 15 ns | 7 ns | |
| Next prime, random inputs below 2^32 | 570 ns | 525 ns | |
| Next prime, random 64-bit inputs | 1,428 ns | 1,279 ns | |
| Previous prime, random 64-bit inputs | 1,474 ns | 1,286 ns | |
| Next prime in strict mode, random 64-bit inputs | 21,400 ns | 42,377 ns | |

The large-number section of the benchmark on the same computer. The GCC 13
column was measured with version 0.4 and GCC 13.3 on 2026-11-29. The Clang 18
column was measured with version 0.2 and has not been measured again.

| Operation | Bits | GCC 13 | Clang 18 |
|---|---|---|---|
| Is prime, composite input | 128 | 0.74 microseconds | 0.82 microseconds |
| Is prime, composite input | 256 | 2.3 microseconds | 2.9 microseconds |
| Is prime, composite input | 512 | 5.8 microseconds | 9.2 microseconds |
| Is prime, composite input | 1,024 | 43 microseconds | 78 microseconds |
| Is prime, prime input | 128 | 3.4 ms | 5.3 ms |
| Is prime, prime input | 256 | 33 ms | 76 ms |
| Is prime, prime input | 512 | 0.495 s | 1.30 s |
| Next prime | 128 | 3.4 ms | 5.7 ms |
| Next prime | 256 | 34 ms | 72 ms |
| Next prime | 512 | 0.488 s | 1.22 s |
| Previous prime | 512 | 0.489 s | 1.23 s |
| Is prime, 2^521 - 1 | 521 | 33 microseconds | 1.31 s |
| Is prime, 2^607 - 1 | 607 | 39 microseconds | 2.39 s |

The Clang 18 column shows version 0.2, which used the bound `2 * ln(n)^2` and
proved every large prime with the bounded-base test. Version 0.4 uses the bound
`ln(n)^2`, which tries a little over half as many bases, and proves 2^521 - 1
and 2^607 - 1 with the Lucas-Lehmer test instead. That is why the GCC 13 column
is faster for primes. The benchmark also times 1,024-bit proofs, the same proofs
with several threads, and larger Mersenne and Proth primes. The
[benchmarks page](benchmarks.md) lists those times, and the
[usage page](usage.md) lists the times for 384 to 2,048 bits.

With a larger prime table whose limit is 2^32, measured with version 0.4 and
GCC 13.3 on 2026-11-29:

| Measurement | Result |
|---|---|
| Time to build the table | 1.11 seconds |
| Memory used | 143 MB |
| Is prime, random inputs below 2^32 | 6 ns, against 30 ns without the larger table |
| Next prime, random inputs below 2^32 | 19 ns, against 569 ns without the larger table |

- Table lookup times are averages over a batch. A single lookup in a large
  table that is not in the processor cache is slower.
- Strict mode was about 45 times slower than standard mode for a prime near
  2^64 in version 0.1, which tried up to 546 bases. Version 0.4 tries up to 297,
  and was about 25 times slower than standard mode on 2026-11-29.
- The library has not been compared with other prime libraries.

### Checks not done

- No formal verification of the C++ code. That is work area 2 in the
  [roadmap](roadmap.md).
- No test of a table at the maximum limit of 2^40, which needs about 36.7 GB of
  memory.
- No test that forces the out-of-memory and internal-error paths.
- No build for a 32-bit or big-endian computer.
- No independent proof of random large primes inside the C++ tests. The test
  vectors for large numbers carry independent proofs, and the Mersenne and
  Proth checks use their own Lucas-Lehmer and Proth tests, but random large
  primes are checked by the same method that produced them.
- No large prime above 4,423 bits is compared with an independent test by
  default. The `mersenne` check accepts exponents up to 19,937, which takes
  about 400 times as long, and `test-size-limits` tests a number of 131,072
  bits. The bounded-base test of a prime above about 4,096 bits takes hours, so
  no such prime has been proven with it.
- No independent review of the pseudoprime list or of the search for prime gaps
  below 2^64. The library relies on both as published.

### Conclusion

You can now repeat every check and measurement behind the library. To learn
what each answer rests on, read the [architecture page](architecture.md).

### Additional resources

- [Usage of the C++ library](usage.md)
- [Architecture of the C++ library](architecture.md)
- [Datasets](datasets.md)
- [Plan for the exact library](exact-library-plan.md)
- [Roadmap](roadmap.md)
- [Documentation index](README.md)
- [Tables of pseudoprimes and related data](https://www.cecm.sfu.ca/Pseudoprimes):
  the Feitsma and Galway list of base-2 pseudoprimes below 2^64.
- [libFuzzer documentation](https://llvm.org/docs/LibFuzzer.html)

[Back to project README](../README.md)
