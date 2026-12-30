#!/usr/bin/env python3
"""Build driver for the BEE DAY PC-FX port.

Usage (run from anywhere, paths are relative to the repo root):
  python tools/build.py assets     # regenerate assets/generated from the .p8
  python tools/build.py host       # host harness -> build/host/bee_host(.exe)
  python tools/build.py test       # white-box host test -> tests/test_flow.c
  python tools/build.py pcfx       # V810 program -> build/pcfx/game.elf (+ .bin)
  python tools/build.py disc       # + CD image -> build/pcfx/beedaypcfx.cue/.bin
  python tools/build.py emu        # boot the disc in pcfx-headless, save a PNG
                                   #   [--frames N] [--shot file.png]
  python tools/build.py all        # assets, host, disc
  python tools/build.py clean

Environment / discovery
----------------------
PCFX_TOOLKIT_ROOT   extracted pcfx_toolchain release (this machine:
                    ../_dl/toolkit); must contain vendor/libgamefx,
                    tools/disc, tools/large-game/pcfxtools
PCFX_LLVM           V810 LLVM install (bin/clang, bin/ld.lld, ...); default
                    ../_dl/win-toolchain/v810-llvm, then
                    <toolkit>/toolchain/v810-llvm
PCFX_SYSROOT        newlib/libgcc sysroot; default ../_dl/win-toolchain/
                    v810-sysroot, then <toolkit>/toolchain/v810-sysroot
PCFX_LIBGAMEFX_BUILD directory with libgamefx.a and crt0.o; default
                    ../_dl/win-toolchain/libgamefx-build, then
                    <toolkit>/vendor/libgamefx/build
PCFX_CDLINK         pcfx-cdlink-large executable; default ../_dl/win-toolchain/
                    bin/pcfx-cdlink-large(.exe), then <toolkit>/toolchain/bin/...
CC                  host C compiler for `host` (default: ucrt64 gcc if present,
                    else gcc/cc on PATH)
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
GEN = ROOT / "assets" / "generated"
SRC = ROOT / "src"
EXE = ".exe" if os.name == "nt" else ""

V810_CFLAGS = [
    "--target=v810-unknown-pcfx",
    "-O2", "-Wall", "-std=gnu99",
    "-mllvm", "-v810-sda-threshold=256",
    "-mllvm", "-disable-loop-idiom-memset",
    "-mllvm", "-disable-loop-idiom-memcpy",
]
GAME_SOURCES = ["game.c", "game_draw.c", "hires.c", "p8.c", "p8_sound.c"]
V810_SOURCES = ["main_pcfx.c"] + GAME_SOURCES
V810_GEN = ["assets/generated/p8_assets.c"]


def run(cmd, cwd=None, env=None, quiet=False):
    cmd = [str(c) for c in cmd]
    if not quiet:
        print("+", " ".join(cmd))
    full_env = dict(os.environ)
    if env:
        full_env.update(env)
    r = subprocess.run(cmd, cwd=str(cwd) if cwd else None, env=full_env)
    if r.returncode != 0:
        raise SystemExit(f"command failed ({r.returncode}): {' '.join(cmd)}")
    return r


def first_existing(*candidates):
    for c in candidates:
        if c and Path(c).exists():
            return Path(c)
    return None


def toolkit_root() -> Path:
    env = os.environ.get("PCFX_TOOLKIT_ROOT")
    t = first_existing(
        env,
        ROOT / "toolkit",
        ROOT.parent / "_dl" / "toolkit",
    )
    if not t:
        raise SystemExit("PCFX toolkit not found; set PCFX_TOOLKIT_ROOT (see docs/TOOLCHAIN.md)")
    return t


def find_llvm(toolkit: Path) -> Path:
    cands = [
        os.environ.get("PCFX_LLVM"),
        ROOT.parent / "_dl" / "win-toolchain" / "v810-llvm",
        toolkit / "toolchain" / "v810-llvm",
        Path("/opt/v810-llvm"),
    ]
    for c in cands:
        if c and (Path(c) / "bin" / f"clang{EXE}").exists():
            return Path(c)
        if c and (Path(c) / "bin" / "clang").exists():
            return Path(c)
    raise SystemExit("V810 LLVM not found; set PCFX_LLVM (see docs/TOOLCHAIN.md)")


def find_sysroot(toolkit: Path) -> Path:
    cands = [
        os.environ.get("PCFX_SYSROOT"),
        ROOT.parent / "_dl" / "win-toolchain" / "v810-sysroot",
        toolkit / "toolchain" / "v810-sysroot",
    ]
    for c in cands:
        if c and (Path(c) / "lib" / "libc.a").exists():
            return Path(c)
    raise SystemExit("V810 sysroot not found; set PCFX_SYSROOT (see docs/TOOLCHAIN.md)")


def find_libgamefx_build(toolkit: Path) -> Path:
    cands = [
        os.environ.get("PCFX_LIBGAMEFX_BUILD"),
        ROOT.parent / "_dl" / "win-toolchain" / "libgamefx-build",
        toolkit / "vendor" / "libgamefx" / "build",
    ]
    for c in cands:
        if c and (Path(c) / "libgamefx.a").exists() and (Path(c) / "crt0.o").exists():
            return Path(c)
    raise SystemExit(
        "libgamefx.a/crt0.o not found. Build libgamefx first (docs/TOOLCHAIN.md).\n"
        "  expected in PCFX_LIBGAMEFX_BUILD, ../_dl/win-toolchain/libgamefx-build or\n"
        "  <toolkit>/vendor/libgamefx/build"
    )


def find_cdlink(toolkit: Path):
    cands = [
        os.environ.get("PCFX_CDLINK"),
        ROOT.parent / "_dl" / "win-toolchain" / "bin" / f"pcfx-cdlink-large{EXE}",
        toolkit / "tools" / "large-game" / "pcfxtools" / f"pcfx-cdlink{EXE}",
        toolkit / "toolchain" / "bin" / "pcfx-cdlink-large",
    ]
    for c in cands:
        if c and Path(c).exists():
            return Path(c)
    raise SystemExit("pcfx-cdlink-large not found; set PCFX_CDLINK")


def find_host_cc():
    env = os.environ.get("CC")
    if env:
        return [env]
    ucrt = Path(r"C:\msys64\ucrt64\bin\gcc.exe")
    if ucrt.exists():
        return [str(ucrt)]
    for name in ("gcc", "cc", "clang"):
        p = shutil.which(name)
        if p:
            return [p]
    raise SystemExit("no host C compiler; set CC")


# ---------------------------------------------------------------- targets ---

def cmd_assets():
    run([sys.executable, ROOT / "tools" / "p8_extract.py"])


def host_exe() -> Path:
    return BUILD / "host" / f"bee_host{EXE}"


def cmd_host():
    out = host_exe()
    out.parent.mkdir(parents=True, exist_ok=True)
    if not (GEN / "p8_assets.c").exists():
        cmd_assets()
    cc = find_host_cc()
    # MinGW gcc needs its own bin directory (its runtime DLLs) on PATH.
    env = {"PATH": str(Path(cc[0]).parent) + os.pathsep + os.environ.get("PATH", "")}
    run(cc + [
        "-O2", "-std=gnu99", "-Wall", "-Wextra", "-Wno-unused-parameter",
        "-I", str(SRC), "-I", str(GEN),
        "-o", str(out),
        str(SRC / "main_host.c"),
        *[str(SRC / s) for s in GAME_SOURCES],
        str(GEN / "p8_assets.c"),
    ], env=env)
    print(f"host harness: {out}")


def cmd_test():
    """Build and run the white-box host tests (tests/test_*.c)."""
    outdir = BUILD / "host"
    outdir.mkdir(parents=True, exist_ok=True)
    if not (GEN / "p8_assets.c").exists():
        cmd_assets()
    cc = find_host_cc()
    env = {"PATH": str(Path(cc[0]).parent) + os.pathsep + os.environ.get("PATH", "")}
    for test in ("test_flow.c", "test_critters.c", "test_meta.c", "test_audio.c"):
        out = outdir / f"{Path(test).stem}{EXE}"
        run(cc + [
            "-O2", "-std=gnu99", "-Wall", "-Wextra", "-Wno-unused-parameter",
            "-I", str(SRC), "-I", str(GEN),
            "-o", str(out),
            str(ROOT / "tests" / test),
            *[str(SRC / s) for s in GAME_SOURCES],
            str(GEN / "p8_assets.c"),
        ], env=env)
        print(f"--- {test} ---")
        run([str(out)], env=env)


def pcfx_paths():
    toolkit = toolkit_root()
    llvm = find_llvm(toolkit)
    sysroot = find_sysroot(toolkit)
    lgfx_build = find_libgamefx_build(toolkit)
    lgfx = toolkit / "vendor" / "libgamefx"
    return toolkit, llvm, sysroot, lgfx, lgfx_build


def cmd_pcfx(no_disc=False):
    toolkit, llvm, sysroot, lgfx, lgfx_build = pcfx_paths()
    out = BUILD / "pcfx"
    out.mkdir(parents=True, exist_ok=True)
    if not (GEN / "p8_assets.c").exists():
        cmd_assets()

    clang = str(llvm / "bin" / f"clang{EXE}")
    ld = str(llvm / "bin" / f"ld.lld{EXE}")
    objcopy = str(llvm / "bin" / f"llvm-objcopy{EXE}")

    objs = []
    for name in V810_SOURCES:
        obj = out / (Path(name).stem + ".o")
        run([clang] + V810_CFLAGS + [
            "-I", str(SRC), "-I", str(GEN),
            "-I", str(lgfx / "include"),
            "-isystem", str(sysroot / "include"),
            "-c", str(SRC / name), "-o", str(obj),
        ])
        objs.append(obj)
    for rel in V810_GEN:
        obj = out / (Path(rel).stem + ".o")
        run([clang] + V810_CFLAGS + [
            "-I", str(SRC), "-I", str(GEN),
            "-I", str(lgfx / "include"),
            "-isystem", str(sysroot / "include"),
            "-c", str(ROOT / rel), "-o", str(obj),
        ])
        objs.append(obj)

    elf = out / "game.elf"
    mp = out / "game.map"
    prog = out / "game.program.bin"
    run([ld,
         f"-T{lgfx / 'ldscripts' / 'v810.x'}",
         f"-L{lgfx_build}", f"-L{sysroot / 'lib'}",
         str(lgfx_build / "crt0.o"),
         *[str(o) for o in objs],
         "-lgamefx", "-lc", "-lsim", "-lgcc",
         "-o", str(elf), "-Map", str(mp)])
    run([objcopy, "-O", "binary", str(elf), str(prog)])
    print(f"V810 program: {elf}")
    print(f"V810 program binary: {prog} ({prog.stat().st_size} bytes)")

    if no_disc:
        return
    cmd_disc(toolkit=toolkit)


def cmd_disc(toolkit=None):
    toolkit = toolkit or toolkit_root()
    out = BUILD / "pcfx"
    prog = out / "game.program.bin"
    if not prog.exists():
        raise SystemExit("build/pcfx/game.program.bin missing; run `build.py pcfx` first")
    cdlink = find_cdlink(toolkit)
    warning = toolkit / "tools" / "disc" / "warning.wav"
    manifest = out / "cdlink.txt"
    manifest.write_text(
        "binary game.program.bin\n"
        "lbaheader lbas.h\n"
        "name BEEDAY\n"
        "maker homebrew\n"
        "makerid HBR\n"
        "country 1\n"
        "version 257\n"
        "date 20261230\n"
        f"track1audio {warning}\n"
        "cddadir -\n",
        newline="\n",
    )
    # pcfx-cdlink is run from the output directory; paths inside the manifest
    # and the generated CUE are relative to it.
    run([str(cdlink), "cdlink.txt", "beedaypcfx"], cwd=out)
    run([sys.executable, str(toolkit / "tools" / "disc" / "finish_cd.py"),
         str(out / "beedaypcfx.cue"), "2352"], cwd=out)
    print(f"disc: {out / 'beedaypcfx.cue'}")


def find_headless(toolkit: Path):
    cands = [
        os.environ.get("PCFX_HEADLESS"),
        ROOT.parent / "_dl" / "win-toolchain" / "bin" / f"pcfx-headless{EXE}",
        toolkit / "toolchain" / "bin" / "pcfx-headless",
    ]
    for c in cands:
        if c and Path(c).exists():
            return Path(c)
    raise SystemExit("pcfx-headless not found; set PCFX_HEADLESS (see docs/TOOLCHAIN.md)")


def cmd_emu(frames=2100, screenshot=None):
    """Boot the built disc in pcfx-headless and save a PNG screenshot.

    Without a real PC-FX BIOS the emulator falls back to its native HLE BIOS
    (it prints a warning); that is how v1 was verified. See docs/TOOLCHAIN.md.
    """
    toolkit = toolkit_root()
    emu = find_headless(toolkit)
    out = BUILD / "pcfx"
    cue = out / "beedaypcfx.cue"
    if not cue.exists():
        raise SystemExit("no disc image; run `build.py disc` first")
    shot = Path(screenshot) if screenshot else out / "emulator.png"
    run([str(emu), "--pcfx", "--frames", str(frames), "--screenshot", str(shot), str(cue)])
    print(f"emulator screenshot: {shot}")


def cmd_clean():
    if BUILD.exists():
        shutil.rmtree(BUILD)
    print("cleaned build/")


def main(argv):
    if len(argv) < 2 or argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0
    cmd = argv[1]
    if cmd == "assets":
        cmd_assets()
    elif cmd == "host":
        cmd_host()
    elif cmd == "test":
        cmd_test()
    elif cmd == "pcfx":
        cmd_pcfx(no_disc="--no-disc" in argv)
    elif cmd == "disc":
        cmd_disc()
    elif cmd == "emu":
        frames = 2100
        shot = None
        rest = argv[2:]
        i = 0
        while i < len(rest):
            if rest[i] == "--frames" and i + 1 < len(rest):
                frames = int(rest[i + 1]); i += 2
            elif rest[i] == "--shot" and i + 1 < len(rest):
                shot = rest[i + 1]; i += 2
            else:
                i += 1
        cmd_emu(frames, shot)
    elif cmd == "all":
        cmd_assets()
        cmd_host()
        cmd_pcfx()
    elif cmd == "clean":
        cmd_clean()
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
