#!/bin/sh
# Assemble a release archive of ez80-gcc laid out like CEdev, so it can be
# extracted over an existing CEdev install:
#
#   CEdev/bin/ez80-gcc[.exe]                     the driver (CEdev's makefile
#                                                default for EZ80_GCC)
#   CEdev/libexec/gcc/z80-none-elf/<ver>/cc1     the compiler proper
#   CEdev/lib/gcc/z80-none-elf/<ver>/            GCC's own headers
#   CEdev/lib/ez80-gcc/libez80gcc.a              runtime (_BitInt helpers)
#   CEdev/share/ez80-gcc/                        readme, makefile patch,
#                                                licenses, source revision
#
# Usage: package.sh PREFIX LIBEZ80GCC GCC_SRC OUTPUT
#   PREFIX      a `make install-strip-gcc` tree from build.sh
#   LIBEZ80GCC  libez80gcc.a from runtime/build.sh
#   GCC_SRC     the GCC source tree it was built from (for license files),
#               or a copy of its COPYING.RUNTIME and gcc/BASE-VER plus a
#               REVISION file holding the commit
#   OUTPUT      archive to write; .zip or .tar.gz decides the format
set -eu
[ $# -eq 4 ] || { sed -n '2,17p' "$0" >&2; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=$(cd "$1" && pwd)
LIB=$2
GCC_SRC=$(cd "$3" && pwd)
case $4 in /*) OUTPUT=$4 ;; *) OUTPUT=$PWD/$4 ;; esac

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
D=$STAGE/CEdev
mkdir -p "$D/bin" "$D/lib/ez80-gcc" "$D/share/ez80-gcc/license"

# Driver and preprocessor only; gcov, gcc-ar/nm/ranlib and lto-dump are
# of no use without a GCC-built libgcc and linker plugin.
for t in gcc cpp; do
  for f in "$PREFIX/bin/ez80-$t" "$PREFIX/bin/ez80-$t.exe"; do
    [ -f "$f" ] && cp "$f" "$D/bin/"
  done
done
[ -n "$(ls "$D/bin")" ] || { echo "error: no ez80-gcc in $PREFIX/bin" >&2; exit 1; }

cp -R "$PREFIX/libexec" "$D/"
cp -R "$PREFIX/lib/gcc" "$D/lib/"
find "$D" -depth \( -name plugin -o -name install-tools \) -exec rm -rf {} +
# lto1 stays: CEdev's makefile (LTO = YES) runs `ez80-gcc -x lto` itself.
# collect2, lto-wrapper and the linker plugin are only for GCC-driven
# links; CEdev links with its own ld.
find "$D/libexec" \( -name 'collect2*' -o -name 'lto-wrapper*' -o -name 'liblto_plugin*' \) -exec rm -f {} +

cp "$LIB" "$D/lib/ez80-gcc/libez80gcc.a"

S=$D/share/ez80-gcc
cp "$ROOT/cedev/makefile.mk.patch" "$S/"
cp "$ROOT/LICENSE" "$S/license/COPYING3"
cp "$GCC_SRC/COPYING.RUNTIME" "$S/license/COPYING.RUNTIME"
{
  echo "ez80-gcc: https://github.com/cagscalclabs/gcc-ez80"
  echo "ez80-gcc commit: $(git -C "$ROOT" rev-parse HEAD 2>/dev/null || echo unknown)"
  rev=$(cat "$GCC_SRC/REVISION" 2>/dev/null || git -C "$GCC_SRC" rev-parse HEAD 2>/dev/null || echo unknown)
  echo "GCC: $(cat "$GCC_SRC/gcc/BASE-VER") ($rev)"
  echo "Built: $(date -u +%Y-%m-%dT%H:%MZ)"
} > "$S/source-info.txt"
cat > "$S/README.txt" <<'EOF'
ez80-gcc: an experimental GCC C compiler for the TI-84 Plus CE (eZ80)
=====================================================================

This archive is laid out like CEdev. Extract it into the folder that
contains your CEdev folder, so its files land in CEdev/bin, CEdev/libexec,
CEdev/lib and CEdev/share. Nothing CEdev already has is replaced.

Needs CEdev v15 or newer (the binutils-based toolchain).

Selecting the compiler
----------------------
CEdev's makefile needs a small patch that adds a COMPILER setting. From
inside your CEdev folder:

    patch -p1 < share/ez80-gcc/makefile.mk.patch

(On Windows, `patch` comes with Git for Windows.) Then build a project with

    make COMPILER=gcc

or put `COMPILER = gcc` in its makefile. C files are compiled by ez80-gcc
and, with LTO = YES (CEdev's default), optimized together by ez80-gcc's
LTO; C++, assembly, libraries and linking are unchanged.

Without the patch you can still compile a file yourself:

    ez80-gcc -S -Os -nostdinc -isystem <CEdev>/include -D__TICE__=1 \
      -ffunction-sections -fdata-sections foo.c -o src/foo.s

and add the .s file to a project's src folder.

Notes
-----
* Nightly builds are untested on hardware beyond the project's CI and
  emulator test suites. Report problems at
  https://github.com/cagscalclabs/gcc-ez80/issues
* -g is accepted but no debug information is produced. ez80-clang's
  -mllvm options are accepted and ignored with a warning.
* GCC is free software under the GPL (license/COPYING3). Programs you
  compile are not affected: the runtime library is covered by the GCC
  Runtime Library Exception (license/COPYING.RUNTIME). Source code for
  this build is listed in source-info.txt.
EOF

rm -f "$OUTPUT"
case $OUTPUT in
  *.zip) (cd "$STAGE" && zip -qr9 "$OUTPUT" CEdev) ;;
  *.tar.gz) tar -C "$STAGE" -czf "$OUTPUT" CEdev ;;
  *) echo "error: OUTPUT must end in .zip or .tar.gz" >&2; exit 1 ;;
esac
echo "Wrote $OUTPUT"
