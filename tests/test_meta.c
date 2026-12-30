/* tests/test_meta.c - white-box host test for v4 (attract mode, idle, day). */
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

static void step(void) { game_update(); game_draw(); }
static void tick(uint32_t mask, int frames)
{
    game_set_buttons(mask);
    while (frames-- > 0) step();
}

int main(void)
{
    GameDebug d;
    uint32_t seen = 0;
    int i;

    p8_init();
    p8_srand(0x0bee0001u);
    game_init(1);

    /* title: after atr_idle (6 s) with no pad input -> attract starts */
    tick(0, 170);
    game_debug(&d);
    CHECK(d.mode == MODE_TITLE && d.atr == 0, "title stays for 6 s of idle");
    tick(0, 20);
    game_debug(&d);
    CHECK(d.atr == 1 && d.mode == MODE_PLAY, "idle title starts the attract mode");
    CHECK(d.lvl == 1 && d.atr_c > 30 && d.atr_c <= 50, "attract: tape 1 on lvl 1, title card counting down");
    CHECK(atr_len == 1073 && atr_tape != 0, "attract tape 1 (1073 bytes) loaded");

    /* title card counts down, then the tape plays recorded inputs */
    for (i = 0; i < 120; i++) {
        step();
        game_debug(&d);
        seen |= (uint32_t)d.atr_buttons;
    }
    CHECK(seen != 0, "attract tape playback drives button bits (btn() override)");
    {
        int moved = (d.px != 0);
        (void)moved;
    }

    /* any real pad press ends the attract and starts a normal game */
    game_set_buttons(P8_BTN_RIGHT);
    step();
    tick(0, 2);
    game_debug(&d);
    CHECK(d.atr == 0 && d.mode == MODE_PLAY && d.card >= 88, "pad press in attract starts a real run");

    /* idle for 900 frames during play -> abandon: no high score -> end_attract
     * -> title with the high-score table shown */
    tick(0, 910);
    game_debug(&d);
    CHECK(d.mode == MODE_TITLE && d.hs_show == 1 && d.atr == 0,
          "idle abandon (no top score) returns to title showing hs table");

    /* hs table times out after 5 s, then 6 s idle starts the attract again */
    {
        int off_at = -1;
        for (i = 0; i < 400 && off_at < 0; i++) {
            step();
            game_debug(&d);
            if (!d.hs_show) off_at = i + 1;
        }
        CHECK(off_at > 60 && off_at <= 200, "hs table times out (atr_hs = 5 s)");
    }
    tick(0, 190);
    game_debug(&d);
    CHECK(d.atr == 1 && d.lvl == 2, "second attract cycles to tape 2 (lvl 2)");

    printf("\n%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
