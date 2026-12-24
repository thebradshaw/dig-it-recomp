// Draws gameplay, the menu and the maps natively. The original draws a 320x200 picture 23 times a
// second; patches note down what goes into each of those pictures, and this
// file draws the same things again at any width, and at any moment between two
// of the game's own frames.
#include "enhance.h"
#include "host.h"

#define FRAME_TIME (6.0 / TICK_HZ)      // the game waits six ticks per frame
#define DRAWS 4096
#define MAPS 16

typedef struct {
    u32 key;               // tells which object this is, to find it in the previous frame
    u32 data;              // where its picture is in memory
    s16 x, y, px, py;      // level position now and in the previous frame
    s16 clip;              // nothing is drawn below this level line
    s16 period;            // repeats at this distance (snow, dust), or 0
    u8 kind, ui, w, h, map;    // ui: x and y are places on
                               // the screen, 1 = at the edges, 2 = in the middle
} Draw;

typedef struct {
    int kind, width, camx, camy, sway, tick, layers, parallax, front, front_at, count, maps, moved;
    double time;
    u8 map[MAPS][16];
    Draw draw[DRAWS];
} Scene;

static Scene scenes[3], *cur = &scenes[0], *old = &scenes[1], *next = &scenes[2];
static int recording, ready, flips, seen, hud;

#define DS sel_base[game_entry[4] >> 3]
static int dw(u16 at) { return (s16)r16(DS, at); }
static u16 arg(int n) { return r16(S_ss.base, (u16)(R.sp + 2 * n)); }
static u16 word(u32 a) { return mem[a & (MEM_SIZE - 1)] | mem[(a + 1) & (MEM_SIZE - 1)] << 8; }
static u8 byte(u32 a) { return mem[a & (MEM_SIZE - 1)]; }

// Worlds 1 and 3 draw to the VGA card's four planes. Worlds 2 and 4 use plain
// rows of pixels in memory, and their level sways: each line is shifted by a
// table that moves on with every frame.
static int planar(void) { return dw(0x7A54) != 0; }

// ---- Noting down what the game draws ---------------------------------------

void scene_begin(int kind) {
    next->kind = kind;
    next->width = kind == MAP ? (dw(0x129E) == 4 ? 320 : 960) : dw(0x7B2E);
    hud = 0;
    next->count = next->maps = next->layers = next->front = 0;
    recording = 1;
}

// The game shows a new page. The first one after a gameplay frame is that frame
// itself, which is already on the screen; any other is something else.
void scene_flip(void) {
    if (flips) flips--;
    else ready = 0;
}

// Some screens after a level, such as the map, do not always show a new page
// that way, so leaving the level counts too.
void scene_leave(void) { recording = ready = flips = 0; }

void scene_hud(int on) { hud = on; }
int scene_ready(void) { return ready ? 1 + flips : 0; }

void scene_layers(int parallax) {
    if (!recording) return;
    next->camx = arg(3);
    next->camy = arg(2);
    next->parallax = parallax;
    next->tick = dw(0x7A5E);
    next->sway = planar() ? -1 : dw(0xC63A) / 2;
    next->layers = 1;
}

void scene_front(int page) {
    if (!recording) return;
    next->front = page < 0 ? arg(4) : page;
    next->front_at = next->count;
}

static Draw *add(int kind, int x, int y, u32 data) {
    static Draw spare;
    Draw *d = next->count < DRAWS ? &next->draw[next->count++] : &spare;
    *d = (Draw){.key = (u32)arg(0) << 16 ^ R.si << 3 ^ kind, .data = data, .x = x, .y = y, .px = x, .py = y, .clip = 32767, .kind = kind};
    return d;
}

static u32 picture(int id) { return sel_base[r16(DS, 0x175E + id * 2) >> 3] + r16(DS, 0x224E + id * 2); }

void scene_sprite(int kind) {
    seen = 0;
    if (!recording) return;
    u16 from = arg(0);
    u32 p = picture(R.ax);
    int x = (s16)R.cx, y = (s16)R.dx, w = word(p), h = word(p + 2);
    int sx = x - dw(0x1476), sy = y - dw(0x1478);
    if (cfg.wide) seen = kind != SHADOW && sx + w >= -107 && sx < NORMAL_W + 107 && sy + h >= 0 && sy < VIEW_H;
    if (sy + h < -40 || sy > VIEW_H + 40) return;
    int ui = hud ? 1 : from == 0x1482 ? 2 : 0;        // status display, messages
    Draw *d = add(kind, ui ? sx : x, ui ? sy : y, p);
    d->ui = ui;
    d->w = w > 255 ? 255 : w;
    if (dw(0xD0C6) != 199) d->clip = dw(0x1478) + dw(0xD0C6);
    if (from == 0x2100) d->period = 336;
}

// The game remembers which objects are visible, for example to let them shoot.
void scene_seen(void) { if (seen) w16(DS, 0x7864, 0xFFFF); }

// Moving platforms are painted into the level itself.
void scene_platform(void) {
    if (!recording || R.bx) return;
    u32 p = S_es.base + R.di;
    Draw *d = add(PLATFORM, (s16)R.cx, (s16)R.dx, p);
    d->w = word(p);
    d->h = word(p + 2);
}

void scene_pixel(void) {
    if (!recording) return;
    add(PIXEL, (s16)R.cx + dw(0x1476), (s16)R.dx + dw(0x1478), byte(DS + 0x7B22));
}

void scene_dust(int color) {
    if (!recording || R.di >= 64000) return;
    Draw *d = add(DUST, R.di % 320 + dw(0x1476), R.di / 320 + dw(0x1478), color);
    d->key = R.si << 3 ^ DUST;
    d->period = 320;
}

void scene_glyph(void) {
    if (!recording) return;
    u32 page = sel_base[r16(DS, 0x7A60 + r16(DS, 0xCF5C) * 2) >> 3];
    Draw *d = add(GLYPH, (s16)R.si, (s16)R.di, page + R.bx * 320 + R.ax);
    d->w = R.cx - R.ax + 1;
    d->h = R.dx - R.bx + 1;
    d->ui = hud ? 1 : 2;
    const u8 *m = mem + DS + 0xD0C8;
    if (!next->maps || memcmp(next->map[next->maps - 1], m, 16)) {
        if (next->maps == MAPS) next->maps--;
        memcpy(next->map[next->maps++], m, 16);
    }
    d->map = next->maps - 1;
}

// Part of a page of pictures, on the menu and the maps.
void scene_blit(void) {
    if (!recording) return;
    u16 from = arg(0) == 0x312 ? arg(11) : arg(0);      // through the wrapper at 4:02F1, or directly
    u32 page = sel_base[r16(DS, 0x7A60 + r16(DS, 0xCF5C) * 2) >> 3];
    Draw *d = add(BLIT, (s16)R.si + dw(0x1476), (s16)R.di + dw(0x1478), page + R.bx * 320 + R.ax);
    d->key = (u32)from << 16 ^ BLIT;
    d->w = R.cx - R.ax + 1;
    d->h = R.dx - R.bx + 1;
    if (from == 0x370) d->period = 336;                 // bubbles
}

static int apart(int a, int b) { return a > b ? a - b : b - a; }

void scene_end(void) {
    if (!recording) return;
    recording = 0;
    if (!next->layers) return;
    flips = 1;
    double now = plat_time();
    plat_video_lock();
    Scene *s = next;
    next = old;
    old = cur;
    cur = s;
    // Steady steps look smoother than the exact moments the game thread woke up.
    s->time = old->time + FRAME_TIME;
    if (!ready || now - s->time > 0.012 || s->time - now > 0.012) s->time = now;
    else s->time += (now - s->time) * 0.1;
    s->moved = ready && apart(s->camx, old->camx) < 40 && apart(s->camy, old->camy) < 40;
    if (s->moved) {
        int j = 0;
        for (int i = 0; i < s->count; i++) {
            Draw *d = &s->draw[i];
            if (!old->count) continue;
            for (int k = 0; k < old->count; k++) {        // usually the next one
                const Draw *o = &old->draw[(j + k) % old->count];
                if (o->key != d->key) continue;
                int ox = o->x;
                if (d->period) {
                    int step = (d->x - s->camx) - (ox - old->camx);
                    if (step > d->period / 2) ox += d->period;
                    if (step < -d->period / 2) ox -= d->period;
                }
                if (apart(d->x, ox) < 40 && apart(d->y, o->y) < 40) { d->px = ox; d->py = o->y; }
                j = (j + k + 1) % old->count;
                break;
            }
        }
    }
    ready = 1;
    plat_video_unlock();
}

// ---- Drawing ----------------------------------------------------------------

static u8 *pic;
static int W, vx, vy;           // picture width, level position of its top left corner
static const u8 *shade;         // colours a shadow may produce
static int deep;                // shadows are twice as dark in worlds 2 and 4

static void put(int x, int y, u8 c) { if ((unsigned)x < (unsigned)W && (unsigned)y < VIEW_H) pic[y * W + x] = c; }

// Columns of runs: 80h+n skips n lines, n is followed by n pixels, FFh ends a column.
static void draw_columns(const Draw *d, int x, int y, int bottom) {
    u32 p = d->data;
    int w = word(p);
    if (w > 640) return;
    p += 4;
    for (int c = 0; c < w; c++) {
        int sx = x + (d->kind == SPRITE_FLIPPED ? w - 1 - c : c), sy = y;
        for (int guard = 0; guard < 400; guard++) {
            int n = byte(p++);
            if (n == 0xFF) break;
            if (n & 0x80) { sy += n & 0x7F; continue; }
            for (; n; n--, sy++) {
                u8 v = byte(p++);
                if (sy > bottom || (unsigned)sx >= (unsigned)W || (unsigned)sy >= VIEW_H) continue;
                u8 *q = &pic[sy * W + sx];
                if (d->kind != SHADOW) *q = v;
                else if (shade[(u8)((v << deep) + *q)]) *q += v << deep;
            }
        }
    }
}

static int mix(int a, int b, double t) { double v = a + (b - a) * t; return (int)(v + 65536.5) - 65536; }
static int mod(int a, int n) { a %= n; return a < 0 ? a + n : a; }

// Where column x of a row is, from the start of that row.
static u16 column(int x, int flat) { return flat ? x : (x & 3) * 0x4000 + (x >> 2); }

// ---- The menu ---------------------------------------------------------------

// The menu is a cave 640 wide with two boards in it, each made to fill a 320
// wide screen. For the wide view the boards move apart so that each has a whole
// screen to itself. The cave goes on beyond its ends turned around, and the
// part between the boards is drawn forward, back and forward again.
enum {
    CAVE = 640, SIDE = (WIDE_W - NORMAL_W) / 2,
    TURN_BACK = 336, TURN_ON = 283,                     // between the boards, which take 43-274 and 345-613
    GAP = 2 * (TURN_BACK - TURN_ON) + 1,                // = WIDE_W - NORMAL_W: how much further apart they are
};

static int cave_column(int at) {                        // the column of the original to draw at a wide position
    int x = at - SIDE;
    if (x < 0) return -1 - x;
    if (x > TURN_BACK) x = x <= TURN_BACK + GAP / 2 + 1 ? 2 * TURN_BACK + 1 - x : x - GAP;
    return x < CAVE ? x : 2 * CAVE - 1 - x;
}

static void draw_menu_layers(void) {
    int flat = !planar();
    for (int y = 0; y < VIEW_H; y++) {
        int b = mod((vy >> 1) + y, 200) * 2, row = (vy + y) * 2;
        u32 near_row = sel_base[r16(DS, 0x7B3A + row) >> 3], mask_row = sel_base[r16(DS, 0x87BA + row) >> 3];
        u32 back_row = sel_base[r16(DS, 0x943A + b) >> 3];
        u16 near_off = r16(DS, 0xA0BA + row), back_off = r16(DS, 0xB9BA + b);
        for (int x = 0; x < W; x++) {
            int at = vx + x, c = cave_column(at);
            // The far edges reach the boards again: rock from between the boards goes there instead.
            if (at < SIDE && c > 40 && y >= 28 && y < 152) c = 342 - (c - 41);
            if (at >= SIDE + GAP + CAVE && c < 616 && y >= 12 && y < 162) c = 276 + (615 - c);
            u16 o = near_off + column(c, flat);
            pic[y * W + x] = byte(near_row + o) | (byte(mask_row + o) & byte(back_row + (u16)(back_off + column(mod(vx * 3 / 8 + x - SIDE, 640), flat))));
        }
    }
}

// The floor of the cave under every 16th column from 48 on, where the animals walk.
static const u8 cave_floor[] = {178, 176, 175, 173, 173, 178, 182, 184, 183, 180, 178, 176, 178, 178, 173, 168, 165, 166,
    169, 172, 175, 179, 182, 185, 184, 182, 179, 176, 177, 180, 183, 180, 178, 180, 181, 181};
static int floor_at(int x) {
    int n = (int)sizeof cave_floor, i = x < 48 ? 0 : (x - 48) / 16, f = (x - 48) & 15;
    if (i >= n - 1 || x < 48) return cave_floor[i ? n - 1 : 0];
    return (cave_floor[i] * (16 - f) + cave_floor[i + 1] * f) / 16;
}

// Moves something the menu draws to its place in the wide cave. What is on a
// board stays on it; the animals on the floor walk the whole longer way.
static void menu_place(const Draw *d, int *x, int *y) {
    int level = *x + vx, middle = level + 16;
    if (d->kind == BLIT || *y + vy < 100) { *x += middle < (TURN_BACK + TURN_ON) / 2 ? SIDE : SIDE + GAP; return; }
    int first = 54, last = 603, at = first + SIDE + (middle - first) * (last - first + GAP) / (last - first);
    *x += at - middle;
    *y += floor_at(cave_column(at)) - floor_at(middle);
}

// ---- The level --------------------------------------------------------------

static void draw_layers(const Scene *s, int left, int right) {
    int flat = s->sway >= 0, level = s->width;
    int drift = s->tick + 8 + (vx >> 1);            // the sky behind some maps moves by itself
    for (int y = 0; y < VIEW_H; y++) {
        int r = (vy + y) * 2, b = mod((vy >> 1) + y, 200) * 2;
        u32 near_row = sel_base[r16(DS, 0x7B3A + r) >> 3], mask_row = sel_base[r16(DS, 0x87BA + r) >> 3];
        u32 back_row = sel_base[r16(DS, 0x943A + b) >> 3];
        u16 near_off = r16(DS, 0xA0BA + r), back_off = r16(DS, 0xB9BA + b);
        u32 sky[3] = {sel_base[r16(DS, 0x95CA + r) >> 3], sel_base[r16(DS, 0x975A + r) >> 3], sel_base[r16(DS, 0x98EA + y * 2) >> 3]};
        u16 hill_off = r16(DS, 0xBCDA + r), sky_off = r16(DS, 0xBE6A + y * 2);
        u8 *q = pic + y * W;
        int sway = flat ? dw(0xC63C + mod(s->sway + vy + y, 200) * 2) : 0;
        for (int x = left; x < right; x++) {
            int lx = vx + x - sway;
            lx = mod(lx, 2 * level), lx = lx < level ? lx : 2 * level - 1 - lx;   // turned around beyond the ends
            u16 o = near_off + column(lx, flat);
            u8 v = byte(near_row + o);
            if (s->parallax == 2) {
                u16 h = hill_off + column((vx >> 1) + x, flat);
                v |= byte(mask_row + o) & (byte(sky[0] + h) | (byte(sky[1] + h) & byte(sky[2] + (u16)(sky_off + column(mod(drift + x, 320), flat)))));
            } else if (s->parallax) {
                int bx = mod((vx >> 1) + x - sway, 640);
                v |= byte(mask_row + o) & byte(back_row + (u16)(back_off + column(bx, flat)));
            }
            q[x] = v;
        }
    }
}

// Lifts a platform out of the level, so that it can be drawn between two places.
static void lift_platform(const Scene *s, const Draw *d, int left, int right) {
    if (!s->parallax) return;
    for (int i = 0; i < d->h; i++) {
        int y = d->y + i - vy;
        if ((unsigned)y >= VIEW_H) continue;
        int b = mod((vy >> 1) + y, 200) * 2;
        u32 back_row = sel_base[r16(DS, 0x943A + b) >> 3];
        u16 back_off = r16(DS, 0xB9BA + b);
        for (int c = 0; c < d->w; c++) {
            int x = d->x + c - vx, bx = mod((vx >> 1) + x, 640);
            if (x >= left && x < right && byte(d->data + 4 + i * d->w + c))
                pic[y * W + x] = byte(back_row + (u16)(back_off + column(bx, s->sway >= 0)));
        }
    }
}

// The foreground is two strips, along the top and the bottom of the level. It
// moves twice as fast as the level. Each has a start and a length per column.
static void draw_front(const Scene *s, int left, int right) {
    u32 page = sel_base[r16(DS, 0x7A60 + s->front * 2) >> 3];
    int below = 2 * ((s->kind == MAP ? VIEW_H : dw(0x7B34)) - VIEW_H - vy);
    // The menu's two resting places show the same part of this as in the original.
    int shift = s->kind == MENU && W > NORMAL_W ? vx * 3 / 2 - SIDE : vx * 2;
    for (int x = left; x < right; x++) {
        u32 e = page + mod(shift + x, 960) * 4;
        int n = word(e + 2) - 2 * vy;
        u16 at = word(e) + 2 * vy;
        for (int y = 0; y < n && y < VIEW_H; y++) put(x, y, byte(page + (u16)(at + y)));
        n = word(e + 0xF02) - below;
        at = word(e + 0xF00) + below;
        for (int y = 0; y < n && y < VIEW_H; y++) put(x, VIEW_H - 1 - y, byte(page + (u16)(at + y)));
    }
}

static void draw_one(const Scene *s, const Draw *d, int x, int y, int bottom) {
    switch (d->kind) {
    case SPRITE: case SPRITE_FLIPPED: case SHADOW: draw_columns(d, x, y, bottom); break;
    case PIXEL: case DUST: put(x, y, d->data); break;
    case PLATFORM:
        for (int i = 0; i < d->h; i++)
            for (int c = 0; c < d->w; c++) {
                u8 v = byte(d->data + 4 + i * d->w + c);
                if (v) put(x + c, y + i, v);
            }
        break;
    case BLIT:
        for (int i = 0; i < d->h; i++)
            for (int c = 0; c < d->w; c++) {
                u8 v = byte(d->data + i * 320 + c);
                if (v) put(x + c, y + i, v);
            }
        break;
    case GLYPH:
        for (int i = 0; i < d->h; i++)
            for (int c = 0; c < d->w; c++) {
                u8 v = byte(d->data + i * 320 + c);
                if (v) put(x + c, y + i, s->map[d->map][v & 15]);
            }
        break;
    }
}

void scene_draw(u8 *out, int width, double now) {
    const Scene *s = cur;
    pic = out;
    W = width;
    deep = s->sway >= 0;
    shade = mem + sel_base[(4 * 16 + 7) >> 3] + (deep ? 0x1AF0 : 0x19F0);
    double t = cfg.fps == 23 || !s->moved ? 1 : (now - s->time) / FRAME_TIME;
    t = t < 0 ? 0 : t > 1 ? 1 : t;

    int level = s->width, left = 0, right = W;
    vx = s->moved ? mix(old->camx, s->camx, t) : s->camx;
    vy = s->moved ? mix(old->camy, s->camy, t) : s->camy;
    int menu = s->kind == MENU && W > NORMAL_W;
    if (menu) {                                     // rounded once, after widening
        int to = s->camx * WIDE_W / NORMAL_W;
        vx = s->moved ? mix(old->camx * WIDE_W / NORMAL_W, to, t) : to;
    }
    else if (W > NORMAL_W && !(s->kind == MAP && level < W)) {
        vx -= (W - NORMAL_W) / 2;
        if (vx > level - W) vx = level - W;
        if (vx < 0) vx = 0;
        if (level < W) {
            vx = -((W - level) / 2);
            left = -vx;
            right = left + level;
        }
    }
    else if (W > NORMAL_W) vx -= SIDE;              // the last map is one screen; its sides are mirrored
    memset(out, 0, W * VIEW_H);
    if (menu) draw_menu_layers();
    else draw_layers(s, left, right);
    if (t < 1) for (int i = 0; i < s->count; i++) if (s->draw[i].kind == PLATFORM) lift_platform(s, &s->draw[i], left, right);

    for (int i = 0; i <= s->count; i++) {
        if (s->front && i == s->front_at) draw_front(s, left, right);
        if (i == s->count) break;
        const Draw *d = &s->draw[i];
        if (d->ui) {
            int x = mix(d->px, d->x, t), y = mix(d->py, d->y, t), extra = right - left - NORMAL_W, mid = d->x + d->w / 2;
            x += left;                              // a narrow level has its own edges
            x += d->ui == 2 ? extra / 2 : mid < NORMAL_W / 2 ? 0 : extra;
            draw_one(s, d, x, y, VIEW_H);
            continue;
        }
        if (d->kind == PLATFORM && t >= 1) continue;
        int x = mix(d->px, d->x, t) - vx, y = mix(d->py, d->y, t) - vy;
        if (menu) menu_place(d, &x, &y);
        draw_one(s, d, x, y, d->clip - vy);
        if (d->period && W > NORMAL_W) {
            int row = d->kind == DUST;
            draw_one(s, d, x + d->period, y - row, VIEW_H);
            draw_one(s, d, x - d->period, y + row, VIEW_H);
        }
    }
    for (int y = 0; y < VIEW_H && (left || right < W); y++) {
        memset(out + y * W, 0, left);
        memset(out + y * W + right, 0, W - right);
    }
}
