# Toolchain — how the PC-FX build is made (and how to rebuild it anywhere)

Everything here was set up and run on the v1 build machine (Windows 11,
non-admin user, MSYS2 present, no WSL/Docker). The project itself only needs
`tools/build.py`; this page records exactly which compiler, SDK pieces and
steps were used so the same build can be recreated on another computer.

## What the build needs

| Piece | Version / pin | Where it comes from | Used by |
|---|---|---|---|
| V810 LLVM (`clang --target=v810-unknown-pcfx`, `ld.lld`, `llvm-objcopy`, …) | `gameblabla/v810-llvm-pcfx` commit `b4ca89a6fd38e05ea874a5ec7aba9eb33465254c` (LLVM 24.0.0git) | built from source (below) or in the Linux release tarball | `pcfx` target |
| newlib/libgcc sysroot (`libc.a`, `libm.a`, `libsim.a`, `libgcc.a`, headers) | from the toolkit release | `pcfx_toolchain` release 1.0 tarball, `toolchain/v810-sysroot` | link |
| libgamefx (`libgamefx.a`, `crt0.o`, headers, `ldscripts/v810.x`) | toolkit 1.0 (`vendor/libgamefx`) | tarball; one `make` to build | link, `main_pcfx.c` |
| `pcfx-cdlink-large` | toolkit 1.0 (`tools/large-game/pcfxtools`) | tarball source, built for the host | `disc` |
| `finish_cd.py` + `pcfx_master.py` | toolkit 1.0 (`tools/disc`) | tarball (Python 3 + numpy) | `disc` |
| `pcfx-headless` | toolkit 1.0 (`vendor/pcfxemu` `Makefile.headless`) | release binary (Linux) or built for the host | `emu` |
| host C compiler | MSYS2 `ucrt64` gcc 16.2.0 (Windows) / any C99 compiler | — | `host` |
| Python | 3.12 with Pillow (previews/PNG), numpy (disc finishing) | — | all tools |

PC-FX toolkit release used:

```
https://github.com/gameblabla/pcfx_toolchain/releases/download/1.0/pcfx-toolkit-20261229.tar.gz
sha256 8e7e6f7d4ca70e225a55a0bcfb47cd3643173d6595b71fb7af10f9bc2ca6593b   (378,898,522 bytes)
```

The tarball carries source + tools, the Linux prebuilt `toolchain/v810-llvm`
(Linux ELF — not usable on Windows), the sysroot, libgamefx, emulator sources,
the `PCFX_Skills/` reference bundle and the original Japanese/English PC-FX
manuals. It contains **no** PC-FX BIOS.

Layout on the v1 build machine (`C:\temp\opencode\pcfx\`):

```
beedaypcfx\            this repository
_dl\
  pcfx-toolkit-20261229.tar.gz
  toolkit\             extracted release (sources, sysroot, host tools sources)
  src\v810-llvm-pcfx\  LLVM fork checkout (not committed anywhere)
  build\llvm-win\      LLVM build dir (ninja)
  tools\ninja.exe, pcfxemu-win64\ (GUI emulator release, optional)
  win-toolchain\       staged, ready to use:
    v810-llvm\bin\clang.exe ... (+ DLLs, lib\clang\24\include)
    v810-sysroot\      newlib/libgcc
    libgamefx-build\   libgamefx.a, crt0.o
    bin\pcfx-cdlink-large.exe, pcfx-cdlink.exe, bincat.exe,
        pcfx-headless.exe (+ zlib1.dll, libgcc_s_seh-1.dll, libwinpthread-1.dll)
```

`tools/build.py` discovers all of this under `..\_dl\` by default; set
`PCFX_TOOLKIT_ROOT`, `PCFX_LLVM`, `PCFX_SYSROOT`, `PCFX_LIBGAMEFX_BUILD`,
`PCFX_CDLINK`, `PCFX_HEADLESS` (and `CC` for the host harness) to use other
paths.

---

## Option A — Linux / WSL2 / macOS (quickest)

The release tarball already contains a working Linux V810 LLVM, sysroot, host
tools and `pcfx-headless`:

```sh
curl -LO https://github.com/gameblabla/pcfx_toolchain/releases/download/1.0/pcfx-toolkit-20261229.tar.gz
tar xzf pcfx-toolkit-20261229.tar.gz -C toolkit
make -C toolkit/vendor/libgamefx V810_LLVM="$PWD/toolkit/toolchain/v810-llvm" \
     BUILD="$PWD/toolkit/vendor/libgamefx/build"
export PCFX_TOOLKIT_ROOT="$PWD/toolkit"
python3 tools/build.py host         # if a host C compiler is installed
python3 tools/build.py pcfx         # picks toolkit/toolchain/v810-llvm, sysroot,
                                    # vendor/libgamefx/build, toolchain/bin/pcfx-cdlink-large
python3 tools/build.py emu          # needs toolkit/toolchain/bin/pcfx-headless (in the tarball)
```

(If the Linux binaries in the tarball do not start on your distro, follow
`toolkit/README.md` → `scripts/build-toolchain.sh --build` or Option B.)

## Option B — Windows (what was actually done for v1)

Prerequisites on the machine: Windows 10/11 x64, MSYS2 with `ucrt64` gcc
(16.2.0 was used; any recent gcc works), Python 3.12 with pip. No admin rights
were needed.

### 1. Host build helpers

```powershell
python -m pip install cmake          # 4.5.2 used
# ninja: the pip package installed without a binary; fetch the official zip:
curl.exe -L -o _dl\tools\ninja.zip https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip
Expand-Archive _dl\tools\ninja.zip _dl\tools      # -> _dl\tools\ninja.exe
```

### 2. Extract the toolkit

```powershell
curl.exe -L -o _dl\pcfx-toolkit-20261229.tar.gz https://github.com/gameblabla/pcfx_toolchain/releases/download/1.0/pcfx-toolkit-20261229.tar.gz
# sha256 must be 8e7e6f7d4ca70e225a55a0bcfb47cd3643173d6595b71fb7af10f9bc2ca6593b
tar -xzf _dl\pcfx-toolkit-20261229.tar.gz -C _dl\toolkit
```

Windows `tar` prints errors for the symlinks in `toolchain/v810-llvm/bin`
(Linux ELF names like `clang -> clang-24`; Windows refuses to create them).
That is harmless — the Linux compiler is not used on Windows.

### 3. Build the V810 LLVM for Windows from source

```powershell
git init _dl\src\v810-llvm-pcfx
git -C _dl\src\v810-llvm-pcfx remote add origin https://github.com/gameblabla/v810-llvm-pcfx.git
git -C _dl\src\v810-llvm-pcfx fetch --depth 1 origin b4ca89a6fd38e05ea874a5ec7aba9eb33465254c
git -C _dl\src\v810-llvm-pcfx checkout --force FETCH_HEAD       # ~2.5 GB working tree
```

Configure with MSYS2 `ucrt64` gcc as the *host* compiler (V810 is only the
target). Only `clang` and `lld` are enabled — no lldb, compiler-rt runtimes,
tests, zlib/zstd/libxml2, or other LLVM targets (the fork's own
`build-pcfx-v810-llvm.sh` builds those too; they are not needed for this
project):

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
cmake -S _dl/src/v810-llvm-pcfx/llvm -B _dl/build/llvm-win -G Ninja `
  -DCMAKE_MAKE_PROGRAM=C:/temp/opencode/pcfx/_dl/tools/ninja.exe `
  -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe `
  -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe `
  -DCMAKE_C_COMPILER_AR=C:/msys64/ucrt64/bin/gcc-ar.exe `
  -DCMAKE_CXX_COMPILER_AR=C:/msys64/ucrt64/bin/gcc-ar.exe `
  -DCMAKE_C_COMPILER_RANLIB=C:/msys64/ucrt64/bin/gcc-ranlib.exe `
  -DCMAKE_CXX_COMPILER_RANLIB=C:/msys64/ucrt64/bin/gcc-ranlib.exe `
  -DLLVM_TARGETS_TO_BUILD=V810 -DLLVM_ENABLE_PROJECTS="clang;lld" `
  -DLLVM_DEFAULT_TARGET_TRIPLE=v810-unknown-vb `
  -DCMAKE_BUILD_TYPE=Release -DLLVM_ENABLE_ASSERTIONS=OFF `
  -DLLVM_INCLUDE_TESTS=OFF -DCLANG_INCLUDE_TESTS=OFF `
  -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF `
  -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_TERMINFO=OFF `
  -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_BINDINGS=OFF -DLLVM_ENABLE_OCAMLDOC=OFF `
  -DLLVM_INSTALL_UTILS=ON -DLLVM_ENABLE_PIC=OFF `
  -DCMAKE_INSTALL_PREFIX=C:/temp/opencode/pcfx/_dl/build/v810-llvm-win-install
```

(1,000+ checks took ~2 min.) Build only the tools this project uses — nothing
else is linked in, and everything ends up in `_dl/build/llvm-win/bin`:

```powershell
_dl\tools\ninja.exe -C _dl\build\llvm-win -j 28 `
  clang lld llvm-ar llvm-objcopy llvm-objdump llvm-nm llvm-size llvm-mc `
  llvm-readobj llvm-symbolizer llvm-ranlib llvm-strip
```

On the i9-13980HX this compiled 4,895 edges in 20 min with zero errors. (The
first attempt named `ld.lld` as a target; the correct target is `lld`, which
produces `ld.lld.exe`.)

Smoke test:

```
clang.exe --target=v810-unknown-pcfx -O2 -S t.c      # emits V810 asm with _symbols
```

### 4. Stage the Windows toolchain (`_dl\win-toolchain\`)

- `v810-llvm\bin\`: copy from `_dl\build\llvm-win\bin`: `clang.exe`,
  `clang++.exe`, `ld.lld.exe`, `lld.exe`, `llvm-ar.exe`, `llvm-objcopy.exe`,
  `llvm-objdump.exe`, `llvm-nm.exe`, `llvm-size.exe`, `llvm-mc.exe`,
  `llvm-readobj.exe`, `llvm-symbolizer.exe`, `llvm-ranlib.exe`,
  `llvm-strip.exe`. Also copy `clang.exe` to `bin\clang` (no extension):
  build files/tools probe for that name.
- The MinGW-built tools need the ucrt64 runtime next to them: copy
  `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` from
  `C:\msys64\ucrt64\bin` into `v810-llvm\bin\`.
- `v810-llvm\lib\clang\24\include`: copy from `_dl\build\llvm-win\lib\clang\24\include`
  (compiler builtin headers; 251 files).
- `v810-sysroot\`: copy `_dl\toolkit\toolchain\v810-sysroot` (already rewritten
  for `ld.lld` upstream).

### 5. Build libgamefx for the V810

The vendored Makefile works as-is from MSYS bash; pass Windows-style paths so
the native `clang.exe` receives paths it understands:

```bash
# in C:\msys64\usr\bin\bash.exe
make -C /c/temp/opencode/pcfx/_dl/toolkit/vendor/libgamefx \
  V810_LLVM=C:/temp/opencode/pcfx/_dl/win-toolchain/v810-llvm \
  BUILD=C:/temp/opencode/pcfx/_dl/win-toolchain/libgamefx-build
# -> libgamefx.a (64 KB) and crt0.o
```

(MSYS converts `/c/...` arguments for native programs, which is why the
`-I/c/...` flags in the recipe work.)

### 6. Build the host tools (native Windows exes)

From MSYS2 ucrt64 gcc (`_dl\win-toolchain\bin\`):

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
gcc -O2 -o _dl\win-toolchain\bin\pcfx-cdlink-large.exe _dl\toolkit\tools\large-game\pcfxtools\pcfx-cdlink.c -lws2_32
gcc -O2 -o _dl\win-toolchain\bin\pcfx-cdlink.exe       _dl\toolkit\vendor\pcfxtools\pcfx-cdlink.c -lws2_32
gcc -O2 -o _dl\win-toolchain\bin\bincat.exe            _dl\toolkit\vendor\pcfxtools\bincat.c
```

### 7. Build `pcfx-headless.exe` (the emulator)

The upstream `Makefile.headless` builds on Windows with ucrt64 gcc after one
portability fix: `headless/pcfx_headless_frontend.c`'s `mkdir_if_missing()`
calls POSIX `mkdir(path, 0755)`, which is `mkdir(path)` on Windows. Patch:

```c
    if(path && path[0] && access(path, F_OK) == -1) {
#ifdef _WIN32
        (void)mkdir(path);
#else
        (void)mkdir(path, 0755);
#endif
    }
```

Then, from MSYS bash:

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
cd /c/temp/opencode/pcfx/_dl/toolkit/vendor/pcfxemu
make -f Makefile.headless CHD=NO \
  PRGNAME=/c/temp/opencode/pcfx/_dl/win-toolchain/bin/pcfx-headless.exe -j16
# copy next to it: zlib1.dll, libgcc_s_seh-1.dll, libwinpthread-1.dll (from ucrt64\bin)
```

CHD support is off (`CHD=NO`), so it reads `.cue`+`.bin` images directly.

### 7b. Build the Windows GUI emulator (`pcfx-gui.exe`)

This is the **interactive** emulator to use on Windows. Build it from the same
`vendor/pcfxemu` tree as `pcfx-headless.exe`, so it has the same native HLE
BIOS fallback. (The prebuilt `pcfx.exe` 3.0f win64 zip from the pcfxemu
releases shows a "BIOS not found" error for this disc; the locally built GUI
boots it.)

The Win64 GUI (`Makefile.win32`, target `win64`) needs a static SDL3 for
gamepad input; the bundled script builds it:

```sh
# MSYS2 bash, mingw64 toolchain + ninja + cmake on PATH:
export PATH="/c/msys64/mingw64/bin:/c/temp/opencode/pcfx/_dl/tools:<cmake>/bin:$PATH"
export CMAKE_GENERATOR=Ninja JOBS=28
cd /c/temp/opencode/pcfx/_dl/toolkit/vendor/pcfxemu
./scripts/build_sdl3_mingw.sh win64          # -> third_party/sdl/install/win64/lib/libSDL3.a
make -f Makefile.win32 win64 PRGNAME64=pcfx-gui.exe -j16
cp pcfx-gui.exe /c/temp/opencode/pcfx/_dl/win-toolchain/bin/
```

Notes from the build machine:

- `build_sdl3_mingw.sh` wants `x86_64-w64-mingw32-windres`; MSYS2 mingw64
  only ships `windres.exe`, so `cp windres.exe
  /c/msys64/mingw64/bin/x86_64-w64-mingw32-windres.exe`.
- If MSYS `curl`/`tar` are blocked (`Permission denied`), download
  `SDL3-3.4.10.tar.gz` from the libsdl-org GitHub release with Windows curl
  into `third_party/sdl/` and extract it with Windows `tar
  --strip-components=1` into `third_party/sdl/SDL3-3.4.10/`; the script then
  skips both steps.
- `pcfx-gui.exe` ended up fully static (`ldd` shows no MinGW DLL deps).

Run it with the cue (a positional argument loads the disc):

```powershell
_dl\win-toolchain\bin\pcfx-gui.exe C:\temp\opencode\pcfx\beedaypcfx\build\pcfx\beedaypcfx.cue
```

The window title becomes the cue name and the emulator runs at once (CPU busy,
title screen visible). On the build machine `C:\temp\opencode\pcfx\play_beeday_gui.cmd`
wraps this command. Menu `System → BIOS → HLE/LLE` switches the BIOS mode;
with no BIOS file present HLE is used automatically. The official
`pcfxemu-win64-*.zip` release (`pcfx.exe`) can still be used interactively if
you place a real BIOS next to it.

### 8. Build the project

```powershell
python tools\build.py assets     # optional: assets/generated is checked in
python tools\build.py host       # build\host\bee_host.exe
python tools\build.py pcfx       # build\pcfx\game.elf, game.program.bin, disc
python tools\build.py emu        # build\pcfx\emulator.png
```

`tools/build.py` finds `../_dl/win-toolchain/...` automatically. Host harness
usage:

```powershell
build\host\bee_host.exe --level 3 --frames 45 --out build\v1\title_l3.ppm
python tools\ppm_to_png.py build\v1\title_l3.ppm docs\images\v1_title_level3.png
```

---

### 7c. Measuring the game rate in the emulator (used for v2)

`pcfx-headless` has a profiler build (`PROFILE=1`) and a RAM dump:

```sh
# in MSYS2 bash, same PATH as 7.
cd vendor/pcfxemu
make -f Makefile.headless CHD=NO PROFILE=1 \
  PRGNAME=/c/temp/opencode/pcfx/_dl/win-toolchain/bin/pcfx-headless-prof.exe -j16
```

The profiler prints instruction/cycle totals, opcode mix, icache misses,
DRAM page penalties and 32-byte PC hotspots at exit (map bucket addresses to
functions with `llvm-nm -n build/pcfx/game.elf`).

For a direct game-rate check, dump console RAM at two frame counts and read
`time_fx` (address from `llvm-nm build/pcfx/game.elf`):

```
pcfx-headless --pcfx --frames 2600 --commands tools/emu/v2_play.txt --dump ram ram.bin build/pcfx/beedaypcfx.cue
```

`time_fx` is 16.16 seconds of game time; a 30 Hz game advances 1.000 s per
60 emulator fields. (v2: 11.669 s at 2600 → 25.005 s at 3400 = 13.34 s per
13.33 s emulated → 30.0 ticks/s; the first v2 build managed only 15.0.)
If work per tick exceeds one 60 Hz field the loop silently drops to 20 Hz
(period 3 fields) before reaching 15 Hz (period 4).

Double-buffer regression check (v3.0.1): `python tools/emu/field_pairs.py
251 291 301 521 541 561` renders fields F and F+1 for each pair and reports
differing pixels; every game frame is shown on two consecutive fields, so a
correct build gives `0 differing pixels` for each pair in the fast parts of
the `v3_play.txt` script.

Notes from v3: with the HLE BIOS the program starts almost immediately
(frames ~0-20), so scripts can press confirm early (e.g. `50 B`); the game
tick phase was found to be `play tick t = field 56 + 2*(t-5)` for a confirm
at field 50 (`tools/emu/v3_play.txt`). Any RAM `extern` symbol can be read
from the dump (`_time_fx`, `_title_t` for the title rate, `_game_mode`,
`_score`, `_banked`, `_p`, …; `_p` is the `Player` struct: x, y, dx, dy, kx,
xr, yr, stun …). v3 final rates: title 30.0 ticks/s, idle play 30.0, scripted
flight with pollen/critters 29.6-29.8.

## BIOS and the emulator

- `pcfx-headless` accepts `--bios-dir DIR_OR_FILE` (a real PC-FX BIOS dump, e.g.
  `pcfx.rom`, from your own console) or searches `$HOME/.pcfxemu`. No BIOS is
  distributed with this repository or the toolkit.
- **Without a BIOS** the emulator prints
  `[HLE BIOS] WARNING: No PC-FX BIOS image found; forcing native HLE BIOS.` and
  boots the disc through its built-in HLE BIOS. That is what v1 was verified
  with:

```
pcfx-headless --pcfx --frames 2100 --screenshot out.png build/pcfx/beedaypcfx.cue
ran_frames=2100 audio_frames=1542165 final_pad=0x0000 video_backend=upstream huc6273=enabled
```

Other useful flags (see `pcfx-headless --help`): `--commands FILE` (scripted
pad input: `0 START`, `30 NONE`, `60 +A +RIGHT`, …), `--wav out.wav`,
`--frame-csv`, `--dump ram file`, `--state-out`, `--pcfxboot` (run a raw
binary), `--y4m`. Save files (v4+) go to `--save-dir DIR` (`DIR/sram`).

## Running the toolkit's own examples (sanity check)

```sh
make -C toolkit/examples/hello cd PCFX_TOOLKIT_ROOT=$PWD/toolkit
PCFX_HEADLESS=toolkit/toolchain/bin/pcfx-headless \
  toolkit/scripts/run-headless.sh --pcfx --frames 1800 --screenshot hello.png \
  toolkit/examples/hello/game.cue
```

On Windows use our `pcfx-headless.exe` instead; the toolkit scripts are bash.

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `clang.exe` exits `-1073741515` (0xC0000135) | DLL not found: `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll` must sit next to `clang.exe` (and `zlib1.dll` next to `pcfx-headless.exe`) |
| `fatal error: 'p8_assets.h' file not found` | compile needs `-I assets/generated` (`build.py` adds it) |
| `ld.lld: unknown target ld.lld` (ninja) | the ninja target is `lld`; `ld.lld.exe` is its output |
| `make: cc: No such file` when building emulator | run from MSYS bash with `C:\msys64\ucrt64\bin` first in `PATH` |
| emulator prints HLE BIOS warning | expected without a real BIOS dump; HLE boot is enough for development |
| `pcfx-cdlink` cannot find files | it resolves manifest paths relative to its working directory; `build.py` runs it in `build/pcfx` |
| disc won't boot / black screen after a change | read `PCFX_Skills/pcfx-bringup` "Boot failure decision tree" (missing affine regs/microprogram ⇒ blank), check `__end` in `build/pcfx/game.map` stays below `0x200000` |
| `scripts/run-headless.sh` / `pcfx-rules.mk` targets fail on Windows | those are POSIX-only; `tools/build.py` replaces the parts this project needs |
