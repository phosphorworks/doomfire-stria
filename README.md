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

The simulation, PRNG, SGR tables, frame encoder, and status formatter live in pure Stria (`src/fire.stria`).
POSIX terminal size, monotonic clock, signals, environment variables, and `write(2)` calls sit behind a
quarantined FFI module (`src/sys/posix.stria` and `src/sys/posix_bridge.c`). The manifest (`stria.toml`)
restricts `@extern("C")` declarations to `sys/posix` with `ffi_modules = ["sys/posix"]`.

Pre-allocated `Table` byte columns hold the fire grid and output frame buffer. The frame loop performs
zero heap allocations.

## Build and test

Build with `make` or CMake by pointing `STRIA` at the `stria` compiler binary:

```sh
make STRIA=/path/to/stria
./doomfire-stria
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
/path/to/stria test src/fire.stria
```

Build with AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
make STRIA=/path/to/stria doomfire-stria-san
DOOMFIRE_SECONDS=0.2 DOOMFIRE_SEED=42 COLUMNS=80 LINES=24 ./doomfire-stria-san > /dev/null
```

## Environment

| Variable | Behavior |
| --- | --- |
| `DOOMFIRE_SECONDS` | Draw for this many seconds, then restore the terminal and exit. Without it, run until `SIGINT`, `SIGTERM`, or `SIGHUP`. |
| `DOOMFIRE_RESULT` | With `DOOMFIRE_SECONDS`, write `{"frames": N, "seconds": S, "cols": C, "rows": R, "bytes_avg": B}` to this path. |
| `DOOMFIRE_SEED` | Set a fixed 64-bit seed for SplitMix64 and xoshiro256++. Otherwise seed from `CLOCK_MONOTONIC`. |
| `DOOMFIRE_SIMD` | Set to `1` to enable the `u8x16` vectorized fire step (`spread_fire_simd`). |
| `COLUMNS`, `LINES` | Provide terminal dimensions when standard output is not a TTY. |

## Byte-for-byte parity

With `DOOMFIRE_SEED=42`, `COLUMNS=80`, `LINES=24`, and `DOOMFIRE_SECONDS=0.1`, `doomfire-stria` in scalar
mode matches `phosphorworks/doomfire`. Every setup byte, pixel, delta SGR sequence, status size field, and
restore byte is identical. Only the live FPS number in the status line varies with timing. Verification
confirmed 100% byte-for-byte parity across 2,094 frames (84,273,938 bytes) at `-O3` and 2,303 frames
(92,736,701 bytes) at `-O2`.

## Benchmarks

Measured exclusively (`run-slot --exclusive`) on an AMD Ryzen 9 9950X3D with GCC 16.2.1 (`-O3`),
3-second runs, `DOOMFIRE_SEED=42`:

| Output | Size | C `doomfire` (`-O3`) | Stria scalar (`-O3`) | Stria `DOOMFIRE_SIMD=1` (`-O3`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 36,727 fps (1.47 GB/s) | 36,167 fps (1.50 GB/s) | 72,239 fps* |
| `/dev/null` | 240x70 | 15,595 fps (2.85 GB/s) | 15,254 fps (2.79 GB/s) | 29,149 fps (3.66 GB/s) |
| PTY (Python reader) | 120x40 | 8,245 fps (751.2 MB/s) | 7,907 fps (720.3 MB/s) | n/a |

Measured with the default Makefile flag (`-O2`, GCC 16.2.1):

| Output | Size | C `doomfire` (`-O2`) | Stria scalar (`-O2`) | Stria `DOOMFIRE_SIMD=1` (`-O2`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 34,302 fps (1.62 GB/s) | 35,780 fps (1.53 GB/s) | 70,244 fps* |
| `/dev/null` | 240x70 | 15,215 fps (2.78 GB/s) | 15,088 fps (2.76 GB/s) | 27,387 fps (3.57 GB/s) |
| PTY (Python reader) | 120x40 | 7,428 fps (676.5 MB/s) | 8,237 fps (750.4 MB/s) | n/a |

*At `120x40`, `DOOMFIRE_SIMD=1` exceeds 210,000 frames in 3 seconds. The upstream integer running-average
formula (`sz_avg * (frames - 1) / frames + frame_len / frames`) decays `bytes_avg` to 0 once `frames`
exceeds `frame_len`.

### Performance notes

- At `-O3`, Stria scalar reaches 98.5% of C frame rate at `120x40`, 97.8% at `240x70`, and 95.9% on a PTY.
- At the default `-O2` flag, Stria scalar outperforms C by 4.3% at `120x40` and 10.9% on a PTY.
- Enabling `DOOMFIRE_SIMD=1` reaches `1.97x` C at `120x40` and `1.87x` C at `240x70` (`3.66 GB/s`).
- Bulk intrinsics (`Slice.copy_at`, `Slice.fill`, `u8x16.load`, `u8x16.store`), cold trap hints, and
  value-passed slice headers eliminate inner-loop bounds checks and pointer-alias reloads.
- Disassembly confirms SSE2 `movdqu` and `movups` copies in `encode_frame` and SSE2 `pmaxub` plus `psubb`
  saturating cooling in `spread_fire_simd`.
- `spread_fire_simd` expresses saturating cooling as `vec.max(heat, decay) -% decay` because GCC does not
  SLP-vectorize the `__builtin_sub_overflow` loop behind `u8x16` `-|`.

## License

GPL-3.0-or-later, matching `phosphorworks/doomfire` and `DOOM-fire-zig`. See `LICENSE`.

Copyright 2022-2025 const-void (DOOM-fire-zig).
Copyright 2026 Phosphor Works Team (C and Stria ports).
