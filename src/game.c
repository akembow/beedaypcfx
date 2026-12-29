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

#define POLLEN_PER_FLOWER 8
#define CARRY_LIMIT       8
#define NECTAR_COST       10
#define NECTAR_VALUE      10000
#define NECTAR_DRAG       0.7
#define PAY_BASE          10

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

/* medals (line 76): {time limit, colour, bonus(k), name} */
typedef struct { int t, col, bonus; const char *name; } Medal;
static const Medal medals[4] = {
    { 30, 7, 75, "platinum" },
    { 60, 10, 30, "gold" },
    { 100, 12, 18, "silver" },
    { 140, 4, 9, "bronze" },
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

static int idle_t;
static p8fix dk_, rk_;      /* apply_day results, used from v3 */
static int e0_;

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
        if (!followers[i].loose) n++;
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

static void del_follower(int i)
{
    memmove(&followers[i], &followers[i + 1],
            (size_t)(nfollowers - 1 - i) * sizeof(Follower));
    nfollowers--;
}

static int add_follower(void)
{
    if (nfollowers >= MAX_FOLLOWERS) return -1;
    memset(&followers[nfollowers], 0, sizeof(Follower));
    followers[nfollowers].src = -1;
    followers[nfollowers].col = -1;
    return nfollowers++;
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
        /* sfx(snd_mercy), play_music(hurry_pattern), hurry_sting: v5 */
    }
}

static void bump_flower(Flower *f)    /* line 328 */
{
    int key = f->tx + f->ty * 128;
    if (f->state == FLOWER_FRESH) {
        f->state = FLOWER_SPENT;
        p8_mset(f->tx, f->ty, f->col + 1);
        spawn_pollen_burst(f->tx * 8 + 4, f->ty * 8 + 4, key, f->col);
    } else if (f->state == FLOWER_READY) {
        if (!p.nectar && carried_count() == 0) {
            p.nectar = 1;
            p.nsrc = (int)(f - flowers);
            f->state = FLOWER_SPENT;
            f->filled = 0;
        } else {
            f->deny = 12;
        }
    } else {
        int room = NECTAR_COST - f->filled;
        int n = 0, blocked = 0, i = 0;
        while (i < nfollowers) {
            Follower *fl = &followers[i];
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
            if (f->filled >= NECTAR_COST) f->state = FLOWER_READY;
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
        if (f->loose && f->floating) {
            if (f->pickup_delay > 0) {
                f->pickup_delay--;
            } else if (count < CARRY_LIMIT && !p.nectar) {
                if (near_(p.x, p.y, f->x, f->y, 6)) {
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
    if (delivered > 0) hive_haul = 90;
    if (p.nectar) {
        p.nectar = 0;
        nectars_done += 1;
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
        int w = 0, r;
        for (r = 0; r < nfollowers; r++)
            if (followers[r].loose) {
                if (w != r) followers[w] = followers[r];
                w++;
            }
        nfollowers = w;
    }
}

static void try_hive(int tx, int ty)  /* line 995 */
{
    if (p8_fget(p8_mget(tx, ty), 2)) deliver_pollen();
}

static void check_hive_dropoff(void) { each_corner(try_hive); }   /* line 989 */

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
    dk_ = fdiv_(p8_int(4 + d), p8_int(5));
    rk_ = fdiv_(p8_int(9 + d), p8_int(10));
    e0_ = 3 + d;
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
        /* cart: lvl, mode, day_t = 1, "day", 0 and shows the day summary (v4).
         * v2 placeholder: wrap into the next day and play on. */
        game_lvl = 1;
        day += 1;
        day_nectars = 0;
        day_max = 0;
        start_stage();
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

    /* v3: cocoons, frogs, hummingbird, enemies */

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
    cam_x = 0;
    pay_pop.v = 0; pay_pop.t = 0; pay_pop.x = 0; pay_pop.y = 0;
    pay_pop.s[0] = 0; pay_pop.c = 0;
    banked = 0; exit_open = 0; exit_flash = 0;
    hop_grace = 0; jet_held = 0;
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
    /* sfx(-1, fanfare_chan); play_music(music_theme); menuitem: v4/v5 */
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
    return p8_btn(4) || p8_btn(5);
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

static void abandon(void)             /* v2 placeholder for abandon() line 1414 */
{
    /* cart: hs_rank -> start_entry() (v4) else end_attract() -> attract tape.
     * v2: go straight back to the title. */
    game_mode = MODE_TITLE;
    title_t = 0;
    adv_lock = 1;
    title_sky();
}

static void update_title(void)        /* line 1425 */
{
    title_t += TICK_1_30;
    if (advance()) {
        game_mode = MODE_PLAY;
        new_run();
    }
    /* v4: attract mode timer branch */
}

/* --------------------------------------------------------- play update ---- */

static void play_update(void)         /* _update play body, line 709 */
{
    p8fix boost, current_speed, x_before;
    int grounded, fly, diving;

    if (time_fx < P8_F(9999)) time_fx += TICK_1_30;
    if (card > 0) card--;
    /* v3: escalate(); v5: update_sound() */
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
    if (p8_btn(0)) { p.dx = -current_speed; p.facing_left = 1; }
    if (p8_btn(1)) { p.dx = current_speed; p.facing_left = 0; }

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

    diving = p8_btn(3) && !grounded;
    if (diving) p.dy += P8_F(DIVE_GRAVITY);
    p.dy = p8_mid(-P8_F(MAX_FALL), p.dy, diving ? P8_F(DIVE_MAX) : P8_F(MAX_FALL));

    if (p.stun > 0) {
        p.stun--;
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
    /* v3: update_enemies, check_enemy_hit, enemy_hits_pollen */
    check_hive_dropoff();
    /* v3: update_butterflies, update_frogs, update_hummingbird */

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
    /* idle_t = btn0() > 0 and 0 or min(idle_t + 1, 32000) */
    if (p8_btn(-1)) idle_t = 0;
    else if (idle_t < 32000) idle_t++;

    if (game_mode == MODE_TITLE) { update_title(); return; }

    if (game_over || level_complete) {          /* line 687 */
        if (flash_timer < 32000) flash_timer++;
        if (level_complete) {
            if (tally_shown < tally_total && flash_timer % TALLY_GAP == 0) {
                tally_shown++;
                /* sfx(snd_blip, sfx_chan): v5 */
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
    p8_set_buttons(mask);
}

void game_draw(void)
{
    if (game_mode == MODE_TITLE)
        draw_title();
    else
        draw_play();
}

void game_debug(GameDebug *d)
{
    int i;
    d->mode = game_mode;
    d->lvl = game_lvl;
    d->px = p8_flr(p.x);
    d->py = p8_flr(p.y);
    d->grounded = is_grounded();
    d->stun = p.stun;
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
}
