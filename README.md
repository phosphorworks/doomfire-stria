<!--
SPDX-FileCopyrightText: 2022-2025 const-void
SPDX-FileCopyrightText: 2026 Phosphor Works Team
SPDX-License-Identifier: GPL-3.0-or-later
-->

# doomfire-stria

A Stria implementation of the terminal DOOM fire benchmark. It matches
[phosphorworks/doomfire](https://github.com/phosphorworks/doomfire) feature-for-feature and byte-for-byte.
Both programs derive from [DOOM-fire-zig](https://github.com/const-void/DOOM-fire-zig) by const-void and
draw Fabien Sanglard's PlayStation DOOM fire with 256-color SGR sequences and upper half blocks.

## Architecture

Pure Stria modules (`src/fire.stria` and `src/main.stria`) implement the fire simulation, PRNG, `.rodata`
palette, SGR lookup tables, and frame encoder. They also implement the status line, result JSON formatter,
environment parsers, and CLI parser (`fn main(args: view [Str]) -> i32`).

POSIX OS primitives (`write(2)` retry handling, `clock_gettime(CLOCK_MONOTONIC)`, `ioctl(TIOCGWINSZ)`,
`getenv`, file output, and async-signal-safe flags) live in `src/sys/posix_bridge.h` and
`src/sys/posix_bridge.c`. The quarantined FFI module (`src/sys/posix.stria`) imports them with `cimport`
and wraps them with `overlay c`, with zero `@extern("C")` declarations and zero `trust` blocks. The
manifest (`stria.toml`) restricts FFI declarations to `sys/posix` with `ffi_modules = ["sys/posix"]`.

Pre-allocated `Vec[u8]` buffers hold the fire grid and output frame buffer. The frame loop performs zero
heap allocations.

### Source layout

| File | Lines | Role |
| --- | --- | --- |
| `src/fire.stria` | 949 | Fire simulation, SIMD step, `.rodata` `const` tables, encoder, parsers, and inline tests |
| `src/main.stria` | 232 | Entry point (`args: view [Str]`), `Vec[u8]` buffers, and main frame loop |
| `src/sys/posix.stria` | 91 | Quarantined `cimport` and `overlay c` POSIX wrapper |
| `src/sys/posix_bridge.h` | 25 | C11 header for OS primitives |
| `src/sys/posix_bridge.c` | 153 | Minimal POSIX OS primitive implementation |

## Build and test

Build with `make` or CMake by pointing `STRIA` at the `stria` compiler binary:

```sh
make STRIA=/path/to/stria
./doomfire-stria
./doomfire-stria --simd --seconds 15 --seed 42
DOOMFIRE_SECONDS=15 DOOMFIRE_RESULT=fire.json ./doomfire-stria
```

Run the CMake build and unit tests:

```sh
cmake -B build -DSTRIA=/path/to/stria -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

Run the Stria unit tests directly:

```sh
/path/to/stria test .
```

Build and run with AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
make STRIA=/path/to/stria doomfire-stria-san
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

With `DOOMFIRE_SEED=42`, scalar mode matches `phosphorworks/doomfire` byte-for-byte across setup bytes,
pixels, delta SGR sequences, status size fields, and restore bytes. Only the live FPS number in the
status line varies with wall-clock timing.

- `120x40` at `-O2`: 3,569 frames (323,211,368 bytes), identical SHA-256 with C `doomfire`.
- `120x40` at `-O3`: 4,054 frames (367,216,860 bytes), identical SHA-256 with C `doomfire`.
- `240x70` at `-O2`: 1,633 frames (332,486,883 bytes), identical SHA-256 with C `doomfire`.
- `240x70` at `-O3`: 1,663 frames (338,586,494 bytes), identical SHA-256 with C `doomfire`.
- SIMD mode (`DOOMFIRE_SIMD=1` and `--simd`) uses a 16-wide row-major decay step and matches the same
  terminal framing protocol. Cross-build checks confirm identical SHA-256 between `-O2` and `-O3` across
  6,181 frames (443,603,690 bytes) at `120x40` and 2,500 frames (410,043,570 bytes) at `240x70`.

## Benchmarks

Benchmarks run exclusively (`run-slot --exclusive`) on an AMD Ryzen 9 9950X3D with GCC 16.2.1 (20261122)
and `stria` at commit `a08ef9d`. Each run lasts 3 seconds with `DOOMFIRE_SEED=42`.

### `-O3`

| Output | Size | C `doomfire` (`-O3`) | Stria scalar (`-O3`) | Stria `DOOMFIRE_SIMD=1` (`-O3`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 37,438 fps (1.41 GB/s) | 36,964 fps (1.45 GB/s) | 64,103 fps* |
| `/dev/null` | 240x70 | 15,952 fps (2.91 GB/s) | 15,812 fps (2.89 GB/s) | 24,787 fps (3.23 GB/s) |
| PTY (Python reader) | 120x40 | 7,516 fps (684.9 MB/s) | 7,349 fps (669.7 MB/s) | 9,788 fps (705.2 MB/s) |
| PTY (Python reader) | 240x70 | 3,259 fps (671.1 MB/s) | 3,429 fps (706.1 MB/s) | 4,363 fps (720.3 MB/s) |

### `-O2` (default Makefile and CMake Release flag)

| Output | Size | C `doomfire` (`-O2`) | Stria scalar (`-O2`) | Stria `DOOMFIRE_SIMD=1` (`-O2`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 35,457 fps (1.55 GB/s) | 36,559 fps (1.48 GB/s) | 71,185 fps* |
| `/dev/null` | 240x70 | 15,506 fps (2.83 GB/s) | 15,296 fps (2.79 GB/s) | 27,459 fps (3.58 GB/s) |
| PTY (Python reader) | 120x40 | 7,047 fps (642.3 MB/s) | 7,428 fps (676.8 MB/s) | 9,228 fps (664.8 MB/s) |
| PTY (Python reader) | 240x70 | 3,375 fps (695.1 MB/s) | 3,419 fps (704.0 MB/s) | 4,540 fps (749.7 MB/s) |

*At `120x40`, `DOOMFIRE_SIMD=1` exceeds 190,000 frames in 3 seconds. The upstream integer running-average
formula (`sz_avg * (frames - 1) / frames + frame_len / frames`) decays `bytes_avg` to 0 once `frames`
exceeds `frame_len`. PTY throughput comes from total bytes read by the Python PTY reader.

### Performance notes

- At `-O3`, Stria scalar reaches 98.7% of C at `120x40`, 99.1% at `240x70`, 97.8% on a `120x40` PTY,
  and 105.2% on a `240x70` PTY.
- At `-O2`, Stria scalar outperforms C at `120x40` (103.1%), `120x40` PTY (105.4%), and `240x70` PTY
  (101.3%). It reaches 98.6% of C at `240x70`.
- At `-O2`, `DOOMFIRE_SIMD=1` reaches `2.01x` C at `120x40` (71,185 fps) and `1.77x` C at `240x70`
  (27,459 fps, `3.58 GB/s`). On a PTY, it reaches `1.31x` to `1.35x` C.
- Disassembly confirms RIP-relative `.rodata` loads (`SGR_FG`, `SGR_BG`), 16-byte SSE2 `movdqu`/`movups`
  copies, and constant-folded pixel writes in `encode_frame`.
- `spread_fire_simd` uses direct `heat -| decay` on `u8x16`. At `-O2`, both GCC 16.2.1 and Clang emit
  SSE2 `psubusb`. At `-O3`, GCC 16.2.1 unrolls the emitted 16-lane loop before vectorization and falls
  back to scalar `cmovnb`. As a result, `-O2` runs faster than `-O3` in SIMD mode.

## License

GPL-3.0-or-later, matching `phosphorworks/doomfire` and `DOOM-fire-zig`. See `LICENSE`.

Copyright 2022-2025 const-void (DOOM-fire-zig).
Copyright 2026 Phosphor Works Team (C and Stria ports).
