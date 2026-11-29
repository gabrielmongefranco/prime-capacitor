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

All times are per call, on one core of a shared cloud computer with an Intel Xeon
processor, built with GCC 13. Your numbers will differ. To measure your own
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

The chart shows the same times as the table and the [usage page](usage.md):
0.077 seconds at 256 bits, 0.39 at 384, 1.4 at 512, 8.2 at 768, and 29 at 1,024.
Rejecting a composite number stays under a tenth of a millisecond at every size,
so almost all the time is spent proving primes. Doubling the size of a prime makes
the proof take about 20 times as long.

### Prime counts

Each row times a single call. The counts and the n-th primes match published
values.

| Call | Time | Result |
|---|---:|---:|
| `count_primes(10^9)` | 3.3 ms | 50,847,534 |
| `count_primes(10^10)` | 16 ms | 455,052,511 |
| `count_primes(10^11)` | 0.11 s | 4,118,054,813 |
| `count_primes(10^12)` | 0.63 s | 37,607,912,018 |
| `count_primes(10^13)` | 3.5 s | 346,065,536,839 |
| `count_primes(10^14)` | about 20 s ³ | 3,204,941,750,802 |
| `nth_prime(10^9)` | 37 ms | 22,801,763,489 |
| `nth_prime(10^10)` | 0.25 s | 252,097,800,623 |
| `nth_prime(10^11)` | 1.4 s | 2,760,727,302,517 |
| `count_primes_between`, 10^6 numbers from 10^12 | 2.8 ms | 36,249 |
| `count_primes_between`, 10^9 numbers from 10^12 | 1.7 s | 36,190,991 |
| `count_primes_between`, last 10^6 numbers below 2^64 | 3.9 s | 22,475 |

³ Measured with a separate timing program, because the benchmark leaves it out.

The time of `count_primes` grows about 5 to 6 times for each tenfold increase
in x. Near 2^64, `count_primes_between` spends about 4 seconds collecting every
prime below 2^32 before it starts, even for a short range.

### Spacing of stored prime counts

Above 10^14, prime counts will come from a list of stored counts plus one sieved
block, as the [roadmap](roadmap.md) describes. The table shows the trade-off for
counts up to 10^12: a shorter block means a faster query and a longer list.

| Block length | Counts stored | Storage | Time to sieve one block |
|---|---:|---:|---:|
| 10^6 | 1,000,000 | 8.0 MB | 2.7 ms |
| 10^7 | 100,000 | 800 kB | 17 ms |
| 10^8 | 10,000 | 80 kB | 165 ms |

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

### Conclusion

You now know what each operation costs by size, and where the factoring results
will go. To call the library, read the [usage page](usage.md).

### Additional resources

- [Verification and benchmarks](verification.md)
- [Usage of the C++ library](usage.md)
- [Documentation index](README.md)
- [Issue #8: factoring](https://github.com/gabrielmongefranco/prime-capacitor/issues/8)

[Back to project README](../README.md)
