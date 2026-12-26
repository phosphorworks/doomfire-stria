<!--
SPDX-FileCopyrightText: 2022-2025 const-void
SPDX-FileCopyrightText: 2026 Phosphor Works Team
SPDX-License-Identifier: GPL-3.0-or-later
-->

# doomfire-stria

A pure Stria implementation of the terminal DOOM fire benchmark. It matches
[phosphorworks/doomfire](https://github.com/phosphorworks/doomfire) feature-for-feature and byte-for-byte.
Both programs derive from [DOOM-fire-zig](https://github.com/const-void/DOOM-fire-zig) by const-void and
draw Fabien Sanglard's PlayStation DOOM fire with 256-color SGR sequences and upper half blocks.

## Architecture

Every source file is pure Stria with zero `.c` files, zero `.h` files, zero `cimport` declarations, and
zero `@extern` declarations. `src/fire.stria` and `src/main.stria` implement the fire simulation, PRNG,
`.rodata` palette, SGR table builder, and frame encoder. They also implement the status line, result JSON
formatter, environment parsers, and CLI parser (`fn main(args: view [Str]) -> i32`).

`src/sys/posix.stria` implements Linux OS primitives directly over `std/os/linux` system calls without
libc. It handles `write` retry loops, `clock_gettime(CLOCK_MONOTONIC)`, `ioctl(TIOCGWINSZ)`,
`/proc/self/environ` reads, result file writes (`openat`, `write`, `close`), and signal handling
(`rt_sigprocmask`, `signalfd4`, `getpid`, `kill`). The frame loop checks `signalfd4` every 16 frames or
50 ms for `SIGINT`, `SIGTERM`, and `SIGHUP`. On a signal, it restores the terminal, unblocks the signal
mask, and re-raises the signal.

Pre-allocated `Vec[u8]` buffers hold the fire grid and output frame buffer. Startup formats the 16-byte
padded SGR tables once from `PALETTE` with `fmt.to`, and the frame loop performs zero heap allocations.
Both `encode_frame` and `spread_fire_simd` use `u8x16` loads and stores directly.

### Source layout

| File | Lines | Role |
| --- | --- | --- |
| `src/fire.stria` | 894 | Fire simulation, SIMD step, `.rodata` `PALETTE`, `fmt.to` SGR tables, encoder, parsers, and unit tests |
| `src/main.stria` | 242 | Entry point (`args: view [Str]`), `Vec[u8]` buffers, signal lifecycle, and main frame loop |
| `src/sys/posix.stria` | 260 | Pure Stria Linux OS wrapper over `std/os/linux` system calls and unit tests |

## Build and test

Build the C11 binary with `make` by setting `STRIA` and `STRIA_STD_DIR`:

```sh
STRIA_STD_DIR=/path/to/Stria/std make STRIA=/path/to/stria
./doomfire-stria
./doomfire-stria --simd --seconds 15 --seed 42
DOOMFIRE_SECONDS=15 DOOMFIRE_RESULT=fire.json ./doomfire-stria
```

Build a standalone Linux x86-64 ELF64 binary with `stria_native`, using no C compiler, linker, or libc:

```sh
PATH="" STRIA_STD_DIR=/path/to/Stria/std /path/to/stria_native build-native . -o doomfire-stria-native
```

Or use the `Makefile` target:

```sh
STRIA_STD_DIR=/path/to/Stria/std make STRIA_NATIVE=/path/to/stria_native doomfire-stria-native
```

The standalone ELF64 binary is 57,344 bytes (56.0 KiB) with three static `PT_LOAD` segments, zero
`PT_INTERP` segments, and zero `PT_DYNAMIC` segments.

Pass `STRIA_STD_DIR` at configure time or via `-DSTRIA_STD_DIR=...`. Both `cmake --build` and `ctest`
inherit it:

```sh
STRIA_STD_DIR=/path/to/Stria/std cmake -B build -DSTRIA=/path/to/stria -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

Run the Stria unit tests directly:

```sh
STRIA_STD_DIR=/path/to/Stria/std /path/to/stria test .
```

Build and run with AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
STRIA_STD_DIR=/path/to/Stria/std make STRIA=/path/to/stria doomfire-stria-san
DOOMFIRE_SECONDS=0.2 DOOMFIRE_SEED=42 COLUMNS=80 LINES=24 ./doomfire-stria-san > /dev/null
```

## CLI flags and environment

CLI flags override environment variables when both are present.

| Flag | Behavior |
| --- | --- |
| `--simd` | Enable the `u8x16` vectorized fire step (`spread_fire_simd`). |
| `--seconds N` | Draw for `N` seconds, then restore the terminal and exit. |
| `--seed N` | Set a fixed 64-bit seed in decimal, `0x` hex, or `0` octal. |
| `-h`, `--help` | Print usage text and exit with status 0. |

| Variable | Behavior |
| --- | --- |
| `DOOMFIRE_SECONDS` | Draw for this many seconds, then restore the terminal and exit. Without it, run until `SIGINT`, `SIGTERM`, or `SIGHUP`. |
| `DOOMFIRE_RESULT` | With `--seconds` or `DOOMFIRE_SECONDS`, write `{"frames": N, "seconds": S, "cols": C, "rows": R, "bytes_avg": B}` to this path. |
| `DOOMFIRE_SEED` | Set a fixed 64-bit seed for SplitMix64 and xoshiro256++. Otherwise seed from `CLOCK_MONOTONIC`. |
| `DOOMFIRE_SIMD` | Set to `1` to enable the `u8x16` vectorized fire step (`spread_fire_simd`). |
| `COLUMNS`, `LINES` | Provide terminal dimensions when standard output is not a TTY. |

## Byte-for-byte parity

With `DOOMFIRE_SEED=42`, scalar C11 and native ELF64 builds match `phosphorworks/doomfire` byte-for-byte.
Setup bytes, pixels, delta SGR sequences, status size fields, and restore bytes match identically. Only
the live FPS number in the status line varies with wall-clock timing.

- `120x40` C (`-O3`) vs Stria C11 (`-O3`): 5,151 common frames (466,955,482 bytes), identical SHA-256.
- `120x40` C (`-O3`) vs Stria Native ELF64: 1,360 common frames (121,819,432 bytes), identical SHA-256.
- `240x70` C (`-O3`) vs Stria C11 (`-O3`): 2,757 common frames (563,822,249 bytes), identical SHA-256.
- `240x70` C (`-O3`) vs Stria Native ELF64: 749 common frames (149,829,637 bytes), identical SHA-256.
- SIMD mode (`DOOMFIRE_SIMD=1` and `--simd`) uses a 16-wide row-major decay step and matches the same
  framing protocol. Stria C11 (`-O3`) and Stria Native ELF64 produce identical SHA-256 across 2,800
  frames (200,092,249 bytes) at `120x40`. At `240x70`, they produce identical SHA-256 across 1,333
  frames (217,117,291 bytes).

## Benchmarks

Benchmarks run exclusively (`run-slot --exclusive`) on an AMD Ryzen 9 9950X3D with GCC 16.2.1 (20261122)
and `Stria` at commit `4c51a14`. Each cell reports the best of two interleaved 3-second runs with
`DOOMFIRE_SEED=42`.

### `-O3` and standalone Native ELF64

| Output | Size | C `doomfire` (`-O3`) | Stria C11 (`-O3`) | Stria C11 SIMD (`-O3`) | Stria Native ELF64 | Stria Native ELF64 SIMD |
| --- | --- | --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 37,044 fps (1.44 GB/s) | 34,632 fps (1.60 GB/s) | 66,876 fps* | 7,487 fps (603.1 MB/s) | 16,252 fps (754.7 MB/s) |
| `/dev/null` | 240x70 | 15,723 fps (2.87 GB/s) | 14,875 fps (2.73 GB/s) | 26,537 fps (3.46 GB/s) | 3,214 fps (645.7 MB/s) | 5,958 fps (930.5 MB/s) |
| PTY (Python reader) | 120x40 | 7,490 fps (682.5 MB/s) | 6,889 fps (627.9 MB/s) | 8,955 fps (645.2 MB/s) | 4,007 fps (364.8 MB/s) | 6,314 fps (454.7 MB/s) |
| PTY (Python reader) | 240x70 | 3,175 fps (653.6 MB/s) | 3,107 fps (639.7 MB/s) | 4,174 fps (689.1 MB/s) | 1,718 fps (353.2 MB/s) | 2,537 fps (418.3 MB/s) |

### `-O2` (default Makefile and CMake Release flag)

| Output | Size | C `doomfire` (`-O2`) | Stria C11 (`-O2`) | Stria C11 SIMD (`-O2`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 33,949 fps (1.64 GB/s) | 33,729 fps (1.65 GB/s) | 64,811 fps* |
| `/dev/null` | 240x70 | 15,004 fps (2.75 GB/s) | 14,331 fps (2.66 GB/s) | 26,042 fps (3.40 GB/s) |
| PTY (Python reader) | 120x40 | 7,092 fps (646.4 MB/s) | 7,098 fps (646.9 MB/s) | 9,442 fps (680.2 MB/s) |
| PTY (Python reader) | 240x70 | 3,238 fps (666.7 MB/s) | 3,224 fps (663.8 MB/s) | 4,356 fps (719.2 MB/s) |

*At `120x40`, `DOOMFIRE_SIMD=1` exceeds 190,000 frames in 3 seconds. The upstream integer running-average
formula (`sz_avg * (frames - 1) / frames + frame_len / frames`) decays `bytes_avg` to 0 once `frames`
exceeds `frame_len`. PTY throughput comes from total bytes read by the Python PTY reader.

### Performance notes

- At `-O3`, Stria C11 scalar uses raw `std/os/linux` system calls with no libc bridge. It reaches 93.5%
  of C at `120x40`, 94.6% at `240x70`, 92.0% on a `120x40` PTY, and 97.9% on a `240x70` PTY.
- At `-O3`, Stria C11 `DOOMFIRE_SIMD=1` reaches `1.81x` C at `120x40` (66,876 fps) and `1.69x` C at
  `240x70` (26,537 fps, `3.46 GB/s`). On a PTY, it reaches `1.20x` to `1.31x` C.
- Standalone Native ELF64 compiles directly to x86-64 machine code with zero libc. At `120x40` `/dev/null`,
  it reaches 7,487 fps scalar and 16,252 fps SIMD (`2.17x` scalar). On a PTY, Native ELF64 SIMD reaches
  6,314 fps (`84.3%` of C `-O3`) at `120x40` and 2,537 fps (`79.9%`) at `240x70`.
- Disassembly confirms 16-byte SSE2 `movdqu`/`movups` copies from the padded `Sgr` tables and constant
  byte pixel writes in `encode_frame`.
- `spread_fire_simd` uses direct `heat -| decay` on `u8x16`. Both C11 (`-O2`, `-O3`) and the native
  x86-64 backend emit hardware SSE2 `psubusb`.

## License

GPL-3.0-or-later, matching `phosphorworks/doomfire` and `DOOM-fire-zig`. See `LICENSE`.

Copyright 2022-2025 const-void (DOOM-fire-zig).
Copyright 2026 Phosphor Works Team (C and Stria ports).
