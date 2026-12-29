/* game.c - BEE DAY (PC-FX port) v1: title screen, sky, hills, clouds, logo.
 *
 * Literal 16.16 fixed-point port of the matching functions in
 * assets/source/bee.day.v16.p8 (by akb). Lua line references are in the
 * comments. Nothing from the play loop is ported yet: see docs/ROADMAP.md.
 */
#include "game.h"

/* ---------------------------------------------------------- fixed hlp --- */

static inline p8fix fmul(p8fix a, p8fix b)
{
    return (p8fix)(((int64_t)a * b) >> 16);
}

/* Lua's % is floored: result has the sign of the divisor. */
static inline p8fix fmod_floor(p8fix a, p8fix b)
{
    p8fix q;
    if (b == 0) return 0;
    q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) q -= 1;
    return a - q * b;
}

#define MAP_W ((p8fix)1024 << 16)
#define TICK_1_30 ((p8fix)2185)   /* 1/30 s in 16.16 (PICO-8: time += 1/30) */

/* ----------------------------------------------------------- lv_sky ----- */
/* Lua (line 69): lv_sky rows are 1-based; index 0 here is Lua s[1].
 *   s[1]      background colour
 *   s[2..15]  seven (fillp, colour) pairs for the dithered sky bands
 *   s[16]     hill colour          s[17] cloud colour
 *   s[18]     landmark sprite base (0 = none)   s[19] exit tile x
 *   s[20]     map reload source address         s[21] hummingbird x (0 = none)
 *   s[22]     butterfly wing colour             s[23] landmark frame stride
 */
#define S(s, i) ((s)[(i) - 1])

static const int32_t lv_sky[4][23] = {
    /* 1: dawn daisies */
    { 14, -32191, 254, 23130, 254, 32190, 254, 0, 15,
      -32191, 239, 23130, 239, 32190, 239, 1, 15, 0, 97, 8192, 0, 2, 0 },
    /* 2: tulip noon */
    { 12, -32736, 252, -32191, 252, 32190, 204, 0, 12,
      -32191, 204, 23130, 204, 32190, 204, 11, 15, 72, 64, 10240, 0, 0, 2 },
    /* 3: lily dusk */
    { 1, -32191, 209, 23130, 209, 32190, 209, 0, 13,
      -32191, 237, 23130, 237, 32190, 237, 2, 13, 0, 84, 4096, 740, 15, 0 },
    /* 4: night bloom */
    { 0, -32191, 96, 1056, 96, 32190, 16, 0, 1,
      -32191, 33, 23130, 33, 32190, 33, 0, 1, 80, 108, 6144, 0, 12, 0 },
};

static const int sky_y[8] = { 88, 96, 103, 108, 112, 115, 118, 120 };

/* ------------------------------------------------------------ state ----- */

int game_mode;            /* 0 = title (only mode in v1) */
int game_lvl;             /* 1..4 sky variant */

static p8fix title_t;
static uint32_t buttons;

static p8fix hill_col, cloud_col, wing_col;

static p8fix cloud_x[12], cloud_y[12], cloud_r[12];
static p8fix hill_x[6], hill_r[6];
static p8fix landmark_x, landmark_r, landmark_y;

static p8fix cam_x;
static p8fix time_fx;     /* the cart's `time`: stays 0 outside play mode */

/* ----------------------------------------------------- sky (lines 1083-1125) --- */

static void draw_stars(void)       /* line 1083 */
{
    int i;
    for (i = 0; i <= 26; i++) {
        p8fix ph = fmod_floor(p8_int(i) + fmul(time_fx, P8_F(2)), P8_F(9));
        int col = ph < P8_F(8) ? 6 : 5;
        p8_pset(p8_int((i * 73) % 127), p8_int((i * i * 11) % 78 + 2), col);
    }
}

static void draw_hills(void)       /* line 1103 */
{
    /* hill_par = 0.125, hill_period = 128 (lines 53-54) */
    p8fix off = fmod_floor(fmul(cam_x, P8_F(0.125)), P8_F(128));
    int i, k;
    for (i = 0; i < 6; i++) {
        p8fix base = hill_x[i] - off;
        for (k = -1; k <= 1; k++) {
            p8fix sx = base + k * P8_F(128);
            if (sx > P8_F(-64) && sx < P8_F(192))
                p8_circfill(sx, P8_F(150), hill_r[i], (int)hill_col);
        }
    }
}

static void draw_sky(void)         /* line 1088 */
{
    const int32_t *s = lv_sky[game_lvl - 1];
    int i;
    p8_rectfill(0, 0, P8_F(127), P8_F(87), S(s, 1));
    if (game_lvl == 4) draw_stars();
    for (i = 1; i <= 7; i++) {
        p8_fillp(S(s, i * 2));
        p8_rectfill(0, p8_int(sky_y[i - 1]), P8_F(127),
                    p8_int(sky_y[i] - 1), S(s, i * 2 + 1));
    }
    p8_fillp(0);
    draw_hills();
    if (S(s, 18) > 0) {
        int frame = p8_flr(fmul(time_fx, P8_F(1.6))) % 4;
        int n = S(s, 18) + frame * S(s, 23);
        p8fix x = landmark_x - fmod_floor(fmul(cam_x, P8_F(0.125)), P8_F(128)) - P8_F(8);
        p8_spr(n, x, landmark_y - P8_F(21), 2, 3, 0, 0);
    }
    p8_rectfill(0, P8_F(120), P8_F(127), P8_F(127), 4);
}

static void draw_clouds(void)      /* line 1115 */
{
    int i;
    for (i = 0; i < 12; i++) {
        p8fix sx = fmod_floor(cloud_x[i] - fmul(cam_x, P8_F(0.3)), MAP_W);
        if (sx > P8_F(132)) sx -= MAP_W;
        if (sx > P8_F(-14) && sx < P8_F(142)) {
            p8_circfill(sx, cloud_y[i], cloud_r[i], (int)cloud_col);
            p8_circfill(sx + cloud_r[i], cloud_y[i] + P8_F(1),
                        fmul(cloud_r[i], P8_F(0.75)), (int)cloud_col);
            p8_circfill(sx - cloud_r[i], cloud_y[i] + P8_F(1),
                        fmul(cloud_r[i], P8_F(0.6)), (int)cloud_col);
        }
    }
}

/* ---------------------------------------------------- title (lines 1439-1473) --- */

static void outp(const char *s, p8fix x, p8fix y, int c)   /* line 1439 */
{
    p8_print(s, x - P8_F(1), y, 0);
    p8_print(s, x + P8_F(1), y, 0);
    p8_print(s, x, y - P8_F(1), 0);
    p8_print(s, x, y + P8_F(1), 0);
    p8_print(s, x, y, c);
}

static void draw_title(void)       /* line 1446, logo branch (hs_show is nil) */
{
    p8fix bob, wf_t;
    int wf;

    draw_sky();
    draw_clouds();

    if ((title_t & 0xFFFF) > 0x4000) {          /* title_t % 1 > 0.25 */
        p8_print("press button to start", P8_F(23), P8_F(103), 0);
        p8_print("press button to start", P8_F(22), P8_F(102), 7);
    }

    bob = fmul(p8_sin(fmul(title_t, P8_F(0.4))), P8_F(2));
    wf_t = fmul(title_t, P8_F(8));
    wf = p8_flr(wf_t) % 2;
    p8_sspr(32, 8, 8, 8, P8_F(48), P8_F(54) + bob, P8_F(32), P8_F(32), 0, 0);
    p8_sspr(wf * 8, 8, 8, 8, P8_F(48), P8_F(30) + bob, P8_F(32), P8_F(32), 0, 0);

    {
        static const char title[] = "bee day";
        int i;
        for (i = 1; i <= 7; i++) {
            char g[8];
            p8fix y;
            /* Lua: "\^w\^t" .. char  -> two P8SCII codes in our '^'+letter form */
            g[0] = '^'; g[1] = 'w'; g[2] = '^'; g[3] = 't';
            g[4] = title[i - 1]; g[5] = 0;
            y = P8_F(10) + fmul(p8_sin(fmul(title_t, P8_F(0.35))
                                       + fmul(p8_int(i), P8_F(0.06))), P8_F(2));
            outp(g, p8_int(28 + i * 8), y, 10);
        }
    }
}

/* ----------------------------------------------------------- lifecycle --- */

void game_init(int force_level)
{
    int i;

    /* cart load: clouds (line 45), hills (line 55), landmark (line 62) */
    for (i = 0; i < 12; i++) {
        cloud_x[i] = p8_rnd(MAP_W);
        cloud_y[i] = P8_F(8) + p8_rnd(P8_F(32));
        cloud_r[i] = P8_F(3) + p8_rnd(P8_F(4));
    }
    for (i = 0; i < 6; i++) {
        hill_x[i] = p8_int(i * 21) + p8_rnd(P8_F(8));
        hill_r[i] = P8_F(38) + p8_rnd(P8_F(24));
    }
    landmark_x = P8_F(168);
    landmark_r = 0;
    for (i = 0; i < 6; i++) {
        if (hill_x[i] > P8_F(79) && hill_x[i] < P8_F(100) && hill_r[i] > landmark_r) {
            landmark_x = hill_x[i] + P8_F(128);
            landmark_r = hill_r[i];
        }
    }
    landmark_y = P8_F(150) - landmark_r;

    title_t = 0;
    cam_x = 0;
    time_fx = 0;
    buttons = 0;
    game_mode = 0;                              /* "title" */

    /* title_sky() (line 209): random time of day, or forced by the harness */
    if (force_level >= 1 && force_level <= 4)
        game_lvl = force_level;
    else
        game_lvl = 1 + p8_rndi(4);
    hill_col = S(lv_sky[game_lvl - 1], 16);
    cloud_col = S(lv_sky[game_lvl - 1], 17);
    wing_col = S(lv_sky[game_lvl - 1], 22);
    (void)wing_col;                              /* used from v3 on */
}

void game_set_buttons(uint32_t mask)
{
    buttons = mask;
}

void game_update(void)
{
    /* update_title() minus the mode changes: v1 has no gameplay to start. */
    title_t += TICK_1_30;
    (void)buttons;
}

void game_draw(void)
{
    draw_title();
}
