// Interface between the emulated DOS services (host.c), sound (audio.c) and
// whatever shows the picture and reads the keyboard (platform_*.c).
#pragma once
#include "x86.h"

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
void vga_render(u32 *argb);                           // 320x200 pixels
int host_quitting(void);

// Platform side
void plat_init(const Options *o);
double plat_time(void);              // seconds since start
void plat_pump(void);                // read input, may call host_key
void plat_present(void);             // called after each finished frame
void plat_wait(double until);        // sleep until plat_time() reaches this
void plat_shutdown(void);
void fatal(const char *fmt, ...);

// Sound, called with the same function numbers as the original driver
void audio_init(void);
void audio_call(void);               // SI selects the function
void audio_mix(s16 *stereo, int frames, int rate);

// Archives
u8 *xrs_load(const char *name, u32 *size);
const char *data_path(const char *name);
