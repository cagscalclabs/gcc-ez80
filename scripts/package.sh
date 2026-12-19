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
ez80-gcc: a GCC C compiler for the TI-84 Plus CE, for CEdev v15 or newer
========================================================================

Install
-------
This archive holds a CEdev folder containing only the new files. Extract it
on top of your existing CEdev so they merge in. Nothing CEdev already has
is replaced.

macOS / Linux, with CEdev at ~/CEdev (otherwise use the folder that
contains it instead of ~):

    tar -xzf ez80-gcc_*_nightly.tar.gz -C ~
    cd ~/CEdev && patch -p1 < share/ez80-gcc/makefile.mk.patch

Don't double-click the archive in Finder: that makes a separate CEdev
folder instead of merging into yours.

Windows, with CEdev at C:\CEdev: right-click the zip, choose Extract All,
and enter C:\ as the destination. Then, in Git Bash:

    cd /c/CEdev && patch -p1 < share/ez80-gcc/makefile.mk.patch

Use
---
Put COMPILER = gcc in your project's makefile, or build with

    make COMPILER=gcc

-Oz or -Os is recommended; -O2 is faster but larger.

Experimental: test your program before relying on it, and report problems
at https://github.com/cagscalclabs/gcc-ez80/issues

License: GPL-3.0-or-later (license/COPYING3). Programs you compile are not
affected (license/COPYING.RUNTIME). Source for this build: source-info.txt.
EOF

rm -f "$OUTPUT"
case $OUTPUT in
  *.zip) (cd "$STAGE" && zip -qr9 "$OUTPUT" CEdev) ;;
  *.tar.gz) tar -C "$STAGE" -czf "$OUTPUT" CEdev ;;
  *) echo "error: OUTPUT must end in .zip or .tar.gz" >&2; exit 1 ;;
esac
echo "Wrote $OUTPUT"
