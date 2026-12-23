// The scenery behind the launcher: the game's world maps, drifting by in
// layers, and its logo. All of it is read from the player's own files.
#include <SDL3/SDL.h>
#include "launcher.h"
#include <stdlib.h>

enum { W = 320, H = 200, PIXELS = W * H, WORLDS = 4 };
typedef struct { SDL_Texture *near, *mid, *sky; } World;
static World worlds[WORLDS];
static SDL_Texture *logo;
static float logo_w, logo_h;
static double first;

// One 320x200 picture of an .MPF or .SPF file, drawn over what is in `pic`. The
// packing is the original's: see seg4:29FE. Returns where the next one starts.
static const u8 *unpack(const u8 *s, const u8 *end, u8 *pic) {
    int at = 0;
    while (at < PIXELS && end - s >= 34) {
        int op = *s >> 5, n = *s & 31, big = n << 8 | s[1], from, count;
        switch (op) {
        case 0: if (at + n + 1 > PIXELS) return NULL; memcpy(pic + at, s + 1, n + 1); at += n + 1; s += n + 2; break;
        case 1: at += big + 1; s += 2; break;
        case 2: at += n + 1; s += 1; break;
        case 3: if (at + 2 * big > PIXELS) return NULL; for (int i = 0; i < 2 * big; i++) pic[at++] = s[2 + (i & 1)]; s += 4; break;
        case 4: if (at + big + 1 > PIXELS) return NULL; memset(pic + at, s[2], big + 1); at += big + 1; s += 3; break;
        case 5: if (at + n + 1 > PIXELS) return NULL; memset(pic + at, s[1], n + 1); at += n + 1; s += 2; break;
        default:
            from = op == 6 ? at - big - 1 : s[1] | s[2] << 8;
            count = op == 6 ? s[2] + 1 : n + 1;
            s += 3;
            if (from < 0 || from + count > PIXELS || at + count > PIXELS) return NULL;
            for (; count >= 4; count -= 4, at += 4, from += 4) { u8 four[4]; memcpy(four, pic + from, 4); memcpy(pic + at, four, 4); }
            while (count--) pic[at++] = pic[from++];
        }
    }
    return at == PIXELS ? s : NULL;
}

// Reads the first `count` pictures of a file, side by side. `pal` gets its colours.
static u8 *pictures(const char *name, int count, u8 *pal) {
    u32 size;
    u8 *file = xrs_load("DIGIT0.XRS", name, &size), *all = calloc(count, PIXELS), pic[PIXELS] = {0};
    if (!file || !all || size < 774) goto bad;
    if (pal) memcpy(pal, file + 4, 768);
    // The last few packed bytes may be shorter than the longest operation.
    u8 *more = realloc(file, size + 64);
    if (!more) goto bad;
    file = more;
    memset(file + size, 0, 64);
    const u8 *s = file + 772;
    for (int i = 0; i < count; i++) {
        if (s + 2 > file + size) goto bad;
        const u8 *next = s + 2 + (s[0] | s[1] << 8);
        if (next > file + size || !unpack(s + 2, next + 34, pic)) goto bad;
        for (int y = 0; y < H; y++) memcpy(all + (y * count + i) * W, pic + y * W, W);
        s = next;
    }
    free(file);
    return all;
bad:
    free(file);
    free(all);
    return NULL;
}

// A texture of a picture; it is transparent where the mask is set.
static SDL_Texture *texture(SDL_Renderer *r, const u8 *pic, const u8 *mask, const u8 *pal, int w) {
    u32 *px = malloc((size_t)w * H * 4);
    SDL_Texture *t = pic && px ? SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, H) : NULL;
    if (t) {
        for (int i = 0; i < w * H; i++) {
            const u8 *c = pal + pic[i] * 3;
            px[i] = mask && mask[i] ? 0 : 0xFF000000 | c[0] * 255 / 63 << 16 | c[1] * 255 / 63 << 8 | c[2] * 255 / 63;
        }
        SDL_UpdateTexture(t, NULL, px, w * 4);
        if (!SDL_SetTextureScaleMode(t, SDL_SCALEMODE_PIXELART)) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    free(px);
    return t;
}

// The logo is painted on a stone board. The stone is taken away from the
// outside inwards, up to the green line around the letters.
static void load_logo(SDL_Renderer *r) {
    enum { X = 70, Y = 48, LW = 176, LH = 52 };
    static int stack[LW * LH * 4];
    u8 pal[768], *pic = pictures("MENU01.MPF", 1, pal), cut[LW * LH], out[LW * LH] = {0};
    if (!pic) return;
    for (int i = 0; i < LW * LH; i++) cut[i] = pic[(Y + i / LW) * W + X + i % LW];
    free(pic);
    int n = 0;
    for (int i = 0; i < LW * LH; i++) if (i < LW || i >= LW * (LH - 1) || i % LW == 0 || i % LW == LW - 1) stack[n++] = i;
    while (n) {
        int i = stack[--n], x = i % LW, y = i / LW;
        const u8 *c = pal + cut[i] * 3;
        if (out[i] || c[1] > c[0] + 8) continue;        // been here, or green
        out[i] = 1;
        if (x) stack[n++] = i - 1;
        if (x < LW - 1) stack[n++] = i + 1;
        if (y) stack[n++] = i - LW;
        if (y < LH - 1) stack[n++] = i + LW;
    }
    for (int i = 0; i < LW * LH; i++) {                 // stone shut in between the letters
        const u8 *c = pal + cut[i] * 3;
        if (c[2] > 16 && c[0] < c[2] + 8 && c[1] < c[2] + 8) out[i] = 1;
    }
    int x0 = LW, x1 = 0, y0 = LH, y1 = 0;
    for (int i = 0; i < LW * LH; i++) if (!out[i]) {
        x0 = SDL_min(x0, i % LW); x1 = SDL_max(x1, i % LW);
        y0 = SDL_min(y0, i / LW); y1 = SDL_max(y1, i / LW);
    }
    if (x1 <= x0) return;
    logo_w = (float)(x1 - x0 + 1);
    logo_h = (float)(y1 - y0 + 1);
    u32 *px = malloc((size_t)(logo_w * logo_h * 4));
    logo = px ? SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, (int)logo_w, (int)logo_h) : NULL;
    if (logo) {
        u32 *p = px;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                const u8 *c = pal + cut[y * LW + x] * 3;
                *p++ = out[y * LW + x] ? 0 : 0xFF000000 | c[0] * 255 / 63 << 16 | c[1] * 255 / 63 << 8 | c[2] * 255 / 63;
            }
        SDL_UpdateTexture(logo, NULL, px, (int)logo_w * 4);
        if (!SDL_SetTextureScaleMode(logo, SDL_SCALEMODE_PIXELART)) SDL_SetTextureScaleMode(logo, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(logo, SDL_BLENDMODE_BLEND);
    }
    free(px);
}

void backdrop_load(SDL_Renderer *r) {
    static const char *const behind[WORLDS][3] = {       // hills, what shows between them, sky
        {"MAP00BKF.SPF", "MAP00BKM.SPF", "MAP00SKY.SPF"}, {NULL, NULL, "MAP01BK.SPF"},
        {"MAP02BKF.SPF", "MAP02BKM.SPF", "MAP02SKY.SPF"}, {NULL, NULL, "MAP03BK.SPF"},
    };
    for (int i = 0; i < WORLDS; i++) {
        if (worlds[i].near) SDL_DestroyTexture(worlds[i].near);
        if (worlds[i].mid) SDL_DestroyTexture(worlds[i].mid);
        if (worlds[i].sky) SDL_DestroyTexture(worlds[i].sky);
        worlds[i] = (World){0};
    }
    if (logo) SDL_DestroyTexture(logo);
    logo = NULL;
    first = 0;
    if (!has_game(data_dir())) return;
    for (int i = 0; i < WORLDS; i++) {
        char name[16];
        u32 size;
        SDL_snprintf(name, sizeof name, "MAP%02d.PAL", i);
        u8 *pal = xrs_load("DIGIT0.XRS", name, &size);
        if (!pal || size < 768) { free(pal); continue; }
        SDL_snprintf(name, sizeof name, "MAP%02dF.MPF", i);
        u8 *near = pictures(name, 3, NULL);
        SDL_snprintf(name, sizeof name, "MAP%02dM.MPF", i);
        u8 *mask = pictures(name, 3, NULL);
        u8 *hills = behind[i][0] ? pictures(behind[i][0], 1, NULL) : NULL, *gaps = behind[i][1] ? pictures(behind[i][1], 1, NULL) : NULL;
        u8 *sky = pictures(behind[i][2], 1, NULL);
        const u8 *colors = pal + size - 768;
        if (mask) worlds[i].near = texture(r, near, mask, colors, 3 * W);
        if (gaps) worlds[i].mid = texture(r, hills, gaps, colors, W);
        worlds[i].sky = texture(r, sky, NULL, colors, W);
        free(pal); free(near); free(mask); free(hills); free(gaps); free(sky);
    }
    load_logo(r);
}

// Repeats a layer across the window, starting `shift` of its pixels in.
static void layer(SDL_Renderer *r, SDL_Texture *t, double shift, float zoom, int w, int h, u8 alpha) {
    if (!t) return;
    float tw = t->w * zoom, x = -(float)(shift - SDL_floor(shift / t->w) * t->w) * zoom;
    SDL_SetTextureAlphaMod(t, alpha);
    for (; x < w; x += tw) SDL_RenderTexture(r, t, NULL, &(SDL_FRect){x, 0, tw, (float)h});
}

static void draw_world(SDL_Renderer *r, const World *s, double age, int w, int h, u8 alpha) {
    float zoom = h / 240.f;                             // a pixel is 1.2 times as high as it is wide
    if (zoom * 3 * W < w) zoom = w / (3.f * W);
    double cam = SDL_min(20 + age * 9, 3 * W - w / zoom);
    layer(r, s->sky, cam / 4 + age * 3, zoom, w, h, alpha);
    layer(r, s->mid, cam / 2, zoom, w, h, alpha);
    layer(r, s->near, cam, zoom, w, h, alpha);
}

static void shade(SDL_Renderer *r, float x0, float x1, float h, float a0, float a1) {
    SDL_FColor l = {0.03f, 0.02f, 0.045f, a0}, k = {0.03f, 0.02f, 0.045f, a1};
    SDL_Vertex v[4] = {{{x0, 0}, l, {0, 0}}, {{x1, 0}, k, {0, 0}}, {{x1, h}, k, {0, 0}}, {{x0, h}, l, {0, 0}}};
    static const int index[6] = {0, 1, 2, 0, 2, 3};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, NULL, v, 4, index, 6);
}

void backdrop_draw(SDL_Renderer *r, int w, int h, double now) {
    enum { STAY = 40, FADE = 2 };                       // seconds for each world
    SDL_SetRenderDrawColor(r, 24, 18, 30, 255);
    SDL_RenderClear(r);
    if (!first) first = now;
    double t = now - first, age = SDL_fmod(t, STAY);
    int i = (int)(t / STAY) % WORLDS;
    if (worlds[i].near) {
        // The next world is drawn as a finished picture over this one, so that its layers don't shine through each other.
        static SDL_Texture *whole;
        static int whole_w, whole_h;
        draw_world(r, &worlds[i], age + FADE, w, h, 255);
        const World *next = &worlds[(i + 1) % WORLDS];
        if (age > STAY - FADE && next->near) {
            if (!whole || whole_w != w || whole_h != h) {
                if (whole) SDL_DestroyTexture(whole);
                whole = SDL_CreateTexture(r, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
                whole_w = w;
                whole_h = h;
            }
            if (whole) {
                SDL_SetRenderTarget(r, whole);
                draw_world(r, next, age - (STAY - FADE), w, h, 255);
                SDL_SetRenderTarget(r, NULL);
                SDL_SetTextureBlendMode(whole, SDL_BLENDMODE_BLEND);
                SDL_SetTextureAlphaMod(whole, (u8)(255 * (age - (STAY - FADE)) / FADE));
                SDL_RenderTexture(r, whole, NULL, NULL);
            }
        }
    }
    shade(r, 0, w * 0.42f, (float)h, 0.86f, 0.55f);
    shade(r, w * 0.42f, (float)w, (float)h, 0.55f, 0.35f);
}

int backdrop_logo(SDL_Renderer *r, float x, float y, float width) {
    if (!logo) return 0;
    SDL_FRect to = {x, y, width, width * logo_h / logo_w * 1.2f}, under = to;
    under.x += width / 60;
    under.y += width / 60;
    SDL_SetTextureColorMod(logo, 0, 0, 0);
    SDL_SetTextureAlphaMod(logo, 130);
    SDL_RenderTexture(r, logo, NULL, &under);
    SDL_SetTextureColorMod(logo, 255, 255, 255);
    SDL_SetTextureAlphaMod(logo, 255);
    return SDL_RenderTexture(r, logo, NULL, &to);
}
