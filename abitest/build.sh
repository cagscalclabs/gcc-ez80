#!/bin/sh
# Build the ABI test: ../abitest/abi.c compiled by ez80-clang (c_*) and by
# ez80-gcc (g_*), plus src/main.c.  OPT selects the gcc level (default -Os).
set -e
. "$(dirname "$0")/../scripts/env.sh"
cd "$(dirname "$0")"
mkdir -p obj
printf '#define F(n) g_##n\n#define OTHER(n) c_##n\n#include "../abi.c"\n' > obj/abi_g.c
"$EZ80_GCC" -S ${OPT:--Os} -nostdinc -isystem "$CEDEV/include" obj/abi_g.c -o src/abi_g.s
printf '#define F(n) c_##n\n#define OTHER(n) g_##n\n#include "../abi.c"\n' > obj/abi_c.c
"$CEDEV/bin/ez80-clang" -S -Oz -nostdinc -isystem "$CEDEV/include" \
  -mllvm -z80-gas-style -fno-addrsig -ffunction-sections -fdata-sections \
  -mllvm -profile-guided-section-prefix=false obj/abi_c.c -o src/abi_c.s
PATH=$CEDEV/bin:$PATH make -s 2>&1 | grep -v 'GNU-stack\|deprecated\|^\[' || true
ls -l bin/ABITEST.8xp
