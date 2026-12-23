// Replaces the sound driver inside DIGIT.EXE. The game calls it through
// host_int with a function number in SI; see docs/ARCHITECTURE.md.
#include "enhance.h"
#include "host.h"
#include "music.h"
#include <math.h>
#include <stdlib.h>

#define RATE 48000
#define SMP_HZ 10989            // Sound Blaster time constant 0xA5
#define VOICES 8
#define SLOTS 4

static const char *const sfx_names[] = {
    "FIRE", "POP", "FIREG", "SNAIL", "HRLDR", "DUGHT", "GEM", "INFLT", "XTRA", "ROCK",
    "GOLD", "FB", "FBHIT", "GHIT", "WRONG", "BAT", "CLICK", "HITBS", "BSFR",
};
#define SFX_COUNT (int)(sizeof sfx_names / sizeof *sfx_names)

typedef struct { u8 *data; u32 size; } Blob;
static Blob sfx[SFX_COUNT], song, slots[SLOTS];
typedef struct { const Blob *smp; double pos; int volume; } Voice;            // volume: 0..256
static Voice voices[VOICES];

// The same effects cleaned up, at the output rate. A voice that is cut off to
// make room moves to `ending` and fades out instead of stopping with a click.
#define ENDING (RATE / 200)
static struct { float *data; u32 size; } clean[SFX_COUNT];
static struct { Voice v; int left; } ending[VOICES];
static int next_voice, slot, sfx_on = 1, music_on = 1, sfx_step = 16;
static double tick_phase;

static void load_song(Blob *b) {
    char name[16];
    const u8 c[8] = {R.al, R.ah, R.bl, R.bh, R.cl, R.ch, R.dl, R.dh};
    int n = 0;
    while (n < 8 && c[n] > ' ') { name[n] = c[n]; n++; }
    strcpy(name + n, ".DAT");
    free(b->data);
    b->data = xrs_load("DIGITX.XRS", name, &b->size);
}

static void play_song(const Blob *b) {
    plat_audio_lock();
    if (b->data && music_on) music_play(b->data, b->size);
    else music_stop(0);
    plat_audio_unlock();
}

// Resamples one effect with a windowed sinc (the Sound Blaster's steps, and
// plain interpolation, add a hiss of mirrored high notes), removes its constant
// offset, turns the noise floor down where nothing plays, and fades both ends.
static void clean_sfx(int n) {
    enum { HALF = 16, WINDOW = SMP_HZ / 100 };
    const double pi = 3.14159265358979;
    const s8 *in = (const s8 *)sfx[n].data;
    int size = (int)sfx[n].size, out_size = (int)((double)size * RATE / SMP_HZ);
    if (!in || size < 2 * WINDOW) return;
    float *src = malloc(size * sizeof *src), *out = malloc(out_size * sizeof *out);
    if (!src || !out) { free(src); free(out); return; }

    double low = in[0], gain = 1;
    for (int i = 0; i < size; i++) {
        low += (in[i] - low) * (2 * pi * 20 / SMP_HZ);
        src[i] = (float)(in[i] - low);
    }
    for (int i = 0; i < out_size; i++) {
        double at = (double)i * SMP_HZ / RATE, sum = 0, weight = 0;
        int mid = (int)at;
        for (int k = mid - HALF + 1; k <= mid + HALF; k++) {
            double x = at - k, w = (0.5 + 0.5 * cos(pi * x / HALF)) * (fabs(x) < 1e-9 ? 1 : sin(pi * x) / (pi * x));
            weight += w;
            if (k >= 0 && k < size) sum += src[k] * w;
        }
        // Loudness over the next hundredth of a second, so the start of a sound is not softened.
        int from = mid < size - WINDOW ? mid : size - WINDOW;
        double power = 0;
        for (int k = 0; k < WINDOW; k++) power += src[from + k] * src[from + k];
        double rms = sqrt(power / WINDOW), want = rms >= 2 ? 1 : rms / 2;
        gain += (want - gain) * (want > gain ? 0.05 : 0.001);
        double edge = 1, fade_in = i / (RATE * 0.001), fade_out = (out_size - 1 - i) / (RATE * 0.008);
        if (fade_in < edge) edge = fade_in;
        if (fade_out < edge) edge = fade_out;
        out[i] = (float)(sum / weight * gain * edge);
    }
    free(src);
    clean[n].data = out;
    clean[n].size = out_size;
}

// One output sample of a voice; clears the voice at its end.
static double voice_next(Voice *v) {
    const Blob *b = v->smp;
    int n = (int)(b - sfx);
    double s;
    if (cfg.clean_audio && clean[n].data) {
        u32 p = (u32)(v->pos * RATE / SMP_HZ + 0.5);
        if (p >= clean[n].size) { v->smp = NULL; return 0; }
        s = clean[n].data[p];
    } else {
        u32 p = (u32)v->pos;
        if (p + 1 >= b->size) { v->smp = NULL; return 0; }
        double f = v->pos - p;
        s = (s8)b->data[p] * (1 - f) + (s8)b->data[p + 1] * f;
    }
    v->pos += (double)SMP_HZ / RATE;
    return s * v->volume;
}

// Rounds off the loudest peaks instead of cutting them flat.
static double soft_limit(double v) {
    const double knee = 24000, room = 32767 - knee;
    double a = fabs(v);
    if (a <= knee) return v;
    a = knee + room * tanh((a - knee) / room);
    return v < 0 ? -a : a;
}

void audio_init(void) {
    char name[16];
    music_reset(RATE);
    music_volume(0);
    for (int i = 0; i < SFX_COUNT; i++) {
        snprintf(name, sizeof name, "FX_%s.SMP", sfx_names[i]);
        sfx[i].data = xrs_load("DIGITX.XRS", name, &sfx[i].size);
        clean_sfx(i);
    }
    song.data = xrs_load("DIGITX.XRS", "MAIN.DAT", &song.size);
}

static void play_sfx(int n, int volume) {
    if (!sfx_on || n >= SFX_COUNT || !sfx[n].data) return;
    volume = volume < 0 ? 0 : volume > 15 ? 7 : volume / 2;
    plat_audio_lock();
    if (voices[next_voice].smp) {
        ending[next_voice].v = voices[next_voice];
        ending[next_voice].left = ENDING;
    }
    voices[next_voice].smp = &sfx[n];
    voices[next_voice].pos = 0;
    voices[next_voice].volume = sfx_step * (volume + 1);
    next_voice = (next_voice + 1) % VOICES;
    plat_audio_unlock();
}

int audio_song(const char *name) {
    static u8 *data;
    u32 size = 0;
    u8 *next = name ? xrs_load("DIGITX.XRS", name, &size) : NULL;
    plat_audio_lock();
    music_reset(RATE);
    int ok = next && music_play(next, size);
    plat_audio_unlock();
    free(data);
    data = next;
    return ok;
}

static int level(int v) {               // settings go from 0 to 10
    v = v * 256 / 10;
    return v < 1 ? 1 : v > 256 ? 256 : v;
}

static void wait_for_music(void) {
    while (music_playing()) host_idle();
}

void audio_call(void) {
    switch (R.si) {
    case 0x10: play_sfx(R.bx, (s16)R.ax); break;
    case 0x11: music_on = R.bx != 0; sfx_on = R.ax != 0; if (!music_on) play_song(&song); break;
    case 0x12: R.ax = 1; break;
    case 0x13: R.ax = sfx_on; break;
    case 0x14: R.ax = music_on; break;
    case 0x15:
        plat_audio_lock();
        music_volume(level((s16)R.bx) & 0xFF);
        sfx_step = level((s16)R.ax) / 8;
        if (!sfx_step) sfx_step = 32;   // the driver does this too
        plat_audio_unlock();
        break;
    case 0x16: R.ax = music_playing(); break;
    case 0x17: play_song(&song); break;
    case 0x18: plat_audio_lock(); music_stop(3); plat_audio_unlock(); break;
    case 0x19: wait_for_music(); break;
    case 0x1A:
        plat_audio_lock();
        music_stop(R.ax ? 3 : 0);
        plat_audio_unlock();
        wait_for_music();
        break;
    case 0x1B: load_song(&song); break;
    case 0x1C: load_song(&slots[slot]); break;
    case 0x1D: slot = R.ax & (SLOTS - 1); break;
    case 0x1E: play_song(&slots[R.ax & (SLOTS - 1)]); break;
    default: fatal("Sound function %02x is not implemented", R.si);
    }
}

// Called with the audio lock held. With no buffer, time passes but nothing is
// generated, which is much faster for tests.
void audio_mix(s16 *out, int frames) {
    if (!out) {
        for (tick_phase += (double)MUSIC_HZ * frames / RATE; tick_phase >= 1; tick_phase -= 1) music_tick();
        return;
    }
    for (; frames--; out += 2) {
        tick_phase += (double)MUSIC_HZ / RATE;
        if (tick_phase >= 1) { tick_phase -= 1; music_tick(); }
        s16 fm[2];
        music_sample(fm);
        if (cfg.clean_audio) fm[1] = fm[0];     // one-channel music; the chip puts the right side a step late
        double fx = 0;
        for (int i = 0; i < VOICES; i++) {
            if (voices[i].smp) fx += voice_next(&voices[i]);
            if (cfg.clean_audio && ending[i].left && ending[i].v.smp)
                fx += voice_next(&ending[i].v) * --ending[i].left / ENDING;
        }
        if (!cfg.clean_audio) fx = fx > 32512 ? 32512 : fx < -32512 ? -32512 : fx;    // the driver clips its mix too
        for (int s = 0; s < 2; s++) {
            double v = fm[s] * 2 + fx;
            if (cfg.clean_audio) v = soft_limit(v);
            out[s] = v > 32767 ? 32767 : v < -32768 ? -32768 : (s16)v;
        }
    }
}
