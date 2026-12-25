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
palette, SGR table builder, and frame encoder. They also implement the status line, result JSON formatter,
environment parsers, and CLI parser (`fn main(args: view [Str]) -> i32`).

POSIX OS primitives (`write(2)` retry handling, `clock_gettime(CLOCK_MONOTONIC)`, `ioctl(TIOCGWINSZ)`,
`getenv`, file output, and async-signal-safe flags) live in `src/sys/posix_bridge.h` and
`src/sys/posix_bridge.c`. The quarantined FFI module (`src/sys/posix.stria`) imports them with `cimport`
and wraps them with `overlay c`. Byte `slice(len)` parameters accept `Str` and `view [u8]` directly, with
zero `@extern("C")` declarations and zero `trust` blocks. The manifest (`stria.toml`) restricts FFI
declarations to `sys/posix` with `ffi_modules = ["sys/posix"]`.

Pre-allocated `Vec[u8]` buffers hold the fire grid and output frame buffer. Startup formats the 16-byte
padded SGR tables once from `PALETTE` with `fmt.to`, and the frame loop performs zero heap allocations.

### Source layout

| File | Lines | Role |
| --- | --- | --- |
| `src/fire.stria` | 886 | Fire simulation, SIMD step, `.rodata` `PALETTE`, `fmt.to` SGR tables, encoder, parsers, and inline tests |
| `src/main.stria` | 235 | Entry point (`args: view [Str]`), `Vec[u8]` buffers, and main frame loop |
| `src/sys/posix.stria` | 82 | Quarantined `cimport` and `overlay c` POSIX wrapper |
| `src/sys/posix_bridge.h` | 24 | C11 header for OS primitives |
| `src/sys/posix_bridge.c` | 145 | Minimal POSIX OS primitive implementation |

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

- `120x40` at `-O2`: 1,750 frames (157,401,892 bytes), identical SHA-256 with C `doomfire`.
- `120x40` at `-O3`: 2,686 frames (242,963,927 bytes), identical SHA-256 with C `doomfire`.
- `240x70` at `-O2`: 1,635 frames (332,896,688 bytes), identical SHA-256 with C `doomfire`.
- `240x70` at `-O3`: 1,776 frames (361,884,118 bytes), identical SHA-256 with C `doomfire`.
- SIMD mode (`DOOMFIRE_SIMD=1` and `--simd`) uses a 16-wide row-major decay step and matches the same
  terminal framing protocol. Cross-build checks confirm identical SHA-256 between `-O2` and `-O3` across
  3,916 frames (280,439,703 bytes) at `120x40` and 1,522 frames (248,330,636 bytes) at `240x70`.

## Benchmarks

Benchmarks run exclusively (`run-slot --exclusive`) on an AMD Ryzen 9 9950X3D with GCC 16.2.1 (20261122)
and `stria` at commit `bef5447`. Each cell reports the best of two interleaved 3-second runs with
`DOOMFIRE_SEED=42`.

### `-O3`

| Output | Size | C `doomfire` (`-O3`) | Stria scalar (`-O3`) | Stria `DOOMFIRE_SIMD=1` (`-O3`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 35,258 fps (1.56 GB/s) | 35,009 fps (1.58 GB/s) | 69,538 fps* |
| `/dev/null` | 240x70 | 14,724 fps (2.71 GB/s) | 14,886 fps (2.73 GB/s) | 27,429 fps (3.58 GB/s) |
| PTY (Python reader) | 120x40 | 6,913 fps (630.1 MB/s) | 6,890 fps (628.0 MB/s) | 9,102 fps (655.8 MB/s) |
| PTY (Python reader) | 240x70 | 2,864 fps (589.5 MB/s) | 2,823 fps (581.1 MB/s) | 3,810 fps (628.9 MB/s) |

### `-O2` (default Makefile and CMake Release flag)

| Output | Size | C `doomfire` (`-O2`) | Stria scalar (`-O2`) | Stria `DOOMFIRE_SIMD=1` (`-O2`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 31,660 fps (1.74 GB/s) | 34,603 fps (1.60 GB/s) | 68,846 fps* |
| `/dev/null` | 240x70 | 14,626 fps (2.70 GB/s) | 14,052 fps (2.62 GB/s) | 26,235 fps (3.42 GB/s) |
| PTY (Python reader) | 120x40 | 6,906 fps (629.5 MB/s) | 6,855 fps (624.8 MB/s) | 8,188 fps (589.8 MB/s) |
| PTY (Python reader) | 240x70 | 2,809 fps (578.1 MB/s) | 2,772 fps (570.5 MB/s) | 3,751 fps (619.1 MB/s) |

*At `120x40`, `DOOMFIRE_SIMD=1` exceeds 200,000 frames in 3 seconds. The upstream integer running-average
formula (`sz_avg * (frames - 1) / frames + frame_len / frames`) decays `bytes_avg` to 0 once `frames`
exceeds `frame_len`. PTY throughput comes from total bytes read by the Python PTY reader.

### Performance notes

- At `-O3`, Stria scalar reaches 99.3% of C at `120x40`, 101.1% at `240x70`, 99.7% on a `120x40` PTY,
  and 98.6% on a `240x70` PTY.
- At `-O2`, Stria scalar reaches 109.3% of C at `120x40`, 96.1% at `240x70`, 99.3% on a `120x40` PTY,
  and 98.7% on a `240x70` PTY.
- At `-O3`, `DOOMFIRE_SIMD=1` reaches `1.97x` C at `120x40` (69,538 fps) and `1.86x` C at `240x70`
  (27,429 fps, `3.58 GB/s`). On a PTY, it reaches `1.32x` to `1.33x` C.
- At `-O2`, `DOOMFIRE_SIMD=1` reaches `2.17x` C at `120x40` (68,846 fps) and `1.79x` C at `240x70`
  (26,235 fps, `3.42 GB/s`). On a PTY, it reaches `1.19x` to `1.34x` C.
- Disassembly confirms 16-byte SSE2 `movdqu`/`movups` copies from the padded `Sgr` tables and
  constant-folded pixel writes in `encode_frame`.
- `spread_fire_simd` uses direct `heat -| decay` on `u8x16`. Both `-O2` and `-O3` emit SSE2 `psubusb`,
  and `-O3` SIMD outperforms `-O2` SIMD across all four test configurations.

## License

GPL-3.0-or-later, matching `phosphorworks/doomfire` and `DOOM-fire-zig`. See `LICENSE`.

Copyright 2022-2025 const-void (DOOM-fire-zig).
Copyright 2026 Phosphor Works Team (C and Stria ports).
