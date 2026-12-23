// Interface between the emulated DOS services (host.c), sound (audio.c) and
// whatever shows the picture and reads the keyboard (platform_*.c).
#pragma once
#include "x86.h"
#include <stdio.h>

#define TICK_HZ 140          // rate of the original sound driver's timer

typedef struct {
    const char *data_dir;    // folder with the player's .XRS files
    const char *save_dir;    // folder for settings and saved games
    int argc;
    char **argv;
} Options;

// Game side
void host_run(const Options *o);
void host_key(u8 scancode, int extended, int down);   // set-1 scancodes
void host_quit(int code);
const char *host_data_dir(void);
int host_picture(u32 *argb);                          // newest picture: returns its width, 200 lines, at most WIDE_W x VIEW_H
int host_compare(int box[4]);                         // pixels that scene.c draws differently and where, or -1
int host_quitting(void);
void host_idle(void);                                 // show the picture and wait for the next tick

// Platform side
void plat_init(const Options *o);
void plat_ready(void);               // the sound mixer may be called from here on
double plat_time(void);              // seconds since start
void plat_pump(void);                // read input, may call host_key
void plat_wait(double until);        // sleep until plat_time() reaches this
void plat_video_lock(void);          // held while the picture is handed over
void plat_video_unlock(void);
void plat_audio_lock(void);
void plat_audio_unlock(void);
void plat_shutdown(void);
void fatal(const char *fmt, ...);

// Sound, called with the same function numbers as the original driver
void audio_init(void);
void audio_call(void);               // SI selects the function
void audio_mix(s16 *stereo, int frames);    // 48 kHz; called with the audio lock held

// The player's game files (data.c). They are only ever read.
typedef struct { u8 *data; u32 size; } GameFile;
const GameFile *data_open(const char *dir, const char *name);
u8 *xrs_load(const char *name, u32 *size);  // copy of a file from DIGITX.XRS, or NULL
int find_file(const char *dir, const char *name, char *out, size_t n);
