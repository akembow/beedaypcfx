# Credits and third-party components

## Original game

**bee day v16** — PICO-8 cartridge `assets/source/bee.day.v16.p8`
(`-- bee day v16`, `-- by akb`). Game design, Lua source, sprite sheet,
map, music and sound effects are the original work of **akb**. The `.p8` file
is kept verbatim in this repository; the port code is a derivative work of it.

## Port

Code, tools and documentation in this repository (`src/`, `tools/`, `docs/`):
akb, 2026. MIT licensed ([LICENSE](../LICENSE)).

## Toolchain and SDK components (not included in this repository)

The build uses the **pcfx_toolchain** bundle by gameblabla (MIT for the
orchestration scripts and examples; vendored components keep their own
licences — see the bundle's `LICENSES.md`):

| Component | Source | Licence notes |
|---|---|---|
| V810 LLVM (`v810-llvm-pcfx`) | https://github.com/gameblabla/v810-llvm-pcfx commit `b4ca89a6fd38e05ea874a5ec7aba9eb33465254c` | LLVM/Clang, Apache-2.0 with LLVM exceptions (V810 target fork) |
| `pcfx_toolchain` release 1.0 (`pcfx-toolkit-20261229.tar.gz`) | https://github.com/gameblabla/pcfx_toolchain | MIT (scripts/examples); tarball sha256 `8e7e6f7d4ca70e225a55a0bcfb47cd3643173d6595b71fb7af10f9bc2ca6593b` |
| libgamefx | `vendor/libgamefx` (fork of libpcfx) | MIT |
| libpcfx | `vendor/libpcfx` | MIT |
| pcfxtools (`bincat`, `pcfx-cdlink`), enhanced `pcfx-cdlink-large` | `vendor/pcfxtools`, `tools/large-game/pcfxtools` | MIT |
| pcfxemu / `pcfx-headless` | https://github.com/gameblabla/pcfxemu (`v2` branch, fork of Mednafen) | retains Mednafen and dependency licence notices |
| v810-gcc (sysroot source) | https://github.com/jbrandwood/v810-gcc | GNU toolchain sources |
| PCFX_Skills reference bundle | inside the toolkit tarball | included for hardware notes (`pcfx-bringup`, `pcfx-king-framebuffer`, `pcfx-frame-timing`, `pcfx-yuv-palette`, …) |
| `rgb_to_yuv.py` palette converter | toolkit `PCFX_Skills/pcfx-yuv-palette` | used offline to derive the 16 palette words in `src/main_pcfx.c` |

No PC-FX BIOS, BIOS-derived data, or commercial game content is included in
this repository or in the toolkit release. `pcfx-headless` was used with its
native HLE BIOS for the documented verification; a real BIOS dump is optional
and supplied by whoever runs the emulator.

## Art and audio

All in-game art and audio come from `assets/source/bee.day.v16.p8`. The 3x5
font in `src/p8_font.h` and the sine table in `src/p8_sin_table.inc` were
written/generated for this port.
