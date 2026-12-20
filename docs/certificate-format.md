<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Primality certificate format, version 1

[Back to project README](../README.md)

A primality certificate is a short text file that proves that a number is
prime. Prime Capacitor writes one with `prove_prime_ecpp`, and its checker,
`check_primality_certificate` or the command-line tool
`prime-capacitor-check-certificate`, reads it back and checks every step. This
page defines version 1 of the format. It is written for people who build their
own checker, in any language, and for reviewers who want to know exactly what
the checker accepts.

This page is normative: a checker that follows it accepts the same
certificates as the Prime Capacitor checker and reports the same problem on
the same line for any text. The words "must" and "must not" are requirements.

### Reasons for a new format

- PARI/GP's certificate format derives one curve value from the point, and
  PARI/GP 2.19.1 accepted a certificate for a composite number (see
  [the forged certificate](#committed-certificates)). The library writes no
  PARI/GP output.
- Primo's format 4 is not fully documented online, so the library writes no
  Primo output either.
- Version 1 stores every value and derives none, so most changes are caught.
  It has one fixed grammar with no options, which also suits a checker
  written later in a proof assistant. The values that stay interchangeable
  are listed under [changed certificates](#changed-certificates).

### The statement a certificate proves

A certificate is a chain of steps. The first step is for the number n that the
certificate proves prime. Each step proves its own number prime, provided
that the number of the next step, called q, is prime. The last step is a
small step for a number below 2^64, which the checker decides directly. If
every step passes, every number in the chain is prime, from the bottom up.

There are three kinds of step:

- **Elliptic curve step** (`step ecpp`). It gives a curve
  y^2 = x^3 + ax + b modulo n, the number of points m of that curve, a
  factor q of m, and a point (x, y) on the curve. If (m/q) times the point
  is not the identity and q times that result is the identity, and q is
  larger than (n^(1/4) + 1)^2, then n is prime when q is prime. This is the
  theorem of Goldwasser and Kilian as refined by Atkin and Morain.
Two parts of the library write certificates: the elliptic-curve proof, which
writes elliptic curve steps for a number the caller supplies, and
`construct_prime`, which builds a prime of a requested size and writes a chain
of Pocklington steps for it. The checker treats both the same way.

- **Pocklington step** (`step pocklington`). It gives a factor q of n - 1
  with (q + 1)^2 > n and a base a with a^(n-1) = 1 modulo n and
  gcd(a^((n-1)/q) - 1, n) = 1. Then every prime factor p of n has q dividing
  p - 1, so p > q, and only one such factor fits below n, so n is prime when
  q is prime.
- **Small step** (`step small`). It gives a number below 2^64 that the
  checker tests with the strong test to seven fixed bases, which is exact
  below 2^64.

### Grammar

The grammar uses Augmented Backus-Naur Form (ABNF), a standard way to write
the rules of a text format, as defined in Request for Comments (RFC) 5234,
with the case-sensitive strings of RFC 7405 (`%s"..."`). So `STEP ECPP` or `prime capacitor PRIMALITY
certificate` do not match. The text is a sequence of bytes, and every line,
the last one included, ends with one line feed (byte 0x0A).

```abnf
certificate      = title LF version LF number LF *comment-line
                   *(big-step *comment-line) small-step *comment-line
                   end-line
title            = %s"Prime Capacitor primality certificate"
version          = %s"version 1"
number           = %s"n " decimal
big-step         = ecpp-step / pocklington-step
ecpp-step        = %s"step ecpp" LF
                   field-n field-a field-b field-m field-q field-x field-y
pocklington-step = %s"step pocklington" LF field-n field-q field-a
small-step       = %s"step small" LF field-n
end-line         = %s"end" LF
field-n          = %s"n " decimal LF
field-a          = %s"a " decimal LF
field-b          = %s"b " decimal LF
field-m          = %s"m " decimal LF
field-q          = %s"q " decimal LF
field-x          = %s"x " decimal LF
field-y          = %s"y " decimal LF
comment-line     = "#" [*text-char visible-char] LF
text-char        = %x20-7E
visible-char     = %x21-7E
decimal          = "0" / (%x31-39 *%x30-39)
LF               = %x0A
```

Rules that the grammar does not express:

- A line has at most 5,000 bytes, not counting its line feed
  (`maximum_certificate_line_length`).
- A decimal number has at most 4,933 digits (`maximum_certificate_digits`),
  the most that a number of 16,384 bits has.
- The whole text has at most 33,554,432 bytes, which is 32 MiB
  (`maximum_certificate_bytes`).
- A comment cannot end with a space, so no line has trailing spaces. Comments
  appear only after the `n` line of the header and after a complete step,
  never inside a step and never after `end`. The checker ignores what they
  say.
- There is exactly one small step, and it is the last step. Nothing follows
  the `end` line, not even an empty line.

Prime Capacitor writes exactly one comment line, directly after the number
line: `# Written by Prime Capacitor` followed by a space and the library
version. It never writes host names, user names or paths.

### Order of the checks

The checker reports the first problem in the order below and stops. Two
checkers that follow this page therefore report the same problem and the same
line for any text. Line numbers start at 1, and line 0 means the whole text.

**Stage 1, size.** If the text has more than 33,554,432 bytes, the problem is
`too_large` at line 0. No byte is examined.

**Stage 2, lines and grammar, in one pass from the first line to the last.**
The text is split after each line feed. If the text does not end with a line
feed, the bytes after the last line feed form a final line without a line
feed. An empty text gives `wrong_header` at line 1. Each line gets these
tests in this order, and the first failure ends the check at that line:

1. More than 5,000 bytes: `line_too_long`.
2. A byte outside 0x20 to 0x7E: `bad_character`. This covers carriage
   returns, tabs, NUL bytes and every byte that is not ASCII.
3. It is the final line without a line feed: `missing_line_feed`.
4. The grammar state machine in the table below.

After the last line, if the machine has not accepted `end`, the problem is
`missing_end` at the line number one past the last line.

| State | Line | Result |
|---|---|---|
| TITLE | exactly the title | go to VERSION |
| TITLE | anything else | `wrong_header` |
| VERSION | exactly `version 1` | go to NUMBER |
| VERSION | `version ` followed by a decimal other than 1 | `unsupported_version` |
| VERSION | anything else | `wrong_header` |
| NUMBER | keyed number with key `n` (rule below) | go to BETWEEN |
| BETWEEN | a comment line | stay |
| BETWEEN | a line that starts with `#` and ends with a space | `unexpected_line` |
| BETWEEN, last step small | `end` | go to AFTER-END |
| BETWEEN, last step small | anything else | `unexpected_line` |
| BETWEEN, no step yet or last step not small | `step ecpp`, `step pocklington` or `step small` | go to FIELD of that kind |
| BETWEEN, no step yet or last step not small | `end` | `missing_small_step` |
| BETWEEN, no step yet or last step not small | anything else | `unexpected_line` |
| FIELD | keyed number with the next key of the kind: n, a, b, m, q, x, y for ecpp; n, q, a for pocklington; n for small | next field, or BETWEEN after the last |
| AFTER-END | any line | `text_after_end` |

The rule for a keyed number with key K: the line must start with K followed by
one space, or the problem is `unexpected_line`. The rest must match `decimal`,
or the problem is `bad_number`; this covers a sign, a leading zero, a space
and an empty number. The digit count must be at most 4,933, or the problem is
`number_too_large`.

Some consequences, as examples: a single line of 33 MiB gives `too_large`; a
line of 6,000 bytes that holds a tab gives `line_too_long`; a number of 4,934
digits gives `number_too_large`, but with a leading zero it gives
`bad_number`; an unknown step type gives `unexpected_line`; line endings of
carriage return and line feed give `bad_character` on line 1.

**Stage 3, work.** The work W is the sum, over the ecpp and pocklington steps,
of w^3, where w = ceil(d / 19) and d is the number of digits of the step's
`n` line. Nineteen digits is just under one 64-bit word, so w is about the
number of words of n. If W is more than 268,435,456 (2^28,
`maximum_certificate_work`), the problem is `too_much_work` at line 0. This
stage converts no number. Small steps cost nothing.

**Stage 4, conversion and cheap checks.** The checker converts the numbers to
integers. Every number has at most 4,933 digits, so it is below 2^16388, and
the conversion cannot fail after stage 2; if it does, the checker reports
`bad_number` on that line. Then, in this order:

1. If the caller gave n and it differs from the number line: `wrong_number`
   at line 3.
2. If the number line has more than 16,384 bits: `number_too_large` at line
   3.
3. If the number of steps is above the larger of 1 and the bit length of the
   number line: `too_many_steps`, at the line of the first step header beyond
   that count.
4. Each step in order, with the cheap checks of its table below, in table
   order.

**Stage 5, expensive checks.** Each step in order, from the first to the last,
with the expensive checks of its table. The first failure is reported.

If every stage passes, the certificate is valid, and the number it proves
prime is the number line.

### Checks of each step

"Line" is the line that a problem reports. "Link" is the number that the
step's n must equal: the number line for the first step, and the q of the
step before for every other step.

**Elliptic curve step (n, a, b, m, q, x, y).** Cheap checks, in this order:

| Check | Condition | Problem | Line |
|---|---|---|---|
| C1 | n equals the link | `wrong_number` | n |
| C2 | n has at most 16,384 bits | `number_too_large` | n |
| C3 | n is at least 2^64 | `value_out_of_range` | n |
| C4 | n modulo 6 is 1 or 5 | `not_coprime_to_6` | n |
| C5 | a < n, b < n, x < n and y < n, tested in that order | `value_out_of_range` | that field |
| C6 | 2 ≤ q < n | `value_out_of_range` | q |
| C7 | gcd((4a^3 + 27b^2) mod n, n) = 1 | `singular_curve` | a |
| C8 | y^2 = x^3 + ax + b modulo n | `point_not_on_curve` | x |
| C9 | (n + 1 - m)^2 ≤ 4n | `order_out_of_range` | m |
| C10 | q divides m | `q_does_not_divide_m` | q |
| C11 | m ≥ 2q | `q_too_large` | q |
| C12 | (q - 1)^2 > n and ((q - 1)^2 - n)^2 > 16nq | `q_too_small` | q |

Expensive checks, in this order:

| Check | Condition | Problem | Line |
|---|---|---|---|
| X1 | R = (m/q)P is computed by the rules below without a failure | `point_arithmetic_failed` | x |
| X2 | R is not the identity O | `point_order_wrong` | m |
| X3 | S = qR is computed by the rules below without a failure | `point_arithmetic_failed` | x |
| X4 | S is the identity O | `point_order_wrong` | q |

C12 holds exactly when q > (n^(1/4) + 1)^2, written with integers only. C3,
C9 and C11 together make every step shrink its number to below about half of
it, which bounds the number of steps.

**Pocklington step (n, q, a).** Cheap checks, in this order:

| Check | Condition | Problem | Line |
|---|---|---|---|
| P1 | n equals the link | `wrong_number` | n |
| P2 | n has at most 16,384 bits | `number_too_large` | n |
| P3 | n is at least 2^64 | `value_out_of_range` | n |
| P4 | n is odd | `pocklington_failed` | n |
| P5 | q ≥ 2, q divides n - 1, 2q ≤ n - 1 and (q + 1)^2 > n | `pocklington_failed` | q |
| P6 | 2 ≤ a ≤ n - 2 | `value_out_of_range` | a |

Expensive check: P7, a^(n-1) = 1 modulo n and
gcd((a^((n-1)/q) - 1) mod n, n) = 1, else `pocklington_failed` at line a.

**Small step (n).** Cheap checks, in this order. A small step has no
expensive checks, so stage 4 runs all three, the strong tests of S3
included.

| Check | Condition | Problem | Line |
|---|---|---|---|
| S1 | n equals the link | `wrong_number` | n |
| S2 | 2 ≤ n < 2^64 | `value_out_of_range` | n |
| S3 | n is 2 or 3, or n is odd and passes the strong test to each base in {2, 325, 9375, 28178, 450775, 9780504, 1795265022}, each reduced modulo n, skipping a base that is 0 modulo n | `small_step_not_prime` | n |

S3 is the convention of the Math::Prime::Util certificates. It is exact below
2^64 because of the computed list of base-2 strong pseudoprimes below 2^64 by
Feitsma and Galway, the same evidence as the library's fixed-base test.

### Arithmetic rules

Integers in a certificate are never negative, and the checker computes every
check in a form that cannot go negative:

- |n + 1 - m| as n + 1 - m when m ≤ n + 1, and as m - (n + 1) otherwise.
- (q - 1)^2 - n only after (q - 1)^2 > n holds, and q ≥ 2 is checked first.
- x2 - x1 modulo n as (x2 + n - x1) mod n, and y1 + y2 modulo n as
  (y1 + y2) mod n.
- a^e - 1 modulo n as (t + n - 1) mod n for t = a^e mod n.
- 4a^3 + 27b^2 is reduced modulo n before the greatest common divisor.

An arithmetic error during a check counts as the failure of that check, so no
text can make the checker stop with an exception other than running out of
memory.

### Point addition and scalar multiplication

Points are the identity O or pairs (x, y) with 0 ≤ x, y < n. The sum P + Q of
P = (x1, y1) and Q = (x2, y2) is:

1. If P = O, the sum is Q; if Q = O, the sum is P.
2. If x1 ≠ x2: d = (x2 + n - x1) mod n. If gcd(d, n) ≠ 1, the addition
   **fails**. Otherwise λ = (y2 - y1) · d^(-1) mod n.
3. If x1 = x2 and (y1 + y2) mod n = 0, the sum is O. This rule comes before
   doubling, so y1 = y2 = 0 gives O.
4. If x1 = x2 and y1 = y2: if gcd(2y1 mod n, n) ≠ 1, the addition **fails**;
   otherwise λ = (3x1^2 + a) · (2y1)^(-1) mod n.
5. Otherwise, with the same x and y values that are neither equal nor
   opposite, the addition **fails**.
6. x3 = λ^2 - x1 - x2 mod n and y3 = λ(x1 - x3) - y1 mod n.

The multiple kP for k ≥ 1 starts with R = O and, for each bit of k from the
most significant, sets R = R + R and then R = R + P when the bit is 1.
Projective formulas with a final test of the z coordinate are not allowed,
because they can let "O plus a point" become O and accept a false qR = O. For
a prime n no addition fails, so every checker that follows these rules
accepts the same valid certificates, and for a composite n the rules fix
which problem is reported.

### Work and time

Every elliptic curve and Pocklington step needs n of at least 2^64, and each
one shrinks its number to at most n/2 + √n + 1/2 (elliptic curve step) or
(n - 1)/2 (Pocklington step). For n of at least 2^64 this is below
n · (1/2 + 2^-31), so a valid chain from a number of b bits has at most
b - 63 large steps and one small step. The `too_many_steps` limit therefore
never rejects a valid certificate.

One elliptic curve step whose number has w words costs about w^3 work units:
m/q and q have about 64w bits together, each bit takes about 1.5 point
additions, and each addition is dominated by one modular inverse, whose cost
grows with w^2. A Pocklington step that passes evaluates two modular powers
and one greatest common divisor. The checker computes t = a^((n - 1)/q)
modulo n first, then t^q modulo n, which equals a^(n - 1) because q divides
n - 1. The two exponents together have about as many bits as n - 1, so the
step costs work of the same order as a single modular power with an exponent
as long as n. A step whose value t^q is not 1 stops there.

The work limit was measured on a 4-core cloud computer with the AVX-512 IFMA
(integer fused multiply-add) instructions (GCC 13.3, optimized build), with one elliptic curve step whose
cheap checks pass and whose expensive checks run to the end:

| Size of n | Digits | Work units | Time of the step | Time per unit | Time of 2^28 units |
|---:|---:|---:|---:|---:|---:|
| 2,048 bits | 617 | 35,937 | 0.126 s | 3.50 µs | 15.7 minutes |
| 4,096 bits | 1,233 | 274,625 | 0.591 s | 2.15 µs | 9.6 minutes |
| 8,192 bits | 2,466 | 2,197,000 | 3.04 s | 1.38 µs | 6.2 minutes |

The time per unit falls as the numbers grow, so steps of 2,048 bits and more
can use the whole limit in at most about 16 minutes. Smaller steps cost more
per unit, but there are few of them. The cheap checks C9 and C11 allow a q
of up to n/2 + √n + 1/2, so a step's q can have as many bits as its n when n
is within about 2√n of a power of two. That q is then just above half of
that power of two, so the q of the next step is at least one bit shorter. A
certificate therefore has at most two steps of each size. Two steps at
every size below 2,048 bits need only about 35 million units, and by the
growth of time with size in the table, those steps would take about three
minutes more. The worst case on that computer is therefore about 19 minutes,
which is below the 30 minutes that the design allowed, so the limit stays at
2^28 units. The checker counts work units and has no time limit of its own,
so every time here is an estimate for the computer that was measured. A typical valid certificate is far
below the limit: the prover's 2,048-bit certificates took 3.2 to 3.8 seconds
to check. The `test-primality-certificate` program repeats this measurement
with `--extended`.

A certificate that is not valid stops at its first failing check, so it can
cost at most the cheap checks of every step plus the expensive checks up to
that step.

### Changed certificates

The checker rejects any change to what a certificate proves, and any change
to a field that is not mathematically interchangeable. These changes are
interchangeable:

- **y replaced by n - y**, when y ≠ 0. This is the point -P, and
  (m/q)(-P) = -R ≠ O and q(-R) = O. The checker always accepts it.
- **x replaced by another root of X^3 + aX + (b - y^2) modulo n**, with the
  same y. The checker accepts it when (m/q) times the new point is not O, and
  otherwise rejects it with `point_order_wrong`. Both answers are correct.
  The project owner's wording says that this change is accepted; the format
  also allows `point_order_wrong` because the new point P' can have
  (m/q)P' = O, and then check X2 must reject it, because the theorem behind
  the step needs (m/q)P ≠ O.
- **The base a of a Pocklington step replaced by another value from 2 to
  n - 2.** For a prime n, a^(n-1) = 1 modulo n holds for every such a, and
  the gcd condition of P7 fails only when a^((n-1)/q) = 1 modulo n, which
  holds for a fraction 1/q of the bases. Almost every other base therefore
  proves the same statement. Such a change is accepted, or rejected only with
  `pocklington_failed`, and both are correct. A change that puts a outside 2
  to n - 2 is rejected with `value_out_of_range`. A change that also changes
  another field, such as swapping a with q, is not a change of a alone and is
  rejected.
- **Comment lines** may be added, removed or changed within the grammar. The
  checker ignores them.

### Committed certificates

`data/certificates/` holds certificates that the tests check on every build.
Each carries the license as comment lines after the number line, with "(C)"
instead of the copyright sign, which the grammar does not allow:

```text
# This file is part of Prime Capacitor.
# Copyright (C) 2026 Gabriel Mongefranco. Licensed under the GNU Free Documentation License v1.3 or later.
# See <https://www.gnu.org/licenses/fdl-1.3.html> and the README file for full license information.
```

- **`example.txt`**, a synthetic example: one elliptic curve step for the
  curve y^2 = x^3 + ax (b = 0), then one small step.

  ```text
  Prime Capacitor primality certificate
  version 1
  n 77482862946038708833
  (the three license lines)
  # Synthetic example: one elliptic curve step, then one small step.
  step ecpp
  n 77482862946038708833
  a 68229687828960331792
  b 0
  m 77482862942051566610
  q 45847847894705069
  x 47796118116459351577
  y 63916104924829601451
  step small
  n 45847847894705069
  end
  ```

- **`forged-composite.txt`**, a certificate for the composite number
  n = 234916529273020644337 = 59617 × 3940428556838161. It was built during
  the research for this format, and PARI/GP 2.19.1's `primecertisvalid`
  accepted the same curve, point and order. The checker must reject it with
  `point_arithmetic_failed` at line 13, the x line of its elliptic curve
  step. Every other check passes, and the small step for
  q = 3,940,428,556,530,637 is valid on its own.
- **`generated-*.txt`**, written by `tools/generate-test-certificates.py`:
  elliptic curve chains of 65 to 200 bits, Pocklington chains of 65 to 256
  bits, chains that mix both, and small steps.
- **`prover-256.txt`, `prover-512.txt` and `prover-1024.txt`**, written by
  `prove_prime_ecpp` with seed 1 for the largest primes below 2^256, 2^512
  and 2^1024. The checker must accept all three on every build. The tests
  also check that the prover still writes the same steps: for
  `prover-256.txt` on every build, and for the other two in the long tier.

### Problem names and messages

The checker and the command-line tool report each problem with a name, for
programs, and a sentence, for people. The tool adds "The certificate does not
prove that the number is prime."

| Name | Message |
|---|---|
| none | The certificate is valid. |
| too_large | The certificate is larger than 32 MiB, the most the checker reads. |
| line_too_long | A line is longer than 5,000 bytes. |
| bad_character | A line holds a byte that is not printable ASCII. Save the certificate with line feeds only, without tabs or carriage returns. |
| missing_line_feed | The last line does not end with a line feed. |
| wrong_header | The first two lines are not "Prime Capacitor primality certificate" and "version 1". |
| unsupported_version | The certificate uses a format version that this checker does not read. Use a checker that supports that version. |
| unexpected_line | A line is not allowed at this place in the certificate. |
| bad_number | A number is not written as plain decimal digits without a sign or leading zeros. |
| number_too_large | A number is larger than the checker accepts (16,384 bits, or 4,933 digits). |
| missing_small_step | The chain of steps does not end with a small step. |
| missing_end | The certificate does not end with the line "end". |
| text_after_end | There is text after the line "end". |
| too_much_work | Checking this certificate would take longer than the checker allows. |
| wrong_number | The certificate is for a different number, or a step does not continue from the step before it. |
| too_many_steps | The certificate has more steps than a valid one for this number can have. |
| value_out_of_range | A value is outside the range that its step allows. |
| not_coprime_to_6 | An elliptic curve step is for a number divisible by 2 or 3. |
| singular_curve | The curve of a step is singular for its number. |
| point_not_on_curve | The point of a step is not on its curve. |
| order_out_of_range | The curve order of a step is outside the range of Hasse's bound. |
| q_does_not_divide_m | q does not divide the curve order m. |
| q_too_large | The curve order m is less than twice q. |
| q_too_small | q is not larger than (n^(1/4) + 1)^2. |
| small_step_not_prime | The number of the small step is not prime. |
| pocklington_failed | A Pocklington step does not prove its number prime. |
| point_arithmetic_failed | The point arithmetic of a step needed an inverse that does not exist. |
| point_order_wrong | The point of a step does not have the order that the step claims. |

### Checker dependencies

The bundled command-line tool links to the library and calls its checker in
`src/certificate-check.cpp`. The checker implements its own proof checks
using public `BigInteger` operations, including `power_modulo` and `gcd`.
The CTest test `test-certificate-check-includes` checks the source for
allowed headers and forbidden text.

This format specifies the checks a separate implementation needs to perform.
A checker that implements those checks with its own arithmetic can verify a
certificate independently of the library. The C++ checker is the only
implementation included here.

### Conclusion

You can now read and write certificates of version 1, check them with
`prime-capacitor-check-certificate`, and build your own checker that gives
the same verdicts. The [how-to page](how-to/check-a-certificate.md) shows the
tool in use, and the [usage page](usage.md#primality-proofs-and-certificates)
shows the C++ and C functions.

### Additional resources

- [Checking a primality certificate](how-to/check-a-certificate.md)
- [Usage of the C++ library](usage.md#primality-proofs-and-certificates)
- [Architecture of the C++ library](architecture.md#proofs-for-large-numbers)
- [Research notes on primality proofs](research-factoring.md#primality-proofs-in-other-libraries)
- [RFC 5234: Augmented BNF for syntax specifications](https://www.rfc-editor.org/rfc/rfc5234)
- [RFC 7405: Case-sensitive string support in ABNF](https://www.rfc-editor.org/rfc/rfc7405)
- [Elliptic curves and primality proving](https://www.ams.org/journals/mcom/1993-61-203/S0025-5718-1993-1199989-X/):
  the paper by Atkin and Morain
- [PSP-2 and SPSP-2 below 2^64](http://www.janfeitsma.nl/math/psp2/index): the
  computed list of base-2 pseudoprimes by Feitsma and Galway

[Back to project README](../README.md)
