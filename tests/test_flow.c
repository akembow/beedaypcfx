/* tests/test_flow.c - white-box host test for the v2 game flow.
 *
 * Links the real game.c / game_draw.c / p8.c and drives them with scripted
 * buttons plus a few direct state writes (exit_open, p.x/p.y, game_over) to
 * reach paths that need a long play session. Build & run:
 *
 *   python tools/build.py test
 */
#include <stdio.h>
#include <string.h>

#include "game_internal.h"

uint32_t p8_time_ms(void) { return 0; }
void p8s_plat_init(void) { }
void p8s_plat_voice(int ch, int on, int freq, int vol5, int wave)
{
    (void)ch; (void)on; (void)freq; (void)vol5; (void)wave;
}

static int checks, fails;

#define CHECK(cond, msg) do { \
    checks++; \
    if (cond) { printf("ok   %s\n", msg); } \
    else { printf("FAIL %s  (line %d)\n", msg, __LINE__); fails++; } \
} while (0)

static void step(void)
{
    game_update();
    game_draw();
}

static void tick(uint32_t mask, int frames)
{
    game_set_buttons(mask);
    while (frames-- > 0) step();
}

int main(void)
{
    GameDebug d;
    int guard;

    p8_init();
    p8_srand(0x0bee0001u);
    game_init(1);                       /* forced sky/level 1 at the title */

    /* ---- title -> play ------------------------------------------------ */
    tick(0, 3);                         /* adv_lock clears on a released frame */
    game_set_buttons(P8_BTN_X); step();
    game_debug(&d);
    CHECK(d.mode == MODE_PLAY, "title: confirm starts play");
    CHECK(d.lvl == 1, "new_run starts on level 1");
    CHECK(d.nfresh == 12 && d.nspent == 0 && d.nready == 0, "12 fresh flowers built");
    CHECK(d.px == 32 && d.py == 56, "bee starts at (32,56)");
    CHECK(d.card == 90, "card timer starts at 90");
    CHECK(d.nfollowers == 0 && d.carried == 0, "no followers at start");
    CHECK(p8_mget(1, 4) == 0, "level 1 map loaded (no tile at 1,4)");

    /* ---- walking right lands on the first platform ------------------- */
    tick(P8_BTN_RIGHT, 24);
    game_debug(&d);
    CHECK(d.px > 70 && d.grounded == 1 && d.py == 88, "holding right falls onto the y=88 platform");
    CHECK(d.time_s == 0, "time still under a second (24 ticks)");

    /* ---- exit is closed until opened --------------------------------- */
    exit_open = 0;
    p.x = p8_int(exit_tx * 8 + 4);
    p.y = p8_int(112);
    p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0;
    tick(0, 1);
    game_debug(&d);
    CHECK(d.level_complete == 0, "exit does nothing while exit_open is false");

    /* ---- clear level 1 by standing in the opened exit ---------------- */
    exit_open = 1;
    tick(0, 1);
    game_debug(&d);
    CHECK(d.level_complete == 1, "opened exit at (exit_tx*8, ground) completes the level");
    CHECK(d.tally_total == 5, "result lines for a clean run: time, medal, banked, day/level, score");
    CHECK(d.tally_shown == 0, "tally starts at 0");
    CHECK(medal_name != 0 && strcmp(medal_name, "platinum") == 0, "sub-30s run earns platinum");
    CHECK(max_nectars == 9, "max_nectars: 3 colours x floor(32/10) = 9");
    CHECK(day_nectars == 0 && day_max == 9, "day_max accumulates max_nectars (9)");

    /* tally advances one line every 10 frames */
    tick(0, 9);
    CHECK(tally_shown == 0, "no tally line before frame 10");
    tick(0, 1);
    CHECK(tally_shown == 1, "first tally line at flash_timer 10");
    tick(0, 40);
    CHECK(tally_shown == 5, "all 5 result lines tallied within 50 frames");
    CHECK(tally_shown == tally_total, "tally complete");

    /* advance (after release) moves to level 2 */
    tick(0, 2);
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
    game_debug(&d);
    CHECK(d.mode == MODE_PLAY && d.lvl == 2, "advance after tally starts level 2");
    CHECK(d.level_complete == 0 && d.tally_total == 0, "level_complete reset");
    CHECK(d.exit_open == 0 && d.banked == 0 && d.nectars_done == 0, "stage state reset");
    CHECK(d.nfresh == 12, "level 2 flowers built");
    CHECK(p8_mget(7, 4) == 5 && p8_mget(28, 3) == 0, "level 2 map loaded (loose pollen tile at 7,4)");
    CHECK(d.score_hi == 7 && d.score == 5000, "platinum bonus 75k banked into score_hi/lo (7 * 10000 + 5000)");

    /* ---- helper: clear the current level via the opened exit ---------- */
    for (guard = 0; guard < 2; guard++) {
        tick(0, 2);
        exit_open = 1;
        p.x = p8_int(exit_tx * 8 + 4);
        p.y = p8_int(112);
        p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0;
        tick(0, 1);
        game_debug(&d);
        CHECK(d.level_complete == 1, "exit completes the level");
        if (!d.level_complete) break;
        /* advance #1 fills the tally, advance #2 starts the next stage */
        tick(0, 2);
        game_set_buttons(P8_BTN_X); step();
        tick(0, 2);
        game_set_buttons(P8_BTN_X); step();
        tick(0, 2);
    }
    game_debug(&d);
    CHECK(d.lvl == 4 && d.mode == MODE_PLAY, "levels 2 -> 3 -> 4");

    /* level 4 -> day summary screen (v4) */
    tick(0, 2);
    exit_open = 1;
    p.x = p8_int(exit_tx * 8 + 4);
    p.y = p8_int(112);
    p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0;
    tick(0, 1);
    tick(0, 2);
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
    game_debug(&d);
    CHECK(d.mode == MODE_DAY && d.lvl == 1, "after level 4: day summary screen");
    CHECK(day_nectars == 0 && day_max == 36, "day_max accumulated 9 per cleared level (4 x 9)");
    CHECK(day_mul == 0 && day_name && strcmp(day_name, "no nectar") == 0,
          "day_tier: 0 nectars = 'no nectar' x0");
    CHECK(day_k == 0, "day_k = day_nectars * day_mul = 0");

    /* advance on the day screen starts the next day */
    tick(0, 2);
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
    game_debug(&d);
    CHECK(d.mode == MODE_PLAY && day == 2 && d.lvl == 1, "advance on the day screen starts day 2 level 1");
    CHECK(d.nfresh == 12 && d.card >= 88, "day 2 level 1 started fresh (card timer running)");
    CHECK(day_nectars == 0 && day_max == 0, "day counters reset");

    /* ---- game over -> abandon -> name entry -> high-score table ------ */
    game_over = 1;
    flash_timer = 0;
    tick(0, 179);
    CHECK(game_mode == MODE_PLAY, "game over still showing before 180 frames");
    tick(0, 3);
    game_debug(&d);
    CHECK(game_mode == MODE_ENTRY && d.entry_rank == 1, "game over auto-abandons to name entry (rank 1)");
    CHECK(score_hi == 30, "four platinum clears = 300000 -> score_hi 30");
    tick(0, 2);
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
    game_debug(&d);
    CHECK(d.entry_slot == 2, "confirm moves to the next letter slot");
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
    game_debug(&d);
    CHECK(d.mode == MODE_TITLE && d.hs_show == 1, "third confirm inserts the score and returns to title (hs table)");
    {
        int hi, lo, a, b, c;
        hs_get(1, &hi, &lo, &a, &b, &c);
        CHECK(hi == 30 && lo == 0 && a == 1 && b == 1 && c == 1, "hs_insert stored score and letters in slot 1");
    }
    CHECK(hs_rank(30, 0) == 2, "inserted entry is no longer beaten by itself (next empty slot is 2)");

    printf("\n%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
