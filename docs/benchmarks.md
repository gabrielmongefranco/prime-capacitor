<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Benchmarks

[Back to project README](../README.md)

This page gives the time the library takes to find and prove primes, by the size
of the number, and to count primes. It also relates those times to the prime sizes used by RSA keys,
and keeps room for the factoring functions planned in issue
[#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8). It is for
anyone who wants to know what the library costs before using it.

All times are per call. They were measured on 2026-11-29 on a shared cloud
computer with 4 cores and an Intel Xeon processor, built with GCC 13.3. Every
row uses one core, except the rows for several threads. Your numbers will differ. To measure your own
computer, build the library and run:

```sh
build/bin/prime-capacitor-benchmark
```

To build the project and run every benchmark in one step, with the computer's
details at the top of the report, run the benchmarks script. Add
`--storage-limit 1000000000` to include the storage measurement.

```sh
python3 tools/run-benchmarks.py --output benchmark-report.txt
```

The [verification and benchmarks page](verification.md) has more rows, Clang
results, and the checks behind every answer.

### Finding primes

Every answer is exact. "Prime input" means the time to prove that a number is prime.

| Operation | 64 bits | 128 bits | 256 bits | 512 bits | 1,024 bits |
|---|---:|---:|---:|---:|---:|
| Is prime, composite input | 49 ns | 0.74 µs | 2.3 µs | 5.8 µs | 43 µs |
| Is prime, prime input | 0.85 µs | 3.4 ms | 33 ms | 0.50 s | 10 s |
| Next prime | 1.4 µs | 3.4 ms | 34 ms | 0.49 s | 9.6 s ¹ |
| Previous prime | 1.5 µs | 3.4 ms | 32 ms | 0.49 s | 10 s ¹ |

¹ Measured once with a separate timing program, from 2^1024, because the
benchmark leaves out 1,024-bit searches.

```mermaid
xychart-beta
    title "Seconds to prove that a number is prime"
    x-axis "Size of the number in bits" [256, 384, 512, 768, 1024]
    y-axis "Seconds" 0 --> 12
    bar [0.033, 0.18, 0.50, 3.0, 10]
```

The chart shows the same times as the table and the [usage page](usage.md):
0.033 seconds at 256 bits, 0.18 at 384, 0.50 at 512, 3.0 at 768, and 10 at 1,024.
Rejecting a composite number stays under a tenth of a millisecond at every size
up to 1,024 bits, so almost all the time is spent proving primes. Doubling the
size of a prime makes the proof take 10 to 22 times as long, and the factor grows
with the size. A 2,048-bit prime took 3.7 minutes on one core.

### Several threads

The proof of a large prime can use several threads, as the
[usage page](usage.md) explains. Each row times one call of `is_prime` on the
largest prime below a power of two. "4 threads" means one thread for each of the
computer's 4 processors.

| Number | 1 thread | 4 threads | Speed-up |
|---|---:|---:|---:|
| 2^512 - 569 | 0.54 s | 0.22 s | 2.5 times |
| 2^1024 - 105 | 10 s | 3.2 s | 3.1 times |
| 2^2048 - 1557 ² | 223 s | 58 s | 3.9 times |

² Measured with a separate timing program, because the benchmark leaves out
2,048-bit primes. An earlier call with 4 threads took 79 seconds, so times with
several threads vary more on a shared computer.

### Mersenne and Proth numbers

Mersenne numbers 2^p - 1 and Proth numbers k * 2^m + 1 have their own exact
tests, so they are proven much faster than other primes of the same size. Each
row times one call of `is_prime` on one core.

| Number | Size | Is prime |
|---|---:|---:|
| 2^521 - 1 | 521 bits | 33 µs |
| 2^607 - 1 | 607 bits | 39 µs |
| 2^4423 - 1 | 4,423 bits | 5.1 ms |
| 2^9941 - 1 | 9,941 bits | 53 ms |
| 2^19937 - 1 | 19,937 bits | 0.42 s |
| 2^44497 - 1 | 44,497 bits | 4.7 s ³ |
| 2^86243 - 1 | 86,243 bits | 34 s ³ |
| 3 * 2^3189 + 1 | 3,191 bits | 5.0 ms |

³ Measured with a separate timing program, because the benchmark leaves out
Mersenne primes above 19,937 bits.

### Prime counts

Each row times a single call. The counts and the n-th primes match published
values.

| Call | Time | Result |
|---|---:|---:|
| `count_primes(10^9)` | 3.2 ms | 50,847,534 |
| `count_primes(10^10)` | 16 ms | 455,052,511 |
| `count_primes(10^11)` | 0.10 s | 4,118,054,813 |
| `count_primes(10^12)` | 0.59 s | 37,607,912,018 |
| `count_primes(10^13)` | 2.8 s | 346,065,536,839 |
| `count_primes(10^14)` | 22 s ⁴ | 3,204,941,750,802 |
| `nth_prime(10^9)` | 36 ms | 22,801,763,489 |
| `nth_prime(10^10)` | 0.21 s | 252,097,800,623 |
| `nth_prime(10^11)` | 1.2 s | 2,760,727,302,517 |
| `nth_prime(10^12)` | 7.1 s ⁴ | 29,996,224,275,833 |
| `count_primes_between`, 10^6 numbers from 10^12 | 2.8 ms | 36,249 |
| `count_primes_between`, 10^9 numbers from 10^12 | 1.7 s | 36,190,991 |
| `count_primes_between`, last 10^6 numbers below 2^64 | 3.9 s | 22,475 |
| `count_primes_between`, last 10^9 numbers below 2^64 | 15 s ⁴ | 22,537,866 |

⁴ Measured with a separate timing program, because the benchmark leaves it out.

The time of `count_primes` grows about 5 to 8 times for each tenfold increase
in x. Near 2^64, `count_primes_between` spends about 4 seconds collecting every
prime below 2^32 before it starts, even for a short range.

### Spacing of stored prime counts

Above 10^14, prime counts will come from a list of stored counts plus one sieved
block, as the [roadmap](roadmap.md) describes. The table shows the trade-off for
counts up to 10^12: a shorter block means a faster query and a longer list.

| Block length | Counts stored | Storage | Time to sieve one block |
|---|---:|---:|---:|
| 10^6 | 1,000,000 | 8.0 MB | 2.7 ms |
| 10^7 | 100,000 | 800 kB | 18 ms |
| 10^8 | 10,000 | 80 kB | 169 ms |

### Public key encryption

RSA keys are built from two secret primes, each half the size of the key. The
table shows how long this library takes to prove one such prime, and leaves room
for the factoring functions that issue
[#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8) will add.

| RSA key size | Size of each prime | Prove one prime | Find the next prime | Factor the key |
|---|---:|---:|---:|---|
| 1,024 bits | 512 bits | 0.50 s | 0.49 s | Not available |
| 2,048 bits | 1,024 bits | 10 s | 9.6 s | Not available |
| 3,072 bits | 1,536 bits | not measured ⁵ | not measured ⁵ | Not available |
| 4,096 bits | 2,048 bits | 3.7 minutes ⁶ | 3.6 minutes ⁶ | Not available |

⁵ The library accepts numbers of up to 131,072 bits, but `from_decimal` stops at
1,024 bits unless the caller raises the limit. From the measured sizes, a proof
would take an estimated 1 minute at 1,536 bits.

⁶ Measured once on one core with a separate timing program: the proof of
2^2048 - 1557, and the search for the next prime from 2^2048. With 4 threads,
the proof took 58 seconds.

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

### Conclusion

You now know what each operation costs by size, and where the factoring results
will go. To call the library, read the [usage page](usage.md).

### Additional resources

- [Verification and benchmarks](verification.md)
- [Usage of the C++ library](usage.md)
- [Documentation index](README.md)
- [Issue #8: factoring](https://github.com/gabrielmongefranco/prime-capacitor/issues/8)

[Back to project README](../README.md)
