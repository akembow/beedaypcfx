/* p8.c - portable PICO-8 runtime subset for the BEE DAY PC-FX port. */
#include "p8.h"
#include "p8_font.h"
#include "p8_assets.h"

#include <string.h>

#include "p8_sin_table.inc"

uint8_t p8_screen[P8_SCREEN_W * P8_SCREEN_H];
uint8_t p8_map[P8_LEVEL_BYTES];

static uint8_t draw_pal[16];
static uint16_t fill_pat;
static uint8_t fill_on;
static uint32_t rng_state = 0x9e3779b9u;

/* ------------------------------------------------------------- helpers --- */

static int32_t isqrt64(uint64_t n)
{
    uint64_t res = 0;
    uint64_t bit = (uint64_t)1 << 62;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return (int32_t)res;
}

static inline uint8_t map_colour(int col)
{
    return draw_pal[(unsigned)col & 15u];
}

/* Draw one pixel with the current fill pattern / draw palette.
 * col may carry a second colour in its high nibble (PICO-8 two-colour fill,
 * e.g. 0xFE = colours 15 and 14). See docs/PICO8_COMPAT.md. */
static inline void plot(int x, int y, int col)
{
    uint8_t c;
    if ((unsigned)x >= P8_SCREEN_W || (unsigned)y >= P8_SCREEN_H) return;
    if (fill_on) {
        unsigned bit = 15u - (unsigned)(((y & 3) << 2) | (x & 3));
        int hi = (col >> 4) & 15;
        int lo = col & 15;
        if (col & 0xF0) {
            c = (fill_pat & (1u << bit)) ? (uint8_t)hi : (uint8_t)lo;
        } else {
            if (!(fill_pat & (1u << bit))) return;
            c = (uint8_t)lo;
        }
    } else {
        c = (uint8_t)(col & 15);
    }
    p8_screen[(y << 7) + x] = map_colour(c);
}

static inline void plot_raw(int x, int y, int col)
{
    if ((unsigned)x >= P8_SCREEN_W || (unsigned)y >= P8_SCREEN_H) return;
    p8_screen[(y << 7) + x] = map_colour(col);
}

/* ---------------------------------------------------------- lifecycle ---- */

void p8_init(void)
{
    memset(p8_screen, 0, sizeof(p8_screen));
    memset(p8_map, 0, sizeof(p8_map));
    p8_pal_reset();
    fill_on = 0;
    fill_pat = 0;
    rng_state = 0x9e3779b9u;
}

void p8_cls(void)
{
    memset(p8_screen, 0, sizeof(p8_screen));
}

void p8_fillp(int32_t p)
{
    fill_pat = (uint16_t)(p & 0xFFFF);
    fill_on = fill_pat != 0;
}

void p8_pal(int a, int b)
{
    if (a >= 0 && a < 16) draw_pal[a] = (uint8_t)(b & 15);
}

void p8_pal_reset(void)
{
    int i;
    for (i = 0; i < 16; i++) draw_pal[i] = (uint8_t)i;
}

/* --------------------------------------------------------- primitives ---- */

void p8_pset(p8fix x, p8fix y, int col)
{
    plot(p8_flr(x), p8_flr(y), col);
}

void p8_rectfill(p8fix x0, p8fix y0, p8fix x1, p8fix y1, int col)
{
    int ix0 = p8_flr(x0), iy0 = p8_flr(y0);
    int ix1 = p8_flr(x1), iy1 = p8_flr(y1);
    int x, y, t;
    if (ix0 > ix1) { t = ix0; ix0 = ix1; ix1 = t; }
    if (iy0 > iy1) { t = iy0; iy0 = iy1; iy1 = t; }
    if (ix1 < 0 || iy1 < 0 || ix0 >= P8_SCREEN_W || iy0 >= P8_SCREEN_H) return;
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 >= P8_SCREEN_W) ix1 = P8_SCREEN_W - 1;
    if (iy1 >= P8_SCREEN_H) iy1 = P8_SCREEN_H - 1;
    for (y = iy0; y <= iy1; y++)
        for (x = ix0; x <= ix1; x++)
            plot(x, y, col);
}

void p8_rect(p8fix x0, p8fix y0, p8fix x1, p8fix y1, int col)
{
    int ix0 = p8_flr(x0), iy0 = p8_flr(y0);
    int ix1 = p8_flr(x1), iy1 = p8_flr(y1);
    int x, y, t;
    if (ix0 > ix1) { t = ix0; ix0 = ix1; ix1 = t; }
    if (iy0 > iy1) { t = iy0; iy0 = iy1; iy1 = t; }
    for (x = ix0; x <= ix1; x++) { plot(x, iy0, col); plot(x, iy1, col); }
    for (y = iy0; y <= iy1; y++) { plot(ix0, y, col); plot(ix1, y, col); }
}

void p8_circfill(p8fix x, p8fix y, p8fix r, int col)
{
    int cx = p8_flr(x), cy = p8_flr(y);
    int ri = p8_flr(r);
    int dy, dx;
    if (ri < 0) return;
    for (dy = -ri; dy <= ri; dy++) {
        int yy = cy + dy;
        int rem = ri * ri - dy * dy;
        int hw = rem > 0 ? isqrt64((uint64_t)rem) : 0;
        if ((unsigned)yy >= P8_SCREEN_H) continue;
        for (dx = -hw; dx <= hw; dx++)
            plot(cx + dx, yy, col);
    }
}

void p8_circ(p8fix x, p8fix y, p8fix r, int col)
{
    int cx = p8_flr(x), cy = p8_flr(y);
    int ri = p8_flr(r);
    int dx = ri, dy = 0, err;
    if (ri < 0) return;
    err = 1 - ri;
    while (dx >= dy) {
        plot(cx + dx, cy + dy, col); plot(cx + dy, cy + dx, col);
        plot(cx - dy, cy + dx, col); plot(cx - dx, cy + dy, col);
        plot(cx - dx, cy - dy, col); plot(cx - dy, cy - dx, col);
        plot(cx + dy, cy - dx, col); plot(cx + dx, cy - dy, col);
        dy++;
        if (err < 0) {
            err += 2 * dy + 1;
        } else {
            dx--;
            err += 2 * (dy - dx) + 1;
        }
    }
}

void p8_line(p8fix x0, p8fix y0, p8fix x1, p8fix y1, int col)
{
    int ax = p8_flr(x0), ay = p8_flr(y0);
    int bx = p8_flr(x1), by = p8_flr(y1);
    int dx = bx - ax, dy = by - ay;
    int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int err;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    err = dx - dy;
    for (;;) {
        plot(ax, ay, col);
        if (ax == bx && ay == by) break;
        if (2 * err >= -dy) { err -= dy; ax += sx; }
        if (2 * err <= dx) { err += dx; ay += sy; }
    }
}

/* ------------------------------------------------------------ sprites --- */

static void blit_sheet_pixel(int sx, int sy, int dx, int dy, int flip_x, int flip_y)
{
    int c;
    if ((unsigned)dx >= P8_SCREEN_W || (unsigned)dy >= P8_SCREEN_H) return;
    (void)flip_x; (void)flip_y;
    c = p8_gfx_pixel(sx, sy);
    if (c == 0) return;                     /* PICO-8 default: colour 0 transparent */
    p8_screen[(dy << 7) + dx] = map_colour(c);
}

void p8_spr(int n, p8fix x, p8fix y, int w, int h, int flip_x, int flip_y)
{
    int base_x = (n & 15) * 8;
    int base_y = (n >> 4) * 8;
    int dx0 = p8_flr(x), dy0 = p8_flr(y);
    int pw = w * 8, ph = h * 8;
    int px, py;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    for (py = 0; py < ph; py++) {
        int sy = base_y + (flip_y ? (ph - 1 - py) : py);
        for (px = 0; px < pw; px++) {
            int sx = base_x + (flip_x ? (pw - 1 - px) : px);
            blit_sheet_pixel(sx & 127, sy & 127, dx0 + px, dy0 + py, 0, 0);
        }
    }
}

void p8_sspr(int sx, int sy, int sw, int sh,
             p8fix dx, p8fix dy, p8fix dw, p8fix dh,
             int flip_x, int flip_y)
{
    int ddx = p8_flr(dx), ddy = p8_flr(dy);
    int idw = p8_flr(dw), idh = p8_flr(dh);
    int i, j;
    if (sw <= 0 || sh <= 0 || idw <= 0 || idh <= 0) return;
    for (j = 0; j < idh; j++) {
        int v = (int)(((int32_t)j * sh) / idh);
        if ((unsigned)(ddy + j) >= P8_SCREEN_H) continue;
        if (flip_y) v = sh - 1 - v;
        for (i = 0; i < idw; i++) {
            int u = (int)(((int32_t)i * sw) / idw);
            if (flip_x) u = sw - 1 - u;
            if ((unsigned)(ddx + i) >= P8_SCREEN_W) continue;
            {
                int c = p8_gfx_pixel((sx + u) & 127, (sy + v) & 127);
                if (c == 0) continue;
                p8_screen[((ddy + j) << 7) + (ddx + i)] = map_colour(c);
            }
        }
    }
}

/* --------------------------------------------------------------- text --- */

/* Parse "\^x" P8SCII control codes written as '^' + letter in C strings. */
static const char *text_glyph(const char *s, int *glyph, int *wide, int *tall, int *adv)
{
    for (;;) {
        unsigned char ch = (unsigned char)*s;
        if (ch == 0) { *glyph = -1; return s; }
        if (ch == '^' && s[1]) {
            char k = s[1];
            if (k == 'w') { *wide = !*wide; s += 2; continue; }
            if (k == 't') { *tall = !*tall; s += 2; continue; }
            s += 2;
            continue;
        }
        s++;
        *adv = (*wide ? 8 : 4);
        if (ch >= P8_FONT_FIRST && ch <= P8_FONT_LAST) {
            *glyph = ch - P8_FONT_FIRST;
            return s;
        }
        *glyph = 0;  /* space for anything outside the table */
        return s;
    }
}

int p8_text_width(const char *s)
{
    int w = 0, wide = 0, tall = 0, adv, g;
    for (;;) {
        s = text_glyph(s, &g, &wide, &tall, &adv);
        if (g < 0) break;
        w += adv;
    }
    return w;
}

void p8_print(const char *s, p8fix x, p8fix y, int col)
{
    int px = p8_flr(x), py = p8_flr(y);
    int wide = 0, tall = 0, adv, g;
    int hs, vs;
    for (;;) {
        int gx, gy;
        s = text_glyph(s, &g, &wide, &tall, &adv);
        if (g < 0) break;
        hs = wide ? 2 : 1;
        vs = tall ? 2 : 1;
        for (gy = 0; gy < P8_FONT_ROWS; gy++) {
            uint8_t row = p8_font[g][gy];
            for (gx = 0; gx < 3; gx++) {
                int bx, by;
                if (!(row & (4u >> gx))) continue;
                for (by = 0; by < vs; by++)
                    for (bx = 0; bx < hs; bx++)
                        plot_raw(px + gx * hs + bx, py + gy * vs + by, col & 15);
            }
        }
        px += adv;
    }
}

/* ---------------------------------------------------------------- map --- */

static uint8_t rom_byte(int addr)
{
    if (addr < 0x2000) {
        int row = addr >> 6, col = addr & 63;
        return p8_gfx[row][col];
    }
    if (addr < 0x3000) {
        int off = addr - 0x2000;
        return off < 0x800 ? p8_levels[0][off] : p8_levels[1][off - 0x800];
    }
    return 0;
}

/* Mirrors PICO-8 reload(dst, src, len): copies cartridge bytes src..src+len
 * into RAM at dst. The cart only reloads the map at 0x2000, once per level. */
void p8_reload(uint16_t dst_addr, uint16_t src_addr, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        uint32_t d = (uint32_t)dst_addr + (uint32_t)i;
        if (d >= 0x2000u && d < 0x2800u)
            p8_map[d - 0x2000u] = rom_byte((int)src_addr + i);
    }
}

int p8_mget(int tx, int ty)
{
    if ((unsigned)tx >= P8_LEVEL_W || (unsigned)ty >= P8_LEVEL_H) return 0;
    return p8_map[ty * P8_LEVEL_W + tx];
}

void p8_mset(int tx, int ty, int tile)
{
    if ((unsigned)tx >= P8_LEVEL_W || (unsigned)ty >= P8_LEVEL_H) return;
    p8_map[ty * P8_LEVEL_W + tx] = (uint8_t)tile;
}

int p8_fget(int sprite, int flag)
{
    return (p8_gff[sprite & 255] >> flag) & 1;
}

/* --------------------------------------------------------- math / rng --- */

p8fix p8_sin(p8fix turns)
{
    unsigned idx = ((uint32_t)turns >> 8) & 255u;
    return (p8fix)p8_sin_tab[idx] << 1;
}

p8fix p8_cos(p8fix turns)
{
    return p8_sin(turns + (P8_ONE / 4));
}

p8fix p8_sqrt(p8fix v)
{
    if (v <= 0) return 0;
    return (p8fix)isqrt64((uint64_t)(uint32_t)v << 16);
}

static inline uint32_t rng_next(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x;
    return x;
}

void p8_srand(uint32_t seed)
{
    rng_state = seed ? seed : 0x9e3779b9u;
}

p8fix p8_rnd(p8fix n)
{
    uint32_t r = rng_next() >> 8;      /* 24 random bits */
    if (n <= 0) return 0;
    return (p8fix)(int32_t)(((uint64_t)r * (uint32_t)n) >> 24);
}

int32_t p8_rndi(int32_t n)
{
    uint32_t r = rng_next() >> 8;
    if (n <= 0) return 0;
    return (int32_t)(((uint64_t)r * (uint32_t)n) >> 24);
}
