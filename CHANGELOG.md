# Changelog

All notable changes to the BEE DAY PC-FX port. Versions are milestone
releases: one entry per version, each with its own document in
`docs/versions/`. The original cartridge (`assets/source/bee.day.v16.p8`)
is never modified.

## v4.0.0 — 2026-12-29 — Meta game: days, high scores, attract mode

Details and evidence: [docs/versions/v4.md](docs/versions/v4.md).

### Added
- **Day summary screen**: real `next_stage` day branch (`mode="day"`,
  `day_t=0`, `day_tier` → `day_name`/`day_mul`, `day_k = day_nectars*mul`,
  `award_k(day_k)`), `update_day` (counter cap 999; advance → `day += 1`,
  counters reset, next day's level 1), `draw_day` (full animated summary:
  text after 250 frames, farmer/hive sprites, honey drops, fill bar,
  "+10000", blinking prompt), `day_lines`/`day_tiers` tables.
- **High scores / name entry**: `p8_dget`/`p8_dset` (cartdata slots),
  `hs_get`/`hs_better`/`hs_rank`/`hs_insert`, `start_entry`/`update_entry`/
  `draw_entry` (3-letter entry, `p8_btnp` edges, cursor, big letters),
  `abandon()` → entry when the score makes the board else attract,
  title `hs_show` table with reveal animation and timeout.
- **Attract mode**: `p8_attract.h` generated from the cart's `atr_tapes`
  (two tapes, 1073/1056 bytes), `start_attract`/`end_attract`, button-layer
  override (`gbtn`/`gbtn0`; tape bytes drive `btn()`), `draw_bd` banner,
  title idle (6 s) → attract, 5 s hs table → 6 s idle → attract, idle > 900
  frames during play → abandon, pad press during attract starts a real run.
- **Runtime**: `p8_btnp` + `p8_frame_start`, `p8_dget`/`p8_dset`, shared
  `draw_static_bg()` cache for title/entry, `MODE_ENTRY`/`MODE_DAY`,
  `GameDebug` v4 fields.
- **Tests**: `tests/test_meta.c` (9 checks) in `build.py test`; `test_flow.c`
  updated for the day screen + name-entry flow (43 checks); total **111**.

### Verified
- Host tests 111/111; `pcfx-headless` boots v4, plays the scripted run, and
  at field 4000 (no input) shows the attract demo replaying tape 1.

### Limits
- High scores are RAM-only for now (backup-RAM persistence still to wire).
- Audio hooks still silent (v5).

## v3.0.2 — 2026-12-29 — Fix: unaligned tile writes (missing ground/tile columns on PC-FX)

Bug fix only; scope unchanged from v3.0.0/v3.0.1.

### Fixed
- **Gaps / flashing missing columns in the ground and platform tiles at the
  right side of the picture** on the PC-FX emulator. The v3 baked-sprite fast
  path in `blit_tile()` blended a tile row with two 32-bit word stores at
  `&p8_screen[row + dx0]`, which the V810 only accepts when `dx0` is
  word-aligned. Map tiles are drawn at `dx0 = -cam_x + 8*cx`, so alignment
  follows `cam_x % 4`: as the camera moved in whole pixels, every other
  position had `cam_x % 4 == 2`, making every map tile write unaligned — the
  V810 wraps an unaligned word store, corrupting tile columns (most visibly
  the wide ground strips). Host/x86 builds tolerate unaligned stores, so the
  host harness and tests never saw it.
  `blit_tile()` now takes the word fast path only when `(dx0 & 3) == 0` and
  falls back to the byte path otherwise (the fast path still applies for
  sprites that sit on aligned x, and whenever `cam_x % 4 == 0`).
- Verified on `pcfx-headless`: emulator frame at `cam_x = 158` (mod 4 = 2,
  the broken alignment, field 400 of `tools/emu/v3_play.txt`) now shows
  continuous platforms and ground to the right edge, matching the host
  render; field-pair equality still 6/6 identical; tests 94/94; rates
  unchanged.

## v3.0.1 — 2026-12-29 — Fix: double-buffer flicker (stale rows)

Bug fix only; gameplay and scope unchanged from v3.0.0.

### Fixed
- **Glitchy / "interlaced" display while moving or hovering** in the PC-FX
  emulator. The v3 dirty-row upload compared the screen against the single
  shadow of the *previous frame*, but with double buffering the two KRAM pages
  are one tick apart: a row that changed at tick N (uploaded only to the
  hidden page) was skipped at tick N+1 (unchanged since N) and the flip then
  pointed at the *other* page, which still held the older row. Rows that
  changed on alternate ticks (bee bob, pollen, cloud edges, enemy edges)
  therefore flickered between two versions every field.
  `main_pcfx.c` now keeps **one shadow per KRAM page** (`shadow[2]` = what
  each page currently holds) and compares against the shadow of the page
  being written, so a skipped row is by definition already in that page.
- Verified with `tools/emu/field_pairs.py`: consecutive emulator fields of
  the same 30 Hz game tick are now pixel-identical (0 differing pixels across
  pairs 251/252, 291/292, 301/302, 521/522, 541/542, 561/562 in the scripted
  v3 run; previously these showed stale-row differences). Rates unchanged:
  title 30.0 ticks/s, idle play 30.0, scripted flight 29.4-29.8.

## v3.0.0 — 2026-12-29 — Critters and rules

Enemies, frogs, butterflies/cocoons and the hummingbird, plus a second PC-FX
performance pass (title back to 30 Hz, headroom for pollen bursts). Details:
[docs/versions/v3.md](docs/versions/v3.md).

### Added
- **Enemies** (`src/game.c`): `edat`/`mk_enemy`/`make_enemies`,
  `target_enemy_count`, `escalate` (half-map-ahead spawns, hurry spawns 128 px
  behind, cap 10, `spawn_flash`), `update_enemies`, `check_enemy_hit`,
  `hurt`, `scatter_pollen`, `enemy_hits_pollen`; enemy sprites + "swarm
  incoming" message in `draw_play`.
- **Frogs** (level 4): `update_frogs` (wind-up, tongue extend/retract, segment
  hit test), `draw_frogs` (2x2 frog sprite, tongue lines incl. PICO-8 chained
  `line(x0,y0,col)` via `p8_line_chain`, tip circle), `frog_x` table.
- **Butterflies/cocoons** (levels 2-4): `lv_coc` decoding, `update_butterflies`
  (open, flee/grace/run, loot loose grains as `thief` up to 8, sated drift,
  body-bump bust/stun, steal the back carried grain, recovery by touch),
  `draw_butterflies` with `pal(12, wing_col)`.
- **Hummingbird** (level 3): `update_hummingbird` (contact stun+shove, nectar
  knock-back to the source flower, sips the nearest filled flower, scared off
  within 12 px, chases the bee when nothing is filled), `draw_hummingbird`,
  `hum_drop`.
- **apply_day** full knob set (`escalate_first/every`, `frog_wind`, `grudge`,
  `bfly_spd`, `hum_spd`, `hum_cd`, `hum_sipt`).
- **Runtime**: `p8_line_chain`; follower slots are now tombstone-based
  (stable indices for cocoon `held` lists, append-at-tail preserved, 160
  slots); `p.stun` and critter timers are 16.16 fixed point.
- **Tests/tooling**: `tests/test_critters.c` (59 checks) wired into
  `build.py test` (94 checks total); host `--warp N`
  (`game_debug_start_level`); trace CSV critter columns;
  `tools/emu/v3_play.txt`.

### Changed (PC-FX performance)
- Baked 8x8 sprites (pixel + mask words) for identity-palette `blit_tile`
  (two word RMWs per row); `pal_dirty` tracking in `p8_pal`/`p8_pal_reset`.
- Dirty-row KRAM uploads (`shadow` compare; unchanged rows skipped).
- `fill_span` unrolled; `p8_sspr` column map + expanded sheet; `p8_print`
  direct row stores.
- Title background cache (sky/stars/hills/clouds memcpy'd each tick; logo and
  text drawn on top).
- Measured in `pcfx-headless`: title 24.6 → 30.0 ticks/s; play idle 30.0;
  scripted fly/burst/hover/deliver 29.6–29.8 ticks/s.

### Verified
- Host: 94/94 white-box checks; scripted level-1 session unchanged (burst,
  collect, deliver 6, score 630); warp-3 hummingbird chase/touch trace.
- Emulator: `tools/emu/v3_play.txt` bursts the flower, collects pollen, flies
  to the hive wall and delivers (banked 4, score 150 at field 740).

### Not yet
- v4 (day screen, high scores, attract mode), v5 (audio), v6 (headroom /
  hardware validation).

## v2.0.0 — 2026-12-29 — Core play loop

Playable level 1..4 loop: map, bee physics/collision, flowers, pollen economy,
hive, exit, results, HUD. Details, evidence and performance notes:
[docs/versions/v2.md](docs/versions/v2.md).

### Added
- **Game logic** (`src/game.c`): `new_run`/`apply_day`/`start_stage`/`next_stage`,
  `is_grounded`/`each_corner`/`solid_at`/`move_x`/`move_y`,
  `build_flowers`/`bump_flower`/`check_flower_bump`,
  `spawn_pollen_burst`/`try_pickup`/`collect_loose_pollen`/`update_followers`,
  `quota_progress`/`bankable_left`/`best_progress_left`/`check_unreachable`,
  `deliver_pollen`/`try_hive`/`show_payout`, `check_exit`, `add_score`/`award_k`/
  `fmt_score`, medals, `result_lines_build`, `advance`/`zx`, title → play,
  results tally, game-over auto-return.
- **Drawing** (`src/game_draw.c`): `draw_play` (wrapped map, flowers, hive life,
  exit, followers with `pal(10, …)`, bee + wings, carried nectar, HUD, exit
  arrow, payout popups, whoops / "level complete!" + tally), live parallax sky.
- **PICO-8 runtime**: `p8_btn`/`p8_set_buttons`, `p8_draw_map`, 128x32 map RAM
  (rows 16..31 keep the cart's second map half as on PICO-8).
- **Tests/tooling**: `tests/test_flow.c` + `build.py test` (35 white-box
  checks), host harness `--script`/`--trace`/`--shots`, `tools/emu/v2_play.txt`.
- **Docs**: `docs/versions/v2.md`, updated ARCHITECTURE / PICO8_COMPAT /
  PORTING_NOTES / ROADMAP / README.

### Changed (PC-FX performance: 15 → 30 ticks/s in pcfx-headless)
- BG0 switched to 16-colour 4bpp (4 px/word, 4096 words/page).
- Double buffer across KRAM banks A/B (`0x00000` / `0x20000`), BG0
  microprogram ROTATE slots moved to the shown page's bank at each flip.
- Word-store `fill_span`, period-4 word fast path for two-colour `fillp`
  fills, expanded sprite sheet in RAM + fully-visible `blit_tile` fast path,
  sqrt table and row clamping in `circfill`, 32-bit packed upload.

### Verified
- Host: 35/35 checks; scripted session bumps a flower, collects pollen,
  delivers 6 to the hive (score 630, banked 6) and wraps.
- Emulator: scripted pad input starts play, flies, lands; 30.0 ticks/s
  measured via `time_fx` RAM dumps; screenshots in `docs/images/v2_*.png`.

### Not yet
- Critters (v3), day summary / high scores / attract mode (v4), audio (v5),
  real-hardware validation.

## v1.0.0 — 2026-12-29 — Foundation & title screen

First version that boots on the PC-FX and shows the game's title screen.
Details, verification evidence and known gaps: [docs/versions/v1.md](docs/versions/v1.md).

### Added
- **Asset pipeline** `tools/p8_extract.py`: extracts the 128x128 4bpp sprite
  sheet, the 256 sprite-flag bytes, and all four 128x16 level maps from the
  `.p8` (levels 3/4 come from the cart's shared spritesheet/map memory, found
  by decoding `reload(0x2000, s[20], 0x800)` against `lv_sky`). Also keeps the
  raw SFX/music text and the two attract-mode input tapes for later versions.
- **Portable PICO-8 runtime** (`src/p8.c`, `src/p8.h`): 16.16 fixed-point
  maths (`sin`/`cos`/`sqrt`/`rnd`), 128x128 16-colour screen, `fillp` including
  two-colour fills, draw palette (`pal`), `pset`, `rectfill`, `rect`,
  `circfill`, `circ`, `line`, `spr`, `sspr`, `print` with P8SCII wide/tall
  control codes, map/`mget`/`mset`/`fget`/`reload`.
- **Ported title screen** (`src/game.c`): `lv_sky` table, `title_sky`,
  `draw_sky` (background, 7 dithered horizon bands, stars, landmark, ground),
  `draw_hills`, `draw_clouds`, `draw_title` (bobbing bee logo, wing frame,
  wide/tall "bee day" title with outline, blinking "press button to start").
- **Host harness** (`src/main_host.c`): runs the same C on Windows/Linux,
  scripted buttons, PPM frame dumps; used to check all four sky variants.
- **PC-FX target** (`src/main_pcfx.c`): KING BG0 256-colour bitmap, 128x128
  source pages in KRAM (double buffered), affine registers `A=0x0080`,
  `D=0x0089` stretch the 128x128 screen over the full 256x240 display;
  60 Hz field pacing with a 30 Hz game tick; pad mapping (I/II = hop/confirm).
- **Build driver** `tools/build.py` (+ `Makefile`): `assets`, `host`, `pcfx`,
  `disc`, `emu`, `all`, `clean`.
- **Documentation**: README, ROADMAP, ARCHITECTURE, PICO8_COMPAT,
  PORTING_NOTES, TOOLCHAIN (including the Windows LLVM build), CREDITS.

### Verified
- Host harness renders the title screen for sky variants 1..4
  (`docs/images/v1_title_level1..4.png`).
- The CD image built by `pcfx-cdlink-large` + `finish_cd.py` boots in
  `pcfx-headless` (HLE BIOS, no real BIOS needed) and displays the title
  screen; frames 1800 and 1830 differ only in the animated logo area
  (`docs/images/v1_pcfx_emulator.png`).

### Not yet
- Gameplay (starts in v2), audio (v5), high-score table / name entry /
  attract mode (v4). Buttons do nothing in v1 by design.
- Not tested on a retail PC-FX or with a real BIOS dump.
