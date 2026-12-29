/* p8.c - portable PICO-8 runtime subset for the BEE DAY PC-FX port. */
#include "p8.h"
#include "p8_font.h"
#include "p8_assets.h"

#include <string.h>

#include "p8_sin_table.inc"

/* 4-byte aligned so fill_span / upload_screen can use 32-bit word accesses. */
typedef uint32_t u32_alias __attribute__((may_alias));
uint8_t p8_screen[P8_SCREEN_W * P8_SCREEN_H] __attribute__((aligned(4)));
uint8_t p8_map[P8_MAP_W * P8_MAP_H];

static uint8_t draw_pal[16];
static uint16_t fill_pat;
static uint8_t fill_on;
static uint32_t rng_state = 0x9e3779b9u;
static uint32_t buttons;

/* Expanded 128x128 sprite sheet (one byte per pixel) and a small integer
 * square-root table for circle fills (radii up to 62 in this game).
 * Both are rebuilt in p8_init(): the sheet avoids nibble unpacking on every
 * sprite pixel and the table removes the 64-bit sqrt loop from circfill,
 * which together dominate the V810 frame time. */
static uint8_t s_px[P8_SCREEN_W * P8_SCREEN_H];
#define SQRT_TAB_N 4096
static uint8_t s_sqrt[SQRT_TAB_N];

/* Baked 8x8 sprites for the common identity-palette case: two 32-bit pixel
 * words and two opacity-mask words per sprite row, so blit_tile can blend a
 * whole row with two word read-modify-writes. Built in p8_init(). */
static uint32_t bake_px[256][8][2];
static uint32_t bake_msk[256][8][2];
static uint8_t pal_dirty;            /* draw_pal is not the identity */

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

/* Solid horizontal run [x0, x1] on row y, word stores for the aligned body. */
static void fill_span(int y, int x0, int x1, uint8_t c)
{
    uint8_t *row = &p8_screen[y << 7];
    int n;
    if (x0 < 0) x0 = 0;
    if (x1 > P8_SCREEN_W - 1) x1 = P8_SCREEN_W - 1;
    if (x0 > x1) return;
    n = x1 - x0 + 1;
    while (n && (x0 & 3)) { row[x0++] = c; n--; }
    if (n >= 4) {
        uint32_t w = (uint32_t)c * 0x01010101u;
        u32_alias *wp = (u32_alias *)&row[x0];
        while (n >= 16) { wp[0] = w; wp[1] = w; wp[2] = w; wp[3] = w; wp += 4; n -= 16; }
        while (n >= 4) { *wp++ = w; n -= 4; }
        x0 = (int)((uint8_t *)wp - row);
    }
    while (n--) row[x0++] = c;
}

/* Blit one 8x8 sprite (colour 0 transparent, draw palette applied). */
static void blit_tile(int n, int dx0, int dy0)
{
    int base_x = (n & 15) * 8;
    int base_y = (n >> 4) * 8;
    int y;
    if (dx0 <= -8 || dx0 >= P8_SCREEN_W) return;
    if (dy0 <= -8 || dy0 >= P8_SCREEN_H) return;
    if (dx0 >= 0 && dx0 <= P8_SCREEN_W - 8 && dy0 >= 0 && dy0 <= P8_SCREEN_H - 8) {
        /* The baked word blend writes 32-bit values to &p8_screen[row+dx0],
         * which the V810 only accepts when dx0 is word-aligned. Map tiles sit
         * at -cam_x + 8*cx, so dx0 % 4 follows cam_x % 4: every other camera
         * position is unaligned and must take the byte path. */
        if (!pal_dirty && (dx0 & 3) == 0) {
            int n8 = n & 255;
            for (y = 0; y < 8; y++) {
                const uint32_t *px = bake_px[n8][y];
                const uint32_t *mk = bake_msk[n8][y];
                u32_alias *d = (u32_alias *)&p8_screen[((dy0 + y) << 7) + dx0];
                d[0] = (d[0] & ~mk[0]) | (px[0] & mk[0]);
                d[1] = (d[1] & ~mk[1]) | (px[1] & mk[1]);
            }
            return;
        }
        for (y = 0; y < 8; y++) {
            const uint8_t *src = &s_px[((base_y + y) << 7) + base_x];
            uint8_t *dst = &p8_screen[((dy0 + y) << 7) + dx0];
            int x;
            for (x = 0; x < 8; x++) {
                uint8_t c = src[x];
                if (c) dst[x] = draw_pal[c];
            }
        }
        return;
    }
    for (y = 0; y < 8; y++) {
        int dy = dy0 + y;
        const uint8_t *src;
        uint8_t *dst;
        int x;
        if ((unsigned)dy >= P8_SCREEN_H) continue;
        src = &s_px[((base_y + y) << 7) + base_x];
        dst = &p8_screen[dy << 7];
        for (x = 0; x < 8; x++) {
            int sx = dx0 + x;
            uint8_t c;
            if ((unsigned)sx >= P8_SCREEN_W) continue;
            c = src[x];
            if (c) dst[sx] = draw_pal[c];
        }
    }
}

/* ---------------------------------------------------------- lifecycle ---- */

void p8_init(void)
{
    memset(p8_screen, 0, sizeof(p8_screen));
    /* PICO-8 powers up with the cartridge map in 0x2000-0x2FFF: rows 0..15
     * hold the first map half, rows 16..31 the second. Level loads reload
     * only the first half; rows 16..31 stay as loaded here (see
     * docs/PICO8_COMPAT.md, "map RAM"). */
    memcpy(p8_map, p8_levels[0], P8_LEVEL_BYTES);
    memcpy(p8_map + P8_LEVEL_BYTES, p8_levels[1], P8_LEVEL_BYTES);
    buttons = 0;
    {
        int i, r = 0;
        for (i = 0; i < SQRT_TAB_N; i++) {
            while ((r + 1) * (r + 1) <= i) r++;
            s_sqrt[i] = (uint8_t)r;
        }
        for (i = 0; i < P8_GFX_H; i++) {
            int x;
            for (x = 0; x < P8_GFX_W; x++)
                s_px[i * P8_GFX_W + x] = p8_gfx_pixel(x, i);
        }
        /* baked sprites (identity palette) */
        {
            int n;
            for (n = 0; n < 256; n++) {
                int bx = (n & 15) * 8;
                int by = (n >> 4) * 8;
                for (i = 0; i < 8; i++) {
                    int x;
                    bake_px[n][i][0] = bake_px[n][i][1] = 0;
                    bake_msk[n][i][0] = bake_msk[n][i][1] = 0;
                    for (x = 0; x < 8; x++) {
                        uint8_t c = s_px[((by + i) << 7) + bx + x];
                        if (c) {
                            int w = x >> 2, sh = (x & 3) * 8;
                            bake_px[n][i][w] |= (uint32_t)c << sh;
                            bake_msk[n][i][w] |= (uint32_t)0xFFu << sh;
                        }
                    }
                }
            }
        }
    }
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
    if (a >= 0 && a < 16) {
        int i;
        draw_pal[a] = (uint8_t)(b & 15);
        pal_dirty = 0;
        for (i = 0; i < 16; i++)
            if (draw_pal[i] != (uint8_t)i) { pal_dirty = 1; break; }
    }
}

void p8_pal_reset(void)
{
    int i;
    for (i = 0; i < 16; i++) draw_pal[i] = (uint8_t)i;
    pal_dirty = 0;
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
    if (!fill_on) {
        uint8_t c = map_colour(col & 15);
        for (y = iy0; y <= iy1; y++) fill_span(y, ix0, ix1, c);
        return;
    }
    if ((col & 0xF0) && (ix0 & 3) == 0) {
        /* Two-colour fill pattern: every row is periodic with period 4 px
         * (one 32-bit word), the pattern row selected by y & 3. */
        int hi = (col >> 4) & 15, lo = col & 15;
        for (y = iy0; y <= iy1; y++) {
            unsigned pr = (fill_pat >> (12 - 4 * (y & 3))) & 15u;
            uint8_t c0 = map_colour((pr & 8u) ? hi : lo);
            uint8_t c1 = map_colour((pr & 4u) ? hi : lo);
            uint8_t c2 = map_colour((pr & 2u) ? hi : lo);
            uint8_t c3 = map_colour((pr & 1u) ? hi : lo);
            uint32_t word = (uint32_t)c0 | ((uint32_t)c1 << 8)
                            | ((uint32_t)c2 << 16) | ((uint32_t)c3 << 24);
            uint8_t *row = &p8_screen[y << 7];
            x = ix0;
            while (x + 3 <= ix1) { *(u32_alias *)&row[x] = word; x += 4; }
            while (x <= ix1) { plot(x, y, col); x++; }
        }
        return;
    }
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
    int dy, dy0, dy1;
    if (ri < 0) return;
    dy0 = -ri;
    dy1 = ri;
    if (cy + dy0 < 0) dy0 = -cy;
    if (cy + dy1 >= P8_SCREEN_H) dy1 = P8_SCREEN_H - 1 - cy;
    if (!fill_on) {
        uint8_t c = map_colour(col & 15);
        for (dy = dy0; dy <= dy1; dy++) {
            int rem = ri * ri - dy * dy;
            int hw = rem > 0 ? (rem < SQRT_TAB_N ? s_sqrt[rem] : isqrt64((uint64_t)rem)) : 0;
            fill_span(cy + dy, cx - hw, cx + hw, c);
        }
        return;
    }
    for (dy = dy0; dy <= dy1; dy++) {
        int rem = ri * ri - dy * dy;
        int hw = rem > 0 ? (rem < SQRT_TAB_N ? s_sqrt[rem] : isqrt64((uint64_t)rem)) : 0;
        int dx;
        for (dx = -hw; dx <= hw; dx++)
            plot(cx + dx, cy + dy, col);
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

static p8fix last_line_x, last_line_y;

void p8_line(p8fix x0, p8fix y0, p8fix x1, p8fix y1, int col)
{
    int ax = p8_flr(x0), ay = p8_flr(y0);
    int bx = p8_flr(x1), by = p8_flr(y1);
    int dx = bx - ax, dy = by - ay;
    int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int err;
    last_line_x = x1;
    last_line_y = y1;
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

void p8_line_chain(p8fix x0, p8fix y0, int col)
{
    p8_line(x0, y0, last_line_x, last_line_y, col);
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
    if (w == 1 && h == 1 && !flip_x && !flip_y) {
        blit_tile(n & 255, dx0, dy0);
        return;
    }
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
    int16_t umap[P8_SCREEN_W * 2];
    int i, j;
    if (sw <= 0 || sh <= 0 || idw <= 0 || idh <= 0) return;
    if (idw > (int)(sizeof(umap) / sizeof(umap[0])))
        idw = (int)(sizeof(umap) / sizeof(umap[0]));
    /* column lookup once per call (no per-pixel divisions) */
    for (i = 0; i < idw; i++) {
        int u = (i * sw) / idw;
        if (flip_x) u = sw - 1 - u;
        umap[i] = (int16_t)((sx + u) & 127);
    }
    for (j = 0; j < idh; j++) {
        int v = (j * sh) / idh;
        int yy = ddy + j;
        const uint8_t *srcrow;
        uint8_t *dstrow;
        if ((unsigned)yy >= P8_SCREEN_H) continue;
        if (flip_y) v = sh - 1 - v;
        srcrow = &s_px[((sy + v) & 127) << 7];
        dstrow = &p8_screen[yy << 7];
        for (i = 0; i < idw; i++) {
            int xx = ddx + i;
            uint8_t c;
            if ((unsigned)xx >= P8_SCREEN_W) continue;
            c = srcrow[umap[i]];
            if (c) dstrow[xx] = map_colour(c);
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
    uint8_t cc = map_colour(col & 15);
    for (;;) {
        int gx, gy;
        s = text_glyph(s, &g, &wide, &tall, &adv);
        if (g < 0) break;
        if (px + 8 > 0 && px < P8_SCREEN_W) {
            int hs = wide ? 2 : 1, vs = tall ? 2 : 1;
            for (gy = 0; gy < P8_FONT_ROWS; gy++) {
                uint8_t bits = p8_font[g][gy];
                int by;
                if (!bits) continue;
                for (by = 0; by < vs; by++) {
                    int yy = py + gy * vs + by;
                    uint8_t *dst;
                    int bx = 0;
                    if ((unsigned)yy >= P8_SCREEN_H) continue;
                    dst = &p8_screen[yy << 7];
                    for (gx = 0; gx < 3; gx++) {
                        if (bits & (4u >> gx)) {
                            int sx = px + bx, k;
                            for (k = 0; k < hs; k++, sx++)
                                if ((unsigned)sx < P8_SCREEN_W) dst[sx] = cc;
                        }
                        bx += hs;
                    }
                }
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
    if ((unsigned)tx >= P8_MAP_W || (unsigned)ty >= P8_MAP_H) return 0;
    return p8_map[ty * P8_MAP_W + tx];
}

void p8_mset(int tx, int ty, int tile)
{
    if ((unsigned)tx >= P8_MAP_W || (unsigned)ty >= P8_MAP_H) return;
    p8_map[ty * P8_MAP_W + tx] = (uint8_t)tile;
}

void p8_set_buttons(uint32_t mask)
{
    buttons = mask;
}

int p8_btn(int i)
{
    if (i < 0) return buttons != 0;
    return (int)((buttons >> (unsigned)i) & 1u);
}

static uint32_t buttons_last, buttons_edge;

void p8_frame_start(void)
{
    buttons_edge = buttons & ~buttons_last;
    buttons_last = buttons;
}

int p8_btnp(int i)
{
    if (i < 0) return buttons_edge != 0;
    return (int)((buttons_edge >> (unsigned)i) & 1u);
}

/* cartdata: 32 16-bit slots in RAM (persistence is a v4.x/v6 topic). */
static int32_t cart_ram[32];

int32_t p8_dget(int i)
{
    if ((unsigned)i >= 32u) return 0;
    return cart_ram[i];
}

void p8_dset(int i, int32_t v)
{
    if ((unsigned)i < 32u) cart_ram[i] = v;
}

void p8_draw_map(int celx, int cely, p8fix sx, p8fix sy, int celw, int celh)
{
    int cx, cy;
    int sx0 = p8_flr(sx), sy0 = p8_flr(sy);
    for (cx = 0; cx < celw; cx++) {
        int x = sx0 + cx * 8;
        if (x <= -8 || x >= P8_SCREEN_W) continue;
        for (cy = 0; cy < celh; cy++) {
            int tile = p8_mget(celx + cx, cely + cy);
            if (tile)
                blit_tile(tile, x, sy0 + cy * 8);
        }
    }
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
