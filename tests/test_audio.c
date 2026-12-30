/* tests/test_audio.c - host test for the v5 PICO-8 audio engine.
 * The platform hook is replaced by a recorder so we can check the exact
 * voice parameters the PSG would receive. */
#include <stdio.h>
#include <string.h>

#include "game_internal.h"
#include "p8_sound.h"

uint32_t p8_time_ms(void) { return 0; }

static int init_calls, voice_calls;
static int v_on[4], v_freq[4], v_vol[4], v_wave[4];

void p8s_plat_init(void) { init_calls++; }
void p8s_plat_voice(int ch, int on, int freq, int vol5, int wave)
{
    voice_calls++;
    if (ch < 0 || ch > 3) return;
    v_on[ch] = on; v_freq[ch] = freq; v_vol[ch] = vol5; v_wave[ch] = wave;
}

static int checks, fails;
#define CHECK(cond, msg) do { \
    checks++; \
    if (cond) { printf("ok   %s\n", msg); } \
    else { printf("FAIL %s  (line %d)\n", msg, __LINE__); fails++; } \
} while (0)

static void ticks(int n) { while (n-- > 0) p8s_tick(); }

int main(void)
{
    int i, f0;

    memset(v_on, 0, sizeof(v_on));
    p8s_init();
    CHECK(init_calls == 1, "p8s_init calls the platform init hook");

    /* sfx 0: one note, pitch 24 (C4 = 428 divider), wave 5 (organ), vol 5 */
    p8s_sfx(0, 3);
    CHECK(v_on[3] == 1 && v_freq[3] == 428, "sfx 0 -> PSG voice on ch3 at divider 428 (C4)");
    CHECK(v_wave[3] == 5 && v_vol[3] == 22, "sfx 0 -> wave 5 (organ), vol5 22 (PICO-8 vol 5)");
    ticks(8);
    CHECK(v_on[3] == 1, "voice still sounding for all 8 ticks of the note");
    ticks(1);
    CHECK(v_on[3] == 0, "voice switches off when the sfx runs out of notes (speed 8)");

    /* pitch table spot checks: sfx 2 = single note pitch 28; sfx 4 = pitch 36 */
    p8s_sfx(2, 3);
    CHECK(v_freq[3] == 339, "sfx 2 pitch 28 -> divider 339 (E4)");
    p8s_sfx(4, 3);
    CHECK(v_freq[3] == 214, "sfx 4 pitch 36 -> divider 214 (C5)");
    p8s_sfx(-1, 3);
    CHECK(v_on[3] == 0, "sfx(-1, ch) silences the channel");

    /* slide (effect 1): sfx 15 note 3 (pitch 19) slides to note 4 (pitch 22) */
    p8s_sfx(15, 3);
    ticks(22);                          /* notes 0..2 take 7 ticks each; 22nd tick = note 3 */
    f0 = v_freq[3];
    ticks(6);
    CHECK(f0 == 571, "slide starts at note pitch 19 (divider 571)");
    CHECK(v_freq[3] < f0 && v_freq[3] >= 480, "slide glides up towards pitch 22 (divider 480)");

    /* arpeggio (effect 6): sfx 5 note 3 (pitch 36) cycles 36, 40, 43 every 2 ticks */
    p8s_sfx(5, 3);
    ticks(3 * 6);                       /* arrive at note 3 (speed 6) */
    {
        int lo = 9999, hi = 0;
        for (i = 0; i < 6; i++) {
            ticks(1);
            if (v_freq[3] < lo) lo = v_freq[3];
            if (v_freq[3] > hi) hi = v_freq[3];
        }
        CHECK(lo != hi && lo < hi, "arpeggio fast changes pitch within the note");
    }
    p8s_sfx(-1, 3);

    /* music pattern 0: channels 0..2 = sfx 24/28/32, channel 3 excluded by mask 7 */
    p8s_music(0, 7);
    CHECK(p8s_music_pattern() == 0, "music(0, 7) starts pattern 0");
    CHECK(v_on[0] == 1 && v_freq[0] == 679 && v_wave[0] == 1 && v_vol[0] == 27,
          "pattern 0 ch0: sfx 24 note0 -> pitch 16, tilted saw, vol 6");
    CHECK(v_on[1] == 1 && v_on[2] == 1, "pattern 0 channels 1 and 2 are playing");
    CHECK(v_on[3] == 0, "channel 3 is not part of the music mask (sfx channel)");

    /* pattern 0 lasts 32 notes * speed 16 = 512 audio ticks, then pattern 1 */
    ticks(512);
    CHECK(p8s_music_pattern() == 1, "pattern advances to 1 after 512 ticks");
    ticks(512 * 3);                     /* through 2 and 3 (pattern 3 has loop end) */
    CHECK(p8s_music_pattern() == 0, "loop-end flag on pattern 3 jumps back to pattern 0");

    /* hurry loop: pattern 4 -> 5 -> 4, each 32*12 = 384 ticks */
    p8s_music(4, 7);
    CHECK(p8s_music_pattern() == 4, "music(4, 7) starts the hurry loop");
    ticks(384);
    CHECK(p8s_music_pattern() == 5, "hurry pattern advances 4 -> 5 after 384 ticks");
    ticks(384);
    CHECK(p8s_music_pattern() == 4, "hurry loop returns 5 -> 4");

    /* sfx on the sfx channel (3) while music plays leaves 0..2 alone */
    p8s_sfx(13, 3);
    CHECK(v_on[3] == 1 && p8s_music_pattern() == 4, "sfx on channel 3 plays over the music");
    p8s_sfx(-1, 3);

    p8s_music_stop();
    CHECK(p8s_music_pattern() == -1 && v_on[0] == 0 && v_on[1] == 0 && v_on[2] == 0,
          "music stop silences the music channels and clears the pattern");

    printf("\n%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
