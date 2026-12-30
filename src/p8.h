/* p8.h - a small, portable subset of the PICO-8 runtime.
 *
 * The port of BEE DAY runs the same game code on two targets:
 *   - the PC-FX (V810, src/main_pcfx.c)
 *   - a Windows/Linux host harness (src/main_host.c) that dumps frames as PPM
 *
 * Coordinates and game state are 16.16 fixed point, the same representation
 * PICO-8 uses internally, so no floating point is needed on the V810.
 *
 * Screen: 128x128 pixels, 16 colours (PICO-8 palette), one byte per pixel in
 * p8_screen[]. Colour index 0 is the PC-FX "transparent" index: the PC-FX
 * backdrop is programmed black, so 0 still looks like PICO-8 colour 0.
 *
 * See docs/PICO8_COMPAT.md for the exact semantics and known deviations.
 */
#ifndef P8_H
#define P8_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define P8_SCREEN_W 128
#define P8_SCREEN_H 128

typedef int32_t p8fix;                 /* 16.16 signed fixed point */
#define P8_ONE ((p8fix)65536)
#define P8_F(n) ((p8fix)((double)(n) * 65536.0))  /* constant-friendly: P8_F(0.25) */

/* PICO-8 integer helpers ------------------------------------------------- */
static inline int p8_flr(p8fix v) { return v >> 16; }
static inline int p8_ceil(p8fix v) { return (int)((v + 0xFFFF) >> 16); }
static inline p8fix p8_int(int v) { return (p8fix)v << 16; }
static inline p8fix p8_abs(p8fix v) { return v < 0 ? -v : v; }
static inline p8fix p8_sgn(p8fix v) { return v > 0 ? P8_ONE : (v < 0 ? -P8_ONE : 0); }
static inline p8fix p8_min(p8fix a, p8fix b) { return a < b ? a : b; }
static inline p8fix p8_max(p8fix a, p8fix b) { return a > b ? a : b; }
static inline p8fix p8_mid(p8fix a, p8fix b, p8fix c)
{
    if (a > b) { p8fix t = a; a = b; b = t; }
    if (b > c) { b = c; if (a > b) b = a; }
    return b;
}

/* The 128x128, 16-colour framebuffer in the PC-FX BG0 16-colour (4bpp)
 * word format: 32 16-bit words per row, 4 pixels per word, leftmost pixel
 * in bits 15..12. (v6: stored packed so the KRAM upload is a plain copy.) */
#define P8_SCREEN_WORDS_PER_ROW (P8_SCREEN_W / 4)
#define P8_SCREEN_WORDS (P8_SCREEN_WORDS_PER_ROW * P8_SCREEN_H)
extern uint16_t p8_screen[P8_SCREEN_WORDS] __attribute__((aligned(4)));

/* Lifecycle / state ------------------------------------------------------- */
void p8_init(void);
void p8_cls(void);

/* Fill pattern. `p` is the PICO-8 fillp() number (16-bit pattern in the low
 * 16 bits; 0 = solid). Two-colour fills pass a colour with the second colour
 * in its high nibble (e.g. rectfill(..., 0xFE)). */
void p8_fillp(int32_t p);

/* Draw palette (pal(a, b) / pal()). */
void p8_pal(int a, int b);
void p8_pal_reset(void);

/* Primitives (all coordinates are 16.16 fixed point, like PICO-8 numbers) -- */
void p8_pset(p8fix x, p8fix y, int col);
void p8_rectfill(p8fix x0, p8fix y0, p8fix x1, p8fix y1, int col);
void p8_rect(p8fix x0, p8fix y0, p8fix x1, p8fix y1, int col);
void p8_circfill(p8fix x, p8fix y, p8fix r, int col);
void p8_circ(p8fix x, p8fix y, p8fix r, int col);
void p8_line(p8fix x0, p8fix y0, p8fix x1, p8fix y1, int col);
/* PICO-8 line(x0, y0, col) with the end point omitted: draws from (x0,y0) to
 * the end of the last p8_line() call (chained lines). */
void p8_line_chain(p8fix x0, p8fix y0, int col);

/* Sprites: `n` is a PICO-8 sprite index, `w`/`h` are in sprites (8 px). */
void p8_spr(int n, p8fix x, p8fix y, int w, int h, int flip_x, int flip_y);
/* Pixel from the expanded sheet after p8_init() (includes v7.2 bee art). */
uint8_t p8_sheet_px(int x, int y);
/* Stretch a sprite-sheet rectangle (pixel coordinates) to dw x dh pixels. */
void p8_sspr(int sx, int sy, int sw, int sh,
             p8fix dx, p8fix dy, p8fix dw, p8fix dh,
             int flip_x, int flip_y);

/* Text. `x`,`y` are 16.16; supports the P8SCII "\^w" (wide) and "\^t" (tall)
 * control codes used by the title screen. Uses the port's own 3x5 font. */
void p8_print(const char *s, p8fix x, p8fix y, int col);
/* Width in pixels of a string drawn by p8_print. */
int p8_text_width(const char *s);

/* Map access (levels live in assets/generated/p8_assets.c).
 * Like PICO-8's 0x2000-0x2FFF map RAM, p8_map is 128x32 tiles: levels only
 * reload rows 0..15, rows 16..31 keep the cartridge's original map data. */
#define P8_MAP_W 128
#define P8_MAP_H 32
extern uint8_t p8_map[P8_MAP_W * P8_MAP_H];
void p8_reload(uint16_t dst_addr, uint16_t src_addr, int len);
int p8_mget(int tx, int ty);
void p8_mset(int tx, int ty, int tile);
int p8_fget(int sprite, int flag);
/* Incremented by p8_mset: lets the renderer cache the map/sky background
 * and rebuild it when a tile changes. */
extern uint32_t p8_map_epoch;
/* PICO-8 map(): draw a cel_w x cel_h block of the map starting at cell
 * (celx, cely) with its top-left corner at screen (sx, sy). */
void p8_draw_map(int celx, int cely, p8fix sx, p8fix sy, int celw, int celh);

/* Buttons: PICO-8 btn(i) bits, see P8_BTN_* in game.h. */
void p8_set_buttons(uint32_t mask);
int p8_btn(int i);                      /* i < 0: any button (btn()) */
/* Call once at the start of every game tick: computes btnp() edges. */
void p8_frame_start(void);
int p8_btnp(int i);                     /* btnp(i): newly pressed this tick */

/* cartdata storage (PICO-8 dget/dset): 32 ints, cleared on boot.
 * p8_cart_dirty is set by p8_dset and polled by the PC-FX platform to write
 * the high-score table to backup RAM; p8_cartdata() exposes the 32 words. */
int32_t p8_dget(int i);
void p8_dset(int i, int32_t v);
int32_t *p8_cartdata(void);
extern volatile int p8_cart_dirty;

/* Math / RNG -------------------------------------------------------------- */
p8fix p8_sin(p8fix turns);              /* 1.0 turn = full circle */
p8fix p8_cos(p8fix turns);
p8fix p8_sqrt(p8fix v);
p8fix p8_rnd(p8fix n);                  /* rnd(n): [0, n) */
int32_t p8_rndi(int32_t n);             /* integer 0..n-1 */
void p8_srand(uint32_t seed);
uint32_t p8_time_ms(void);              /* platform hook: ms clock (may be 0) */

#ifdef __cplusplus
}
#endif

#endif /* P8_H */
