/* main_host.c - run the ported game on the development machine.
 *
 * The same p8.c / game.c / game_draw.c that the PC-FX build uses run here;
 * the host supplies a clock stub, scripted buttons, an optional CSV state
 * trace and PPM frame dumps. This is how every version is verified without a
 * PC-FX BIOS or emulator:
 *
 *   bee_host --level 1 --frames 45 --out title.ppm
 *   bee_host --frames 400 --script "5:20,6:02,40:22,55:02" \
 *            --trace --shots 5,40,55 --out play.ppm
 *
 * --script  comma list of FRAME:MASK (hex) button states; a state persists
 *           until the next entry. Mask bits: 1 left, 2 right, 4 up, 8 down,
 *           16 O (z), 32 X (x).
 * --press-at F --buttons M : hold MASK from frame F on (simple hold).
 * --trace   print one CSV line per frame with the GameDebug state.
 * --shots a,b,c : dump PPMs at those frame numbers (out_NNN.ppm).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "p8.h"
#include "hires.h"

static const uint32_t palette[16] = {
    0x000000, 0x1D2B53, 0x7E2553, 0x008751,
    0xAB5236, 0x5F574F, 0xC2C3C7, 0xFFF1E8,
    0xFF004D, 0xFFA300, 0xFFEC27, 0x00E436,
    0x29ADFF, 0x83769C, 0xFF77A8, 0xFFCCAA,
};

uint32_t p8_time_ms(void) { return 0; }

/* host audio stub: the PICO-8 sound engine drives this instead of PSG hardware */
void p8s_plat_init(void) { }
void p8s_plat_voice(int ch, int on, int freq, int vol5, int wave)
{
    (void)ch; (void)on; (void)freq; (void)vol5; (void)wave;
}

/* Dump the active canvas as PPM: the 256x240 hi-res screen on title/entry/
 * day, else the 128x128 play field. scale 0 picks 2 for hi-res (512x480)
 * and 4 for the play field (512x512) so previews are comparable sizes. */
static void write_ppm(const char *path, int scale)
{
    FILE *f = fopen(path, "wb");
    int hires = game_hires_active();
    const uint16_t *fb = hires ? hires_screen : p8_screen;
    int w = hires ? HIRES_W : P8_SCREEN_W;
    int h = hires ? HIRES_H : P8_SCREEN_H;
    int wpr = hires ? HIRES_WORDS_PER_ROW : P8_SCREEN_WORDS_PER_ROW;
    int x, y, sx, sy;
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    if (scale <= 0) scale = hires ? 2 : 4;
    fprintf(f, "P6\n%d %d\n255\n", w * scale, h * scale);
    for (y = 0; y < h; y++) {
        for (sy = 0; sy < scale; sy++) {
            for (x = 0; x < w; x++) {
                uint16_t wd = fb[y * wpr + (x >> 2)];
                uint32_t c = palette[(wd >> ((3 - (x & 3)) << 2)) & 15];
                unsigned char rgb[3];
                rgb[0] = (unsigned char)(c >> 16);
                rgb[1] = (unsigned char)(c >> 8);
                rgb[2] = (unsigned char)c;
                for (sx = 0; sx < scale; sx++) fwrite(rgb, 1, 3, f);
            }
        }
    }
    fclose(f);
    printf("wrote %s\n", path);
}

static void print_trace(int frame)
{
    GameDebug d;
    game_debug(&d);
    printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,"
           "%d,%d,%d,%d,%d,%d,%d,%d\n",
           frame, d.mode, d.lvl, d.px, d.py, d.grounded, d.stun, d.nectar,
           d.nfollowers, d.carried, d.nfresh, d.nspent, d.nready, d.banked,
           d.nectars_done, d.score, d.score_hi, d.exit_open, d.level_complete,
           d.game_over, d.tally_shown, d.tally_total, d.time_s, d.card,
           d.nenemies, d.nfrogs, d.ncocoons, d.nopen, d.hum_on, d.hum_x,
           d.hum_cd, d.spawn_flash);
}

#define MAX_SCRIPT 128

int main(int argc, char **argv)
{
    int level = 0, frames = 0, scale = 0, press_at = -1, trace = 0, warp = 0;
    uint32_t seed = 0x0bee0001u, drive = 0;
    const char *out = "frame.ppm";
    int sframe[MAX_SCRIPT], i;
    uint32_t smask[MAX_SCRIPT];
    int nscript = 0, shot_i = 0, nshots = 0, shots[32];

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--level") && i + 1 < argc) level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = (uint32_t)strtoul(argv[++i], 0, 0);
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--press-at") && i + 1 < argc) press_at = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--buttons") && i + 1 < argc) drive = (uint32_t)strtoul(argv[++i], 0, 0);
        else if (!strcmp(argv[i], "--trace")) trace = 1;
        else if (!strcmp(argv[i], "--warp") && i + 1 < argc) warp = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) {
            const char *p = argv[++i];
            while (*p) {
                int f;
                uint32_t m;
                if (sscanf(p, "%d:%x", &f, &m) == 2) {
                    if (nscript < MAX_SCRIPT) { sframe[nscript] = f; smask[nscript] = m; nscript++; }
                }
                while (*p && *p != ',') p++;
                if (*p == ',') p++;
            }
        } else if (!strcmp(argv[i], "--shots") && i + 1 < argc) {
            const char *p = argv[++i];
            while (*p && nshots < 32) {
                shots[nshots++] = atoi(p);
                while (*p && *p != ',') p++;
                if (*p == ',') p++;
            }
        } else {
            fprintf(stderr, "usage: %s [--level 0..4] [--frames N] [--seed N] [--scale S]\n"
                            "          [--script f:mask,...] [--press-at F --buttons MASK]\n"
                            "          [--trace] [--shots n1,n2,...] --out file.ppm\n", argv[0]);
            return 2;
        }
    }

    p8_init();
    p8_srand(seed);
    game_init(level);
    if (warp) game_debug_start_level(warp);

    if (trace)
        printf("frame,mode,lvl,px,py,grounded,stun,nectar,nfol,carried,nfresh,nspent,"
               "nready,banked,nectars,score,score_hi,exit_open,level_done,game_over,"
               "tally_shown,tally_total,time_s,card,"
               "nenemies,nfrogs,ncocoons,nopen,hum_on,hum_x,hum_cd,spawn_flash\n");

    for (i = 0; i <= frames; i++) {
        uint32_t b = 0;
        int j, set = 0;
        for (j = 0; j < nscript; j++)
            if (sframe[j] <= i) { b = smask[j]; set = 1; }
        if (press_at >= 0 && i >= press_at) { b = drive; set = 1; }
        if (set) game_set_buttons(b);

        if (i > 0) game_update();
        game_draw();

        if (trace) print_trace(i);
        while (shot_i < nshots && shots[shot_i] == i) {
            char name[1024];
            snprintf(name, sizeof(name), "%.*s_%03d.ppm", (int)(strlen(out) - 4), out, i);
            write_ppm(name, scale);
            shot_i++;
        }
    }
    write_ppm(out, scale);
    return 0;
}
