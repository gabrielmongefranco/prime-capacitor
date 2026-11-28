<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Datasets

[Back to project README](../README.md)

These CSV files contain exact prime numbers and expected results for integers
from 0 through 100,000. Use them to test primality and neighboring-prime searches.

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

### Prime Year

A Prime Year is a fictitious unit of distance equal to 31,557,600 units, the
number of seconds in a Julian year. Light travels one light-year in that time.

Each step between consecutive integers represents one Prime Year. The distance
columns store the integer gap multiplied by 31,557,600. For example, the distance
from 10 to the next prime, 11, is 31,557,600.

Both datasets are licensed under the
[GNU Free Documentation License v1.3 or later](https://www.gnu.org/licenses/fdl-1.3.html).

[Back to project README](../README.md)
