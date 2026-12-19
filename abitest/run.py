"""Run the ABI test in CEbox and report mismatches per test."""
import json, os, re, subprocess, sys

def need(var, what):
    v = os.environ.get(var)
    if not v:
        sys.exit(f"set {var} to {what}")
    return v

CEBOX = need("CEBOX", "the CEbox binary")
ROM = need("CE_ROM", "a TI-84 Plus CE ROM image you dumped yourself")
HERE = os.path.dirname(os.path.abspath(__file__))
NAMES = ["ll_arith", "ll_shift", "ll_cmp", "ll_conv", "ll_mem", "ll_args",
         "i48_arith", "i48_misc", "f_arith", "f_cmp", "f_conv", "d_arith",
         "d_cmp", "d_conv", "va_sum", "va_outer", "va_cross", "st_args",
         "st_cross", "bitfields", "vla", "switcher", "fnptr", "bits"]

def main():
    mapfile = open(os.path.join(HERE, "bin/ABITEST.map")).read()
    def sym(n):
        return int(re.search(r"0x([0-9a-f]+)\s+_" + n + r"\b", mapfile).group(1), 16)
    p = subprocess.Popen([CEBOX, "serve"], stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, text=True, bufsize=1)
    nid = [0]
    def call(cmd, **args):
        nid[0] += 1
        p.stdin.write(json.dumps({"id": nid[0], "command": cmd, "arguments": args}) + "\n")
        p.stdin.flush()
        res = json.loads(p.stdout.readline())
        if not res.get("ok"):
            raise RuntimeError(f"{cmd} failed: {res}")
        return res["result"]
    call("open", rom=ROM)
    call("send_file", paths=[os.path.join(HERE, "bin/ABITEST.8xp")])
    call("add_breakpoint", address=sym("done"))
    # OS 5.2: run assembly programs through Asm( from the catalog.
    call("press", keys=["clear"])
    call("press", keys=["2nd", "0"])
    call("press", keys=["down"] * 6 + ["enter"])
    call("press", keys=["prgm"])
    call("press", keys=["enter"])
    call("press", keys=["enter"], no_wait=True)
    r = call("run", frames=60 * 600)
    if r["stopped"] != "breakpoint":
        print("did not reach done():", r["stopped"], "pc", r.get("address"))
        sys.exit(2)
    raw = bytes.fromhex(call("read_memory", address=sym("result"),
                             length=3 * (4 + len(NAMES)))["hex"])
    vals = [int.from_bytes(raw[i:i + 3], "little") for i in range(0, len(raw), 3)]
    magic, checks, fails, first = vals[:4]
    print(f"magic={magic:06x} checks={checks} fails={fails}")
    for n, c in zip(NAMES, vals[4:]):
        if c:
            print(f"  FAIL {n}: {c}")
    sys.exit(0 if magic == 0x5a5a5a and fails == 0 and checks else 1)

main()
