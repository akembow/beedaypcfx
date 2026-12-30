/* hires.c - native 256x240 4bpp canvas primitives (v7 hi-res screens).
 * Self-contained: does not touch p8_screen. V810-friendly: no variable
 * shifts (nibble/word assembly uses multiplies and constant selects). */
#include "hires.h"
#include "hires_font.h"
#include "p8_assets.h"

#include <string.h>

uint16_t hires_screen[HIRES_WORDS] __attribute__((aligned(4)));

int hi_dirty_y0 = HIRES_H, hi_dirty_y1 = -1;

void hi_dirty_reset(void)
{
    hi_dirty_y0 = HIRES_H;
    hi_dirty_y1 = -1;
}

void hi_mark(int y0, int y1)
{
    if (y0 < 0) y0 = 0;
    if (y1 >= HIRES_H) y1 = HIRES_H - 1;
    if (y0 > y1) return;
    if (y0 < hi_dirty_y0) hi_dirty_y0 = y0;
    if (y1 > hi_dirty_y1) hi_dirty_y1 = y1;
}

/* 4x4 ordered-dither patterns (Bayer); bit (row*4 + (3-col)) = dense cell. */
const uint16_t hi_dither[17] = {
    0x0000, 0x0008, 0x0208, 0x020a, 0x0a0a, 0x0a4a, 0x1a4a, 0x1a5a,
    0x5a5a, 0x5a5e, 0x5b5e, 0x5b5f, 0x5f5f, 0x5fdf, 0x7fdf, 0x7fff,
    0xffff,
};

static const uint16_t nib_mask[4] = { 0xf000, 0x0f00, 0x00f0, 0x000f };
static const uint16_t nib_mul[4]  = { 0x1000, 0x0100, 0x0010, 0x0001 };

/* Small solid-block patterns for the hi_fill fast path: for a block of width
 * w starting at x offset `off` (0..3), nibble value 1 over the pixels covered
 * in the first two words (A: hi 16 bits = word 0, lo 16 = word 1) and the
 * third word (B). Multiply by a colour to fill, by 15 for the write mask. */
static const uint32_t blk_pat_a[11][4] = {
    { 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u },
    { 0x10000000u, 0x01000000u, 0x00100000u, 0x00010000u },
    { 0x11000000u, 0x01100000u, 0x00110000u, 0x00011000u },
    { 0x11100000u, 0x01110000u, 0x00111000u, 0x00011100u },
    { 0x11110000u, 0x01111000u, 0x00111100u, 0x00011110u },
    { 0x11111000u, 0x01111100u, 0x00111110u, 0x00011111u },
    { 0x11111100u, 0x01111110u, 0x00111111u, 0x00011111u },
    { 0x11111110u, 0x01111111u, 0x00111111u, 0x00011111u },
    { 0x11111111u, 0x01111111u, 0x00111111u, 0x00011111u },
    { 0x11111111u, 0x01111111u, 0x00111111u, 0x00011111u },
    { 0x11111111u, 0x01111111u, 0x00111111u, 0x00011111u },
};
static const uint16_t blk_pat_b[11][4] = {
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x1000 },
    { 0x0000, 0x0000, 0x1000, 0x1100 },
    { 0x0000, 0x1000, 0x1100, 0x1110 },
    { 0x1000, 0x1100, 0x1110, 0x1111 },
    { 0x1100, 0x1110, 0x1111, 0x1111 },
};

void hi_cls(int c)
{
    uint16_t w = (uint16_t)((unsigned)(c & 15) * 0x1111u);
    unsigned i;
    for (i = 0; i < HIRES_WORDS / 2; i++) {
        ((uint32_t *)hires_screen)[i] = (uint32_t)w | ((uint32_t)w << 16);
    }
}

void hi_px(int x, int y, int c)
{
    unsigned n;
    uint16_t *p;
    if ((unsigned)x >= HIRES_W || (unsigned)y >= HIRES_H) return;
    n = (unsigned)x & 3u;
    p = &hires_screen[(unsigned)y * HIRES_WORDS_PER_ROW + ((unsigned)x >> 2)];
    *p = (uint16_t)((*p & ~nib_mask[n]) | (uint16_t)((unsigned)(c & 15) * nib_mul[n]));
}

/* 4x4 pixel block for the chunky title logo. Caller guarantees x and y are in
 * range (x <= 252, y <= 236) and x&3 is 0 or 2, so each block touches one or
 * two words per row with constant nibble patterns. */
void hi_blk4(int x, int y, int c)
{
    uint16_t *row = &hires_screen[(unsigned)y * HIRES_WORDS_PER_ROW + ((unsigned)x >> 2)];
    int i;
    if ((x & 3) == 0) {
        uint16_t fill = (uint16_t)((unsigned)(c & 15) * 0x1111u);
        for (i = 0; i < 4; i++, row += HIRES_WORDS_PER_ROW) row[0] = fill;
    } else {
        uint16_t hi = (uint16_t)((unsigned)(c & 15) * 0x1100u);
        uint16_t lo = (uint16_t)((unsigned)(c & 15) * 0x0011u);
        for (i = 0; i < 4; i++, row += HIRES_WORDS_PER_ROW) {
            row[0] = (uint16_t)((row[0] & 0xff00u) | lo);
            row[1] = (uint16_t)((row[1] & 0x00ffu) | hi);
        }
    }
}

/* Write the horizontal span cx-hw..cx+hw on row y (clipped). */
static void hi_span(int cx, int hw, int y, uint16_t fill, int c)
{
    int x0 = cx - hw, x1 = cx + hw;
    uint16_t *row;
    int lx, rx, x;
    if ((unsigned)y >= HIRES_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= HIRES_W) x1 = HIRES_W - 1;
    if (x0 > x1) return;
    row = &hires_screen[(unsigned)y * HIRES_WORDS_PER_ROW];
    lx = x0; rx = x1;
    if ((lx & 3) != 0) {
        int e = (lx | 3) < rx ? (lx | 3) : rx;
        for (x = lx; x <= e; x++) hi_px(x, y, c);
        lx = e + 1;
    }
    if (lx <= rx && (rx & 3) != 3) {
        int s = rx & ~3;
        if (s < lx) s = lx;
        for (x = s; x <= rx; x++) hi_px(x, y, c);
        rx = s - 1;
    }
    for (x = lx >> 2; x < ((rx + 1) >> 2) && lx <= rx; x++) row[x] = fill;
}

void hi_fill(int x0, int y0, int x1, int y1, int c)
{
    int y, x;
    uint16_t fill = (uint16_t)((unsigned)(c & 15) * 0x1111u);
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    /* Fast path for small in-bounds blocks (font/sprite pixel blocks): a
     * handful of read-modify-write word stores instead of the per-row
     * partial/full word loops. Covers w <= 10 with x offset + w <= 12. */
    if (x0 >= 0 && y0 >= 0 && x1 < HIRES_W && y1 < HIRES_H) {
        int w = x1 - x0 + 1, h = y1 - y0 + 1;
        int off = x0 & 3;
        if (w >= 1 && w <= 10 && off + w <= 12 && h >= 1 && h <= 16) {
            uint32_t pa = blk_pat_a[w][off];
            uint32_t va = pa * (unsigned)(c & 15);
            uint32_t ma = pa * 15u;
            uint16_t pb = blk_pat_b[w][off];
            uint16_t vb = (uint16_t)(pb * (unsigned)(c & 15));
            uint16_t mb = (uint16_t)(pb * 15u);
            uint16_t *row = &hires_screen[(unsigned)y0 * HIRES_WORDS_PER_ROW + ((unsigned)x0 >> 2)];
            uint16_t ah = (uint16_t)(va >> 16), al = (uint16_t)va;
            uint16_t mh = (uint16_t)(ma >> 16), ml = (uint16_t)ma;
            if (ml == 0) {
                for (y = 0; y < h; y++, row += HIRES_WORDS_PER_ROW)
                    row[0] = (uint16_t)((row[0] & ~mh) | ah);
            } else if (mb == 0) {
                for (y = 0; y < h; y++, row += HIRES_WORDS_PER_ROW) {
                    row[0] = (uint16_t)((row[0] & ~mh) | ah);
                    row[1] = (uint16_t)((row[1] & ~ml) | al);
                }
            } else {
                for (y = 0; y < h; y++, row += HIRES_WORDS_PER_ROW) {
                    row[0] = (uint16_t)((row[0] & ~mh) | ah);
                    row[1] = (uint16_t)((row[1] & ~ml) | al);
                    row[2] = (uint16_t)((row[2] & ~mb) | vb);
                }
            }
            return;
        }
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= HIRES_W) x1 = HIRES_W - 1;
    if (y1 >= HIRES_H) y1 = HIRES_H - 1;
    if (x0 > x1 || y0 > y1) return;
    for (y = y0; y <= y1; y++) {
        uint16_t *row = &hires_screen[(unsigned)y * HIRES_WORDS_PER_ROW];
        int lx = x0, rx = x1;
        if ((lx & 3) != 0) {
            int e = (lx | 3) < rx ? (lx | 3) : rx;
            for (x = lx; x <= e; x++) hi_px(x, y, c);
            lx = e + 1;
        }
        if (lx <= rx && (rx & 3) != 3) {
            int s = rx & ~3;
            if (s < lx) s = lx;
            for (x = s; x <= rx; x++) hi_px(x, y, c);
            rx = s - 1;
        }
        for (x = lx >> 2; x < ((rx + 1) >> 2) && lx <= rx; x++) row[x] = fill;
    }
}

static inline uint16_t nib_word(unsigned m, unsigned c1, unsigned c2)
{
    return (uint16_t)((unsigned)((m & 8) ? c1 : c2) * 0x1000u
                    | (unsigned)((m & 4) ? c1 : c2) * 0x0100u
                    | (unsigned)((m & 2) ? c1 : c2) * 0x0010u
                    | (unsigned)((m & 1) ? c1 : c2));
}

static inline uint16_t dither_word(uint16_t pat, int y, unsigned c1, unsigned c2)
{
    unsigned sel = (unsigned)y & 3u;
    unsigned m = sel == 0 ? (pat & 15u)
               : sel == 1 ? ((pat >> 4) & 15u)
               : sel == 2 ? ((pat >> 8) & 15u)
                          : ((pat >> 12) & 15u);
    return nib_word(m, c1, c2);
}

static void dither_row(int y, int x0, int x1, uint16_t pat, int c1, int c2)
{
    uint16_t *row = &hires_screen[(unsigned)y * HIRES_WORDS_PER_ROW];
    uint16_t w0 = dither_word(pat, 0, (unsigned)c1, (unsigned)c2);
    uint16_t w1 = dither_word(pat, 1, (unsigned)c1, (unsigned)c2);
    uint16_t w2 = dither_word(pat, 2, (unsigned)c1, (unsigned)c2);
    uint16_t w3 = dither_word(pat, 3, (unsigned)c1, (unsigned)c2);
    uint16_t w;
    unsigned sel = (unsigned)y & 3u;
    int lx = x0, rx = x1;
    if (lx < 0) lx = 0;
    if (rx >= HIRES_W) rx = HIRES_W - 1;
    if (lx > rx) return;
    w = sel == 0 ? w0 : sel == 1 ? w1 : sel == 2 ? w2 : w3;
    while (lx <= rx && (lx & 3) != 0) { hi_px(lx, y, (w >> (12 - (lx & 3) * 4)) & 15); lx++; }
    while (lx + 3 <= rx) { row[lx >> 2] = w; lx += 4; }
    while (lx <= rx) { hi_px(lx, y, (w >> (12 - (lx & 3) * 4)) & 15); lx++; }
}

void hi_fillp(int x0, int y0, int x1, int y1, uint16_t pat, int c1, int c2)
{
    int y;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    for (y = y0; y <= y1; y++) dither_row(y, x0, x1, pat, c1, c2);
}

void hi_band(int y0, int y1, int dense, int sparse, int density)
{
    int y;
    if (density < 0) density = 0;
    if (density > 16) density = 16;
    for (y = y0; y <= y1; y++)
        dither_row(y, 0, HIRES_W - 1, hi_dither[density], dense, sparse);
}

void hi_circ(int cx, int cy, int r, int c)
{
    int dy, hw;
    uint16_t fill = (uint16_t)((unsigned)(c & 15) * 0x1111u);
    if (r < 0) return;
    if (cy - r > HIRES_H - 1 || cy + r < 0) return;
    if (cx - r > HIRES_W - 1 || cx + r < 0) return;
    hw = r;
    for (dy = 0; dy <= r; dy++) {
        while (hw > 0 && hw * hw + dy * dy > r * r) hw--;
        if (dy == 0) {
            hi_span(cx, hw, cy, fill, c);
        } else {
            hi_span(cx, hw, cy - dy, fill, c);
            hi_span(cx, hw, cy + dy, fill, c);
        }
    }
}

void hi_circ_ring(int cx, int cy, int r, int c)
{
    int x, y, err;
    if (r < 0) return;
    if (r == 0) { hi_px(cx, cy, c); return; }
    x = r;
    y = 0;
    err = 1 - r;
    while (x >= y) {
        hi_px(cx + x, cy + y, c); hi_px(cx + y, cy + x, c);
        hi_px(cx - x, cy + y, c); hi_px(cx - y, cy + x, c);
        hi_px(cx + x, cy - y, c); hi_px(cx + y, cy - x, c);
        hi_px(cx - x, cy - y, c); hi_px(cx - y, cy - x, c);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}

void hi_line(int x0, int y0, int x1, int y1, int c)
{
    int dx = x1 - x0, dy = y1 - y0;
    int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    int err = ax - ay;
    if (ax < HIRES_W * 2 && ay < HIRES_H * 2) {
        for (;;) {
            hi_px(x0, y0, c);
            if (x0 == x1 && y0 == y1) break;
            {
                int e2 = err * 2;
                if (e2 > -ay) { err -= ay; x0 += sx; }
                if (e2 < ax)  { err += ax; y0 += sy; }
            }
        }
    }
}

int hi_text_w(const char *s, int scale)
{
    int n = 0;
    while (s[n]) n++;
    return n > 0 ? (n * HI_FONT_ADV - 1) * scale : 0;
}

void hi_text(const char *s, int x, int y, int c, int scale)
{
    static const uint8_t bitcol[5] = { 16, 8, 4, 2, 1 };
    if (scale < 1) scale = 1;
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        const uint8_t *gp;
        int gy, gx;
        if (ch < HI_FONT_FIRST || ch > HI_FONT_LAST) { x += HI_FONT_ADV * scale; continue; }
        gp = hi_font[ch - HI_FONT_FIRST];
        for (gy = 0; gy < HI_FONT_ROWS; gy++) {
            unsigned bits = gp[gy];
            int py = y + gy * scale;
            if (!bits) continue;
            if (py + scale <= 0 || py >= HIRES_H) continue;
            for (gx = 0; gx < 5; gx++) {
                int px;
                if (!(bits & bitcol[gx])) continue;
                px = x + gx * scale;
                if (px + scale <= 0 || px >= HIRES_W) continue;
                if (scale == 1) hi_px(px, py, c);
                else hi_fill(px, py, px + scale - 1, py + scale - 1, c);
            }
        }
        x += HI_FONT_ADV * scale;
    }
}

void hi_text_o(const char *s, int x, int y, int c, int oc, int scale)
{
    int d = scale >= 3 ? 2 : 1;
    hi_text(s, x - d, y, oc, scale);
    hi_text(s, x + d, y, oc, scale);
    hi_text(s, x, y - d, oc, scale);
    hi_text(s, x, y + d, oc, scale);
    hi_text(s, x - d, y - d, oc, scale);
    hi_text(s, x + d, y - d, oc, scale);
    hi_text(s, x - d, y + d, oc, scale);
    hi_text(s, x + d, y + d, oc, scale);
    hi_text(s, x, y, c, scale);
}

void hi_spr(int n, int x, int y, int scale, int outline)
{
    int sx = (n % 16) * 8, sy = (n / 16) * 8;
    int gx, gy;
    if (scale < 1) scale = 1;
    if (outline >= 0) {
        for (gy = 0; gy < 8; gy++) {
            for (gx = 0; gx < 8; gx++) {
                if (p8_gfx_pixel(sx + gx, sy + gy) == 0) continue;
                hi_fill(x + gx * scale - 1, y + gy * scale - 1,
                        x + gx * scale + scale, y + gy * scale + scale, outline);
            }
        }
    }
    for (gy = 0; gy < 8; gy++) {
        for (gx = 0; gx < 8; gx++) {
            int col = p8_gfx_pixel(sx + gx, sy + gy);
            if (col == 0) continue;
            if (scale == 1) hi_px(x + gx, y + gy, col);
            else hi_fill(x + gx * scale, y + gy * scale,
                         x + gx * scale + scale - 1, y + gy * scale + scale - 1, col);
        }
    }
}
