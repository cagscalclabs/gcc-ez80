#!/usr/bin/env bash
# Builds one project with COMPILER=clang and COMPILER=gcc and writes:
#   OUT/asm-clang.s  the C/C++ assembly ez80-clang produced
#   OUT/asm-gcc.s    the same for ez80-gcc
#   OUT/asm.diff     diff -u of the two
# Each .s file is the project's generated assembly files concatenated in
# path order, each one under a "; ===== <source path> =====" header.  The
# first lines record the build result ("; build: ..."); diff-reporter.yml's
# report job reads them.  C++ is built by ez80-clang in both builds.
# Projects build with their own settings (LTO included): with LTO the C code
# is one lto.s, without it one section per source file.
#
# usage: diff_report.sh KIND SRC OUT
#   KIND  example | libtexce-matrix | khicas | lwip-ce
#   SRC   pristine project directory (copied before each build)
#   OUT   output directory
# env: CEDEV (its bin/ must be on PATH), JOBS (default 4),
#      HOST_CC (host C23 compiler for libtexce's case generator, default cc)
set -uo pipefail

kind=$1 src=$(cd "$2" && pwd) out=$3
: "${JOBS:=4}" "${HOST_CC:=cc}"
mkdir -p "$out"
out=$(cd "$out" && pwd)
# Both builds run in the same directory, so paths in the assembly match.
build=${RUNNER_TEMP:-/tmp}/diff-report-build

# Prints the object directories to collect from, one per line.
objdirs() {
  case $kind in
    libtexce-matrix) ls -d autotests/generated/matrix/*/obj 2>/dev/null ;;
    *) [ -d obj ] && echo obj ;;
  esac
}

# Runs the project's build in the current directory with $COMPILER set.
recipe() {
  case $kind in
    example|khicas)
      extra=()
      if [ "$kind" = khicas ]; then
        extra=(APPLANG=en VARIANT=normal)
        # src/graphic.c defines sdk_rgb and my_min with a plain C99 `inline`
        # and no extern declaration, so no out-of-line copy exists: clang
        # inlines every call, ez80-gcc does not and the link fails.  Make
        # them `static inline` (as k_csdk.c's sdk_rgb is), in both builds so
        # both compile the same source.
        sed 's/^inline /static inline /' src/graphic.c > src/graphic.c.tmp && mv src/graphic.c.tmp src/graphic.c
        # Its LTOFLAGS (?=) adds clang-only flags; gcc gets plain CFLAGS,
        # as lwip-ce's ce-libify.toml does.
        [ "$COMPILER" = gcc ] && extra+=('LTOFLAGS=$(CFLAGS)')
      fi
      if [ -f src/gfx/convimg.yaml ]; then make gfx || return; fi
      make -k -j"$JOBS" "${extra[@]}" ;;
    libtexce-matrix)
      # The autotest "matrix" suite: one program per case, all sharing src/tex.
      make -C autotests generate CC="$HOST_CC" || return
      rc=0
      for d in autotests/generated/matrix/*/; do
        if [ "$COMPILER" = gcc ]; then
          # A clang-only flag in the case template.
          sed 's/-fno-addrsig//' "$d/makefile" > "$d/makefile.tmp" && mv "$d/makefile.tmp" "$d/makefile"
        fi
        make -k -C "$d" -j"$JOBS" || rc=$?
      done
      return $rc ;;
    lwip-ce)
      # Built by ce-libify from ce-libify.toml's [app.make].
      ce-libify build ;;
    *) echo "unknown kind: $kind" >&2; return 2 ;;
  esac
}

# Prints the total size of the binaries the CEdev makefile linked:
# bin/$(NAME).8xp/.8ek/.8xv of each program, not the extra files a project
# makes from them (KhiCAS's app_tools installers, libtexce's case copies,
# convimg appvars, ce-libify's stub and installer appvars).
output_bytes() {
  local dir name f total=0
  case $kind in
    libtexce-matrix) dirs=$(ls -d autotests/generated/matrix/*/ 2>/dev/null) ;;
    *) dirs=. ;;
  esac
  for dir in $dirs; do
    if [ "$kind" = lwip-ce ]; then
      # ce-libify links the library as an app, named in [app]; bin/LWIP.8xv
      # is only the libload stub.
      name=$(python3 -c 'import tomllib; print(tomllib.load(open("ce-libify.toml", "rb"))["app"]["name"])')
    else
      name=$(sed -n 's/^NAME[[:space:]]*[:?]*=[[:space:]]*\([^[:space:]]*\).*/\1/p' "$dir/makefile" | head -1)
    fi
    for f in "$dir/bin/$name.8xp" "$dir/bin/$name.8ek" "$dir/bin/$name.8xv"; do
      [ -f "$f" ] && total=$((total + $(wc -c < "$f")))
    done
  done
  echo "$total"
}

# collect FILE: concatenates the generated assembly under each object
# directory.  Files with the same path (libtexce's shared src/tex) are taken
# once.  Excludes the startup code, icon, ce-libify tables and GCC LTO IR.
collect() {
  local file=$1 list label rel
  # Sources outside the project dir are under obj/<their absolute path>.
  local prefix=${build#/}/ phys
  phys=$(pwd -P); phys=${phys#/}/
  list=$(mktemp)
  while IFS= read -r dir; do
    find "$dir" -type f -name '*.s' ! -name '*.bc.s' ! -name crt0.s ! -name icon.s \
      ! -path '*/libify/*' | while IFS= read -r f; do
      rel=${f#"$dir"/}
      case $rel in
        "$prefix"*) label=${rel#"$prefix"} ;;
        "$phys"*) label=${rel#"$phys"} ;;
        *) label=$rel
           [ "$dir" = obj ] || label=${dir%/obj}/$rel ;;
      esac
      printf '%s\t%s\n' "$label" "$f"
    done
  done < <(objdirs) | sort -t "$(printf '\t')" -k1,1 -u > "$list"
  while IFS="$(printf '\t')" read -r label f; do
    printf '\n; ===== %s =====\n' "$label"
    cat "$f"
  done < "$list" >> "$file"
  rm -f "$list"
}

for compiler in clang gcc; do
  rm -rf "$build"
  cp -a "$src" "$build"
  log=$build.$compiler.log
  echo "::group::$compiler build"
  (cd "$build" && COMPILER=$compiler recipe) > "$log" 2>&1
  rc=$?
  cat "$log"
  echo "::endgroup::"
  [ $rc = 0 ] || echo "::warning::$kind $(basename "$src"): $compiler build exited $rc (assembly collected anyway)"

  bytes=$(cd "$build" && output_bytes)
  errors=$(grep -cE 'error:|internal compiler error' "$log")
  asm=$out/asm-$compiler.s
  {
    echo "; build: compiler=$compiler exit=$rc errors=$errors output_bytes=$bytes"
    echo "; $("${CEDEV:-}/bin/ez80-$compiler" --version 2>/dev/null | head -1)"
  } > "$asm"
  (cd "$build" && collect "$asm")
  echo "$compiler: exit $rc, $(grep -c '^; =====' "$asm") files, $(wc -l < "$asm" | tr -d ' ') lines, output $bytes bytes"
done
rm -rf "$build"

diff -u --label asm-clang.s --label asm-gcc.s "$out/asm-clang.s" "$out/asm-gcc.s" > "$out/asm.diff"
[ $? -le 1 ] || exit 2
exit 0
