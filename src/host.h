// Interface between the emulated DOS services (host.c), sound (audio.c) and
// whatever shows the picture and reads the keyboard (platform_*.c).
#pragma once
#include "x86.h"
#include <stdio.h>

#define TICK_HZ 140          // rate of the original sound driver's timer

typedef struct {
    const char *save_dir;    // folder for settings and saved games
} Options;

// Game side
void host_run(const Options *o);
void host_key(u8 scancode, int extended, int down);   // set-1 scancodes
void host_quit(int code);
int host_picture(u32 *argb);                          // newest picture: returns its width, 200 lines, at most WIDE_W x VIEW_H
int host_compare(int box[4]);                         // pixels that scene.c draws differently and where, or -1
int host_quitting(void);
void host_idle(void);                                 // show the picture and wait for the next tick

// Platform side
void plat_init(const Options *o);
void plat_ready(void);               // the sound mixer may be called from here on
double plat_time(void);              // seconds since start
long long plat_date(void);           // the date and time as C's time() gives it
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
int audio_song(const char *name);    // plays a song outside the game, NULL for silence
void audio_call(void);               // SI selects the function
void audio_mix(s16 *stereo, int frames);    // 48 kHz; called with the audio lock held

// The player's game files (data.c). They are only ever read.
typedef struct { u8 *data; u32 size; } GameFile;
enum { GAME_FILES = 7 };
extern const char *const game_files[GAME_FILES];
int has_game(const char *dir);                       // are all of them there?
int known_program(const u8 *data, u32 size);         // is this MAIN.EXE the version this port is made for?
void data_set_dir(const char *dir);
const char *data_dir(void);
const GameFile *data_open(const char *name);
u8 *xrs_load(const char *archive, const char *name, u32 *size);  // copy of a file in an archive, or NULL
u8 *pictures_load(const char *name, int count, u8 *pal);           // 320x200 pictures from DIGIT0.XRS, or NULL
int find_file(const char *dir, const char *name, char *out, size_t n);
