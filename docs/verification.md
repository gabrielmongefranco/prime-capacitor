<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Verification and benchmarks

[Back to project README](../README.md)

This page lists the checks that were run on the C++ library, the
commands that repeat them, and the measured speed. It also says what was not
checked. It is for reviewers and for anyone who wants to repeat the results.

### Limits of this evidence

Testing shows that the library gave the right answer on the inputs tested. It
is not a formal proof of the C++ code. The
[architecture page](architecture.md) states what the correctness of each method
rests on.

### Automated tests

The tests run with `ctest`. By default each test runs its quick tier. With GCC
13.3, in an optimized build on a 4-core cloud computer with the AVX-512 IFMA
instructions, the quick tier took about 51 seconds one test at a time, or
about 14 seconds with `ctest -j4`, measured on 2026-12-04. The slowest
tests were `test-prime-count` at 5.6 seconds, `test-factor-finding` at 5.0
seconds, `test-ecpp` at 3.7 seconds, `test-key-audit` at 3.6 seconds,
`test-apr-cl` at 3.2 seconds, `test-big-factor` at 3.0 seconds,
`test-primality-proof` at 2.8 seconds, and `test-polynomial-arithmetic` at
2.5 seconds. A GCC build with the address and
undefined-behavior sanitizers ran the quick tier in about 4.5 minutes,
one test at a time. The
[usage page](usage.md) has the build commands.

| Test | Coverage in the quick tier | Added by the long tier |
|---|---|---|
| `test-arithmetic` | The three multiplication paths, Montgomery arithmetic against a slow independent version, trial division constants, and the bitmap layout | No long tier |
| `test-datasets` | Every integer from 0 through 100,000, against the [datasets](datasets.md) | No long tier |
| `test-vectors` | All 7,133 test vectors below 2^64, in standard and strict mode, through C++ and C | No long tier |
| `test-big-vectors` | The 423 test vectors for large numbers, except the 3 primes of 512 and 513 bits. Rows of up to 160 bits get every check, and searches run on rows of up to 256 bits. | Every check on rows of up to 320 bits, searches up to 512 bits, and the 3 primes of 512 and 513 bits |
| `test-edge-values` | 0 through 3, values next to 2^32, 2^53, 2^63, and 2^64, the largest 64-bit prime, the gap of 1,550, and the end of the built-in table | No long tier |
| `test-prime-table` | Tables with 11 different limits, up to 3,000,000, against a simple sieve, prime counts, and the errors for limits that are too large | A table with a limit of 10,000,019 |
| `test-cross-check` | The fixed-base test, the bounded-base test, and the table against each other, and against a reference test written only for the tests: every integer below 300,000, every integer within 50,000 of 1,048,590 and of 2,000,000, and pseudo-random inputs of every bit length | Every integer below 2,000,000, more pseudo-random inputs, and more searches |
| `test-mersenne` | Every Mersenne number 2^p - 1 for p up to 128, and for p of 257, 521, and 607, against a Lucas-Lehmer test written for the tests; the primes next to each power of two from 2^21 to 2^64 | No long tier |
| `test-tricky-composites` | Composite numbers that fool weaker tests: numbers that pass every prime base up to 31, 37, or 41, Carmichael numbers, squares of primes, and products such as p(2p - 1). Each is proven composite by multiplying its factors back. | No long tier |
| `test-prime-count` | Prime counts and the n-th prime against published values up to 10^11 and the 10^9-th prime, against an independent sieve, and against `is_prime` on every number near 2^32, 2^53, and the top of the 64-bit range | Published values up to 10^13 and the 10^11-th prime, the numbers near 2^63, and more x values, ranges, and positions |
| `test-big-integer` | Reading and writing decimal text, building values from words and powers of two, comparisons, and the public arithmetic (addition, subtraction, multiplication, division, shifts, greatest common divisors, inverses and powers modulo a number, and integer square roots) against slow reference arithmetic on 32-bit pieces. It also covers values at the capacity of 2,097,152 bits, conversions of up to 262,144 bits, and every kind of invalid input, including a ten-million-digit number that must be rejected quickly. | Conversions up to the capacity, the decimal text of 2^2097152 - 1 against the reference conversion, its integer square root, and a power modulo a 2,097,152-bit modulus |
| `test-big-arithmetic` | The word arithmetic behind `BigInteger`, against slow arithmetic written for the test or against the identity that defines each result: addition, subtraction, and shifts; schoolbook and Karatsuba products and squares at every size up to 80 words and at 300 words, also with small thresholds so that small numbers go through many levels of the Karatsuba method; division, greatest common divisors, inverses, and roots on 150 random pairs of up to 12 words and on numbers of 20,000 bits; powers modulo moduli of up to 2 words; and the Montgomery helpers | Products up to 160 words and at 2,500 words, 3,000 pairs of up to 48 words, numbers of 200,000 bits, and moduli of up to 5 words |
| `test-big-factor` | `factor_with_bound`, `SmallPrimeProducts`, and the tree of prime products and trial division behind them. Each input is built from known primes with arithmetic written for the test: 120 built numbers, 30 random numbers of up to 100 words against slow trial division, numbers below 2^64 against `factor`, numbers with published factorizations, and a ternary Fuss-Catalan number of index 4,096 factored completely. It also covers the largest bound, cofactors too large to test, one `SmallPrimeProducts` used by several threads, the exact division, the shape of the tree, the base-2 test, and the check that throws `InternalError` when the parts do not multiply back. It also checks what the first screen of the cofactor reports, which the factoring driver reuses: a cofactor of 1 and one small enough to be prime by the bound alone, neither of which is tested; a prime cofactor that is tested and passes; a composite that is tested and fails; a composite 2^p - 1 that is tested and passes, which is a different state from never having been tested; a cofactor above the screening limit, which is never tested; and that every divisor the screen reports really divides the cofactor. | 1,500 built numbers, 200 random numbers of up to 160 words, and the Fuss-Catalan number of index 16,384 |
| `test-factor-finding` | The p - 1 method, the p + 1 method, and the elliptic curve method (ECM). For 150 random primes below 2^34, the test works out with its own slow arithmetic whether each method must find the prime with the given bounds, and checks the answer both ways. It also sweeps small B1 values, builds 3 primes of about 100 bits whose p - 1 or p + 1 has only small prime factors, with and without a second stage, and runs curves whose point orders it confirms with its own curve arithmetic. For the polynomial second stage, it checks the plans for the rows of the GMP-ECM table against values computed separately and against an independent copy of the plan rule, the minimum ranges for every size from 0 to 300 words, and the argument rules. It runs sweeps of 6 random primes with that stage forced, curves on 32-bit primes whose orders have one prime above B1 that the stage must find exactly when its bound covers that prime, and a product of two primes that the stage finds in the same step, which must come out in a fixed order. It also covers the p - 1 method with more than one starting value: the fixture of issue 94, where the first starting value raises its power to 1 modulo the whole number and a later one finds the factor, every count from 2 up giving the same answer, a number that simply runs out of bounds and is not retried whatever the count, and a later starting value that shares a factor with the input. Every factor returned is checked by division, and the methods run on four threads at once. | 4,000 primes in the exact sweeps, 200 in the sweeps with small B1, 1,000 primes in the sweeps with the polynomial stage forced, 20 built primes, and 100 primes of about 40 bits for ECM instead of 6 |
| `test-polynomial-arithmetic` | The polynomial arithmetic of the second stage. The 288 transform primes and their roots of unity are checked against the rule in the header and against values computed separately with exact integers. Products by transforms are compared with the schoolbook product and with a product of packed integers, for moduli of 1, 2, and 5 words with every pair of lengths up to 40 and many longer ones, and for moduli of 16 and 33 words. It also checks the edges where the transform length steps up, product trees over up to 300 roots, with the root of the smaller trees checked against the schoolbook product, reciprocals and remainders against long division, evaluation at every root against Horner's rule, and the arguments that are refused. | Products of up to 2,048 coefficients against the schoolbook product, and of 61,441 coefficients, the longest that the second stage uses, against the packed product; every pair of the listed lengths at 16 and 33 words; and evaluation at 1,920 and 7,680 roots |
| `test-large-numbers` | The fast paths for numbers up to the capacity, against slow arithmetic written for the test: 120 random divisions of up to 600 words and divisions of 2B by B and 3B by B bits for B of 8,192 and 40,000 compared with Knuth's algorithm D, at several thresholds; Montgomery reduction for large moduli against the existing Montgomery code; 60 random powers modulo odd, even, and power-of-two moduli, and powers whose answers follow from the binomial theorem, such as (1 + 2^1048576)^65537 modulo 2^2097151; 150 random inverses modulo odd, even, and power-of-two moduli, and inverses of 3 modulo 2^2097151 and 2^2097150; the greatest common divisor of consecutive Fibonacci numbers with index 100,001, which takes the most steps of Euclid's algorithm; 150 random 2-adic roots and exact roots of powers of up to 60,000 bits; perfect powers such as 2^2097150; and the perfect-power step of `factor` on (2^127 - 1)^1033 and (2^521 - 1)^252, which have about 131,200 bits | 1,500 random divisions, B up to 1,048,576 bits, 600 powers, a 64-bit exponent modulo 2^2097151, 1,500 inverses and roots, powers of up to 1,000,000 bits, Fibonacci numbers with index 600,001, 3^1323000, and `factor` on (2^1048573 - 1)^2 |
| `test-big-modular` | Bach's bound; perfect powers against brute force below 2^14; square roots modulo every prime below 400 for every a, modulo 40 random 64-bit primes, and modulo large primes of 65 to 192 bits, Proth primes, and 2^521 - 1; two squares for every prime below 20,000 that leaves a remainder of 1 when divided by 4, against the 64-bit function; and Miller's method on small numbers, public moduli built from primes of 66 to 128 bits, prime powers, and Carmichael numbers | Primes below 2,000 for square roots, 400 random 64-bit primes, large primes of up to 768 bits and a Proth prime above 2^1000, two squares below 300,000, perfect powers below 2^20, and public moduli with primes of up to 256 bits |
| `test-big-number-theory` | The public functions for large numbers: `factor` on published factorizations such as 2^67 - 1, 2^128 + 1, and 2^256 - 1, each of the four statuses, parts above the 8,192-bit screening limit that a Mersenne or Proth test settles inside the proof budget and leaves unknown outside it, numbers built from random primes, and parts that share factors; the three factor-finding functions; `factor_from_lambda_multiple` on moduli built from random primes; and `sqrt_mod_prime` and `two_squares_of_prime` for large primes. For certified orders it checks the split of 2^1001 - 1 with the search turned off, the same input squared so the exponents of a certified split are checked, a claim that is false for the input, a claim whose check gives the whole part, a prime of the form q^2 + q + 1 that only the square bound can settle, a composite built from two primes that share an order, which the cube bound splits into both of them, a prime between the square and the cube of the order that only the cube bound can settle, a pair of close primes whose product is far above the cube, which only the Fermat stride splits and whose two factors the cube bound then proves prime, two neighbouring 256-bit primes split from the order 2 alone, which any odd number allows, a perfect square that the power step takes before the cube bound can see it, every malformed claim, and a sweep of known fixtures with and without an irrelevant claim. Every answer is checked by multiplying it back together. | 30 built numbers instead of 6, 12 moduli for Miller's method instead of 3, and the full default search over 2^1001 - 1 with and without its certified order |
| `test-certified-order` | The internal certified-order checks: the worked examples of the research note (4,033 with base 8, 3,277 and 2,047 with base 2), the split of 91 that the note warns about, values where the shared factor is the whole value and nothing may be concluded, a base that is 1 and a base the value divides, 2^101 - 1 and 2^202 - 1 above 2^64, and every claim that must be refused, including an incomplete list of prime divisors, a composite listed as prime, a repeat, a list out of order, and a base or order above the size the library accepts. For the cube bound it checks the worked example 3,277 with order 28, a prime in the same range, each condition that leaves it undecided, and a sweep of every value below the cube for each order from 2 to 60 whose prime factors are all 1 modulo that order: 14,148 primes and 437 splits, each answer compared with the test's own trial division. For the Fermat stride it checks the worked example 4,033 with order 12, which one sum settles, an odd order where the step doubles, each condition that stops the search before it starts, a prime that is never split, a square of a prime, the count of values an ordinary search from the square root would test on the same two numbers, ten and fourteen against one, both stops that end a run early, including a value above half the capacity whose first sum would otherwise be squared past it, and 775 products of two close primes that are both 1 modulo the order, each of which must be split at the smaller factor | No long tier |
| `test-special-forms` | The tests for Mersenne numbers and Proth numbers against the published lists of such primes, an independent Lucas-Lehmer test written with slow reference arithmetic for exponents up to 700, and the bounded-base test on numbers of up to 256 bits. It includes Fermat numbers up to F12, perfect squares, base-2 Fermat pseudoprimes of Proth form below and above 2^64, a Proth number that a small prime base divides, numbers of neither form, numbers k * 2^m + 1 whose k has between m and 2m bits checked against the bounded-base test, seven composites of 72 to 114 bits that pass the single power and that only the pair check rejects, and the next and previous prime searches landing on Mersenne and Proth numbers from both sides and with several thread counts. It also checks the arithmetic modulo a Mersenne number where it wraps around. | The Mersenne sweep up to 4,423 instead of 2,300, the reference Lucas-Lehmer test up to 1,300, the bounded-base comparison up to 500 bits, more Proth numbers, the full check of F13, and F14 |
| `test-threads` | The same answers for every thread count on composite numbers and strong pseudoprimes of 78 to 701 bits and on primes of up to 521 bits, through C++ and C, plus the checks of the thread count and searches near 2^512 with four threads. The bounded-base test also runs with only 4 to 20 bases at a time, so numbers of a few hundred bits reach the later chunks of bases and leave fewer groups of bases than threads. | The primes next to 2^512, 2^607 - 1, and 2^700 - 1113, and larger primes for every thread count |
| `test-ifma-arithmetic` | The AVX-512 IFMA code against the 64-bit arithmetic, step by step and for whole exponentiations, on moduli of 65 to 1,300 bits, at 4,200 bits, and at the largest size of 53,194 bits, including the edge values 0, n - 1, and 2n - 1. It also runs the bounded-base test with each kind of arithmetic forced, with several chunk sizes and thread counts. On a processor without IFMA it prints that the comparison was skipped. | Every modulus size up to 4,200 bits, and primes from the test vectors of up to 192 bits instead of 128 |
| `test-size-limits` | The largest input of the primality functions, 131,072 bits, is read, written, and tested, and every overload of those functions refuses one bit more. A `BigInteger` holds 2^2097152 - 1 and refuses one bit more. `from_decimal` still refuses 1,025 bits by default, and both C buffer sizes hold the largest values in decimal. | No long tier |
| `test-factor` | `factor` and `factor_range` against a smallest-factor sieve written for the test, for every number up to 10^6; published factorizations such as 2^64 - 1, Fermat and Mersenne numbers, Carmichael numbers, and strong pseudoprimes; ranges across the table limit, near 10^12, near 2^63, and ending at 2^64 - 1; 20,000 random numbers checked by multiplying their factors; 20 products of two primes near 2^32; every power of several primes through `prime_power`; the errors; the trial-division path with the rho method turned off; and factoring, ranges, and helpers on four threads at once, compared with one thread | The sieve up to 10^7, longer ranges, 1,000,000 random numbers, and 400 products of two primes near 2^32 |
| `test-modular` | Each helper modulo a prime checked by its definition with arithmetic written for the test: the smallest non-residue for every prime up to 10^5, every square root modulo every prime below 2,000, every k-th root modulo every prime below 60 by brute force, primitive roots for every prime up to 5,000, and 64-bit primes with many small factors in p - 1. Sums of two and four squares against a brute-force search up to 20,000, primes in a progression for every modulus up to 300, and the proven bounds against published prime counts up to 10^19 and published n-th primes up to the 10^17-th. It also checks both limits of Lamzouri, Li, and Soundararajan on every case it tries. | Primes up to 10^6 for the non-residue, k-th roots modulo every prime below 200, primitive roots up to 50,000, sums of squares up to 200,000, and progressions for every modulus up to 1,500 |
| `test-c-interface` | Every C function and status, compiled as C, including the functions for large numbers, factoring, the helpers modulo a prime, `pc_factor_decimal` with its options, its statuses, a part above the screening limit proven by its Mersenne test and left unknown one bit outside the proof budget, a visit function that stops early, the certified-order list with every way an addition is refused, a claim that splits 2^1001 - 1 and a claim that proves a part prime on its own, a claim the library refuses, and an options struct whose size the library does not know, the APR-CL and ECPP functions, `pc_check_certificate` with the example certificate and a buffer of one byte more than 32 MiB, every problem name and message, and the strict decimal functions, which return `PC_NO_PROOF` for (2^16411 + 1) / 3 | No long tier |
| `test-apr-cl` | APR-CL: every listed t and its primes q recomputed from the definitions, with the shrinking of s; the norm of every Jacobi sum up to t = 166,320 and a direct sum for q below 1,000; the ring products against BigInteger arithmetic for p^k up to 32 and moduli of 1 to 8 words; every odd n from 13 to 200,000 with a forced t of 12, and windows above the largest prime for t = 60 and 180, against a sieve and the 64-bit test; every branch of condition L_p and of the final trial division, through test settings where needed; agreement with the bounded-base test on random primes and composite numbers of 65 to 512 bits and the large test vectors up to 320 bits; Mersenne and Proth numbers; hard composite numbers; the 247-digit factor of 2^892 + 1 from the 1987 paper; injected faults; and 1 to 8 threads | Every Jacobi sum of every t, the sweep with t = 12 up to 1,000,000 and the other windows up to 200,000, agreement up to 1,024 bits, two 2,048-bit primes, 2^1279 - 1, and the 180-digit prime of the 1987 paper |
| `test-ecpp` | ECPP: curve arithmetic over primes below 1,000 against counting every point, the arithmetic modulo a composite number, the Kronecker symbol and Cornacchia's method against brute force for every odd N below 5,000, a tenth of the class polynomial table, root finding, the prover on primes of 65 to 512 bits, 2^127 - 1 and 2^521 - 1 with every step checked by a verifier written only for the test, the same certificate for 1, 2 and 4 threads, composite inputs, backtracking through test settings, and the size limit | The whole class polynomial table, the brute-force checks for every odd N below 10,000, Cornacchia's method up to 10^6, primes of 768 to 2,048 bits including 2^2048 - 1557, 2^607 - 1, 2^1279 - 1, and Proth primes up to 1,024 bits |
| `test-prime-construction` | construct_prime: the size, primality and certificate of what it builds at sizes from 2 to 512 bits, with the certificate checked against the number it proves and rejected for a different number; the same seed giving the same prime and a different seed giving another; the shape of the chain; and the sizes and arguments that are refused | Sizes up to 3,072 bits |
| `test-primality-certificate` | The checker: every committed certificate, including the prover's certificates of 256, 512 and 1,024 bits, which it must accept; the forged one, which it must reject; one hand-built certificate for every problem, with its line, and for each condition of a Pocklington step, the checker's verdict against condition P7 as the [certificate format page](certificate-format.md) states it over prime and composite numbers with ordinary bases and with bases whose partial power is 1, and each edge of Hasse's bound and of the lower bound on q; every single change to every number and every structural change of the committed test certificates, with the interchangeable values accepted; malformed text, a 10 MB line and a 33 MiB text; the work limit; and the small steps | The same changes to the prover's certificates of 256 and 512 bits, and 200,000 changed copies of the example |
| `test-primality-proof` | The public proofs and strict mode: thread counts, the answers below 2^64, ECPP certificates of 128 and 256 bits through both checks, the committed `prover-256.txt` written again byte for byte, strict mode against APR-CL and the large test vectors up to 320 bits, the strict searches against the expected neighbors up to 256 bits, the route through the special forms, APR-CL at exactly 4,096 bits and ECPP at exactly 16,384 bits, a composite answer of ECPP in strict mode, and `ProofNotFoundError` through the test settings and for a 16,410-bit number; and the checks inside `prove_prime_ecpp`, given rejected certificates and false composite evidence directly | APR-CL, ECPP and the bounded-base test on the prime below 2^1024 and its neighbors, the committed certificates of 512 and 1,024 bits written again, and every row of `data/test-vectors-proofs.csv`, up to 2,048 bits |
| `test-certificate-check-includes` | A CMake script that fails when `src/certificate-check.cpp` includes a header outside its allowed list or names a prover function | No long tier |
| Certificate tool runs | Three runs of `prime-capacitor-check-certificate`, each checked for its exit status as well as its output: the example must give `result=valid` and exit 0, the forged certificate `result=invalid problem=point_arithmetic_failed line=13` and exit 1, and the example with a different `--number` `result=invalid problem=wrong_number line=3` and exit 1. A run that prints a sanitizer report fails. | No long tier |
| `test-structured-numbers` | The recognizer and the factoring of combinatorial numbers, against members built by exact recurrences that do not use the library's Legendre code: the first members of each family, every member with an index up to 128 and its neighbors v - 1, v + 1, 2v, and 3v + 1, 3,000 random numbers of up to 4,000 bits, the ternary Fuss-Catalan numbers with index 4,096 and 65,536, values that are not members such as 10,403, powers of two and other boundary values, the largest index of each family, and values for which several candidates pass the screen. It also splits 4y^4 + 1 for every y from 2 to 4,096 and for larger y, and checks the statuses of the parts and the errors. | Every index up to 1,024, the ternary Fuss-Catalan number with index 400,000 (1,101,926 bits), the central binomial and Catalan numbers with index 2^19, and the split of a value of 2,097,151 bits |
| `test-valuations` | The prime exponents and the multiplicative order. `factorial_exponent` against a running sum for every n below 3,001; `binomial_exponent` against a count of carries for every n up to 300 and against C(n, k) built in full up to 200; the order against brute force for every prime below 2,000 and every a, and for 60 random 64-bit primes; the q-factorials and q-binomials built in full for q from 2 to 20, n up to 32, and primes up to 31; the Wieferich primes 1,093 and 3,511; a table of known q-factorial and q-binomial exponents; large values from `tools/check-valuation-values.py`; the errors; and 20,000 random cases each that compare the q functions with each other and the binomial exponent with a count of carries | n below 20,001, carries up to 600, C(n, k) up to 400, the order up to 5,000 and for 2,000 random primes, q functions built in full for n up to 64 and primes up to 101, 1,000,000 random cases of each kind, and the 596,777-bit q-factorial [1092]_2! built in full and divided by 1,093 |
| `test-power-forms` | The functions for b^n + c, against b^n + c built in full and against a slow modular power in the test support code that shares no code with the library: 3,000 random remainders with odd, even, and power-of-two moduli; the known factors of 2^67 - 1, 2^32 + 1, and 2^64 + 1; exponents against repeated division; the search against trial division of b^n - 1 and b^n + 1 built in full, by every prime up to 10,000 for every n up to 64; and 60 random searches up to 20,000 checked prime by prime with `divides_power_plus_constant` | Primes up to 1,000,000 and n up to 128 for the trial division, 100,000 random remainders, 600 random searches up to 200,000, and the search for both prime factors of 2^67 - 1 up to 10^12 |
| `test-key-audit` | The public key audit: `parse_modulus` and `read_moduli` against a reference parser, including 20,000 random lines; the reciprocals and Barrett remainders of the batch greatest common divisors; `batch_gcd` against direct products; the ROCA test against masks derived from 65537 and compared with those published in the detection tool of the ROCA authors, against the order of 65537, and against 54 answers from a separate Python version of the method of the detection tool; Fermat's method and the exponent window; a whole audit of a set built with one example of each weakness, including smooth p - 1 and p + 1 and a factor for ECM; the limit on related moduli; a chain of moduli that share primes; a product of two primes that passes the base-2 test; and 4 random lists of 300 moduli checked against greatest common divisors of every pair | A random list of 3,000 moduli, 4,096 moduli of 1,024 bits with 40 shared pairs, reciprocals of up to 200,000 words, 10,000 more random lines, and 1,000 random numbers checked to have no ROCA fingerprint instead of 50 |
| Key audit tool runs | Three runs of `prime-capacitor-audit-keys`, with the CTest label `audit`, each checked for its exit status as well as its output: `prime-capacitor-audit-keys-example` checks that `tools/audit-keys-example.txt` gives `summary moduli=8 weak=4 findings=6` and exit 1, `prime-capacitor-audit-keys-invalid` checks that the first bad line of `tests/audit-keys-invalid-input.txt` is reported with its line number and exit 2, and `prime-capacitor-audit-keys-repeated` checks that a modulus repeated many times lists 10 related lines and `more_related_lines=yes` and exit 1. A run that prints a sanitizer report fails. | No long tier |
| Smoke tests | Short runs of the benchmark program and of the verification tool | A longer run of the verification tool, `prime-capacitor-verify-long` |

#### Quick and long tiers

The quick tier runs on every commit. It reaches every code path and keeps the
known hard inputs: strong pseudoprimes, Carmichael numbers, values near 2^64,
the edges of each table and chunk of bases, every thread count, and the special
forms. It uses fewer or smaller inputs than the long tier. The long tier does
every quick check and adds the large sweeps. In the same optimized build, the
whole suite with the long tier took about 13.5 minutes one test at a time,
measured on 2026-12-02, with the times of `test-ecpp` and
`test-primality-proof` measured again on 2026-12-04. The slowest tests were `test-factor-finding` at 4.0
minutes, `test-key-audit` at 91 seconds, `test-ecpp` at 64 seconds,
`test-primality-proof` at 58 seconds, `test-apr-cl` at 55 seconds,
`test-power-forms` at 54 seconds, `test-large-numbers` at 47 seconds, and the
long run of the verification tool at 23 seconds. With the address and
undefined-behavior sanitizers the long tier took about 63 minutes one
test at a time, which fits the 120-minute limit of the weekly job.
`test-polynomial-arithmetic` took 22 seconds. In the long tier,
`test-polynomial-arithmetic` runs 104,629 checks against 74,637 in the quick
tier, `test-large-numbers` runs 50,870 against 6,769, and `test-factor-finding`
runs 97,622 against 19,732.

To run the long tier, configure the build with the option
`PRIME_CAPACITOR_LONG_TESTS`, then build and test as usual:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPRIME_CAPACITOR_LONG_TESTS=ON
cmake --build build --config Release --parallel
cmake -E chdir build ctest -C Release --output-on-failure
```

In that build, the tests with a long tier carry the CTest label `long`. To
run only those tests or only the three key audit tests, use the matching label.

```sh
cmake -E chdir build ctest -C Release -L long --output-on-failure
cmake -E chdir build ctest -C Release -L audit --output-on-failure
```

You can also run a test program by hand. With no argument it runs its quick
tier. To run its long tier, use `build/bin/test-prime-count --long`. The
examples that use `build/bin` show a build that uses one configuration at a
time. With a generator such as Visual Studio, use `build/bin/Release`. On
Windows, add `.exe` to each program name.

#### Extended tier

Four test programs have a third tier for the slowest proofs, which take too
long for continuous integration. CTest never runs it. Run it by hand with
`--extended`, which also runs the long tier:

```sh
build/bin/test-apr-cl --extended
```

| Program | What the extended tier adds | Measured time |
|---|---|---|
| `test-apr-cl` | APR-CL on 2^2203 - 1, 2^2281 - 1, 2^3217 - 1, on 3 * 2^m + 1 for m = 2,208, 2,816, 3,168 and 3,189, and on primes of 3,072 and 4,096 bits, with the peak memory | 16 minutes in all; 2^3217 - 1 took 120 seconds, the 3,072-bit prime 96 seconds and the 4,096-bit prime 341 seconds, and the peak memory of the program was 22.7 MB |
| `test-ecpp` | ECPP on numbers of 3,072, 4,096, 8,192 and 16,384 bits that pass the strong test to base 2, and on 2^4253 - 1 and 2^4423 - 1 called directly; each must be prime with a valid certificate or unknown, never composite, within 30 minutes | About 11 minutes in all. Every case answered unknown: 12.5 seconds at 3,072 bits, 3.9 at 4,096, 87 at 8,192, 240 at 16,384, 3.7 for 2^4253 - 1 and 13 for 2^4423 - 1 |
| `test-primality-certificate` | The measurement of the checker's work unit, with one elliptic curve step at 2,048, 4,096 and 8,192 bits | 59 seconds in all, with the long tier. One step took 0.13 seconds at 2,048 bits, 0.59 at 4,096 and 3.0 at 8,192 |
| `test-primality-proof` | Every row of `data/test-vectors-proofs.csv` with all three methods, and 2^1536 - 3453 and 2^2048 - 1557 with their odd neighbors | 2 minutes 52 seconds on 4 threads, with the long tier. ECPP answered unknown for 2^1536 - 3453 and proved every other prime |

The times of `test-apr-cl` and `test-ecpp` were measured on one core in an
optimized GCC build when those tests were written. The times of the other
two were measured on 2026-12-02 on the 4-core cloud computer.

On 2026-11-29, a build with coverage counters showed that the quick tier runs
the same lines of the library as the long tier, and takes every branch that the
long tier takes.

#### Check script for the prime exponents

`test-valuations` compares large inputs with values that the script
`tools/check-valuation-values.py` recomputes. The script uses only Python
integers and the Python 3 standard library, and finds each value in at least
two separate ways, such as Legendre's formula, the number built in full and
divided, and the q-analog exponent formulas. Run it from the repository folder:

```sh
python3 tools/check-valuation-values.py
```

It prints `All 69 checks gave the expected values.` and exits with code 0 when
every method gives the value in the test file, which took under a second on
2026-11-30. It exits with code 1 and prints each difference otherwise. It also
exits with code 1 when a case has fewer than two methods, and names that case. Run it
again whenever you change an expected value in `tests/test-valuations.cpp`.

#### Continuous integration

The continuous integration workflow runs the quick tier on every pull request
and on every push to `main`, in these configurations:

- GCC and Clang on Ubuntu, the Microsoft compiler on Windows as a static and as
  a shared library, and Apple Clang on macOS, with compiler warnings treated as
  errors.
- GCC and Clang with the address and undefined-behavior sanitizers.
- GCC with the portable 128-bit multiplication, which also leaves out the
  MULX, ADCX, and ADOX loop and the AVX-512 IFMA code.
- Clang with ThreadSanitizer, which looks for data races between threads.
- GCC with `PRIME_CAPACITOR_NO_ADX` and `PRIME_CAPACITOR_NO_IFMA`, so the
  portable large-number loops run for every base, even on processors that have
  the ADX feature or IFMA.
- GCC with `PRIME_CAPACITOR_ENABLE_THREADS=OFF`, a build without threads.
- GCC with `-m32`, a 32-bit x86 program.
- 60-second runs of both fuzz targets, for the operations and for the
  certificate checker, with Clang and sanitizers, and runs of both standalone
  fuzz programs.
- A check that `data/test-vectors.csv`, `data/test-vectors-big.csv`,
  `data/test-vectors-proofs.csv`, the generated test certificates and
  `src/class-polynomials.cpp` match what their scripts produce.

The long tier runs every Sunday at 04:17 UTC, in an optimized GCC build and in
a GCC build with the address and undefined-behavior sanitizers. A run started
by hand from the Actions page of the repository runs every job, the long tier
included. Whether a runner has the AVX-512 IFMA instructions depends on the
computer that GitHub assigns, so the IFMA code is tested there only when the
runner has them.

As a check of the tests themselves, 27 defects were put into a scratch copy of
the library, one at a time: 13 in the 64-bit code and 14 in the large-number
code. Each one made at least one test fail. This used the full test suite, not
the quick tier alone. On 2026-11-29, 14 defects were put into the IFMA code in
the same way. The quick
tier of `test-ifma-arithmetic` caught all of them: 13 with a failing check and
1 with a check at compile time.

#### Checks on the release packages

A second workflow builds the packages that a release publishes. It runs when a
version tag is pushed, and when someone starts it by hand from the Actions page
of the repository. It does not run for every change, because the ten builds take
far longer than the tests above. A pull request that touches a file a package
contains builds one package instead, the static library for Linux on x86-64, and
runs the same checks on it. The [packaging page](packaging.md) says when to start
the full workflow by hand. It builds the library for five targets, each as a static and as a shared library, and checks every
one of the ten results the same way:

1. Install the build into a staging folder.
2. Run the certificate checker from that folder on the example certificate, so
   that a program in the package has to find the library on its own.
3. Configure a separate consumer project, `packaging/smoke-test/`, that finds
   the staging folder with `find_package` the way another project would.
4. Build a C++ program and a C program against it, and run both. They check
   that the library reports the version of the package it came from, and that
   its answers are right for small numbers, for a number of 128 bits, and for
   a factorization.
5. Configure and run a second consumer project written only in C, which has
   no C++ of its own to supply the runtime the static library needs.
6. Compile the C program a second time with the flags that pkg-config reports,
   and run it again. This step needs a build that is not a cross build, a
   system that is not Windows, and both `pkg-config` and a `cc` compiler on the
   path, so it is skipped for the ARM targets and on Windows.

Nothing is uploaded unless those checks pass. The two ARM targets are
cross-compiled and run their smoke test under the QEMU emulator. The macOS
target holds both processor families in one file, and a step confirms with
`lipo` that both are present. A further job compiles the library for two ARM
microcontrollers and reports the memory it would need. The
[packaging page](packaging.md) lists the targets and what each one covers.

### Full verification

The program `prime-capacitor-verify` runs the long checks. Build it with the
library, then run it from the repository folder:

```sh
build/bin/prime-capacitor-verify
```

That command runs every check except the pseudoprime list, which needs a file.
It uses all processor cores, and took 68 seconds on a 4-core cloud computer
before the `big-factor` check was added. That check took about 7 more
seconds. The
`counts` check uses up to 1.6 GB of memory, because each range near 2^64 needs
about 400 MB. The table shows the results with GCC 13.3 on a 4-core cloud
computer with an Intel Xeon processor, measured on 2026-11-29. The pseudoprimes
row was not measured again on that date, because that check needs a separate
file.

| Check | Sub-command | Result | Time |
|---|---|---|---|
| Fixed-base test against the sieve, for every integer below 4,759,123,141 | `exhaustive` | No mismatch. The range covers every input that uses the three-base path. | 37 seconds |
| The same below 2^32 | `exhaustive --limit 4294967296` | No mismatch. 203,280,221 primes, which matches the published count. | 33 seconds |
| Bounded-base test against the sieve, for every integer below 100,000,000 | `bounded` | No mismatch. 5,761,455 primes, which matches the published count. | 4.3 seconds |
| Fixed-base test against bounded-base test, on 20,000,000 pseudo-random inputs of 21 to 64 bits | `random` | No mismatch. Both tests found 761,860 primes. | 2.0 seconds |
| Gap of 1,550 after 18,361,375,334,787,046,697, and a walk down the 100,000 largest 64-bit primes | `gaps` | No problem found. | 0.7 seconds |
| Large-number functions against the 64-bit functions, on 2,002,048 values below 2^64 | `big-small` | No mismatch. | 1.3 seconds |
| Composite answers for 2,000 pseudo-random large numbers of 65 to 256 bits, against independent arithmetic | `big-random` | No mismatch. All 1,955 composite answers were confirmed by a factor or a failed Miller-Rabin test. The 45 prime answers pass bases 2, 3, and 5, which checks them only in part. | 0.1 seconds |
| Every Mersenne number 2^p - 1 with a prime p up to 4,423, against an independent Lucas-Lehmer test | `mersenne` | No mismatch in 602 exponents. Both tests found the 20 Mersenne primes in that range, which matches the published list. | 4.7 seconds |
| Every Proth number k * 2^m + 1 with an odd k below 256 and m up to 600, against an independent Proth test | `proth` | No mismatch in 76,031 numbers. Both found 1,454 primes, and the answers for k = 1 and k = 3 match the published lists. Every answer was proven. | 0.6 seconds |
| Prime counts up to 10^k for k from 0 to 14 and the 10^k-th prime for k from 0 to 12, against published values, and 100 ranges of 100,000 numbers spread over the 64-bit range against `is_prime` | `counts` | No problem found. The ranges held 468,476 primes. | 18 seconds |
| `factor_range` against a smallest-factor sieve for every integer up to 10,000,000, and against `factor` on 40 ranges of 20,000 integers, the first ending at 2^64 - 1. Every factorization is confirmed by multiplying it out and by the bounded-base test, which the factoring code does not use. Measured on 2026-11-30. | `factor` | No mismatch in 10,800,000 integers. | 3.3 seconds |
| `BigInteger` products, quotients, and remainders on 20,000 pseudo-random pairs of up to 4,096 and 2,048 bits, against arithmetic written separately from the library. Then `factor` for a `BigInteger` on 200 numbers built from one to three primes of 20 to 60 bits, each squared at random, and on most inputs a prime of 80 to 200 bits. Each built prime is confirmed with an independent Miller-Rabin test to bases 2, 3, and 5, which checks it only in part, and every quotient is confirmed by an independent product. Measured on 2026-11-30 with 4 threads. | `big-factor` | No mismatch in 20,200 cases. The search left 2 inputs with a composite part that was correct but not split, which the check allows, because the search finds factors with high odds rather than certainty. | About 7 seconds |
| Every base-2 pseudoprime below 2^64 | `pseudoprimes --file` | All 118,968,378 numbers are reported composite. 31,894,014 of them are strong pseudoprimes, which matches the published count. | 44 seconds |

#### Pseudoprime list check

The fixed-base test relies on the list of base-2 pseudoprimes below 2^64 by Jan
Feitsma and William Galway. To repeat the check against that list:

1. Download `psps-below-2-to-64.txt.bz2` from the
   [tables of pseudoprimes and related data](https://www.cecm.sfu.ca/Pseudoprimes).
   The file is 884 MB.
2. Uncompress it. The text file is 2.35 GB. Keep it outside the repository.
3. Run the check with the path of the text file. The path below is an example.

   ```sh
   build/bin/prime-capacitor-verify pseudoprimes --file /path/to/psps-below-2-to-64.txt
   ```

A composite number that the fixed-base test called prime would have to pass
base 2 first, so it would be in this list. The check shows that the test
rejects every number in the list. This holds as long as the list is complete,
which this project has not checked.

### Fuzzing

The fuzz target in `fuzz/` checks that the operations agree with each other on
inputs that the fuzzer chooses. It needs Clang with libFuzzer:

```sh
cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang \
      -DPRIME_CAPACITOR_BUILD_FUZZERS=ON -DPRIME_CAPACITOR_SANITIZERS=address,undefined
cmake --build build-fuzz --parallel
build-fuzz/bin/prime-capacitor-fuzz -max_total_time=60
```

The program `prime-capacitor-fuzz-standalone` runs the same checks on 200,000
fixed pseudo-random inputs and builds with any compiler.

The second fuzz target, `prime-capacitor-fuzz-certificate`, feeds the inputs
that the fuzzer chooses to the certificate checker. It ignores inputs above
4,096 bytes, so a run takes well under a second. It must never crash, and
whenever the checker accepts a certificate for a number of up to 512 bits,
`is_prime` must agree. Build it with the same options and run:

```sh
build-fuzz/bin/prime-capacitor-fuzz-certificate -max_total_time=60
```

`prime-capacitor-fuzz-certificate-standalone` changes a copy of the example
certificate in 20,000 fixed ways (flipped bytes, changed digits, deleted and
repeated lines, cut text) and runs the same checks on each. CTest runs it
when the fuzz programs are built.

Only `prime-capacitor-fuzz` and `prime-capacitor-fuzz-certificate` need Clang
with libFuzzer. With `PRIME_CAPACITOR_BUILD_FUZZERS=ON` and another compiler,
CMake warns that it left those two out and builds the two standalone programs,
which run the same checks on fixed inputs.

### Benchmarks

Run the benchmark from the repository folder. Add `--table-limit 4294967296` to
include the rows for a larger prime table.

```sh
build/bin/prime-capacitor-benchmark
```

The table shows nanoseconds (ns) per call for 64-bit numbers, on one core of a
shared cloud computer with an Intel Xeon processor. The GCC 13 column was
measured with GCC 13.3 on 2026-11-29. The two Clang 18 columns were measured
with the first release of the library and have not been measured again. The textbook
column is a plain implementation of the same seven-base test, which is part of
the benchmark program. Your numbers will differ.

| Operation | GCC 13 | Clang 18 | Textbook test, Clang 18 |
|---|---|---|---|
| Is prime, built-in table, inputs below 10^6 | 1.7 ns | 1.6 ns | |
| Is prime, random inputs below 2^32 | 30 ns | 28 ns | 102 ns |
| Is prime, primes below 2^32 above the table | 301 ns | 298 ns | 1,533 ns |
| Is prime, random odd 64-bit inputs | 91 ns | 85 ns | 268 ns |
| Is prime, random 64-bit inputs | 49 ns | 45 ns | 134 ns |
| Is prime, 64-bit primes spread over the range | 782 ns | 765 ns | 3,170 ns |
| Is prime, primes just below 2^64 | 852 ns | 822 ns | 3,631 ns |
| Is prime in strict mode, primes just below 2^64 | 21,302 ns | 38,857 ns | |
| Next prime, built-in table, inputs below 10^6 | 15 ns | 7 ns | |
| Next prime, random inputs below 2^32 | 570 ns | 525 ns | |
| Next prime, random 64-bit inputs | 1,428 ns | 1,279 ns | |
| Previous prime, random 64-bit inputs | 1,474 ns | 1,286 ns | |
| Next prime in strict mode, random 64-bit inputs | 21,400 ns | 42,377 ns | |

The large-number section of the benchmark on the same computer. The GCC 13
column was measured with GCC 13.3 on 2026-11-29, with the AVX-512 IFMA
instructions in use for the prime inputs and searches. The Clang 18
column was measured with an earlier release and has not been measured again.

| Operation | Bits | GCC 13 | Clang 18 |
|---|---|---|---|
| Is prime, composite input | 128 | 0.74 microseconds | 0.82 microseconds |
| Is prime, composite input | 256 | 2.3 microseconds | 2.9 microseconds |
| Is prime, composite input | 512 | 5.8 microseconds | 9.2 microseconds |
| Is prime, composite input | 1,024 | 43 microseconds | 78 microseconds |
| Is prime, prime input | 128 | 0.53 ms | 5.3 ms |
| Is prime, prime input | 256 | 5.8 ms | 76 ms |
| Is prime, prime input | 512 | 0.098 s | 1.30 s |
| Next prime | 128 | 0.57 ms | 5.7 ms |
| Next prime | 256 | 5.8 ms | 72 ms |
| Next prime | 512 | 0.100 s | 1.22 s |
| Previous prime | 512 | 0.103 s | 1.23 s |
| Is prime, 2^521 - 1 | 521 | 33 microseconds | 1.31 s |
| Is prime, 2^607 - 1 | 607 | 39 microseconds | 2.39 s |

The Clang 18 column comes from the first release and has not been measured
again. That release used the bound `2 * ln(n)^2` and proved every large prime
with the bounded-base test. The current library uses the bound `ln(n)^2`, which
tries a little over half as many bases, and proves 2^521 - 1 and 2^607 - 1 with
the Lucas-Lehmer test, so the GCC 13 column is faster for primes. The IFMA
instructions make the other prime rows of the
GCC 13 column 5 to 6.4 times as fast. Without them, on the same computer, a
128-bit prime took 3.4 ms, a 256-bit prime 33 ms, and a 512-bit prime 0.50 s.
The benchmark also times 1,024-bit proofs, the same proofs
with several threads, larger Mersenne and Proth primes, and the arithmetic and
factoring of large numbers. The
[benchmarks page](benchmarks.md) lists those times, and the
[usage page](usage.md) lists the times for 384 to 2,048 bits.

With a larger prime table whose limit is 2^32, measured with GCC 13.3 on
2026-11-29:

| Measurement | Result |
|---|---|
| Time to build the table | 1.11 seconds |
| Memory used | 143 MB |
| Is prime, random inputs below 2^32 | 6 ns, against 30 ns without the larger table |
| Next prime, random inputs below 2^32 | 19 ns, against 569 ns without the larger table |

- Table lookup times are averages over a batch. A single lookup in a large
  table that is not in the processor cache is slower.
- Strict mode was about 25 times slower than standard mode for a prime near
  2^64 on 2026-11-29. It tries up to 297 bases there.
- The library has not been compared with other prime libraries.

### Checks not done

- No formal verification of the C++ code. That is work area 2 in the
  [roadmap](roadmap.md).
- No test of a table at the maximum limit of 2^40, which needs about 36.7 GB of
  memory.
- No test that forces the out-of-memory paths. Some internal-error paths are
  forced: those of APR-CL in `test-apr-cl`, of the checks inside
  `prove_prime_ecpp` in `test-primality-proof`, and of the factor check in
  `test-big-factor`. The others are not.
- No build for a big-endian computer. Continuous integration builds and
  tests a 32-bit x86 program with GCC only. Clang compiled every source file
  for 32-bit x86 with warnings treated as errors, but no 32-bit Clang program
  has been linked or run.
- No continuous integration job builds with `PRIME_CAPACITOR_NO_IFMA` alone.
  On a runner with IFMA, most tests send the later groups of bases to the IFMA
  kernels. The MULX, ADCX, and ADOX loop still runs base 2, the check of the
  first group of bases, and every group in the `test-ifma-arithmetic` runs
  that force the 64-bit arithmetic.
- The IFMA code has not been built with the Microsoft compiler, which leaves
  it out.
- No independent proof of random large primes inside the C++ tests. The test
  vectors for large numbers carry independent proofs, and the Mersenne and
  Proth checks use their own Lucas-Lehmer and Proth tests, but random large
  primes are checked by the same method that produced them.
- No large prime above 4,423 bits is compared with an independent test by
  default. The `mersenne` check accepts exponents up to 19,937, which takes
  about 400 times as long, and `test-size-limits` tests a number of 131,072
  bits. The largest prime proven with the bounded-base test so far has 2,048
  bits. Above about 4,096 bits that test takes from many minutes to many hours
  for a prime.
- No independent review of the pseudoprime list or of the search for prime gaps
  below 2^64. The library relies on both as published.
- The fallback that `factor` uses when the rho method fails has never been needed
  by a real input. The tests reach it only by turning the rho method off.
- For primes above 2^34, the tests check that the factor-finding methods find
  the primes built for them, and that every factor returned divides n. They do
  not check that a method finds every prime that its bounds allow.
- The fixed values in `test-polynomial-arithmetic`, `test-large-numbers`, and
  the polynomial checks of `test-factor-finding`, such as the transform
  primes, the plans of the second stage, and the curve orders, were computed
  separately with exact integers in Python. Those scripts are not in the
  repository, so only the values can be checked from here, not the scripts.
- The second stage of the ECM rows for 55 to 65 digits was never run whole.
  Its time is estimated from the measured time per block.
- No test fails when a fast path for large numbers becomes slow but stays
  correct, because a test that measures time would fail at random on busy
  computers. The tests check results on both sides of every threshold.
- The search in `factor` for large numbers finds factors with high odds, not
  certainty, so a composite part that it does not split is not a defect. The
  `big-factor` check counts such parts instead of failing.
- The ROCA test was compared with a separate Python version of the method of
  the detection tool by the authors of the ROCA paper, not with that tool
  itself, which was not run.
- The proven bounds from `prime_count_bounds` and `nth_prime_bounds` rest on an
  estimate of the floating-point error, widened tenfold, and not on interval
  arithmetic. The tests confirm them against published values only.

### Conclusion

You can now repeat every check and measurement behind the library. To learn
what each answer rests on, read the [architecture page](architecture.md).

### Additional resources

- [Usage of the C++ library](usage.md)
- [Architecture of the C++ library](architecture.md)
- [Auditing public keys](how-to/audit-public-keys.md)
- [Datasets](datasets.md)
- [Exact library design](exact-library.md)
- [Roadmap](roadmap.md)
- [Documentation index](README.md)
- [Tables of pseudoprimes and related data](https://www.cecm.sfu.ca/Pseudoprimes):
  the Feitsma and Galway list of base-2 pseudoprimes below 2^64.
- [libFuzzer documentation](https://llvm.org/docs/LibFuzzer.html)

[Back to project README](../README.md)
