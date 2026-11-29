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

These run with `ctest` in about 80 seconds in an optimized build, one test at a time. Most of that
time is the test of the large-number vectors, which proves hundreds of primes of
up to 607 bits. The [usage page](usage.md) has the build commands.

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
| `test-c-interface` | Every C function and status, compiled as C, including the functions for large numbers |
| Smoke tests | Short runs of the benchmark program and of the verification tool |

The continuous integration workflow runs the tests on every pull request in
these configurations.

- GCC and Clang on Ubuntu, the Microsoft compiler on Windows, and Apple Clang
  on macOS, with compiler warnings treated as errors.
- GCC and Clang with the address and undefined-behavior sanitizers.
- GCC with the portable 128-bit multiplication.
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
It takes about 3 minutes and uses all processor cores. The `counts` check uses up
to 1.6 GB of memory, because each range near 2^64 needs about 400 MB. The table shows the results with GCC 13 on a 4-core cloud computer.

| Check | Sub-command | Result | Time |
|---|---|---|---|
| Fixed-base test against the sieve, for every integer below 4,759,123,141 | `exhaustive` | No mismatch. The range covers every input that uses the three-base path. | 51 seconds |
| The same below 2^32 | `exhaustive --limit 4294967296` | No mismatch. 203,280,221 primes, which matches the published count. | 33 seconds |
| Bounded-base test against the sieve, for every integer below 100,000,000 | `bounded` | No mismatch. 5,761,455 primes, which matches the published count. | 7 seconds |
| Fixed-base test against bounded-base test, on 20,000,000 pseudo-random inputs of 21 to 64 bits | `random` | No mismatch. Both tests found 761,860 primes. | 3 seconds |
| Gap of 1,550 after 18,361,375,334,787,046,697, and a walk down the 100,000 largest 64-bit primes | `gaps` | No problem found. | 1 second |
| Large-number functions against the 64-bit functions, on 2,002,048 values below 2^64 | `big-small` | No mismatch. | 3 seconds |
| Composite answers for 2,000 pseudo-random large numbers of 65 to 256 bits, against independent arithmetic | `big-random` | No mismatch. All 1,955 composite answers were confirmed by a factor or a failed Miller-Rabin test. The 45 prime answers pass bases 2, 3, and 5, which checks them only in part. | 0.3 seconds |
| Every Mersenne number 2^p - 1 with a prime p up to 1,279, against an independent Lucas-Lehmer test | `mersenne` | No mismatch. All 15 Mersenne primes in that range were found. | 75 seconds |
| Prime counts up to 10^k for k from 0 to 14 and the 10^k-th prime for k from 0 to 12, against published values, and 100 ranges of 100,000 numbers spread over the 64-bit range against `is_prime` | `counts` | No problem found. The ranges held 468,476 primes. | 34 seconds |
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

The table shows nanoseconds (ns) per call for 64-bit numbers, measured with
version 0.1 on one core of a shared cloud computer with an Intel Xeon processor. The textbook column is a
plain implementation of the same seven-base test, which is part of the
benchmark program. Your numbers will differ.

| Operation | GCC 13 | Clang 18 | Textbook test, Clang 18 |
|---|---|---|---|
| Is prime, built-in table, inputs below 10^6 | 1.7 ns | 1.6 ns | |
| Is prime, random inputs below 2^32 | 30 ns | 28 ns | 102 ns |
| Is prime, primes below 2^32 above the table | 302 ns | 298 ns | 1,533 ns |
| Is prime, random odd 64-bit inputs | 91 ns | 85 ns | 268 ns |
| Is prime, random 64-bit inputs | 49 ns | 45 ns | 134 ns |
| Is prime, 64-bit primes spread over the range | 782 ns | 765 ns | 3,170 ns |
| Is prime, primes just below 2^64 | 852 ns | 822 ns | 3,631 ns |
| Is prime in strict mode, primes just below 2^64 | 39,340 ns | 38,857 ns | |
| Next prime, built-in table, inputs below 10^6 | 15 ns | 7 ns | |
| Next prime, random inputs below 2^32 | 570 ns | 525 ns | |
| Next prime, random 64-bit inputs | 1,428 ns | 1,279 ns | |
| Previous prime, random 64-bit inputs | 1,475 ns | 1,286 ns | |
| Next prime in strict mode, random 64-bit inputs | 38,225 ns | 42,377 ns | |

The large-number section of the benchmark, measured with version 0.2 on the
same computer:

| Operation | Bits | GCC 13 | Clang 18 |
|---|---|---|---|
| Is prime, composite input | 128 | 0.78 microseconds | 0.82 microseconds |
| Is prime, composite input | 256 | 2.8 microseconds | 2.9 microseconds |
| Is prime, composite input | 512 | 8.3 microseconds | 9.2 microseconds |
| Is prime, composite input | 1,024 | 66 microseconds | 78 microseconds |
| Is prime, prime input | 128 | 5.3 ms | 5.3 ms |
| Is prime, prime input | 256 | 77 ms | 76 ms |
| Is prime, prime input | 512 | 1.37 s | 1.30 s |
| Next prime | 128 | 5.4 ms | 5.7 ms |
| Next prime | 256 | 74 ms | 72 ms |
| Next prime | 512 | 1.31 s | 1.22 s |
| Previous prime | 512 | 1.31 s | 1.23 s |
| Is prime, 2^521 - 1 | 521 | 1.36 s | 1.31 s |
| Is prime, 2^607 - 1 | 607 | 2.44 s | 2.39 s |

The benchmark leaves out primes of 768 and 1,024 bits, because one proof takes
8 and 29 seconds. The [usage page](usage.md) lists those times.

With a larger prime table whose limit is 2^32, measured with GCC 13:

| Measurement | Result |
|---|---|
| Time to build the table | 1.16 seconds |
| Memory used | 143 MB |
| Is prime, random inputs below 2^32 | 9 ns, against 30 ns without the larger table |
| Next prime, random inputs below 2^32 | 20 ns, against 570 ns without the larger table |

- Table lookup times are averages over a batch. A single lookup in a large
  table that is not in the processor cache is slower.
- Strict mode is about 45 times slower than standard mode for a prime near
  2^64.
- The library has not been compared with other prime libraries.

### Checks not done

- No formal verification of the C++ code. That is work area 2 in the
  [roadmap](roadmap.md).
- No test of a table at the maximum limit of 2^40, which needs about 36.7 GB of
  memory.
- No test that forces the out-of-memory and internal-error paths.
- No build for a 32-bit or big-endian computer.
- No proof of large primes by a method other than the bounded-base test inside
  the C++ tests. The test vectors for large numbers carry independent proofs,
  and the Mersenne checks use a Lucas-Lehmer test, but random large primes are
  checked by the same method that produced them.
- No large-number test above 1,279 bits, because a single proof takes minutes.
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
