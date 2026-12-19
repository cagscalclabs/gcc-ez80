#!/bin/sh
# Build Shards CE entirely from ez80-gcc output and link it with CEdev.
# Needs SHARDS_DIR (a checkout that has been built once with clang, so its
# generated sprite sources exist in obj/gfx).
# OPT = gcc optimisation level (default -Os); EXTRA = extra flags, e.g.
# EXTRA=-DBENCHMARK for Shards' built-in benchmark.
set -e
. "$(dirname "$0")/../scripts/env.sh"
: "${SHARDS_DIR:?set SHARDS_DIR to a Shards CE checkout}"
cd "$(dirname "$0")"
rm -rf src obj bin
mkdir -p src
for f in "$SHARDS_DIR"/src/*.c "$SHARDS_DIR"/obj/gfx/*.c; do
  b=$(basename "$f" .c)
  "$EZ80_GCC" -S ${OPT:--Os} ${EXTRA:-} -nostdinc -isystem "$CEDEV/include" \
    -I"$SHARDS_DIR/src" -I"$SHARDS_DIR/obj/gfx" -D__TICE__=1 -DNDEBUG=1 \
    -ffunction-sections -fdata-sections "$f" -o "src/$b.s"
done
cp "$SHARDS_DIR"/src/asm/*.s src/
# CEdev's LTO link step needs at least one clang-compiled bitcode file.
echo "char gcc_ez80_lto_stub;" > src/stub.c
PATH=$CEDEV/bin:$PATH make -s 2>&1 | grep -v 'GNU-stack\|deprecated\|^\[' || true
ls -l bin/SHARDS.8xp
