# Roadmap

Each version is a milestone release of the same repository. A version is
"done" only when its document in `docs/versions/` exists, its evidence
(screenshots, command output, map/RAM figures) is recorded there, and the
host harness and the PC-FX emulator both agree on what should be on screen.

| Version | Theme | Status |
|---|---|---|
| v1 | Foundation & title screen | **done** (2026-12-29) — [docs/versions/v1.md](versions/v1.md) |
| v2 | Core play loop | **done** (2026-12-29) — [docs/versions/v2.md](versions/v2.md) |
| v3 | Critters and rules | **done** (2026-12-29) — [docs/versions/v3.md](versions/v3.md) |
| v4 | Meta game: days, medals, scores, attract mode | **done** (2026-12-29) — [docs/versions/v4.md](versions/v4.md) |
| v5 | Audio | **done** (2026-12-29) — [docs/versions/v5.md](versions/v5.md) |
| v6 | PC-FX polish: steady 30 Hz | **done** (2026-12-29) — [docs/versions/v6.md](versions/v6.md) |
| v7 | Graphics: native 256×240 title/entry/day, 5×7 font, 16-colour shading | **done** (2026-12-30) — [docs/versions/v7.md](versions/v7.md) |
| next | high-score backup-RAM save (real-BIOS validated), audio tuning, real-hardware run | planned |

---

## v1 — Foundation & title screen (done)

Scope: asset extraction, portable PICO-8 runtime, title screen (sky/hills/
clouds/logo/text), host harness, PC-FX video + input + 30 Hz loop, CD image,
documentation, toolchain setup.

Deliberately excluded and deferred: every gameplay system, high-score table
(`hs_show` branch of `draw_title`), attract-mode tapes, cartdata, audio.

## v2 — Core play loop (done)

Goal: a playable stage with the map, the bee and the pollen economy, no
critters yet. Delivered; see [docs/versions/v2.md](versions/v2.md) for the
final scope, deviations (post-level-4 wrap and `abandon()` are placeholders
for v4) and the PC-FX performance work (now 30 ticks/s in the emulator).
Original scope notes kept below for reference.

- `new_run`, `apply_day`, `start_stage`, `next_stage` skeleton; `mode =
  "play"`; title → play on confirm.
- Map: `reload(0x2000, s[20], 0x800)` per level via `p8_reload`, `draw` of the
  wrapped 128x16 map (`map(0,0,-cam_x,0,128,16)` + the `+map_w` twin), camera
  `cam_x = (p.x - 64) % map_w`, `wx()`/`spr3()` helpers.
- Bee: `p` state, `is_grounded`, `each_corner`, `solid_at`, `move_x`,
  `move_y`, hop/hover (`zx()`), dive (down), stun, `hop_grace` ground boost,
  `facing_left`, wing/run animation frames.
- Flowers: `build_flowers`, `bump_flower` (fresh → spent, pollen burst,
  ready → nectar carry, fill from followers, deny blink), `check_unreachable`,
  `filled` pips drawing, colour from tile high nibble (`pal(10, ...)`).
- Pollen: `spawn_pollen_burst`, `try_pickup`, `collect_loose_pollen`,
  `update_followers` (follow chain + loose float physics), `carried_count`,
  `deliver_pollen` (hive payout, `pay_pop`, `exit_open`), `count_pollen`,
  `loose_tiles`, `nothing_left`, `quota_progress`, `bankable_left`,
  `best_progress_left`.
- Exit: `check_exit`, `draw_exit`, off-screen arrow, `level_complete`,
  `result_lines`, `tally_shown`/`tally_total`, `advance()`.
- HUD: `print("score: ...")`, time with medal colour, progress, nectar dots.
- `draw_sky` with real `time`, `cam_x` parallax (`draw_hills`, `draw_clouds`,
  landmark), `draw_hive_life` (pset particles), `draw_stars` twinkle.
- Time: `time += 1/30` while playing, `card` (level name) timer.

Exit criteria: scripted-input host run clears level 1 (or reaches the exit)
with a deterministic frame dump sequence; the same run in `pcfx-headless`
shows the same HUD values; RAM still well below 2 MB.

## v3 — Critters and rules (done)

Goal: enemies, frogs, butterflies/cocoons and the hummingbird, with their
steal/stun/hum-drop rules. Delivered; see
[docs/versions/v3.md](versions/v3.md) for the final scope, deviations and the
v3 performance work (baked sprites, dirty-row uploads, title cache).
Original scope notes kept below for reference.

- Enemies: `make_enemies`/`mk_enemy`, `escalate`, `target_enemy_count`,
  `update_enemies`, `check_enemy_hit`, `enemy_hits_pollen`, `hurt`,
  `scatter_pollen`, `hit_cd`, `spawn_flash` message.
- Frogs: `frogs` init/update/draw (tongue aim, line/circle drawing, hit test).
- Butterflies/cocoons: `update_butterflies`, `draw_butterflies` (with
  `pal(12, wing_col)`), steal/steal-back/robbery-stun rules, `flee`, `grace`,
  `run`, `held`, `pickup_delay`, `thief` flags.
- Hummingbird: `update_hummingbird`, `draw_hummingbird`, `hum_drop`, sip/cd
  behaviour, `hum` from `lv_sky`.

Exit criteria: host scripted scenario reproduces steal/robbery/stun/hum-drop
and the debug values match the Lua logic line-by-line; emulator screenshots
of each critter.

## v4 — Meta game: days, medals, scores, attract mode

- Day cycle: `update_day`, `draw_day`, `day_tier`, `day_lines`, `day_tiers`,
  `award_k`, `add_score`, `fmt_score`, `score_str`.
- Medals and results: `medal_at`, `medal_col`, `medal_sfx`, `got_completion`,
  `every_drop`, `nectars_done`, `day_nectars`, `day_max`, `max_nectars`.
- High scores: `cartdata`/`dget`/`dset` → PC-FX backup RAM (or RAM for
  host/emulator), `hs_rank`, `hs_insert`, `start_entry`/`update_entry`/
  `draw_entry` (board entry UI), `draw_title` `hs_show` branch.
- Attract mode: `atr_tapes` (extracted to `assets/extracted/atr_tapes.txt`),
  `start_attract`, `end_attract`, idle timers, `draw_bd`, `zx()` replay input.
- `menuitem`, `music_on` toggle, pause.

Exit criteria: high score survives an emulator restart (save file), attract
demo runs from the tapes, a full 4-level day cycle completes on host.

## v5 — Audio

- PICO-8 audio data (22 used SFX of 42, 6 four-channel music patterns) is
  already extracted raw to `assets/extracted/sfx.txt` / `music.txt`.
- Choose implementation: (a) bake SFX and the 3 loops (theme, hurry, + jingle
  fanfares) to PCM/ADPCM and play through PC-FX sound hardware, or (b) a small
  4-voice software synth on the V810. Record the decision and measured CPU
  cost.
- Wire `sfx()`, `music()` hooks; host harness can dump a WAV for comparison.

Exit criteria: music + SFX audible in pcfx-headless `--wav` capture; no frame
budget regression.

## v6 — PC-FX polish and hardware validation

- Measure the per-frame cost in `pcfx-headless --profiler`/ktrace and the
  title's full redraw; introduce dirty-rectangle or cached-background uploads
  once gameplay costs more.
- Optional: second KRAM bank for the back buffer, trained icache layout.
- Real hardware / real BIOS validation (the documented v1 evidence uses the
  HLE BIOS), PAL/NTSC timing sanity, `make master`/`ddp` disc mastering, CD-DA
  soundtrack optional.

## v7 — Graphics: native 256×240 screens (done)

Goal: use the PC-FX's full 256×240 resolution for the non-gameplay screens
with a 16-colour PICO-8 palette, bold chunky lettering and dithered shading,
while keeping the play field pixel-identical and every screen at 30 Hz.
Delivered; see [docs/versions/v7.md](docs/versions/v7.md) for the canvas,
font, art, dual BG0 layout, incremental redraw / dirty-row upload design,
captures and measurements.

- `src/hires.h/.c` (256×240 canvas + primitives + dirty rows),
  `src/hires_font.h` (5×7 font), hi-res `draw_title` / `draw_entry` /
  `draw_day` in `src/game_draw.c`, `game_hires_active()` +
  `hi_screens_reset()`, dual layout + range upload in `src/main_pcfx.c`,
  hi-res dump in `src/main_host.c`.

## Guiding rules

1. The `.p8` cartridge is the specification. Every ported function cites the
   Lua function/line it comes from; fidelity beats cleverness.
2. Fixed-point 16.16 everywhere in game code (no floats on the V810).
3. Every version must be checkable on the host harness *and* on the PC-FX
   (emulator or hardware) before it is called done.
4. Document deviations in `docs/PICO8_COMPAT.md` as they are made.
