/* game_draw.c - BEE DAY (PC-FX port) drawing: title screen, sky system and
 * the play field (map, flowers, hive, exit, bee, followers, HUD, overlays).
 *
 * Literal port of the matching Lua functions; "line N" comments point at
 * assets/source/bee.day.v16.p8.
 */
#include "game_internal.h"
#include "p8_assets.h"

#include <string.h>

#define MAP_W ((p8fix)1024 << 16)

/* -------------------------------------------------------- sky (1083-1125) --- */

static void draw_stars(void)          /* line 1083 */
{
    int i;
    for (i = 0; i <= 26; i++) {
        p8fix ph = fmod_floor_(p8_int(i) + fmul_(time_fx, P8_F(2)), P8_F(9));
        int col = ph < P8_F(8) ? 6 : 5;
        p8_pset(p8_int((i * 73) % 127), p8_int((i * i * 11) % 78 + 2), col);
    }
}

static void draw_hills(void)          /* line 1103 */
{
    /* hill_par = 0.125, hill_period = 128 (lines 53-54) */
    p8fix off = fmod_floor_(fmul_(cam_x, P8_F(0.125)), P8_F(128));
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

/* Time-independent part of the sky (background, dithered bands, hills,
 * ground): cacheable with the map in the play background cache. */
static void draw_sky_base(void)
{
    const int32_t *s = lv_sky[game_lvl - 1];
    int i;
    p8_rectfill(0, 0, P8_F(127), P8_F(87), S(s, 1));
    for (i = 1; i <= 7; i++) {
        p8_fillp(S(s, i * 2));
        p8_rectfill(0, p8_int(sky_y[i - 1]), P8_F(127),
                    p8_int(sky_y[i] - 1), S(s, i * 2 + 1));
    }
    p8_fillp(0);
    draw_hills();
    p8_rectfill(0, P8_F(120), P8_F(127), P8_F(127), 4);
}

/* Time-animated sky elements: night stars and the animated landmark sprite. */
static void draw_sky_fx(void)
{
    const int32_t *s = lv_sky[game_lvl - 1];
    if (game_lvl == 4) draw_stars();
    if (S(s, 18) > 0) {
        int frame = p8_flr(fmul_(time_fx, P8_F(1.6))) % 4;
        int n = S(s, 18) + frame * S(s, 23);
        p8fix x = landmark_x - fmod_floor_(fmul_(cam_x, P8_F(0.125)), P8_F(128)) - P8_F(8);
        p8_spr(n, x, landmark_y - P8_F(21), 2, 3, 0, 0);
    }
}

static void draw_sky(void)            /* line 1088 */
{
    draw_sky_base();
    draw_sky_fx();
}

static void draw_clouds(void)         /* line 1115 */
{
    int i;
    for (i = 0; i < 12; i++) {
        p8fix sx = fmod_floor_(cloud_x[i] - fmul_(cam_x, P8_F(0.3)), MAP_W);
        if (sx > P8_F(132)) sx -= MAP_W;
        if (sx > P8_F(-14) && sx < P8_F(142)) {
            p8_circfill(sx, cloud_y[i], cloud_r[i], (int)cloud_col);
            p8_circfill(sx + cloud_r[i], cloud_y[i] + P8_F(1),
                        fmul_(cloud_r[i], P8_F(0.75)), (int)cloud_col);
            p8_circfill(sx - cloud_r[i], cloud_y[i] + P8_F(1),
                        fmul_(cloud_r[i], P8_F(0.6)), (int)cloud_col);
        }
    }
}

/* --------------------------------------------------- text (lines 1151-1160) --- */

static void pc(const char *s, int y, int c)   /* line 1151 */
{
    p8_print(s, p8_int(64 - (int)strlen(s) * 2), p8_int(y), c);
}

static void outp(const char *s, p8fix x, p8fix y, int c)   /* line 1439 */
{
    p8_print(s, x - P8_F(1), y, 0);
    p8_print(s, x + P8_F(1), y, 0);
    p8_print(s, x, y - P8_F(1), 0);
    p8_print(s, x, y + P8_F(1), 0);
    p8_print(s, x, y, c);
}

/* -------------------------------------------------- title (lines 1446-1473) --- */

/* Static background cache for the title / entry screens: the sky, stars,
 * landmark frame, hills and clouds only depend on (game_lvl, time_fx, cam_x),
 * which are constant while those screens idle. Render them once into
 * title_bg and memcpy them back each tick instead of redrawing everything. */
static uint16_t title_bg[P8_SCREEN_WORDS] __attribute__((aligned(4)));
static int title_bg_valid, title_bg_lvl;
static p8fix title_bg_time, title_bg_cam;

/* Play background cache (see draw_play). */
static uint16_t play_bg[P8_SCREEN_WORDS] __attribute__((aligned(4)));
static int play_bg_valid, play_bg_lvl, play_prev_valid;
static p8fix play_bg_cam, play_prev_cam;
static uint32_t play_bg_epoch;

static void draw_static_bg(void)
{
    if (!title_bg_valid || title_bg_lvl != game_lvl || title_bg_time != time_fx
        || title_bg_cam != cam_x) {
        draw_sky();
        draw_clouds();
        memcpy(title_bg, p8_screen, sizeof(title_bg));
        title_bg_valid = 1;
        title_bg_lvl = game_lvl;
        title_bg_time = time_fx;
        title_bg_cam = cam_x;
    } else {
        memcpy(p8_screen, title_bg, sizeof(title_bg));
    }
}

void draw_title(void)
{
    p8fix bob, wf_t;
    int wf;

    draw_static_bg();

    if ((title_t & 0xFFFF) > 0x4000) {          /* title_t % 1 > 0.25 */
        p8_print("press button to start", P8_F(23), P8_F(103), 0);
        p8_print("press button to start", P8_F(22), P8_F(102), 7);
    }

    if (hs_show) {                              /* line 1453: high-score table */
        int i, n;
        char s[24];
        char *d;
        outp("^w^tv16 high scores", P8_F(20), P8_F(17), 10);
        n = 1 + p8_flr(fmul_(title_t, P8_F(3)));
        if (n > 5) n = 5;
        for (i = 1; i <= n; i++) {
            int hi, lo, a, b, c, x;
            hs_get(i, &hi, &lo, &a, &b, &c);
            d = sb_int(s, i);
            d = sb_str(d, " ");
            if (hi > 0 || lo > 0) {
                char sc[16];
                *d++ = (char)(96 + a);
                *d++ = (char)(96 + b);
                *d++ = (char)(96 + c);
                *d++ = ' ';
                *d = 0;
                fmt_score(sc, hi, lo);
                sb_str(d, sc);
            } else {
                sb_str(d, "--- 0");
            }
            x = 64 - (int)strlen(s) * 2;
            p8_print(s, p8_int(x + 1), p8_int(42 + i * 11), 0);
            p8_print(s, p8_int(x), p8_int(41 + i * 11), i == 1 ? 10 : 7);
        }
        return;
    }

    bob = fmul_(p8_sin(fmul_(title_t, P8_F(0.4))), P8_F(2));
    wf_t = fmul_(title_t, P8_F(8));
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
            y = P8_F(10) + fmul_(p8_sin(fmul_(title_t, P8_F(0.35))
                                        + fmul_(p8_int(i), P8_F(0.06))), P8_F(2));
            outp(g, p8_int(28 + i * 8), y, 10);
        }
    }
}

/* ------------------------------------------------- play field (1126-1315) --- */

static void draw_flowers(void)        /* line 1126 */
{
    int fi;
    for (fi = 0; fi < nflowers; fi++) {
        Flower *f = &flowers[fi];
        int deny = f->deny;
        if (deny > 0) f->deny = (int16_t)(deny - 1);
        if (f->state != FLOWER_FRESH || deny > 0) {
            p8fix x = wx(p8_int(f->tx * 8));
            if (x < P8_F(128)) {
                p8fix y = p8_int(f->ty * 8);
                if (deny > 0 && deny % 6 < 3)
                    p8_rect(x, y, x + P8_F(7), y + P8_F(7), 7);
                if (f->state == FLOWER_READY) {
                    p8_circfill(x + P8_F(3), y + P8_F(3), P8_F(2), 9);
                    p8_pset(x + P8_F(3), y + P8_F(2), 10);
                    p8_line(x + P8_F(3), y + P8_F(7), x + P8_F(3), y + P8_F(9), 9);
                    p8_pset(x + P8_F(3), y + P8_F(10), 9);
                } else if (f->state != FLOWER_FRESH) {
                    int lim = f->filled < 16 ? f->filled : 16;
                    int i;
                    for (i = 1; i <= lim; i++)
                        p8_pset(x + P8_F(fill_px[(i - 1) % 4]),
                                y + P8_F(5 - (i - 1) / 4), 9);
                }
            }
        }
    }
}

static void draw_hive_life(void)      /* line 1034 */
{
    p8fix bx;
    int i;
    if (hive_haul > 0) hive_haul -= 1;
    bx = wx(P8_F(-8));
    if (bx < P8_F(140)) {
        for (i = 0; i <= 3; i++) {
            p8fix t = fmod_floor_(fmul_(time_fx, P8_F(0.10))
                                  + fmul_(p8_int(i), P8_F(0.25)), P8_ONE);
            p8fix yy = P8_F(114) - fmul_(t, P8_F(88));
            p8_pset(bx + P8_F(4) + fmul_(p8_sin(fmul_(t, P8_F(2)) + p8_int(i)), P8_F(3)), yy, 10);
            p8_pset(bx + P8_F(12) + fmul_(p8_sin(fmul_(t, P8_F(2)) + p8_int(i) + P8_F(0.5)), P8_F(3)), yy, 10);
        }
        if (hive_haul > 0) {
            for (i = 0; i <= 5; i++) {
                p8fix t = fmod_floor_(fmul_(time_fx, P8_F(0.45))
                                      + fmul_(p8_int(i), P8_F(0.17)), P8_ONE);
                p8fix hx = bx + P8_F(8) + fmul_(p8_sin(fmul_(t, P8_F(3)) + p8_int(i)), P8_F(5));
                p8fix hy = P8_F(112) - fmul_(t, P8_F(86));
                p8_pset(hx, hy, 10);
                p8_pset(hx, hy + P8_F(2), 9);
            }
        }
    }
}

static void draw_exit(void)           /* line 1054 */
{
    p8fix x = wx(p8_int(exit_tx * 8));
    if (x < P8_F(152)) {
        p8fix y = p8_int(EXIT_TY * 8);
        int body = exit_open ? 9 : 5;
        int cell = exit_open ? 10 : 6;
        p8fix ex = x + P8_F(4), ey = y + P8_F(16);
        int mouth = exit_open ? 4 : 0;

        p8_rectfill(x + P8_F(5), y, x + P8_F(10), y + P8_F(1), body);
        p8_rectfill(x + P8_F(3), y + P8_F(2), x + P8_F(12), y + P8_F(7), body);
        p8_rectfill(x, y + P8_F(8), x + P8_F(15), y + P8_F(23), body);
        if (cell != 10) p8_pal(10, cell);
        p8_spr(30, x + P8_F(4), y, 1, 1, 0, 0);
        p8_spr(6, x, y + P8_F(8), 1, 1, 0, 0);
        p8_spr(6, x + P8_F(8), y + P8_F(8), 1, 1, 0, 0);
        p8_spr(6, x, y + P8_F(16), 1, 1, 0, 0);
        p8_spr(6, x + P8_F(8), y + P8_F(16), 1, 1, 0, 0);
        p8_pal_reset();
        p8_rectfill(ex, ey + P8_F(2), ex + P8_F(7), ey + P8_F(7), mouth);
        p8_circfill(ex + P8_F(3), ey + P8_F(3), P8_F(3), mouth);
        if (exit_open) {
            int g = 9 + (p8_flr(fmul_(time_fx, P8_F(3))) % 2);
            int i;
            p8_circfill(ex + P8_F(3), ey + P8_F(4), P8_F(2), g);
            p8_rectfill(ex + P8_F(2), ey + P8_F(5), ex + P8_F(5), ey + P8_F(7), g);
            for (i = 0; i <= 2; i++) {
                p8fix t = fmod_floor_(fmul_(time_fx, P8_F(0.4))
                                      + fmul_(p8_int(i), P8_F(0.34)), P8_ONE);
                p8_pset(ex + P8_F(3) + fmul_(p8_sin(t), P8_F(6)),
                        ey - P8_F(10) + fmul_(t, P8_F(12)), 10);
            }
        }
    }
}

/* ------------------------------------------------- v3: critter drawing ---- */

static void draw_butterflies(void)    /* line 541 */
{
    int i;
    p8_pal(12, wing_col);
    for (i = 0; i < ncocoons; i++) {
        Cocoon *c = &cocoons[i];
        p8fix x = fmod_floor_(c->x - cam_x + P8_F(8), MAP_W) - P8_F(8);
        if (c->open) {
            int fr = 33 + (p8_flr(fmul_(time_fx, P8_F(8))) % 2);
            p8_spr(fr, x - P8_F(4), c->y - P8_F(4), 1, 1, 0, 0);
        } else {
            p8_line(x, c->y - P8_F(10), x, c->y - P8_F(5), 6);
            p8_spr(32, x - P8_F(4), c->y - P8_F(4), 1, 1, 0, 0);
        }
    }
    p8_pal_reset();
}

static void draw_frogs(void)          /* line 425 */
{
    int i;
    for (i = 0; i < nfrogs; i++) {
        Frog *g = &frogs[i];
        p8fix fx = fmod_floor_(g->x - cam_x + P8_F(16), MAP_W) - P8_F(16);
        if (g->st == 2 && g->l > 0) {
            p8fix tx = fx + P8_F(8) + fmul_(g->ux, g->l);
            p8fix ty = P8_F(113) + fmul_(g->uy, g->l);
            p8_line(fx + P8_F(8), P8_F(113), tx, ty, 8);
            p8_line_chain(fx + P8_F(8), P8_F(114), 2);  /* line(fx+8, 114, 2) */
            p8_circfill(tx, ty, P8_F(2), 8);
        }
        {
            int n = g->st > 0 ? 86
                    : (fmod_floor_(time_fx, P8_F(4)) < P8_F(0.15) ? 84 : 82);
            p8_spr(n, fx, P8_F(104), 2, 2, 0, 0);
        }
    }
}

static void draw_hummingbird(void)    /* line 647 */
{
    p8fix x;
    int n;
    if (!hum_on) return;
    x = fmod_floor_(hum.x - cam_x + P8_F(16), MAP_W) - P8_F(16);
    n = 48 + (p8_flr(fmul_(time_fx, P8_F(30))) % 2) * 2;
    p8_spr(n, x - P8_F(8), hum.y - P8_F(8), 2, 2, hum.fr, 0);
}

static int rainbow_color(int i)       /* line 1211 */
{
    return 8 + i % 7;
}

void draw_play(void)                  /* _draw play part, line 1214 */
{
    char buf[24], ptxt[16], sc[16];
    char *d;
    int i;

    /* Play background cache (v6): sky base + clouds + map tiles only depend
     * on (game_lvl, cam_x, map epoch); while the camera holds still (hover,
     * collect, idle) the cached 8 KB background is memcpy'd back instead of
     * being redrawn. The cache is (re)built only on stationary ticks, so
     * flying ticks pay nothing extra. The animated sky bits (stars, landmark)
     * are always drawn on top. */
    if (play_bg_valid && play_bg_lvl == game_lvl && play_bg_cam == cam_x
        && play_bg_epoch == p8_map_epoch) {
        memcpy(p8_screen, play_bg, sizeof(play_bg));
        draw_sky_fx();
    } else {
        draw_sky_base();
        draw_clouds();
        p8_draw_map(0, 0, -cam_x, 0, 128, 16);
        p8_draw_map(0, 0, -cam_x + MAP_W, 0, 128, 16);
        /* Cache only the time-independent background (no stars/landmark):
         * those are drawn after the cache store/copy on every tick. */
        if (play_prev_valid && play_prev_cam == cam_x) {
            memcpy(play_bg, p8_screen, sizeof(play_bg));
            play_bg_valid = 1;
            play_bg_lvl = game_lvl;
            play_bg_cam = cam_x;
            play_bg_epoch = p8_map_epoch;
        } else {
            play_bg_valid = 0;
        }
        draw_sky_fx();
    }
    play_prev_valid = 1;
    play_prev_cam = cam_x;
    draw_flowers();
    draw_hive_life();
    draw_exit();

    if (card > 0) pc(lv_name[game_lvl - 1], 44, 7);

    draw_butterflies();
    draw_frogs();
    draw_hummingbird();

    /* followers (line 1231) */
    for (i = 0; i < nfollowers; i++) {
        Follower *f = &followers[i];
        if (f->dead) continue;
        p8_pal(10, f->col >= 0 ? (p8_gff[(uint8_t)f->col] >> 4) : 7);
        p8_spr(4, spr3_x(f->x - cam_x), f->y, 1, 1, 0, 0);
        p8_pal_reset();
    }

    /* enemies (line 1236) */
    for (i = 0; i < nenemies; i++) {
        Enemy *e = &enemies[i];
        int fr = 28 + (p8_flr(fmul_(time_fx, P8_F(8)) + fmul_(e->phase, P8_F(7))) % 2);
        p8_spr(fr, spr3_x(e->x - cam_x), e->y, 1, 1, e->dx < 0, 0);
    }

    /* bee body + wings (lines 1241-1244) */
    {
        int bee_sprite = (p.facing_left ? 21 : 20)
                         + (is_grounded() ? (p.dx != 0 ? run_frame * 2 : 0) : 4);
        int wing_sprite = (p.facing_left ? 18 : 16) + wing_frame;
        p8_spr(bee_sprite, spr3_x(p.x - cam_x), p.y, 1, 1, 0, 0);
        p8_spr(wing_sprite, spr3_x(p.x - cam_x), p.y - P8_F(6), 1, 1, 0, 0);
    }

    /* carried nectar (line 1245) */
    if (p.nectar) {
        int grounded = is_grounded();
        p8fix nx, ny;
        if (grounded) {
            nx = p.x + (p.facing_left ? P8_F(7) : P8_F(-3));
            ny = p.y + P8_F(3);
        } else {
            nx = p.x + P8_F(2) - p.dx;
            ny = p.y + P8_F(8) + p8_sin(fmul_(time_fx, P8_F(1.5)));
        }
        {
            p8fix x = wx(nx);
            if (x < P8_F(136)) {
                if (!grounded)
                    p8_line(x + P8_F(2), p.y + P8_F(6), x + P8_F(2), ny + P8_F(1), 9);
                p8_circfill(x + P8_F(2), ny + P8_F(2), P8_F(2), 9);
                p8_pset(x + P8_F(2), ny + P8_F(1), 10);
            }
        }
    }

    /* HUD (lines 1264-1271) */
    fmt_score(sc, score_hi, score);
    d = sb_str(buf, "score: ");
    sb_str(d, sc);
    p8_print(buf, P8_F(2), P8_F(2), 7);
    d = sb_str(buf, "time: ");
    sb_int(d, p8_flr(time_fx));
    p8_print(buf, P8_F(2), P8_F(10), medal_col(time_fx));
    {
        int prog = banked + nectars_done * NECTAR_CREDIT;
        d = sb_int(ptxt, prog);
        d = sb_str(d, "/");
        sb_int(d, QUOTA);
        p8_print(ptxt, P8_F(2), P8_F(18), exit_open ? 11 : 10);
        for (i = 1; i <= nectars_done; i++)
            p8_circfill(p8_int(2 + (int)strlen(ptxt) * 4 + 2 + (i - 1) * 4),
                        P8_F(20), P8_F(1), 9);
    }

    if (spawn_flash > 0) {            /* line 1272 */
        spawn_flash -= 1;
        if (spawn_flash % 8 < 5) p8_print("swarm incoming", P8_F(36), P8_F(40), 8);
    }

    if (exit_open) {                  /* line 1276 */
        if (exit_flash > 0) {
            exit_flash -= 1;
            if (exit_flash % 8 < 5) p8_print("exit open!", P8_F(44), P8_F(30), 11);
        }
        {
            p8fix dx = fmod_floor_(p8_int(exit_tx * 8) - p.x + P8_F(511), MAP_W) - P8_F(511);
            if (p8_abs(dx) > P8_F(64)) {
                int dir = dx > 0 ? 1 : -1;
                int basex = dx > 0 ? 124 : 3;
                for (i = 0; i < 4; i++)
                    p8_line(p8_int(basex - dir * i), p8_int(62 - i),
                            p8_int(basex - dir * i), p8_int(62 + i), 11);
            }
        }
    }

    if (pay_pop.t > 0) {              /* line 1290 */
        int col;
        pay_pop.t -= 1;
        pay_pop.y -= P8_F(0.3);
        if (!pay_pop.s[0]) {
            d = sb_str(buf, "+");
            sb_int(d, pay_pop.v);
        }
        col = pay_pop.c ? pay_pop.c : (pay_pop.v >= 1000 ? 10 : 7);
        p8_print(pay_pop.s[0] ? pay_pop.s : buf,
                 fmod_floor_(pay_pop.x - cam_x, MAP_W) - P8_F(6), pay_pop.y, col);
    }

    if (game_over) {                  /* line 1296 */
        d = sb_str(buf, "score ");
        fmt_score(sc, score_hi, score);
        sb_str(d, sc);
        p8_rectfill(P8_F(24), P8_F(48), P8_F(104), P8_F(80), 0);
        p8_rect(P8_F(24), P8_F(48), P8_F(104), P8_F(80), 8);
        p8_print("whoops!", P8_F(47), P8_F(55), 8);
        p8_print(buf, P8_F(45), P8_F(64), 7);
        p8_print("z/x to go on", P8_F(36), P8_F(72), 6);
    } else if (level_complete) {      /* line 1302 */
        static const char msg[] = "level complete!";
        int len = (int)strlen(msg);
        int y = 70, n, shown;
        ResultLine lines[MAX_RESULTS];
        for (i = 1; i <= len; i++) {
            char ch[2];
            ch[0] = msg[i - 1];
            ch[1] = 0;
            p8_print(ch, p8_int(40 + (i - 1) * 4), P8_F(60),
                     rainbow_color(flash_timer + i));
        }
        n = result_lines_build(lines);
        shown = tally_shown < n ? tally_shown : n;
        for (i = 0; i < shown; i++) {
            p8_print(lines[i].text, p8_int(lines[i].x), p8_int(y), lines[i].col);
            y += 8;
        }
    }

    if (atr_active && atr_c > 0) draw_bd();     /* line 1314 */
}

/* ---------------------------------------------- v4: attract / entry / day --- */

void draw_bd(void)                    /* line 1417 */
{
    draw_sky();
    draw_clouds();
    p8_rectfill(P8_F(0), P8_F(34), P8_F(63), P8_F(50), 0);
    p8_sspr((atr_c / 4) % 2 * 8, 8, 8, 8, P8_F(22), P8_F(-3), P8_F(20), P8_F(20), 0, 0);
    p8_sspr(32, 8, 8, 8, P8_F(22), P8_F(12), P8_F(20), P8_F(20), 0, 0);
    p8_print("^w^tbee day", P8_F(4), P8_F(38), 10);
}

void draw_entry(void)                 /* line 1506 */
{
    Entry *e = &entry;
    char buf[24];
    char sc[16];
    char *d;
    int i;

    draw_static_bg();
    p8_rectfill(P8_F(14), P8_F(28), P8_F(113), P8_F(97), 0);
    p8_rect(P8_F(14), P8_F(28), P8_F(113), P8_F(97), 10);
    pc(e->rank == 1 ? "new top score!" : "you made the board!", 34, 10);
    d = sb_str(buf, "score ");
    fmt_score(sc, e->hi, e->lo);
    sb_str(d, sc);
    pc(buf, 44, 7);
    d = sb_str(buf, "rank ");
    sb_int(d, e->rank);
    p8_print(buf, P8_F(52), P8_F(52), 6);
    for (i = 0; i < 3; i++) {
        char g[6];
        int x = 46 + i * 14;
        int col = (i == e->slot - 1) ? 7 : 6;
        g[0] = '^'; g[1] = 'w'; g[2] = '^'; g[3] = 't';
        g[4] = (char)(96 + e->ch[i]);
        g[5] = 0;
        p8_print(g, p8_int(x), P8_F(62), col);
        if (i == e->slot - 1 && e->t % 16 < 10)
            p8_line(p8_int(x), P8_F(75), p8_int(x + 6), P8_F(75), 10);
    }
    p8_print("arrows pick the letters", P8_F(18), P8_F(84), 5);
    p8_print("z or x confirm", P8_F(36), P8_F(91), 5);
}

void draw_day(void)                   /* line 1171 */
{
    char buf[24];
    char sc[16];
    char *d;
    int t, bx, g, lf, nx, i;

    p8_cls();
    d = sb_str(buf, "day ");
    d = sb_int(d, day);
    sb_str(d, " complete");
    pc(buf, 6, 7);
    pc(day_lines[(day < 7 ? day : 7) - 1], 16, 6);
    if (day_t > 250) {
        d = sb_int(buf, day_nectars);
        d = sb_str(d, "/");
        d = sb_int(d, day_max);
        sb_str(d, " nectar");
        pc(buf, 28, 9);
        d = sb_str(buf, "x1.");
        d = sb_int(d, day_mul);
        d = sb_str(d, " ");
        sb_str(d, day_name);
        pc(buf, 38, 10);
        if (day_k > 0) {
            d = sb_str(buf, "+");
            d = sb_int(d, day_k);
            sb_str(d, "000");
            pc(buf, 46, 10);
        }
        d = sb_str(buf, "score ");
        fmt_score(sc, score_hi, score);
        sb_str(d, sc);
        pc(buf, 56, 7);
        if (day_t % 30 < 20) pc("press button", 121, 6);
    }
    t = day_t - 40;
    bx = (t < 40 ? t : 40) - p8_mid(0, t - 158, 40);
    g = p8_mid(0, (t - 40) / 19, 4);
    lf = t >= 158;
    nx = bx + 51 - p8_mid(0, (t - 142) * 3, 48);
    p8_rectfill(p8_int(0), p8_int(112), p8_int(127), p8_int(119), 4);
    for (i = 0; i <= 4; i++) p8_spr(6, p8_int(0), p8_int(80 + i * 8), 1, 1, 0, 0);
    p8_spr(12, p8_int(88), p8_int(104), 1, 1, 0, 0);
    p8_spr(8, p8_int(88), p8_int(80), 1, 1, 0, 0);
    p8_spr(9, p8_int(80), p8_int(88), 1, 1, 0, 0);
    p8_spr(10, p8_int(96), p8_int(88), 1, 1, 0, 0);
    p8_spr(7, p8_int(88), p8_int(96), 1, 1, 0, 0);
    p8_spr(37, p8_int(88), p8_int(88), 1, 1, 0, 0);
    p8_rectfill(p8_int(89), p8_int(95 - (10 - 4 + g) * 6 / 10), p8_int(94), p8_int(94), 9);
    for (i = 2; i <= 4 - g; i++) p8_spr(4, p8_int(bx - i * 8), p8_int(93), 1, 1, 0, 0);
    p8_spr(lf ? 25 : 24, p8_int(bx), p8_int(88), 1, 1, 0, 0);
    p8_spr((lf ? 18 : 16) + (day_t / 3) % 2, p8_int(bx), p8_int(82), 1, 1, 0, 0);
    if (g < 4) {
        int u = (t - 40 > 0 ? t - 40 : 0) % 19;
        p8_spr(4, p8_int(bx - 8 + u * 3), p8_int(93 - u * u / 70), 1, 1, 0, 0);
    }
    if (t >= 118 && t < 142) {
        p8_circfill(p8_int(91), p8_int(91), p8_int(p8_mid(0, (t - 118) / 4, 3)), 9);
        if (t < 134) p8_circ(p8_int(91), p8_int(91), p8_int((t - 118) / 2), 10);
    }
    if (t >= 124 && t < 202) {
        p8_line(p8_int(nx), p8_int(94), p8_int(nx), p8_int(97), 9);
        p8_circfill(p8_int(nx), p8_int(98), p8_int(2), 9);
        p8_pset(p8_int(nx), p8_int(97), 10);
    }
    if (t >= 202) {
        d = sb_str(buf, "+");
        sb_int(d, 10000);              /* nectar_value */
        p8_print(buf, p8_int(6), p8_int(70), 10);
    }
}
