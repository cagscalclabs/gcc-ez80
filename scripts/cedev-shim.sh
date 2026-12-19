#!/bin/sh
# Create a cedev-config shim in DIR (default work/cedev-shim) whose
# --makefile is CEdev's makefile.mk with cedev/makefile.mk.patch applied
# (the COMPILER=gcc switch).  CEdev itself is never modified.  Prints the
# shim's bin directory, to put first on PATH.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${CEDEV:=$HOME/CEdev}"
SHIM=${1:-$ROOT/work/cedev-shim}
rm -rf "$SHIM"; mkdir -p "$SHIM/bin" "$SHIM/meta"
cp "$CEDEV/meta/makefile.mk" "$SHIM/meta/makefile.mk"
(cd "$SHIM" && patch -s -p1 < "$ROOT/cedev/makefile.mk.patch")
cat > "$SHIM/bin/cedev-config" <<EOS
#!/bin/sh
[ "\$1" = --makefile ] && { echo "$SHIM/meta/makefile.mk"; exit 0; }
exec "$CEDEV/bin/cedev-config" "\$@"
EOS
chmod +x "$SHIM/bin/cedev-config"
echo "$SHIM/bin"
