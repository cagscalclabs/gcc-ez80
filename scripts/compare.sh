#!/bin/sh
# Usage: scripts/compare.sh file.c [extra cflags]
# Compiles FILE with ez80-clang (-Oz) and ez80-gcc (-Os), assembles both with
# CEdev's GNU as, and prints per-function code size side by side.
set -e
. "$(dirname "$0")/env.sh"
SRC="$1"; shift
B=$(basename "$SRC" .c)
OUT=$(dirname "$SRC")
"$CEDEV/bin/ez80-clang" -S -Oz -nostdinc -mllvm -z80-gas-style -fno-addrsig \
  -ffunction-sections -fdata-sections "$@" "$SRC" -o "$OUT/$B.clang.s"
"$EZ80_GCC" -S -Os -nostdinc -ffunction-sections -fdata-sections \
  "$@" "$SRC" -o "$OUT/$B.gcc.s"
for c in clang gcc; do
  "$CEDEV/binutils/bin/z80-none-elf-as" -march=ez80+full "$OUT/$B.$c.s" -o "$OUT/$B.$c.o"
  "$CEDEV/binutils/bin/z80-none-elf-size" -A "$OUT/$B.$c.o" \
    | awk '/^\.text\./{sub(/^\.text\./,"",$1); sub(/^_/,"",$1); print $1, $2}' \
    | sort > "$OUT/$B.$c.sizes"
done
printf '%-14s %7s %7s\n' function clang gcc
join -a1 -a2 -e - -o 0,1.2,2.2 "$OUT/$B.clang.sizes" "$OUT/$B.gcc.sizes" \
  | awk '{printf "%-14s %7s %7s\n",$1,$2,$3; if($2!="-")c+=$2; if($3!="-")g+=$3}
         END{printf "%-14s %7d %7d\n","TOTAL",c,g}'
