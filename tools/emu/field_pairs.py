#!/usr/bin/env python3
"""Double-buffer sanity check on the PC-FX emulator.

The frame loop ticks the game at 30 Hz and flips the two KRAM pages at 60 Hz,
so every game frame is shown on two consecutive emulator fields. Those two
fields must be pixel-identical. A stale row left in the hidden page (the
v3.0.0 dirty-upload bug) shows up here as differing pixels in pairs that
should match.

usage: python tools/emu/field_pairs.py [--emu PATH] [--cmds FILE] F1 F2 ...
       (each F is the first field of a pair: checks F vs F+1)
"""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent


def find_emu():
    c = os.environ.get("PCFX_HEADLESS")
    if c and Path(c).exists():
        return c
    for p in (ROOT.parent / "_dl" / "win-toolchain" / "bin" / "pcfx-headless.exe",
              ROOT / "toolkit" / "toolchain" / "bin" / "pcfx-headless"):
        if p.exists():
            return str(p)
    sys.exit("pcfx-headless not found; set PCFX_HEADLESS")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--emu", default=find_emu())
    ap.add_argument("--cue", default=str(ROOT / "build" / "pcfx" / "beedaypcfx.cue"))
    ap.add_argument("--cmds", default=str(ROOT / "tools" / "emu" / "v3_play.txt"))
    ap.add_argument("fields", nargs="+", type=int)
    a = ap.parse_args()
    try:
        from PIL import Image, ImageChops
    except Exception as exc:
        sys.exit(f"Pillow required: {exc}")
    tmp = Path(tempfile.mkdtemp(prefix="pcfxpairs_"))

    def shot(f):
        out = tmp / f"f{f}.png"
        subprocess.run([a.emu, "--pcfx", "--frames", str(f), "--commands", a.cmds,
                        "--screenshot", str(out), a.cue],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        return Image.open(out).convert("RGB")

    bad = 0
    for f in a.fields:
        A, B = shot(f), shot(f + 1)
        d = ImageChops.difference(A, B)
        n = sum(1 for px in d.get_flattened_data() if px != (0, 0, 0)) \
            if hasattr(d, "get_flattened_data") else sum(1 for px in d.getdata() if px != (0, 0, 0))
        state = "ok" if n == 0 else "DIFF"
        if n:
            bad += 1
        print(f"fields {f},{f + 1}: differing pixels={n} bbox={d.getbbox()} [{state}]")
    print(f"{len(a.fields) - bad}/{len(a.fields)} pairs identical")
    return 0 if bad == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
