#!/bin/sh
# Compile every Shards CE source file with ez80-gcc and report pass/fail.
# Usage: SHARDS_DIR=/path/to/shards-ce scripts/try_shards.sh   (OPT=-O2 optional)
. "$(dirname "$0")/env.sh"
: "${SHARDS_DIR:?set SHARDS_DIR to a Shards CE checkout}"
OUT=${OUT:-/tmp/gcc-ez80-shards}; mkdir -p "$OUT"
cd "$SHARDS_DIR"
for f in src/*.c; do
  b=$(basename "$f" .c)
  if "$EZ80_GCC" -S ${OPT:--Os} -nostdinc -isystem "$CEDEV/include" -Isrc -Iobj/gfx \
      -D__TICE__=1 -DNDEBUG=1 -ffunction-sections -fdata-sections "$f" -o "$OUT/$b.s" 2>"$OUT/$b.err"; then
    echo "OK   $b"
  else
    echo "FAIL $b: $(grep -m1 -E 'error|internal' "$OUT/$b.err")"
  fi
done
