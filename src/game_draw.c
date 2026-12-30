/* game_draw.c - BEE DAY (PC-FX port) drawing: title screen, sky system and
 * the play field (map, flowers, hive, exit, bee, followers, HUD, overlays).
 *
 * Literal port of the matching Lua functions; "line N" comments point at
 * assets/source/bee.day.v16.p8.
 */
#include "game_internal.h"
#include "p8_assets.h"
#include "hires.h"
#include "hires_font.h"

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

/* ------------------------------------------- v7: hi-res screens (256x240) --- */
/* The title, name-entry and day-summary screens are drawn natively at
 * 256x240 in hires_screen[] (hires.c): 16-colour PICO-8 palette, dithered
 * gradients, shaded hills/clouds, bold chunky 5x7 lettering. The play field
 * keeps the 128x128 p8_screen[] path (scaled 2x by the BG0 affine unit). */

static void hi_mid(const char *s, int y, int c, int scale)
{
    hi_text(s, (HIRES_W - hi_text_w(s, scale)) / 2, y, c, scale);
}

static void hi_mid_o(const char *s, int y, int c, int oc, int scale)
{
    hi_text_o(s, (HIRES_W - hi_text_w(s, scale)) / 2, y, c, oc, scale);
}

/* Per-level hi-res sky: solid top, ordered-dither blends between the band
 * colours, solid horizon. Colour 0 (night) is the black backdrop. */
static void hi_sky(int lvl)
{
    switch (lvl) {
    case 1:                                     /* dawn: pink -> peach */
        hi_fill(0, 0, 255, 111, 14);
        hi_band(112, 135, 15, 14, 4);
        hi_band(136, 159, 15, 14, 8);
        hi_band(160, 183, 15, 14, 12);
        hi_fill(0, 184, 255, 239, 15);
        break;
    case 2:                                     /* noon: blue -> light grey */
        hi_fill(0, 0, 255, 95, 12);
        hi_band(96, 119, 6, 12, 4);
        hi_band(120, 143, 6, 12, 8);
        hi_band(144, 167, 6, 12, 12);
        hi_fill(0, 168, 255, 239, 6);
        break;
    case 3:                                     /* dusk: navy -> plum -> lavender -> pink */
        hi_fill(0, 0, 255, 39, 1);
        hi_band(40, 63, 2, 1, 6);
        hi_fill(0, 64, 255, 79, 2);
        hi_band(80, 103, 13, 2, 5);
        hi_band(104, 127, 13, 2, 11);
        hi_fill(0, 128, 255, 199, 13);
        hi_band(200, 223, 14, 13, 8);
        hi_fill(0, 224, 255, 239, 14);
        break;
    default:                                    /* night: black -> navy */
        hi_fill(0, 0, 255, 79, 0);
        hi_band(80, 103, 1, 0, 5);
        hi_band(104, 127, 1, 0, 11);
        hi_fill(0, 128, 255, 199, 1);
        hi_band(200, 223, 2, 1, 6);
        hi_fill(0, 224, 255, 239, 2);
        break;
    }
}

static void hi_stars(void)              /* night sky: chunky stars + dust */
{
    int i;
    for (i = 0; i <= 26; i++) {
        int x = ((i * 73) % 127) * 2;
        int y = ((i * i * 11) % 78 + 2) * 2;
        int col = (i % 5 == 0) ? 7 : (i % 3 == 0 ? 6 : 5);
        hi_fill(x, y, x + 1, y + 1, col);
    }
    for (i = 0; i < 28; i++) {
        int x = ((i * 53 + 17) % 124) * 2 + 1;
        int y = ((i * i * 7 + 29) % 80 + 1) * 2;
        hi_px(x, y, 5);
    }
}

static void hi_clouds(int lvl)
{
    static const uint8_t shade[4] = { 14, 6, 2, 2 };
    int i, sh = shade[lvl - 1];
    for (i = 0; i < 12; i++) {
        p8fix sx = fmod_floor_(cloud_x[i] - fmul_(cam_x, P8_F(0.3)), MAP_W);
        if (sx > P8_F(268)) sx -= MAP_W;
        if (sx > P8_F(-18) && sx < P8_F(276)) {
            int x = p8_flr(sx) * 2, y = p8_flr(cloud_y[i]) * 2;
            int r = p8_flr(cloud_r[i]) * 2;
            /* soft shadow underneath, then the lit cloud body */
            hi_circ(x + 4, y + 5, r, sh);
            hi_circ(x + r + 4, y + 7, r * 3 / 4, sh);
            hi_circ(x - r + 4, y + 7, r * 3 / 5, sh);
            hi_circ(x, y, r, (int)cloud_col);
            hi_circ(x + r, y + 2, r * 3 / 4, (int)cloud_col);
            hi_circ(x - r, y + 2, r * 3 / 5, (int)cloud_col);
            hi_circ(x - r / 3, y - r / 3, r / 3, 7);      /* top highlight */
        }
    }
}

static void hi_hills(int lvl)
{
    static const uint8_t rim[4] = { 13, 7, 9, 13 };
    p8fix off = fmod_floor_(fmul_(cam_x, P8_F(0.125)), P8_F(128));
    int rc = rim[lvl - 1];
    int i, k;
    for (i = 0; i < 6; i++) {
        p8fix base = hill_x[i] - off;
        for (k = -1; k <= 1; k++) {
            p8fix sx = base + k * P8_F(128);
            if (sx > P8_F(-64) && sx < P8_F(192)) {
                int cx = p8_flr(sx) * 2;
                int r = p8_flr(hill_r[i]) * 2;
                hi_circ(cx, 300, r, rc);                /* top rim crescent */
                hi_circ(cx, 305, r - 5, (int)hill_col); /* shaded body */
            }
        }
    }
}

static void hi_ground(void)
{
    int i;
    hi_fill(0, 224, 255, 239, 4);
    hi_fill(0, 224, 255, 225, 11);
    hi_band(226, 227, 11, 4, 8);
    hi_band(230, 231, 2, 4, 4);
    hi_band(235, 236, 2, 4, 8);
    for (i = 0; i < 22; i++) {                  /* grass blades */
        int x = (i * 37 + 5) % 250;
        int h = 2 + (i % 3);
        hi_fill(x, 224 - h, x + 1, 223, 11);
    }
}

static void hi_scene(int lvl)
{
    hi_sky(lvl);
    if (lvl == 4) hi_stars();
    hi_clouds(lvl);
    hi_hills(lvl);
    hi_ground();
}

/* Fast word copy for full-width hi-res rows (u32 at a time; both buffers are
 * 4-byte aligned and row widths are even). */
static void hi_copy_words(uint16_t *dst, const uint16_t *src, int words)
{
    const uint32_t *s = (const uint32_t *)src;
    uint32_t *d = (uint32_t *)dst;
    int i, n = words >> 1;
    for (i = 0; i < n; i++) d[i] = s[i];
}

/* Static hi-res scene cache: sky, stars, clouds, shaded hills and ground
 * depend only on (game_lvl, cam_x), which are constant on the title / entry
 * screens. Rendered once; individual animated bands are restored from it by
 * copying back just those rows. The "press button to start" prompt strip
 * (rows 190..220) is pre-rendered over the scene here too, so the blink only
 * costs a strip copy. */
static uint16_t hi_scene_buf[HIRES_WORDS] __attribute__((aligned(4)));
static int hi_scene_valid, hi_scene_lvl;
static p8fix hi_scene_cam;
#define HPROMPT_Y0 206
#define HPROMPT_ROWS 27
static uint16_t hi_prompt_buf[HPROMPT_ROWS * HIRES_WORDS_PER_ROW] __attribute__((aligned(4)));

/* Per-screen draw memos (incremental redraw; reset by hi_screens_reset when
 * the game mode changes, or when the scene cache is rebuilt). */
static int title_valid, title_lvl, title_logo_y, title_mac_by, title_mac_wf, title_prompt;
static p8fix title_cam;
static uint32_t hi_mac_valid;
static int hs_valid, hs_n, hs_lvl, hs_prompt;
static p8fix hs_cam;
static int entry_valid, entry_lvl, entry_slot, entry_c0, entry_c1, entry_c2, entry_blink;
static p8fix entry_cam;
static int day_valid, day_stats, day_prompt;
static uint16_t hi_day_bg[HIRES_WORDS] __attribute__((aligned(4)));
static int hi_day_bg_valid;

void hi_screens_reset(void)
{
    title_valid = 0;
    hs_valid = 0;
    entry_valid = 0;
    day_valid = 0;
}

/* Copy whole rows [y0..y1] from the scene cache back onto the canvas and mark
 * them dirty. */
static void hi_scene_restore(int y0, int y1)
{
    hi_copy_words(&hires_screen[y0 * HIRES_WORDS_PER_ROW],
                  &hi_scene_buf[y0 * HIRES_WORDS_PER_ROW],
                  (y1 - y0 + 1) * HIRES_WORDS_PER_ROW);
    hi_mark(y0, y1);
}

static void hi_scene_use(void)
{
    if (!hi_scene_valid || hi_scene_lvl != game_lvl || hi_scene_cam != cam_x) {
        int r;
        hi_scene(game_lvl);
        hi_copy_words(hi_scene_buf, hires_screen, HIRES_WORDS);
        hi_mid_o("press button to start", 208, 7, 0, 2);
        for (r = 0; r < HPROMPT_ROWS; r++)
            hi_copy_words(&hi_prompt_buf[r * HIRES_WORDS_PER_ROW],
                          &hires_screen[(HPROMPT_Y0 + r) * HIRES_WORDS_PER_ROW],
                          HIRES_WORDS_PER_ROW);
        hi_scene_valid = 1;
        hi_scene_lvl = game_lvl;
        hi_scene_cam = cam_x;
        title_valid = 0;
        hs_valid = 0;
        entry_valid = 0;
        hi_mac_valid = 0;
    }
    hi_copy_words(hires_screen, hi_scene_buf, HIRES_WORDS);
}

/* Show/hide the pre-rendered prompt strip (the hidden state restores the
 * scene rows under it from the scene cache). Marks the strip rows dirty. */
static void hi_prompt_set(int on)
{
    int r;
    const uint16_t *src = on ? hi_prompt_buf
                             : &hi_scene_buf[HPROMPT_Y0 * HIRES_WORDS_PER_ROW];
    for (r = 0; r < HPROMPT_ROWS; r++)
        hi_copy_words(&hires_screen[(HPROMPT_Y0 + r) * HIRES_WORDS_PER_ROW],
                      &src[r * HIRES_WORDS_PER_ROW], HIRES_WORDS_PER_ROW);
    hi_mark(HPROMPT_Y0, HPROMPT_Y0 + HPROMPT_ROWS - 1);
}

/* One 4x-scale glyph drawn with hi_blk4 (word-exact 4x4 blocks), single
 * colour (v7.1: the logo uses a flat yellow fill, no row gradient). */
static void hi_glyph4(unsigned char ch, int x, int y, int c)
{
    static const uint8_t bitcol[5] = { 16, 8, 4, 2, 1 };
    const uint8_t *gp;
    int gy, gx;
    if (ch < HI_FONT_FIRST || ch > HI_FONT_LAST) return;
    gp = hi_font[ch - HI_FONT_FIRST];
    for (gy = 0; gy < HI_FONT_ROWS; gy++) {
        unsigned bits = gp[gy];
        if (!bits) continue;
        for (gx = 0; gx < 5; gx++)
            if (bits & bitcol[gx]) hi_blk4(x + gx * 4, y + gy * 4, c);
    }
}

#define HLOGO_Y0 18
#define HLOGO_Y1 64
#define HMAC_Y0  84
#define HMAC_Y1  199

static int hi_logo_y(void)
{
    return 24 + p8_flr(fmul_(p8_sin(fmul_(title_t, P8_F(0.35))), P8_F(3)));
}

/* Bold chunky "BEE DAY" logo: flat yellow (10) face, 2 px black outline and
 * a plum drop shadow, with the cart's gentle sine bob. Each letter is drawn
 * at scale 4 (20x28 ink, 24 px advance); x is a multiple of 4 so hi_blk4's
 * aligned / offset-2 word stores cover the face, shadow (+4,+5) and outline
 * (+-2) without clipping. */
static void hi_logo_draw(int y)
{
    static const char title[] = "bee day";
    static const int8_t o8x[8] = { -2, 2, 0, 0, -2, 2, -2, 2 };
    static const int8_t o8y[8] = { 0, 0, -2, 2, -2, -2, 2, 2 };
    int i, k;
    for (i = 0; i < 7; i++) {
        int x = 48 + i * 24;
        unsigned char ch = (unsigned char)title[i];
        if (ch == ' ') continue;
        hi_glyph4(ch, x + 4, y + 5, 2);             /* plum drop shadow */
        for (k = 0; k < 8; k++)                     /* 2 px black ring */
            hi_glyph4(ch, x + o8x[k], y + o8y[k], 0);
        hi_glyph4(ch, x, y, 10);                    /* flat yellow face */
    }
}

/* Winged bee mascot: cart sprites 20 (body) and 16/17 (wings) at 6x with a
 * black outline so it reads as chunky pixel art like the logo. */
static int hi_mascot_by(void)
{
    return 116 + p8_flr(fmul_(p8_sin(fmul_(title_t, P8_F(0.4))), P8_F(3)));
}

/* Mascot band cache: 7 bob positions (by 117..123) x 2 wing frames = 14
 * states (by 113..119). v7.1: sprites at 10x (80 px body, 50 px wing ink),
 * drawn at x = 88, rows 84..199; the strip spans x 80..175 (24 words, word
 * index 20 even so u32-aligned) to include the 1 px outline that spills past
 * the 80 px cell, 116 rows; rendered over the clean scene the first time it
 * is needed, later changes copy the strip into the canvas. */
#define HMAC_X0   80
#define HMAC_XW   24
#define HMAC_WORD (HMAC_X0 / 4)
#define HMAC_H    (HMAC_Y1 - HMAC_Y0 + 1)
static uint16_t hi_mac_bands[14][HMAC_H * HMAC_XW] __attribute__((aligned(4)));

static void hi_mascot_build(int st)
{
    int by = 113 + st / 2;
    int wf = st & 1;
    int r;
    for (r = 0; r < HMAC_H; r++)            /* start from the clean scene */
        hi_copy_words(&hires_screen[(HMAC_Y0 + r) * HIRES_WORDS_PER_ROW + HMAC_WORD],
                      &hi_scene_buf[(HMAC_Y0 + r) * HIRES_WORDS_PER_ROW + HMAC_WORD],
                      HMAC_XW);
    hi_spr(16 + wf, 88, by - 76, 10, 0);
    hi_spr(20, 88, by, 10, 0);
    for (r = 0; r < HMAC_H; r++)
        hi_copy_words(&hi_mac_bands[st][r * HMAC_XW],
                      &hires_screen[(HMAC_Y0 + r) * HIRES_WORDS_PER_ROW + HMAC_WORD],
                      HMAC_XW);
    hi_mac_valid |= 1u << st;
}

/* Render all 14 mascot strips once during the title full redraw (the canvas
 * holds the clean scene then), so no animation tick has to pay for a build. */
static void hi_mascot_prebuild(void)
{
    int st;
    for (st = 0; st < 14; st++)
        if (!(hi_mac_valid & (1u << st))) hi_mascot_build(st);
}

static void hi_mascot_set(int by, int wf)
{
    int st = (by - 113) * 2 + wf;
    int r;
    if (st < 0 || st > 13) st = 0;
    if (!(hi_mac_valid & (1u << st))) {
        hi_mascot_build(st);
    } else {
        for (r = 0; r < HMAC_H; r++)
            hi_copy_words(&hires_screen[(HMAC_Y0 + r) * HIRES_WORDS_PER_ROW + HMAC_WORD],
                          &hi_mac_bands[st][r * HMAC_XW], HMAC_XW);
    }
    hi_mark(HMAC_Y0, HMAC_Y1);
}

static void hs_row_text(int i, char *s)
{
    int hi, lo, a, b, c;
    char *d;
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
}

void draw_title(void)
{
    int blink = (title_t & 0xFFFF) > 0x4000;    /* title_t % 1 > 0.25 */

    if (hs_show) {                              /* line 1453: high-score table */
        int n = 1 + p8_flr(fmul_(title_t, P8_F(3)));
        int lvl = game_lvl;
        int i;
        title_valid = 0;
        if (n > 5) n = 5;
        if (!hs_valid || hs_lvl != lvl || hs_cam != cam_x || n < hs_n) {
            hi_scene_use();
            hi_mid_o("v16 high scores", 26, 10, 0, 2);
            hs_n = 0;
            hs_lvl = lvl;
            hs_cam = cam_x;
            hs_prompt = 0;
            hs_valid = 1;
            if (blink) {
                hi_prompt_set(1);
                hs_prompt = 1;
            }
            hi_mark(0, HIRES_H - 1);
        }
        if (n > hs_n) {
            for (i = hs_n + 1; i <= n; i++) {
                char s[24];
                int y = 64 + (i - 1) * 24;
                hs_row_text(i, s);
                hi_mid_o(s, y, i == 1 ? 10 : 7, 0, 2);
                hi_mark(y - 3, y + 18);
            }
            hs_n = n;
        }
        if (blink != hs_prompt) {
            hi_prompt_set(blink);
            hs_prompt = blink;
        }
        return;
    }
    hs_valid = 0;

    {
        int lvl = game_lvl;
        int ly = hi_logo_y();
        int by = hi_mascot_by();
        int wf = p8_flr(fmul_(title_t, P8_F(8))) % 2;
        if (!title_valid || title_lvl != lvl || title_cam != cam_x) {
            hi_scene_use();
            title_lvl = lvl;
            title_cam = cam_x;
            hi_mascot_prebuild();
            hi_mascot_set(by, wf);
            hi_logo_draw(ly);
            title_mac_by = by;
            title_mac_wf = wf;
            title_logo_y = ly;
            title_prompt = 0;
            if (blink) {
                hi_prompt_set(1);
                title_prompt = 1;
            }
            hi_mark(0, HIRES_H - 1);
            title_valid = 1;
            return;
        }
        if (ly != title_logo_y) {
            hi_scene_restore(HLOGO_Y0, HLOGO_Y1);
            hi_logo_draw(ly);
            title_logo_y = ly;
        }
        if (by != title_mac_by || wf != title_mac_wf) {
            hi_mascot_set(by, wf);
            title_mac_by = by;
            title_mac_wf = wf;
        }
        if (blink != title_prompt) {
            hi_prompt_set(blink);
            title_prompt = blink;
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

/* Play background cache (see draw_play). */
static uint16_t play_bg[P8_SCREEN_WORDS] __attribute__((aligned(4)));
static int play_bg_valid, play_bg_lvl, play_prev_valid;
static p8fix play_bg_cam, play_prev_cam;
static uint32_t play_bg_epoch;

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

static void entry_draw_glyphs(Entry *e, int blink)
{
    int i;
    for (i = 0; i < 3; i++) {
        char g[2];
        int x = 94 + i * 24;                    /* 3 glyphs, 20 px ink, 24 advance */
        int col = (i == e->slot - 1) ? 7 : 6;
        g[0] = (char)(96 + e->ch[i]);
        g[1] = 0;
        hi_text(g, x, 114, col, 4);
        if (i == e->slot - 1) {
            if (blink) hi_fill(x - 2, 148, x + 21, 151, 10);
        } else {
            hi_fill(x - 2, 149, x + 21, 150, 1);
        }
    }
}

void draw_entry(void)                 /* line 1506 (v7: hi-res) */
{
    Entry *e = &entry;
    char buf[24];
    char sc[16];
    char *d;
    int i;
    int blink = e->t % 16 < 10;

    /* Whole panel is static; only the name letters, the cursor slot and the
     * blinking underline change, so those are updated in place. */
    if (!entry_valid || entry_lvl != game_lvl || entry_cam != cam_x) {
        hi_scene_use();
        hi_fill(18, 40, 237, 199, 10);          /* chunky yellow frame */
        hi_fill(21, 43, 234, 196, 0);           /* black interior */
        hi_fill(21, 43, 234, 44, 1);            /* inner blue sheen lines */
        hi_fill(21, 195, 234, 196, 1);
        hi_mid(e->rank == 1 ? "new top score!" : "you made the board!", 54, 10, 2);
        d = sb_str(buf, "score ");
        fmt_score(sc, e->hi, e->lo);
        sb_str(d, sc);
        hi_mid(buf, 74, 7, 2);
        d = sb_str(buf, "rank ");
        sb_int(d, e->rank);
        hi_mid(buf, 94, 6, 2);
        entry_draw_glyphs(e, blink);
        hi_mid("arrows pick the letters", 162, 6, 1);
        hi_mid("z or x confirm", 174, 6, 1);
        entry_valid = 1;
        entry_lvl = game_lvl;
        entry_cam = cam_x;
        entry_slot = e->slot;
        entry_c0 = e->ch[0]; entry_c1 = e->ch[1]; entry_c2 = e->ch[2];
        entry_blink = blink;
        hi_mark(0, HIRES_H - 1);
        return;
    }
    if (e->slot != entry_slot || e->ch[0] != entry_c0
        || e->ch[1] != entry_c1 || e->ch[2] != entry_c2) {
        hi_fill(84, 110, 171, 153, 0);          /* clear the letter strip */
        entry_draw_glyphs(e, blink);
        entry_slot = e->slot;
        entry_c0 = e->ch[0]; entry_c1 = e->ch[1]; entry_c2 = e->ch[2];
        entry_blink = blink;
        hi_mark(110, 153);
        return;
    }
    if (blink != entry_blink) {
        for (i = 0; i < 3; i++) {
            if (i == e->slot - 1) {
                int x = 94 + i * 24;
                if (blink) hi_fill(x - 2, 148, x + 21, 151, 10);
                else hi_fill(x - 2, 148, x + 21, 151, 0);
            }
        }
        entry_blink = blink;
        hi_mark(148, 151);
    }
}

void draw_day(void)                   /* line 1171 (v7: hi-res) */
{
    char buf[24];
    char sc[16];
    char *d;
    int t, bx, g, lf, nx, i;
    int blinkprompt = (day_t % 30 < 20);
    int first = 0;

    hs_valid = 0;
    if (!hi_day_bg_valid) {                     /* night backdrop + stars, cached */
        hi_sky(4);
        hi_stars();
        hi_copy_words(hi_day_bg, hires_screen, HIRES_WORDS);
        hi_day_bg_valid = 1;
    }

    if (!day_valid) {
        first = 1;
        day_valid = 1;
        day_stats = 0;
        day_prompt = 0;
        hi_copy_words(hires_screen, hi_day_bg, HIRES_WORDS);
        hi_fill(6, 6, 249, 153, 10);            /* chunky yellow frame */
        hi_fill(9, 9, 246, 150, 0);             /* black interior */
        hi_fill(9, 9, 246, 10, 1);
        hi_fill(9, 149, 246, 150, 1);
        d = sb_str(buf, "day ");
        d = sb_int(d, day);
        sb_str(d, " complete");
        hi_mid(buf, 16, 10, 2);
        {
            const char *line = day_lines[(day < 7 ? day : 7) - 1];
            int s = hi_text_w(line, 2) <= 228 ? 2 : 1;
            hi_mid(line, 38, 7, s);
        }
    }

    /* Stats block appears once day_t passes 250; afterwards only the prompt
     * line blinks. */
    if (day_t > 250) {
        if (!day_stats) {
            if (!first) {
                hi_fill(10, 56, 245, 148, 0);
                hi_mark(56, 148);
            }
            d = sb_int(buf, day_nectars);
            d = sb_str(d, "/");
            d = sb_int(d, day_max);
            sb_str(d, " nectar");
            hi_mid(buf, 58, 9, 2);
            d = sb_str(buf, "x1.");
            d = sb_int(d, day_mul);
            d = sb_str(d, " ");
            sb_str(d, day_name);
            hi_mid(buf, 76, 10, 2);
            if (day_k > 0) {
                d = sb_str(buf, "+");
                d = sb_int(d, day_k);
                sb_str(d, "000");
                hi_mid(buf, 94, 10, 2);
            }
            d = sb_str(buf, "score ");
            fmt_score(sc, score_hi, score);
            sb_str(d, sc);
            hi_mid(buf, 112, 7, 2);
            day_stats = 1;
            day_prompt = 0;
            hi_mark(56, 148);
        }
        if (blinkprompt != day_prompt) {
            if (blinkprompt) hi_mid("press button", 132, 7, 2);
            else hi_fill(10, 131, 245, 148, 0);
            day_prompt = blinkprompt;
            hi_mark(131, 148);
        }
    }

    /* The honey run (same timing as the cart, drawn at 2x) lives in rows
     * 154..239: restore the night backdrop there, then redraw the band. */
    hi_copy_words(&hires_screen[154 * HIRES_WORDS_PER_ROW],
                  &hi_day_bg[154 * HIRES_WORDS_PER_ROW],
                  (HIRES_H - 154) * HIRES_WORDS_PER_ROW);
    hi_mark(154, HIRES_H - 1);

    t = day_t - 40;
    bx = (t < 40 ? t : 40) - p8_mid(0, t - 158, 40);
    g = p8_mid(0, (t - 40) / 19, 4);
    lf = t >= 158;
    nx = bx + 51 - p8_mid(0, (t - 142) * 3, 48);

    hi_fill(0, 224, 255, 239, 4);
    hi_fill(0, 224, 255, 225, 11);
    hi_band(226, 227, 11, 4, 8);
    hi_band(232, 233, 2, 4, 8);

    for (i = 0; i <= 4; i++) hi_spr(6, 0, 160 + i * 16, 2, -1);
    hi_spr(12, 176, 208, 2, -1);
    hi_spr(8, 176, 160, 2, -1);
    hi_spr(9, 160, 176, 2, -1);
    hi_spr(10, 192, 176, 2, -1);
    hi_spr(7, 176, 192, 2, -1);
    hi_spr(37, 176, 176, 2, -1);
    hi_fill(178, (95 - (10 - 4 + g) * 6 / 10) * 2, 189, 188, 9);
    for (i = 2; i <= 4 - g; i++) hi_spr(4, (bx - i * 8) * 2, 186, 2, -1);
    hi_spr(lf ? 25 : 24, bx * 2, 176, 2, -1);
    hi_spr((lf ? 18 : 16) + (day_t / 3) % 2, bx * 2, 164, 2, -1);
    if (g < 4) {
        int u = (t - 40 > 0 ? t - 40 : 0) % 19;
        hi_spr(4, (bx - 8 + u * 3) * 2, (93 - u * u / 70) * 2, 2, -1);
    }
    if (t >= 118 && t < 142) {
        hi_circ(182, 182, p8_mid(0, (t - 118) / 4, 3) * 2, 9);
        if (t < 134) hi_circ_ring(182, 182, ((t - 118) / 2) * 2, 10);
    }
    if (t >= 124 && t < 202) {
        hi_line(nx * 2, 188, nx * 2, 194, 9);
        hi_circ(nx * 2, 196, 4, 9);
        hi_px(nx * 2, 194, 10);
    }
    if (t >= 202) {
        d = sb_str(buf, "+");
        sb_int(d, 10000);              /* nectar_value */
        hi_text_o(buf, 96, 158, 10, 0, 2);
    }
    if (first) hi_mark(0, HIRES_H - 1);
}
