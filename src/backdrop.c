// The scenery behind the launcher: the game's world maps, drifting by in
// layers. All of it is read from the player's own files.
#include <SDL3/SDL.h>
#include "launcher.h"
#include <stdlib.h>

enum { W = 320, H = 200, PIXELS = W * H, WORLDS = 4 };
typedef struct { SDL_Texture *near, *mid, *sky; } World;
static World worlds[WORLDS];
static double first;

// Reads the first `count` pictures of a file, side by side.
static u8 *pictures(const char *name, int count) {
    u8 *frames = pictures_load(name, count, NULL), *all = frames ? malloc((size_t)count * PIXELS) : NULL;
    if (all)
        for (int i = 0; i < count; i++)
            for (int y = 0; y < H; y++) memcpy(all + (y * count + i) * W, frames + (i * H + y) * W, W);
    free(frames);
    return all;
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
    first = 0;
    if (!has_game(data_dir())) return;
    for (int i = 0; i < WORLDS; i++) {
        char name[16];
        u32 size;
        SDL_snprintf(name, sizeof name, "MAP%02d.PAL", i);
        u8 *pal = xrs_load("DIGIT0.XRS", name, &size);
        if (!pal || size < 768) { free(pal); continue; }
        SDL_snprintf(name, sizeof name, "MAP%02dF.MPF", i);
        u8 *near = pictures(name, 3);
        SDL_snprintf(name, sizeof name, "MAP%02dM.MPF", i);
        u8 *mask = pictures(name, 3);
        u8 *hills = behind[i][0] ? pictures(behind[i][0], 1) : NULL, *gaps = behind[i][1] ? pictures(behind[i][1], 1) : NULL;
        u8 *sky = pictures(behind[i][2], 1);
        const u8 *colors = pal + size - 768;
        if (mask) worlds[i].near = texture(r, near, mask, colors, 3 * W);
        if (gaps) worlds[i].mid = texture(r, hills, gaps, colors, W);
        worlds[i].sky = texture(r, sky, NULL, colors, W);
        free(pal); free(near); free(mask); free(hills); free(gaps); free(sky);
    }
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
