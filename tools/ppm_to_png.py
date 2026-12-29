#!/usr/bin/env python3
"""Convert a host-harness PPM (P6) screenshot to PNG (needs Pillow).

  python tools/ppm_to_png.py build/title.ppm docs/images/title.png
"""
import sys
from pathlib import Path

from PIL import Image


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    src, dst = Path(argv[1]), Path(argv[2])
    dst.parent.mkdir(parents=True, exist_ok=True)
    Image.open(src).save(dst)
    print(f"wrote {dst}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
