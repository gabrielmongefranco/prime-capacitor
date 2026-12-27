<!--
This file is part of Prime Capacitor
Copyright © 2026 Gabriel Mongefranco
Licensed under the GNU Free Documentation License v1.3 or later.
See <https://www.gnu.org/licenses/fdl-1.3.html>. See README for full license information.
-->

# Prime Capacitor

## Installation of a prebuilt package

[Back to project README](../../README.md)

You do not have to build Prime Capacitor from source. Each release carries ready-made
archives for Linux, macOS and Windows. This page shows you how to pick one, check that
it arrived intact, unpack it, and call the library from your own program. It is for
anyone who wants to use the library rather than work on it.

### Choice of archive

Open the [releases page](https://github.com/gabrielmongefranco/prime-capacitor/releases)
and look for the archive whose name matches your system. Packages are published from
version 0.5.0 on. Names follow the pattern
`prime-capacitor-<version>-<system>-<link>.tar.gz`, and `.zip` on Windows.

| Your system | Archive name holds |
|---|---|
| Linux on a 64-bit Intel or AMD processor | `linux-x86_64` |
| Linux on 64-bit ARM, such as Raspberry Pi 3, 4, 5 or Zero 2 W with a 64-bit system | `linux-aarch64` |
| Linux on 32-bit ARM, such as Raspberry Pi 2 or later with a 32-bit system | `linux-armv7` |
| macOS 11 or later, Apple silicon or Intel | `macos-universal` |
| Windows 10 or later on a 64-bit processor | `windows-x86_64` |

Every system has two archives, and the last part of the name tells you which is which.

- **`static`** puts the library straight into your program. Your program then needs no
  extra file at run time. Choose this one if you are unsure.
- **`shared`** keeps the library in its own file. Your program loads it when it starts,
  so the file has to travel with the program. Choose this one if you call the library
  from a language that loads libraries by name, such as Python.

The [packaging page](../packaging.md) says what each target covers and what it does not.

### Steps

1. Download the archive and the matching `.sha256` file.
2. Check that the download is intact. On Linux run `sha256sum --check`, on macOS run
   `shasum --algorithm 256 --check`, and on Windows run
   `certutil -hashfile <archive> SHA256` and compare the two lines yourself.

   ```sh
   sha256sum --check prime-capacitor-0.5.0-linux-x86_64-static.tar.gz.sha256
   ```

3. Unpack it. Every archive holds one folder named after the archive.

   ```sh
   tar -xzf prime-capacitor-0.5.0-linux-x86_64-static.tar.gz
   ```

4. Put the folder wherever you keep libraries. Nothing inside it depends on where it
   sits, so you can move it later.

### Contents of the folder

| Folder | What is in it |
|---|---|
| `include/prime-capacitor/` | The headers for the C++ and the C interface |
| `lib/` | The library file |
| `lib/cmake/PrimeCapacitor/` | The files that `find_package` reads |
| `lib/pkgconfig/` | The file that `pkg-config` reads |
| `bin/` | Two programs: `prime-capacitor-check-certificate` and `prime-capacitor-audit-keys` |
| `share/doc/prime-capacitor/` | The license texts and the project README |

On Windows the shared archive puts the `.dll` in `bin/` and the import library in `lib/`.

### Upgrading from an earlier package

Rebuild your program against the headers of the package you install. While the project is
at version 0.x, a minor release may change the size or the layout of a type, and a program
built against an earlier copy would read the wrong bytes with no error from the linker.
Version 0.6.0 does that to `FactorOptions` in C++ and to `pc_factor_options` in C, both
for the new certified-order option. The [packaging page](../packaging.md) explains what
changed and why it was done while nothing depends on either layout.

### Use from a CMake project

Point CMake at the unpacked folder and ask for the package by name:

```cmake
find_package(PrimeCapacitor 0.5 REQUIRED)
target_link_libraries(your-program PRIVATE PrimeCapacitor::prime-capacitor)
```

Then configure your project with the folder on the search path. Keep the quotes
so the path can contain spaces.

```sh
PACKAGE="/path/to/your libraries/prime-capacitor-0.5.0-linux-x86_64-static"
cmake -S . -B build -DCMAKE_PREFIX_PATH="$PACKAGE"
```

The package also sets two variables you can read: `PrimeCapacitor_LIBRARY_KIND`, which is
`static` or `shared`, and `PrimeCapacitor_HAS_THREADS`, which says whether the copy can
spread a test across threads.

### Use from a build that is not CMake

Set `PACKAGE` to the unpacked folder. The `lib/pkgconfig` folder tells `pkg-config`
which compiler flags to use. The command uses `xargs` to pass each path with spaces
as one compiler argument.

```sh
PACKAGE="/path/to/your libraries/prime-capacitor-0.5.0-linux-x86_64-static"
export PKG_CONFIG_PATH="$PACKAGE/lib/pkgconfig"
flags=$(pkg-config --cflags --libs --static prime-capacitor) &&
    printf '%s\n' "$flags" | xargs cc your-program.c
```

Without pkg-config, name the folders yourself. A C program that links the static library
also needs the C++ runtime and the math library, because the library is written in C++:

```sh
PACKAGE="/path/to/your libraries/prime-capacitor-0.5.0-linux-x86_64-static"
cc your-program.c -I"$PACKAGE/include" -L"$PACKAGE/lib" \
    -lprime-capacitor -lstdc++ -lm -lpthread
```

A C++ program needs neither `-lstdc++` nor `-lm`, because the C++ compiler adds both. With
a shared archive, add `-Wl,-rpath,"$PACKAGE/lib"` as well, so your program can find the
library file when it runs.

### Notes for each system

- **Linux and macOS, shared archive.** Your program looks for the library file when it
  starts, and it has to be told where to look. The simplest way is to record the folder
  when you link, with `-Wl,-rpath,"$PACKAGE/lib"`. If you would rather keep the
  library beside your program, copy `lib/libprime-capacitor.*` there and link with
  `-Wl,-rpath,'$ORIGIN'` on Linux or `-Wl,-rpath,@loader_path` on macOS. CMake does this
  for you when you use `find_package`.
- **macOS.** The files are not signed, so the first run can be refused. Remove the
  quarantine mark that the download added with
  `xattr -d -r com.apple.quarantine <folder>`, or allow the program once in System
  Settings under Privacy and Security.
- **Windows, shared archive.** Copy `bin/prime-capacitor.dll` into the folder that holds
  your program, or add that `bin` folder to `PATH`. A program finds a `.dll` in its own
  folder or on `PATH`, and nowhere else.
- **Raspberry Pi.** Use the `linux-aarch64` archive with the 64-bit Raspberry Pi OS and
  the `linux-armv7` archive with the 32-bit one. Run `dpkg --print-architecture` if you
  are unsure: `arm64` means the first, `armhf` means the second. Do not use `uname -m`
  here, because a 32-bit Raspberry Pi OS can boot a 64-bit kernel, and `uname -m` then
  reports `aarch64` for a system whose programs are all 32-bit. The 64-bit archive would
  not run on it.

### Steps when nothing fits

Build from source. The library needs a C++17 compiler and CMake 3.16 or later, and no
third-party libraries at all:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_LIBDIR=lib -DPRIME_CAPACITOR_INSTALL_TOOLS=ON
cmake --build build --config Release --parallel
cmake --install build --config Release --prefix /path/to/install
```

The two extra settings are what make the result match a package: the first puts the
library in `lib` on every system, and the second installs the two command-line programs,
which an install leaves out by default. Without them you still get a working library,
but the folder layout differs from the one described above.

### Conclusion

You can now link Prime Capacitor into your own program without building it first. The
[usage page](../usage.md) walks through what the library can answer, and the
[packaging page](../packaging.md) explains how each archive is built and checked.

### Additional resources

- [Usage of the C++ library](../usage.md)
- [Prebuilt packages and supported targets](../packaging.md)
- [Checking a primality certificate](check-a-certificate.md)
- [Auditing public keys](audit-public-keys.md)

[Back to project README](../../README.md)
