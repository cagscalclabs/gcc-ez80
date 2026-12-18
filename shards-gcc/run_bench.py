"""Run Shards' built-in BENCHMARK build in CEbox for one or more builds.

Usage: run_bench.py LABEL PATH/TO/SHARDS.8xp [LABEL PATH ...]

For each build: launch, grab the screen at the first gfx_PrintString call
(the last rendered frame is still on screen), then read the two tick counts
passed to gfx_PrintUInt (32 map generations, 32 renders; 32768 Hz ticks).
"""
import glob, json, os, re, subprocess, sys

def _need(var, what):
    v = os.environ.get(var)
    if not v:
        sys.exit(f"set {var} to {what}")
    return v


CEBOX = _need("CEBOX", "the CEbox binary")
ROM = _need("CE_ROM", "a TI-84 Plus CE ROM image you dumped yourself")
LIBS = _need("CE_LIBS", "clibs.8xg (the CE C libraries)")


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

    def u24(self, addr):
        return int.from_bytes(bytes.fromhex(self.call("read_memory", address=addr, length=3)["hex"]), "little")


def sym(mapfile, name):
    m = re.search(r"0x([0-9a-f]+)\s+_" + name + r"\n", mapfile)
    return int(m.group(1), 16)


def run(label, binfile, shot):
    mapfile = open(binfile.replace(".8xp", ".map")).read()
    a_print = sym(mapfile, "gfx_PrintUInt")
    a_str = sym(mapfile, "gfx_PrintString")
    cb = CB()
    cb.call("open", rom=ROM)
    cb.call("send_file", paths=[LIBS], archive=True)
    # Programs over 64 KB are split by CEdev into a launcher + AppVars.
    parts = sorted(glob.glob(binfile + ".*.8xv")) + sorted(glob.glob(os.path.join(os.path.dirname(binfile), "*.8xv")))
    cb.call("send_file", paths=sorted(set(parts)) + [binfile])
    cb.call("press", keys=["clear"])
    cb.call("press", keys=["2nd", "0"])
    cb.call("press", keys=["down"] * 6 + ["enter"])
    cb.call("press", keys=["prgm"])
    cb.call("press", keys=["enter"])
    cb.call("press", keys=["enter"], no_wait=True)
    b_str = cb.call("add_breakpoint", address=a_str)["id"]
    r = cb.call("run", frames=60 * 600)
    assert r["stopped"] == "breakpoint", r
    screen = r["status"]["screen_hash"]
    cb.call("screenshot", path=shot)
    cb.call("remove_breakpoint", id=b_str)
    cb.call("add_breakpoint", address=a_print)
    ticks = []
    for _ in range(2):
        r = cb.call("run", frames=60 * 60)
        assert r["stopped"] == "breakpoint", r
        sp = int(cb.call("registers")["spl"], 16)
        ticks.append(cb.u24(sp + 3))
        cb.call("step")
    size = os.path.getsize(binfile) + sum(os.path.getsize(p) for p in set(parts))
    print(f"{label:<6} size={size:>6}  screen={screen}  "
          f"maps={ticks[0]:>7} ticks ({ticks[0] / 1048.576:7.1f} ms/map)  "
          f"frames={ticks[1]:>7} ticks ({1048576 / ticks[1]:5.2f} fps)")
    return screen, ticks


if __name__ == "__main__":
    results = {}
    for label, path in zip(sys.argv[1::2], sys.argv[2::2]):
        results[label] = run(label, path, f"/tmp/shards_{label}.png")
    screens = {v[0] for v in results.values()}
    print("identical final frame:", len(screens) == 1)
