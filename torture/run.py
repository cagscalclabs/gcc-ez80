#!/usr/bin/env python3
"""Run GCC's C torture tests (gcc.c-torture/execute) on the emulated
TI-84 Plus CE, built by ez80-gcc and/or ez80-clang through CEdev's
makefile, and compare the two.

Each test is a C program that calls abort() on failure and exits with 0
on success.  CEdev's crt0 funnels every way out of a program (return from
main, exit, _Exit, abort -> status 6) through one instruction with the
status in HL; a breakpoint there gives the result.

usage: run.py [--compilers gcc,clang] [--opt -Os] [--jobs N] [--filter RE]
              [--limit N] [--out DIR]

Environment: CEBOX, CE_ROM, CEDEV, EZ80_GCC (see ../scripts/env.sh), and
GCC_SRC (default ../work/gcc-<version>) for the testsuite sources.
"""
import argparse, concurrent.futures as cf, glob, json, os, re, shutil
import subprocess, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def env(name, default=None):
    v = os.environ.get(name, default)
    if v is None:
        sys.exit(f"set {name}")
    return v


CEDEV = env("CEDEV", os.path.expanduser("~/CEdev"))
EZ80_GCC = env("EZ80_GCC", os.path.join(ROOT, "work/install/bin/ez80-gcc"))

# dg-require-effective-target / dg-skip-if keywords that a 24-bit int,
# 24-bit pointer, no-OS target cannot meet.
UNSUPPORTED = {
    "int32plus", "int32", "size32plus", "ptr32plus", "lp64", "ilp32",
    "trampolines", "nonlocal_goto", "signal", "large_double", "int128", "sync_int_long", "sync_char_short",
    "pthread", "tls", "mmap", "fpic", "fstack_protector", "freorder",
    "ucn", "vect_int", "ptr_eq_long", "dfp", "fenv", "fenv_exceptions",
    "builtin_eh_return", "split_stack", "c99_runtime", "simulator",
}

# Tests whose expected result depends on a 32-bit int (undefined behaviour
# with the eZ80's 24-bit int), with the reason.
INVALID_ON_EZ80 = {
    "20140425-1": "shifts a 24-bit unsigned by 31 (UB)",
}


def classify(path):
    """Return None if the test should run, else a skip reason."""
    name = os.path.splitext(os.path.basename(path))[0]
    if name in INVALID_ON_EZ80:
        return INVALID_ON_EZ80[name]
    src = open(path, errors="replace").read()
    for m in re.finditer(r"dg-require-effective-target\s+(\w+)", src):
        if m.group(1) in UNSUPPORTED:
            return "requires " + m.group(1)
    if re.search(r"dg-skip-if.*\{\s*\*-\*-\*\s*\}", src):
        return "dg-skip-if *-*-*"
    if "dg-additional-sources" in src:
        return "multi-file"
    if re.search(r"\b(setjmp|longjmp|signal|fork|pthread_|__builtin_apply|__builtin_return_address|__builtin_frame_address)\b", src):
        return "unsupported runtime feature"
    return None


def test_options(path, compiler):
    """Flags from untargeted dg-options / dg-additional-options lines, as
    GCC's own runner would add them.  clang gets the dialect-related subset
    (with -fpermissive mapped to its warning switches)."""
    src = open(path, errors="replace").read()
    flags = []
    for m in re.finditer(r'dg-(?:additional-)?options\s+"([^"]*)"\s*(\{[^}]*)?',
                         src):
        if m.group(2) and "target" in m.group(2):
            continue
        flags += m.group(1).split()
    if compiler == "gcc":
        return flags
    keep = []
    for f in flags:
        if f == "-fpermissive":
            keep += ["-Wno-error=implicit-int",
                     "-Wno-error=implicit-function-declaration",
                     "-Wno-error=int-conversion",
                     "-Wno-error=incompatible-pointer-types"]
        elif re.match(r"-std=|-fwrapv$|-fno-strict-overflow$|-fgnu89-inline$"
                      r"|-ffast-math$|-fno-inline$|-fno-builtin", f):
            keep.append(f)
    return keep


MAKEFILE = """NAME = T
DESCRIPTION = "torture"
COMPRESSED = NO
ARCHIVED = NO
CFLAGS = -w {opt} {extra}
include $(shell cedev-config --makefile)
"""


def shim_dir():
    """A cedev-config shim pointing at the COMPILER-patched makefile."""
    shim = os.path.join(ROOT, "work/torture-shim")
    os.makedirs(os.path.join(shim, "bin"), exist_ok=True)
    os.makedirs(os.path.join(shim, "meta"), exist_ok=True)
    mk = os.path.join(shim, "meta/makefile.mk")
    shutil.copy(os.path.join(CEDEV, "meta/makefile.mk"), mk)
    subprocess.run(["patch", "-s", "-p1", "-i",
                    os.path.join(ROOT, "cedev/makefile.mk.patch")],
                   cwd=shim, check=True)
    cfg = os.path.join(shim, "bin/cedev-config")
    with open(cfg, "w") as f:
        f.write('#!/bin/sh\n[ "$1" = --makefile ] && { echo "%s"; exit 0; }\n'
                'exec "%s/bin/cedev-config" "$@"\n' % (mk, CEDEV))
    os.chmod(cfg, 0o755)
    return os.path.join(shim, "bin")


def build(test, compiler, opt, out, path_env):
    name = os.path.splitext(os.path.basename(test))[0]
    d = os.path.join(out, compiler, name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(os.path.join(d, "src"))
    shutil.copy(test, os.path.join(d, "src/main.c"))
    with open(os.path.join(d, "makefile"), "w") as f:
        f.write(MAKEFILE.format(opt=opt if compiler == "gcc" else "-Oz",
                                extra=" ".join(
                                    ["-I" + os.path.dirname(os.path.abspath(test))]
                                    + test_options(test, compiler))))
    e = dict(os.environ, PATH=path_env)
    r = subprocess.run(["make", "-s", f"COMPILER={compiler}",
                        f"EZ80_GCC={EZ80_GCC}"], cwd=d, env=e,
                       capture_output=True, text=True, timeout=300)
    log = r.stdout + r.stderr
    open(os.path.join(d, "build.log"), "w").write(log)
    prog = os.path.join(d, "bin/T.8xp")
    if r.returncode or not os.path.exists(prog):
        first = next((l for l in log.splitlines()
                      if "error" in l or "undefined" in l), "build failed")
        return None, first.strip()[:160]
    return prog, None


class Calc:
    """One CEbox session, booted once and restored for every test."""

    def __init__(self, cebox, rom):
        self.p = subprocess.Popen([cebox, "serve"], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, text=True, bufsize=1)
        self.nid = 0
        self.call("open", rom=rom)
        self.call("run", frames=120)
        self.call("press", keys=["clear"])
        self.call("snapshot", name="home")

    def call(self, cmd, **args):
        self.nid += 1
        self.p.stdin.write(json.dumps({"id": self.nid, "command": cmd,
                                       "arguments": args}) + "\n")
        self.p.stdin.flush()
        res = json.loads(self.p.stdout.readline())
        if not res.get("ok"):
            raise RuntimeError(f"{cmd}: {res.get('error')}")
        return res["result"]

    def run_program(self, prog, frames):
        mapfile = open(prog[:-4] + ".map").read()
        m = re.search(r"0x([0-9a-f]+)\s+_exit\.sp\b", mapfile)
        if not m:
            return "error", "no _exit.sp in map"
        stop = int(m.group(1), 16) - 1   # the `ld sp, nn` holding the status
        self.call("restore", name="home")
        try:
            for b in self.call("breakpoints").get("breakpoints", []):
                self.call("remove_breakpoint", address=b["address"])
        except Exception:
            pass
        self.call("send_file", paths=[prog])
        self.call("add_breakpoint", address=stop)
        # OS 5.2: run assembly programs through Asm( from the catalog.
        self.call("press", keys=["clear"])
        self.call("press", keys=["2nd", "0"])
        self.call("press", keys=["down"] * 6 + ["enter"])
        self.call("press", keys=["prgm"])
        self.call("press", keys=["enter"])
        self.call("press", keys=["enter"], no_wait=True)
        r = self.call("run", frames=frames)
        if r.get("stopped") != "breakpoint":
            return "timeout", r.get("stopped")
        hl = self.call("registers")["hl"]
        hl = int(hl, 16) if isinstance(hl, str) else hl
        if hl == 0:
            return "pass", None
        return "fail", "abort" if hl == 6 else f"exit {hl}"

    def close(self):
        try:
            self.p.stdin.close()
            self.p.wait(timeout=5)
        except Exception:
            self.p.kill()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--compilers", default="gcc,clang")
    ap.add_argument("--opt", default="-Os")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--filter", default="")
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--frames", type=int, default=60 * 30)
    ap.add_argument("--out", default=os.path.join(ROOT, "work/torture"))
    a = ap.parse_args()

    cebox, rom = env("CEBOX"), env("CE_ROM")
    gcc_src = env("GCC_SRC", next(iter(sorted(glob.glob(
        os.path.join(ROOT, "work/gcc-*")))), ""))
    tests = sorted(glob.glob(os.path.join(
        gcc_src, "gcc/testsuite/gcc.c-torture/execute/*.c")))
    if a.filter:
        tests = [t for t in tests if re.search(a.filter, os.path.basename(t))]
    if a.limit:
        tests = tests[:a.limit]
    compilers = a.compilers.split(",")
    path_env = os.pathsep.join([shim_dir(), os.path.join(CEDEV, "bin"),
                                os.path.join(CEDEV, "binutils/bin"),
                                os.environ["PATH"]])
    os.makedirs(a.out, exist_ok=True)

    results = {}
    skipped = {}
    todo = []
    for t in tests:
        name = os.path.splitext(os.path.basename(t))[0]
        why = classify(t)
        if why:
            skipped[name] = why
        else:
            todo.append(t)
    print(f"{len(tests)} tests, {len(skipped)} skipped, {len(todo)} to run "
          f"with {compilers}", flush=True)

    # Build everything first.
    t0 = time.time()
    progs = {}
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        futs = {ex.submit(build, t, c, a.opt, a.out, path_env): (t, c)
                for t in todo for c in compilers}
        for f in cf.as_completed(futs):
            t, c = futs[f]
            name = os.path.splitext(os.path.basename(t))[0]
            try:
                prog, err = f.result()
            except Exception as e:
                prog, err = None, str(e)[:160]
            if prog:
                progs[(name, c)] = prog
            else:
                results.setdefault(name, {})[c] = ("build", err)
    print(f"built in {time.time() - t0:.0f}s", flush=True)

    # Run on a pool of emulators.
    work = list(progs.items())
    lock = threading.Lock()

    def worker():
        calc = Calc(cebox, rom)
        try:
            while True:
                with lock:
                    if not work:
                        return
                    (name, c), prog = work.pop()
                try:
                    res = calc.run_program(prog, a.frames)
                except Exception as e:
                    res = ("error", str(e)[:160])
                    calc.close()
                    calc = Calc(cebox, rom)
                with lock:
                    results.setdefault(name, {})[c] = res
        finally:
            calc.close()

    t0 = time.time()
    threads = [threading.Thread(target=worker) for _ in range(a.jobs)]
    for th in threads:
        th.start()
    for th in threads:
        th.join()
    print(f"ran in {time.time() - t0:.0f}s", flush=True)

    json.dump({"results": results, "skipped": skipped, "opt": a.opt},
              open(os.path.join(a.out, "results.json"), "w"), indent=1)

    # Summary.
    for c in compilers:
        st = {}
        for r in results.values():
            k = r.get(c, ("missing",))[0]
            st[k] = st.get(k, 0) + 1
        print(f"{c:6} " + "  ".join(f"{k}={v}" for k, v in sorted(st.items())))
    if "gcc" in compilers and "clang" in compilers:
        worse = sorted(n for n, r in results.items()
                       if r.get("clang", ("",))[0] == "pass"
                       and r.get("gcc", ("",))[0] != "pass")
        better = sorted(n for n, r in results.items()
                        if r.get("gcc", ("",))[0] == "pass"
                        and r.get("clang", ("",))[0] != "pass")
        print(f"gcc fails where clang passes: {len(worse)}")
        for n in worse:
            print(f"  {n}: {results[n]['gcc']}")
        print(f"gcc passes where clang fails: {len(better)}")
        with open(os.path.join(a.out, "gcc-regressions.txt"), "w") as f:
            for n in worse:
                f.write(f"{n}\t{results[n]['gcc']}\n")


if __name__ == "__main__":
    main()
