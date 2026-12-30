# PICO-8 compatibility notes

What the port's runtime (`src/p8.c`) implements, what it deliberately does
not, and every place it differs from a real PICO-8. The cartridge is the
specification; each item says how it is handled here.

## Numbers and maths

| PICO-8 | Port | Notes |
|---|---|---|
| 16.16 fixed point numbers | `p8fix` (`int32_t`), `P8_ONE = 65536` | identical layout |
| `flr(x)` | `p8_flr(v) = v >> 16` | arithmetic shift = floor |
| `abs/sgn/min/max/mid` | `p8_abs/p8_sgn/p8_min/p8_max/p8_mid` | `mid(a,b,c)` same as PICO-8 |
| `sin(t)`, `cos(t)` | `p8_sin`, `p8_cos` | `t` in turns (1.0 = full circle), 256-entry table, result clamped to ±65534 |
| `sqrt(x)` | `p8_sqrt` | 64-bit integer square root of `x << 16` |
| `a / b` (fixed) | `fdiv_` in `game.c` | 64-bit intermediate, truncating (used for `hop_grace / hop_grace_max`) |
| `x % y` | `fmod_floor` in `game.c` | Lua `%` is floored, not C `%` |
| `rnd(n)` | `p8_rnd(n)` | own xorshift32; **not** PICO-8's PRNG |
| `rnd()` (no arg) | not needed yet | add in v4 with `rndi` if the cart needs it |
| `srand(seed)` | `p8_srand(seed)` | 0 replaced by a constant to keep xorshift alive |

## Screen and colour

- 128x128, 16 colours, one byte per pixel in `p8_screen[]`, values 0..15
  (v6: stored packed 4bpp, 4 px per 16-bit word, for the play field).
- **v7 hi-res screens**: the title, name-entry and day-summary screens are
  drawn natively at 256x240 in a separate 4bpp canvas (`hires_screen[]`,
  `src/hires.c`) with the same 16-colour PICO-8 palette, ordered-dither
  gradients, shaded art and a 5x7 native font (`src/hires_font.h`). Layouts,
  lettering and shading are new port art rather than the cart's 128x128
  pixels scaled up; the play field is unchanged (128x128).
- Palette: PICO-8's standard 16 colours. On the PC-FX they are converted to
  HuC6261 Y8U4V4 via the toolkit's `rgb_to_yuv.py` (approximate, slightly
  different hues from an RGB display).
- Colour 0 is the PC-FX transparent index; the backdrop is black, so index 0
  looks black on the PC-FX too. (Only BG0 is enabled, so nothing shows
  through.)
- `cls()` fills the screen with 0 (PICO-8 `cls()` default).

## Fill patterns (`fillp`) and two-colour fills

PICO-8's fill pattern is a 16-bit 4x4 tile; bit 15 is the top-left pixel
(row-major, highest bit first). `p8_fillp(p)` takes the PICO-8 number: low 16
bits are the pattern, `0` means solid. The fractional flag bits
(transparency / sprites / secondary palette / invert) are **not** implemented
(v1 does not use them).

Two-colour fills: in PICO-8 a colour argument can carry a second colour in
its high nibble (`rectfill(..., 0xFE)` = colours `0xF` and `0xE`). The cart's
`lv_sky` relies on this (`254`, `239`, `252`, `204`, `209`, `237`, `96`, `16`,
`33`).

The port's rule in `plot()`:

| colour argument | pattern bit = 1 | pattern bit = 0 |
|---|---|---|
| `col <= 0x0F` (single colour) | draw `col` | leave pixel untouched |
| `col` has high nibble set | draw **high** nibble | draw **low** nibble |

**Fidelity flag:** the two-colour nibble order is inferred from the cart's
data: with "1 → high nibble" all four `lv_sky` gradients are monotonic (night
goes black → sparse grey haze → blue → purple glow; dusk goes blue → lavender →
solid lavender → pink). The opposite order would put a 75%-grey band at the
top of the night sky. This has not been compared against a real PICO-8 frame;
if it ever is and the result differs, swap `hi` and `lo` in `plot()`.

## Draw palette (`pal`)

- `p8_pal(a, b)` remaps colour `a` to `b` for subsequent drawing
  (`pal(a,b)`); `p8_pal_reset()` is `pal()`. The remap is applied to the final
  colour index after fill/two-colour selection.
- `pal(tbl, p)` and secondary palettes are not implemented (not used yet).
- Colours already on screen are unaffected (matches PICO-8's default draw
  palette, not `pal(tbl, 1)` screen remaps).

## Primitives

All coordinates are 16.16 and floored, as in PICO-8.

| Call | Implementation | Deviations |
|---|---|---|
| `pset(x,y,c)` | `plot(flr(x), flr(y), c)` | none known |
| `rectfill(x0,y0,x1,y1,c)` | normalises corner order, clips to screen, per-pixel `plot` | none known |
| `rect(...)` | 4 edges via `plot` | none known |
| `circfill(x,y,r,c)` | integer radius `flr(r)`; for each row `dx = isqrt(r²-dy²)` | scanline form of a filled circle; PICO-8's exact edge pixels may differ by 1 px for some radii |
| `circ(x,y,r,c)` | midpoint circle on integer radius | may differ by a pixel from PICO-8 |
| `line(x0,y0,x1,y1,c)` | integer Bresenham on floored endpoints | may differ by a pixel on steep/shallow diagonals; remembers the end point |
| `line(x0,y0,c)` (no end point) | `p8_line_chain(x0,y0,c)` | PICO-8 draws to "the end of the last drawn line": used by the frog tongue's second line `line(fx+8, 114, 2)` after `line(fx+8, 113, tx, ty, 8)`. `LINE()` reset form is not implemented. |
| `spr(n,x,y,w,h,fx,fy)` | `w`×`h` sprites from `n` (sheet row stride 16 sprites), top-left at floor(x,y), colour 0 transparent, optional x/y flip | `palt()` not implemented (colour 0 is always transparent) |
| `sspr(sx,sy,sw,sh,dx,dy,dw,dh,fx,fy)` | nearest-neighbour stretch, destination top-left floored, `dw`,`dh` floored, colour 0 transparent | good enough for the 8x8→32x32 title art |
| `map(celx,cely,sx,sy,celw,celh)` | `p8_draw_map` | draws `celw` x `celh` map cells; tile value = sprite index; colour 0 transparent, current draw palette applied per pixel; a tile is one `blit_tile` (fast path when fully on screen). Only the 6-argument form is needed. |
| `tline` | not needed | — |

Notes on v2 usage:

- The sky's two-colour `fillp` bands go through a word-periodic fast path in
  `p8_rectfill` (same rule as `plot()`; see the table above). Single-colour
  pattern fills still use `plot()`.
- `p8_rectfill`/`p8_circfill` use word/span fills when no fill pattern is
  active; the result is pixel-identical to the `plot()` loop.
- `p8_draw_map` iterates columns and skips columns wholly off-screen, so the
  wrapped second copy (`sx = -cam_x + 1024`) costs almost nothing when not
  visible.
- `circfill` uses integer radius `flr(r)` and `hw = floor(sqrt(r^2 - dy^2))`
  per row (same rasterisation as v1, now with a table for r^2 <= 4095).

## Text (`print`)

- The play field uses the port's **own 3x5 font** in a 4x6 cell
  (`src/p8_font.h`, ASCII 32..126 plus a descender row). It is not PICO-8's
  glyph bitmap; letter shapes differ, the 4 px advance and the wide/tall
  geometry match. (v7: the hi-res title/entry/day screens use a separate
  native 5x7 font, `src/hires_font.h`, 6 px advance, drawn at scale 1/2/4
  with outlined variants — not PICO-8's glyphs either.)
- P8SCII control codes used by the cart: `^w` (wide: glyph 2x horizontally,
  advance 8 px) and `^t` (tall: glyph 2x vertically, 12 px line height).
  In the C sources they are written as `'^'` followed by the letter, e.g.
  `"^w^t" "b"` (in the Lua cartridge `"\^w\^t"` is a single control byte per
  code; the extractor does not need to translate Lua strings because the
  strings used for the title are re-authored in `game.c`).
  Both flags toggle and persist for the rest of the call, matching
  `"^w^t"..char` used per letter in the title.
- `print` outlines (`outp`) are drawn as 4 separate offset prints, exactly
  like the cart.
- No automatic newline/wrap, no `?` shorthand, no `\n` handling: not used.
- Centred text helper `pc(s,y,c) = print(s, 64 - #s*2, y, c)` is in the cart
  and will arrive with the v2 HUD/results.

## Sprites, flags, map

- **v7.2 bee override**: sprites 16..25 are overwritten in the expanded
  sheet at `p8_init()` with the port's hand-redrawn bee art
  (`src/p8_bee_art.h`; same 8x8 cells and palette, rounder corners, orange
  shade row under the yellow stripes, fuller wing). The generated `p8_gfx`
  sheet asset itself stays the cart's; `p8_sheet_px(x,y)` returns the
  expanded (overridden) sheet pixel, used by the hi-res `hi_spr` blitter.
- Sprite sheet stored nibble-packed (`p8_gfx[y][x>>1]`, low nibble = even x);
  `p8_gfx_pixel(x,y)` reads it. It is the cart's full 128x128 sheet; the art
  only uses sprites 0..127 (rows 0..63), rows 64..127 hold level maps 3 and 4
  and are never read as sprites.
- `p8_fget(sprite, flag)` reads the extracted `p8_gff[256]`: bit 0 = solid,
  bit 1 = loose pollen tile, bit 2 = hive, bit 3 = flower; the high nibble of
  flower tiles encodes the pollen colour used by `pal(10, fget(f.col)\16)`.
- `p8_levels[4][2048]`: level order 1..4 as loaded by
  `reload(0x2000, s[20], 0x800)` (sources 0x2000, 0x2800, 0x1000, 0x1800).
- `p8_map[4096]` is the live map RAM, 128x32 tiles like PICO-8's
  `0x2000-0x2FFF`. `p8_init` fills it with the cartridge's map (rows 0..15 =
  `p8_levels[0]`, rows 16..31 = `p8_levels[1]`); `p8_reload(0x2000, src,
  0x800)` overwrites rows 0..15 only, so rows 16..31 keep that original
  second half — exactly what PICO-8's `mget` sees for `ty >= 16` (e.g. a
  `solid_at` probe just below the screen reads level 2's row). `p8_mget`/
  `p8_mset` cover 0..127 x 0..31 and return 0 / ignore outside.
  `p8_reload(dst, src, len)` mirrors `reload()` against a virtual cartridge
  image (sheet 0x0000..0x1FFF + original map 0x2000..0x2FFF).

## Table iteration (`all`) and deletion

The cart deletes elements from `followers` while iterating it with `all()`
(`bump_flower`, `collect_loose_pollen`, `update_followers`, `deliver_pollen`,
`update_butterflies`, `bump_flower`'s `del(followers, fl)`). This port assumes
PICO-8's "safe delete" semantics: deleting the current element shifts the
next element into its slot and the iteration continues with that element (no
skip). In C this is written as index loops that do not advance after a
delete. If PICO-8 turns out to skip, the visible difference is only how many
carried pollen grains transfer per flower touch in `bump_flower`.

## Audio (v5)

- `sfx(n, [channel])`: one-shot on the given channel (0–3); `n = -1` stops
  the channel. `music(n, [fade], mask)`: plays patterns from `n` on the
  channels in `mask` (cart uses mask 7 → channels 0–2); `music(-1)` stops
  (fade time ignored). Pattern advance when the longest channel SFX ends;
  loop-end flag jumps back to the starting pattern.
- Note fields: pitch 0–63 (33 = A4 440 Hz), waveform 0–7, volume 0–7,
  effect 0–7. Effects approximated: 1 slide (linear to next note pitch),
  2 vibrato (±0.5 semitone @ 8 Hz), 3 drop (2 octaves down), 4/5 fade
  in/out (linear), 6/7 arpeggio (0/+4/+7 at 2/4 ticks per step).
- Waveforms are 32-step 5-bit PSG tables approximating PICO-8's synth
  (triangle, tilted saw, saw, square, pulse, organ, noise, phaser).
- PC-FX mapping: PICO-8 channels 0–3 → SoundBox PSG channels 0–3; the PSG's
  hardware noise (channels 4–5) is not used (wave 6 is a noise waveform).

## Controls

`btn(i)` bits used by the cart: 0 left, 1 right, 2 up, 3 down, 4 O (z), 5 X
(x). `game_set_buttons(mask)` forwards to `p8_set_buttons()`; `p8_btn(i)`
reads bit `i`, `p8_btn(-1)` is `btn()` (any button). `zx()` is btn 4 or 5
(the keyboard `stat(34)` path is dropped). PC-FX pad mapping: d-pad, I/III/V
→ O (btn 4), II/IV/VI → X (btn 5). In `pcfx-headless --commands` files the
PC-FX pad names are A/B/C/X/Y/Z, so button `B` (=II) confirms and hops.

`adv_lock` starts true at power-on and on returning to the title, so a title
confirm needs a released frame first (release then press), exactly like the
cart's `advance()`.

## Things the cart uses that are intentionally not implemented

| PICO-8 feature | v1 treatment | Planned |
|---|---|---|
| `sfx`, `music` | implemented in `src/p8_sound.c` (v5): 4 voices, 1/120 s ticks, pitch/wave/vol/effect, loops, music patterns with loop flags and channel mask, SFX overriding a music channel | see [versions/v5.md](versions/v5.md) for the effect/wave approximations |
| `cartdata`, `dget`, `dset` | not called | v4 (PC-FX backup RAM) |
| `menuitem`, `poke(0x5f2c/0x5f2d)`, `stat(30..34)` | ignored | never (PC-FX has no PICO-8 host layer) |
| `fillp` fractional flags, `palt`, `pal(tbl, p)`, `sspr` fractional sizes | unsupported | only if a later version needs them |
| `time()` / `t()` | not used | — |
