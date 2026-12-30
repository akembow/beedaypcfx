/* p8_sound.h - PICO-8 audio engine for the BEE DAY port (v5).
 *
 * Models PICO-8's 4-channel SFX/music player (1/120 s audio ticks) and drives
 * the platform through a single hook. On the PC-FX the hook programs the
 * SoundBox PSG (4 of its 6 channels, 32-step waveform RAM); the host and the
 * tests provide a stub.
 */
#ifndef P8_SOUND_H
#define P8_SOUND_H

#include <stdint.h>

#define P8S_CHANNELS 4
#define P8S_WAVES 8
#define P8S_WAVE_LEN 32

/* 32-step 5-bit waveforms, indexed by wave id (exposed for the platform). */
extern const uint8_t p8s_wave[P8S_WAVES][P8S_WAVE_LEN];

void p8s_init(void);
void p8s_tick(void);                     /* advance the player by 1/120 s */

/* PICO-8 bindings */
void p8s_sfx(int n, int channel);        /* sfx(n, channel); n < 0 stops the channel */
void p8s_music(int pattern, int mask);   /* music(pattern, 0, mask) */
void p8s_music_stop(void);               /* music(-1) */
int p8s_music_pattern(void);             /* current pattern, -1 when stopped */

/* Platform hook: ch 0..3; on = 0 silences the voice; freq = 12-bit PSG divider
 * (0 = silent); vol5 = 0..31; wave = 0..7 (index into p8s_wave). Called only
 * when a voice's parameters change. */
void p8s_plat_voice(int ch, int on, int freq, int vol5, int wave);
/* Platform hook: one-time setup (main volume, channel balance, ...). */
void p8s_plat_init(void);

#endif /* P8_SOUND_H */
