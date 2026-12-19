#!/bin/sh
# Build ez80-gcc: fetch stock GCC, overlay the eZ80 backend, build and
# install the C compiler.
#
# Environment (all optional):
#   GCC_VERSION  GCC release to build against        (default 16.2.0)
#   WORK         scratch directory for source/build  (default ./work)
#   PREFIX       install prefix                      (default $WORK/install)
#   JOBS         parallel make jobs                  (default: CPU count)
#   GMP_PREFIX / MPFR_PREFIX / MPC_PREFIX  locations of the GCC host
#                libraries, if configure can't find them on its own.
#                With Homebrew these are filled in automatically.
#   DOWNLOAD_PREREQS=1  build gmp/mpfr/mpc in-tree instead
#                (runs GCC's contrib/download_prerequisites).  The
#                release builds use this so the binaries are self-contained.
#   GCC_GIT      GCC repository to clone   (default gcc.gnu.org; CI uses the
#                GitHub mirror https://github.com/gcc-mirror/gcc)
#   CONFIGURE_EXTRA  extra arguments for GCC's configure
#   INSTALL_TARGET   install-gcc (default) or install-strip-gcc
set -eu

ROOT=$(cd "$(dirname "$0")" && pwd)
GCC_VERSION=${GCC_VERSION:-16.2.0}
WORK=${WORK:-$ROOT/work}
SRC=$WORK/gcc-$GCC_VERSION
BUILD=$WORK/build-$GCC_VERSION
PREFIX=${PREFIX:-$WORK/install}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}
GCC_GIT=${GCC_GIT:-https://gcc.gnu.org/git/gcc.git}
CONFIGURE_EXTRA=${CONFIGURE_EXTRA:-}
INSTALL_TARGET=${INSTALL_TARGET:-install-gcc}

mkdir -p "$WORK"

# 1. Stock GCC sources.
if [ ! -d "$SRC" ]; then
  echo ">> fetching GCC $GCC_VERSION"
  git clone --depth 1 --branch "releases/gcc-$GCC_VERSION" \
    "$GCC_GIT" "$SRC"
fi

# 2. Overlay the backend.  A symlink, so edits in gcc-overlay/ are picked
#    up by the next `make` without copying.
DEST=$SRC/gcc/config/ez80
if [ -e "$DEST" ] && [ ! -L "$DEST" ]; then
  echo "error: $DEST exists and is not a symlink; move it away first" >&2
  exit 1
fi
ln -sfn "$ROOT/gcc-overlay/gcc/config/ez80" "$DEST"

# 3. Apply patches/*.patch (config.gcc registration plus small generic
#    fixes).  Re-applied from pristine sources whenever any patch changes;
#    the applied set is remembered in the source tree.
APPLIED="$SRC/.ez80-patches"
if ! cat "$ROOT"/patches/*.patch | cmp -s - "$APPLIED"; then
  echo ">> applying patches"
  for p in "$ROOT"/patches/*.patch; do
    files=$(sed -n 's|^+++ b/||p' "$p")
    (cd "$SRC" && git checkout -q -- $files)
  done
  for p in "$ROOT"/patches/*.patch; do
    patch -s -d "$SRC" -p1 < "$p"
  done
  cat "$ROOT"/patches/*.patch > "$APPLIED"
fi

# 4. Host libraries.
LIBS=""
if [ "${DOWNLOAD_PREREQS:-0}" = 1 ]; then
  [ -d "$SRC/gmp" ] || (cd "$SRC" && ./contrib/download_prerequisites)
elif command -v brew >/dev/null 2>&1; then
  for f in gmp mpfr libmpc; do
    brew list --versions "$f" >/dev/null 2>&1 || {
      echo "error: brew install gmp mpfr libmpc" >&2; exit 1; }
  done
  GMP_PREFIX=${GMP_PREFIX:-$(brew --prefix)}
  MPFR_PREFIX=${MPFR_PREFIX:-$(brew --prefix)}
  MPC_PREFIX=${MPC_PREFIX:-$(brew --prefix)}
fi
[ -n "${GMP_PREFIX:-}" ] && LIBS="$LIBS --with-gmp=$GMP_PREFIX"
[ -n "${MPFR_PREFIX:-}" ] && LIBS="$LIBS --with-mpfr=$MPFR_PREFIX"
[ -n "${MPC_PREFIX:-}" ] && LIBS="$LIBS --with-mpc=$MPC_PREFIX"

# 5. Configure (once), build, install.
mkdir -p "$BUILD"
cd "$BUILD"
if [ ! -f Makefile ]; then
  echo ">> configuring"
  # Run configure through a relative path ($BUILD and $SRC are siblings
  # under $WORK) so srcdir stays relative.  In-tree GMP's configure writes
  # `#include "$srcdir/gmp-h.in"` into its test programs; with an absolute
  # MSYS2 path (/d/a/...) the native Windows compiler can't open it, and
  # configure fails with "mp_limb_t doesn't seem to work".
  # shellcheck disable=SC2086
  "../$(basename "$SRC")/configure" \
    --target=z80-none-elf \
    --program-prefix=ez80- \
    --prefix="$PREFIX" \
    --enable-languages=c \
    --disable-nls --disable-libssp --disable-multilib --disable-bootstrap \
    --disable-werror --without-headers --without-isl \
    $LIBS $CONFIGURE_EXTRA
fi
echo ">> building (this takes a while the first time)"
make -j"$JOBS" all-gcc
make "$INSTALL_TARGET"
echo
echo "Installed: $PREFIX/bin/ez80-gcc"
