# Porting notes — reading the cartridge

Notes taken while taking `bee.day.v16.p8` apart. Useful for v2+ work and for
anyone editing the port.

## Cartridge file

`assets/source/bee.day.v16.p8` — 87,553 bytes, 1,873 lines, header
`version 43`, sha256 `641717ebc59bdcb28a380ace98479cc27078f837bd8fbb94d77d62edcd4a4dc`.
Credit line: `-- bee day v16 / -- by akb`.

| Section | Lines | Size | Content |
|---|---|---|---|
| `__lua__` | 4..1527 | ~1525 lines | the whole game (`_init` line 203, `_update` 668, `_draw` 1214) |
| `__gfx__` | 1529..1656 | 128 rows x 128 hex px | 128x128 4bpp sheet; rows 0..63 art (sprites 0..127), rows 64..127 **shared map memory** |
| `__label__` | 1657..1785 | — | cart label image (not used) |
| `__gff__` | 1786..1788 | 256 bytes | sprite flags |
| `__map__` | 1789..1821 | 32 rows x 128 bytes | 128x32 tile map; rows 0..15 = level 1, rows 16..31 = level 2 |
| `__sfx__` | 1822..1864 | 42 lines | SFX 0..41 (game uses 0..21; 22..41 unused) |
| `__music__` | 1867..1873 | 6 patterns | 4 channels each; patterns 0 (theme), 1, 2, 4 (hurry), 5 |

Line 1389 holds `atr_tapes = { "...", "..." }` — two recorded input tapes
(1,073 and 1,056 characters) for the attract mode; `build.py`/extractor copy
them to `assets/extracted/atr_tapes.txt`.

## Where the four levels live

`start_stage()` (line 217) does `reload(0x2000, s[20], 0x800)` where `s =
lv_sky[lvl]`. Reading `s[20]` out of the four `lv_sky` rows (line 69):

| level | `s[20]` | cart ROM range | where in the `.p8` |
|---|---|---|---|
| 1 dawn daisies | 8192 = `0x2000` | map rows 0..15 | `__map__` lines 1790..1805 |
| 2 tulip noon | 10240 = `0x2800` | map rows 16..31 | `__map__` lines 1806..1821 |
| 3 lily dusk | 4096 = `0x1000` | sheet rows 64..95 | `__gfx__` lines 1593..1624 |
| 4 night bloom | 6144 = `0x1800` | sheet rows 96..127 | `__gfx__` lines 1625..1656 |

PICO-8 memory: `0x0000..0x1FFF` is the 128x128 4bpp sheet (64 bytes/row,
low nibble = even x, high nibble = odd x); `0x2000..0x2FFF` the map. Levels 3
and 4 are stored in the lower half of the sheet, which the art never touches
(all sprites are `n <= 127`). The extractor builds the virtual ROM image and
slices `reload` sources from it; `p8_reload()` mirrors that at runtime.

Note `__gfx__` rows 64..127 look like noise in the preview PNG — that is the
map data (tiles `0x06` hive, `0x02` ground, `0x20`/`0x30`/`0x40`… flowers).

## Tile flags (`__gff__`)

Tiles used by the four maps and their flags byte:

| tile | dec | flags | meaning in the cart |
|---|---|---|---|
| 0x02 | 2 | 0x01 | ground — `fget(t,0)` solid (`is_grounded`, `solid_at`) |
| 0x05 | 5 | 0x02 | loose pollen tile — `fget(t,1)` (`try_pickup`) |
| 0x06 | 6 | 0x04 | hive — `fget(t,2)` (`try_hive`) |
| 0x1e, 0x23, 0x26, 0x2a, 0x2e, 0x38, 0x3a, 0x3c, 0x3e | … | 0x68/0xA8/0xC8/0xE8/0x88 | flowers — `fget(t,3)` set; `fget(t)\16` = pollen colour for `pal(10, …)` |
| 0x03, 0x07..0x0d, 0x1a, 0x1b, 0x1f, 0x24, 0x2c, 0x30, 0x36, 0x34, 0x3b, 0x2d, 0x28, 0x33 | … | 0x00 | decorative background tiles |

(`build.py assets` prints the current list from `manifest.json`.)

## `lv_sky` fields (line 69) — 23 numbers per level

```
s[1]      background colour (top of sky rectfill 0..87)
s[2..15]  seven (fillp, colour) pairs for the bands sky_y[1..8] = 88,96,103,108,112,115,118,120
s[16]     hill colour          s[17] cloud colour
s[18]     landmark sprite base (0 = none; 72 = sun frames on noon)
s[19]     exit tile x          s[20] map reload source address
s[21]     hummingbird x (0 = none; 740 on dusk)
s[22]     butterfly wing colour (used by pal(12, s[22]) in draw_butterflies)
s[23]     landmark frame stride
```

The "colour" values in `s[2..15]` are two-colour fill colours: high nibble and
low nibble. E.g. night level: `-32191, 96` = pattern `0x8241` with colour
`0x60` (grey 6 / black 0), then solid `1` (dark blue), then `0x21` (purple 2 /
blue 1) — a black → grey haze → blue → purple glow horizon. See
[PICO8_COMPAT.md](PICO8_COMPAT.md) for the nibble-order decision.

## Globals set at cart load vs. in `_init`

- Load time (top level): `map_w = 1024`; `gravity/fall_gravity/...` constants
  (line 13); `edat`, `lv_sky`, `sky_y`, `lv_coc`, `lv_name`, `frog_x`,
  `pollen_per_flower...` ; `clouds` (12 random), `hills` (6 random) and the
  landmark (first hill with `79 < x < 100` and max radius gets
  `landmark_x = x + 128`); `medals`, `quota...`; `mode = "title"`,
  `title_t, idle_t = 0, 0`; `cartdata(...)`, `atr_*` constants, `atr_tapes`.
- `_init()` → `new_run()` → `start_stage()` (level 1, resets `time = 0`,
  `cam_x = 0`, creates `p`, enemies, followers…), then `title_sky()` which
  sets `lvl = 1 + flr(rnd(4))` and only updates `hill_col`, `cloud_col`.
- So at the title screen `time == 0`, `cam_x == 0`, `lvl` is random 1..4, and
  the bee/flowers/enemies exist but are not drawn. v1 reproduces the visible
  subset: hills, clouds, landmark, random `lvl`, `hill_col`/`cloud_col`.

## Lua → C conventions in `src/game.c`

- Functions keep the Lua names (`draw_sky`, `draw_hills`, `draw_clouds`,
  `draw_stars`, `draw_title`, `outp`) with a `// line NNN` comment pointing at
  the cartridge line.
- Lua 1-based tables are stored as 0-based C arrays but always accessed via
  `S(s, i)` where `i` is the Lua index (`S(s,16)` = `s[16]`).
- `split"a,b,c"` constant lists become C tables (`sky_y`), fractional
  constants become `P8_F(0.125)`-style literals inside functions.
- `p8fix` arithmetic mirrors PICO-8: `fmul` for products of two fixed values,
  `fmod_floor` for `%`, `p8_int(i)` for integer-to-fixed.
- `p8` API calls are named `p8_<lua name>` (`p8_pset`, `p8_rectfill`, …).
- Platform state (`buttons`) is pushed in with `game_set_buttons(mask)`.

## Open fidelity questions (to settle when the matching feature is ported)

1. Two-colour `fillp` nibble order (see PICO8_COMPAT.md) — affects the sky
   bands in v1 and possibly `pal(10, …)` flower/follower colours later.
2. Exact PICO-8 circle/line rasterisation (cosmetic, ±1 px on some edges).
3. PICO-8 font glyph shapes (the port has its own 3x5 font).
4. PICO-8's PRNG — decorations (hills/clouds) and any `rnd()` gameplay
   (scatter velocities, enemy spawn positions, butterfly/angry states) will not
   replay identically to a PICO-8 session, but logic is distribution-identical.
5. `title_t % 1 > 0.25` blink timing uses the raw 16.16 fraction, which is
   exact; `time += 1/30` uses 2185 to match 30 ticks = 1.000 s.

## v2 notes (play loop)

- `src/game.c` = logic, `src/game_draw.c` = drawing, shared state declared in
  `src/game_internal.h` (externs for `p`, flowers, followers, score, etc.).
  Each ported function keeps its Lua name and a `// line N` comment.
- `start_stage()` calls `p8_reload(0x2000, S(s,20), 0x800)`; the live map is
  128x32 as on PICO-8 (rows 16..31 stay as the cart's second map half, level
  2). `solid_at`/`mget` probes at `ty >= 16` therefore read level 2's row
  data, exactly like the cartridge running on PICO-8.
- Level 1 quick reference (tile flags: 0x02 ground, 0x05 loose pollen,
  0x06/0x1e hive walls at the edges, 0x24/0x26/0x28 flower tiles):
  12 flowers, 4 loose pollen tiles, the hive is the left/right wall
  (deliver by touching x <= 6 or wrapping to the right wall), exit at
  tile x = `exit_tx` (level 1: 97) standing on the ground row (y = 112).
- `fget(f.col)` with no flag means the whole flags byte; the flower colour
  for `pal(10, …)` is `p8_gff[col] >> 4` (high nibble of the tile's flags).
- Remember Lua's argument evaluation order for RNG: `spawn_pollen_burst`
  calls `rnd(0.6)` once for `dx` then once for `dy` per grain;
  `update_followers` calls `rnd(0.1)` twice per floating follower.
- Placeholders that v4 replaces: `next_stage()` after level 4 wraps to
  level 1 of the next day (cart shows the day summary); `abandon()` returns
  to the title (cart does high-score entry / attract mode).
- `time_fx` is the cart's `time`; `title_t` its `title_t`. `card` counts
  down once per tick; `draw_flowers` decrements `f.deny` once per draw call
  and `draw_hive_life` decrements `hive_haul` once per draw call (as in the
  cart, where draw runs once per tick).
- PC-FX cost: the software redraw is the bottleneck. v2 made it fit one 60 Hz
  field in the emulator (see docs/versions/v2.md "PC-FX performance work").
  If v3/v4 drawing makes the tick exceed a field again, the loop silently
  drops from 30 to 20 Hz (period 3 fields) — measure with the `time_fx` RAM
  dump trick described there before/after adding drawing work.

## v3 notes (critters)

- `edat` (line 14) is a constant table with fractional columns; on the V810
  it is stored as integer thousandths (`500` = 0.50) and converted in
  `mk_enemy()` with `milli()` → `fdiv_(p8_int(v), p8_int(1000))`, which
  truncates exactly like PICO-8's 16.16 literals.
- Timers that take `apply_day` values are 16.16: `p.stun`, frog `t`, cocoon
  `flee`/`grace`/`run`, hummingbird `cd`/`sip`. `grudge = 15*dk` happens to
  be an integer (15..33) for days 1..7.
- Follower slots are stable (tombstone array, append-at-tail allocation).
  Cocoon `held[]` stores slot indices; followers are marked `thief` while
  held and stay in the followers list (so `update_followers` and the draw
  loop still see them, and butterflies overwrite their positions each tick).
- `update_butterflies`: opening a cocoon (`open` set) skips the flight logic
  for that tick (Lua `if not c.open then ... else ... end`).
- Critters per level: enemies everywhere (count `e0` on day 1, escalated);
  cocoons via `lv_coc` (level 1: 0, level 2: 2, level 3: 4, level 4: 2);
  frogs only on level 4 (`lvl \ 4 * e0`); hummingbird when `lv_sky[22] > 0`
  (level 3, x = 740, patrol origin `hum.px/py`).
- `hum.touch` latches contact so one touch = one stun; `p.stun <= 0` gates
  re-steals. `p.kx` is the shove velocity (decays `*= 0.9` per tick).
- The frog tongue's second `line(fx+8, 114, 2)` is PICO-8's chained form:
  end point omitted = end of the previous line (implemented as
  `p8_line_chain`).
- All audio hooks inside these functions (`sfx(6)`, `sfx(12)`, `stop_music`,
  `sfx(min(n,4))`, …) are left for v5.

## v6 notes (performance)

- `p8_screen` is packed 4bpp BG0 words (`uint16_t`, 4 px/word, leftmost
  pixel in bits 15..12). Anything that reads pixels must decode nibbles
  (`main_host.c` PPM dump does). `title_bg`/`play_bg` cache buffers use the
  same word array size (`P8_SCREEN_WORDS`).
- V810 rules that bit us twice: (1) word stores/loads must be 4-byte aligned
  (v3.0.2 unaligned tile bug); (2) variable shifts do not exist — shifts in
  hot helpers must be immediate (`switch` per residue) or clang emits helper
  calls (v6 `px_set` / unaligned tile path).
- The play background cache must NOT include time-animated elements (stars,
  landmark): draw them after the cache copy/store. It must be invalidated on
  any `mset` — done via `p8_map_epoch`.
- High-score persistence attempt (v6): the BIOS filesystem
  (`filesys_init`/`filesys_save_file`, `/SRAM/BEEDAY/SCORE.DAT`) hangs on a
  blank screen under the HLE BIOS which lacks the dispatcher. Only call it
  when a real BIOS is guaranteed; `p8_cart_dirty`/`p8_cartdata()` are ready.
- Measure with the profiler (`pcfx-headless-prof`, `tools/v810sim` etc.) and
  the `time_fx` RAM dump trick; verify rendering changes against host PPM
  baselines before rebuilding the disc.

## Things worth knowing before v2

- The playfield is the full 128x16 map (no vertical scroll). The camera only
  wraps horizontally: `cam_x = (p.x - 64) % map_w`, with `map(0,0,-cam_x,0,
  128,16)` drawn twice (second at `-cam_x + map_w`).
- World-to-screen helpers already in the cart: `wx(x)` (with 24 px margin) and
  `spr3(n,x,y,f)` (with 8 px margin).
- `pal(10, …)` is used per follower (`fget(f.col)\16 or 7`) and per exit
  (`pal(10, cell)`), so the draw palette must be cheap and reset with `pal()`.
- `p8_fillp` flags are not needed by the cart so far (all its `fillp` values
  are plain 16-bit patterns).
- All drawing in the cart is 30 Hz (`_update` and `_draw` once per tick);
  there is no `_update60`.
