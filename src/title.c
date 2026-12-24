// The company logo and the title for the wide view. Both are pictures of a
// lit wall that gets dark towards the edges: here the light reaches as much
// further as the view is wider, and the wall goes on. On the title, creatures
// walk past in a movie; they are cut out of its frames and drawn natively, so
// that they cross the whole view, and move smoothly.
#include "host.h"
#include "enhance.h"
#include <math.h>
#include <stdlib.h>

enum { SIDE = (WIDE_W - NORMAL_W) / 2, FRAMES = 420 };

// How the wall is lit, from its middle outwards: evenly at first, then less and less.
static double light(double r) {
    static const double from[] = {0, 0.78, 0.85, 0.90, 0.95, 1.00, 1.06, 99}, level[] = {1, 1, 0.75, 0.53, 0.34, 0.23, 0.17, 0.17};
    int i = 1;
    while (r > from[i]) i++;
    return level[i - 1] + (level[i] - level[i - 1]) * (r - from[i - 1]) / (from[i] - from[i - 1]);
}

// Distance from the middle of the wall, 1 = where the light ends; x is in the original picture.
static double distance(int x, int y, double width, double height, double shape) {
    return pow(pow(fabs(x - 160) / (width / 2), shape) + pow(fabs(y - 99) / height, shape), 1 / shape);
}

static u32 seed;
static int chance(int n) { seed = seed * 1664525 + 1013904223; return (int)((seed >> 8) % (u32)n); }

static int bright(const u8 *c) { return c[0] > c[1] ? c[0] > c[2] ? c[0] : c[2] : c[1] > c[2] ? c[1] : c[2]; }

// The colour number of the grey nearest to each brightness.
static void find_greys(const u8 *pal, u8 grey[64]) {
    for (int v = 0; v < 64; v++) {
        int best = 999;
        for (int i = 0; i < 256; i++) {
            const u8 *c = pal + i * 3;
            int off = abs(bright(c) - v);
            if (abs(c[0] - c[1]) <= 1 && abs(c[1] - c[2]) <= 1 && off < best) { best = off; grey[v] = i; }
        }
    }
}

// ---- The company logo: paw prints on a speckled wall -----------------------

static u8 wide_logo[WIDE_W * VIEW_H];

int logo_open(void) {
    enum { PX = 31, PY = 57, PW = 40, PH = 35, ACROSS = 48, DOWN = 80 };    // one paw, and how far apart they are
    u8 pal[768], grey[64], *pic = pictures_load("PPLOGO.SPF", 1, pal);
    if (!pic) return 0;
    find_greys(pal, grey);
    grey[0] = grey[1] = grey[2] = pic[0];                       // the unlit wall
    seed = 1;
#define AT(x, y) bright(pal + pic[(y) * NORMAL_W + (x)] * 3)
    u8 paw[PH][PW] = {{0}};
    for (int y = 0; y < PH; y++)
        for (int x = 0; x < PW; x++) {
            int sum = 0;
            for (int k = 0; k < 9; k++) sum += AT(PX + x + k % 3 - 1, PY + y + k / 3 - 1);
            if (sum > 57) paw[y][x] = AT(PX + x, PY + y);
        }
    for (int y = 0; y < VIEW_H; y++)
        for (int i = 0; i < WIDE_W; i++) {
            int x = i - SIDE, inside = x >= 0 && x < NORMAL_W, v;
            double r = distance(x, y, WIDE_W, 103, 2.2);
            int column = (x - PX + 10 * ACROSS) / ACROSS, px = (x - PX + 10 * ACROSS) % ACROSS;
            int py = (y - PY + 2 * DOWN + column % 2 * DOWN / 2) % DOWN, print = px < PW && py < PH ? paw[py][px] : 0;
            if (print) v = (int)(print * light(r - 0.06) / 2 + 0.5) * 2;
            else v = chance(1000) < (light(r) - 0.17) * 1200 ? AT(30 + chance(50), 92 + chance(20)) : 2;
            // The logo and its lettering stay clear of all this.
            int busy = y < 138 ? x >= 112 && x < 252 : x >= 20 && x < 272;
            if (inside && (busy || distance(x, y, NORMAL_W, 103, 2.2) < 0.78 || AT(x, y) >= v)) wide_logo[y * WIDE_W + i] = pic[y * NORMAL_W + x];
            else wide_logo[y * WIDE_W + i] = grey[v];
        }
#undef AT
    free(pic);
    return 1;
}

void logo_draw(u8 *out) { memcpy(out, wide_logo, sizeof wide_logo); }

// ---- The title: rock -------------------------------------------------------

static u8 wide_rock[WIDE_W * VIEW_H];

// New rock is made of square pieces of the picture's own, from above and below
// the lettering, laid over each other with soft edges.
static void paint_rock(const u8 *pic, const u8 *pal) {
    enum { REACH = 20, STEP = 28, SOFT = 12 };
    static const int strips[2][4] = {{66, 254, 6, 48}, {66, 254, 147, 190}};
    static float sum[VIEW_H][WIDE_W], weight[VIEW_H][WIDE_W];
    const double MEAN = 6.8;                                    // brightness of the lit rock
    u8 grey[64];
    find_greys(pal, grey);
    memset(sum, 0, sizeof sum);
    memset(weight, 0, sizeof weight);
    seed = 3;
    for (int cy = 0; cy < VIEW_H + REACH; cy += STEP)
        for (int cx = 0; cx < WIDE_W + REACH; cx += STEP) {
            const int *s = strips[chance(2)];
            int sx = s[0] + REACH + chance(s[1] - s[0] - 2 * REACH + 1), sy = s[2] + REACH + chance(s[3] - s[2] - 2 * REACH + 1);
            for (int dy = -REACH; dy < REACH; dy++)
                for (int dx = -REACH; dx < REACH; dx++) {
                    int x = cx + dx, y = cy + dy, from = (sy + dy) * NORMAL_W + sx + dx;
                    if (x < 0 || x >= WIDE_W || y < 0 || y >= VIEW_H) continue;
                    double edge = REACH - fmax(fabs(dx + 0.5), fabs(dy + 0.5)), w = edge < SOFT ? edge / SOFT : 1;
                    double rock = bright(pal + pic[from] * 3) / (MEAN * light(distance(sx + dx, sy + dy, NORMAL_W, 95, 3)));
                    sum[y][x] += (float)(w * (rock - 1));
                    weight[y][x] += (float)(w * w);
                }
        }
    for (int y = 0; y < VIEW_H; y++)
        for (int i = 0; i < WIDE_W; i++) {
            int x = i - SIDE, inside = x >= 0 && x < NORMAL_W, lettering = x >= 42 && x < 282 && y >= 52 && y < 142;
            double lit = light(distance(x, y, WIDE_W, 95, 3)), share = 1;
            if (inside) share = lettering ? 0 : (lit / light(distance(x, y, NORMAL_W, 95, 3)) - 1.05) / 0.35;
            u8 own = inside ? pic[y * NORMAL_W + x] : 0;
            if (share <= 0) { wide_rock[y * WIDE_W + i] = own; continue; }
            if (share > 1) share = 1;
            double v = fmax(0, 1 + sum[y][x + SIDE] / sqrt(weight[y][x + SIDE])) * MEAN * lit;
            v = bright(pal + own * 3) * (1 - share) + v * share;
            wide_rock[y * WIDE_W + i] = grey[v > 63 ? 63 : (int)(v + 0.5)];
        }
}

// ---- The title: creatures --------------------------------------------------

// Each one moves at an even speed, and its poses repeat. Where the movie's edge
// cuts it off, the same pose from another time is used. The green one stops
// and turns around, so it is here three times.
typedef struct {
    int speed, period;          // pixels each frame, frames until the same pose
    int first, last;            // frames of the movie it is in
    int x, y, w, h;             // its box; x is for frame 0
    int from, to;               // when to draw it, if it doesn't just walk out of view
} Creature;
enum { EVER = 9999 };
static const Creature creatures[] = {
    { 8, 10,   1,  44,   -36, 164, 32, 36, -EVER, EVER},        // the hero
    { 8, 10,  20,  63,  -192, 166, 41, 34, -EVER, EVER},        // three purple dinosaurs
    { 8, 10,  28,  71,  -256, 166, 41, 34, -EVER, EVER},
    { 8, 10,  36,  79,  -320, 166, 41, 34, -EVER, EVER},
    { 4,  9,  30, 117,  -153, 101, 36, 27, -EVER, EVER},        // the pink bird
    { 2, 10,  36, 128,  -116, 168, 38, 32, -EVER, 128},         // the green dinosaur
    { 0, 78, 129, 206,   130, 164, 54, 36, 129, 206},
    {-2, 10, 207, 298,   555, 169, 38, 31, 207, EVER},
    {-6,  9,  50, 109,   618,  44, 46, 22, -EVER, EVER},        // bats
    {-6,  9,  59, 118,   672,  37, 46, 22, -EVER, EVER},
    { 6,  9,  86, 145,  -560,   8, 46, 22, -EVER, EVER},
    { 6,  9, 203, 262, -1262,  26, 46, 22, -EVER, EVER},
    {-6,  9, 220, 280,  1642, 111, 46, 22, -EVER, EVER},
    {-8, 10, 270, 315,  2474, 166, 41, 34, -EVER, EVER},        // the purple ones again, and the hero after them
    {-8, 10, 278, 323,  2538, 166, 41, 34, -EVER, EVER},
    {-8, 10, 286, 331,  2602, 166, 41, 34, -EVER, EVER},
    {-3, 10, 301, 415,  1221, 164, 24, 36, -EVER, EVER},
};
enum { CREATURES = sizeof creatures / sizeof *creatures };
static u16 *poses[CREATURES];                                   // colour number + 1, 0 = see-through
static u8 rock[NORMAL_W * VIEW_H];

static int alone(int i, int frame) {
    const Creature *c = &creatures[i];
    int x = c->x + c->speed * frame;
    if (x < 0 || x + c->w > NORMAL_W) return 0;
    for (int k = 0; k < CREATURES; k++) {
        const Creature *o = &creatures[k];
        int ox = o->x + o->speed * frame;
        if (k != i && frame >= o->first && frame <= o->last && ox < x + c->w && ox + o->w > x && o->y < c->y + c->h && o->y + o->h > c->y) return 0;
    }
    return 1;
}

int title_open(void) {
    static int ready;
    if (ready) return 1;
    u8 pal[768], *movie = pictures_load("DIGTITLE.ANI", FRAMES, pal);
    if (!movie) return 0;
    memcpy(rock, movie, sizeof rock);
    paint_rock(rock, pal);
    for (int i = 0; i < CREATURES; i++) {
        const Creature *c = &creatures[i];
        poses[i] = calloc((size_t)c->period * c->w * c->h, sizeof(u16));
        if (!poses[i]) { free(movie); return 0; }
        for (int f = c->first; f <= c->last; f++) {
            if (!alone(i, f)) continue;
            u16 *q = poses[i] + (f - c->first) % c->period * c->w * c->h;
            for (int y = c->y; y < c->y + c->h; y++)
                for (int x = c->x + c->speed * f, end = x + c->w; x < end; x++, q++) {
                    u8 v = movie[(f * VIEW_H + y) * NORMAL_W + x];
                    if (v != rock[y * NORMAL_W + x]) *q = v + 1;
                }
        }
    }
    free(movie);
    return ready = 1;
}

// The counter of the original's loop runs from 1 to 419. The wide view needs
// some time before and after, for the way through its sides.
int title_first(void) { return cfg.wide ? -7 : 1; }
int title_last(void) { return cfg.wide ? 433 : FRAMES - 1; }
int title_inside(int frame) { return frame >= 1 && frame < FRAMES; }

void title_draw(u8 *out, int width, double time) {
    int side = (width - NORMAL_W) / 2, frame = (int)floor(time);
    memcpy(out, width == WIDE_W ? wide_rock : rock, (size_t)width * VIEW_H);
    for (int i = 0; i < CREATURES; i++) {
        const Creature *c = &creatures[i];
        if (frame < c->from || frame > c->to) continue;
        int left = (int)floor(c->x + c->speed * time + 0.5) + side, pose = (frame - c->first) % c->period;
        if (left >= width || left + c->w <= 0) continue;
        const u16 *q = poses[i] + (pose < 0 ? pose + c->period : pose) * c->w * c->h;
        for (int y = c->y; y < c->y + c->h; y++)
            for (int x = left; x < left + c->w; x++, q++)
                if (*q && x >= 0 && x < width) out[y * width + x] = (u8)(*q - 1);
    }
}
