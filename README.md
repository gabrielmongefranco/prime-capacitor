<!--
This file is part of Prime Capacitor
README.md
Author(s): Gabriel Mongefranco
Created: 2026-01-01
Last Modified: 2026-11-28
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

-->
> <sub>Copyright © 2026 Gabriel Mongefranco. Based on [@DepressionCenter/EFDC-Repo-Template](https://github.com/DepressionCenter/EFDC-Repo-Template) (GPLv3/FDL).</sub>


# Prime Capacitor

## Description

Prime Capacitor explores fast, exact primality testing, searches for neighboring primes,
and compact storage of prime numbers.

The first goal is a library that gives exact answers to three questions about an integer:
whether it is prime, what the previous prime is, and what the next prime is. It uses a
prime table for small numbers and deterministic primality tests for larger ones.

Planned work, in four areas:

+ Exact library: test whether an integer is prime, and find the previous or next prime.
+ Verified library: tie the primality test to a machine-checked proof.
+ Prime database: exact prime counts, and compressed prime indexes compared for storage size and search speed.
+ Research: study whether the next prime can be found in provably fast time.


## Quick Start Guide

Version 0.2 is a C++17 library with a C interface. It answers the three questions for
unsigned 64-bit integers and for larger numbers of up to 4,096 bits, and it has no
dependencies. You need a C++17 compiler and CMake 3.16 or later.

Build the library and run its tests:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Call it from C++:

```cpp
#include <prime-capacitor/prime-capacitor.hpp>

bool answer = prime_capacitor::is_prime(97);        // true
auto next = prime_capacitor::next_prime(7);         // 11
auto previous = prime_capacitor::previous_prime(7); // 5

auto large = prime_capacitor::BigInteger::from_decimal("340282366920938463463374607431768211456");
auto next_large = prime_capacitor::next_prime(large);  // 2^128 + 51
```



## Benchmarks

Times per call on one core of a shared cloud computer with an Intel Xeon processor,
built with GCC 13. Your numbers will differ. To measure your own computer, build the
library and run `build/bin/prime-capacitor-benchmark`. The
[verification and benchmarks page](./docs/verification.md) has more rows, Clang
results, and the checks behind every answer.

### Finding primes

Every answer is exact. "Prime input" means the time to prove that a number is prime.

| Operation | 64 bits | 128 bits | 256 bits | 512 bits | 1,024 bits |
|---|---:|---:|---:|---:|---:|
| Is prime, composite input | 49 ns | 0.78 µs | 2.8 µs | 8.3 µs | 66 µs |
| Is prime, prime input | 0.85 µs | 5.3 ms | 77 ms | 1.4 s | 29 s ¹ |
| Next prime | 1.4 µs | 5.4 ms | 74 ms | 1.3 s | 29 s ¹ |
| Previous prime | 1.5 µs | 5.4 ms | 74 ms | 1.3 s | not measured |

¹ Measured once with a separate timing program, because the benchmark leaves out
1,024-bit primes.

```mermaid
xychart-beta
    title "Seconds to prove that a number is prime"
    x-axis "Size of the number in bits" [256, 384, 512, 768, 1024]
    y-axis "Seconds" 0 --> 30
    bar [0.077, 0.39, 1.4, 8.2, 29]
```

The chart shows the same times as the table and the [usage page](./docs/usage.md):
0.077 seconds at 256 bits, 0.39 at 384, 1.4 at 512, 8.2 at 768, and 29 at 1,024.
Rejecting a composite number stays under a tenth of a millisecond at every size,
so almost all the time is spent proving primes. Doubling the size of a prime makes
the proof take about 20 times as long.

### Public key encryption

RSA keys are built from two secret primes, each half the size of the key. The
table shows how long this library takes to prove one such prime, and leaves room
for the factoring functions that issue
[#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8) will add.

| RSA key size | Size of each prime | Prove one prime | Find the next prime | Factor the key |
|---|---:|---:|---:|---|
| 1,024 bits | 512 bits | 1.4 s | 1.3 s | Not available |
| 2,048 bits | 1,024 bits | 29 s | 29 s | Not available |
| 3,072 bits | 1,536 bits | not measured ² | not measured ² | Not available |
| 4,096 bits | 2,048 bits | not measured ² | not measured ² | Not available |

² The library accepts numbers of up to 4,096 bits, but `from_decimal` stops at
1,024 bits unless the caller raises the limit. From the measured sizes, a proof
would take an estimated 3 minutes at 1,536 bits and 10 minutes at 2,048 bits.

- The library proves that a number is prime. It does not factor numbers, so it
  does not make RSA keys easier to break.
- Issue #8 plans factoring for 64-bit numbers only, far below the size of any RSA
  key. Its notes found no factoring shortcut for a 2,048-bit RSA key.
- The code does not run in constant time. Do not use it on secret values, such as
  the primes of a real key.

### Factoring

These rows are placeholders for the functions planned in issue
[#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8). They will be
filled in with measured times when the functions exist.

| Operation | 32 bits | 64 bits | Notes |
|---|---:|---:|---|
| Factor one number, random input | not measured yet | not measured yet | Planned as `factor_u64` |
| Factor one number, product of two primes of equal size | not measured yet | not measured yet | The hardest case for most methods |
| Factor every number from 1 to 1,048,589 | not measured yet | not applicable | Planned as `factor_range` |

## Documentation

+ See the [documentation index](./docs/README.md) for all pages: [usage](./docs/usage.md),
  [architecture](./docs/architecture.md), [verification and benchmarks](./docs/verification.md),
  the [roadmap](./docs/roadmap.md), and the [plan for the exact library](./docs/exact-library-plan.md).




## Additional Resources

+ [primesieve](https://github.com/kimwalisch/primesieve): a reference project for generating primes.
+ [primecount](https://github.com/kimwalisch/primecount): a reference project for exact prime counting.
+ [Lean verification of the Riemann Hypothesis](https://leanprover-community.github.io/blog/posts/riemann-hypothesis/):
  the statement certifying the 2026 formal proof that parts of this project rely on.



## About the Author

Prime Capacitor is built by [Gabriel Mongefranco](https://gabriel.mongefranco.com), a database and
software architect who has spent two decades building data platforms in healthcare and
research — enterprise data warehouses, BI systems, knowledge bases, and the first architecture for mobile and
wearable research data at a large research university.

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
