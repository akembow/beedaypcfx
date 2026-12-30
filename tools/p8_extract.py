#!/usr/bin/env python3
"""Extract assets from the PICO-8 cartridge `assets/source/bee.day.v16.p8`.

Everything the PC-FX port needs is pulled out of the .p8 text once, here, so
the C sources never have to understand the cartridge format.

Outputs (all under assets/generated/ unless noted):
  p8_assets.h / p8_assets.c   gfx sheet (nibble packed), sprite flags (gff),
                              and the four 128x16 tile maps (see below)
  manifest.json               source hashes, sizes and section summary
  spritesheet_preview.png     optional visual check (needs Pillow)
and under assets/extracted/ (plain text, for later versions):
  sfx.txt, music.txt          raw __sfx__ / __music__ sections
  atr_tapes.txt               the two attract-mode input tapes from the Lua

Map layouts
-----------
`start_stage()` in the cart does `reload(0x2000, s[20], 0x800)`; the source
address `s[20]` of every level is read out of `lv_sky` below:

  level 1 -> 0x2000  __map__ rows  0..15
  level 2 -> 0x2800  __map__ rows 16..31
  level 3 -> 0x1000  __gfx__ rows 64..95   (shared spritesheet/map memory)
  level 4 -> 0x1800  __gfx__ rows 96..127  (shared spritesheet/map memory)

PICO-8 memory layout: 0x0000-0x1FFF is the 128x128 4bpp spritesheet (64 bytes
per row, low nibble = left/even pixel, high nibble = right/odd pixel);
0x2000-0x2FFF is the 128x32 map.  Levels 3 and 4 live in the lower half of the
spritesheet, which the art never touches.
"""

from __future__ import annotations

import hashlib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CART = ROOT / "assets" / "source" / "bee.day.v16.p8"
GEN = ROOT / "assets" / "generated"
EXT = ROOT / "assets" / "extracted"

PICO8_PALETTE = [
    (0x00, 0x00, 0x00), (0x1D, 0x2B, 0x53), (0x7E, 0x25, 0x53), (0x00, 0x87, 0x51),
    (0xAB, 0x52, 0x36), (0x5F, 0x57, 0x4F), (0xC2, 0xC3, 0xC7), (0xFF, 0xF1, 0xE8),
    (0xFF, 0x00, 0x4D), (0xFF, 0xA3, 0x00), (0xFF, 0xEC, 0x27), (0x00, 0xE4, 0x36),
    (0x29, 0xAD, 0xFF), (0x83, 0x76, 0x9C), (0xFF, 0x77, 0xA8), (0xFF, 0xCC, 0xAA),
]

# source address of each level's `reload(0x2000, s[20], 0x800)` (from lv_sky)
LEVEL_RELOAD_SRC = [0x2000, 0x2800, 0x1000, 0x1800]


def parse_sections(text: str) -> dict[str, list[str]]:
    sections: dict[str, list[str]] = {}
    name = None
    for line in text.splitlines():
        m = re.fullmatch(r"__(\w+)__", line.strip())
        if m:
            name = m.group(1)
            sections[name] = []
        elif name is not None:
            sections[name].append(line)
    return sections


def parse_gfx(lines: list[str]) -> list[list[int]]:
    rows = []
    for line in lines:
        line = line.strip()
        if not line:
            continue
        if len(line) != 128 or any(c not in "0123456789abcdef" for c in line.lower()):
            raise ValueError(f"bad __gfx__ row: {line[:40]}...")
        rows.append([int(c, 16) for c in line])
    if len(rows) != 128:
        raise ValueError(f"__gfx__ has {len(rows)} rows, expected 128")
    return rows


def parse_hex_bytes(lines: list[str]) -> bytearray:
    out = bytearray()
    for line in lines:
        line = line.strip()
        if line:
            out += bytes.fromhex(line)
    return out


def pack_sheet(pixels: list[list[int]]) -> list[list[int]]:
    """128x128 pixels -> 128 rows x 64 bytes (low nibble = even x)."""
    packed = []
    for row in pixels:
        packed.append([
            (row[x] | (row[x + 1] << 4)) for x in range(0, 128, 2)
        ])
    return packed


def extract_atr_tapes(lua_text: str) -> list[str]:
    m = re.search(r"atr_tapes\s*=\s*\{(.*?)\}", lua_text, re.S)
    if not m:
        raise ValueError("atr_tapes not found in __lua__")
    return re.findall(r'"([^"]*)"', m.group(1))


def c_array_bytes(values: list[int], per_line: int = 16) -> str:
    lines = []
    for i in range(0, len(values), per_line):
        chunk = values[i:i + per_line]
        lines.append("    " + ", ".join(f"0x{v:02x}" for v in chunk) + ",")
    return "\n".join(lines)


def main() -> int:
    cart = Path(sys.argv[1]) if len(sys.argv) > 1 else CART
    raw = cart.read_bytes()
    text = raw.decode("utf-8")
    sections = parse_sections(text)

    pixels = parse_gfx(sections["gfx"])
    sheet = pack_sheet(pixels)                       # 128 x 64
    gff = parse_hex_bytes(sections["gff"])           # 256 bytes
    if len(gff) != 256:
        raise ValueError(f"__gff__ is {len(gff)} bytes, expected 256")
    mapmem = parse_hex_bytes(sections["map"])        # 4096 bytes
    if len(mapmem) != 4096:
        raise ValueError(f"__map__ is {len(mapmem)} bytes, expected 4096")

    # memory image of the ranges reload() can source from
    def mem_slice(addr: int, length: int) -> list[int]:
        if 0x0000 <= addr and addr + length <= 0x2000:
            flat = [b for row in sheet for b in row]
            return flat[addr:addr + length]
        if 0x2000 <= addr and addr + length <= 0x3000:
            return list(mapmem[addr - 0x2000:addr - 0x2000 + length])
        raise ValueError(f"reload source {addr:#x}+{length:#x} outside gfx/map")

    levels = [mem_slice(addr, 0x800) for addr in LEVEL_RELOAD_SRC]

    GEN.mkdir(parents=True, exist_ok=True)
    EXT.mkdir(parents=True, exist_ok=True)

    # ---- C header -----------------------------------------------------------
    header = """/* Generated by tools/p8_extract.py from assets/source/bee.day.v16.p8.
 * Do not edit by hand; rerun the extractor instead. */
#ifndef P8_ASSETS_H
#define P8_ASSETS_H

#include <stdint.h>

#define P8_GFX_W 128
#define P8_GFX_H 128
#define P8_GFX_ROW_BYTES 64
#define P8_LEVEL_COUNT 4
#define P8_LEVEL_W 128
#define P8_LEVEL_H 16
#define P8_LEVEL_BYTES (P8_LEVEL_W * P8_LEVEL_H)

/* 128x128 4bpp sprite sheet: one byte per two pixels, low nibble = even x. */
extern const uint8_t p8_gfx[P8_GFX_H][P8_GFX_ROW_BYTES];
/* Sprite flags (`fget`): bit 0 = solid, bit 1 = pollen, bit 2 = hive, bit 3 = flower. */
extern const uint8_t p8_gff[256];
/* 128x16 tile map per level, indexed by level-1 (the order start_stage() loads). */
extern const uint8_t p8_levels[P8_LEVEL_COUNT][P8_LEVEL_BYTES];

static inline uint8_t p8_gfx_pixel(int x, int y)
{
    uint8_t b = p8_gfx[y][x >> 1];
    return (uint8_t)((x & 1) ? (b >> 4) : (b & 0x0f));
}

#endif /* P8_ASSETS_H */
"""
    (GEN / "p8_assets.h").write_text(header, newline="\n")

    # ---- C source -----------------------------------------------------------
    src = ["/* Generated by tools/p8_extract.py -- do not edit. */",
           '#include "p8_assets.h"', "",
           "const uint8_t p8_gfx[P8_GFX_H][P8_GFX_ROW_BYTES] = {"]
    for row in sheet:
        src.append("    { " + ", ".join(f"0x{b:02x}" for b in row) + " },")
    src.append("};")
    src.append("")
    src.append("const uint8_t p8_gff[256] = {")
    src.append(c_array_bytes(list(gff)))
    src.append("};")
    src.append("")
    src.append("const uint8_t p8_levels[P8_LEVEL_COUNT][P8_LEVEL_BYTES] = {")
    for lv, lvl in enumerate(levels):
        src.append(f"    /* level {lv + 1}: reload source {LEVEL_RELOAD_SRC[lv]:#06x} */")
        src.append("    {")
        src.append(c_array_bytes(lvl))
        src.append("    },")
    src.append("};")
    src.append("")
    (GEN / "p8_assets.c").write_text("\n".join(src), newline="\n")

    # ---- raw text kept for later versions (audio, attract tapes) -----------
    (EXT / "sfx.txt").write_text("\n".join(l.strip() for l in sections["sfx"] if l.strip()) + "\n", newline="\n")
    (EXT / "music.txt").write_text("\n".join(l.strip() for l in sections["music"] if l.strip()) + "\n", newline="\n")
    tapes = extract_atr_tapes("\n".join(sections["lua"]))
    (EXT / "atr_tapes.txt").write_text(
        "\n".join(f"{i}: {t}" for i, t in enumerate(tapes, 1)) + "\n", newline="\n")

    # attract tapes as C strings (v4+): ord(c) - 48 is the recorded button byte
    atr_h = ["/* Generated by tools/p8_extract.py -- do not edit. */",
             "#ifndef P8_ATTRACT_H", "#define P8_ATTRACT_H", "",
             f"#define P8_ATR_TAPE_COUNT {len(tapes)}"]
    for i, t in enumerate(tapes):
        atr_h.append("static const char p8_atr_tape_%d[] = %s;" % (i + 1, json.dumps(t)))
    atr_h += ["static const char *const p8_atr_tapes[P8_ATR_TAPE_COUNT] = {",
              "    " + ", ".join("p8_atr_tape_%d" % (i + 1) for i in range(len(tapes))), "};",
              "static const int p8_atr_tape_len[P8_ATR_TAPE_COUNT] = {",
              "    " + ", ".join(str(len(t)) for t in tapes), "};",
              "#endif", ""]
    (GEN / "p8_attract.h").write_text("\n".join(atr_h), newline="\n")

    # SFX / music as C tables (v5 audio). __sfx__ line: 4 header bytes
    # (mode, speed, loop start, loop end) + 32 notes x 5 hex digits
    # (pitch 0..63, waveform 0..7, volume 0..7, effect 0..7).
    # __music__ line: flags byte + 4 channel sfx indices (0x40 = disabled).
    sfx_lines = [l.strip() for l in sections["sfx"] if l.strip()]
    mus_lines = [l.strip() for l in sections["music"] if l.strip()]
    aud = ["/* Generated by tools/p8_extract.py -- do not edit. */",
           "#ifndef P8_AUDIO_H", "#define P8_AUDIO_H", "",
           "#include <stdint.h>", "",
           f"#define P8_SFX_COUNT {len(sfx_lines)}",
           f"#define P8_MUSIC_COUNT {len(mus_lines)}",
           "typedef struct { uint8_t speed, loop_start, loop_end, unused;",
           "                 uint8_t pitch[32], wave[32], vol[32], eff[32]; } P8Sfx;",
           "typedef struct { uint8_t flags; uint8_t ch[4]; } P8Music;",
           "static const P8Sfx p8_sfx_table[P8_SFX_COUNT] = {"]
    for line in sfx_lines:
        hdr = bytes.fromhex(line[:8])
        pitch, wave, vol, eff = [], [], [], []
        for i in range(32):
            s = line[8 + 5 * i: 8 + 5 * i + 5]
            pitch.append(int(s[0:2], 16))
            wave.append(int(s[2], 16))
            vol.append(int(s[3], 16))
            eff.append(int(s[4], 16))
        aud.append("    { %d, %d, %d, 0," % (hdr[1], hdr[2], hdr[3]))
        aud.append("      {" + ",".join(str(v) for v in pitch) + "},")
        aud.append("      {" + ",".join(str(v) for v in wave) + "},")
        aud.append("      {" + ",".join(str(v) for v in vol) + "},")
        aud.append("      {" + ",".join(str(v) for v in eff) + "} },")
    aud.append("};")
    aud.append("static const P8Music p8_music_table[P8_MUSIC_COUNT] = {")
    for line in mus_lines:
        b = bytes.fromhex(line.replace(" ", ""))
        aud.append("    { %d, { %s } }," % (b[0], ", ".join(str(x) for x in b[1:5])))
    aud.append("};")
    aud.append("")
    (GEN / "p8_audio.h").write_text("\n".join(aud) + "#endif\n", newline="\n")

    # ---- optional preview ---------------------------------------------------
    preview_note = "skipped"
    try:
        from PIL import Image
        scale = 4
        img = Image.new("RGB", (128 * scale, 128 * scale))
        px = img.load()
        for y in range(128):
            for x in range(128):
                r, g, b = PICO8_PALETTE[pixels[y][x]]
                for dy in range(scale):
                    for dx in range(scale):
                        px[x * scale + dx, y * scale + dy] = (r, g, b)
        img.save(GEN / "spritesheet_preview.png")
        preview_note = "assets/generated/spritesheet_preview.png"
    except Exception as exc:  # Pillow not installed
        preview_note = f"skipped ({exc})"

    # ---- manifest -----------------------------------------------------------
    used_tiles = sorted({b for lvl in levels for b in lvl})
    manifest = {
        "source": {
            "path": "assets/source/bee.day.v16.p8",
            "bytes": len(raw),
            "sha256": hashlib.sha256(raw).hexdigest(),
            "version_line": text.splitlines()[1],
        },
        "sections": {k: len(v) for k, v in sections.items()},
        "gfx": {"width": 128, "height": 128, "bytes": len(sheet) * 64},
        "gff": {"bytes": len(gff)},
        "maps": {
            "bytes_per_level": 2048,
            "reload_sources": [f"0x{a:04x}" for a in LEVEL_RELOAD_SRC],
            "tiles": [{"tile": t, "flags": gff[t]} for t in used_tiles],
        },
        "sfx_count": len([l for l in sections["sfx"] if l.strip()]),
        "music_count": len([l for l in sections["music"] if l.strip()]),
        "attract_tapes": [len(t) for t in tapes],
        "preview": preview_note,
    }
    (GEN / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", newline="\n")

    print(f"cart        {cart} ({len(raw)} bytes, sha256 {manifest['source']['sha256'][:16]}...)")
    print(f"gfx         {len(sheet)} rows x 64 bytes -> {len(sheet) * 64} bytes")
    print(f"gff         {len(gff)} bytes")
    for i, lvl in enumerate(levels):
        nonzero = sum(1 for b in lvl if b)
        print(f"level {i + 1}     src {LEVEL_RELOAD_SRC[i]:#06x} -> 2048 bytes ({nonzero} non-zero)")
    print(f"used tiles  {used_tiles}")
    print(f"sfx/music   {manifest['sfx_count']} sfx, {manifest['music_count']} music patterns")
    print(f"tapes       lengths {manifest['attract_tapes']}")
    print(f"preview     {preview_note}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
