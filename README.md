# gcc-ez80

An experimental GCC backend for the Zilog eZ80 in ADL mode, targeting the
TI-84 Plus CE and the [CEdev](https://github.com/CE-Programming/toolchain)
toolchain.

`ez80-gcc` is a drop-in C compiler for CEdev projects. It follows
ez80-clang's calling convention exactly, so GCC-compiled code links with
clang-compiled code, CEdev's libc, the CE libraries (graphx, keypadc, ...) and
hand-written assembly. CEdev's own GNU assembler and linker do the rest.

**Status: proof of concept.** It compiles and runs a full game, but large
parts of C are still missing (see [Limitations](#limitations)). Expect
compiler crashes and wrong code outside the tested paths, and test your
program before relying on it.

## Results so far

Measured in the CEbox emulator against ez80-clang from CEdev v15.

**Shards CE** (a full game, about 60 KB) built with ez80-gcc renders a
byte-identical frame after its built-in benchmark (32 seeded map generations,
32 renders):

| Build | Size | Map generation | Rendering |
|---|---|---|---|
| ez80-clang `-Oz`, with LTO (CEdev default) | 62,177 B | 1394 ms/map | 11.42 fps |
| ez80-gcc `-Os` | 59,879 B | 1166 ms/map | 11.50 fps |
| ez80-gcc `-O2` | 83,149 B | 1149 ms/map | 12.06 fps |

**Differential tests** (`harness/`): 12 functions, 3,600 randomised checks
against the clang build, 0 mismatches at `-Os` and `-O2`. ez80-gcc used 39%
fewer cycles overall. It wins mostly by keeping 8-bit arithmetic in 8-bit
registers, and loses on 16-bit-heavy code, which has no dedicated patterns
yet.

## Building

Needs a C++ compiler, GNU make, git, and the GMP/MPFR/MPC libraries
(`brew install gmp mpfr libmpc`, or your distro's `-dev` packages).

```sh
./build.sh
```

This clones GCC 16.2.0 into `work/`, links `gcc-overlay/gcc/config/ez80` into
it, applies `patches/config.gcc.patch`, and installs the compiler to
`work/install/bin/ez80-gcc`. Run it again after editing the backend for an
incremental rebuild. See the top of `build.sh` for the settings (`PREFIX`,
`JOBS`, `GCC_VERSION`, `DOWNLOAD_PREREQS=1`, ...).

## Using it with CEdev

`cedev/makefile.mk.patch` adds a `COMPILER` setting to CEdev's
`meta/makefile.mk`:

```sh
cd /path/to/CEdev && patch -p1 < /path/to/gcc-ez80/cedev/makefile.mk.patch
```

Then, in a project makefile or on the command line:

```make
COMPILER = gcc
EZ80_GCC = /path/to/ez80-gcc   # default: $(CEDEV)/bin/ez80-gcc
```

With `COMPILER = gcc`, C files are compiled by ez80-gcc and LTO is turned off
(it needs clang bitcode). C++ files, assembly, libraries and linking are
unchanged. `CFLAGS` such as `-Oz`, `-Os` and `-O2` are passed through as-is.

Without the patch you can still call ez80-gcc yourself:

```sh
ez80-gcc -S -Os -nostdinc -isystem $CEDEV/include -D__TICE__=1 \
  -ffunction-sections -fdata-sections foo.c -o src/foo.s
```

and drop the `.s` file into a project's `src/`.

## Layout

| Path | What |
|---|---|
| `gcc-overlay/gcc/config/ez80/` | The backend: target macros, machine description, hooks |
| `patches/config.gcc.patch` | Registers the `z80-none-elf` target with GCC |
| `build.sh` | Fetches GCC, applies the overlay, builds `ez80-gcc` |
| `cedev/makefile.mk.patch` | `COMPILER = gcc` switch for CEdev |
| `bench/` | Benchmark and ABI probe sources |
| `harness/` | Differential test + cycle benchmark (clang vs gcc), runs in CEbox |
| `shards-gcc/` | Builds Shards CE with ez80-gcc and benchmarks it against clang |
| `scripts/` | Code size comparison, compile check, shared settings (`env.sh`) |

## Testing

The scripts read their settings from the environment (see `scripts/env.sh`):

```sh
export CEDEV=~/CEdev
export CEBOX=/path/to/cebox          # the CEbox emulator
export CE_ROM=/path/to/your/CE.rom   # dump your own; never commit ROMs
export CE_LIBS=/path/to/clibs.8xg    # only for shards-gcc

scripts/compare.sh bench/bench.c     # per-function size, clang vs gcc
harness/build.sh && python3 harness/run.py        # OPT=-O2 harness/build.sh ...
SHARDS_DIR=/path/to/shards-ce scripts/try_shards.sh
```

`harness/run.py` prints the number of mismatches. Any `FAIL` line means a
miscompile.

## How the backend works

- **Registers.** A, BC, DE, HL and IY are allocatable; IX is the frame
  pointer. 8-bit values live in A or the low byte (C/E/L) of a pair. `long`
  lives in E:UHL, as in the CEdev ABI.
- **Types.** `int` and pointers are 24-bit (`PSImode`, a 3-byte word);
  `short` is 16-bit and 2-byte aligned, everything else is byte aligned;
  `double` is 32-bit; `wchar_t` is 16-bit. All match ez80-clang.
- **Calls.** Arguments are pushed right to left in 3-byte slots and popped by
  the caller. `char` returns in A, `short`/`int`/pointers in HL, `long` in
  E:UHL. Only IX is preserved across calls.
- **Flags are not modelled.** Each comparison is fused with its branch into
  one instruction (`or a,a / sbc hl,de / add hl,de / jp cc`), so flags never
  live across instructions.
- **Runtime helpers.** Multiply, divide, 24-bit OR/XOR, variable shifts and
  all `long` operations call CEdev's existing `__i*` / `__l*` routines with
  their register conventions.
- **Disabled GCC features.** Auto-vectorisation, store merging, and turning
  division by a constant into a multiply all assume power-of-two word sizes,
  so they are switched off for this target.

## Limitations

- No `long long` arithmetic, and no `float`/`double` arithmetic: the
  operations aren't mapped to CEdev's helpers yet, so programs using them
  fail to link.
- No 16-bit operation patterns; `short` math goes through 24-bit code.
- Untested: variadic functions, structs passed or returned by value,
  `alloca`/VLAs, inline assembly, nested functions, `-g`.
- C only. No libgcc (CEdev's runtime is used instead).
- Only checked on macOS (Apple Silicon) as the build host.

## License

GPL-3.0-or-later, like GCC itself (see `LICENSE`). The backend is a GCC
derivative. Getting it into upstream GCC would additionally need
contributors' sign-off under GCC's DCO (or FSF copyright assignment).
