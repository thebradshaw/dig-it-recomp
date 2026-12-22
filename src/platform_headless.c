// Runs the game with no window, on a simulated clock. Used by the tests.
// Script lines on standard input: "<seconds> down|up <scancode>",
// "<seconds> shot <file.ppm>" and "<seconds> quit".
#include "host.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static double now, next_at = -1;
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
    static u32 px[64000];
    vga_render(px);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6 320 200 255\n");
    for (int i = 0; i < 64000; i++) { fputc(px[i] >> 16, f); fputc(px[i] >> 8 & 255, f); fputc(px[i] & 255, f); }
    fclose(f);
}

void plat_init(const Options *o) { (void)o; next_line(); }
double plat_time(void) { return now; }
void plat_pump(void) {
    now += 1e-3;
    while (now >= next_at) {
        if (!strcmp(verb, "quit")) { host_quit(0); next_at = 1e18; return; }
        if (!strcmp(verb, "shot")) shot(arg);
        else { int c = strtol(arg, NULL, 0); host_key(c & 127, c >> 8 == 0xE0, !strcmp(verb, "down")); }
        next_line();
    }
}
void plat_present(void) {}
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
    if (argc < 3) { fprintf(stderr, "usage: %s DATA_DIR SAVE_DIR < script\n", argv[0]); return 2; }
    Options o = {argv[1], argv[2], argc, argv};
    plat_init(&o);
    host_run(&o);
    fprintf(stderr, "exit after %.2f simulated seconds\n", now);
    return 0;
}
