// Replaces the sound driver inside DIGIT.EXE. The game calls it through
// host_int with a function number in SI; see docs/ARCHITECTURE.md.
#include "host.h"
#include "music.h"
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
static struct { const Blob *smp; double pos; int volume; } voices[VOICES];   // volume: 0..256
static int next_voice, slot, sfx_on = 1, music_on = 1, sfx_step = 16;
static double tick_phase;

static void load_song(Blob *b) {
    char name[16];
    const u8 c[8] = {R.al, R.ah, R.bl, R.bh, R.cl, R.ch, R.dl, R.dh};
    int n = 0;
    while (n < 8 && c[n] > ' ') { name[n] = c[n]; n++; }
    strcpy(name + n, ".DAT");
    free(b->data);
    b->data = xrs_load(name, &b->size);
}

static void play_song(const Blob *b) {
    plat_audio_lock();
    if (b->data && music_on) music_play(b->data, b->size);
    else music_stop(0);
    plat_audio_unlock();
}

void audio_init(void) {
    char name[16];
    music_reset(RATE);
    music_volume(0);
    for (int i = 0; i < SFX_COUNT; i++) {
        snprintf(name, sizeof name, "FX_%s.SMP", sfx_names[i]);
        sfx[i].data = xrs_load(name, &sfx[i].size);
    }
    song.data = xrs_load("MAIN.DAT", &song.size);
}

static void play_sfx(int n, int volume) {
    if (!sfx_on || n >= SFX_COUNT || !sfx[n].data) return;
    volume = volume < 0 ? 0 : volume > 15 ? 7 : volume / 2;
    plat_audio_lock();
    voices[next_voice].smp = &sfx[n];
    voices[next_voice].pos = 0;
    voices[next_voice].volume = sfx_step * (volume + 1);
    next_voice = (next_voice + 1) % VOICES;
    plat_audio_unlock();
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
        double fx = 0;
        for (int i = 0; i < VOICES; i++) {
            if (!voices[i].smp) continue;
            const Blob *b = voices[i].smp;
            u32 p = (u32)voices[i].pos;
            if (p + 1 >= b->size) { voices[i].smp = NULL; continue; }
            double f = voices[i].pos - p;
            fx += ((s8)b->data[p] * (1 - f) + (s8)b->data[p + 1] * f) * voices[i].volume;
            voices[i].pos += (double)SMP_HZ / RATE;
        }
        fx = fx > 32512 ? 32512 : fx < -32512 ? -32512 : fx;    // the driver clips its mix too
        for (int s = 0; s < 2; s++) {
            double v = fm[s] * 2 + fx;
            out[s] = v > 32767 ? 32767 : v < -32768 ? -32768 : (s16)v;
        }
    }
}
