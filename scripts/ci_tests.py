#!/usr/bin/env python3
"""Build and run every CEdev autotest with ez80-gcc, like the CE toolchain's CI.

Every directory under the given roots that holds an autotest.json is copied,
built with `make COMPILER=gcc COMPRESSED=<mode>` and run with `make test`
(cemu-autotester).  Exits 1 if any test fails to build or fails to run.

Usage:
  ci_tests.py --cedev DIR --rom FILE|DIR --libs clibs.8xg --work DIR
              [--compressed NO,YES] [--jobs N] ROOT [ROOT...]

The ROOTs are test trees, e.g. toolchain/test and CEdev/examples.  CEdev's
makefile.mk must already have cedev/makefile.mk.patch applied and ez80-gcc
installed into CEdev (scripts/package.sh layout).
"""
import argparse
import concurrent.futures as cf
import os
import shutil
import subprocess
import sys

BUILD_TIMEOUT = 600
TEST_TIMEOUT = 300

# Tests that are not run, with the reason (shown in the log and summary).
# Keys are paths relative to the copied roots, e.g. "test/regression/x".
SKIP = {
    "test/regression/i48routines":
        "uses ez80-clang-only inline asm constraints (\"iyl\" = immediate "
        "or IY, \"J\" = immediate 0..255) to call libcrt's 48-bit routines "
        "with hand-loaded registers; ez80-gcc does not implement clang's "
        "constraint letters, so GCC rejects the asm as impossible",
}


def run(cmd, log, timeout, env):
    log.write("$ " + " ".join(cmd) + "\n")
    log.flush()
    try:
        return subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT,
                              timeout=timeout, env=env).returncode == 0
    except subprocess.TimeoutExpired:
        log.write(f"\n*** timed out after {timeout}s\n")
        return False


def one(test_dir, name, compressed, logdir, env):
    log_path = os.path.join(logdir, name.replace("/", "_") + ".log")
    opts = ["COMPILER=gcc", f"COMPRESSED={compressed}"]
    with open(log_path, "w", encoding="utf-8", errors="replace") as log:
        if os.path.exists(os.path.join(test_dir, "src", "gfx", "convimg.yaml")):
            if not run(["make", "-C", test_dir, "gfx"] + opts, log,
                       BUILD_TIMEOUT, env):
                return "BUILD", name, log_path
        if not run(["make", "-C", test_dir] + opts, log, BUILD_TIMEOUT, env):
            return "BUILD", name, log_path
        if not run(["make", "-C", test_dir, "test"] + opts, log,
                   TEST_TIMEOUT, env):
            return "FAIL", name, log_path
    return "PASS", name, log_path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cedev", required=True)
    ap.add_argument("--rom", required=True)
    ap.add_argument("--libs", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--compressed", default="NO,YES")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("roots", nargs="+")
    a = ap.parse_args()

    cedev = os.path.abspath(a.cedev)
    env = dict(os.environ)
    env["PATH"] = os.pathsep.join([os.path.join(cedev, "bin"),
                                   os.path.join(cedev, "binutils", "bin"),
                                   env.get("PATH", "")])
    rom = os.path.abspath(a.rom)
    if os.path.isdir(rom):  # e.g. a checked-out secrets repository
        roms = sorted(os.path.join(d, f) for d, _, fs in os.walk(rom)
                      for f in fs if f.lower().endswith(".rom"))
        if not roms:
            sys.exit(f"error: no *.rom file under {rom}")
        rom = roms[0]
    env["AUTOTESTER_ROM"] = rom
    env["AUTOTESTER_LIBS_GROUP"] = os.path.abspath(a.libs)

    results = []
    skipped = set()
    for mode in a.compressed.split(","):
        base = os.path.join(os.path.abspath(a.work), f"compressed-{mode}")
        shutil.rmtree(base, ignore_errors=True)
        logdir = os.path.join(base, "logs")
        os.makedirs(logdir)
        jobs = []
        for root in a.roots:
            root = os.path.abspath(root)
            dst = os.path.join(base, os.path.basename(root))
            shutil.copytree(root, dst)
            for d, _, files in os.walk(dst):
                if "autotest.json" in files:
                    rel = os.path.relpath(d, base).replace(os.sep, "/")
                    if rel in SKIP:
                        skipped.add(rel)
                        continue
                    jobs.append((d, f"{rel} [COMPRESSED={mode}]"))
        jobs.sort(key=lambda j: j[1])
        for rel in sorted(skipped):
            print(f"SKIP  {rel} [COMPRESSED={mode}]: {SKIP[rel]}", flush=True)
        print(f"== COMPRESSED={mode}: {len(jobs)} tests", flush=True)
        with cf.ThreadPoolExecutor(a.jobs) as pool:
            futs = [pool.submit(one, d, n, mode, logdir, env) for d, n in jobs]
            for f in cf.as_completed(futs):
                status, name, log = f.result()
                print(f"{status:5} {name}", flush=True)
                results.append((status, name, log))

    bad = sorted((r for r in results if r[0] != "PASS"), key=lambda r: r[1])
    for status, name, log in bad:
        print(f"::group::{status} {name}")
        with open(log, encoding="utf-8", errors="replace") as f:
            lines = f.readlines()
        errors = [l for l in lines if "error:" in l or "Error " in l]
        if errors:  # compiler errors are often far above the tail
            print("--- error lines ---\n" + "".join(errors[:40]) + "--- log tail ---")
        print("".join(lines[-60:]))
        print("::endgroup::")

    counts = {s: sum(r[0] == s for r in results) for s in ("PASS", "FAIL", "BUILD")}
    summary = (f"{counts['PASS']} passed, {counts['FAIL']} failed, "
               f"{counts['BUILD']} failed to build, of {len(results)}"
               f" ({len(skipped)} skipped)")
    print("== " + summary)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as s:
            s.write(f"### CEdev tests with COMPILER=gcc\n\n{summary}\n\n")
            if bad:
                s.write("| Result | Test |\n|---|---|\n")
                s.writelines(f"| {st} | `{n}` |\n" for st, n, _ in bad)
            if skipped:
                s.write("\n**Skipped**\n\n")
                s.writelines(f"- `{r}`: {SKIP[r]}\n" for r in sorted(skipped))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
