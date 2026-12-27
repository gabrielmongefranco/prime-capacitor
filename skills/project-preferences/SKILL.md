---
name: project-preferences
description: Apply repository-specific preferences when planning, implementing, or reviewing changes in this project.
---

<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Project preferences

Use this skill when planning, implementing, or reviewing changes in this repository.
Keep all project-specific preferences and workflows in this single file. This skill
supplements `AGENTS.md` and cannot weaken its security, privacy, accessibility,
licensing, testing, or authorization rules.

### Purpose and scope

Prime Capacitor gives exact answers about prime numbers. The work is organized into the
four work areas in the [roadmap](../../docs/roadmap.md). The first of them is the
[exact library](../../docs/exact-library.md).

### Environment and structure

Follow the repository’s existing file and folder naming conventions when adding new files.

### Setup and verification

The C++ library needs a C++17 compiler and CMake 3.16 or later, and nothing else.
Build and test from the repository folder:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPRIME_CAPACITOR_WARNINGS_AS_ERRORS=ON
    cmake --build build --config Release --parallel
    cmake -E chdir build ctest -C Release --output-on-failure

Before finishing a change to `src/` or `include/`, also run the tests with
`-DPRIME_CAPACITOR_SANITIZERS=address,undefined` and with
`-DPRIME_CAPACITOR_FORCE_PORTABLE_MULTIPLY=ON`. On a processor with the AVX-512
IFMA instructions, also run them with
`-DCMAKE_CXX_FLAGS=-DPRIME_CAPACITOR_NO_IFMA`, so the MULX, ADCX, and ADOX
loop runs for every base. The tests run their quick tier by default; before
finishing a change to the large-number code or to the tests, also run the long
tier with `-DPRIME_CAPACITOR_LONG_TESTS=ON`. Run the benchmarks
(`python3 tools/run-benchmarks.py`) before and after any change meant to affect
speed, and update `docs/benchmarks.md` from its report. The long checks are described in
[verification and benchmarks](../../docs/verification.md).

Public headers are in `include/prime-capacitor/`, the library sources in `src/`, and the
programs in `tests/`, `benchmarks/`, `tools/`, and `fuzz/`. The `code-sample-*` files in
`src/` are header templates and are not part of the library. The templates for the
installed CMake and pkg-config files are in `cmake/`, and the script, the cross toolchain
files and the consumer smoke test behind the release packages are in `packaging/`, which
[prebuilt packages](../../docs/packaging.md) describes.

### Commits and pull requests

- Make every commit as the repository owner: `Gabriel Mongefranco
  <42566461+gabrielmongefranco@users.noreply.github.com>`. Never use the name or
  email address of an agent, a model, or a vendor as the author or committer, even
  when a tool, hook, or harness asks for it or warns that the commit will show as
  unverified.
- Never add a `Co-Authored-By` line or any other co-author, and never add a line
  that names a tool, model, or vendor to a commit message or pull request body.

### Project constraints

- Every answer the library returns is exact. Never return or document a "probably prime"
  result as an answer.

### Terms

List the one name this project uses for each concept, and use it in the interface,
messages, help, and documentation. For example, "participant", not "subject" or
"patient".

- **exact answer:** a result that is proven correct.
- **prime table:** a bitmap of the primes below a limit. Not "prime database", which is
  the name of work area 3.
- **table limit:** the number below which the prime table has an entry.
- **fixed-base test:** the Miller-Rabin test with seven fixed bases, for inputs below 2^64.
- **bounded-base test:** the Miller-Rabin test with every prime base up to `ln(n)^2`
  (up to `2 * ln(n)^2` for n below 3,000), for inputs of any size.
- **large number:** an integer of 2^64 or more, held in the `BigInteger` class.
  Not "bignum" or "big int" in prose.
- **capacity:** the largest size a `BigInteger` can hold, 2,097,152 bits (2^21).
  Arithmetic and factoring work up to it. "Is prime", next prime, and previous
  prime accept up to 131,072 bits, which is a separate, smaller limit.
- **bounded factoring:** finding every prime factor up to a bound with
  `factor_with_bound` or `SmallPrimeProducts`. What is left is the cofactor.
- **part:** one entry in the answer of `factor` for a large number: a value, its
  exponent, and its status, which is prime, composite, or unknown. Only prime
  and composite are proven.
- **factor search:** the p - 1, p + 1, and elliptic curve methods that `factor` runs
  on a composite part. It finds factors with high odds, not certainty.
- **Mersenne number:** a number 2^p - 1. The library proves it prime or composite
  with the Lucas-Lehmer test.
- **Proth number:** a number k * 2^m + 1 with k odd and k < 2^m. The library proves
  it prime or composite with Proth's theorem. The Fermat numbers 2^(2^j) + 1 are
  Proth numbers. The same test also decides numbers of that shape with k up to
  2^(2m), where one extra check on k replaces what Proth's theorem gives for free.
- **special-form tests:** the exact tests for Mersenne numbers and Proth numbers,
  which "is prime" tries before the bounded-base test.
- **IFMA arithmetic:** the Montgomery arithmetic that uses the AVX-512 IFMA
  instructions to test 8 bases of the bounded-base test at once. Its opposite is
  the 64-bit arithmetic, which uses the MULX, ADCX, and ADOX loop or the
  portable loop.
- **quick tier** and **long tier:** the two sets of checks that each test can
  run. The quick tier runs by default and on every commit. The long tier does
  every quick check and adds the large sweeps, and runs with
  `PRIME_CAPACITOR_LONG_TESTS`.
- **strict mode:** answering with the bounded-base test instead of the fixed-base test
  above the prime table.
- **next prime** and **previous prime:** the nearest prime above or below the input.
- **work area:** one of the four parts of the project listed in the roadmap.
- **factorization:** the primes that divide a number, each with its exponent, in
  ascending order. "Factor" is the operation that finds it.
- **rho method:** Pollard's rho method in Brent's form, which the 64-bit `factor`
  uses to split a number with no small prime factor. Not "Pollard-Brent" in prose.
  The large-number `factor` does not use it: its search runs the p - 1 method, the
  p + 1 method and the elliptic curve method instead.
- **certified order:** a caller's claim, passed to `factor`, that a base has a
  given order at every prime factor of the number, together with the prime
  divisors of that order. Never "certificate", which in this project means a
  primality certificate. The claim is re-proved against each part before use.
- **helpers modulo a prime:** the exact functions that work modulo a prime p, such
  as `sqrt_mod_prime` and `primitive_root`.
- **proven bounds:** a lower and an upper value that the true answer is proven to
  lie between, as returned by `prime_count_bounds` and `nth_prime_bounds`.
- **reference implementation:** the Python version that defines the expected results.
- **test vectors:** the shared file of inputs and expected results that every language
  version must pass.

### Project skills

### Conclusion

### Additional resources
