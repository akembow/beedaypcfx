/* p8_sound.c - PICO-8 audio engine (SFX + music) for the BEE DAY port. */
#include "p8_sound.h"
#include "p8.h"
#include "p8_audio.h"

#include <string.h>

#include "p8_psg_div.inc"
#include "p8_sound_waves.inc"

/* ---- fixed-point helpers (self-contained; no dependency on game.c) ---- */
static inline int32_t smul(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 16); }

#define F1 ((int32_t)65536)
#define FI(n) ((int32_t)(n) << 16)

static inline int32_t semitone_sin(int ticks)
{
    /* vibrato LFO: 8 Hz at 120 ticks/s -> 0.066667 turns/tick (4369 in 16.16) */
    return p8_sin(ticks * 4369);
}

/* ---- voice state ---- */
typedef struct {
    int active;
    int is_music;
    int sfx;
    int note;            /* 0..31 */
    int tick;            /* audio ticks into the current note */
    int dur;             /* ticks per note (sfx speed) */
    int pitch, wave, vol, eff;
    int slide_to;        /* target pitch for effect 1 */
    int ls, le;          /* loop start / end (notes) */
    /* last values handed to the platform */
    int o_on, o_freq, o_vol, o_wave;
} Voice;

static Voice vc[P8S_CHANNELS];
static int music_playing, music_pat, music_start, music_mask, music_timer;

static const uint8_t vol5_tab[8] = { 0, 4, 9, 13, 18, 22, 27, 31 };

static int psg_div(int32_t semi)
{
    int idx, frac;
    if (semi <= 0) {
        /* below PICO-8 pitch 0: halve the frequency per octave (divider doubles) */
        int k = (-semi >> 16) + 1;
        int d = psg_div_tab[0];
        while (k-- > 0 && d < 2048) d <<= 1;
        return d > 4095 ? 4095 : d;
    }
    idx = semi >> 16;
    frac = semi & 0xFFFF;
    if (idx >= 128) return psg_div_tab[128];
    return psg_div_tab[idx] + (int)(((int32_t)(psg_div_tab[idx + 1] - psg_div_tab[idx]) * frac) >> 16);
}

static void emit_voice(int ch, Voice *v)
{
    int32_t semi = FI(v->pitch);
    int vol = v->vol;
    int32_t frac = (v->dur > 0) ? (int32_t)(((int32_t)v->tick << 16) / v->dur) : F1;
    int on, freq, vol5;
    if (frac > F1) frac = F1;

    switch (v->eff) {
    case 1:     /* slide to the next note's pitch */
        semi += smul(frac, FI(v->slide_to - v->pitch));
        break;
    case 2:     /* vibrato: +/- 0.5 semitone, 8 Hz */
        semi += smul(semitone_sin(v->tick), F1 / 2);
        break;
    case 3:     /* drop: down two octaves across the note */
        semi -= smul(frac, FI(24));
        break;
    case 4:     /* fade in */
        vol = (v->vol * v->tick) / v->dur;
        break;
    case 5:     /* fade out */
        vol = (v->vol * (v->dur - v->tick)) / v->dur;
        break;
    case 6:     /* arpeggio fast: 0,+4,+7 every 2 ticks */
    case 7:     /* arpeggio slow: every 4 ticks */
    {
        static const int arp[3] = { 0, 4, 7 };
        int per = (v->eff == 6) ? 2 : 4;
        semi += FI(arp[(v->tick / per) % 3]);
        break;
    }
    default:
        break;
    }
    if (vol < 0) vol = 0;
    if (vol > 7) vol = 7;

    on = vol > 0;
    freq = on ? psg_div(semi) : 0;
    vol5 = vol5_tab[vol];

    if (on != v->o_on || freq != v->o_freq || vol5 != v->o_vol || v->wave != v->o_wave) {
        p8s_plat_voice(ch, on, freq, vol5, v->wave);
        v->o_on = on;
        v->o_freq = freq;
        v->o_vol = vol5;
        v->o_wave = v->wave;
    }
}

static void load_note(Voice *v, int ni)
{
    const P8Sfx *s = &p8_sfx_table[v->sfx];
    int nexti, np, nw, nv, ne;
    v->note = ni;
    v->tick = 0;
    v->pitch = s->pitch[ni];
    v->wave = s->wave[ni];
    v->vol = s->vol[ni];
    v->eff = s->eff[ni];
    nexti = ni + 1;
    if (v->le > v->ls && nexti >= v->le) nexti = v->ls;
    if (nexti < 32) {
        np = s->pitch[nexti]; nw = s->wave[nexti]; nv = s->vol[nexti]; ne = s->eff[nexti];
        v->slide_to = (np || nw || nv || ne) ? np : v->pitch;
    } else {
        v->slide_to = v->pitch;
    }
}

static void stop_voice(int ch)
{
    Voice *v = &vc[ch];
    if (!v->active) return;
    if (v->o_on) {
        p8s_plat_voice(ch, 0, 0, 0, v->wave);
        v->o_on = 0;
    }
    v->active = 0;
    v->is_music = 0;
    v->o_freq = 0;
    v->o_vol = 0;
}

static void start_voice(int ch, int sfxnum, int is_music)
{
    Voice *v = &vc[ch];
    const P8Sfx *s;
    if (sfxnum < 0 || sfxnum >= P8_SFX_COUNT) return;
    s = &p8_sfx_table[sfxnum];
    if (s->speed == 0) { stop_voice(ch); return; }
    v->active = 1;
    v->is_music = is_music;
    v->sfx = sfxnum;
    v->dur = s->speed;
    v->ls = s->loop_start;
    v->le = s->loop_end;
    load_note(v, 0);
    emit_voice(ch, v);
}

void p8s_init(void)
{
    memset(vc, 0, sizeof(vc));
    for (int i = 0; i < P8S_CHANNELS; i++) vc[i].o_wave = -1;
    music_playing = 0;
    music_pat = music_start = 0;
    music_mask = 0;
    music_timer = 0;
    p8s_plat_init();
}

void p8s_sfx(int n, int channel)
{
    channel &= 3;
    if (n < 0) stop_voice(channel);
    else start_voice(channel, n, 0);
}

static void load_pattern(void)
{
    int ch, maxdur = 0;
    if (music_pat < 0 || music_pat >= P8_MUSIC_COUNT) { p8s_music_stop(); return; }
    for (ch = 0; ch < P8S_CHANNELS; ch++) {
        int idx;
        if (!((music_mask >> ch) & 1)) {
            if (vc[ch].active && vc[ch].is_music) stop_voice(ch);
            continue;
        }
        idx = p8_music_table[music_pat].ch[ch];
        if (idx < P8_SFX_COUNT && p8_sfx_table[idx].speed > 0) {
            int d = 32 * p8_sfx_table[idx].speed;
            if (d > maxdur) maxdur = d;
            start_voice(ch, idx, 1);
        } else if (vc[ch].active && vc[ch].is_music) {
            stop_voice(ch);
        }
    }
    music_timer = maxdur;
    if (maxdur == 0) p8s_music_stop();
}

void p8s_music(int pattern, int mask)
{
    if (pattern < 0) { p8s_music_stop(); return; }
    if (pattern >= P8_MUSIC_COUNT) return;
    music_playing = 1;
    music_start = pattern;
    music_pat = pattern;
    music_mask = mask & 0x0F;
    load_pattern();
}

int p8s_music_pattern(void)
{
    return music_playing ? music_pat : -1;
}

void p8s_music_stop(void)
{
    int ch;
    music_playing = 0;
    music_timer = 0;
    for (ch = 0; ch < P8S_CHANNELS; ch++)
        if (vc[ch].active && vc[ch].is_music) stop_voice(ch);
}

void p8s_tick(void)
{
    int ch;
    for (ch = 0; ch < P8S_CHANNELS; ch++) {
        Voice *v = &vc[ch];
        if (!v->active) continue;
        if (v->tick >= v->dur) {
            int n = v->note + 1;
            if (v->le > v->ls && n >= v->le) n = v->ls;
            if (n >= 32) { stop_voice(ch); continue; }
            load_note(v, n);
        }
        emit_voice(ch, v);
        v->tick++;
    }
    if (music_playing) {
        if (music_timer > 0) music_timer--;
        if (music_timer <= 0) {
            int cur = music_pat, next;
            if (p8_music_table[cur].flags & 2) next = music_start;   /* loop end */
            else next = cur + 1;
            if (next < P8_MUSIC_COUNT) {
                music_pat = next;
                load_pattern();
            } else {
                p8s_music_stop();
            }
        }
    }
}
