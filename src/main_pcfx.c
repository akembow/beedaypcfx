/* main_pcfx.c - PC-FX target for BEE DAY.
 *
 * Video: KING BG0, 256-colour (8bpp) bitmap in KRAM, double buffered.
 * The PICO-8 128x128 screen lives in p8_screen[] in main RAM; each frame it
 * is uploaded to the hidden KRAM page as 128 rows of 64 words (one KRAM word
 * holds two pixels, left pixel in the high byte). The BG0 rotation unit is
 * used purely as a 2x/1.875x scaler:
 *
 *   register 0x38 (A) = 0x0080  -> 0.5 source px per display px (128 -> 256)
 *   register 0x3b (D) = 0x0089  -> 137/256 source rows per display line
 *                                  (128 source rows -> 239.9 of the 240 lines)
 *
 * The PC-FX has 240 display lines; the PICO-8 128-row screen maps onto all of
 * them instead of being cropped to 120 rows.  (Not yet verified on a real
 * console or in an emulator: see docs/versions/v1.md "Verification".)
 *
 * Based on the verified PC-FX bring-up template
 * (PCFX_Skills/pcfx-bringup/template/src/main.c) and examples/game-demo-common.
 */
#include <pcfx/types.h>
#include <pcfx/king.h>
#include <pcfx/tetsu.h>
#include <pcfx/contrlr.h>
#include <pcfx/sound.h>

#include "game.h"
#include "p8.h"
#include "p8_sound.h"
#include "hires.h"

/* ------------------------------------------------------------- layout --- */

#define SRC_W 128u
#define SRC_H 128u
/* BG0 in 16-colour (4bpp) mode: 4 pixels per 16-bit KRAM word, leftmost
 * pixel in the most-significant nibble. 32 words/row, 4096 words/page. */
#define WORDS_PER_ROW (SRC_W / 4u)
#define PAGE_WORDS (WORDS_PER_ROW * SRC_H)
/* The two pages live in different KRAM banks (A: 0x00000..0x1FFFF, B:
 * 0x20000..0x3FFFF). The rotation microprogram's slots 0..7 fetch from bank
 * A and slots 8..15 from bank B, so the shown page's bank is selected by
 * which half holds KING_CODE_ROTATE. Uploads write the *other* bank, which
 * has its own DRAM bus: no contention with the display fetches. */
#define PAGE0_BASE 0x00000u                     /* KRAM bank A              */
#define PAGE1_BASE 0x20000u                     /* KRAM bank B              */
/* v7: native 256x240 hi-res pages (title / entry / day): 64 words/row x 240
 * rows = 15,360 words (0x3C00), placed after the play page in each bank. */
#define HIRE_PAGE0_BASE 0x04000u                /* KRAM bank A              */
#define HIRE_PAGE1_BASE 0x24000u                /* KRAM bank B              */

/* --------------------------------------------------------- KRAM helpers --- */
/* KRAM is not memory mapped: latch register 0x0d (KRAM_AWR) with the word
 * address + auto-increment, latch 0x0e (KRAM_DATA) once, then stream words
 * with out.h. Copy of the bringup template's inline helpers. */

static inline __attribute__((always_inline)) void kram_set_write_inline(u32 addr, int incr)
{
    u32 command = addr | (((u32)incr & 0x000003ffu) << 18);
    __asm__ volatile (
        "out.h %[reg], 0x600[r0]\n"
        "out.w %[command], 0x604[r0]"
        : : [reg] "r" ((u16)0x000d), [command] "r" (command));
}

static inline __attribute__((always_inline)) void kram_begin_burst(void)
{
    __asm__ volatile ("out.h %[reg], 0x600[r0]" : : [reg] "r" ((u16)0x000e));
}

static inline __attribute__((always_inline)) void kram_write_latched(u16 word)
{
    __asm__ volatile ("out.h %[word], 0x604[r0]" : : [word] "r" (word));
}

static void king_reg16(u16 reg, u16 value)
{
    __asm__ volatile (
        "out.h %[reg], 0x600[r0]\n"
        "out.h %[value], 0x604[r0]"
        : : [reg] "r" (reg), [value] "r" (value));
}

/* One shadow per KRAM page: shadow[p] is what page p currently holds.
 * With double buffering a row that changed one tick ago is only in the page
 * that was just flipped to; the other page still has the older row. Comparing
 * against the shadow of the page being written (not against the previous
 * frame) is what keeps skipped rows correct across the flip.
 * p8_screen is already in the BG0 16-colour word format (4 pixels per
 * 16-bit word, leftmost in bits 15..12), so an upload row is a plain word
 * copy with no per-word packing (v6). */
typedef uint32_t u32_alias __attribute__((may_alias));
static uint16_t shadow[2][P8_SCREEN_WORDS] __attribute__((aligned(4)));

/* Upload the 128x128 screen to KRAM page `page` (base address) as 4bpp pixels.
 * incremental=0 uploads every row and seeds that page's shadow; incremental=1
 * only uploads rows whose words differ from what that page already holds. */
static void upload_screen(u32 base, int page, int incremental)
{
    unsigned y, x;
    uint16_t *shbase = shadow[page];
    for (y = 0; y < SRC_H; y++) {
        const uint16_t *src = &p8_screen[y * P8_SCREEN_WORDS_PER_ROW];
        uint16_t *sh = &shbase[y * P8_SCREEN_WORDS_PER_ROW];
        int changed = !incremental;
        if (!changed) {
            const u32_alias *a = (const u32_alias *)src;
            const u32_alias *b = (const u32_alias *)sh;
            for (x = 0; x < P8_SCREEN_WORDS_PER_ROW / 2; x++)
                if (a[x] != b[x]) { changed = 1; break; }
        }
        if (!changed) continue;
        kram_set_write_inline(base + y * WORDS_PER_ROW, 1);
        kram_begin_burst();
        for (x = 0; x < WORDS_PER_ROW; x++) {
            uint16_t v = src[x];
            sh[x] = v;
            kram_write_latched(v);
        }
    }
}

/* v7: upload rows y0..y1 of the 256x240 hi-res canvas to KRAM page `base`
 * (64 words per row). The draw code marks dirty rows with hi_mark(); the main
 * loop uploads the union of this tick's and the previous tick's dirty rows
 * (the hidden page holds the frame from two ticks ago), so static title and
 * entry regions cost no upload at all. */
static void upload_hires(u32 base, int y0, int y1)
{
    int y;
    unsigned x;
    if (y0 < 0) y0 = 0;
    if (y1 >= HIRES_H) y1 = HIRES_H - 1;
    for (y = y0; y <= y1; y++) {
        const u32_alias *src32 = (const u32_alias *)&hires_screen[y * HIRES_WORDS_PER_ROW];
        kram_set_write_inline(base + (u32)y * HIRES_WORDS_PER_ROW, 1);
        kram_begin_burst();
        for (x = 0; x < HIRES_WORDS_PER_ROW / 2; x++) {
            u32 w = src32[x];
            kram_write_latched((u16)w);
            kram_write_latched((u16)(w >> 16));
        }
    }
}

/* ------------------------------------------------------------- palette --- */
/* PICO-8's 16 colours converted to HuC6261 Y8U4V4 by the toolkit's
 * PCFX_Skills/pcfx-yuv-palette/rgb_to_yuv.py (see docs/TOOLCHAIN.md). */

static void set_palette(void)
{
    unsigned i;
    for (i = 0; i < 256; i++)
        tetsu_set_palette((u16)i, 0x0088);      /* black */
    tetsu_set_palette(0, 0x0088);  /* #000000 */
    tetsu_set_palette(1, 0x2aa7);  /* #1d2b53 */
    tetsu_set_palette(2, 0x458b);  /* #7e2553 */
    tetsu_set_palette(3, 0x5884);  /* #008751 */
    tetsu_set_palette(4, 0x6a6b);  /* #ab5236 */
    tetsu_set_palette(5, 0x5c78);  /* #5f574f */
    tetsu_set_palette(6, 0xc388);  /* #c2c3c7 */
    tetsu_set_palette(7, 0xf579);  /* #fff1e8 */
    tetsu_set_palette(8, 0x558f);  /* #ff004d */
    tetsu_set_palette(9, 0xac2c);  /* #ffa300 */
    tetsu_set_palette(10, 0xd92a); /* #ffec27 */
    tetsu_set_palette(11, 0x8c52); /* #00e436 */
    tetsu_set_palette(12, 0x8fc3); /* #29adff */
    tetsu_set_palette(13, 0x7f98); /* #83769c */
    tetsu_set_palette(14, 0xa58c); /* #ff77a8 */
    tetsu_set_palette(15, 0xd86a); /* #ffccaa */
}

/* ------------------------------------------------------------ timing --- */
/* Canonical Tetsu wait-frame (PCFX_Skills/pcfx-frame-timing): read port 0x300
 * twice per sample (hardware latch bug), wait for the last raster, then for
 * the wrap into the next field. r10-r13 are caller-saved. */

static inline void wait_frame(void)
{
    __asm__ volatile (
        "movea 0x20A0, r0, r12\n"
        "movea 0x3FE0, r0, r13\n"
        "1:\n"
        "in.h 0x300[r0], r10\n"
        "in.h 0x300[r0], r11\n"
        "and r13, r10\n"
        "and r13, r11\n"
        "cmp r10, r11\n"
        "bne 1b\n"
        "cmp r10, r12\n"
        "bne 1b\n"
        "2:\n"
        "in.h 0x300[r0], r10\n"
        "in.h 0x300[r0], r11\n"
        "and r13, r10\n"
        "and r13, r11\n"
        "cmp r10, r11\n"
        "bne 2b\n"
        "cmp r10, r12\n"
        "be 2b\n"
        : : : "r10", "r11", "r12", "r13");
}

/* --------------------------------------------------------------- input --- */

static uint32_t read_buttons(void)
{
    u32 pad = contrlr_pad_read(0);
    uint32_t m = 0;
    if (pad & JOY_LEFT)  m |= P8_BTN_LEFT;
    if (pad & JOY_RIGHT) m |= P8_BTN_RIGHT;
    if (pad & JOY_UP)    m |= P8_BTN_UP;
    if (pad & JOY_DOWN)  m |= P8_BTN_DOWN;
    if (pad & (JOY_I | JOY_III | JOY_V))   m |= P8_BTN_O;   /* hop / confirm */
    if (pad & (JOY_II | JOY_IV | JOY_VI))  m |= P8_BTN_X;   /* hop / confirm */
    return m;
}

uint32_t p8_time_ms(void)
{
    return 0;       /* no wall clock needed; game time is frame-based */
}

/* ---- audio: SoundBox PSG, channels 0..3 = PICO-8 channels 0..3 ----
 * libgamefx psg_* are single I/O port writes (0x100..0x10C). A channel's
 * waveform RAM is 32 x 5-bit samples and its write index auto-advances, so a
 * waveform is always rewritten as all 32 samples while its volume is 0. */
static int psg_sel = -1;
static int psg_wave_cur[4] = { -1, -1, -1, -1 };
static int psg_on[4], psg_vol[4], psg_freq[4];

static void psg_select(int ch)
{
    if (psg_sel != ch) {
        psg_set_channel((u8)ch);
        psg_sel = ch;
    }
}

void p8s_plat_init(void)
{
    unsigned ch, i;
    psg_set_main_volume(12, 12);
    for (ch = 0; ch < 4; ch++) {
        psg_select((int)ch);
        psg_set_balance(15, 15);
        psg_set_volume(0, 0, 0);
        for (i = 0; i < 32; i++) psg_waveform_data(p8s_wave[0][i]);
        psg_wave_cur[ch] = 0;
        psg_on[ch] = 0;
        psg_vol[ch] = 0;
        psg_freq[ch] = 0;
    }
    psg_sel = -1;
}

void p8s_plat_voice(int ch, int on, int freq, int vol5, int wave)
{
    unsigned i;
    if (ch < 0 || ch > 3) return;
    if (!on) {
        if (psg_on[ch]) {
            psg_select(ch);
            psg_set_volume(0, 0, 0);
            psg_on[ch] = 0;
            psg_vol[ch] = 0;
        }
        return;
    }
    if (wave != psg_wave_cur[ch]) {
        psg_select(ch);
        psg_set_volume(0, 0, 0);       /* quiet while rewriting wave RAM */
        for (i = 0; i < 32; i++) psg_waveform_data(p8s_wave[wave][i]);
        psg_wave_cur[ch] = wave;
        psg_on[ch] = 0;
        psg_vol[ch] = 0;
    }
    if (freq != psg_freq[ch] || !psg_on[ch]) {
        psg_select(ch);
        psg_set_freq((u16)freq);
        psg_freq[ch] = freq;
    }
    if (vol5 != psg_vol[ch] || !psg_on[ch]) {
        psg_select(ch);
        psg_set_volume((u8)vol5, 1, 0);
        psg_vol[ch] = vol5;
        psg_on[ch] = 1;
    }
}

/* Show a KRAM page: point BG0 at it and put the ROTATE slots of the BG0
 * microprogram in that page's bank (slot j reads bank A for j < 8, bank B
 * for j >= 8). Called in vertical blanking. On a layout change it also sets
 * the BG0 page size and the affine matrix: 1:1 for the 256x240 hi-res
 * screens, 2x/1.875x stretch for the 128x128 play field. */
static int video_layout = -1;
static void flip_to(u32 base, int hires)
{
    u16 mp[16];
    unsigned i;
    int bank_b = base >= 0x20000u;
    for (i = 0; i < 16; i++)
        mp[i] = ((bank_b ? i >= 8u : i < 8u) ? KING_CODE_ROTATE : KING_CODE_NOP);
    king_disable_microprogram();
    king_write_microprogram(mp, 0, 16);
    king_enable_microprogram();
    king_set_bat_cg_addr(KING_BG0, 0, base >> 10);
    king_set_bat_cg_addr(KING_BG0SUB, 0, base >> 10);
    if (video_layout != hires) {
        video_layout = hires;
        if (hires) {
            king_set_bg_size(KING_BG0, KING_BGSIZE_256, KING_BGSIZE_256,
                             KING_BGSIZE_256, KING_BGSIZE_256);
            king_reg16(0x38, 0x0100);   /* A: 1 source px per display px */
            king_reg16(0x3b, 0x0100);   /* D: 1 source row per display line */
        } else {
            king_set_bg_size(KING_BG0, KING_BGSIZE_128, KING_BGSIZE_128,
                             KING_BGSIZE_128, KING_BGSIZE_128);
            king_reg16(0x38, 0x0080);
            king_reg16(0x3b, 0x0089);
        }
    }
}

int main(void)
{
    u16 microprogram[16];
    unsigned i;
    unsigned field = 0;
    int front_page = 0;
    int pending_page = 0;
    int flip_pending = 0;
    int layout;                             /* hires flag of the shown pages */

    king_init();
    king_set_kram_mode(1);                  /* 4-Mbit mode (real hardware) */
    tetsu_init();

    king_set_kram_pages(0, 0, 0, 0);        /* scsi, bg, rainbow, adpcm */
    king_set_bg_mode(KING_BGMODE_16_PAL, 0, 0, 0);
    king_set_bg_size(KING_BG0, KING_BGSIZE_128, KING_BGSIZE_128,
                     KING_BGSIZE_128, KING_BGSIZE_128);
    king_set_bat_cg_addr(KING_BG0, 0, PAGE0_BASE >> 10);
    king_set_bat_cg_addr(KING_BG0SUB, 0, PAGE0_BASE >> 10);
    king_set_scroll(KING_BG0, 0, 0);
    king_set_scroll(KING_BG0SUB, 0, 0);

    for (i = 0; i < 8; i++) microprogram[i] = KING_CODE_ROTATE;
    for (; i < 16; i++) microprogram[i] = KING_CODE_NOP;
    king_disable_microprogram();
    king_write_microprogram(microprogram, 0, 16);
    king_enable_microprogram();

    king_set_bg_prio(KING_BGPRIO_0, KING_BGPRIO_HIDE,
                     KING_BGPRIO_HIDE, KING_BGPRIO_HIDE, 1);

    /* Affine matrix: 128x128 source stretched over the 256x240 display. */
    king_reg16(0x38, 0x0080);   /* A: source x step 0.5 -> 2x horizontal */
    king_reg16(0x39, 0x0000);   /* B */
    king_reg16(0x3a, 0x0000);   /* C */
    king_reg16(0x3b, 0x0089);   /* D: 137/256 source rows per line */
    king_reg16(0x3c, 0x0000);   /* centre X */
    king_reg16(0x3d, 0x0000);   /* centre Y */

    tetsu_set_king_palette(0, 0, 0, 0);
    tetsu_set_priorities(7, 6, 5, 4, 3, 2, 1);
    tetsu_set_video_mode(TETSU_LINES_262, 0, TETSU_DOTCLOCK_5MHz,
                         TETSU_COLORS_256, TETSU_COLORS_16,
                         0 /*vdc bg*/, 0 /*vdc spr*/,
                         1 /*bg0*/, 0, 0, 0, 0 /*rainbow*/);
    set_palette();
    contrlr_pad_init(0);

    /* ---- game state ---- */
    p8_init();
    p8_srand(0x0bee0001u);
    game_init(0);                           /* 0 = random title sky */

    /* First frame into both pages of the starting layout (the title screen
     * is hi-res), shown on page 0. Play-page shadows start out as zeros, so
     * the first switch to play uploads every row of both play pages. */
    game_draw();
    layout = game_hires_active();
    if (layout) {
        upload_hires(HIRE_PAGE0_BASE, 0, HIRES_H - 1);
        upload_hires(HIRE_PAGE1_BASE, 0, HIRES_H - 1);
    } else {
        upload_screen(PAGE0_BASE, 0, 0);
        upload_screen(PAGE1_BASE, 1, 0);
    }
    flip_to(layout ? HIRE_PAGE0_BASE : PAGE0_BASE, layout);

    /* Loop: 60 Hz field pace, 30 Hz game tick. Each finished frame is
     * uploaded to the hidden page, then flipped in the next vertical blank.
     * When the screen layout changes (hi-res title/entry/day <-> 128x128
     * play), both pages of the new layout are filled before the flip. For
     * hi-res frames only the dirty rows of this and the previous tick are
     * uploaded (the hidden page still holds the frame from two ticks ago). */
    {
        int prev_dy0 = HIRES_H, prev_dy1 = -1;
        for (;;) {
            wait_frame();
            if (flip_pending) {
                u32 base;
                front_page = pending_page;
                if (layout)
                    base = front_page ? HIRE_PAGE1_BASE : HIRE_PAGE0_BASE;
                else
                    base = front_page ? PAGE1_BASE : PAGE0_BASE;
                flip_to(base, layout);
                flip_pending = 0;
            }
            if ((field & 1u) == 0u) {
                int want, pg;
                game_set_buttons(read_buttons());
                game_update();
                game_draw();
                want = game_hires_active();
                pg = front_page ^ 1;
                if (want != layout) {
                    layout = want;
                    if (layout) {
                        upload_hires(HIRE_PAGE0_BASE, 0, HIRES_H - 1);
                        upload_hires(HIRE_PAGE1_BASE, 0, HIRES_H - 1);
                    } else {
                        upload_screen(PAGE0_BASE, 0, 1);
                        upload_screen(PAGE1_BASE, 1, 1);
                    }
                    prev_dy0 = HIRES_H;
                    prev_dy1 = -1;
                } else if (layout) {
                    int y0 = hi_dirty_y0 < prev_dy0 ? hi_dirty_y0 : prev_dy0;
                    int y1 = hi_dirty_y1 > prev_dy1 ? hi_dirty_y1 : prev_dy1;
                    if (y0 <= y1)
                        upload_hires(pg ? HIRE_PAGE1_BASE : HIRE_PAGE0_BASE, y0, y1);
                    prev_dy0 = hi_dirty_y0;
                    prev_dy1 = hi_dirty_y1;
                } else {
                    upload_screen(pg ? PAGE1_BASE : PAGE0_BASE, pg, 1);
                }
                pending_page = pg;
                flip_pending = 1;
            }
            field++;
        }
    }
    return 0;
}
