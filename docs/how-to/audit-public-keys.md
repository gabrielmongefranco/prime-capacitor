<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Auditing public keys with the command-line tool

[Back to project README](../../README.md)

This page shows how to check public keys for known weaknesses with the tool
`prime-capacitor-audit-keys`. The tool works on public moduli, the large
numbers behind public-key cryptography based on the hardness of factoring. You
will learn the input format, how to pull a modulus out of a key or certificate
with OpenSSL, the options, the output and exit codes, what each check finds,
and how long the checks take. It is for anyone who looks after a set of keys or
certificates and wants to find the weak ones.

### Before you start

The tool reads public moduli only. A public modulus is the product of two
primes, the large number in a public key or certificate. The tool never needs
a private key, so never give it one, or any other secret value. The library
does not run in constant time, so someone who measures how long a check takes
could learn a secret value that it works on.

Build the tool with the library. It is built by default when you build this
repository on its own. Run these commands from the repository folder:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The examples below use `build/bin/prime-capacitor-audit-keys`. With a generator
that builds several configurations, such as Visual Studio, use
`build/bin/Release/prime-capacitor-audit-keys`. On Windows, add `.exe` to the
program name. Run the tool with `--help` to see every option.

### Step 1: Write the moduli to a file

The input is plain text with one modulus on each line.

- Write a modulus in decimal digits, such as `1000036000099`, or as `0x` or
  `0X` followed by hexadecimal digits, such as `0xE8D6CA6163`, which is the
  same number. Upper and lower case hexadecimal digits both work.
- Spaces and tabs around the number are allowed. Nothing else is: no sign, no
  spaces or separators inside the number, and no `Modulus=` in front.
- Blank lines and lines that start with `#` are skipped, so you can add notes.
- Files with Windows line endings work.
- A line can have at most 8,192 bytes, a modulus at most 16,384 bits, and the
  input at most 1,048,576 moduli and 134,217,728 bytes (128 MiB).
- A modulus must be at least 3.

The tool does not read PEM files (Privacy-Enhanced Mail, the text format
that starts with `-----BEGIN`) or DER files (Distinguished Encoding Rules, the
binary format). Step 2 shows how to get the modulus out of them.

### Step 2: Extract moduli with OpenSSL

OpenSSL prints the modulus of a public key or a certificate in hexadecimal.
These commands were tested with OpenSSL 3.0.13 on Linux, on a key and
certificates made for the test. The file names are examples.

1. For a public key in a PEM file, which starts with
   `-----BEGIN PUBLIC KEY-----`:

   ```sh
   openssl rsa -pubin -in public-key.pem -noout -modulus
   ```

   With OpenSSL 3.0.13, the same command also read a key that starts with
   `-----BEGIN RSA PUBLIC KEY-----`.

2. For a certificate in a PEM file, which starts with
   `-----BEGIN CERTIFICATE-----`:

   ```sh
   openssl x509 -in certificate.pem -noout -modulus
   ```

3. For a file in the binary DER format, add `-inform DER` to either command:

   ```sh
   openssl x509 -inform DER -in certificate.der -noout -modulus
   ```

Each command prints one line that starts with `Modulus=`, followed by
hexadecimal digits. Write `0x` in place of `Modulus=` to make a line that the
tool reads:

```sh
modulus="$(openssl x509 -in certificate.pem -noout -modulus)" &&
    printf '0x%s\n' "${modulus#Modulus=}" > moduli.txt
```

Keep the `&&`. A pipeline into `sed` would report success and overwrite
`moduli.txt` with nothing when OpenSSL cannot read the certificate. Here the
file is written only after OpenSSL succeeds. A certificate whose key has no
modulus, such as an elliptic curve key, is read without error, and OpenSSL
prints `Modulus=No modulus for this public key type`. That text is not a
modulus, so check what the command wrote before you audit it. The script below
handles that case for you.

To collect the moduli of every certificate in a folder, save this script as
`collect-moduli.sh` and run it with `sh collect-moduli.sh` from the folder that
holds `certificates/`:

```sh
#!/bin/sh
set -eu

partial="$(mktemp)"
trap 'rm -f "$partial"' EXIT

for file in certificates/*.pem; do
    if ! printed="$(openssl x509 -in "$file" -noout -modulus)"; then
        printf 'Stopped: could not read the certificate %s. The message above says why.\n' "$file" >&2
        exit 1
    fi
    modulus="${printed#Modulus=}"
    case "$modulus" in
        'No modulus for this public key type')
            printf 'Skipped %s, because its key type has no modulus.\n' "$file" >&2
            ;;
        '' | *[!0-9A-F]*)
            printf 'Stopped: unexpected output for %s. Check that file by hand.\n' "$file" >&2
            exit 1
            ;;
        *)
            printf '0x%s\n' "$modulus" >> "$partial"
            ;;
    esac
done

mv "$partial" moduli.txt
```

The script checks each certificate on its own instead of filtering the output of
the whole loop, because a filter hides a certificate that OpenSSL could not
read. The run stops with status 1 for a file that OpenSSL refuses, and also for
output that the script does not recognize. That matters because the
shared-prime check compares only the moduli it receives, so one missing modulus
can hide a prime that two keys share. The script writes to a temporary file and
renames it to `moduli.txt` only after the last certificate, so a run that stops
leaves the earlier `moduli.txt` untouched and writes no partial file.

A certificate whose key has no modulus, such as an elliptic curve key, is a
different case. OpenSSL reads it and prints
`Modulus=No modulus for this public key type`, so the script names the file it
skipped and goes on. If every certificate in the folder is skipped, the run
ends with status 0 and writes an empty `moduli.txt`; the audit tool then
reports that the input holds no moduli and exits with status 2. The run stops
with status 1 when the folder holds no `.pem` file, because OpenSSL is then
asked to read a file name that does not exist.

Use the public key or the certificate. Both hold the modulus, so you never need
to open a private key file for the audit.

### Step 3: Run the audit

Pass the file to the tool:

```sh
build/bin/prime-capacitor-audit-keys moduli.txt
```

Without a file, or with `-` in its place, the tool reads standard input, so you
can also send one modulus straight to it:

```sh
modulus="$(openssl x509 -in certificate.pem -noout -modulus)" &&
    printf '0x%s\n' "${modulus#Modulus=}" | build/bin/prime-capacitor-audit-keys -
```

The repository has a file of synthetic moduli, `tools/audit-keys-example.txt`,
with one group each for shared primes, close primes, the fingerprint of ROCA (the
weakness named after the paper "The Return of Coppersmith's Attack"), and
a modulus that appears twice, plus two moduli with no finding. Each modulus has
512 bits, which is far too small for real use, and belongs to no real key. This
run shows the real output:

```sh
build/bin/prime-capacitor-audit-keys tools/audit-keys-example.txt
```

```text
# prime-capacitor-audit-keys output version 1
modulus line=36 bits=512 findings=1
finding line=36 check=shared_prime factor_bits=256 related_lines=37
modulus line=37 bits=512 findings=1
finding line=37 check=shared_prime factor_bits=256 related_lines=36
modulus line=41 bits=512 findings=1
finding line=41 check=close_primes factor_bits=256
modulus line=46 bits=512 findings=1
finding line=46 check=roca_fingerprint
modulus line=49 bits=512 findings=1
finding line=49 check=duplicate_modulus related_lines=55
modulus line=50 bits=512 findings=0
modulus line=51 bits=512 findings=0
modulus line=55 bits=512 findings=1
finding line=55 check=duplicate_modulus related_lines=49
summary moduli=8 weak=4 findings=6
Checked 8 moduli. 4 have a weakness: shared_prime 2, close_primes 1, roca_fingerprint 1.
Weak moduli are on lines 36, 37, 41, 46.
2 moduli appear more than once in the input.
Finding nothing does not prove that a key is safe, because the tool checks only the weaknesses listed in --help.
```

The last four lines go to standard error. The tool exited with code 1, because
it found a weakness.

### Output

Standard output gets one record on each line, made of `key=value` fields, so
other programs can read it.

| Record | Fields |
|---|---|
| `# prime-capacitor-audit-keys output version 1` | The first line. It names the format of the records. |
| `modulus` | `line`: the line of the input. `bits`: the size of the modulus. `findings`: the number of findings for it. |
| `finding` | `line` and `check`: the line of the modulus and the name of the check. The fields below appear only when they apply. |
| `summary` | `moduli`: the number of moduli read. `weak`: the number of weak moduli. `findings`: the number of findings. |

A `finding` record can also have these fields.

| Field | Meaning |
|---|---|
| `factor_bits` | The size in bits of a factor that the check found |
| `related_lines` | Up to 10 other lines: the other copies of a repeated modulus, or moduli that share a prime with this one |
| `more_related_lines=yes` | More lines are related than `related_lines` lists |
| `factor` | The factor itself, in hexadecimal. It appears only with `--show-factors`. |

A factor in a finding is a divisor of the modulus above 1 and below the modulus
itself. It is not always prime, so check it before you treat it as one of the
two primes of the key.

A modulus is weak when it has a finding other than `duplicate_modulus`. Unless
you give `--quiet`, a short summary for people goes to standard error. It lists
the lines of up to 20 weak moduli and counts the rest.

> **Warning:** a factor of a public modulus reveals its private key. Keep the
> output of `--show-factors` as secret as the private keys themselves.

### Exit codes

| Code | Meaning |
|---|---|
| 0 | The audit ran and found no weakness. |
| 1 | The audit ran and found at least one weakness. |
| 2 | The command line or the input has an error. Nothing was audited. |
| 3 | The audit could not finish, for example because the computer ran out of memory or the results could not be written. |

When the input has errors, the tool audits nothing. It prints a message for
each of the first 100 bad lines, then one more line that counts the bad lines it
left out, such as `and 1 more errors`. A message gives the position and value of
a byte that is not allowed, and never repeats the text of the line. For example,
a line that holds
`Modulus=No modulus for this public key type` after `0x` gives:

```text
Error: line 3: Byte 3 of the line has the value 0x4E, which is not allowed in a modulus. Write each modulus as decimal digits, or as 0x followed by hexadecimal digits, with nothing else on the line.
Nothing was audited, because the input has errors. Fix the lines above and run the tool again.
```

### Checks

The table lists the checks in the order in which their findings appear in the
output. Finding nothing does not prove that a key is safe, because the tool
checks only these weaknesses.

| Check | What it finds |
|---|---|
| `duplicate_modulus` | The same modulus appears more than once. This alone does not count as a weakness. The later checks run once, on the first copy, and every copy gets the same findings. |
| `small_factor` | A prime factor up to the trial division bound, 65,536 by default. Any composite modulus below 2^64 gets this finding, because it is factored completely. |
| `not_proven_composite` | The modulus is prime, or it passed the strong probable-prime test to base 2. Moduli of more than 8,192 bits are not tested. Almost every product of two primes fails that test, but a few pass it, so this can also mark a valid modulus, such as 769,602,407,941 * 1,539,204,815,881 = 1,184,575,732,616,401,157,311,021. |
| `shared_prime` | The modulus has a factor in common with another modulus in the input. Batch greatest common divisors find it, by the method of Heninger, Durumeric, Wustrow, and Halderman, "Mining Your Ps and Qs" (USENIX Security 2012). The factor of the finding is that greatest common divisor, when it is below the modulus. It is a multiple of every prime the two moduli share, so it can be composite. The inputs 105 and 165 give 15. Keys made by a device with too little randomness can share a prime, and a shared prime reveals both private keys. |
| `close_primes` | The modulus splits into two factors near its square root, close enough together for Fermat's method or the exponent window to find them. They are not the largest divisors of the modulus. The factor of the finding is a divisor of the modulus and is not always a prime. The check returns the square root of a perfect square, so the input 81 gives 9. Fermat's method finds n = p * q when the difference q - p is below about sqrt(8 * steps) * n^(1/4). The exponent window finds them when the difference is below 2^(W/2 + 1) * n^(1/4), for a window of W bits. Böck found such keys in real devices, as "Fermat Factorization in the Wild" (CVE-2022-26320, its number in the Common Vulnerabilities and Exposures list) describes. |
| `p_minus_1`, `p_plus_1`, `ecm` | A factor found by Pollard's p - 1 method, Williams' p + 1 method, or the elliptic curve method. These run only when you give them bounds, and only on odd moduli that no earlier check found a factor of. |
| `roca_fingerprint` | The fingerprint of the ROCA weakness (CVE-2017-15361), for moduli of 512 bits or more. A widely used public-key library made each prime from a power of 65537 modulo a product of small primes, as Nemec and others describe in "The Return of Coppersmith's Attack" (ACM CCS 2017). The test is exact. It checks whether some exponent a makes the modulus congruent to 65537^a modulo the product of the primes from 2 to 167. |

The [research page](../research-factoring.md#parameters-of-the-roca-fingerprint)
explains the value from the ROCA paper that the library checks when it builds
its tables.

### Options

| Option | Effect |
|---|---|
| `--small-factor-bound B` | Trial division by the primes up to B, from 2 to 16,777,216, or 0 to turn it off. The default is 65,536. |
| `--fermat-steps S` | Steps of Fermat's method, from 0 (off) to 4,294,967,296. The default is 1,048,576. |
| `--exponent-window-bits W` | The size of the exponent window, from 0 (off) to 40. The default is 24. It takes 2^(ceil(W/2) + 4) bytes of memory, where ceil(W/2) is W/2 rounded up: 16 MiB at 39 or 40 bits. |
| `--p-minus-1 B1[,B2]` | Runs Pollard's p - 1 method with these bounds. |
| `--p-plus-1 B1[,B2[,SEEDS]]` | Runs Williams' p + 1 method with these bounds and 1 to 10 starting values. The default is 3. |
| `--ecm B1,B2,CURVES` | Runs the elliptic curve method on CURVES curves. All three values are required. |
| `--no-shared-prime-check` | Skips the batch greatest common divisors. |
| `--no-roca-check` | Skips the ROCA fingerprint. |
| `--no-primality-check` | Skips the test that shows that a modulus is composite. |
| `--show-factors` | Also prints each factor found, in hexadecimal. |
| `--progress` | Prints progress to standard error, at most once a second, and once more each time a check finishes. A short run therefore still prints one line for each check it ran. |
| `--quiet` | Does not print the summary for people. |
| `--help` | Shows the help. |

For the three searches, B1 must be at least 2, and B1 and B2 below
1,099,540,988,100. A search has no second stage when B2 is at most B1. You can
leave B2 out of `--p-minus-1` and `--p-plus-1`, which means the same as writing
0, but `--ecm` needs all three values. Write `--ecm 11000,0,2` for two curves
with no second stage. Write every number in digits only, with commas between the
values. For example, this run adds the three searches with the bounds that the
time table below uses:

```sh
build/bin/prime-capacitor-audit-keys --p-minus-1 100000,10000000 --p-plus-1 100000,10000000,3 --ecm 11000,1900000,2 moduli.txt
```

### Cost and limits

The times below come from the comments in `include/prime-capacitor/key-audit.hpp`.
They were measured on 2026-11-30 on one core of a 2026 Intel Xeon processor with
the AVX-512 IFMA instructions, in a Release build with GCC 13.3. Your times will
differ.

| Work | Time |
|---|---|
| The default checks of one 2,048-bit modulus | About 0.03 seconds |
| The default checks of one 4,096-bit modulus | About 0.07 seconds |
| The default checks of one random odd number of 8,192 bits, or of 16,384 bits | About 0.3 seconds, or 1.2 to 1.3 seconds |
| Batch greatest common divisors of 1,000 moduli of 2,048 bits | About 1 second |
| The same for 10,000 moduli | 37 seconds, with a peak of 89 MiB of memory |
| The same for 32,768 moduli | 237 seconds, with 317 MiB |
| The same for 131,072 moduli, the most bits one run accepts | 2,147 seconds (36 minutes), with 1,336 MiB |
| `--fermat-steps 1048576` on one 2,048-bit modulus | 0.021 seconds |
| `--exponent-window-bits` 24, 32, or 40 on one 2,048-bit modulus | 0.006, 0.07, or 1.6 seconds |
| `--p-minus-1 100000,10000000` on one 2,048-bit modulus | 0.63 seconds |
| `--p-plus-1 100000,10000000,3` on one 2,048-bit modulus | 2.1 seconds |
| One curve of `--ecm` with B1 = 11,000 on one 2,048-bit modulus | 0.14 seconds without a second stage, and 0.25 seconds with B2 = 1,900,000 |

- The batch greatest common divisors take longer when many moduli share primes
  in a chain, such as p1 * p2, p2 * p3, p3 * p4, and so on. A chain took 6 to
  7.5 times as long as the same number of moduli that share nothing.
- The moduli of one run may have at most 2^28 bits in all, such as 131,072
  moduli of 2,048 bits. That keeps the batch greatest common divisors under
  about an hour and 2 GB of memory on such a computer. For a larger set, split
  the moduli into files, and audit every pair of files together as one input.
  Auditing each file alone is not enough, because two moduli in different files
  that share a prime look normal on their own, so neither file reports them.
- Size the files so that any pair of them fits every limit of one run, not the
  bit limit alone. One run accepts at most 1,048,576 moduli, 2^28 bits in all,
  and 134,217,728 bytes (128 MiB) of input, so give each file at most half of
  each of those three, and count the bytes that joining two files adds. Short
  moduli reach the count limit first. Two files of 600,000 lines that each hold
  the modulus 15 stay far below half the bit limit, but together they hold more
  than 1,048,576 moduli, so the tool stops at line 1,048,577 and exits with
  code 2.
- That limit does not bound the checks of single moduli. At the limit, with the
  default options, they add about 1 hour for 131,072 moduli of 2,048 bits, about
  3 hours for 32,768 moduli of 8,192 bits, and about 6 hours for 16,384 moduli of
  16,384 bits.
- The searches you turn on add their own time for each modulus, as the table
  shows.

### Conclusion

You can now pull moduli out of public keys and certificates, run the audit, and
read its records and exit code. To run the same checks from your own C++
program, read the [key audit section of the usage page](../usage.md#public-key-audit).
To see how the checks work inside the library, read the
[architecture page](../architecture.md#public-key-audit).

### Additional resources

- [Key audit section of the usage page](../usage.md#public-key-audit)
- [Architecture of the C++ library](../architecture.md#public-key-audit)
- [Research on factoring](../research-factoring.md#parameters-of-the-roca-fingerprint)
- [Verification and benchmarks](../verification.md#automated-tests)
- [Documentation index](../README.md)
- [The Return of Coppersmith's Attack: Practical Factorization of Widely Used RSA Moduli](https://crocs.fi.muni.cz/_media/public/papers/nemec_roca_ccs17_preprint.pdf):
  the ROCA paper by Nemec, Sys, Svenda, Klinec, and Matyas, ACM CCS 2017.
- [Mining Your Ps and Qs](https://factorable.net/paper.html): the 2012 study of
  public keys that share primes, whose batch method the tool uses.
- [Fermat Factorization in the Wild](https://eprint.iacr.org/2023/026): Böck's
  report on keys with primes that are too close together.
- [openssl-rsa manual page](https://docs.openssl.org/3.0/man1/openssl-rsa/)
- [openssl-x509 manual page](https://docs.openssl.org/3.0/man1/openssl-x509/)

[Back to project README](../../README.md)
