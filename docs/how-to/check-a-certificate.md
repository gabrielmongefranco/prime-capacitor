<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Checking a primality certificate with the command-line tool

[Back to project README](../../README.md)

This page shows how to make a primality certificate and check it with the
tool `prime-capacitor-check-certificate`. A certificate is a text file that
records the steps that prove a number is prime. The page is for anyone who
wants to keep or share a proof that a large number is prime.

### Before you start

Build the tool with the library. It is built by default when you build this
repository on its own. Run these commands from the repository folder:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The examples below use `build/bin/prime-capacitor-check-certificate`. With a
generator that builds several configurations, such as Visual Studio, use
`build/bin/Release/prime-capacitor-check-certificate`. On Windows, add `.exe`
to the program name. Run the tool with `--help` to see the usage.

The tool calls the library's checker, which uses the library's arithmetic to
verify each proof step. The [primality certificate format](../certificate-format.md)
gives you the rules to write a checker with its own arithmetic.

### Step 1: Get a certificate

`prove_prime_ecpp` writes a certificate when it proves a number prime. This
short C++ program writes the certificate of the largest prime below 2^512 to
a file:

```cpp
#include <fstream>
#include <iostream>

#include <prime-capacitor/prime-capacitor.hpp>

int main() {
    using prime_capacitor::BigInteger;
    const BigInteger n = *prime_capacitor::previous_prime(BigInteger::power_of_two(512));
    const prime_capacitor::EcppProof proof = prime_capacitor::prove_prime_ecpp(n);
    if (proof.result != prime_capacitor::ProofResult::prime) {
        std::cerr << "ECPP did not prove the number prime.\n";
        return 1;
    }
    std::ofstream("certificate.txt", std::ios::binary) << proof.certificate;
    return 0;
}
```

Write the file in binary mode, as above. The format allows line feeds only,
so a file saved with Windows line endings (a carriage return before each line
feed) is rejected.

The repository also holds certificates you can try:
`data/certificates/example.txt` is a short synthetic example, and
`data/certificates/prover-512.txt` is the certificate of the program above.

### Step 2: Check the certificate

Give the tool the file. When you know which number the certificate should
prove, also give the number with `--number`, so that a valid certificate for
some other number is not taken for one for yours.

```sh
build/bin/prime-capacitor-check-certificate data/certificates/example.txt
build/bin/prime-capacitor-check-certificate --number 77482862946038708833 data/certificates/example.txt
```

Each command prints:

```text
The certificate proves that this number is prime:
77482862946038708833
result=valid
```

To read the certificate from standard input, give `-` as the file name.

### Output

The tool writes its verdict to standard output. The first lines are for
people. The last line is for programs and starts with `result=`:

| Last line | Meaning |
|---|---|
| `result=valid` | The certificate proves that its number is prime, and that number is the one given with `--number`, if any. |
| `result=invalid problem=NAME line=LINE` | The certificate does not prove it. NAME is the first problem found, and LINE is its line in the file, or 0 for a problem with the whole file. |

For example, the forged certificate in the repository is rejected:

```sh
build/bin/prime-capacitor-check-certificate data/certificates/forged-composite.txt
```

```text
Line 13: The point arithmetic of a step needed an inverse that does not exist. The certificate does not prove that the number is prime.
result=invalid problem=point_arithmetic_failed line=13
```

The tool never copies bytes of the file or of the `--number` value to its
output. The only number it prints is the proven number of a valid
certificate, which it writes again in plain decimal digits from the checked
value. So it is safe to run on a file from someone you do not trust. The
[certificate format page](../certificate-format.md#problem-names-and-messages)
lists every problem name and the order in which the checks run.

### Exit codes

| Code | Meaning | What to do |
|---|---|---|
| 0 | The certificate proves that its number is prime. | Nothing. |
| 1 | The certificate was checked and does not prove it. | Read the problem and its line. Ask whoever made the certificate for a new one. |
| 2 | The command line has an error, or the file could not be read. | Check the options and the path, and run the tool again. |
| 3 | The check could not finish. The verdict could not be written, memory ran out, or the tool has a defect. | If you sent the output to a file or to another program, check that the disk has free space and that the other program is still reading. Otherwise free memory and run the tool again. If it happens again, report it as a GitHub issue. |

### Cost and limits

- A certificate may have at most 33,554,432 bytes (32 MiB). The tool reads one
  byte more than that, so that it can tell a file above the limit from a file
  at the limit. A file above the limit gets `too_large`, and the rest of it is
  not read.
- A line may have at most 5,000 bytes, and a number at most 4,933 digits,
  which allows numbers of up to 16,384 bits.
- The work of a certificate is limited. A certificate that needs more work
  than the limit allows gets `too_much_work` before any arithmetic. The limit
  counts units of arithmetic rather than seconds, so the tool has no time
  limit of its own. On the computer that the
  [format page](../certificate-format.md#work-and-time) measured, a
  certificate that uses the whole limit takes at most about 19 minutes, and
  that page gives the measured times for each size.
- On one core of a 4-core cloud computer, checking a certificate took about
  0.013 seconds at 256 bits, 0.07 seconds at 512 bits, 0.47 seconds at 1,024
  bits and 3.6 seconds at 2,048 bits.

### Conclusion

You can now make a certificate with `prove_prime_ecpp`, check it with
`prime-capacitor-check-certificate`, and read the verdict as a person or from
a script. To write your own checker, read the
[certificate format page](../certificate-format.md).

### Additional resources

- [Primality certificate format, version 1](../certificate-format.md)
- [Usage of the C++ library](../usage.md#primality-proofs-and-certificates)
- [Architecture of the C++ library](../architecture.md#certificates-and-the-checker)
- [Auditing public keys](audit-public-keys.md)

[Back to project README](../../README.md)
