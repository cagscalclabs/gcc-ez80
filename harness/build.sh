#!/bin/sh
# Build the differential test program: bench/bench.c compiled by ez80-clang
# (c_* reference) and by ez80-gcc (g_* under test), plus src/main.c.
# OPT selects the gcc optimisation level (default -Os).
set -e
. "$(dirname "$0")/../scripts/env.sh"
cd "$(dirname "$0")"
mkdir -p obj
printf '#define F(n) g_##n\n#include "../../bench/bench.c"\n' > obj/bench_g.c
"$EZ80_GCC" -S ${OPT:--Os} -nostdinc obj/bench_g.c -o src/bench_g.s
# Reference half: precompiled so CEdev's LTO cannot inline or specialise it.
printf '#define F(n) c_##n\n#include "../../bench/bench.c"\n' > obj/bench_c.c
"$CEDEV/bin/ez80-clang" -S -Oz -nostdinc -mllvm -z80-gas-style -fno-addrsig \
  -ffunction-sections -fdata-sections -mllvm -profile-guided-section-prefix=false \
  obj/bench_c.c -o src/bench_c.s
PATH=$CEDEV/bin:$PATH make -s 2>&1 | grep -v 'GNU-stack\|deprecated\|^\[' || true
ls -l bin/GCCTEST.8xp
