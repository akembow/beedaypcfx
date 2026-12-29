/* game_internal.h - shared state between game.c (logic) and game_draw.c.
 *
 * The names, comments and 1-based table access mirror the Lua cartridge
 * (assets/source/bee.day.v16.p8). See docs/PORTING_NOTES.md.
 */
#ifndef GAME_INTERNAL_H
#define GAME_INTERNAL_H

#include "game.h"

#define MAX_FLOWERS   128
#define MAX_FOLLOWERS 160
#define MAX_RESULTS   8
#define MAX_ENEMIES   10
#define MAX_FROGS     10
#define MAX_COCOONS   8

#define FLOWER_FRESH 0
#define FLOWER_SPENT 1
#define FLOWER_READY 2

#define MODE_TITLE 0
#define MODE_PLAY  1
#define MODE_ENTRY 2
#define MODE_DAY   3

#define QUOTA         40
#define EXIT_TY       12
#define NECTAR_CREDIT 5
#define CARRY_LIMIT   8
#define POLLEN_PER_FLOWER 8
#define NECTAR_COST   10

/* Lua tables are 1-based in the cartridge; S(s, i) reads Lua element i. */
#define S(s, i) ((s)[(i) - 1])

typedef struct {
    uint8_t tx, ty;
    uint8_t state;      /* FLOWER_FRESH / SPENT / READY */
    uint8_t filled;     /* pollen stored in a spent flower (0..16) */
    uint8_t col;        /* tile index the flower was made from */
    uint8_t touching;   /* bee overlapped this flower last check */
    int16_t deny;       /* red blink timer */
} Flower;

typedef struct {
    p8fix x, y, dx, dy;
    int16_t pickup_delay;
    int16_t src;        /* source flower key, -1 = none */
    int8_t col;         /* species tile index, -1 = none */
    uint8_t loose;      /* not carried in the bee's chain */
    uint8_t floating;   /* loose and drifting (burst / scatter / hum drop) */
    uint8_t thief;      /* held by a butterfly (steals cannot re-steal) */
    uint8_t dead;       /* tombstone: slot is free (stable indices) */
} Follower;

typedef struct {
    p8fix x, y, y0;
    p8fix dx, amp, rate, phase;
} Enemy;

typedef struct {
    p8fix x, t, l, len, ux, uy;
    int st;             /* 0 idle, 1 wind-up, 2 tongue out */
} Frog;

typedef struct {
    p8fix x, y;
    int open;           /* 0 = cocoon, 1 = butterfly */
    p8fix flee, grace, run;
    int16_t held[CARRY_LIMIT];  /* follower slot indices */
    int nheld;
} Cocoon;

typedef struct {
    p8fix x, y, px, py, cd, sip;
    int touch;          /* h.touch latch */
    int fr;             /* facing right (sprite flip) */
    int tgt;            /* flower index, -1 = none */
    int has_tgt;
} Hum;

typedef struct {
    int v;
    int t;
    p8fix x, y;
    char s[10];
    int c;
} PayPop;

typedef struct {
    char text[32];
    int x;
    int col;
} ResultLine;

typedef struct {
    p8fix x, y, dx, dy, kx, xr, yr;
    int w, h;
    p8fix stun;
    p8fix moved;
    uint8_t facing_left;
    uint8_t nectar;
    int nsrc;           /* Flower index the carried nectar came from, -1 none */
} Player;

/* ---- shared state (defined in game.c) ---- */
extern Player p;

extern p8fix title_t;
extern p8fix cam_x, time_fx;
extern int hill_col, cloud_col, wing_col;   /* palette indices 0..15 */
extern p8fix cloud_x[12], cloud_y[12], cloud_r[12];
extern p8fix hill_x[6], hill_r[6];
extern p8fix landmark_x, landmark_r, landmark_y;
extern const int32_t lv_sky[4][23];
extern const int sky_y[8];
extern const char *const lv_name[4];
extern const int fill_px[4];

extern Flower flowers[MAX_FLOWERS];
extern int nflowers;
extern int16_t flower_ix[2048];
extern Follower followers[MAX_FOLLOWERS];
extern int nfollowers;
extern PayPop pay_pop;

extern Enemy enemies[MAX_ENEMIES];
extern int nenemies;
extern Frog frogs[MAX_FROGS];
extern int nfrogs;
extern Cocoon cocoons[MAX_COCOONS];
extern int ncocoons;
extern Hum hum;
extern int hum_on;
extern int spawn_flash;

extern int score, score_hi, day, day_nectars, day_max;
extern int nectars_done, max_nectars, total_pollen, banked;
extern int exit_open, exit_flash, exit_tx;
extern int level_complete, game_over, flash_timer;
extern int tally_shown, tally_total;
extern int hive_haul;
extern int wing_frame, wing_timer, run_frame, run_timer;
extern const char *medal_name;      /* NULL = no medal */
extern int medal_bonus;
extern int got_completion, every_drop;
extern p8fix final_time;
extern int card, hop_grace, jet_held, hit_cd;
extern int hurry;
extern p8fix hurry_at;
extern int adv_lock;

/* v4: day summary, high scores / name entry, attract mode */
extern int day_t;
extern const char *const day_lines[7];
extern const char *day_name;        /* day tier name (tier[3]) */
extern int day_mul;                 /* day tier multiplier (tier[2]) */
extern int day_k;                   /* day_nectars * day_mul (award_k input) */
extern int hs_show;                 /* title shows the high-score table */
extern int atr_active, atr_c, atr_i, atr_n;
extern const char *atr_tape;
extern int atr_len;

typedef struct {
    int active, rank, slot;
    int ch[3];                      /* 1..26 */
    int hi, lo;
    int t;
} Entry;
extern Entry entry;

int hs_rank(int hi, int lo);
void hs_insert(int rank, int hi, int lo, int a, int b, int c);
void hs_get(int i, int *hi, int *lo, int *a, int *b, int *c);

/* apply_day() knobs (line 184), fixed point except e0 */
extern p8fix dk_, rk_;
extern int e0_;
extern p8fix escalate_first, escalate_every, frog_wind, grudge;
extern p8fix bfly_spd, hum_spd, hum_cd, hum_sipt;

/* ---- helpers shared by logic and drawing ---- */
p8fix fmul_(p8fix a, p8fix b);
p8fix fmod_floor_(p8fix a, p8fix b);
p8fix fdiv_(p8fix a, p8fix b);

int medal_col(p8fix t);
p8fix wx(p8fix x);
p8fix spr3_x(p8fix x);
int is_grounded(void);

char *sb_str(char *d, const char *s);
char *sb_int(char *d, int v);
void fmt_score(char *out, int hi, int lo);
int result_lines_build(ResultLine *out);

/* ---- drawing entry points (game_draw.c) ---- */
void draw_title(void);
void draw_play(void);
void draw_entry(void);
void draw_day(void);
void draw_bd(void);

#endif /* GAME_INTERNAL_H */
