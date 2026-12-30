/* hires.h - native 256x240 4bpp canvas for the PC-FX BG0 hi-res screens
 * (v7: title, name entry and day summary). Same word format as p8_screen:
 * 4 pixels per 16-bit word, leftmost pixel in bits 15..12, 64 words/row,
 * 240 rows = 15,360 words. Colour 0 is the PC-FX transparent index (the
 * backdrop is black, so it still looks like PICO-8 colour 0).
 */
#ifndef BEE_HIRES_H
#define BEE_HIRES_H

#include <stdint.h>

#define HIRES_W 256
#define HIRES_H 240
#define HIRES_WORDS_PER_ROW (HIRES_W / 4)
#define HIRES_WORDS (HIRES_WORDS_PER_ROW * HIRES_H)

extern uint16_t hires_screen[HIRES_WORDS] __attribute__((aligned(4)));

/* Dirty row range: the hi-res screen draw code marks which rows it modified
 * since hi_dirty_reset(); the PC-FX platform uploads only those rows (plus
 * the previous tick's, because of double buffering) to the hidden KRAM page.
 * hi_screens_reset() (game_draw.c) invalidates the per-screen draw memos when
 * the game mode changes. */
extern int hi_dirty_y0, hi_dirty_y1;
void hi_dirty_reset(void);
void hi_mark(int y0, int y1);
void hi_screens_reset(void);

void hi_cls(int c);
void hi_px(int x, int y, int c);
void hi_fill(int x0, int y0, int x1, int y1, int c);
/* Two-colour ordered dither fill. pat is a 4x4 pattern (see hi_dither):
 * bit (row*4 + (3-col)) set -> c1, clear -> c2. */
void hi_fillp(int x0, int y0, int x1, int y1, uint16_t pat, int c1, int c2);
/* Full-width ordered-dither band: `dense` pixels (of 16) per 4x4 cell over
 * `sparse` (dense=0..16). Convenience for the sky gradient. */
void hi_band(int y0, int y1, int dense, int sparse, int density);
/* 4x4 block at (x, y), x multiple of 4 or x%4 == 2, in bounds, no clipping. */
void hi_blk4(int x, int y, int c);
void hi_circ(int cx, int cy, int r, int c);
void hi_circ_ring(int cx, int cy, int r, int c);
void hi_line(int x0, int y0, int x1, int y1, int c);

/* Text with the native 5x7 font (hires_font.h), scale >= 1 (advance 6*scale).
 * hi_text_o adds an outline: 8 neighbour passes in `oc` before the fill. */
int hi_text_w(const char *s, int scale);
void hi_text(const char *s, int x, int y, int c, int scale);
void hi_text_o(const char *s, int x, int y, int c, int oc, int scale);

/* Cart spritesheet sprite `n` drawn at `scale`x (16-colour, 0 transparent).
 * outline >= 0 adds a 1 px outline in that colour (bold chunky look). */
void hi_spr(int n, int x, int y, int scale, int outline);

/* Ordered-dither patterns 0..16 (4x4 Bayer); hi_dither[k] has k/16 cells set. */
extern const uint16_t hi_dither[17];

#endif /* BEE_HIRES_H */
