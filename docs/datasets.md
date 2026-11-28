<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Datasets

[Back to project README](../README.md)

These CSV files contain exact prime numbers and expected results. Two of them
cover every integer from 0 through 100,000. The third holds the test vectors:
chosen inputs up to 2^64 - 1 that every language version of the library must
pass. Use the files to test primality and neighboring-prime searches.

### Files

- [primes-small.csv](../data/primes-small.csv): 9,592 primes in ascending order,
  with one column named `prime`.
- [prime-tests-small.csv](../data/prime-tests-small.csv): 100,001 rows, one per
  integer, with the following columns:
  - `value`: the integer being tested.
  - `isprime`: 1 if the integer is prime, 0 otherwise.
  - `previous-prime-distance`: distance to the nearest strictly smaller prime.
    Blank if no previous prime exists.
  - `next-prime-distance`: distance to the nearest strictly larger prime,
    including primes beyond the dataset's upper limit.

### Test vectors

[test-vectors.csv](../data/test-vectors.csv) has 7,133 rows, one per input, with
the following columns:

- `value`: the integer being tested, from 0 through 2^64 - 1.
- `isprime`: 1 if the integer is prime, 0 otherwise.
- `previous-prime`: the largest prime below the value. Blank if no previous
  prime exists.
- `next-prime`: the smallest prime above the value. This is the true answer, so
  for the largest 64-bit prime and above it is 18,446,744,073,709,551,629, which
  does not fit in 64 bits. A 64-bit library must report "no result" for those
  59 rows.
- `category`: the reason the row is included.

Unlike the two small datasets, this file stores primes and not distances in
Prime Years.

| Category | Rows | Contents |
|---|---|---|
| `edge` | 2,280 | 0 through 300, and values next to powers of 2 and powers of 10 |
| `table-limit` | 275 | Values next to 1,048,590 and 4,759,123,141, where the library changes method |
| `largest-64-bit-primes` | 55 | The 20 largest primes below 2^64 and their neighbors |
| `maximal-gap` | 100 | Both ends and the middle of each record gap that starts below 10^8, and of the gap of 1,550 |
| `strong-pseudoprime-base-2` | 493 | Composite numbers that pass a Miller-Rabin test with base 2 |
| `carmichael` | 194 | Carmichael numbers, which pass the simpler Fermat test for every base |
| `prime-square` | 191 | Squares of primes |
| `semiprime` | 400 | Products of two primes |
| `mersenne-and-fermat` | 46 | Numbers of the forms 2^k - 1 and 2^(2^j) + 1 |
| `random-prime` | 880 | Pseudo-random primes of 21 to 64 bits |
| `random` | 2,219 | Pseudo-random integers of 1 to 64 bits |

A value that fits several categories is listed once, under the first one.

The script [generate-test-vectors.py](../tools/generate-test-vectors.py) writes
the file. It uses only the Python standard library and shares no code with the
C++ library. It checks its own results against a sieve below 10^8, a second
primality test, and a full primality proof for every large prime. To confirm
that the file in the repository matches what the script produces, run:

```sh
python3 tools/generate-test-vectors.py --check data/test-vectors.csv
```

The run takes about one minute.

### Prime Year

A Prime Year is a fictitious unit of distance equal to 31,557,600 units, the
number of seconds in a Julian year. Light travels one light-year in that time.

Each step between consecutive integers represents one Prime Year. The distance
columns store the integer gap multiplied by 31,557,600. For example, the distance
from 10 to the next prime, 11, is 31,557,600.

All three datasets are licensed under the
[GNU Free Documentation License v1.3 or later](https://www.gnu.org/licenses/fdl-1.3.html).

[Back to project README](../README.md)
