/* main_host.c - run the ported game logic on the development machine.
 *
 * The same p8.c / game.c that the PC-FX build uses runs here; the host only
 * supplies a clock stub, scripted buttons, and a PPM frame dump. This is how
 * every version is verified without a PC-FX BIOS or emulator:
 *
 *   bee_host --level 1 --frames 45 --out frame45.ppm
 *
 * PPM (P6) is written at 1x or --scale S; tools/ppm_to_png.py converts it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "p8.h"

static const uint32_t palette[16] = {
    0x000000, 0x1D2B53, 0x7E2553, 0x008751,
    0xAB5236, 0x5F574F, 0xC2C3C7, 0xFFF1E8,
    0xFF004D, 0xFFA300, 0xFFEC27, 0x00E436,
    0x29ADFF, 0x83769C, 0xFF77A8, 0xFFCCAA,
};

uint32_t p8_time_ms(void)
{
    return 0;
}

static void write_ppm(const char *path, int scale)
{
    FILE *f = fopen(path, "wb");
    int x, y, sx, sy;
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    fprintf(f, "P6\n%d %d\n255\n", P8_SCREEN_W * scale, P8_SCREEN_H * scale);
    for (y = 0; y < P8_SCREEN_H; y++) {
        for (sy = 0; sy < scale; sy++) {
            for (x = 0; x < P8_SCREEN_W; x++) {
                uint32_t c = palette[p8_screen[y * P8_SCREEN_W + x] & 15];
                unsigned char rgb[3];
                rgb[0] = (unsigned char)(c >> 16);
                rgb[1] = (unsigned char)(c >> 8);
                rgb[2] = (unsigned char)c;
                for (sx = 0; sx < scale; sx++)
                    fwrite(rgb, 1, 3, f);
            }
        }
    }
    fclose(f);
    printf("wrote %s\n", path);
}

int main(int argc, char **argv)
{
    int level = 0;
    int frames = 0;
    int scale = 4;
    uint32_t seed = 0x0bee0001u;
    uint32_t drive = 0;         /* button mask held after --press-at */
    int press_at = -1;
    const char *out = "frame.ppm";
    int i;
    int shot_i = 0;
    int shots[16];
    int nshots = 0;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--level") && i + 1 < argc) level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = (uint32_t)strtoul(argv[++i], 0, 0);
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--press-at") && i + 1 < argc) press_at = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--buttons") && i + 1 < argc) drive = (uint32_t)strtoul(argv[++i], 0, 0);
        else if (!strcmp(argv[i], "--shots") && i + 1 < argc) {
            char *p = argv[++i];
            while (*p && nshots < 16) {
                shots[nshots++] = atoi(p);
                while (*p && *p != ',') p++;
                if (*p == ',') p++;
            }
        } else {
            fprintf(stderr, "usage: %s [--level 0..4] [--frames N] [--seed N] [--scale S]\n"
                            "          [--shots n1,n2,...] [--press-at F --buttons MASK] --out file.ppm\n", argv[0]);
            return 2;
        }
    }

    p8_init();
    p8_srand(seed);
    game_init(level);

    for (i = 0; i <= frames; i++) {
        if (press_at >= 0 && i >= press_at) game_set_buttons(drive);
        if (i > 0) game_update();
        game_draw();
        while (shot_i < nshots && shots[shot_i] == i) {
            char name[1024];
            snprintf(name, sizeof(name), "%.*s_%03d.ppm",
                     (int)(strlen(out) - 4), out, i);
            write_ppm(name, scale);
            shot_i++;
        }
    }
    write_ppm(out, scale);
    return 0;
}
