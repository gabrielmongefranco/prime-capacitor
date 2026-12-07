<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Datasets

[Back to project README](../README.md)

These CSV files hold exact prime numbers and expected results. Two cover every
integer from 0 through 100,000, and three more hold the test vectors that every
language version of the library must pass: one for inputs below 2^64, one for
large numbers, and one for the primality proofs. The folder `data/certificates`
holds primality certificates. Use these files to test primality,
neighboring-prime searches, and certificate checkers.

### Files

- [primes-small.csv](../data/primes-small.csv): 9,592 primes in ascending order,
  with one column named `prime`.
- [prime-tests-small.csv](../data/prime-tests-small.csv): 100,001 rows, one per
  integer, with the following columns:
  - `value`: the integer being tested.
  - `isprime`: 1 if the integer is prime, 0 otherwise.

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

### Test vectors for large numbers

[test-vectors-big.csv](../data/test-vectors-big.csv) has 423 rows with the same
five columns as `test-vectors.csv`. The values run from 2^64 - 64 to 2^607 - 1,
so `previous-prime` is never blank and `next-prime` always fits within 4,096
bits.

| Category | Rows | Contents |
|---|---|---|
| `boundary-64-bit` | 129 | Every integer from 2^64 - 64 through 2^64 + 64 |
| `powers-of-two` | 74 | Values next to powers of 2 from 2^65 to 2^512, and the nearest prime on each side |
| `mersenne` | 8 | Numbers of the form 2^p - 1, such as the primes 2^521 - 1 and 2^607 - 1 and the composite 2^67 - 1 |
| `constructed-prime` | 40 | Primes of 65 to 384 bits built together with a proof of primality |
| `semiprime` | 40 | Products of two proven primes, and squares of primes |
| `carmichael` | 10 | Carmichael numbers above 2^64 |
| `strong-pseudoprime` | 10 | Composite numbers that pass the Miller-Rabin test for many bases |
| `random` | 92 | Pseudo-random integers of 65 to 512 bits |
| `random-prime` | 20 | Pseudo-random primes of 65 to 512 bits |

The `strong-pseudoprime` rows are numbers that make weaker primality tests give
the wrong answer. A test that tries only the first few prime bases calls them
prime.

- 318,665,857,834,031,151,167,461 passes every prime base from 2 to 37.
- 3,317,044,064,679,887,385,961,981 passes every prime base from 2 to 41.
- Three numbers of 186, 261, and 331 bits, built by the script, pass every prime
  base from 2 up to 37, 53, and 73.

The script [generate-big-test-vectors.py](../tools/generate-big-test-vectors.py)
writes the file. Like the script for 64-bit values, it uses only the Python
standard library and shares no code with the C++ library. Each prime is proven
with the bounded-base test and also checked with a strong Lucas test, which is a
different method. The constructed primes, the Mersenne primes, and the factors of
the composite rows also carry a second proof, such as a Lucas-Lehmer test. Each
composite value, and each number skipped by a search, is proven composite by a
small factor or by a failed Miller-Rabin test. To confirm that the file matches
what the script produces, run:

```sh
python3 tools/generate-big-test-vectors.py --check data/test-vectors-big.csv
```

The run takes about 5 minutes.

### Proof test vectors

[test-vectors-proofs.csv](../data/test-vectors-proofs.csv) has 15 rows of
numbers of 256 to 2,048 bits for the APR-CL and ECPP proofs. It has three
columns, `value`, `isprime` and `category`, and no neighboring primes, so no
row needs a proof of another prime. Each row's category says how its answer
is known.

| Category | Rows | Contents |
|---|---|---|
| `constructed-prime-large` | 5 | Primes of 1,024, 1,280, 1,536, 1,792 and 2,048 bits, each built together with a Pocklington certificate that the script checks |
| `strong-pseudoprime-large` | 8 | Numbers p * (2p - 1) of 256, 512, 768, 1,024, 1,280, 1,536, 1,792 and 2,048 bits that pass the strong test to base 2. They are composite by construction, and they reach the proofs because they pass base 2. The benchmark uses the rows of 256 to 2,048 bits as its composite inputs. |
| `composite-large` | 2 | Products of two constructed primes, of 1,024 and 2,047 bits |

The same script writes this file with `--proof-vectors`. It never runs its
bounded-base test on these rows, because a 2,048-bit prime would take hours
in Python. The long tier of `test-primality-proof` checks every row in C++:
it proves every prime row with APR-CL, and with ECPP at 1,024 to 1,536 bits
and at 2,048 bits; it confirms every composite row with a failed strong test
to a base other than 2; and it compares the rows of up to 1,024 bits with the
bounded-base test. To confirm that the file matches what the script produces,
run:

```sh
python3 tools/generate-big-test-vectors.py --proof-vectors --check data/test-vectors-proofs.csv
```

The run takes about 2 minutes.

### Certificates

[data/certificates](../data/certificates) holds primality certificates in the
[format of version 1](certificate-format.md): a synthetic example, a forged
certificate for a composite number that the checker must reject, certificates
written by `tools/generate-test-certificates.py` for numbers of 65 to 256 bits,
and certificates that `prove_prime_ecpp` wrote for the largest primes below
2^256, 2^512 and 2^1024. The tests check every one of them on every build:
the checker must accept all of them except the forged one, which it must
reject. The prover writes the 256-bit certificate again on
every build, and the 512-bit and 1,024-bit ones in the long tier. To confirm
that the generated ones match what the script produces, run:

```sh
python3 tools/generate-test-certificates.py --check data/certificates
```

Each certificate carries its license as comment lines after the number line.

All five datasets and the certificates are licensed under the
[GNU Free Documentation License v1.3 or later](https://www.gnu.org/licenses/fdl-1.3.html).

### Conclusion

You now know what each dataset holds, how its rows are organized, and how to
confirm each file against the script that writes it. To call the library on these
inputs, read the [usage page](usage.md). For the checks that run them, read the
[verification page](verification.md).

### Additional resources

- [Usage of the C++ library](usage.md)
- [Verification and benchmarks](verification.md)
- [Primality certificate format](certificate-format.md)
- [Documentation index](README.md)
- [GNU Free Documentation License v1.3 or later](https://www.gnu.org/licenses/fdl-1.3.html)

[Back to project README](../README.md)
