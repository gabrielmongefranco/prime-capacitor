<!--
This file is part of Prime Capacitor
README.md
Author(s): Gabriel Mongefranco
Created: 2026-01-01
Last Modified: 2026-12-06
Summary: Provides an overview of the project, in Markdown format.
Notes: See README file for documentation and full license information.
       Based on https://github.com/DepressionCenter/EFDC-Repo-Template (GPLv3/FDL).

Copyright © 2026 Gabriel Mongefranco

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or (at your option) any later version.
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.
You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>.

Copyright © 2026 Gabriel Mongefranco. Based on @DepressionCenter/EFDC-Repo-Template (GPLv3/FDL).
-->


# Prime Capacitor

## Description

Prime Capacitor answers questions about prime numbers, and every answer is exact. It never
reports a "probably prime" guess.

The first goal is a library that answers three questions about an integer: whether it is
prime, what the previous prime is, and what the next prime is. It uses a stored table of
small primes for small inputs and proof-based tests for large ones.

What you can do with it:

+ **Prove a large number prime instead of guessing.** The library proves a 1,024-bit prime in
  1.3 seconds and a 2,048-bit prime in 17 seconds, and it never reports a "probably prime"
  result.
+ **Build a prime of the size you need, with its proof.** `construct_prime` returns a prime of
  an exact bit length together with a certificate that checks in milliseconds: 2,048 bits in
  0.16 seconds with a 2.7 KB certificate. These primes are public values, not secret keys.
+ **Share a proof that a large number is prime.** The library writes a certificate. The bundled
  tool checks it using the library's arithmetic. A 2,048-bit certificate is 154 KB and checks in
  3.6 seconds. You can also write a checker with its own arithmetic using the
  [certificate format](./docs/certificate-format.md).
+ **Use fast arithmetic and several threads.** On the benchmark computer, AVX-512 IFMA made
  the bounded-base test 5 to 6.4 times as fast for primes of 128 to 2,048 bits. With APR-CL,
  four threads cut the proof time for a 2,048-bit prime from 17.2 to 4.5 seconds. The answer
  stays the same across thread counts.
+ **Count primes exactly, far past any stored list.** `count_primes(100'000'000'000'000)` returns
  3,204,941,750,802 in 22 seconds, and `nth_prime(1'000'000'000'000)` answers in 7.1 seconds, without
  sieving every prime below the input.
+ **Prove the special forms quickly.** The Mersenne number 2^86243 - 1, which is 86,243 bits
  long, is proven prime in 34 seconds.
+ **Work far above the primality limit.** Arithmetic, greatest common divisors, modular powers,
  and bounded factoring run on numbers of up to 2,097,152 bits, and the elliptic curve method
  with a second stage looks for factors that trial division cannot reach.
+ **Check a batch of public keys for known weaknesses.** The audit tool reads public moduli and
  reports shared primes, close primes, small factors, and the ROCA fingerprint.

The times above come from one core of a cloud computer, except where threads are named. The
[benchmarks page](./docs/benchmarks.md) lists the machine and every measurement. The library
needs no third-party dependencies and ships a C interface alongside the C++ one.

The project has four planned areas:

+ Exact library: test whether an integer is prime, and find the previous or next prime.
+ Verified library: tie the primality test to a machine-checked proof.
+ Prime database: exact prime counts, and compact prime indexes compared for size and speed.
+ Research: study whether the next prime can be found in provably fast time.


## Quick Start Guide

The exact library is written in C++17 and comes with a C interface. It answers the three
questions for unsigned 64-bit integers and for larger numbers up to 131,072 bits. It also
counts primes, finds the n-th prime, factors 64-bit numbers, and does arithmetic on and finds
small factors of numbers up to 2,097,152 bits. For large primes it can write a primality
certificate that the bundled checker verifies using the library's arithmetic. The library has no
dependencies. Take a ready-made package if your system has one, or build it from source
with a C++17 compiler and CMake 3.16 or later.

### Use a ready-made package

Packages for Linux, macOS and Windows, on Intel and on ARM, are on the
[releases page](https://github.com/gabrielmongefranco/prime-capacitor/releases). Each
archive holds the library, the public headers, a CMake package file, a pkg-config file and
two command-line programs. Pick the archive for your system, check it, and unpack it:

```sh
sha256sum --check prime-capacitor-0.5.0-linux-x86_64-static.tar.gz.sha256
tar -xzf prime-capacitor-0.5.0-linux-x86_64-static.tar.gz
```

Point your build at the folder it creates:

```sh
cmake -S . -B build \
    -DCMAKE_PREFIX_PATH="$PWD/prime-capacitor-0.5.0-linux-x86_64-static"
```

Then link it in two lines:

```cmake
find_package(PrimeCapacitor 0.5 REQUIRED)
target_link_libraries(your-program PRIVATE PrimeCapacitor::prime-capacitor)
```

The [install guide](./docs/how-to/install-a-prebuilt-package.md) covers pkg-config, plain
compiler flags, and the notes for each system. The
[packaging page](./docs/packaging.md) lists which systems have a package and what is inside
one.

### Build it from source

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
cmake -E chdir build ctest -C Release --output-on-failure
```

### Call it from your own code

From C++:

```cpp
#include <prime-capacitor/prime-capacitor.hpp>

bool answer = prime_capacitor::is_prime(97);        // true
auto next = prime_capacitor::next_prime(7);         // optional, holds 11
auto previous = prime_capacitor::previous_prime(7); // optional, holds 5

auto large = prime_capacitor::BigInteger::from_decimal("340282366920938463463374607431768211456");
auto next_large = prime_capacitor::next_prime(large);  // 2^128 + 51
```

See the [usage page](./docs/usage.md) for factoring, the modular tools, the number families,
and the primality proofs.


## Benchmarks

```mermaid
xychart-beta
    title "Seconds to prove that a number is prime in standard mode"
    x-axis "Size of the number in bits" [256, 384, 512, 768, 1024]
    y-axis "Seconds" 0 --> 1.5
    bar [0.0058, 0.035, 0.098, 0.42, 1.3]
```

Proving that a number is prime takes 0.0058 seconds at 256 bits, 0.035 at 384, 0.098
at 512, 0.42 at 768, and 1.3 at 1,024. The times are for one core of a cloud computer whose
processor has the AVX-512 IFMA (integer fused multiply-add) instructions. Up to 512 bits the
library uses the bounded-base test, the strong test to every prime base up to a bound that
grows with the size of the number, which takes 5 to 6 times as long without those
instructions. From 768 bits it uses APR-CL, the test of Adleman, Pomerance and Rumely in the
form of Cohen and Lenstra, whose time does not depend on those instructions. Rejecting a
composite number takes under a tenth of a millisecond at every size in the chart, and a
64-bit number takes about a microsecond. See the [benchmarks page](./docs/benchmarks.md) for
every table, including factoring.

## Documentation

+ Start at the [documentation index](./docs/README.md). The main pages are
  [usage](./docs/usage.md), [architecture](./docs/architecture.md),
  [benchmarks](./docs/benchmarks.md), [verification and benchmarks](./docs/verification.md),
  the [roadmap](./docs/roadmap.md), the [exact library design](./docs/exact-library.md),
  [factoring, modular tools, and proofs](./docs/factoring-and-proofs.md),
  [research on factoring](./docs/research-factoring.md),
  [prebuilt packages](./docs/packaging.md),
  [installing a prebuilt package](./docs/how-to/install-a-prebuilt-package.md),
  [auditing public keys](./docs/how-to/audit-public-keys.md), the
  [primality certificate format](./docs/certificate-format.md), and
  [checking a primality certificate](./docs/how-to/check-a-certificate.md).




## Additional Resources

+ [primesieve](https://github.com/kimwalisch/primesieve): a reference project for generating primes.
+ [primecount](https://github.com/kimwalisch/primecount): a reference project for exact prime counting.
+ [Lean verification of the Riemann Hypothesis](https://leanprover-community.github.io/blog/posts/riemann-hypothesis/):
  the statement certifying the 2026 formal proof that parts of this project rely on.



## About the Author

Prime Capacitor is built by [Gabriel Mongefranco](https://gabriel.mongefranco.com), a database and
software architect who has spent two decades building data platforms in healthcare and
research. That work includes enterprise data warehouses, BI systems, knowledge bases, and the first
architecture for mobile and wearable research data at a large research university.

Learn more at: [Gabriel Mongefranco's website](https://gabriel.mongefranco.com).


## Contact

Questions, bug reports, enhancement ideas and requests are welcome as GitHub issues. Feel
free to send pull requests as well!


## Credits

### Authors:

+ [Gabriel Mongefranco](https://gabriel.mongefranco.com) [(@gabrielmongefranco)](https://github.com/gabrielmongefranco)

### Contributors:

See the [contributor history](https://github.com/gabrielmongefranco/prime-capacitor/graphs/contributors).



### This work is based in part on the following projects, libraries and/or studies:

+ [Gabriel Mongefranco's repository template](https://github.com/gabrielmongefranco/repo-template),
  based on [EFDC-Repo-Template](https://github.com/DepressionCenter/EFDC-Repo-Template),
  provides the repository structure, documentation templates, and project instructions.
  Software is licensed under GNU GPL v3.0 or later; documentation is licensed under GNU FDL v1.3 or later.
+ The C++ library uses no third-party libraries. It needs only the C++17 standard library and,
  when threads are turned on, the thread library of the operating system.
+ The fuzz target in `fuzz/` uses [libFuzzer](https://llvm.org/docs/LibFuzzer.html) from the
  LLVM project, which ships with Clang. The workflows use three GitHub Actions:
  [actions/checkout](https://github.com/actions/checkout),
  [actions/upload-artifact](https://github.com/actions/upload-artifact) and
  [actions/download-artifact](https://github.com/actions/download-artifact). The packages for
  ARM are cross-compiled with the GNU toolchain and checked under the
  [QEMU](https://www.qemu.org/) emulator.
+ [The On-Line Encyclopedia of Integer Sequences (OEIS)](https://oeis.org) provides the published
  values that the tests check against: Mersenne prime exponents
  ([A000043](https://oeis.org/A000043)), exponents m for which 3 * 2^m + 1 is prime
  ([A002253](https://oeis.org/A002253)), prime counts ([A006880](https://oeis.org/A006880)),
  and the 10^k-th primes ([A006988](https://oeis.org/A006988)).
+ The list of base-2 Fermat pseudoprimes below 2^64, computed by Jan Feitsma and arranged by
  William Galway, is the evidence that the fixed-base test is exact below 2^64. The verification
  tool reads it in its optional pseudoprime check, and the test vector script relies on it.
+ The fixed-base test uses the seven Miller-Rabin bases that Jim Sinclair found in 2011, and,
  below 4,759,123,141, the bases 2, 7, and 61 with the limit from Gerhard Jaeschke's 1993 paper
  "On strong pseudoprimes to several bases". The
  [site that records the best known Miller-Rabin base sets](https://miller-rabin.appspot.com/)
  lists both.
+ The 64-bit searches use the largest gap between primes below 2^64, 1,550, as a safety limit.
  It comes from an exhaustive search by others, which the
  [paper on searching for large prime gaps](https://www.arxiv.org/pdf/2012.03771) summarizes.
+ The prime counts use the counting method that Lucy Hedgehog described in 2013, and the
  n-th prime uses Lowell Schoenfeld's 1976 limit on the error of the estimate li(x).
+ [Explicit bounds for primality testing and related problems](https://doi.org/10.1090/S0025-5718-1990-1023756-8)
  by Eric Bach, and [Conditional bounds for the least quadratic non-residue and related problems](https://arxiv.org/abs/1309.3595)
  by Youness Lamzouri, Xiannan Li, and Kannan Soundararajan, give the limits on the bases
  that the bounded-base test tries.



## License
### Copyright Notice
Copyright © 2026 Gabriel Mongefranco


### Software and Library License Notice
Prime Capacitor is dual-licensed. The software and library are available under the GNU General Public License version 3 or later, or under a separate commercial license.

For commercial licensing inquiries, please [contact the author](https://gabriel.mongefranco.com/contact/).

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License along with this program. If not, see <https://www.gnu.org/licenses/gpl-3.0-standalone.html>.


### Documentation License Notice
Permission is granted to copy, distribute and/or modify this document 
under the terms of the GNU Free Documentation License, Version 1.3 
or any later version published by the Free Software Foundation; 
with no Invariant Sections, no Front-Cover Texts, and no Back-Cover Texts. 
You should have received a copy of the license included in the section entitled "GNU 
Free Documentation License". If not, see <https://www.gnu.org/licenses/fdl-1.3-standalone.html>



## Citation
If you find this repository, code or paper useful for your research, please cite it.

### Citation Example:

>_Mongefranco, Gabriel (2026). Prime Capacitor. Software. https://github.com/gabrielmongefranco/prime-capacitor_


----

Copyright © 2026 Gabriel Mongefranco
