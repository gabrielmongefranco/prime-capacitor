<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Documentation

[Back to project README](../README.md)

Prime Capacitor explores fast, exact primality testing, searches for neighboring primes,
and compact storage of prime numbers. The C++ library is available.
The guides below cover the library, the project plan, and the repository documentation.

### Guides

- [Usage of the C++ library](usage.md): build steps and options, the three operations,
  strict mode, large numbers, Mersenne and Proth numbers, the APR-CL and ECPP proofs
  and their certificates, threads, prime counts,
  factoring and helpers modulo a prime, arithmetic on and factoring of large numbers,
  certified orders, combinatorial numbers, prime exponents, numbers of the form b^n + c, the key
  audit, the larger prime table, and errors.
- [Research index](research-notes/README.md): every research idea the project has
  studied, with its decision, the evidence behind it, and the issue that tracks it.
  The two studies of prime finding and proving, the questions they put to each
  other, the separate factoring study, the open questions on each side, the
  questions already settled, and the measurements kept from the project's own
  history are all linked from this page.
- [Prebuilt packages and supported targets](packaging.md): which systems have a
  ready-made package, what is inside one, how each is built and checked, which
  systems are not covered, and what an ARM microcontroller would need.
- [Installing a prebuilt package](how-to/install-a-prebuilt-package.md): how to pick
  an archive, check it, unpack it, and link it from CMake, from pkg-config, or from
  plain compiler flags.
- [Auditing public keys](how-to/audit-public-keys.md): how to extract moduli with
  OpenSSL, run the key audit tool, and read its output, exit codes, and checks.
- [Checking a primality certificate](how-to/check-a-certificate.md): how to make a
  certificate with ECPP, check it with `prime-capacitor-check-certificate`, and read
  its output and exit codes.
- [Primality certificate format](certificate-format.md): the normative definition of
  certificate version 1, the order of the checks, the work limit and its measured
  time, and the values that may change without changing the proof.
- [Architecture of the C++ library](architecture.md): the parts of the library, the design
  choices, the path of strict mode through APR-CL and ECPP, and the evidence behind each
  answer.
- [Benchmarks](benchmarks.md): time to find and prove primes by size, the bounded-base
  test against APR-CL and ECPP, time to count primes, to factor 64-bit numbers, and to
  do arithmetic on and factor large numbers.
- [Verification and benchmarks](verification.md): the checks behind the library, the
  quick and long tiers of tests, the check script for prime exponents, the continuous
  integration jobs, the commands that repeat the checks, and measured speed.
- [Roadmap](roadmap.md): the four work areas, their order, and their status.
- [Design of the exact library](exact-library.md): how each answer is reached, the
  evidence behind it, and the limits for the first work area.
- [Factoring, modular tools, and proofs](factoring-and-proofs.md): the methods behind
  factoring, the helpers modulo a prime, structured numbers, the key audit, the fast
  second stage, and the APR-CL and ECPP proofs, with the ideas left out and why.
- [Research on factoring](research-factoring.md): what the exploratory work tested,
  what worked, why none of it makes factoring large numbers faster, what can be
  learned about the factors of b^n + c without expanding it, the parameters of the
  ROCA fingerprint, and what the design of the proofs found in other libraries.
- [Derivations behind the structured-number results](derivations.md): full proofs of the
  bound on the prime factors of the combinatorial families, the closed formulas for the
  q-factorial and q-binomial exponents, and the identity that splits 4y^4 + 1.
- [Datasets](datasets.md): prime numbers, test results, the test vectors, the proof
  test vectors, and the committed certificates.
- [Documentation template](doc-template.md): starting structure for a knowledge base page.
- [Skill authoring examples](skill-examples.md): optional recipes for common project types.

### Conclusion

Start with the guide that matches your task and follow the project instructions.

### Additional resources

- [Project instructions](../AGENTS.md)
- [Skills index](../SKILLS.md)

[Back to project README](../README.md)
