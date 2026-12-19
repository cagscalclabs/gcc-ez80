#!/usr/bin/env python3
"""Log which functions a CE program enters, to find where it crashes.

Sets a CEbox breakpoint on every symbol in the program's .map matching a
regex, runs, and prints each hit until the program stops hitting them.

    CEBOX=... CE_ROM=... [CE_LIBS=...] [TRACE_KEYS=enter,...] \\
        toolchain-tests/trace.py bin/DEMO.8xp '^_test' [max_hits]

TRACE_KEYS are pressed, one each time the program stops hitting
breakpoints (e.g. to get past a "press any key" wait).
"""
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "torture"))
from run import Calc  # noqa: E402


def main():
    prog, pattern = sys.argv[1], re.compile(sys.argv[2])
    max_hits = int(sys.argv[3]) if len(sys.argv) > 3 else 200
    syms = {}
    for m in re.finditer(r"0x([0-9a-f]+)\s+(\S+)\s*$",
                         open(prog[:-4] + ".map").read(), re.M):
        addr, name = int(m.group(1), 16), m.group(2)
        if pattern.search(name) and 0xD00000 <= addr < 0xE00000:
            syms[addr] = name
    calc = Calc(os.environ["CEBOX"], os.environ["CE_ROM"])
    try:
        files = [prog]
        if os.environ.get("CE_LIBS"):
            files.insert(0, os.environ["CE_LIBS"])
        calc.call("send_file", paths=files)
        for a in syms:
            calc.call("add_breakpoint", address=a)
        calc.call("press", keys=["clear"])
        calc.call("press", keys=["2nd", "0"])
        calc.call("press", keys=["down"] * 6 + ["enter"])
        calc.call("press", keys=["prgm"])
        calc.call("press", keys=["enter"])
        calc.call("press", keys=["enter"], no_wait=True)
        keys = [k for k in os.environ.get("TRACE_KEYS", "").split(",") if k]
        for _ in range(max_hits):
            r = calc.call("run", frames=600)
            if r.get("stopped") != "breakpoint":
                print("-- stopped:", r.get("stopped"))
                if not keys:
                    break
                k = keys.pop(0)
                print("-- press", k)
                calc.call("press", keys=[k], no_wait=True)
                continue
            pc = calc.call("registers")["pc"]
            pc = int(pc, 16) if isinstance(pc, str) else pc
            print(syms.get(pc, hex(pc)))
        r = calc.call("screen_text")
        lines = r.get("lines", r) if isinstance(r, dict) else r
        print("-- screen:", [l if isinstance(l, str) else l.get("text")
                             for l in lines])
    finally:
        calc.close()


if __name__ == "__main__":
    main()
