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
| `DOOMFIRE_SIMD` | Set to `1` to enable the `u8x16` saturating-subtraction fire step (`spread_fire_simd`). |
| `COLUMNS`, `LINES` | Provide terminal dimensions when standard output is not a TTY. |

## Byte-for-byte parity

With `DOOMFIRE_SEED=42`, `COLUMNS=80`, `LINES=24`, and `DOOMFIRE_SECONDS=0.1`, `doomfire-stria` in scalar
mode matches `phosphorworks/doomfire`. Every setup byte, pixel, delta SGR sequence, status size field, and
restore byte is identical. Only the live FPS number in the status line varies with timing. Verification confirmed
100% byte-for-byte parity across 4,184 frames (168,991,226 bytes).

## Benchmarks

Measured exclusively (`run-slot --exclusive`) on an AMD Ryzen 9 9950X3D with GCC 16.2.1 (`-O3`),
3-second runs, `DOOMFIRE_SEED=42`:

| Output | Size | C `doomfire` (`-O3`) | Stria scalar (`-O3`) | Stria `DOOMFIRE_SIMD=1` (`-O3`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 36,197 fps (1.50 GB/s) | 18,231 fps (1.15 GB/s) | 27,863 fps (969.2 MB/s) |
| `/dev/null` | 240x70 | 15,368 fps (2.81 GB/s) | 8,207 fps (1.59 GB/s) | 11,624 fps (1.72 GB/s) |
| PTY (Python reader) | 120x40 | 8,611 fps (784.6 MB/s) | 6,694 fps (609.8 MB/s) | n/a |

Measured with the default Makefile flag (`-O2`, GCC 16.2.1):

| Output | Size | C `doomfire` (`-O2`) | Stria scalar (`-O2`) | Stria `DOOMFIRE_SIMD=1` (`-O2`) |
| --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 34,085 fps (1.63 GB/s) | 17,722 fps (1.14 GB/s) | 27,670 fps (978.5 MB/s) |
| `/dev/null` | 240x70 | 14,904 fps (2.74 GB/s) | 8,273 fps (1.60 GB/s) | 12,110 fps (1.77 GB/s) |
| PTY (Python reader) | 120x40 | 8,394 fps (764.9 MB/s) | 7,090 fps (645.9 MB/s) | n/a |

### Performance notes

- On a PTY at 120x40, Stria scalar reaches 77.7% of C throughput at `-O3` and 84.5% at `-O2`.
- Setting `DOOMFIRE_SIMD=1` speeds up Stria by 52.8% at 120x40 and 41.6% at 240x70.
- Disassembly of the emitted C11 highlights three compiler optimization opportunities:
  1. Per-byte bounds checks remain because unsigned wrapping addition (`+%`) does not prove non-wrapping bounds to GCC.
  2. `inout view mut [u8]` lowers to a slice pointer, so C11 byte-pointer alias rules force `.data` and `.len` reloads.
  3. Constructing `u8x16.new(...)` from 16 indexed bytes runs 16 scalar checks and blocks SSE2 `psubusb` vectorization.

## License

GPL-3.0-or-later, matching `phosphorworks/doomfire` and `DOOM-fire-zig`. See `LICENSE`.

Copyright 2022-2025 const-void (DOOM-fire-zig).
Copyright 2026 Phosphor Works Team (C and Stria ports).
