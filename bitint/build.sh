#!/bin/sh
# Build the _BitInt self-check with ez80-gcc (COMPILER=gcc makefile mode,
# which links runtime/libez80gcc.a for __mulbitint3/__divmodbitint4).
set -e
. "$(dirname "$0")/../scripts/env.sh"
cd "$(dirname "$0")"
SHIM_BIN=$(../scripts/cedev-shim.sh)
PATH=$SHIM_BIN:$CEDEV/bin:$PATH make -s EZ80_GCC="$EZ80_GCC" 2>&1 \
  | grep -v 'GNU-stack\|deprecated\|^\[' || true
ls -l bin/BITINT.8xp
