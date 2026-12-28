<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Reproducing the factor research

[Back to project README](../../../README.md)

These files reproduce the public-library observations, count the prime pairs in the Williams experiment, and check the worked mathematical examples. Run the commands from the repository root on the research branch. The tested library revision is [b4341a6][source]. The research files use only the Python standard library. [Factor research report][report]

### Public-library results

The original run used a Linux Release build of the unchanged C++17 library. The branch containing these notes has the same library sources as the tested revision at the time of publication. A C++ compiler and CMake 3.16 or later are needed to build it. The commands below build the shared library in a new directory and run the public C interface probe on Linux.

```sh
cmake -S . -B build-factor-study -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON \
  -DPRIME_CAPACITOR_BUILD_TESTS=OFF -DPRIME_CAPACITOR_BUILD_BENCHMARKS=OFF \
  -DPRIME_CAPACITOR_BUILD_TOOLS=OFF
cmake --build build-factor-study --config Release --parallel 4 --target prime-capacitor
python3 docs/research-notes/factor-evidence/factor-baseline.py build-factor-study/libprime-capacitor.so
```

The probe now expects `3 * M9941` to come back as two prime parts. The library used to report the Mersenne part as unknown, and a library built before the factoring worker began using the exact tests for Mersenne and Proth parts still does; the probe fails against such a build. [Before and after the change][special]

The probe requires the two exact outputs of the current factorer and checks that all reported parts multiply to the input. It separately proves the Mersenne cofactor and verifies both factors recovered from the 121-bit fixture's square root of 1. CPU seconds, wall seconds and the library binary hash can differ across builds and systems. The saved transcript includes machine and compiler information, the three original proof timings and a separate rerun. [C interface probe][probe] · [Recorded baseline results][baseline]

### Williams endpoint census

Use Python 3.9 or later for the census. The script builds its own prime list, verifies all three groups and compares local hits with 256 direct GCD calculations on whole products. Its standard output is a UTF-8 table delimited by tabs. This command checks that the output matches the saved counts.

```sh
mkdir -p build-factor-study
python3 docs/research-notes/factor-evidence/williams-endpoints.py > build-factor-study/williams-replay.tsv
diff -u docs/research-notes/factor-evidence/williams-endpoints.tsv build-factor-study/williams-replay.tsv
```

The table has one row per named group. Every numeric field is an exact count and every row includes every unordered pair of distinct primes in that group. The groups overlap. Adding counts across rows would count some pairs twice.

| Column | Meaning |
| --- | --- |
| `cohort` | The subset of primes. The full interval is 100,000 to 1,000,000 with both ends excluded. The second group restricts each prime to 1 modulo 60. The third also requires each prime's successor to divide the stage-one exponent. |
| `prime_count` | Number of distinct primes in the group. |
| `pair_count` | Number of unordered pairs, equal to `prime_count × (prime_count − 1) / 2`. |
| `current_splits` | Pairs that give a proper endpoint GCD for at least one trace in 2/7, 6/5, 3. |
| `replacement_splits` | Pairs that give a proper endpoint GCD for at least one trace in 2/7, 6/5, 6. |
| `lost_splits` | Pairs split only by the current selection. |
| `gained_splits` | Pairs split only by the replacement. |

Check that the difference between replacement and current splits equals gained minus lost splits in each row. The exponent is the least common multiple of 1 through 100. Each pair with different local hit patterns splits at some final GCD. The count omits intermediate GCDs and measures no runtime. [Williams census script][census] · [Exact counts][counts] · [Data license][data-license]

### Worked mathematical examples

Run the independent integer arithmetic checks with Python 3.9 or later.

```sh
python3 docs/research-notes/factor-evidence/factor-identities.py
```

The program checks selected examples and finite ranges. General statements about all inputs require the arguments and hypotheses in the research pages. Timing the examples does not estimate the cost of factoring an unrelated large integer. [Mathematical checks][checks] · [Orders and power forms][orders] · [Analytic and geometric methods][geometry] · [Elliptic curve experiments][curves]

### How often two roots of minus one split a number

Run the count that decides issue 89 with Python 3.9 or later. It needs nothing but the
standard library and finishes in a few seconds.

```sh
python3 -I docs/research-notes/factor-evidence/two-roots-of-minus-one.py
```

It counts how often two primality-test bases give square roots of minus one that split
the number, under the rules the library's own tests follow: base 2 alone, then the odd
bases in groups the size of the arithmetic lanes, stopping after the group that holds a
failure. The populations are the strong pseudoprimes to base 2 below 500,000 and sixty
Chernick Carmichael numbers. [Two roots of minus one][two-roots] · [Open questions][open]

### What a curve rebuilds from nothing

Run the measurement that decides issue 90. It reads the library's internal headers, so
it is built against a build tree rather than an installed package, and it takes a few
minutes.

```sh
g++ -std=c++17 -O2 -I include -I src -o build/ecm-shared-setup \
    docs/research-notes/factor-evidence/ecm-shared-setup.cpp \
    build/libprime-capacitor.a -lpthread
```

```sh
build/ecm-shared-setup
```

It times the prime-power schedule of the first stage and the transform tables of the
polynomial second stage, both of which every curve builds again, and then times whole
curves so the two can be read as a fraction of one. [Shared setup][shared] · [Open
questions][open]

### Conclusion

The baseline compares two public interfaces on the same integers. The census can be checked byte for byte. The mathematical checks allow a reviewer to repeat the small examples independently of the C++ library.

### Additional resources

- [Factor research report][report] and [tested library revision][source].
- [Public C interface probe][probe], [recorded output][baseline] and [the special-form change, before and after][special].
- [Williams endpoint script][census], [saved counts][counts] and [tabular data license][data-license].
- [Mathematical checks][checks], [order arguments][orders], [curve experiments][curves] and [geometric methods][geometry].
- [The count for two roots of minus one][two-roots] and [what a curve rebuilds][shared].

[source]: https://github.com/gabrielmongefranco/prime-capacitor/tree/b4341a6b8fca82a14298eb451000bf624de26d46
[report]: ../prime-factor-research.md
[probe]: factor-baseline.py
[baseline]: factor-baseline.txt
[special]: factor-special-form.txt
[census]: williams-endpoints.py
[counts]: williams-endpoints.tsv
[data-license]: williams-endpoints.tsv.LICENSE.txt
[checks]: factor-identities.py
[orders]: ../factor-orders-and-power-forms.md
[curves]: ../factor-curve-experiments.md
[geometry]: ../factor-geometry.md
[two-roots]: two-roots-of-minus-one.py
[shared]: ecm-shared-setup.cpp
[open]: ../open-questions-factoring.md

[Back to project README](../../../README.md)
