#!/bin/sh
# Build and run one toolchain test; prints "PASS|FAIL|BUILD <test>".
# Called by run.sh with COMPILER, EZ80_GCC, OUT, TC and PATH exported.
t=$1; d=$OUT/src/$t; log=$OUT/log/$(echo "$t" | tr / _).log
mkdir -p "$(dirname "$d")" "$OUT/log"; cp -R "$TC/test/$t" "$d"
if [ -f "$d/src/gfx/convimg.yaml" ]; then make -C "$d" -s gfx >"$log" 2>&1; fi
# A compiler hang must not stall the whole run.
TO=""; command -v timeout >/dev/null && TO="timeout ${BUILD_TIMEOUT:-300}"
if ! $TO make -C "$d" -s COMPILER="$COMPILER" EZ80_GCC="$EZ80_GCC" ARCHIVED="${ARCHIVED:-NO}" >>"$log" 2>&1; then
  echo "BUILD $t"; exit 0
fi
if make -C "$d" -s test >>"$log" 2>&1; then echo "PASS  $t"; else echo "FAIL  $t"; fi
