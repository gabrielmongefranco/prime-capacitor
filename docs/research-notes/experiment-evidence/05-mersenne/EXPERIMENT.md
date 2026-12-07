# Mersenne squaring experiment

## Source and method

Prime Capacitor revision `b4341a6b8fca82a14298eb451000bf624de26d46`, branch `main`. The isolated `bench.cpp` includes the unmodified arithmetic source so it can call the existing file-local Karatsuba square with a workspace allocated once. It uses the project's unmodified Mersenne reduction, subtract-two operation and ADX-enabled squaring for both alternatives. This is the Lucas–Lehmer recurrence. It does not change the public input limit. The benchmark accepts an exponent directly and the operator supplies an independently known prime exponent for each full primality test.

Debian GCC 14.2, C++17, `-O3 -DNDEBUG`, GMP 6.3.0 as an independent correctness oracle. AMD EPYC 9V74, Linux VM, one pinned vCPU, 5 vCPUs visible, 4 CPUs of cgroup quota. Other jobs ran on the VM. All speedups below are based on per-thread CPU time. Wall times are recorded separately.

Each timed window starts at the same Lucas–Lehmer residue for the two implementations, after 12 plus the exponent's bit length in warm-up rounds starting at 4. Six pairs alternate which implementation runs first. The seed, allocation, independent GMP calculation and output are outside the timing interval. The complete tests start at 4 and run exactly p−2 rounds. Endpoint correctness for every timed window and full tests through p=19,937 was checked independently using GMP with ordinary integer multiplication and remainder. The complete known-prime tests above that size use the independently known zero endpoint. `M67` is a composite control. Candidates above 131,072 bits use the research entry point. A two-round test at 1,000,003 bits is a cost measurement, not a primality test.

## Results

The speedups in this table use the median of six paired CPU-time ratios, with the minimum and maximum in parentheses. The time columns are medians across six observations for each implementation, for the entire window.

| Exponent | Rounds | Current CPU ms | Karatsuba CPU ms | Speedup | Scratch bytes |
|---:|---:|---:|---:|---:|---:|
| 9,941 | 2,500 | 17.75 | 15.87 | 1.10 (0.79–1.49) | 3,760 |
| 19,937 | 1,000 | 25.47 | 19.97 | 1.26 (0.90–1.31) | 8,760 |
| 44,497 | 220 | 27.42 | 16.82 | 1.70 (1.49–1.96) | 20,928 |
| 86,243 | 60 | 27.15 | 12.31 | 2.23 (2.12–2.40) | 41,896 |
| 132,049 | 30 | 32.88 | 13.12 | 2.46 (2.34–3.09) | 65,104 |
| 216,091 | 12 | 35.18 | 10.77 | 3.24 (3.05–3.46) | 106,544 |
| 1,000,003 | 2 | 127.46 | 20.42 | 6.19 (5.96–6.82) | 498,304 |

Three complete paired tests produced median CPU speedups of 0.93× at 4,423 bits, 1.12× at 9,941 and 1.45× at 19,937. For exponent 132,049 both implementations completed all 132,047 rounds. The current algorithm used 170.17 CPU seconds compared to 63.61 for Karatsuba, a 2.68× CPU-time speedup for this pair. Wall times were 336.27 and 67.52 seconds respectively. The host was more heavily occupied during the control, so the paired windows give a better estimate of performance variation. Each of the complete primes gave residue zero. Both implementations gave the same nonzero GMP residue for the composite `2^67−1`.

The dedicated memory sweep is separate from timing. It uses identical dense, deterministic starting words and no GMP oracle. It reads `VmHWM` from `/proc/self/status`; values in `memory.csv` are whole-process memory for each fresh subprocess. The maximum RSS column of the timing CSVs comes from `getrusage` and was dominated by the launcher, so use only the separate memory sweep. The median of five measured peak resident sets was 1,800 → 1,840 KiB at 86,243 bits, 1,824 → 1,888 KiB at 132,049, 1,860 → 1,968 KiB at 216,091, and 2,256 → 2,744 KiB at 1,000,003. The workspace bytes above come directly from the algorithm's requested count.

A separate, GMP-checked experiment crossed the general big-integer storage limit as well. At 2,976,221 bits, one recurrence step on a deterministic dense input took median 0.668 CPU seconds with schoolbook and 0.0678 with Karatsuba (three alternating pairs). This is one step from a synthetic input, not a complete Lucas–Lehmer run. The Karatsuba workspace was 1,486,864 bytes. See `beyond-storage.csv`. Repeat with `./memory window 2976221 1 0 1 1` and `./memory window 2976221 1 64 1 1`.

A randomized-order sweep (five repetitions) tried Karatsuba recursion thresholds 32, 48, 64, 96 and 128 words. At 132,049 bits the median CPU microseconds per round were 527, 431, 424, 394 and 398, respectively. Nearby thresholds sometimes produce identical recursion trees for a given size. Run the cutoff study again on quiet machines with other CPUs before choosing a default. Use the current square for short operands. For a step beyond 131,072 bits, use an exponent-aware entry point with a separate limit and tests. Ordinary Montgomery operations have different reduction costs. These results measure neither FFT/NTT nor GPU implementations.

## Reproduction

Use a Linux machine with the GMP development package, the C++ compiler, Python 3 and taskset. Check out the commit above and put the scratch files into its root. Use available CPU IDs in place of 4 and 3 if necessary. The source files in the repository remain unchanged.

```sh
g++ -std=c++17 -O3 -DNDEBUG -ffunction-sections -fdata-sections -Isrc -Iinclude bench.cpp src/special-forms.cpp -Wl,--gc-sections -lgmp -o bench
g++ -std=c++17 -O3 -DNDEBUG -ffunction-sections -fdata-sections -Isrc -Iinclude memory.cpp src/special-forms.cpp -Wl,--gc-sections -lgmp -o memory
python3 run.py windows
python3 run.py complete
python3 run.py thresholds
python3 run-memory.py
taskset -c 4 ./bench full 132049 0 0 1 0 > baseline132049.csv
python3 summarize.py
```

References: [Lucas–Lehmer entry point](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/special-forms.cpp#L141-L157), [Karatsuba square](https://github.com/gabrielmongefranco/prime-capacitor/blob/b4341a6b8fca82a14298eb451000bf624de26d46/src/big-number-arithmetic.cpp#L416-L437), [known prime exponents](https://www.mersenne.org/primes/).
