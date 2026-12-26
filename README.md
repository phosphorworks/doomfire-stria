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

`src/main.stria` calls Stria standard library modules directly without a local OS wrapper or libc.
`std/os/posix` provides `write_all` retry loops, `monotonic_ns`, `getpid`, and `send_signal`. In
standalone native builds, `monotonic_ns` calls Linux vDSO `__vdso_clock_gettime` with zero
`clock_gettime` system calls. `std/sys/term` queries terminal dimensions through `window_size`,
`std/env/vars` reads environment variables, and `std/fs/ops` writes result files. `std/os/signals`
installs `SignalFlag` handlers over `rt_sigaction` for `SIGINT`, `SIGTERM`, and `SIGHUP`. The frame
loop polls `SignalFlag.is_set` with zero system calls on each frame. When a termination signal arrives,
the program restores the terminal, calls `SignalFlag.restore`, and re-raises the signal.

Pre-allocated `Vec[u8]` buffers hold the fire grid and output frame buffer. Startup formats the 16-byte
padded SGR tables once from `PALETTE` with `fmt.to`, and the frame loop performs zero heap allocations.
Both `encode_frame` and `spread_fire_simd` use `u8x16` loads and stores directly.

### Source layout

| File | Lines | Role |
| --- | --- | --- |
| `src/fire.stria` | 894 | Fire simulation, SIMD step, `.rodata` `PALETTE`, `fmt.to` SGR tables, encoder, parsers, and unit tests |
| `src/main.stria` | 391 | Entry point (`args: view [Str]`), stdlib OS integration, `SignalFlag` lifecycle, frame loop, and unit tests |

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

The standalone ELF64 binary is 49,152 bytes (48.0 KiB) with three static `PT_LOAD` segments, zero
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
and `Stria` at commit `b68358e`. Each cell reports the best of two interleaved 2.5-second runs with
`DOOMFIRE_SEED=42`.

### `-O3` and standalone Native ELF64

| Output | Size | C `doomfire` (`-O3`) | Stria C11 (`-O3`) | Stria C11 SIMD (`-O3`) | Stria Native ELF64 | Stria Native ELF64 SIMD |
| --- | --- | --- | --- | --- | --- | --- |
| `/dev/null` | 120x40 | 35,118 fps (1.92 GiB/s) | 33,468 fps (1.83 GiB/s) | 63,990 fps* | 30,479 fps (1.67 GiB/s) | 65,448 fps* |
| `/dev/null` | 240x70 | 14,877 fps (2.59 GiB/s) | 13,988 fps (2.47 GiB/s) | 25,115 fps (3.11 GiB/s) | 10,293 fps (1.85 GiB/s) | 24,550 fps (3.07 GiB/s) |
| PTY (Python reader) | 120x40 | 6,462 fps (561.4 MiB/s) | 6,404 fps (556.4 MiB/s) | 8,412 fps (577.8 MiB/s) | 6,639 fps (576.9 MiB/s) | 8,394 fps (576.5 MiB/s) |
| PTY (Python reader) | 240x70 | 2,898 fps (568.7 MiB/s) | 2,804 fps (550.3 MiB/s) | 4,050 fps (637.4 MiB/s) | 2,796 fps (548.7 MiB/s) | 3,917 fps (616.5 MiB/s) |

*At `120x40`, `DOOMFIRE_SIMD=1` exceeds 159,000 frames in 2.5 seconds. The upstream integer running-average
formula (`sz_avg * (frames - 1) / frames + frame_len / frames`) decays `bytes_avg` to 0 once `frames`
exceeds `frame_len`. PTY throughput comes from total bytes read by the Python PTY reader.

### Performance notes

- Standalone Native ELF64 (`49,152 B`) compiles directly to x86-64 machine code with zero libc, using
  RVSDG optimization passes, Linux vDSO `clock_gettime`, and zero-syscall `SignalFlag` checks.
- At `120x40` `/dev/null`, Native ELF64 SIMD reaches 65,448 fps (`1.02x` Stria C11 SIMD `-O3` and `1.86x`
  C `doomfire -O3`). At `240x70`, it reaches 24,550 fps (`3.07 GiB/s`, `1.65x` C `doomfire -O3`).
- On a `120x40` PTY, Native ELF64 scalar reaches 6,639 fps (`1.03x` C `doomfire -O3`), and Native ELF64
  SIMD reaches 8,394 fps (`1.30x` C `doomfire -O3`). At `240x70`, Native ELF64 SIMD reaches 3,917 fps
  (`1.35x` C `doomfire -O3`).
- Disassembly confirms 16-byte SSE2 `movdqu`/`movups` copies from the padded `Sgr` tables and constant
  byte pixel writes in `encode_frame`.
- `spread_fire_simd` uses direct `heat -| decay` on `u8x16`. Both C11 (`-O3`) and the native x86-64
  backend emit hardware SSE2 `psubusb`.

## License

GPL-3.0-or-later, matching `phosphorworks/doomfire` and `DOOM-fire-zig`. See `LICENSE`.

Copyright 2022-2025 const-void (DOOM-fire-zig).
Copyright 2026 Phosphor Works Team (C and Stria ports).
