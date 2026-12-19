#!/bin/sh
# Build libez80gcc.a: runtime routines ez80-gcc calls that CEdev's libcrt
# does not provide (currently the _BitInt __mulbitint3/__divmodbitint4).
# Installed next to the compiler, where the COMPILER=gcc makefile mode
# links it from.
set -e
. "$(dirname "$0")/../scripts/env.sh"
cd "$(dirname "$0")"
OUT=$(dirname "$EZ80_GCC")/../lib/ez80-gcc
OBJ=../work/runtime-obj
rm -rf "$OBJ"; mkdir -p "$OBJ" "$OUT"
for c in *.c; do
  b=${c%.c}
  "$EZ80_GCC" -S -Os -ffunction-sections -fdata-sections -nostdinc \
    -isystem "$CEDEV/include" "$c" -o "$OBJ/$b.s"
  "$CEDEV/binutils/bin/z80-none-elf-as" -march=ez80+full "$OBJ/$b.s" \
    -o "$OBJ/$b.o"
done
rm -f "$OUT/libez80gcc.a"
"$CEDEV/binutils/bin/z80-none-elf-ar" rcs "$OUT/libez80gcc.a" "$OBJ"/*.o
echo "Installed: $(cd "$OUT" && pwd)/libez80gcc.a"
