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
of the number, to prove large primes with the bounded-base test, APR-CL and ECPP
and check their certificates, to count primes, to factor 64-bit numbers, and to
do arithmetic on and factor large numbers. It also relates those times to the prime sizes used by
RSA keys. It is for anyone who wants to know what
the library costs before using it.

All times are per call. They were measured on 2026-11-29 on a shared cloud
computer with 4 cores and an Intel Xeon processor, built with GCC 13.3, except
the [primality proofs](#primality-proofs) and the rows that use APR-CL, which
were measured on the same computer on 2026-12-02. The
processor has the AVX-512 IFMA (integer fused multiply-add) instructions, which
the library uses to test 8 bases at once when it proves a large prime. On a
processor without them, large primes take 5 to 6.4 times as long, as the
[effect of IFMA](#effect-of-ifma) section shows. Every
row uses one core, except the rows for several threads. Your numbers will differ. To measure your own
computer, build the library and run:

```sh
build/bin/prime-capacitor-benchmark
```

The whole run took 12 minutes on that computer and 34 minutes in a build
without IFMA, most of it in the [primality proofs](#primality-proofs) of
1,536 and 2,048 bits. Add `--maximum-proof-bits 1024` to stop the proofs at
1,024 bits, or `--maximum-proof-bits 0` to leave them out.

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
| Is prime, prime input | 0.85 µs | 0.53 ms | 5.8 ms | 98 ms | 1.3 s ¹ |
| Next prime | 1.4 µs | 0.57 ms | 5.8 ms | 100 ms | not timed ¹ |
| Previous prime | 1.5 µs | 0.57 ms | 6.0 ms | 103 ms | not timed ¹ |

¹ From 768 bits, standard mode proves primes with APR-CL, which was faster
there; the column for 1,024 bits gives its time. Before that change, with the
bounded-base test, a 1,024-bit prime took 2.0 seconds, the next prime 1.8
seconds and the previous prime 2.1 seconds. A search costs about one proof
plus one strong test for each candidate that survives the sieve.

```mermaid
xychart-beta
    title "Seconds to prove that a number is prime in standard mode"
    x-axis "Size of the number in bits" [256, 384, 512, 768, 1024]
    y-axis "Seconds" 0 --> 1.5
    bar [0.0058, 0.035, 0.098, 0.42, 1.3]
```

The chart shows the same times as the table and the [usage page](usage.md):
0.0058 seconds at 256 bits, 0.035 at 384, 0.098 at 512, 0.42 at 768, and 1.3 at
1,024. The first three use the bounded-base test and the last two APR-CL.
Rejecting a composite number stays under a tenth of a millisecond at every size
up to 1,024 bits, so almost all the time is spent proving primes. A 2,048-bit
prime took 17 seconds on one core with APR-CL, and 40 seconds with the
bounded-base test.

### Several threads

The proof of a large prime can use several threads, as the
[usage page](usage.md) explains. Each row times one call of `is_prime` on the
largest prime below a power of two. "4 threads" means one thread for each of the
computer's 4 processors.

| Number | Test in standard mode | 1 thread | 4 threads | Speed-up |
|---|---|---:|---:|---:|
| 2^512 - 569 | Bounded-base | 0.092 s | 0.029 s | 3.1 times |
| 2^1024 - 105 | APR-CL | 1.34 s | 0.38 s | 3.6 times |
| 2^2048 - 1557 ² | APR-CL | 17.2 s | 4.5 s | 3.8 times |

² From the [primality proofs](#primality-proofs) section of the benchmark,
which times `prove_prime_apr_cl` on the same number. Times with several
threads vary more on a shared computer. Before standard mode used APR-CL, the
bounded-base test took 2.0 and 0.54 seconds for 2^1024 - 105, and 44 and 11
seconds for 2^2048 - 1557, on 1 and 4 threads.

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
bits are the best of 2 or 3 calls. The rows for 1,024 and 2,048 bits time the
bounded-base test, which standard mode used at those sizes before it switched
to APR-CL; the [primality proofs](#primality-proofs) section has the newer
times of both. APR-CL uses no IFMA code and takes the same time in both builds.

IFMA does not change the time to reject a composite number, because base 2 is
always tested first with 64-bit multiplication. The Mersenne and Proth tests
use their own arithmetic and do not use the IFMA code either. In both builds,
the composite rows and the Mersenne and Proth rows gave about the same times,
mostly within 3 percent. Comparing the best run of each, the largest gap was
for 2^9941 - 1: 54 ms with IFMA and 68 ms without it. Single runs on this
shared computer also vary: in the same build, 2^4423 - 1 took 5.1 ms in one run
and 14 ms in another.

### Primality proofs

The benchmark times three ways to prove a large number prime, on the same
inputs: the bounded-base test (`is_prime_bounded_base`), APR-CL
(`prove_prime_apr_cl`) and ECPP (`prove_prime_ecpp`, which includes the check
of its own certificate). It also times a second check of each certificate with
`check_primality_certificate`. At each size the inputs are the largest prime
below 2^bits, three primes after seeded random starts, and one composite
number that passes the strong test to base 2, taken from
`data/test-vectors-proofs.csv`. Up to 1,024 bits each time is the best of 3
runs; above that one run is timed. The times below are the means of the four
primes, on one core, measured on 2026-12-02.

| Bits | Bounded-base, IFMA | Bounded-base, no IFMA | APR-CL | ECPP | ECPP proved | Certificate check | Certificate size |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 256 | 5.7 ms | 35 ms | 8.3 ms | 37 ms | 4 of 4 | 13 ms | 2.6 KB, 10 steps |
| 512 | 89 ms | 507 ms | 124 ms | 189 ms | 4 of 4 | 69 ms | 9.5 KB, 20 steps |
| 768 | 0.50 s | 2.85 s | 0.42 s | 0.62 s | 4 of 4 | 0.19 s | 21 KB, 30 steps |
| 1,024 | 1.74 s | 9.62 s | 1.32 s | 1.70 s | 4 of 4 | 0.47 s | 40 KB, 43 steps |
| 1,536 | 10.7 s | 58.0 s | 5.05 s | 5.62 s | 3 of 4 ⁴ | 1.39 s | 78 KB, 56 steps |
| 2,048 | 40.2 s | 216 s | 16.8 s | 19.0 s | 4 of 4 | 3.57 s | 154 KB, 84 steps |

⁴ ECPP answered unknown for the largest prime below 2^1536, after 0.23
seconds; the ECPP mean and the size count the three primes it proved. APR-CL
and the bounded-base test proved all four. Certificate sizes are means, in
kilobytes of 1,024 bytes, with the number of steps rounded.

APR-CL took the same time in the build without IFMA, because it uses no IFMA
code: 8.3 ms at 256 bits, 123 ms at 512 bits, 0.42 seconds at 768 bits, 1.32 seconds at 1,024 bits, 5.05 seconds at 1,536 bits and 16.8 seconds at 2,048 bits.

These are the ratios of the times above. A ratio above 1 means that the proof
was faster than the bounded-base test.

| Bits | Bounded-base with IFMA / APR-CL | Bounded-base without IFMA / APR-CL | Bounded-base with IFMA / ECPP |
|---:|---:|---:|---:|
| 256 | 0.69 | 4.3 | 0.16 |
| 512 | 0.71 | 4.1 | 0.47 |
| 768 | 1.19 | 6.8 | 0.80 |
| 1,024 | 1.32 | 7.3 | 1.02 |
| 1,536 | 2.12 | 11.5 | 1.89 |
| 2,048 | 2.39 | 12.9 | 2.12 |

Issue #11 had estimated that APR-CL and ECPP are 30 to 70 times as fast as the
bounded-base test at 1,024 to 2,048 bits. The measured ratio is 1.3 to 2.4 for
APR-CL and 1.0 to 2.1 for ECPP with IFMA, and 7.3 to 12.9 for APR-CL
without IFMA. The estimate in the issue assumed that the bounded-base test
takes 33 seconds at 1,024 bits and 790 seconds at 2,048 bits, about 20 times
the measured times. Because APR-CL was faster from 768 bits on in both builds
and slower at 512 bits with IFMA, standard mode uses APR-CL from 768 to 4,096
bits.

A composite number that passes base 2 is still cheap for the bounded-base test,
which rejects it at base 3: 17 ms at 2,048 bits. APR-CL needs more of its work
to find it composite (0.28 seconds at 1,536 bits and 1.2 seconds at 2,048
bits), and ECPP found each of them composite in under 5 ms. A composite number
that fails base 2, which is nearly every composite number, costs every method
well under a millisecond.

On 4 threads the means of the primes were:

| Bits | Bounded-base, IFMA | APR-CL | ECPP |
|---:|---:|---:|---:|
| 256 | 2.1 ms | 3.6 ms | 26 ms |
| 512 | 26 ms | 34 ms | 127 ms |
| 768 | 126 ms | 122 ms | 422 ms |
| 1,024 | 0.45 s | 0.35 s | 1.15 s |
| 1,536 | 2.73 s | 1.33 s | 3.60 s |
| 2,048 | 10.1 s | 4.42 s | 12.5 s |

The bounded-base test and APR-CL use the 4 threads well, about 3.4 to 4
times as fast as one at 512 bits and above. ECPP gains less, 1.4 to 1.6 times at 1,024 bits and
above, because its down-run, which finds the chain of numbers, runs on one
thread.

APR-CL was also timed by hand on one core for larger primes, with
`prove_prime_apr_cl`: 2^3072 - 47 took 102 seconds and 2^4096 - 2549 took 337 seconds, with a peak memory of 31 MB for the whole program. ECPP with its current table usually
answers unknown above about 3,000 bits, so it was not timed there; the tests
of ECPP measured unknown answers after 12.5 seconds at 3,072 bits, 3.9
seconds at 4,096 bits, 87 seconds at 8,192 bits and 240 seconds at 16,384
bits.

The table of class polynomials that ECPP uses holds 1,225 polynomials. Its
source file `src/class-polynomials.cpp` has 1.83 MB, and the compiled table
adds about 0.66 MB to the library.

PARI/GP 2.19.1 with GMP 6.3.0, measured on the same computer during the
design and used only as an outside reference, took 1.80 to 1.87 seconds for
APR-CL and 0.77 to 1.25 seconds for ECPP at 1,024 bits, and 22 to 30 seconds
and 9.2 to 13.7 seconds at 2,048 bits, on one core.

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
| 2^44497 - 1 | 44,497 bits | 4.7 s ⁵ |
| 2^86243 - 1 | 86,243 bits | 34 s ⁵ |
| 3 * 2^3189 + 1 | 3,191 bits | 5.0 ms |

⁵ Measured with a separate timing program, because the benchmark leaves out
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
| `count_primes(10^14)` | 22 s ⁶ | 3,204,941,750,802 |
| `nth_prime(10^9)` | 36 ms | 22,801,763,489 |
| `nth_prime(10^10)` | 0.21 s | 252,097,800,623 |
| `nth_prime(10^11)` | 1.2 s | 2,760,727,302,517 |
| `nth_prime(10^12)` | 7.1 s ⁶ | 29,996,224,275,833 |
| `count_primes_between`, 10^6 numbers from 10^12 | 2.8 ms | 36,249 |
| `count_primes_between`, 10^9 numbers from 10^12 | 1.7 s | 36,190,991 |
| `count_primes_between`, last 10^6 numbers below 2^64 | 3.9 s | 22,475 |
| `count_primes_between`, last 10^9 numbers below 2^64 | 15 s ⁶ | 22,537,866 |

⁶ Measured with a separate timing program, because the benchmark leaves it out.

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
| 2,048 bits | 1,024 bits | 1.3 s ⁷ | 1.6 s ⁷ | Not possible |
| 3,072 bits | 1,536 bits | 4.9 s ⁷ | 5.1 s ⁷ | Not possible |
| 4,096 bits | 2,048 bits | 17 s ⁸ | 19 s ⁸ | Not possible |

⁷ Standard mode proves primes of these sizes with APR-CL. Measured on one
core on 2026-12-04 with a separate timing program: the proofs of
2^1024 - 105 and of 2^1536 - 3453, the largest primes below 2^1024 and
2^1536, as the best of 3 calls, and one search for the next prime from 2^1024
and from 2^1536. With 4 threads, the proofs took 0.35 and 1.3 seconds. "Is
prime" accepts numbers of up to 131,072 bits, but `from_decimal` stops at
1,024 bits unless the caller raises the limit.

⁸ Measured the same way: one proof of 2^2048 - 1557 and one search for the
next prime from 2^2048. With 4 threads, the proof took 4.7 seconds. APR-CL
uses no IFMA code, so a build without IFMA takes about the same time. Before
standard mode used APR-CL, the bounded-base test took 44 seconds for this
proof, and 3.7 minutes without IFMA.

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

You now know what each operation costs by size, including the primality proofs
and factoring. To call the library, read the [usage page](usage.md).

### Additional resources

- [Verification and benchmarks](verification.md)
- [Usage of the C++ library](usage.md)
- [Primality certificate format](certificate-format.md)
- [Documentation index](README.md)
- [Issue #11: factoring experiments and the 2026 proof](https://github.com/gabrielmongefranco/prime-capacitor/issues/11)
- [Issue #8: factoring](https://github.com/gabrielmongefranco/prime-capacitor/issues/8)

[Back to project README](../README.md)
