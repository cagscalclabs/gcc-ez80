#!/bin/sh
# Run the CE C/C++ Toolchain's own test suite (test/**/autotest.json) with
# a chosen compiler, using the toolchain's normal `make` + `make test` flow.
#
#   COMPILER=gcc|clang   compiler for C sources (default gcc)
#   CE_ROM               TI-84 Plus CE ROM image (required, never committed)
#   CE_LIBS              clibs.8xg matching the installed CEdev (required)
#   JOBS                 parallel tests (default: CPU count)
#   ARCHIVED             build tests archived (default NO: OS 5.2 and older
#                        cannot run archived uncompressed programs)
#   TESTS                optional space-separated subset, e.g. "standalone/strtol"
#
# The toolchain is checked out at the tag matching the installed CEdev
# (cedev-config --version) into work/toolchain.  CEdev itself is not
# modified: a shim cedev-config points --makefile at a patched copy of
# makefile.mk (cedev/makefile.mk.patch) under work/cedev-shim.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/env.sh"
: "${CE_ROM:?set CE_ROM to a TI-84 Plus CE ROM}"
: "${CE_LIBS:?set CE_LIBS to clibs.8xg}"
COMPILER=${COMPILER:-gcc}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || nproc)}
WORK=$ROOT/work

VER=$("$CEDEV/bin/cedev-config" --version)
TC=$WORK/toolchain
if [ ! -d "$TC" ]; then
  git clone -q --depth 1 --branch "$VER" \
    https://github.com/CE-Programming/toolchain.git "$TC"
fi

SHIM_BIN=$("$ROOT/scripts/cedev-shim.sh" "$WORK/cedev-shim")

OUT=$WORK/tt-$COMPILER
rm -rf "$OUT"; mkdir -p "$OUT"
if [ -n "$TESTS" ]; then
  LIST=$(for t in $TESTS; do echo "$t"; done)
else
  LIST=$(cd "$TC/test" && find . -name autotest.json | sed 's|^\./||; s|/autotest.json$||' | sort)
fi

export PATH="$SHIM_BIN:$CEDEV/bin:$CEDEV/binutils/bin:$PATH"
export AUTOTESTER_ROM=$CE_ROM AUTOTESTER_LIBS_GROUP=$CE_LIBS
export COMPILER EZ80_GCC OUT TC

echo "$LIST" | xargs -P "$JOBS" -n 1 "$ROOT/toolchain-tests/one.sh" \
  | tee "$OUT/results.txt" | sort
echo "== $COMPILER: $(grep -c '^PASS' "$OUT/results.txt") pass," \
  "$(grep -c '^FAIL' "$OUT/results.txt") fail," \
  "$(grep -c '^BUILD' "$OUT/results.txt") build errors" \
  "of $(wc -l < "$OUT/results.txt" | tr -d ' ') (logs in $OUT/log)"
