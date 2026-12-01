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
of the number, to count primes, to factor 64-bit numbers, and to do arithmetic on
and factor large numbers. It also relates those times to the prime sizes used by
RSA keys. It is for anyone who wants to know what
the library costs before using it.

All times are per call. They were measured on 2026-11-29 on a shared cloud
computer with 4 cores and an Intel Xeon processor, built with GCC 13.3. The
processor has the AVX-512 IFMA (integer fused multiply-add) instructions, which
the library uses to test 8 bases at once when it proves a large prime. On a
processor without them, large primes take 5 to 6.4 times as long, as the
[effect of IFMA](#effect-of-ifma) section shows. Every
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
| Is prime, prime input | 0.85 µs | 0.53 ms | 5.8 ms | 98 ms | 2.0 s |
| Next prime | 1.4 µs | 0.57 ms | 5.8 ms | 100 ms | 1.8 s ¹ |
| Previous prime | 1.5 µs | 0.57 ms | 6.0 ms | 103 ms | 2.1 s ¹ |

¹ Measured once with a separate timing program, from 2^1024, because the
benchmark leaves out 1,024-bit searches.

```mermaid
xychart-beta
    title "Seconds to prove that a number is prime"
    x-axis "Size of the number in bits" [256, 384, 512, 768, 1024]
    y-axis "Seconds" 0 --> 2.5
    bar [0.0058, 0.035, 0.098, 0.58, 2.0]
```

The chart shows the same times as the table and the [usage page](usage.md):
0.0058 seconds at 256 bits, 0.035 at 384, 0.098 at 512, 0.58 at 768, and 2.0 at 1,024.
Rejecting a composite number stays under a tenth of a millisecond at every size
up to 1,024 bits, so almost all the time is spent proving primes. Doubling the
size of a prime makes the proof take 11 to 22 times as long, and the factor grows
with the size. A 2,048-bit prime took 44 seconds on one core.

### Several threads

The proof of a large prime can use several threads, as the
[usage page](usage.md) explains. Each row times one call of `is_prime` on the
largest prime below a power of two. "4 threads" means one thread for each of the
computer's 4 processors.

| Number | 1 thread | 4 threads | Speed-up |
|---|---:|---:|---:|
| 2^512 - 569 | 0.10 s | 0.028 s | 3.7 times |
| 2^1024 - 105 | 2.0 s | 0.54 s | 3.7 times |
| 2^2048 - 1557 ² | 44 s | 11 s | 3.9 times |

² Measured with a separate timing program, because the benchmark leaves out
2,048-bit primes. Each time is the best of 3 calls. Times with several threads
vary more on a shared computer: one call of the benchmark with 4 threads on
2^512 - 569 took 0.036 seconds.

### Effect of IFMA

The first time it proves a large prime, the library checks whether the
processor has the AVX-512 IFMA instructions. If it does, the proof of a prime
of up to 53,194 bits tests 8 bases at once with them. Otherwise the library
tests 4 bases at a time with 64-bit multiplication. The answers are the same
either way. Only the time changes.

The table compares the two on the same computer. "IFMA off" comes from a build
with `-DCMAKE_CXX_FLAGS=-DPRIME_CAPACITOR_NO_IFMA`, which leaves the IFMA code
out. The rows for 2,048 bits come from a separate timing program, and the
other rows from the benchmark.

| Number | Threads | IFMA on | IFMA off | Speed-up |
|---|---:|---:|---:|---:|
| Primes from random starts, 128 bits | 1 | 0.53 ms | 3.4 ms | 6.4 times |
| Primes from random starts, 256 bits | 1 | 5.8 ms | 33 ms | 5.8 times |
| Primes from random starts, 512 bits | 1 | 98 ms | 0.50 s | 5.1 times |
| 2^512 - 569 | 1 | 0.10 s | 0.55 s | 5.3 times |
| 2^512 - 569 | 4 | 0.028 s | 0.15 s | 5.4 times |
| 2^1024 - 105 | 1 | 2.0 s | 10 s | 5.0 times |
| 2^1024 - 105 | 4 | 0.54 s | 2.7 s | 5.0 times |
| 2^2048 - 1557 | 1 | 44 s | 223 s ³ | 5.0 times |
| 2^2048 - 1557 | 4 | 11 s | 57 s | 5.0 times |

³ One call, because a call takes almost 4 minutes. The other times for 2,048
bits are the best of 2 or 3 calls.

IFMA does not change the time to reject a composite number, because base 2 is
always tested first with 64-bit multiplication. The Mersenne and Proth tests
use their own arithmetic and do not use the IFMA code either. In both builds,
the composite rows and the Mersenne and Proth rows gave about the same times,
mostly within 3 percent. Comparing the best run of each, the largest gap was
for 2^9941 - 1: 54 ms with IFMA and 68 ms without it. Single runs on this
shared computer also vary: in the same build, 2^4423 - 1 took 5.1 ms in one run
and 14 ms in another.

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
| 2^44497 - 1 | 44,497 bits | 4.7 s ⁴ |
| 2^86243 - 1 | 86,243 bits | 34 s ⁴ |
| 3 * 2^3189 + 1 | 3,191 bits | 5.0 ms |

⁴ Measured with a separate timing program, because the benchmark leaves out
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
| `count_primes(10^14)` | 22 s ⁵ | 3,204,941,750,802 |
| `nth_prime(10^9)` | 36 ms | 22,801,763,489 |
| `nth_prime(10^10)` | 0.21 s | 252,097,800,623 |
| `nth_prime(10^11)` | 1.2 s | 2,760,727,302,517 |
| `nth_prime(10^12)` | 7.1 s ⁵ | 29,996,224,275,833 |
| `count_primes_between`, 10^6 numbers from 10^12 | 2.8 ms | 36,249 |
| `count_primes_between`, 10^9 numbers from 10^12 | 1.7 s | 36,190,991 |
| `count_primes_between`, last 10^6 numbers below 2^64 | 3.9 s | 22,475 |
| `count_primes_between`, last 10^9 numbers below 2^64 | 15 s ⁵ | 22,537,866 |

⁵ Measured with a separate timing program, because the benchmark leaves it out.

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
table shows how long this library takes to prove one such prime. The library
finds factors of up to about 20 digits by default, while each prime of these
keys has 155 digits or more, so it cannot factor a key of any of these sizes.

| RSA key size | Size of each prime | Prove one prime | Find the next prime | Factor the key |
|---|---:|---:|---:|---|
| 1,024 bits | 512 bits | 98 ms | 100 ms | Not possible |
| 2,048 bits | 1,024 bits | 2.0 s | 1.8 s | Not possible |
| 3,072 bits | 1,536 bits | 12 s ⁶ | 11 s ⁶ | Not possible |
| 4,096 bits | 2,048 bits | 44 s ⁷ | 42 s ⁷ | Not possible |

⁶ Measured on one core with a separate timing program: the proof of
2^1536 - 3453, the largest prime below 2^1536, as the best of 3 calls, and one
search for the next prime from 2^1536. With 4 threads, the proof took 3.1
seconds. "Is prime" accepts numbers of up to 131,072 bits, but `from_decimal`
stops at 1,024 bits unless the caller raises the limit.

⁷ Measured on one core with a separate timing program: the proof of
2^2048 - 1557, as the best of 3 calls, and one search for the next prime from
2^2048. With 4 threads, the proof took 11 seconds. Without IFMA, the proof took
3.7 minutes on one core and 57 seconds with 4 threads.

- The search in `factor` for large numbers is set up for factors of about 20
  digits by default, and of at most 65 digits. A key whose two primes have
  similar size and more than about 50 digits each needs the general number
  field sieve, which this library does not have. The library does not make RSA
  keys that were generated correctly easier to break.
- Issues [#8](https://github.com/gabrielmongefranco/prime-capacitor/issues/8) and
  [#11](https://github.com/gabrielmongefranco/prime-capacitor/issues/11) found no
  factoring shortcut for a 2,048-bit RSA key. The
  [research page](research-factoring.md) summarizes them.
- The code does not run in constant time. Do not use it on secret values, such as
  the primes of a real key.

### Factoring 64-bit numbers

These rows were measured on 2026-11-30 on the same computer, as the best of 3
passes. Each random input has exactly the number of bits in its column. Each
product of two primes uses two primes of half that size.

| Operation | 32 bits | 64 bits | Notes |
|---|---:|---:|---|
| Factor one number, random input | 0.78 microseconds | 16 microseconds | `factor` |
| Factor one number, product of two primes of equal size | 3.5 microseconds | 0.42 milliseconds | The hardest case for the rho method |
| Factor every number from 1 to 1,048,589 | 81 ms in all | not applicable | `factor_range`, about 77 ns per number |

A product of two primes near 2^32 is the slowest 64-bit input, because the rho
method needs about as many steps as the square root of the smaller prime. The
benchmark program also times `factor` against `factor_range` on the same numbers,
and the helpers modulo a prime. The [usage page](usage.md#factoring-and-helpers)
lists those times.

### Arithmetic and factoring of large numbers

These rows come from the benchmark program, measured on 2026-12-01 on the same
computer with GCC 13.3. The first four arithmetic rows use random odd inputs
and are the average of 200 calls. The other rows are the average of 3, 5, or
20 calls, except the rows for `factor` and the 30-digit curve, which time one
call.

| Operation | Time per call | Result |
|---|---:|---|
| Product, 4,096 by 4,096 bits | 1.7 µs | 8,191 bits |
| Quotient, 8,192 by 4,096 bits | 5.4 µs | 4,096 bits |
| `gcd`, 4,096 and 2,048 bits | 22 µs | The greatest common divisor is 1 |
| `integer_square_root`, 8,192 bits | 25 µs | 4,096 bits |
| `factor_with_bound`, random 1,024 bits, bound 2^20 | 3.6 ms | 4 distinct primes found |
| Building a `SmallPrimeProducts` for the bound 2^20 | 13 ms | |
| `find_factor_ecm`, one curve, B1 11,000 and B2 1,900,000, product of two 256-bit primes | 29 ms | No factor, as expected |
| `factor`, 2^256 - 1 | 0.36 s | 11 prime parts |
| `factor`, 2^128 + 1 | 0.33 s | 2 prime parts |
| Quotient, 2,097,151 by 1,048,576 bits | 26 ms | 1,048,575 bits |
| `power_modulo`, 64-bit exponent, odd modulus of 131,072 bits | 0.11 s | 131,072 bits |
| `power_modulo`, 64-bit exponent, even modulus of 131,072 bits, divisible by 8 | 0.11 s | 131,071 bits |
| `inverse_modulo`, odd modulus of 131,072 bits | 26 ms | 131,071 bits |
| `factor`, (2^127 - 1)^1033, 131,191 bits | 50 ms | One prime part with exponent 1,033 |
| `find_factor_ecm`, one curve, B1 250,000 and B2 130,000,000, product of two 256-bit primes | 0.69 s | No factor, as expected |

- The ECM row uses the bounds that GMP-ECM gives for factors of 20 digits. A
  number with no factor that the search can find costs the whole search. On
  one core, `factor` with the default 20 digits took about 1.3 seconds for
  such a part of 256 bits, 2.3 seconds at 512 bits, 6 seconds at 1,024 bits,
  19 seconds at 2,048 bits, and 73 seconds at 4,096 bits. With 25 digits it
  took about 15 times as long. These times come from separate runs on
  2026-12-01, each on a product of two random primes of half the size, not
  from the benchmark program.
- The last six rows time the paths for large numbers. The quotient uses the
  divide-and-conquer division, the odd modulus the Montgomery reduction for
  large moduli, and the even modulus its split into a power of two and an odd
  part. The last row uses the bounds of the 30-digit row of the GMP-ECM
  table, whose second stage uses the polynomial arithmetic.
- 2^128 + 1 is the Fermat number F7, which is 59,649,589,127,497,217 times
  5,704,689,200,685,129,054,721. 2^256 - 1 is the product of the Fermat
  numbers F0 to F7.

### Conclusion

You now know what each operation costs by size, including factoring. To call the library, read the [usage page](usage.md).

### Additional resources

- [Verification and benchmarks](verification.md)
- [Usage of the C++ library](usage.md)
- [Documentation index](README.md)
- [Issue #8: factoring](https://github.com/gabrielmongefranco/prime-capacitor/issues/8)

[Back to project README](../README.md)
