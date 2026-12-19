#!/usr/bin/env python3
"""Run a built CE program in CEbox and print the text on its screen.

Toolchain tests report failures on screen ("Failed test L123"); this shows
that text without a CRC round-trip.  Usage:

    CEBOX=... CE_ROM=... [CE_LIBS=...] toolchain-tests/peek.py \\
        bin/DEMO.8xp [frames] [screenshot.png]
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "torture"))
from run import Calc  # noqa: E402



def main():
    prog = sys.argv[1]
    frames = int(sys.argv[2]) if len(sys.argv) > 2 else 600
    calc = Calc(os.environ["CEBOX"], os.environ["CE_ROM"])
    try:
        files = [prog]
        if os.environ.get("CE_LIBS"):
            files.insert(0, os.environ["CE_LIBS"])
        calc.call("send_file", paths=files)
        calc.call("press", keys=["clear"])
        calc.call("press", keys=["2nd", "0"])
        calc.call("press", keys=["down"] * 6 + ["enter"])
        calc.call("press", keys=["prgm"])
        calc.call("press", keys=["enter"])
        calc.call("press", keys=["enter"], no_wait=True)
        calc.call("run", frames=frames)
        regs = calc.call("registers")
        print(f"[pc={regs.get('pc')}]")
        if len(sys.argv) > 3:
            calc.call("screenshot", path=sys.argv[3])
        r = calc.call("screen_text")
        lines = r.get("lines", r) if isinstance(r, dict) else r
        for line in lines:
            print(line if isinstance(line, str) else line.get("text", line))
    finally:
        calc.close()


if __name__ == "__main__":
    main()
