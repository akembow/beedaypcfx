/* game.c - BEE DAY (PC-FX port) v2: title, play loop, pollen economy, HUD.
 *
 * Literal 16.16 fixed-point port of the matching functions in
 * assets/source/bee.day.v16.p8 (by akb). Lua line references are in the
 * comments. Drawing lives in game_draw.c; platform code in main_*.c.
 *
 * v2 scope: map, bee physics/collision, flowers, pollen pickup/followers,
 * hive delivery, exit, results, HUD. Not ported yet: enemies, frogs,
 * butterflies, hummingbird (v3); days/medals screen, high scores, attract
 * mode (v4); audio (v5).
 */
#include "game_internal.h"
#include "p8_attract.h"
#include "p8_sound.h"
#include "hires.h"

#include <string.h>

/* ------------------------------------------------------------ constants --- */

#define MAP_W ((p8fix)1024 << 16)
#define TICK_1_30 ((p8fix)2185)         /* 1/30 s in 16.16: time += 1/30 */

#define GRAVITY         0.06
#define FALL_GRAVITY    0.14
#define MOVE_SPEED      2.0
#define GROUND_BOOST    1.4
#define MAX_FALL        2.5
#define DIVE_GRAVITY    0.08
#define DIVE_MAX        3.4
#define HOP_GRACE_MAX   12
#define JETPACK_POWER   (-0.35)
#define JETPACK_MAX_UP  (-1.5)
#define JUMP_IMPULSE    (-2.0)

#define FOLLOW_STRENGTH 0.25
#define HILL_PAR        0.125
#define HILL_PERIOD     128

#define NECTAR_VALUE      10000
#define NECTAR_DRAG       0.7
#define PAY_BASE          10
#define HUM_SCARE         12
#define ENEMY_CAP         10

#define TALLY_GAP     10
#define ATR_OVER      180      /* game-over auto-abandon delay (cart atr_over) */

#define MEDAL_NONE    5
#define COMPLETION_BONUS 15000
#define EVERY_DROP_BONUS 10000

/* lv_sky (line 69), 23 numbers per level; see PORTING_NOTES.md.
 *   s[1] bg, s[2..15] seven (fillp, colour) pairs, s[16] hill, s[17] cloud,
 *   s[18] landmark sprite base, s[19] exit_tx, s[20] reload src, s[21] hum x,
 *   s[22] wing colour, s[23] landmark stride */
const int32_t lv_sky[4][23] = {
    { 14, -32191, 254, 23130, 254, 32190, 254, 0, 15,
      -32191, 239, 23130, 239, 32190, 239, 1, 15, 0, 97, 8192, 0, 2, 0 },
    { 12, -32736, 252, -32191, 252, 32190, 204, 0, 12,
      -32191, 204, 23130, 204, 32190, 204, 11, 15, 72, 64, 10240, 0, 0, 2 },
    { 1, -32191, 209, 23130, 209, 32190, 209, 0, 13,
      -32191, 237, 23130, 237, 32190, 237, 2, 13, 0, 84, 4096, 740, 15, 0 },
    { 0, -32191, 96, 1056, 96, 32190, 16, 0, 1,
      -32191, 33, 23130, 33, 32190, 33, 0, 1, 80, 108, 6144, 0, 12, 0 },
};
const int sky_y[8] = { 88, 96, 103, 108, 112, 115, 118, 120 };
const char *const lv_name[4] = { "dawn daisies", "tulip noon", "lily dusk", "night bloom" };

/* edat (line 14): x, y, dx, amp, rate, phase per enemy spawn slot.
 * Fractional columns are stored in thousandths (integers) and converted to
 * 16.16 in mk_enemy(); keeps the table integer-only for the V810. */
static const int32_t edat[10][6] = {
    { 200, 60, 500, 14, 330, 0 },
    { 500, 80, -400, 12, 240, 500 },
    { 760, 49, 450, 14, 280, 250 },
    { 920, 66, -350, 12, 200, 750 },
    { 0, 47, 400, 12, 310, 100 },
    { 0, 72, -500, 14, 220, 600 },
    { 0, 58, 550, 16, 260, 350 },
    { 0, 84, -300, 8, 300, 850 },
    { 0, 50, 600, 14, 190, 450 },
    { 0, 66, -450, 10, 350, 150 },
};

/* frog_x (line 73) */
static const int32_t frog_x[10] = { 164, 444, 708, 972, 304, 576, 760, 380, 640, 236 };

/* lv_coc (line 71): cocoon encodings per level (v % 256 * 4, v \ 256) */
static const int32_t lv_coc[4][4] = {
    { 0, 0, 0, 0 },
    { 12327, 12429, 0, 0 },
    { 10791, 23111, 12933, 17099 },
    { 10791, 15009, 0, 0 },
};
static const int lv_coc_n[4] = { 0, 2, 4, 2 };

/* medals (line 76): {time limit, colour, bonus(k), name} */
typedef struct { int t, col, bonus, sfx; const char *name; } Medal;
static const Medal medals[4] = {
    { 30, 7, 75, 21, "platinum" },
    { 60, 10, 30, 20, "gold" },
    { 100, 12, 18, 19, "silver" },
    { 140, 4, 9, 18, "bronze" },
};

const int fill_px[4] = { 3, 4, 2, 5 };   /* line 161, 1-based in Lua */

/* --------------------------------------------------------------- state ---- */

int game_mode;            /* game.h: 0 = title, 1 = play */
int game_lvl;             /* current sky variant / level 1..4 */

Player p;

p8fix title_t;
p8fix cam_x, time_fx;
int hill_col, cloud_col, wing_col;
p8fix cloud_x[12], cloud_y[12], cloud_r[12];
p8fix hill_x[6], hill_r[6];
p8fix landmark_x, landmark_r, landmark_y;

Flower flowers[MAX_FLOWERS];
int nflowers;
int16_t flower_ix[2048];
Follower followers[MAX_FOLLOWERS];
int nfollowers;
PayPop pay_pop;

Enemy enemies[MAX_ENEMIES];
int nenemies;
Frog frogs[MAX_FROGS];
int nfrogs;
Cocoon cocoons[MAX_COCOONS];
int ncocoons;
Hum hum;
int hum_on;
int spawn_flash;

int score, score_hi, day, day_nectars, day_max;
int nectars_done, max_nectars, total_pollen, banked;
int exit_open, exit_flash, exit_tx;
int level_complete, game_over, flash_timer;
int tally_shown, tally_total;
int hive_haul;
int wing_frame, wing_timer, run_frame, run_timer;
const char *medal_name;
int medal_bonus;
int got_completion, every_drop;
p8fix final_time;
int card, hop_grace, jet_held, hit_cd;
int hurry;
p8fix hurry_at;
int adv_lock;

int day_t;
const char *day_name;
int day_mul, day_k;
int hs_show;
int atr_active, atr_c, atr_i, atr_n;
const char *atr_tape;
int atr_len;
Entry entry;

static int idle_t;
static uint32_t raw_buttons;        /* btn0(): the real pad, even in attract */
static int atr_buttons;             /* tape byte for the current attract tick */

/* ---- v5 audio hooks (PICO-8 sfx()/music() semantics live in p8_sound.c) ---- */
static int music_on = 1;
static int hurry_sting;
static void snd_sfx(int n, int ch) { p8s_sfx(n, ch); }
static void play_music(int pat) { if (music_on) p8s_music(pat, 7); }
static void stop_music(void) { p8s_music_stop(); }

/* Attract / entry timers (frames unless noted), line 1380-1387 */
#define ATR_IDLE_SECS  6            /* seconds (title_t is in 16.16 s) */
#define ATR_HS_SECS    5            /* seconds */
#define ATR_CARD       50
#define ATR_OVER       180
#define ATR_ENT        900
#define ATR_CUE        180
#define ATR_GONE       900
#define ATR_SEED       1

/* day_lines / day_tiers (lines 1154-1156) */
const char *const day_lines[7] = {
    "the hive hums a little louder", "the queen sends her thanks",
    "the honey runs thick tonight", "the hive is half full of honey",
    "the old bees tell your story", "the flowers know your name",
    "the hive is full. fly on",
};
static const struct { int n, mul; const char *name; } day_tiers[6] = {
    { 36, 5, "perfect day" }, { 27, 4, "golden day" }, { 18, 3, "sweet day" },
    { 9, 2, "good day" }, { 1, 1, "first taste" }, { 0, 0, "no nectar" },
};
static const char *const atr_lvs = "12";

/* v4 button layer: btn() reads the attract tape while it replays (line 1392) */
static int gbtn(int i)
{
    if (atr_active && i >= 0) return (atr_buttons >> i) & 1;
    return p8_btn(i);
}

static int gbtn0(void) { return raw_buttons != 0; }
/* apply_day() knobs (line 181) */
p8fix dk_, rk_;
int e0_;
p8fix escalate_first, escalate_every, frog_wind, grudge;
p8fix bfly_spd, hum_spd, hum_cd, hum_sipt;

/* ------------------------------------------------------- fixed helpers ---- */

p8fix fmul_(p8fix a, p8fix b) { return (p8fix)(((int64_t)a * b) >> 16); }

/* Lua's % is floored: the result has the sign of the divisor. */
p8fix fmod_floor_(p8fix a, p8fix b)
{
    p8fix q;
    if (b == 0) return 0;
    q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) q -= 1;
    return a - q * b;
}

/* fixed-point division a / b (both 16.16) */
p8fix fdiv_(p8fix a, p8fix b)
{
    if (b == 0) return 0;
    return (p8fix)(((int64_t)a << 16) / b);
}

/* ------------------------------------------------------- string helpers --- */

char *sb_str(char *d, const char *s)
{
    while (*s) *d++ = *s++;
    *d = 0;
    return d;
}

char *sb_int(char *d, int v)
{
    char tmp[12];
    int n = 0;
    unsigned u;
    if (v < 0) { *d++ = '-'; u = (unsigned)(-v); } else u = (unsigned)v;
    if (u == 0) tmp[n++] = '0';
    while (u) { tmp[n++] = (char)('0' + (u % 10u)); u /= 10u; }
    while (n) *d++ = tmp[--n];
    *d = 0;
    return d;
}

/* fmt_score(hi, lo) (line 35) */
void fmt_score(char *out, int hi, int lo)
{
    char *d = out;
    if (hi == 0) { sb_int(d, lo); return; }
    d = sb_int(d, hi);
    if (lo < 1000) *d++ = '0';
    if (lo < 100) *d++ = '0';
    if (lo < 10) *d++ = '0';
    sb_int(d, lo);
}

/* ----------------------------------------------------- score / medals ----- */

static void add_score(int v)          /* line 28 */
{
    score += v;
    while (score >= 10000) {
        score -= 10000;
        score_hi += 1;
    }
}

static void award_k(int k)            /* line 77 */
{
    while (k > 0) {
        int step = k < 20 ? k : 20;
        add_score(step * 1000);
        k -= step;
    }
}

static const Medal *medal_at(p8fix t) /* line 106: first medal with t < limit */
{
    int i;
    for (i = 0; i < 4; i++)
        if (t < p8_int(medals[i].t)) return &medals[i];
    return 0;
}

int medal_col(p8fix t)                /* line 111 */
{
    const Medal *m = medal_at(t);
    return m ? m->col : MEDAL_NONE;
}

/* ------------------------------------------------------------ flowers ----- */

static int loose_tiles(void)          /* line 85 */
{
    int n = 0, tx, ty;
    for (tx = 0; tx < 128; tx++)
        for (ty = 0; ty < 16; ty++)
            if (p8_fget(p8_mget(tx, ty), 1)) n++;
    return n;
}

static int count_pollen(void)         /* line 94 */
{
    return nflowers * POLLEN_PER_FLOWER + loose_tiles();
}

static int nothing_left(void)         /* line 97 */
{
    int i;
    if (p.nectar) return 0;
    if (nfollowers > 0) return 0;
    for (i = 0; i < nflowers; i++)
        if (flowers[i].state != FLOWER_SPENT || flowers[i].filled > 0) return 0;
    if (loose_tiles() > 0) return 0;
    return 1;
}

static int carried_count(void)        /* line 174 */
{
    int i, n = 0;
    for (i = 0; i < nfollowers; i++)
        if (!followers[i].dead && !followers[i].loose) n++;
    return n;
}

static void build_flowers(void)       /* line 162 */
{
    int tx, ty, i;
    nflowers = 0;
    for (i = 0; i < 2048; i++) flower_ix[i] = -1;
    for (tx = 0; tx < 128; tx++) {
        for (ty = 0; ty < 16; ty++) {
            int tile = p8_mget(tx, ty);
            if (p8_fget(tile, 3)) {
                Flower *f = &flowers[nflowers];
                f->tx = (uint8_t)tx;
                f->ty = (uint8_t)ty;
                f->state = FLOWER_FRESH;
                f->filled = 0;
                f->col = (uint8_t)tile;
                f->touching = 0;
                f->deny = 0;
                flower_ix[tx + ty * 128] = (int16_t)nflowers;
                nflowers++;
            }
        }
    }
}

/* ------------------------------------------------------------ followers --- */

/* Followers live in a fixed slot array with tombstones: deleting a slot only
 * marks it dead, so butterfly "held" lists can store stable slot indices and
 * iteration keeps the relative order of the remaining followers (the C
 * equivalent of PICO-8's delete-during-all() semantics, see PICO8_COMPAT). */
static void del_follower(int i)
{
    followers[i].dead = 1;
}

static int add_follower(void)
{
    int i;
    if (nfollowers < MAX_FOLLOWERS) {
        i = nfollowers++;               /* append: new grains join the tail */
    } else {
        for (i = 0; i < nfollowers; i++)
            if (followers[i].dead) break;
        if (i == nfollowers) return -1; /* pool exhausted */
    }
    memset(&followers[i], 0, sizeof(Follower));
    followers[i].src = -1;
    followers[i].col = -1;
    return i;
}

static void spawn_pollen_burst(int x, int y, int src, int col)   /* line 653 */
{
    int i;
    for (i = 1; i <= POLLEN_PER_FLOWER; i++) {
        int fi = add_follower();
        Follower *f;
        if (fi < 0) return;
        f = &followers[fi];
        f->x = p8_int(x);
        f->y = p8_int(y);
        f->loose = 1;
        f->floating = 1;
        f->src = (int16_t)src;
        f->col = (int8_t)col;
        f->pickup_delay = 15;
        f->dx = fmul_(p8_cos(fmul_(p8_int(i), P8_F(0.9))), P8_F(0.4) + p8_rnd(P8_F(0.6)));
        f->dy = fmul_(p8_sin(fmul_(p8_int(i), P8_F(0.9))), P8_F(0.4) + p8_rnd(P8_F(0.6)));
    }
}

static void update_followers(void)    /* line 913 */
{
    p8fix lead_x = p.x, lead_y = p.y;
    int i = 0;
    while (i < nfollowers) {
        Follower *f = &followers[i];
        if (f->dead) { i++; continue; }
        if (!f->loose) {
            f->x += fmul_(lead_x - f->x, P8_F(FOLLOW_STRENGTH));
            f->y += fmul_(lead_y - f->y, P8_F(FOLLOW_STRENGTH));
            lead_x = f->x;
            lead_y = f->y;
            i++;
        } else {
            f->x += f->dx;
            f->y += f->dy;
            if (f->floating) {
                f->dx = fmul_(f->dx, P8_F(0.97));
                f->dy = fmul_(f->dy, P8_F(0.97));
                f->dx += p8_rnd(P8_F(0.1)) - P8_F(0.05);
                f->dy += p8_rnd(P8_F(0.1)) - P8_F(0.05);
                f->y += fmul_(p8_sin(fmul_(time_fx, P8_F(2))), P8_F(0.1));
                f->dy = p8_mid(-P8_F(0.1), f->dy, P8_F(0.1));
            } else {
                f->dy += P8_F(0.1);
            }
            f->x = fmod_floor_(f->x, MAP_W);
            if (f->y > P8_F(128) || f->y < P8_F(-8)) {
                del_follower(i);          /* PICO-8 all() keeps the index on del */
            } else {
                i++;
            }
        }
    }
}

/* --------------------------------------------------------- flowers/touch --- */

static p8fix p_h(void) { return p8_int(p.h); }
static p8fix p_w(void) { return p8_int(p.w); }

int is_grounded(void)                 /* line 260 */
{
    int tx = p8_flr((p.x + P8_F(4)) / 8);
    int ty = p8_flr((p.y + p_h()) / 8);
    return p8_fget(p8_mget(tx, ty), 0);
}

static void each_corner(void (*fn)(int, int))   /* line 265 */
{
    int tx1 = p8_flr((p.x + P8_F(1)) / 8);
    int ty1 = p8_flr((p.y + P8_F(1)) / 8);
    int tx2 = p8_flr((p.x + p_w() - P8_F(2)) / 8);
    int ty2 = p8_flr((p.y + p_h() - P8_F(2)) / 8);
    fn(tx1, ty1);
    fn(tx2, ty1);
    fn(tx1, ty2);
    fn(tx2, ty2);
}

static p8fix quota_progress(void)     /* line 288 */
{
    return p8_int(banked + nectars_done * NECTAR_CREDIT);
}

static int bankable_left(void)        /* line 291 */
{
    int n = nfollowers, i;
    for (i = 0; i < nflowers; i++)
        if (flowers[i].state == FLOWER_FRESH) n += POLLEN_PER_FLOWER;
    return n + loose_tiles();
}

static int best_progress_left(void)   /* line 298 */
{
    int free_n = bankable_left();
    int cost[MAX_FLOWERS];
    int ncost = 0, i, j, gain = 0;
    for (i = 0; i < nflowers; i++) {
        Flower *f = &flowers[i];
        if (f->state == FLOWER_SPENT && f->filled > 0) {
            int need = NECTAR_COST - f->filled;
            if (need < NECTAR_CREDIT) cost[ncost++] = need;
        }
    }
    for (i = 0; i < ncost; i++)
        for (j = i + 1; j < ncost; j++)
            if (cost[j] < cost[i]) { int t = cost[i]; cost[i] = cost[j]; cost[j] = t; }
    for (i = 0; i < ncost; i++) {
        if (free_n >= cost[i]) {
            free_n -= cost[i];
            gain += NECTAR_CREDIT;
        }
    }
    return gain + free_n;
}

static void check_unreachable(void)   /* line 318 */
{
    if (!exit_open && quota_progress() + p8_int(best_progress_left()) < p8_int(QUOTA)) {
        exit_open = 1;
        exit_flash = 120;
        hurry = 1;
        hurry_at = time_fx;
        snd_sfx(14, 3);                         /* snd_mercy */
        play_music(4);                          /* hurry_pattern */
        hurry_sting = 14;
    }
}

static void bump_flower(Flower *f)    /* line 328 */
{
    int key = f->tx + f->ty * 128;
    if (f->state == FLOWER_FRESH) {
        f->state = FLOWER_SPENT;
        p8_mset(f->tx, f->ty, f->col + 1);
        snd_sfx(5, 3);
        spawn_pollen_burst(f->tx * 8 + 4, f->ty * 8 + 4, key, f->col);
    } else if (f->state == FLOWER_READY) {
        if (!p.nectar && carried_count() == 0) {
            p.nectar = 1;
            p.nsrc = (int)(f - flowers);
            f->state = FLOWER_SPENT;
            f->filled = 0;
            snd_sfx(8, 3);
        } else {
            f->deny = 12;
        }
    } else {
        int room = NECTAR_COST - f->filled;
        int n = 0, blocked = 0, i = 0;
        while (i < nfollowers) {
            Follower *fl = &followers[i];
            if (fl->dead) { i++; continue; }
            if (n >= room) break;
            if (!fl->loose) {
                if (fl->src == key || (fl->col >= 0 && fl->col != (int)f->col)) {
                    blocked = 1;
                    i++;
                } else {
                    del_follower(i);
                    n++;
                }
            } else {
                i++;
            }
        }
        if (n > 0) {
            char *d;
            f->filled = (uint8_t)(f->filled + n);
            pay_pop.t = 45;
            pay_pop.x = p8_int(f->tx * 8);
            pay_pop.y = p8_int(f->ty * 8 - 6);
            pay_pop.v = 0;
            pay_pop.c = 10;
            d = sb_int(pay_pop.s, f->filled);
            d = sb_str(d, "/");
            sb_int(d, NECTAR_COST);
            if (f->filled >= NECTAR_COST) { f->state = FLOWER_READY; snd_sfx(10, 3); }
            else snd_sfx(9, 3);
            check_unreachable();
        } else if (blocked) {
            f->deny = 12;
        }
    }
}

/* PICO-8 'hit' set (line 275): one byte per flower. */
static uint8_t flower_hit[MAX_FLOWERS];

static void mark_flower(int tx, int ty)   /* line 270 */
{
    if ((unsigned)tx < 128u && (unsigned)ty < 16u) {
        int fi = flower_ix[tx + ty * 128];
        if (fi >= 0) flower_hit[fi] = 1;
    }
}

static void check_flower_bump(void)   /* line 274 */
{
    int i;
    for (i = 0; i < nflowers; i++) flower_hit[i] = 0;
    each_corner(mark_flower);
    for (i = 0; i < nflowers; i++) {
        Flower *f = &flowers[i];
        if (flower_hit[i]) {
            if (!f->touching) {
                f->touching = 1;
                bump_flower(f);
            }
        } else {
            f->touching = 0;
        }
    }
}

static void try_pickup(int tx, int ty)   /* line 875 */
{
    int tile = p8_mget(tx, ty);
    if (p8_fget(tile, 1)) {
        int count = carried_count();
        if (count < CARRY_LIMIT && !p.nectar) {
            int fi;
            Follower *f;
            snd_sfx(count < 4 ? count : 4, 3);
            p8_mset(tx, ty, 0);
            fi = add_follower();
            if (fi < 0) return;
            f = &followers[fi];
            f->x = p8_int(tx * 8);
            f->y = p8_int(ty * 8);
            f->loose = 0;
            f->dx = 0;
            f->dy = 0;
        }
    }
}

static void check_pollen_pickup(void) { each_corner(try_pickup); }   /* line 872 */

static int near_(p8fix ax, p8fix ay, p8fix bx, p8fix by, int r)   /* line 866 */
{
    return p8_abs(ax - bx) < p8_int(r) && p8_abs(ay - by) < p8_int(r);
}

static void collect_loose_pollen(void)   /* line 892 */
{
    int count = carried_count();
    int i;
    for (i = 0; i < nfollowers; i++) {
        Follower *f = &followers[i];
        if (f->dead) continue;
        if (f->loose && f->floating) {
            if (f->pickup_delay > 0) {
                f->pickup_delay--;
            } else if (count < CARRY_LIMIT && !p.nectar) {
                if (near_(p.x, p.y, f->x, f->y, 6)) {
                    snd_sfx(count < 4 ? count : 4, 3);
                    f->loose = 0;
                    f->floating = 0;
                    f->dx = 0;
                    f->dy = 0;
                    count += 1;
                }
            }
        }
    }
}

/* -------------------------------------------------------- hive / payout --- */

static void show_payout(int v)        /* line 992 */
{
    pay_pop.v = v;
    pay_pop.t = 45;
    pay_pop.x = p.x;
    pay_pop.y = p.y - P8_F(12);
    pay_pop.s[0] = 0;
    pay_pop.c = 0;
}

static void deliver_pollen(void)      /* line 1000 */
{
    int delivered = carried_count();
    if (delivered > 0) {
        snd_sfx(7, 3);
        hive_haul = 90;
    }
    if (p.nectar) {
        p.nectar = 0;
        nectars_done += 1;
        snd_sfx(11, 3);
        hive_haul = 90;
        pay_pop.t = 45;
        pay_pop.x = p.x;
        pay_pop.y = p.y - P8_F(12);
        pay_pop.v = 0;
        pay_pop.c = 9;
        sb_str(pay_pop.s, "nectar!");
    }
    if (delivered > 0) {
        int pay = 0, step = PAY_BASE, i;
        for (i = 1; i <= delivered; i++) { pay += step; step *= 2; }
        add_score(pay);
        show_payout(pay);
    }
    banked += delivered;
    if (!exit_open && quota_progress() >= p8_int(QUOTA)) {
        exit_open = 1;
        exit_flash = 120;
    }
    /* followers = only the loose ones (line 1028) */
    {
        int r;
        for (r = 0; r < nfollowers; r++)
            if (!followers[r].dead && !followers[r].loose) followers[r].dead = 1;
    }
}

static void try_hive(int tx, int ty)  /* line 995 */
{
    if (p8_fget(p8_mget(tx, ty), 2)) deliver_pollen();
}

static void check_hive_dropoff(void) { each_corner(try_hive); }   /* line 989 */

/* ===================================================== v3: critters ======= */

static p8fix od_(p8fix ax, p8fix ay, p8fix bx, p8fix by)   /* od() line 863 */
{
    return p8_abs(ax - bx) + p8_abs(ay - by);
}

/* ------------------------------------------------------------- enemies ---- */

static p8fix milli(int32_t v)           /* v / 1000 in 16.16 */
{
    return fdiv_(p8_int(v), p8_int(1000));
}

static void mk_enemy(int i, Enemy *e)   /* line 15, i is 1-based */
{
    const int32_t *t = edat[i - 1];
    e->x = p8_int(t[0]);
    e->y = e->y0 = p8_int(t[1]);
    e->dx = fmul_(milli(t[2]), dk_);
    e->amp = fmul_(p8_int(t[3]), rk_);
    e->rate = milli(t[4]);
    e->phase = milli(t[5]);
}

static void make_enemies(void)          /* line 19 */
{
    int i;
    nenemies = 0;
    for (i = 1; i <= e0_; i++) {
        Enemy *e = &enemies[nenemies++];
        mk_enemy(i, e);
        if (i > 4) e->x = p8_int(128 * i - 384);
    }
}

static int target_enemy_count(void)     /* line 141 */
{
    int n = e0_;
    if (time_fx >= escalate_first)
        n = e0_ + 1 + p8_flr(fdiv_(time_fx - escalate_first, escalate_every));
    if (hurry) n += 2 + p8_flr(time_fx - hurry_at);
    return n < ENEMY_CAP ? n : ENEMY_CAP;
}

static void escalate(void)              /* line 149 */
{
    int want = target_enemy_count();
    while (nenemies < want) {
        Enemy *e = &enemies[nenemies];
        p8fix ax = p.x + P8_F(512);     /* p.x + map_w/2 */
        mk_enemy(nenemies + 1, e);
        if (hurry) ax = p.x - fmul_(p8_sgn(e->dx), P8_F(128));
        e->x = fmod_floor_(ax, MAP_W);
        nenemies++;
        spawn_flash = 60;
        if (!hurry) snd_sfx(15, 3);             /* snd_swarm */
    }
}

static void update_enemies(void)        /* line 940 */
{
    int i;
    for (i = 0; i < nenemies; i++) {
        Enemy *e = &enemies[i];
        e->x = fmod_floor_(e->x + e->dx, MAP_W);
        if (e->amp)
            e->y = e->y0 + fmul_(p8_sin(fmul_(time_fx, e->rate) + e->phase), e->amp);
    }
}

static void scatter_pollen(void)        /* line 965 */
{
    int i;
    if (hit_cd > 0) return;
    hit_cd = 30;
    snd_sfx(6, 3);
    for (i = 0; i < nfollowers; i++) {
        Follower *f = &followers[i];
        if (f->dead) continue;
        if (!f->loose) {
            f->loose = 1;
            f->floating = 1;
            f->pickup_delay = 20;
            f->dx = p8_rnd(P8_F(2)) - P8_ONE;
            f->dy = -p8_rnd(P8_ONE);
        }
    }
}

static void hurt(void)                  /* line 954 */
{
    if (hit_cd > 0 || game_over) return;
    if (carried_count() == 0) {
        game_over = 1;
        p.nectar = 0;
        stop_music();                           /* cart: stop_music(300) */
        snd_sfx(12, 3);
    } else {
        scatter_pollen();
    }
}

static void check_enemy_hit(void)       /* line 949 */
{
    int i;
    for (i = 0; i < nenemies; i++) {
        Enemy *e = &enemies[i];
        if (near_(p.x, p.y, e->x, e->y, 6)) hurt();
    }
}

static void enemy_hits_pollen(void)     /* line 979 */
{
    int i, j;
    for (i = 0; i < nenemies; i++) {
        Enemy *e = &enemies[i];
        for (j = 0; j < nfollowers; j++) {
            Follower *f = &followers[j];
            if (f->dead) continue;
            if (f->loose && near_(f->x, f->y, e->x, e->y, 6)) {
                f->dx = p8_rnd(P8_F(2)) - P8_ONE;
                f->dy = -p8_rnd(P8_ONE);
            }
        }
    }
}

/* --------------------------------------------------------------- frogs ---- */

static void update_frogs(void)          /* line 374 */
{
    int i;
    p8fix bx = p.x + P8_F(4), by = p.y + P8_F(4);
    for (i = 0; i < nfrogs; i++) {
        Frog *g = &frogs[i];
        p8fix mx = g->x + P8_F(8);
        if (p8_abs(bx - mx) < P8_F(9) && by > P8_F(101)) hurt();
        if (g->st == 0) {
            if (g->t > 0) {
                g->t -= P8_ONE;
            } else if (p8_abs(bx - mx) < P8_F(96) && p.y > P8_F(99) && p.stun <= 0) {
                g->st = 1;
                g->t = frog_wind;
                snd_sfx(6, 3);
            }
        } else if (g->st == 1) {
            if (p.stun > 0) {
                g->st = 0;
                g->t = P8_F(60);
            } else {
                g->t -= P8_ONE;
                if (g->t <= 0) {
                    p8fix dx = p8_mid(-P8_F(96), bx - mx, P8_F(96));
                    p8fix dy = p8_max(by, P8_F(103)) - P8_F(113);
                    p8fix len = p8_sqrt(fmul_(dx, dx) + fmul_(dy, dy));
                    g->len = p8_max(len, P8_ONE);
                    g->ux = fdiv_(dx, g->len);
                    g->uy = fdiv_(dy, g->len);
                    g->st = 2;
                    g->t = P8_F(35);
                    g->l = 0;
                }
            }
        } else {
            g->t -= P8_ONE;
            if (g->t > P8_F(21))
                g->l = p8_min(g->l + P8_F(8), g->len);
            else if (g->t < P8_F(13))
                g->l = p8_max(g->l - P8_F(8), 0);
            if (g->t <= 0) {
                g->st = 0;
                g->t = P8_F(60);
                g->l = 0;
            }
            {
                p8fix px = bx - mx, py = by - P8_F(113);
                if (g->l > 0 && p8_abs(px) < P8_F(108)) {
                    p8fix u = p8_mid(fmul_(px, g->ux) + fmul_(py, g->uy), 0, g->l);
                    p8fix qx = px - fmul_(u, g->ux);
                    p8fix qy = py - fmul_(u, g->uy);
                    if (fmul_(qx, qx) + fmul_(qy, qy) < P8_F(20)) hurt();
                }
            }
        }
    }
}

/* --------------------------------------------------- hummingbird / drop --- */

static void hum_drop(Flower *f, int n)  /* line 554 */
{
    int i;
    for (i = 1; i <= n; i++) {
        int fi = add_follower();
        Follower *d;
        if (fi < 0) return;
        d = &followers[fi];
        d->x = p8_int(f->tx * 8 + 1) + p8_rnd(P8_F(6));
        d->y = p8_int(f->ty * 8 + 9) + p8_rnd(P8_F(5));
        d->loose = 1;
        d->floating = 1;
        d->col = (int8_t)f->col;
        d->src = -1;
        d->pickup_delay = 15;
        d->dx = p8_rnd(P8_F(0.8)) - P8_F(0.4);
        d->dy = P8_F(0.1);
    }
}

static void update_butterflies(void)    /* line 438 */
{
    int ci;
    for (ci = 0; ci < ncocoons; ci++) {
        Cocoon *c = &cocoons[ci];
        p8fix tx, ty, s;
        if (!c->open) {
            if (od_(p.x, p.y, c->x, c->y) < P8_F(11)) {
                c->open = 1;
                c->flee = 0;
                c->grace = 0;
                c->run = 0;
                c->nheld = 0;
                snd_sfx(6, 3);
            }
            continue;                   /* Lua if/else: opening tick skips flight */
        }
        tx = p.x;
        ty = p.y;
        s = c->flee > 0 ? P8_F(1.1) : bfly_spd;
        if (c->flee > 0) {
            c->flee -= P8_ONE;
            tx = c->x;
            ty = P8_F(24);
        } else if (c->grace > 0) {
            c->grace -= P8_ONE;
            tx = c->x;
            ty = c->y;
        } else if (c->run > 0) {
            c->run -= P8_ONE;
            tx = c->x + fmul_(p8_sgn(c->x - p.x), P8_F(32));
            ty = P8_F(24);
        } else {
            int back = -1, j, n;
            p8fix bd = P8_F(1000);
            for (j = 0; j < nfollowers; j++) {
                Follower *f = &followers[j];
                if (f->dead) continue;
                if (!f->loose) {
                    back = j;
                } else if (!f->thief && c->nheld < CARRY_LIMIT) {
                    p8fix d = od_(f->x, f->y, c->x, c->y);
                    if (d < bd) { bd = d; tx = f->x; ty = f->y; }
                    if (d < P8_F(8)) {
                        f->thief = 1;
                        c->held[c->nheld++] = (int16_t)j;
                    }
                }
            }
            if (c->nheld >= CARRY_LIMIT) {
                tx = c->x + fmul_(p8_sgn(c->x - p.x), P8_F(32));
                ty = P8_F(24);
            }
            if (od_(p.x, p.y, c->x, c->y) < P8_F(10)) {
                /* body bump: laden = bust (never punished); empty bump = stun */
                if (c->nheld == 0 && back < 0 && !p.nectar && p.stun <= 0) {
                    p.stun = grudge;
                    snd_sfx(6, 3);
                }
                for (j = 0; j < c->nheld; j++) {
                    Follower *f = &followers[c->held[j]];
                    if (f->dead) continue;
                    f->thief = 0;
                    f->pickup_delay = 15;
                }
                c->nheld = 0;
                c->flee = P8_F(45);
            } else {
                if (back >= 0 && c->nheld < CARRY_LIMIT && p.stun <= 0
                    && od_(followers[back].x, followers[back].y, c->x, c->y) < P8_F(9)) {
                    Follower *f = &followers[back];
                    f->loose = 1;
                    f->floating = 1;
                    f->thief = 1;
                    c->held[c->nheld++] = (int16_t)back;
                    p.stun = grudge;
                    c->run = grudge;
                    snd_sfx(6, 3);
                }
                n = carried_count();
                if (c->run <= 0 && n < CARRY_LIMIT && !p.nectar) {
                    for (j = 0; j < c->nheld; j++) {
                        int fi = c->held[j];
                        Follower *f = &followers[fi];
                        if (f->dead) continue;
                        if (near_(p.x, p.y, f->x, f->y, 6)) {
                            Follower saved = *f;
                            int k;
                            for (k = j; k < c->nheld - 1; k++) c->held[k] = c->held[k + 1];
                            c->nheld--;
                            del_follower(fi);
                            saved.dead = 0;
                            saved.thief = 0;
                            saved.loose = 0;
                            saved.floating = 0;
                            saved.dx = 0;
                            saved.dy = 0;
                            {
                                int ni = add_follower();
                                if (ni >= 0) followers[ni] = saved;
                            }
                            snd_sfx(n < 4 ? n : 4, 3);
                            if (c->nheld == 0) c->grace = grudge;
                            break;
                        }
                    }
                }
            }
        }
        c->x += p8_mid(-s, tx - c->x, s);
        c->y = p8_mid(P8_F(18),
                      c->y + p8_mid(P8_F(0.2) - s, ty - c->y, s - P8_F(0.2)) + p8_sin(time_fx),
                      P8_F(100));
        {
            int j;
            for (j = 0; j < c->nheld; j++) {
                Follower *f = &followers[c->held[j]];
                if (f->dead) continue;
                f->x = c->x - P8_F(4);
                f->y = c->y + P8_F(3 * (j + 1));
                f->pickup_delay = 2;
            }
        }
    }
}

static void update_hummingbird(void)    /* line 571 */
{
    p8fix tx, ty;
    int touching;
    if (!hum_on) return;
    touching = od_(p.x, p.y, hum.x, hum.y) < P8_F(7);
    if (touching && !hum.touch && !p.nectar && p.stun <= 0) {
        p.stun = grudge;
        p.kx = p.x < hum.x ? -P8_F(4) : P8_F(4);
        hum.cd = hum_cd;
        snd_sfx(6, 3);
    }
    hum.touch = touching;
    tx = hum.px;
    ty = hum.py;
    if (hum.cd > 0) {
        hum.cd -= P8_ONE;
        hum.has_tgt = 0;
    } else if (p.nectar && p.nsrc >= 0) {
        tx = p.x;
        ty = p.y;
        if (od_(p.x, p.y, hum.x, hum.y) < P8_F(7)) {
            Flower *f = &flowers[p.nsrc];
            hum_drop(f, f->filled);
            f->state = FLOWER_READY;
            f->filled = NECTAR_COST;
            p.nectar = 0;
            hum.cd = hum_cd;
            snd_sfx(6, 3);
        }
    } else {
        int fi = hum.has_tgt ? hum.tgt : -1;
        if (fi < 0 || flowers[fi].filled <= 0) {
            int gi;
            p8fix bd = P8_F(9999);
            fi = -1;
            for (gi = 0; gi < nflowers; gi++) {
                Flower *g = &flowers[gi];
                if (g->filled > 0) {
                    p8fix d = p8_abs(p8_int(g->tx * 8 + 4) - hum.x)
                              + p8_abs(p8_int(g->ty * 8) - hum.y);
                    if (d < bd) { bd = d; fi = gi; }
                }
            }
            hum.tgt = fi;
            hum.has_tgt = fi >= 0;
        }
        if (fi >= 0) {
            Flower *f = &flowers[fi];
            tx = p8_int(f->tx * 8);
            ty = p8_int(f->ty * 8 - 2);
            if (od_(p.x, p.y, hum.x, hum.y) < P8_F(HUM_SCARE)) {
                hum.has_tgt = 0;
                hum.cd = hum_cd;
            } else if (p8_abs(tx - hum.x) + p8_abs(ty - hum.y) < P8_F(3)) {
                hum.sip += P8_ONE;
                if (hum.sip >= hum_sipt) {
                    hum.sip = 0;
                    f->state = FLOWER_SPENT;
                    f->filled = (uint8_t)(f->filled - 1);
                    hum_drop(f, 1);
                    if (f->filled <= 0) {
                        hum.has_tgt = 0;
                        hum.cd = hum_cd;
                    }
                }
            }
        } else {
            tx = p.x;
            ty = p.y;
        }
    }
    if (tx > hum.x + P8_ONE) hum.fr = 1;
    else if (tx < hum.x - P8_ONE) hum.fr = 0;
    hum.x += p8_mid(-hum_spd, tx - hum.x, hum_spd);
    hum.y = p8_mid(P8_F(10),
                   hum.y + p8_mid(-hum_spd, ty - hum.y, hum_spd)
                   + fmul_(p8_sin(fmul_(time_fx, P8_F(2))), P8_F(0.4)),
                   P8_F(110));
}

/* ----------------------------------------------------------- collision ---- */

static int solid_at(p8fix x, p8fix y)  /* line 852 */
{
    int tx = p8_flr(fmod_floor_(x, MAP_W) / 8);
    int ty = p8_flr(y / 8);
    return p8_fget(p8_mget(tx, ty), 0);
}

static void move_x(p8fix amount)      /* line 819 */
{
    int n, i;
    p8fix step;
    p.xr += amount;
    n = p8_flr(p8_abs(p.xr));
    step = p8_sgn(p.xr);
    p.xr -= step * n;                 /* p8fix * int: n pixels */
    for (i = 0; i < n; i++) {
        p8fix probe = step > 0 ? (p.x + p_w() - P8_F(1) + step) : (p.x + step);
        if (!solid_at(probe, p.y + P8_F(1))
            && !solid_at(probe, p.y + p_h() - P8_F(2))) {
            p.x += step;
        } else {
            p.xr = 0;
            break;
        }
    }
}

static void move_y(p8fix amount)      /* line 835 */
{
    int n, i;
    p8fix step;
    p.yr += amount;
    n = p8_flr(p8_abs(p.yr));
    step = p8_sgn(p.yr);
    p.yr -= step * n;
    for (i = 0; i < n; i++) {
        p8fix probe = step > 0 ? (p.y + p_h() - P8_F(1) + step) : (p.y + step);
        if (!solid_at(p.x + P8_F(1), probe)
            && !solid_at(p.x + p_w() - P8_F(2), probe)) {
            p.y += step;
        } else {
            p.dy = 0;
            p.yr = 0;
            break;
        }
    }
}

/* ------------------------------------------------------------ exit -------- */

static void check_exit(void)          /* line 793 */
{
    if (!level_complete && !game_over && exit_open) {
        p8fix dx = fmod_floor_(p.x - p8_int(exit_tx * 8) + P8_F(511), MAP_W) - P8_F(511);
        p8fix ey = p8_int(EXIT_TY * 8);
        if (dx > P8_F(-3) && dx < P8_F(12)
            && p.y + p_h() > ey + P8_F(16)
            && p.y < ey + P8_F(24)) {
            int i;
            const Medal *m;
            level_complete = 1;
            flash_timer = 0;
            final_time = time_fx;
            for (i = 1; i <= nectars_done; i++) add_score(NECTAR_VALUE);
            day_nectars += nectars_done;
            day_max += max_nectars;
            m = medal_at(final_time);
            medal_name = m ? m->name : 0;
            medal_bonus = m ? m->bonus : 0;
            if (medal_bonus > 0) award_k(medal_bonus);
            got_completion = nothing_left();
            if (got_completion) add_score(COMPLETION_BONUS);
            every_drop = got_completion && nectars_done >= max_nectars;
            if (every_drop) add_score(EVERY_DROP_BONUS);
            stop_music();                       /* cart: stop_music(0) */
            if (m) snd_sfx(m->sfx, 0);          /* medal fanfare */
            {
                ResultLine tmp[MAX_RESULTS];
                tally_shown = 0;
                tally_total = result_lines_build(tmp);
            }
        }
    }
}

/* ------------------------------------------------------------ results ----- */

int result_lines_build(ResultLine *L)   /* line 1316 */
{
    int n = 0, len;
    char *d;

    d = sb_str(L[n].text, "time: ");
    sb_int(d, p8_flr(final_time));
    L[n].x = 48;
    L[n].col = medal_col(final_time);
    n++;

    if (nectars_done > 0) {
        d = sb_int(L[n].text, nectars_done);
        d = sb_str(d, nectars_done > 1 ? " nectars +" : " nectar +");
        d = sb_int(d, nectars_done);
        sb_str(d, "0000");
        len = (int)strlen(L[n].text);
        L[n].x = 64 - len * 2;
        L[n].col = 9;
        n++;
    }
    if (medal_name) {
        d = sb_str(L[n].text, medal_name);
        d = sb_str(d, " +");
        d = sb_int(d, medal_bonus);
        sb_str(d, "000");
        len = (int)strlen(L[n].text);
        L[n].x = 64 - len * 2;
        L[n].col = medal_col(final_time);
        n++;
    }
    if (got_completion) {
        d = sb_str(L[n].text, "nothing left behind +");
        sb_int(d, COMPLETION_BONUS);
        len = (int)strlen(L[n].text);
        L[n].x = 64 - len * 2;
        L[n].col = 11;
        n++;
    }
    if (every_drop) {
        d = sb_str(L[n].text, "every drop +");
        sb_int(d, EVERY_DROP_BONUS);
        len = (int)strlen(L[n].text);
        L[n].x = 64 - len * 2;
        L[n].col = 10;
        n++;
    }
    d = sb_int(L[n].text, banked);
    sb_str(d, " pollen banked");
    L[n].x = 30;
    L[n].col = 10;
    n++;

    d = sb_str(L[n].text, "day ");
    d = sb_int(d, day);
    d = sb_str(d, " level ");
    sb_int(d, game_lvl);
    L[n].x = 46;
    L[n].col = 6;
    n++;

    d = sb_str(L[n].text, "score ");
    {
        char sc[16];
        fmt_score(sc, score_hi, score);
        sb_str(d, sc);
    }
    L[n].x = 44;
    L[n].col = 7;
    n++;

    return n;
}

/* -------------------------------------------------------- geometry hlp ---- */

p8fix wx(p8fix x)                     /* line 860 */
{
    return fmod_floor_(x - cam_x + P8_F(24), MAP_W) - P8_F(24);
}

p8fix spr3_x(p8fix x)                 /* line 857: spr3's x adjustment */
{
    return fmod_floor_(x + P8_F(8), MAP_W) - P8_F(8);
}

/* ------------------------------------------------------ stage lifecycle --- */

static void apply_day(void)           /* line 181 */
{
    int d = day < 7 ? day : 7;
    dk_ = fdiv_(p8_int(4 + d), p8_int(5));      /* (4 + d) / 5 */
    rk_ = fdiv_(p8_int(9 + d), p8_int(10));     /* (9 + d) / 10 */
    e0_ = 3 + d;
    escalate_first = fdiv_(P8_F(90), dk_);
    escalate_every = fdiv_(P8_F(45), dk_);
    frog_wind = fdiv_(P8_F(54), dk_);
    grudge = fmul_(P8_F(15), dk_);
    bfly_spd = p8_min(fmul_(P8_F(1.35), rk_), P8_F(1.9));
    hum_spd = p8_min(fmul_(P8_F(1.5), rk_), P8_F(1.9));
    hum_cd = fdiv_(P8_F(150), dk_);
    hum_sipt = fdiv_(P8_F(18), rk_);
}

static void start_stage(void);

static void new_run(void)             /* line 186 */
{
    score = 0;
    score_hi = 0;
    day_nectars = 0;
    day_max = 0;
    game_lvl = 1;
    day = 1;
    idle_t = 0;
    start_stage();
}

static void next_stage(void)          /* line 191 */
{
    game_lvl += 1;
    if (game_lvl > 4) {
        int i;
        game_lvl = 1;
        game_mode = MODE_DAY;
        day_t = 0;
        for (i = 0; i < 6; i++) {
            if (day_nectars >= day_tiers[i].n) {
                day_name = day_tiers[i].name;
                day_mul = day_tiers[i].mul;
                break;
            }
        }
        day_k = day_nectars * day_mul;
        award_k(day_k);
        return;
    }
    start_stage();
}

static void start_stage(void)         /* line 214 */
{
    const int32_t *s = lv_sky[game_lvl - 1];
    int i;

    apply_day();
    p8_reload(0x2000, (uint16_t)S(s, 20), 0x800);
    exit_tx = S(s, 19);
    hill_col = S(s, 16);
    cloud_col = S(s, 17);
    wing_col = S(s, 22);
    card = 90;

    /* cocoons (line 221) */
    ncocoons = 0;
    for (i = 0; i < lv_coc_n[game_lvl - 1]; i++) {
        int32_t v = lv_coc[game_lvl - 1][i];
        Cocoon *c = &cocoons[ncocoons++];
        memset(c, 0, sizeof(*c));
        c->x = p8_int((v % 256) * 4);
        c->y = p8_int(v / 256);
    }
    /* frogs (line 223): level 4 only (lvl \ 4) */
    nfrogs = 0;
    for (i = 1; i <= (game_lvl / 4) * e0_; i++) {
        Frog *g = &frogs[nfrogs++];
        memset(g, 0, sizeof(*g));
        g->x = p8_int(frog_x[i - 1]);
    }
    /* hummingbird (line 225) */
    hum_on = S(s, 21) > 0;
    if (hum_on) {
        memset(&hum, 0, sizeof(hum));
        hum.x = hum.px = p8_int(S(s, 21));
        hum.y = hum.py = p8_int(22);
        hum.tgt = -1;
    }

    p.x = P8_F(32);
    p.y = P8_F(56);
    p.dx = 0; p.dy = 0; p.kx = 0; p.xr = 0; p.yr = 0;
    p.moved = 0;
    p.w = 8; p.h = 8;
    p.facing_left = 1;
    p.stun = 0;
    p.nectar = 0;
    p.nsrc = -1;

    nfollowers = 0;
    make_enemies();
    cam_x = 0;
    pay_pop.v = 0; pay_pop.t = 0; pay_pop.x = 0; pay_pop.y = 0;
    pay_pop.s[0] = 0; pay_pop.c = 0;
    banked = 0; exit_open = 0; exit_flash = 0;
    hop_grace = 0; jet_held = 0; spawn_flash = 0;
    hurry = 0; hurry_at = 0;
    hive_haul = 0;
    medal_name = 0; medal_bonus = 0;
    got_completion = 0; every_drop = 0; nectars_done = 0;
    time_fx = 0; final_time = 0;
    level_complete = 0; game_over = 0;
    flash_timer = 0; hit_cd = 0;
    tally_shown = 0; tally_total = 0;
    wing_frame = 0; wing_timer = 0; run_frame = 0; run_timer = 0;

    build_flowers();
    total_pollen = count_pollen();
    {
        int per[256];
        for (i = 0; i < 256; i++) per[i] = 0;
        for (i = 0; i < nflowers; i++) per[flowers[i].col] += POLLEN_PER_FLOWER;
        max_nectars = 0;
        for (i = 0; i < 256; i++) max_nectars += per[i] / NECTAR_COST;
        while (max_nectars > 0
               && max_nectars * NECTAR_CREDIT
                  + (total_pollen - max_nectars * NECTAR_COST) < QUOTA)
            max_nectars -= 1;
    }
    snd_sfx(-1, 0);                             /* fanfare_chan */
    play_music(0);                              /* music_theme */
}

/* ------------------------------------------------------- title / advance --- */

static void title_sky(void)           /* line 209: random time of day */
{
    game_lvl = 1 + p8_rndi(4);
    hill_col = S(lv_sky[game_lvl - 1], 16);
    cloud_col = S(lv_sky[game_lvl - 1], 17);
    wing_col = S(lv_sky[game_lvl - 1], 22);
}

static int zx(void)                   /* line 1344 */
{
    return gbtn(4) || gbtn(5);
}

static int advance(void)              /* line 1348 */
{
    int d = zx();
    if (adv_lock) {
        if (!d) adv_lock = 0;
    } else if (d) {
        adv_lock = 1;
        return 1;
    }
    return 0;
}

/* ------------------------------------------------ v4: high scores / entry -- */

void hs_get(int i, int *hi, int *lo, int *a, int *b, int *c)   /* line 1358 */
{
    int base = (i - 1) * 5;
    *hi = p8_dget(base);
    *lo = p8_dget(base + 1);
    *a = p8_dget(base + 2);
    *b = p8_dget(base + 3);
    *c = p8_dget(base + 4);
}

static int hs_better(int hi, int lo, int hi2, int lo2)   /* line 1362 */
{
    return hi > hi2 || (hi == hi2 && lo > lo2);
}

int hs_rank(int hi, int lo)           /* line 1365: 1..5, 0 = not on the board */
{
    int i;
    for (i = 1; i <= 5; i++) {
        int ehi, elo, a, b, c;
        hs_get(i, &ehi, &elo, &a, &b, &c);
        if (hs_better(hi, lo, ehi, elo)) return i;
    }
    return 0;
}

void hs_insert(int rank, int hi, int lo, int a, int b, int c)   /* line 1371 */
{
    int i, j;
    for (i = 5; i > rank; i--) {
        int prev[5];
        hs_get(i - 1, &prev[0], &prev[1], &prev[2], &prev[3], &prev[4]);
        for (j = 0; j < 5; j++) p8_dset((i - 1) * 5 + j, prev[j]);
    }
    {
        int base = (rank - 1) * 5;
        p8_dset(base, hi);
        p8_dset(base + 1, lo);
        p8_dset(base + 2, a);
        p8_dset(base + 3, b);
        p8_dset(base + 4, c);
    }
}

/* ---------------------------------------------------------- v4: attract --- */

static void start_attract(void)       /* line 1396 */
{
    p8_srand(ATR_SEED);
    atr_n = atr_n % P8_ATR_TAPE_COUNT + 1;
    atr_tape = p8_atr_tapes[atr_n - 1];
    atr_len = p8_atr_tape_len[atr_n - 1];
    game_mode = MODE_PLAY;
    atr_active = 1;
    atr_buttons = 0;
    atr_i = 0;
    atr_c = ATR_CARD;
    new_run();
    game_lvl = atr_lvs[atr_n - 1] - '0';
    start_stage();
}

static void end_attract(void)         /* line 1406 */
{
    atr_active = 0;
    game_mode = MODE_TITLE;
    title_t = 0;
    adv_lock = 1;
    hs_show = 1;
    p8_srand(p8_time_ms() | 1u);      /* cart: srand(t()) */
    title_sky();
    play_music(0);                    /* music_theme */
}

static void start_entry(void);

void abandon(void)                    /* line 1414 */
{
    if (hs_rank(score_hi, score)) start_entry();
    else end_attract();
}

static void update_title(void)        /* line 1425 */
{
    title_t += TICK_1_30;
    if (advance()) {
        game_mode = MODE_PLAY;
        new_run();
    } else if (title_t > (hs_show ? p8_int(ATR_HS_SECS) : p8_int(ATR_IDLE_SECS))) {
        if (hs_show) hs_show = 0;
        else if (!gbtn0()) start_attract();
        title_t = 0;
    }
}

/* ------------------------------------------------------ v4: name entry ----- */

static void start_entry(void)         /* line 1475 */
{
    entry.active = 1;
    entry.rank = hs_rank(score_hi, score);
    entry.slot = 1;
    entry.ch[0] = entry.ch[1] = entry.ch[2] = 1;
    entry.hi = score_hi;
    entry.lo = score;
    entry.t = 0;
    game_mode = MODE_ENTRY;
    if (idle_t > ATR_ENT - ATR_CUE) idle_t = ATR_ENT - ATR_CUE;
}

static void update_entry(void)        /* line 1487 */
{
    Entry *e = &entry;
    int a;
    e->t = (e->t + 1) % 16;
    if (p8_btnp(2)) e->ch[e->slot - 1] = e->ch[e->slot - 1] % 26 + 1;
    if (p8_btnp(3)) e->ch[e->slot - 1] = (e->ch[e->slot - 1] + 24) % 26 + 1;
    if (p8_btnp(0)) e->slot = e->slot > 1 ? e->slot - 1 : 1;
    if (p8_btnp(1)) e->slot = e->slot < 3 ? e->slot + 1 : 3;
    a = advance();
    if (a && e->slot < 3) {
        e->slot += 1;
    } else if (a || idle_t > ATR_ENT) {
        hs_insert(e->rank, e->hi, e->lo, e->ch[0], e->ch[1], e->ch[2]);
        e->active = 0;
        game_mode = MODE_TITLE;
        title_t = 0;
        hs_show = 1;
        title_sky();
        snd_sfx(-1, 0);                         /* fanfare_chan */
        play_music(0);                          /* music_theme */
    }
}

/* ------------------------------------------------------ v4: day summary ---- */

static void update_day(void)          /* line 1162 */
{
    if (day_t < 999) day_t++;
    if (advance()) {
        day += 1;
        day_nectars = 0;
        day_max = 0;
        game_mode = MODE_PLAY;
        adv_lock = 1;
        start_stage();
    }
}

/* --------------------------------------------------------- play update ---- */

static void play_update(void)         /* _update play body, line 709 */
{
    p8fix boost, current_speed, x_before;
    int grounded, fly, diving;

    if (time_fx < P8_F(9999)) time_fx += TICK_1_30;
    if (card > 0) card--;
    escalate();
    if (hurry_sting > 0) {
        hurry_sting -= 1;
        if (hurry_sting == 0) snd_sfx(16, 3);   /* snd_hurry */
    }
    if (hit_cd > 0) hit_cd--;

    if (is_grounded()) {
        hop_grace = HOP_GRACE_MAX;
    } else if (hop_grace > 0) {
        hop_grace--;
    }
    {
        p8fix ratio = fdiv_(p8_int(hop_grace), p8_int(HOP_GRACE_MAX));
        boost = P8_F(1) + fmul_(P8_F(GROUND_BOOST - 1), ratio);
    }
    current_speed = fmul_(fmul_(P8_F(MOVE_SPEED), boost),
                          p.nectar ? P8_F(NECTAR_DRAG) : P8_F(1));
    p.dx = 0;
    if (gbtn(0)) { p.dx = -current_speed; p.facing_left = 1; }
    if (gbtn(1)) { p.dx = current_speed; p.facing_left = 0; }

    grounded = is_grounded();
    fly = zx();
    if (fly) {
        if (grounded && !jet_held) {
            p.dy = P8_F(JUMP_IMPULSE);
        } else if (p.dy >= P8_F(JETPACK_MAX_UP)) {
            p.dy = p8_max(p.dy + P8_F(JETPACK_POWER), P8_F(JETPACK_MAX_UP));
        } else {
            p.dy += P8_F(FALL_GRAVITY);
        }
    } else {
        p.dy += P8_F(FALL_GRAVITY);
    }
    jet_held = fly;

    diving = gbtn(3) && !grounded;
    if (diving) p.dy += P8_F(DIVE_GRAVITY);
    p.dy = p8_mid(-P8_F(MAX_FALL), p.dy, diving ? P8_F(DIVE_MAX) : P8_F(MAX_FALL));

    if (p.stun > 0) {
        p.stun -= P8_ONE;
        p.dx = 0;
        p.dy = P8_F(0.25);
    }

    x_before = p.x;
    move_x(p.dx + p.kx);
    p.kx = fmul_(p.kx, P8_F(0.9));
    move_y(p.dy);
    p.moved = p8_abs(p.x - x_before);

    if (p.y < P8_F(8)) {
        p.y = P8_F(8);
        if (p.dy < 0) { p.dy = 0; p.yr = 0; }
    }
    p.x = fmod_floor_(p.x, MAP_W);
    cam_x = fmod_floor_(p.x - P8_F(64), MAP_W);

    check_flower_bump();
    check_pollen_pickup();
    collect_loose_pollen();
    update_followers();
    update_enemies();
    check_enemy_hit();
    enemy_hits_pollen();
    check_hive_dropoff();
    update_butterflies();
    update_frogs();
    update_hummingbird();

    if (!is_grounded()) {
        wing_timer += 1;
        if (wing_timer > 5) {
            wing_timer = 0;
            wing_frame = 1 - wing_frame;
        }
    } else {
        wing_frame = 0;
    }
    if (is_grounded() && p.moved > 0) {
        run_timer += p.moved;
        if (run_timer >= P8_F(8)) {
            run_timer = 0;
            run_frame = 1 - run_frame;
        }
    } else {
        run_timer = 0;
        run_frame = 0;
    }
    check_exit();
}

void game_update(void)
{
    p8_frame_start();                     /* btnp() edges for this tick */
    p8s_tick(); p8s_tick(); p8s_tick(); p8s_tick();   /* 4 x 1/120 s per 30 Hz tick */
    /* idle_t = btn0() > 0 and 0 or min(idle_t + 1, 32000) */
    if (gbtn0()) idle_t = 0;
    else if (idle_t < 32000) idle_t++;

    if (game_mode == MODE_TITLE) { update_title(); return; }
    if (game_mode == MODE_ENTRY) { update_entry(); return; }
    if (!atr_active && idle_t > ATR_GONE) { abandon(); return; }
    if (game_mode == MODE_DAY) { update_day(); return; }
    if (atr_active) {                     /* line 674-686 */
        if (gbtn0()) {
            end_attract();
            game_mode = MODE_PLAY;
            new_run();
            return;
        }
        if (atr_c > 0) {
            atr_c--;
            return;
        }
        atr_i++;
        if (atr_i > atr_len || game_over || level_complete) {
            end_attract();
            return;
        }
        atr_buttons = atr_tape[atr_i - 1] - '0';
    }

    if (game_over || level_complete) {          /* line 687 */
        if (flash_timer < 32000) flash_timer++;
        if (level_complete) {
            if (tally_shown < tally_total && flash_timer % TALLY_GAP == 0) {
                tally_shown++;
                snd_sfx(17, 3);                 /* snd_blip */
            }
        } else if (flash_timer > ATR_OVER) {
            abandon();
            return;
        }
        if (advance()) {
            if (tally_shown < tally_total) tally_shown = tally_total;
            else if (level_complete) next_stage();
            else abandon();
        }
        return;
    }

    play_update();
}

/* -------------------------------------------------------- init / API ------ */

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
    adv_lock = 1;
    idle_t = 0;
    nflowers = 0;
    nfollowers = 0;
    p.nsrc = -1;
    game_mode = MODE_TITLE;
    day_t = 0;
    day_name = day_tiers[5].name;
    day_mul = 0;
    day_k = 0;
    hs_show = 0;
    atr_active = 0;
    atr_c = 0;
    atr_i = 0;
    atr_n = 0;
    atr_buttons = 0;
    atr_tape = 0;
    atr_len = 0;
    raw_buttons = 0;
    entry.active = 0;
    hurry_sting = 0;
    p8s_init();

    if (force_level >= 1 && force_level <= 4)
        game_lvl = force_level;
    else
        game_lvl = 1 + p8_rndi(4);
    hill_col = S(lv_sky[game_lvl - 1], 16);
    cloud_col = S(lv_sky[game_lvl - 1], 17);
    wing_col = S(lv_sky[game_lvl - 1], 22);
    (void)dk_; (void)rk_; (void)e0_;
}

void game_set_buttons(uint32_t mask)
{
    raw_buttons = mask;
    p8_set_buttons(mask);
}

void game_debug_start_level(int lvl)
{
    if (lvl < 1) lvl = 1;
    if (lvl > 4) lvl = 4;
    game_mode = MODE_PLAY;
    game_lvl = lvl;
    day = 1;
    time_fx = 0;
    adv_lock = 1;
    start_stage();
}

void game_draw(void)
{
    static int last_mode = -1;
    hi_dirty_reset();
    if (game_mode != last_mode) {
        last_mode = game_mode;
        hi_screens_reset();
    }
    if (game_mode == MODE_TITLE)
        draw_title();
    else if (game_mode == MODE_ENTRY)
        draw_entry();
    else if (game_mode == MODE_DAY)
        draw_day();
    else
        draw_play();
}

int game_hires_active(void)
{
    return game_mode != MODE_PLAY;
}

void game_debug(GameDebug *d)
{
    int i;
    d->mode = game_mode;
    d->lvl = game_lvl;
    d->px = p8_flr(p.x);
    d->py = p8_flr(p.y);
    d->grounded = is_grounded();
    d->stun = p8_flr(p.stun);
    d->nectar = p.nectar;
    d->nfollowers = nfollowers;
    d->carried = carried_count();
    d->nfresh = d->nspent = d->nready = 0;
    for (i = 0; i < nflowers; i++) {
        if (flowers[i].state == FLOWER_FRESH) d->nfresh++;
        else if (flowers[i].state == FLOWER_SPENT) d->nspent++;
        else d->nready++;
    }
    d->banked = banked;
    d->nectars_done = nectars_done;
    d->score = score;
    d->score_hi = score_hi;
    d->exit_open = exit_open;
    d->level_complete = level_complete;
    d->game_over = game_over;
    d->tally_shown = tally_shown;
    d->tally_total = tally_total;
    d->time_s = p8_flr(time_fx);
    d->card = card;
    d->nenemies = nenemies;
    d->nfrogs = nfrogs;
    d->ncocoons = ncocoons;
    d->nopen = 0;
    for (i = 0; i < ncocoons; i++) if (cocoons[i].open) d->nopen++;
    d->hum_on = hum_on;
    d->hum_x = hum_on ? p8_flr(hum.x) : -1;
    d->hum_cd = hum_on ? p8_flr(hum.cd) : 0;
    d->spawn_flash = spawn_flash;
    d->day_t = day_t;
    d->hs_show = hs_show;
    d->atr = atr_active;
    d->atr_c = atr_c;
    d->atr_i = atr_i;
    d->atr_buttons = atr_buttons;
    d->entry_rank = entry.active ? entry.rank : 0;
    d->entry_slot = entry.active ? entry.slot : 0;
}
