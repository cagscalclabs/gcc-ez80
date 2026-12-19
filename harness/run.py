"""Run the gcc-ez80 harness in CEbox: differential test results + cycle counts."""
import json, os, re, struct, subprocess, sys

def _need(var, what):
    v = os.environ.get(var)
    if not v:
        sys.exit(f"set {var} to {what}")
    return v


CEBOX = _need("CEBOX", "the CEbox binary")
ROM = _need("CE_ROM", "a TI-84 Plus CE ROM image you dumped yourself")
HERE = os.path.dirname(os.path.abspath(__file__))
NAMES = ["add3", "sum", "copy", "clamp", "my_strlen", "dot", "twocalls", "bump",
         "mix8", "unpack", "find_runs", "dim1555", "ops16"]


class CB:
    def __init__(self):
        self.p = subprocess.Popen([CEBOX, "serve"], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, text=True, bufsize=1)
        self.nid = 0

    def call(self, cmd, **args):
        self.nid += 1
        self.p.stdin.write(json.dumps({"id": self.nid, "command": cmd, "arguments": args}) + "\n")
        self.p.stdin.flush()
        res = json.loads(self.p.stdout.readline())
        if not res.get("ok"):
            raise RuntimeError(f"{cmd} failed: {res}")
        return res["result"]

    def mem(self, addr, n):
        return bytes.fromhex(self.call("read_memory", address=addr, length=n)["hex"])


def sym(mapfile, name):
    m = re.search(r"0x([0-9a-f]+)\s+_" + name + r"\b", mapfile)
    return int(m.group(1), 16)


def main():
    mapfile = open(os.path.join(HERE, "bin/GCCTEST.map")).read()
    addr = {n: sym(mapfile, n) for n in ["bench_begin", "bench_end", "done", "result"]}
    cb = CB()
    cb.call("open", rom=ROM)
    cb.call("send_file", paths=[os.path.join(HERE, "bin/GCCTEST.8xp")])
    for n in ["bench_begin", "bench_end", "done"]:
        cb.call("add_breakpoint", address=addr[n])
    # OS 5.2: run assembly programs through Asm( from the catalog.
    cb.call("press", keys=["clear"])
    cb.call("press", keys=["2nd", "0"])
    cb.call("press", keys=["down"] * 6 + ["enter"])
    cb.call("press", keys=["prgm"])
    cb.call("press", keys=["enter"])
    cb.call("press", keys=["enter"], no_wait=True)

    begin = None
    cycles = {}
    order = []
    while True:
        r = cb.call("run", frames=60 * 120)
        if r["stopped"] != "breakpoint":
            print("stopped unexpectedly:", r)
            sys.exit(2)
        a = int(r["address"], 16)
        cyc = r["status"]["cycles"]
        if a == addr["bench_begin"]:
            begin = cyc
        elif a == addr["bench_end"]:
            order.append(cyc - begin)
        elif a == addr["done"]:
            break
        # Step past the breakpoint so the next run doesn't stop immediately.
        cb.call("step")

    raw = cb.mem(addr["result"], 3 * (4 + len(NAMES)))
    vals = [int.from_bytes(raw[i:i + 3], "little") for i in range(0, len(raw), 3)]
    magic, checks, fails, first = vals[:4]
    per = vals[4:]
    print(f"magic={magic:06x} checks={checks} fails={fails}")
    for n, f in zip(NAMES, per):
        if f:
            print(f"  FAIL {n}: {f}")
    print(f"{'function':<12} {'clang cyc':>10} {'gcc cyc':>10} {'gcc/clang':>9}")
    tc = tg = 0
    for i, n in enumerate(NAMES):
        c, g = order[2 * i] / 8, order[2 * i + 1] / 8
        tc += c
        tg += g
        print(f"{n:<12} {c:>10.0f} {g:>10.0f} {g / c:>9.2f}")
    print(f"{'TOTAL':<12} {tc:>10.0f} {tg:>10.0f} {tg / tc:>9.2f}")
    print("(cycles per call, averaged over 8 calls; includes identical call overhead)")


if __name__ == "__main__":
    main()
