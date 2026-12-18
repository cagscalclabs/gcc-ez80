# Shared settings for the gcc-ez80 scripts.  Source this file; override any
# variable in your environment.
#
#   CEDEV       CEdev toolchain (v15+, binutils based)   default ~/CEdev
#   EZ80_GCC    the ez80-gcc driver                      default ./work/install/bin/ez80-gcc
#   SHARDS_DIR  a Shards CE checkout (only for the shards-gcc rig)
#
# The emulator rigs (harness/run.py, shards-gcc/run_bench.py) also need:
#   CEBOX       CEbox binary
#   CE_ROM      a TI-84 Plus CE ROM image you dumped yourself (never commit it)
#   CE_LIBS     clibs.8xg (CE C libraries), for programs that use graphx etc.
GCC_EZ80_ROOT=$(cd "$(dirname "${0}")/.." 2>/dev/null && pwd)
: "${CEDEV:=$HOME/CEdev}"
: "${EZ80_GCC:=$GCC_EZ80_ROOT/work/install/bin/ez80-gcc}"
export CEDEV EZ80_GCC
if [ ! -x "$EZ80_GCC" ]; then
  echo "error: ez80-gcc not found at $EZ80_GCC (run ./build.sh or set EZ80_GCC)" >&2
  exit 1
fi
