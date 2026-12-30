# Changelog

All notable changes to the BEE DAY PC-FX port. Versions are milestone
releases: one entry per version, each with its own document in
`docs/versions/`. The original cartridge (`assets/source/bee.day.v16.p8`)
is never modified.

## v7.2.0 — 2026-12-30 — In-game bee sprite upgrade

Details and old-vs-new comparison: [docs/versions/v7.2.md](docs/versions/v7.2.md).

### Changed (bee sprites 16..25; same 8x8 grid and PICO-8 palette)
- **Hand-redrawn bee** (`src/p8_bee_art.h`): rounder corners, blue eyes
  inset behind a 1 px grey rim, rounded head bottom-right, an orange (9)
  shade row under the yellow stripes, symmetric outward feet, and a fuller
  rounded white wing with a light-grey (6) shade band. Idle / run / fly
  frames for both facings (left-facing ones mirrored).
- **Applied in `p8_init`** over the expanded `s_px` sheet (before `bake_*`
  is built); the generated cart sheet asset is untouched. New
  `p8_sheet_px()` lets the hi-res canvas (`hi_spr`) use the upgraded art,
  so the play-field bee, the attract banner, the title mascot and the day
  summary bee all match.
- Hitboxes, physics, animation timing and palette unchanged.

### Verified
- Tests 133/133; host play frame differs from the v6 baseline only inside
  the bee's 8x8 cell (18 px, bbox x 64..71, y 111..119).
- Title 30.0 ticks/s (`title_t` 0.233 -> 4.234 over fields 60->300),
  scripted play 30.01 ticks/s; `field_pairs` 7/7 identical on the title at
  the new odd-field phase; emulator title + play captures in
  `docs/images/v7_pcfx_title.png` / `v7_pcfx_play.png`.
- Binary 83,892 bytes; `__end = 0x5bc80`.

## v7.1.0 — 2026-12-30 — Title art tweaks: flat yellow logo, double-size bee

Details: [docs/versions/v7.1.md](docs/versions/v7.1.md).

### Changed (title/entry/day art; same architecture as v7.0)
- **Logo face is flat yellow (10)** with the same 2 px black ring and plum
  drop shadow (removed the yellow → orange → brown per-row honey gradient).
- **Mascot at 10×** (80 px; was 5× / 40 px) with the same 1 px black outline,
  same bob (±3 px around by=116) and wing frames; wing placed on the bee's
  back as in the cart (y = body_y − 76). Occupies x 88..167, rows 86..199.
- **Mascot strip cache** enlarged: 14 states × 116 rows × 24 words (x 80..175,
  covering the outline spill), 78 KB; all 14 strips are pre-built during the
  title full redraw (`hi_mascot_prebuild`) so animation ticks stay under one
  field.
- **Prompt moved to y = 208** (strip rows 206..232) to clear the taller bee;
  high-score table uses the same position.

### Verified
- Title 30.0 ticks/s (`title_t` 0.233 → 4.234 over fields 60→300 = 120 ticks
  in 4.0 s; 1.234 → 4.901 over 220 fields = 110 ticks), scripted play 30.01
  ticks/s; `field_pairs` 3/3 identical on the title; play host frames
  byte-identical to v6; tests 133/133; binary 83,252 bytes,
  `__end = 0x5ba00`. Captures regenerated in `docs/images/v7_*.png`.

## v7.0.0 — 2026-12-30 — Graphics: native 256×240 screens, chunky lettering

Details, captures and measurements: [docs/versions/v7.md](docs/versions/v7.md).

### Added
- **Native hi-res canvas** (`src/hires.h/.c`): 256×240 4bpp screen
  (`hires_screen[]`, 64 words/row, 240 rows) in the BG0 word format, with
  fast small-block fills, `hi_blk4` 4×4 blocks, clipped circle/ring spans,
  lines, ordered-dither fills/bands (4×4 Bayer), outlined text helpers and
  scaled outlined cart sprites. Dirty-row API (`hi_mark`/`hi_dirty_reset`).
- **Native 5×7 font** (`src/hires_font.h`, 5×8 cell incl. descenders, 6 px
  advance, ASCII 32..126). Scale 1 for hints, scale 2 for bold UI text,
  scale 4 honey-gradient logo (yellow 10 → orange 9 → brown 4) with a 2 px
  black ring and plum drop shadow.
- **Hi-res title / name entry / day summary** (`src/game_draw.c`): dithered
  per-level sky gradients, chunky stars, shaded clouds (shadow + body +
  highlight), shaded hills (rim crescent in a per-level highlight colour),
  textured grass/soil ground, 5× outlined wing-flapping mascot, bold logo
  with sine bob, outlined prompt, high-score table, framed entry panel with
  big 4× letters and blinking underline, night-framed day panel with stats
  and the cart's honey-run animation at 2×.
- **PC-FX dual layout** (`src/main_pcfx.c`): hi-res pages at `0x04000`
  (bank A) / `0x24000` (bank B) with `A = D = 0x0100` and BG0 size 256
  (1:1, 256×240), switched in vblank against the 128×128 affine play
  layout (`A=0x80`, `D=0x89`, size 128) via `game_hires_active()`.
  Layout changes fill both pages of the new layout before the flip.
- **Incremental redraw + dirty-row upload** to hold 30 Hz with uncached V810
  RAM: scene cache (`hi_scene_buf`) restored per animated band, pre-rendered
  prompt strip, logo band redraw only on bob change, 14-state mascot strip
  cache (`hi_mac_bands`), memoised title/table/entry/day drawing, day
  animation band (rows 154..239) restored from a night-background cache;
  the platform uploads the union of this and the previous tick's dirty rows
  (hidden page is two ticks behind).
- Host harness dumps the hi-res canvas for hi-res modes (default 2× PPM).
- Docs/captures: `docs/versions/v7.md`, `docs/images/v7_*.png`
  (4 title skies, entry, day, high scores, emulator title).

### Unchanged
- Play field (128×128 rendered path), gameplay, audio and save handling.
  Host play frames remain byte-identical to the v6 baselines.

### Verified
- Tests 133/133; play baselines identical to v6; `field_pairs` 3/3 identical
  on title frames.
- Rates in `pcfx-headless`: title 30.0 ticks/s, high-score table 30.0,
  scripted play 30.01, forced-mode checks 30.0 for entry and day summary.
- Binary 83,260 bytes; `__end = 0x4f720`.

## v6.0.0 — 2026-12-29 — PC-FX polish: steady 30 Hz

Details and measurements: [docs/versions/v6.md](docs/versions/v6.md).

### Changed (performance; rendering pixel-identical to v5)
- **Packed 4bpp framebuffer**: `p8_screen` is stored in the BG0 16-colour word
  format (32 × 16-bit words per row, 4 pixels/word, leftmost in bits 15..12).
  KRAM upload is now a plain word copy (no per-word nibble packing); fills,
  two-colour patterns and baked sprites (16 KB, nibble masks) work on 16-bit
  words; `px_set` uses a switch so shifts are immediates.
- **Unaligned tile fast path**: tiles at `dx0 % 4` 1..3 are nibble-shifted
  across three screen words with immediate shifts — the baked fast path now
  applies at every camera alignment.
- **Play background cache**: sky base + clouds + map (keyed by level, cam_x
  and `p8_map_epoch`, bumped by `p8_mset`) is memcpy'd back on stationary
  ticks (hover/collect/idle) and rebuilt only when the camera moves; stars
  and landmark are drawn separately on top.
- Host PPM output decodes the packed screen; title/entry cache uses the same
  layout. `p8_cart_dirty`/`p8_cartdata()` accessors added for future save
  wiring.

### Verified
- Host frames byte-identical to v5 baselines (11 frames incl. levels 2/3,
  unaligned camera); `field_pairs.py` 6/6 + 4/4 identical; tests 133/133.
- `pcfx-headless` rates: **30.01 ticks/s** for the whole scripted run,
  flying, hovering and the title (v5 dipped to ~29.4 in flight; the
  intermediate packed build dipped to 24 until the unaligned fast path).
- Binary 71,068 bytes; `__end = 0x31c00`.

### Tried and withdrawn
- High-score persistence via the BIOS filesystem: hangs under the HLE BIOS
  (dispatcher unavailable) → reverted; scores remain RAM-only pending a
  real-BIOS build. Audio polish not done in this version.

## v5.0.0 — 2026-12-29 — Audio

Details, approximations and evidence: [docs/versions/v5.md](docs/versions/v5.md).

### Added
- **PICO-8 audio engine** (`src/p8_sound.c/.h`): 4 voices, 1/120 s ticks
  (4 per game tick), pitch/wave/vol/effect per note, loop points, effects
  1–7 (slide, vibrato, drop, fade in/out, arpeggio fast/slow), music pattern
  playback with loop-start/loop-end flags and the 0x40-disabled channel,
  one-shot SFX overriding a channel, `p8s_music_pattern()` for tests.
- **Data**: `assets/generated/p8_audio.h` generated by `tools/p8_extract.py`
  from the cart's `__sfx__`/`__music__` (42 SFX + 6 patterns).
- **PC-FX output** (`main_pcfx.c`): SoundBox PSG channels 0–3 with 32-step
  5-bit waveform RAM (`src/p8_sound_waves.inc`), pitch→divider table
  (`src/p8_psg_div.inc`, A4=440 at pitch 33), vol 0–7 → 0–31 mapping,
  change-cached register writes.
- **All call sites wired** (v1–v4 markers): stage start theme, bump/pickup/
  collect/hive/nectar SFX, steal/stun/tongue/hummingbird SFX, swarm, hurry
  sting + hurry music, exit stop + medal fanfares, results blip, game-over
  stop + death SFX, attract/entry music.
- **Tests**: `tests/test_audio.c` (22 checks) → 133 total.

### Verified
- `pcfx-headless --wav` capture: music starts after confirm, FFT peaks on the
  score's notes (660/292/440/880/164 Hz); rate unchanged at 30.0 ticks/s.
- `python tools/build.py test` → 133/133.

### Limits
- Waveforms/effects are close approximations of PICO-8's synth (PSG wave RAM);
  music fade-out time ignored; high scores still RAM-only.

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
