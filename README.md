# gcc-ez80

An experimental GCC backend for the Zilog eZ80 in ADL mode, targeting the
TI-84 Plus CE and the [CEdev](https://github.com/CE-Programming/toolchain)
toolchain.

`ez80-gcc` is a drop-in C compiler for CEdev projects. It follows
ez80-clang's calling convention exactly, so GCC-compiled code links with
clang-compiled code, CEdev's libc, the CE libraries (graphx, keypadc, ...) and
hand-written assembly. CEdev's own GNU assembler and linker do the rest.

**Status: experimental.** It passes 80 of the CE toolchain's 81 tests and
runs GCC's C torture suite with no failures that clang doesn't also have (see
below), but it is young. Test your program before relying on it, and please
report miscompiles.

## Results so far

Measured in the CEbox emulator against ez80-clang from CEdev v15.

**CE toolchain test suite** (`toolchain-tests/`, the toolchain's own
`test/**/autotest.json`, built with `COMPILER = gcc`): 80 of 81 pass. The one
left, `regression/i48routines`, uses clang's `"iyl"` inline-asm register
constraint, which GCC has no equivalent for. clang passes 81/81.

**GCC C torture suite** (`torture/`, `gcc.c-torture/execute`, 1,692 tests,
`-Os` for gcc and `-Oz` for clang, 91 skipped for features the target lacks
such as `__int128`, trampolines and threads):

| Compiler | Pass | Fail | Build error | Timeout |
|---|---|---|---|---|
| ez80-gcc | 1,555 | 6 | 20 | 20 |
| ez80-clang | 1,426 | 33 | 120 | 22 |

No test fails with gcc that passes with clang; 129 pass with gcc only. At `-O2`, gcc passes 1,558 and fails the same 6. All
remaining gcc failures also fail with clang, and none is a compiler bug.
Five assume `int` is 32 bits or a power of two (`990628-1`, `pr27364`,
`pr40668`, `pr48571-1`, and `pr81913`, where `~0xba64fc` is a 24-bit
`unsigned int`). `pr35456` hits the TI-OS float compare (`__fcmp`,
ROM 0x000274), which orders -0.0 below +0.0. Most build errors are things this
target can't express: vector sizes that aren't a multiple of the 3-byte `int`,
`__int128`, x86 inline asm.

**ABI cross-test** (`abitest/`): 6,000 checks of every argument and return
kind (`long long`, `__int48`, `float`, `long double`, structs, varargs,
bit-fields, VLAs, function pointers), each called clang to gcc and gcc to
clang. 0 mismatches at `-Os` and `-O2`.

**C23 `_BitInt`** (`bitint/`): 7,437 checks of 24- to 256-bit arithmetic,
shifts, comparisons, integer and floating-point conversions, multiplication
and division. All pass at `-Os` and `-O2`. (ez80-clang does not support `_BitInt` on this target.)

**Shards CE** (a full game, about 60 KB) built with ez80-gcc renders a
byte-identical frame after its built-in benchmark (32 seeded map generations,
32 renders). This table was measured before the code-size work described
below and has not been re-run since:

| Build | Size | Map generation | Rendering |
|---|---|---|---|
| ez80-clang `-Oz`, with LTO (CEdev default) | 62,177 B | 1394 ms/map | 11.42 fps |
| ez80-gcc `-Os` | 59,879 B | 1166 ms/map | 11.50 fps |
| ez80-gcc `-O2` | 83,149 B | 1149 ms/map | 12.06 fps |

**Differential benchmark** (`harness/`): 13 functions, 3,900 randomised
checks against the clang build, 0 mismatches at `-Os` and `-O2`. ez80-gcc
used 41% fewer cycles overall at `-Os` (0.59x clang). 16-bit compares,
shifts and logic run at 0.67x clang's cycles (`ops16`), and byte mixing
with `mlt` at 0.23x (`mix8`). Two functions are still slower at `-Os`:
`sum` (1.66x), because `i < n` keeps a signed up-counter there (at `-O2`
the counted-loop form brings it to 0.78x), and `dim1555` (1.06x). In
`dim1555`, clang proves that only the low 16 bits of some 24-bit math
matter and uses its 16-bit helpers.

**Code size, per function** (Shards CE's sources compiled without LTO, both
at `-Oz`): ez80-gcc emits 58,976 bytes of code against ez80-clang's 67,232
(12% smaller), and is smaller in every source file.

## Nightly builds

The [`nightly` release](https://github.com/cagscalclabs/gcc-ez80/releases/tag/nightly)
has prebuilt compilers for Windows, macOS (Apple Silicon and Intel) and Linux,
rebuilt by [`.github/workflows/nightly.yml`](.github/workflows/nightly.yml)
every night `main` has changed, or on demand from the Actions tab. Each
archive is laid out like CEdev: extract it into the folder that contains your
CEdev (v15+) folder, then follow `CEdev/share/ez80-gcc/README.txt` (apply the
makefile patch below and build with `make COMPILER=gcc`). The binaries are
self-contained (GMP/MPFR/MPC linked in) and include `libez80gcc.a`.

Before publishing, CI builds every CEdev example with `COMPILER=gcc`.
The emulator suites below aren't run in CI, because they need a calculator ROM.

## Building

Needs a C++ compiler, GNU make, git, and the GMP/MPFR/MPC libraries
(`brew install gmp mpfr libmpc`, or your distro's `-dev` packages).

```sh
./build.sh
```

This clones GCC 16.2.0 into `work/`, links `gcc-overlay/gcc/config/ez80` into
it, applies `patches/*.patch`, and installs the compiler to
`work/install/bin/ez80-gcc`. Run it again after editing the backend for an
incremental rebuild. See the top of `build.sh` for the settings (`PREFIX`,
`JOBS`, `GCC_VERSION`, `DOWNLOAD_PREREQS=1`, ...). `scripts/package.sh`
turns an install into a release archive.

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

With `COMPILER = gcc`, C files are compiled by ez80-gcc. With `LTO = YES`
(CEdev's default) each C file is compiled to GCC IR (`-flto`) and all of them
are compiled together into one `lto.s` (`ez80-gcc -x lto`), as CEdev does with
clang bitcode; unused functions are still dropped by `--gc-sections`. C++
files are built by ez80-clang without LTO. Assembly, libraries and linking are
unchanged. `CFLAGS` such as `-Oz`, `-Os` and `-O2` are passed through as-is.
C defaults to `-std=gnu17`, like ez80-clang. As with ez80-clang, a `main`
that takes parameters is emitted as `__main_argc_argv` (so CEdev's crt0 sets
up `argc`/`argv`), and call arguments are evaluated left to right. ez80-clang's `-mllvm <option>`
is accepted and ignored with a warning, and so is `-g` (no debug info).

Large `_BitInt` multiplication, division and float conversions call routines
that CEdev's runtime doesn't have. `runtime/build.sh` builds them into `libez80gcc.a` next
to the compiler, and `COMPILER = gcc` links it automatically.

Without the patch you can still call ez80-gcc yourself:

```sh
ez80-gcc -S -Os -nostdinc -isystem $CEDEV/include -D__TICE__=1 \
  -ffunction-sections -fdata-sections foo.c -o src/foo.s
```

and drop the `.s` file into a project's `src/`.

## Layout

| Path | What |
|---|---|
| `gcc-overlay/gcc/config/ez80/` | The backend: target macros, machine description, hooks, clang-compatible predefines and builtins (`ez80-c.cc`) |
| `patches/` | Changes to generic GCC code (below) |
| `build.sh` | Fetches GCC, applies the overlay and patches, builds `ez80-gcc` |
| `runtime/` | `libez80gcc.a`: `_BitInt` multiply/divide and float conversions |
| `cedev/makefile.mk.patch` | `COMPILER = gcc` switch for CEdev |
| `toolchain-tests/` | Runs the CE toolchain's test suite with either compiler (`run.sh`; `one.sh` per test; `peek.py` shows a program's screen; `trace.py` logs calls) |
| `torture/` | Runs GCC's `gcc.c-torture/execute` suite with both compilers and compares |
| `abitest/` | clang/gcc calling-convention cross-test |
| `bitint/` | `_BitInt` self-test |
| `harness/` | Differential test + cycle benchmark (clang vs gcc) |
| `bench/` | Benchmark and ABI probe sources |
| `shards-gcc/` | Builds Shards CE with ez80-gcc and benchmarks it against clang |
| `scripts/` | Shared settings (`env.sh`), a `cedev-config` shim for the patched makefile, size comparison, compile check |

GCC assumes in a few places that the word size divides every mode size or is
a power of two. The eZ80's word is 3 bytes, so `patches/` fixes those spots:

| Patch | Fixes |
|---|---|
| `config.gcc.patch` | Registers the `z80-none-elf` target |
| `c-parser-postfix-attrs.patch` | Attributes after a function declarator in a definition, as clang (and CEdev's headers) allow |
| `bool-lsb-abi.patch` | Only bit 0 of a `bool` argument or return value is defined in the CEdev ABI (clang returns `-1` for true) |
| `gimple-fold-clear-padding-unit.patch` | Padding clearing in word-sized units |
| `expmed-bitfield-units.patch` | Bit-fields wider than a word in 8-byte (`long long`) containers |
| `fold-bitfield-compare-pow2.patch` | Bit-field comparison folding with a 24-bit container |
| `vect-generic-word-multiple.patch` | Generic vector lowering when the vector size isn't a multiple of 3 bytes |
| `expmed-partial-word.patch` | Bit-field stores and loads whose last 3-byte word is partial (a 4-byte value split 3+1) use the mode of the remaining bytes, not a whole word (`pr60960`) |
| `combine-partial-word-subreg.patch` | combine doesn't widen a store into a subreg that would run past the end of its register (`pr60960`) |
| `expr-convert-known-range.patch` | Converting to `bool` (or another narrow unsigned type) skips the mask when the value is already known to fit, as with the 0/1 `int` that `&&` and `||` leave behind |
| `explow-align-sp-down.patch` | Adds a `STACK_DYNAMIC_ALIGN_DOWN` target macro: `alloca` and VLAs subtract the size and then round SP down (`res 0,l` on eZ80) instead of padding the size and rounding the pointer up with a shift helper. The result stays aligned, and SP moves by a steady amount, which is what `pr64242` checks |

## Testing

The scripts read their settings from the environment (see `scripts/env.sh`):

```sh
export CEDEV=~/CEdev
export CEBOX=/path/to/cebox          # the CEbox emulator
export CE_ROM=/path/to/your/CE.rom   # dump your own; never commit ROMs
export CE_LIBS=/path/to/clibs.8xg    # must match the installed CEdev

toolchain-tests/run.sh               # COMPILER=clang, TESTS="crt/exit ..."
python3 torture/run.py --jobs 8      # --compilers gcc --filter 'pr123' ...
abitest/build.sh && python3 abitest/run.py        # OPT=-O2 abitest/build.sh
runtime/build.sh && bitint/build.sh && python3 bitint/run.py
harness/build.sh && python3 harness/run.py
scripts/compare.sh bench/bench.c     # per-function size, clang vs gcc
SHARDS_DIR=/path/to/shards-ce scripts/try_shards.sh
```

`toolchain-tests/run.sh` checks out the toolchain at the tag matching the
installed CEdev and builds each test against a patched copy of
`makefile.mk`; your CEdev install is not modified. `torture/run.py` writes
`work/torture/results.json` and lists tests where one compiler passes and the
other doesn't.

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
- **`long long`, `__int48`, `float`, `long double`.** All operations call
  CEdev's `__ll*`, `__i48*`, `__f*` and `__d*` helpers with clang's register
  conventions (`long long` in BC:UDE:UHL, second operand on the stack).
- **Frames.** IX points at the frame. Slots more than 127 bytes away are
  reached by temporarily moving IX around the instruction.
- **TI-OS calls.** Functions declared `__attribute__((tiflags))` (as in
  CEdev's headers) get IY = `0xD00080` loaded before the call, and IY is
  treated as preserved across them.
- **16-bit `short`.** Compares go a byte at a time through A, because
  16-bit (`.sis`) arithmetic zeroes the upper byte of HL. AND/OR/XOR are
  inline; `>>1`, `>>8` and small left shifts are inline. Multiplies and other
  shifts call CEdev's `__smulu`/`__sshru`/`__sshrs`. Unsigned comparison
  results come straight from the carry flag.
- **`_BitInt`.** Little-endian 32-bit limbs; multiply, divide and float
  conversions call `runtime/`.
- **Code size tuning.** Branch lengths are measured from the emitted text
  (an exact eZ80 instruction-size table), so `jr` is used wherever it
  reaches. Other size work includes bit tests (`bit n,r`) for single-bit
  conditions, `add hl,hl` for sign tests, and `mlt` for byte-by-byte
  multiplies. Constant-size `memcpy`/`memset` and struct copies of
  non-local objects use inline `ldir`. Runs of byte stores share A, and a
  `float` result stays in A:UBC when the next operation is commutative.
- **Counted loops** (`-O2` only). Innermost loops count down to zero
  (`doloop_end`) instead of comparing an up-counter with the bound. This is
  faster but slightly larger, so it is off when optimizing for size.
- **Debug info.** None. `-g` (including CEdev's `make debug`) prints a
  warning and is otherwise ignored.
- **Disabled GCC features.** Auto-vectorisation, store merging, and turning
  division by a constant into a multiply all assume power-of-two word sizes,
  so they are switched off for this target.

## Limitations

- Inline asm can't name 8-bit halves of index registers (clang's `"iyl"`).
- `int` is 24-bit, so code that assumes 32-bit `int` (shifting by 24 to 31
  bits, for example) misbehaves exactly as it does with clang.
- No nested functions and no debug info.
- No Z80 (16-bit, non-ADL) code generation.
- C only. No libgcc (CEdev's runtime is used, plus `runtime/`).
- Emulator test suites have only been run on macOS (Apple Silicon). The other
  hosts are built and smoke-tested in CI.

## License

GPL-3.0-or-later, like GCC itself (see `LICENSE`). The backend is a GCC
derivative. Getting it into upstream GCC would additionally need
contributors' sign-off under GCC's DCO (or FSF copyright assignment).
