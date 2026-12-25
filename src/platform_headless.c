// Runs the game with no window, on a simulated clock. Used by the tests.
// Script lines on standard input: "<seconds> down|up <scancode>",
// "<seconds> shot <file.ppm>", "<seconds> poke <offset>=<value>" (a word in the
// game's data segment), "<seconds> peek <offset>",
// "<seconds> set <setting>=<value>", "<seconds> compare"
// (the native gameplay picture against the original's) and "<seconds> quit".
#include "enhance.h"
#include "host.h"
#include "recomp.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static double now, next_at = -1, mixed;
static FILE *wav;                       // raw 48 kHz stereo sound, if asked for
static char verb[16], arg[256];

static void next_line(void) {
    char line[320];
    next_at = 1e18;
    while (fgets(line, sizeof line, stdin)) {
        double t;
        arg[0] = 0;
        if (sscanf(line, "%lf %15s %255s", &t, verb, arg) >= 2) { next_at = t; return; }
    }
}

static void shot(const char *path) {
    static u32 px[WIDE_W * VIEW_H];
    int w = host_picture(px);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6 %d %d 255\n", w, VIEW_H);
    for (int i = 0; i < w * VIEW_H; i++) { fputc(px[i] >> 16, f); fputc(px[i] >> 8 & 255, f); fputc(px[i] & 255, f); }
    fclose(f);
}

static void compare(void) {             // prints when the native picture is not the original one
    static int frames, bad, worst;
    int box[4], n = host_compare(box);
    if (n >= 0) { frames++; bad += n > 0; if (n > worst) worst = n; }
    if (!strcmp(arg, "report")) fprintf(stderr, "compared %d frames, %d differ, at most %d pixels\n", frames, bad, worst);
    else if (n > 0 && arg[0]) { fprintf(stderr, "%.3f: %d pixels differ in %d,%d-%d,%d\n", now, n, box[0], box[1], box[2], box[3]); }
}

void plat_init(const Options *o) { (void)o; next_line(); }
double plat_time(void) { return now; }
long long plat_date(void) { return 1000000000; }     // the game's random numbers start from this: always the same

static void mix(void) {
    while (mixed < now) {
        s16 buf[160];
        audio_mix(wav ? buf : NULL, 80);
        mixed += 80 / 48000.0;
        if (wav) fwrite(buf, 2, 160, wav);
    }
}
void plat_ready(void) {}
void plat_audio_lock(void) {}
void plat_audio_unlock(void) {}

void plat_pump(void) {
    now += 1e-3;
    mix();
    while (now >= next_at) {
        if (!strcmp(verb, "quit")) { host_quit(0); next_at = 1e18; return; }
        if (!strcmp(verb, "shot")) shot(arg);
        else if (!strcmp(verb, "compare")) compare();
        else if (!strcmp(verb, "peek")) fprintf(stderr, "%.3f peek %s %d\n", now, arg, (s16)r16(sel_base[game_entry[4] >> 3], strtol(arg, NULL, 0)));
        else if (!strcmp(verb, "set")) settings_set(arg);
        else if (!strcmp(verb, "poke")) {
            char *v;
            u16 at = strtol(arg, &v, 0);
            if (*v == '=') w16(sel_base[game_entry[4] >> 3], at, strtol(v + 1, NULL, 0));
        }
        else { int c = strtol(arg, NULL, 0); host_key(c & 127, c >> 8 == 0xE0, !strcmp(verb, "down")); }
        next_line();
    }
}
void plat_video_lock(void) {}
void plat_video_unlock(void) {}
void plat_wait(double t) { if (t > now) now = t; }
void plat_shutdown(void) {}

void fatal(const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vfprintf(stderr, fmt, a);
    fputc('\n', stderr);
    abort();
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s DATA_DIR SAVE_DIR [SOUND.raw] < script\n", argv[0]); return 2; }
    Options o = {argv[2]};
    data_set_dir(argv[1]);
    settings_load(o.save_dir);
    if (argc > 3) wav = fopen(argv[3], "wb");
    plat_init(&o);
    char error[256];
    if (!recomp_build(error, sizeof error)) fatal("%s", error);
    host_run(&o);
    fprintf(stderr, "exit after %.2f simulated seconds\n", now);
    if (wav) fclose(wav);
    return 0;
}
