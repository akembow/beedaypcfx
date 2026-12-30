/* game.h - BEE DAY (PC-FX port) public interface.
 *
 * v2: title screen + core play loop (map, bee, flowers, pollen followers,
 * hive, exit, results, HUD). Logic lives in game.c, drawing in game_draw.c;
 * see docs/versions/v2.md.
 */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include "p8.h"

#ifdef __cplusplus
extern "C" {
#endif

/* PICO-8 button bits as read by btn(i): 0 left, 1 right, 2 up, 3 down,
 * 4 O (z / hop / hover), 5 X (x / hop / hover / confirm). */
#define P8_BTN_LEFT  (1u << 0)
#define P8_BTN_RIGHT (1u << 1)
#define P8_BTN_UP    (1u << 2)
#define P8_BTN_DOWN  (1u << 3)
#define P8_BTN_O     (1u << 4)
#define P8_BTN_X     (1u << 5)

/* Seed must be set with p8_srand() before game_init(). `force_level` is
 * 0 for the cart's normal random title sky, or 1..4 to pin the sky variant
 * (the host harness uses this to render all four skies). */
void game_init(int force_level);
void game_set_buttons(uint32_t mask);
void game_update(void);   /* one PICO-8 tick (1/30 s) */
void game_draw(void);
/* v7: 1 when the current screen is drawn in the native 256x240 hi-res
 * canvas (title / name entry / day summary), 0 for the 128x128 play field. */
int game_hires_active(void);

/* Debug / harness visibility. */
extern int game_lvl;      /* current sky variant / level 1..4 */
extern int game_mode;     /* 0 = title, 1 = play */

typedef struct {
    int mode, lvl;
    int px, py;            /* bee position, whole pixels */
    int grounded, stun, nectar;
    int nfollowers, carried, nfresh, nspent, nready;
    int banked, nectars_done, score, score_hi;
    int exit_open, level_complete, game_over;
    int tally_shown, tally_total;
    int time_s;            /* flr(time) */
    int card;
    /* v3 critters */
    int nenemies, nfrogs, ncocoons, nopen;
    int hum_on, hum_x, hum_cd;   /* hum_cd in whole frames */
    int spawn_flash;
    /* v4 meta */
    int day_t, hs_show, atr, atr_c, atr_i, atr_buttons;
    int entry_rank, entry_slot;
} GameDebug;

void game_debug(GameDebug *d);
/* Harness/test helper: jump straight into play on level `lvl` (day 1). */
void game_debug_start_level(int lvl);

#ifdef __cplusplus
}
#endif

#endif /* GAME_H */
