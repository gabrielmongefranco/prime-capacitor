<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Prebuilt packages and supported targets

[Back to project README](../README.md)

Prime Capacitor publishes ready-made library packages, so you do not have to build it
yourself. This page lists the systems that have a package, says what is inside one, and
explains how each package is built and checked before it is published. It also says which
systems have no package and why, including what the library would need on an Arduino
board. If you only want to use a package, the
[install guide](how-to/install-a-prebuilt-package.md) is the shorter read.

### Targets with a package

Every target below gets two archives, one holding a static library and one holding a
shared library. That is ten archives per release, each with a SHA-256 checksum file
beside it.

| Target in the archive name | Systems it covers | Compiler | Checked by |
|---|---|---|---|
| `linux-x86_64` | Linux on 64-bit Intel and AMD processors, with GNU C library 2.34 or later | GCC 12 in a Debian 12 container | Running the smoke test on the build machine |
| `linux-aarch64` | Linux on 64-bit ARM, with GNU C library 2.34 or later, including Raspberry Pi 3, 4, 5 and Zero 2 W with a 64-bit system | GCC 12, cross-compiled from x86-64 | Running the smoke test under the QEMU emulator |
| `linux-armv7` | Linux on 32-bit ARM with hardware floating point and GNU C library 2.34 or later, including Raspberry Pi 2 and later with a 32-bit system | GCC 12, cross-compiled from x86-64 | Running the smoke test under the QEMU emulator |
| `macos-universal` | macOS 11 and later, on Apple silicon and on Intel, in one file | Apple Clang on the macOS runner | Running the smoke test, and confirming both processor families with `lipo` |
| `windows-x86_64` | Windows on x64 | The Microsoft compiler through Visual Studio | Running the smoke test on the build machine |

The three Linux packages were measured on the versions of the GNU C library they ask
for: the shared library asks for 2.32, and the two programs beside it ask for 2.34, so
2.34 is the floor for the package as a whole. Debian 12, Ubuntu 22.04 and Raspberry Pi
OS based on Debian 12 all meet it.

The two Linux ARM targets are what a Raspberry Pi needs. Choose by the system installed
on the board rather than by the kernel it booted, because a 32-bit Raspberry Pi OS can run
a 64-bit kernel, and `uname -m` then reports `aarch64` on a board whose programs and
libraries are all 32-bit. Run `dpkg --print-architecture` instead: `arm64` means
`linux-aarch64`, and `armhf` means `linux-armv7` on a Raspberry Pi 2 or later. The two
packages are built with different GNU compilers and load through different system
libraries, so the wrong one does not run at all.

### Contents of a package

Each archive unpacks into a single folder named after the archive. Nothing inside refers
to where the folder sits, so you can move it after unpacking.

| Folder | What is in it |
|---|---|
| `include/prime-capacitor/` | The headers for the C++ interface and the C interface |
| `lib/` | The library file, and on Windows the import library |
| `lib/cmake/PrimeCapacitor/` | The files `find_package(PrimeCapacitor)` reads |
| `lib/pkgconfig/` | The file `pkg-config` reads |
| `bin/` | `prime-capacitor-check-certificate` and `prime-capacitor-audit-keys`, and on Windows the shared library |
| `share/doc/prime-capacitor/` | `LICENSE`, `NOTICE` and the project README |

The library needs no third-party library at run time. On Linux and macOS it uses the C
library, the C++ runtime, the math library, and the thread library.

### Static and shared

The two archives for a target hold the same code and differ only in how your program
takes it in.

| | Static archive | Shared archive |
|---|---|---|
| Your program after linking | Carries the library inside it | Loads the library file at startup |
| Extra files to ship | None | The library file |
| Suits | Most programs, and anything you hand to someone else | Callers that load a library by name, such as Python through `ctypes` |
| File in `lib/` | `libprime-capacitor.a`, or `prime-capacitor.lib` on Windows | `libprime-capacitor.so`, `libprime-capacitor.dylib`, or `prime-capacitor.dll` in `bin/` |

When you are unsure, take the static archive.

### Replacing a shared library

The shared library carries the version number 0 in its name, and it keeps that number for
every 0.x release. That number is the only promise a program gets at load time, and while
the project is at 0.x there is no promise behind it: a minor release may change the size
or the layout of a C++ type such as `FactorOptions`, which a program built against an
earlier 0.x copy would read wrongly, with no error from the linker. Version 0.6.0 does
exactly that, by adding a field to `FactorOptions`.

Version 0.6.0 also adds a field to the C struct `pc_factor_options`, for the same
feature. Nothing depends on that layout yet, so the field was added now rather than left
for 1.0.0, and the struct gained a `struct_size` field at the same time. From 0.6.0 on,
`pc_factor_options_default` writes the size of the struct it filled in, and
`pc_factor_decimal` refuses a size it does not know with `PC_INVALID_ARGUMENT`. A later
version can then add a field without any program reading the wrong bytes.

So, until version 1.0.0, rebuild your program against the headers of the shared library
you install. A C program built against 0.5.0 must be rebuilt for 0.6.0 if it factors
large numbers; nothing else in `prime-capacitor.h` moved.

### Build and check of a package

One script does the whole job for a target. The workflow calls it once per target and
link kind, and adds only a few checks of its own, listed after the steps:

```sh
packaging/build-package.sh --target linux-x86_64 --link static
```

It runs these steps, and stops at the first failure:

1. Empty the build folder. Everything in it goes, so the script first refuses a folder
   that holds the repository and a folder holding files it did not create. It leaves a
   file named `.prime-capacitor-build` behind, which says what the folder is for and
   names the folder itself, and that file is how a later run knows the folder is its
   own. Delete it, and the folder is no longer one the scripts will empty.
2. Configure and build an optimized library, with the tools, and with no test or
   benchmark programs.
3. Install the result into a staging folder, with one `lib` folder on every system so
   that the archive is the same shape everywhere.
4. Run the certificate checker from the staging folder on the example certificate. A
   program in the package is the only file that has to find the shared library on its
   own, so this step proves the package records where the library sits.
5. Configure the consumer project in `packaging/smoke-test/` against the staging folder,
   through `find_package`, exactly as another project would.
6. Build a C++ program and a C program against it, and run both. The C program is there
   because a C caller must be able to link a C++ library without naming the C++ runtime.
7. Configure and run a second consumer project that is written only in C. A project with
   no C++ of its own cannot pick the C++ runtime the static library needs, so this proves
   the package names that runtime itself.
8. Compile the C program again with the flags pkg-config reports, and run it again. This
   step runs only where all four of its conditions hold: the build is not a cross build,
   the system is not Windows, and both `pkg-config` and a `cc` compiler are on the path.
   So it is skipped for the two ARM targets, whose programs cannot run on the build
   machine, on Windows, where the runner's `pkg-config` is a different program of the
   same name, and on any machine missing one of the two commands.
9. Write the archive and its SHA-256 checksum.

The workflow adds two checks around the script. On Linux it prints the oldest C library
each file in the package can run against, and on macOS it confirms with `lipo` that the
library really holds both processor families.

Before any of that, the workflow runs `packaging/check-packaging-scripts.sh`, which checks
how the scripts read the names you give them: the compiler flags reported for a folder
whose path holds spaces and parentheses, a build folder whose name begins with a hyphen, a
relative build folder name read while `CDPATH` is set, and a target name that is a path
rather than a name. It builds no library and takes a few
seconds, so you can run it yourself after changing a packaging script.

The smoke test checks that the library reports the version its package claims, and then
checks answers it knows: 97 is prime, 91 is not, the next prime after 7 is 11, there are
25 primes up to 100, the 1,000th prime is 7,919, the next prime after 2^128 is
2^128 + 51, and 600851475143 is 71 times 839 times 1471 times 6857. The part written in
C also builds a certified order and factors with it, so the package is checked to export
everything a C program needs for that option.

You can run the same script on your own computer. It writes into `build/` and
`packages/`, and both are left out of version control. Pass `--build-directory` only for
a folder you are happy to lose, because the script empties it before every build. Do not
name `build/` itself if you keep your own build of the library there.

### Publication of a release

Pushing a tag that starts with `v`, such as `v0.5.0`, publishes a release. The workflow
first checks that the tag matches the version in `CMakeLists.txt` and stops if they
disagree, then builds and checks every package, and finally attaches the ten archives and
their checksum files to the release. `CMakeLists.txt` is the one place that states the
version number, and `pc_version_string()` reports the same value from inside the library.

The packages are not rebuilt for every change. Ten builds, four of them cross-compiled
and checked under an emulator, take far longer than the test workflow that guards each
change, so they run only for a release or when someone asks for them. The four are the
static and the shared build of each of the two Linux ARM targets. Start the Packages
workflow by hand from the Actions page of the repository to build and check all ten and
keep them as workflow artifacts, without publishing anything. That is the check to run
after you change something a package contains, and before you tag a release.

A pull request that touches one of those files builds a single package instead, the static
library for Linux on x86-64, and runs every check in the list above on it. It takes a few
minutes and catches a mistake in the packaging script or the package files without
building all ten.

### Systems without a package

| System | Reason |
|---|---|
| Android | The library cross-compiles with the Android toolkit, but nothing in the workflow can run the result, and no package is published without a smoke test |
| Windows on ARM | Same reason: the build is possible, running the result is not |
| Raspberry Pi 1, and the original Pi Zero | Those boards are ARMv6, and the 32-bit package is built for ARMv7 |
| 32-bit Intel and AMD | The test workflow builds and tests a 32-bit program on every pull request, so the configuration works, but no one has asked for a package |
| Microcontrollers | See the next section |

Any of these can be built from source. The steps are in the
[install guide](how-to/install-a-prebuilt-package.md).

### Arduino boards and other microcontrollers

Prime Capacitor was written for computers, and two of its needs rule out most Arduino
boards. These are properties of the library, not opinions:

- **It needs C++ exceptions.** The library reports every bad input by throwing, in more
  than two hundred places. Compiling it with `-fno-exceptions` fails outright, and most
  Arduino cores compile with that setting.
- **It needs a heap.** Large numbers live in `std::vector`, and the size depends on the
  number, so the memory cannot be set aside in advance.

Those are the blocking ones. The size is the second question, and a job in the packaging
workflow answers it by compiling the library for a microcontroller with the bare-metal ARM
compiler and measuring the result. Run the same measurement yourself:

```sh
packaging/measure-embedded-size.sh cortex-m7 fpv5-d16
```

It takes a processor name and a floating-point unit name, each a plain name that the
compiler accepts, and it builds in `build/embedded-<processor>`. That folder is emptied
first, under the same rules as the packaging script above.

Read the numbers below as an upper bound on the library, not as the size of a finished
program. They are the total of every object file in the library archive, measured on
2026-12-06 with the bare-metal GNU ARM compiler, in a build optimized for size and with
threads turned off. Nothing was linked, so nothing was dropped.

| Processor | Code and constants, all object files | Reserved memory, all object files |
|---|---|---|
| Cortex-M7, the processor in the largest boards | 1,027,808 bytes, about 1.0 MB | 78,491 bytes, about 77 KB |
| Cortex-M4, the processor in the mid-sized boards | 1,028,330 bytes, about 1.0 MB | 78,491 bytes, about 77 KB |

A real program would differ in both directions. A linker keeps only the parts a program
actually calls, so a program that uses a corner of the library would be smaller, and how
much smaller depends entirely on which corner. Against that, the figures count the library
alone: the C++ standard library, the board's startup code, its linker script, the rest of
the firmware and the heap that large numbers need are all on top. Most of the total is one
table, the class polynomials the elliptic curve proof uses, which take about two thirds of
it; a program that never proves a large prime would leave that table behind. That share is
also why the table has not grown: raising it to class number 29 would add about 4.3 MB,
which every package would carry.

So treat the table as a ceiling and the two needs above as the real answer. Even at the
ceiling the comparison is stark. The 8-bit boards, such as the Uno R3 and the original
Nano, are out of reach twice over: their compiler ships no C++ standard library, and they
have kilobytes of memory rather than megabytes. Among the 32-bit boards, only the largest
have program memory in this range at all, and every one of them would still need its core
rebuilt with exceptions turned on, which is the blocking need and not a size question.
Prime Capacitor therefore does not claim Arduino support, and no Arduino package is
published. If you want to try it on a board with megabytes of flash and external memory,
the toolchain file in `packaging/toolchains/bare-metal-arm.cmake` is the starting point,
and a linked firmware image for your own board is the only way to learn its real size.

### Conclusion

You now know which systems have a package, what each one holds, and how it was checked
before it reached you. Go to the [install guide](how-to/install-a-prebuilt-package.md) to
use one, or to the [verification page](verification.md) for the rest of the checks behind
the library.

### Additional resources

- [Installing a prebuilt package](how-to/install-a-prebuilt-package.md)
- [Usage of the C++ library](usage.md)
- [Verification and benchmarks](verification.md)
- [Releases of Prime Capacitor](https://github.com/gabrielmongefranco/prime-capacitor/releases)

[Back to project README](../README.md)
