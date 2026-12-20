# gcc-ez80

A GCC C compiler for the TI-84 Plus CE, for use with the
[CEdev](https://github.com/CE-Programming/toolchain) toolchain (v15 or newer).
It is an eZ80 backend for [GCC](https://gcc.gnu.org/), the GNU Compiler
Collection: the GCC 16.2.0 release sources with this repository's backend and
patches added.

It is a drop-in alternative to CEdev's ez80-clang. It uses the same calling
convention, so it works with CEdev's libraries, assembly and clang-built code.
It usually produces smaller and faster programs than clang.

**Experimental.** Test your program before relying on it, and please
[report problems](https://github.com/cagscalclabs/gcc-ez80/issues).

## Install

Download the archive for your system from the
[nightly release](https://github.com/cagscalclabs/gcc-ez80/releases/tag/nightly).

The archive holds a `CEdev` folder containing only the new files. Extract it
on top of your existing CEdev so they merge in; nothing CEdev already has is
replaced. Then patch CEdev's makefile so it can use gcc.

**macOS / Linux** (if CEdev is at `~/CEdev`; otherwise use the folder that
contains it instead of `~`):

```sh
tar -xzf ez80-gcc_*_nightly.tar.gz -C ~
cd ~/CEdev && patch -p1 < share/ez80-gcc/makefile.mk.patch
```

Don't double-click the archive in Finder: that makes a separate `CEdev`
folder instead of merging into yours.

**Windows** (if CEdev is at `C:\CEdev`): right-click the zip, choose
*Extract All*, and enter `C:\` as the destination. Then, in Git Bash:

```sh
cd /c/CEdev && patch -p1 < share/ez80-gcc/makefile.mk.patch
```

## Use

Add this to your project's makefile:

```make
COMPILER = gcc
```

or build with `make COMPILER=gcc`. Everything else (`CFLAGS`, LTO, assembly,
C++) works as before. `-Oz` or `-Os` is recommended; `-O2` is faster but
larger.

## Limitations

- C only; C++ files are still built by clang.
- No debug info (`-g` is ignored with a warning).
- No Z80 (non-ADL) mode and no nested functions.
- Inline asm can't use clang's `"iyl"`-style register constraints.

## Custom backend features



## Building from source

Needs a C++ compiler, make, git, and GMP/MPFR/MPC
(`brew install gmp mpfr libmpc`, or your distro's `-dev` packages).

```sh
./build.sh
```

The compiler is installed to `work/install/bin/ez80-gcc`. Point a project at
it with `EZ80_GCC=/path/to/ez80-gcc` (the makefile patch is in `cedev/`).

## License

GPL-3.0-or-later, like GCC (see `LICENSE`). Programs you compile are not
affected.
