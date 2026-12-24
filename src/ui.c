// Text and shapes for the launcher. Everything is made at the window's real
// resolution, so it is sharp at any size.
#include <SDL3/SDL.h>
#include "launcher.h"
#include <stdlib.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"

extern const unsigned char font_body[], font_title[];

enum { FIRST = 32, LAST = 126, EXTRA = LAST - FIRST + 1, GLYPHS = EXTRA + 1, FONTS = 16, CORNERS = 32 };
typedef struct { SDL_FRect src; float x, y, advance; } Glyph;
typedef struct { int face, px; SDL_Texture *tex; Glyph g[GLYPHS]; } Font;       // one typeface at one size
typedef struct { int radius, thick; SDL_Texture *tex; } Corner;                 // a quarter of a disc or ring

static SDL_Renderer *out;
static float scale = 1, left, top;
static stbtt_fontinfo faces[2];
static Font fonts[FONTS];
static Corner corners[CORNERS];
static int font_count, corner_count;

void ui_forget(void) {
    while (font_count) SDL_DestroyTexture(fonts[--font_count].tex);
    while (corner_count) SDL_DestroyTexture(corners[--corner_count].tex);
}

void ui_begin(SDL_Renderer *renderer) {
    int w, h;
    out = renderer;
    SDL_GetRenderOutputSize(out, &w, &h);
    float s = SDL_max(0.25f, SDL_min(w / 1280.f, h / 720.f));
    if (s != scale) ui_forget();
    scale = s;
    left = (w - 1280 * s) / 2;
    top = (h - 720 * s) / 2;
    if (!faces[0].data) {
        stbtt_InitFont(&faces[BODY], font_body, 0);
        stbtt_InitFont(&faces[TITLE], font_title, 0);
    }
}

void ui_pixels(float *x, float *y) { *x = *x * scale + left; *y = *y * scale + top; }
void ui_point(float *x, float *y) { *x = (*x - left) / scale; *y = (*y - top) / scale; }

Color ui_mix(Color a, Color b, float t) {
    return (Color){(u8)(a.r + (b.r - a.r) * t), (u8)(a.g + (b.g - a.g) * t), (u8)(a.b + (b.b - a.b) * t), (u8)(a.a + (b.a - a.a) * t)};
}

// A white texture whose transparency is the given coverage.
static SDL_Texture *coverage(const u8 *alpha, int w, int h) {
    u32 *px = SDL_malloc((size_t)w * h * 4);
    SDL_Texture *t = SDL_CreateTexture(out, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (px && t) {
        for (int i = 0; i < w * h; i++) px[i] = (u32)alpha[i] << 24 | 0xFFFFFF;
        SDL_UpdateTexture(t, NULL, px, w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    SDL_free(px);
    return t;
}

static void tint(SDL_Texture *t, Color c) {
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
}

// ---- Text -------------------------------------------------------------------

static int code_point(int i) { return i == EXTRA ? 0x2019 : FIRST + i; }

static Font *font(int face, float size) {
    int px = SDL_max(6, (int)(size * scale + 0.5f));
    for (int i = 0; i < font_count; i++) if (fonts[i].face == face && fonts[i].px == px) return &fonts[i];
    if (font_count == FONTS) ui_forget();
    Font *f = &fonts[font_count++];
    *f = (Font){.face = face, .px = px};
    int w = px * 16, h = px * 12, x = 1, y = 1;
    u8 *sheet = SDL_calloc(w, h);
    float k = stbtt_ScaleForMappingEmToPixels(&faces[face], px);
    for (int i = 0; sheet && i < GLYPHS; i++) {
        int x0, y0, x1, y1, advance, bearing;
        stbtt_GetCodepointBitmapBox(&faces[face], code_point(i), k, k, &x0, &y0, &x1, &y1);
        stbtt_GetCodepointHMetrics(&faces[face], code_point(i), &advance, &bearing);
        int gw = x1 - x0, gh = y1 - y0;
        if (x + gw + 1 >= w) { x = 1; y += px + px / 3 + 1; }
        if (y + gh >= h) break;
        stbtt_MakeCodepointBitmap(&faces[face], sheet + y * w + x, gw, gh, w, k, k, code_point(i));
        f->g[i] = (Glyph){{x, y, gw, gh}, x0, y0, advance * k};
        x += gw + 2;
    }
    if (sheet) f->tex = coverage(sheet, w, h);
    SDL_free(sheet);
    return f;
}

static const Glyph *next_glyph(const Font *f, const char **s) {
    u8 c = (u8)*(*s)++;
    if (c == 0xE2 && (u8)(*s)[0] == 0x80 && (u8)(*s)[1] == 0x99) { *s += 2; return &f->g[EXTRA]; }
    return &f->g[c >= FIRST && c <= LAST ? c - FIRST : '?' - FIRST];
}

static float width_px(const Font *f, const char *s) {
    float w = 0;
    while (*s) w += next_glyph(f, &s)->advance;
    return w;
}
float ui_text_width(int face, float size, const char *s) { return width_px(font(face, size), s) / scale; }

void ui_text(int face, float size, float x, float middle, float align, Color c, const char *s) {
    Font *f = font(face, size);
    if (!f->tex) return;
    float px = left + x * scale - width_px(f, s) * align, base = SDL_roundf(top + middle * scale + f->px * 0.35f);
    tint(f->tex, c);
    while (*s) {
        const Glyph *g = next_glyph(f, &s);
        SDL_FRect to = {SDL_roundf(px + g->x), base + g->y, g->src.w, g->src.h};
        if (g->src.w > 0) SDL_RenderTexture(out, f->tex, &g->src, &to);
        px += g->advance;
    }
}

float ui_paragraph(float size, float x, float y, float width, Color c, const char *s) {
    char line[256];
    float h = 0, step = size * 1.32f;
    while (*s) {
        size_t fit = 0, i = 0;
        for (;;) {                              // word by word, while it fits
            while (s[i] && s[i] != ' ' && s[i] != '\n') i++;
            if (i >= sizeof line) i = sizeof line - 1;
            SDL_memcpy(line, s, i);
            line[i] = 0;
            if (fit && ui_text_width(BODY, size, line) > width) break;
            fit = i;
            if (!s[i] || s[i] == '\n' || i == sizeof line - 1) break;
            i++;
        }
        line[fit] = 0;
        ui_text(BODY, size, x, y + h + step / 2, 0, c, line);
        h += step;
        s += fit;
        if (*s) s++;
    }
    return h;
}

// ---- Shapes -----------------------------------------------------------------

static SDL_Texture *corner(int radius, int thick) {
    for (int i = 0; i < corner_count; i++) if (corners[i].radius == radius && corners[i].thick == thick) return corners[i].tex;
    if (corner_count == CORNERS) ui_forget();
    u8 *a = SDL_malloc((size_t)radius * radius);
    if (!a) return NULL;
    for (int y = 0; y < radius; y++)
        for (int x = 0; x < radius; x++) {
            float dx = radius - x - 0.5f, dy = radius - y - 0.5f, d = SDL_sqrtf(dx * dx + dy * dy);
            float v = SDL_clamp(radius - d + 0.5f, 0, 1);
            if (thick) v -= SDL_clamp(radius - thick - d + 0.5f, 0, 1);
            a[y * radius + x] = (u8)(v * 255 + 0.5f);
        }
    corners[corner_count] = (Corner){radius, thick, coverage(a, radius, radius)};
    SDL_free(a);
    return corners[corner_count++].tex;
}

static void fill(float x, float y, float w, float h) {
    if (w > 0 && h > 0) SDL_RenderFillRect(out, &(SDL_FRect){x, y, w, h});
}

static void shape(Box b, float radius, float thick, Color c) {
    float x0 = SDL_roundf(left + b.x * scale), y0 = SDL_roundf(top + b.y * scale);
    float w = SDL_roundf(b.w * scale), h = SDL_roundf(b.h * scale);
    int r = (int)(SDL_min(radius * scale, SDL_min(w, h) / 2)), t = thick ? SDL_max(1, (int)(thick * scale + 0.5f)) : 0;
    SDL_SetRenderDrawBlendMode(out, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(out, c.r, c.g, c.b, c.a);
    if (t) {
        fill(x0 + r, y0, w - 2 * r, t);
        fill(x0 + r, y0 + h - t, w - 2 * r, t);
        fill(x0, y0 + r, t, h - 2 * r);
        fill(x0 + w - t, y0 + r, t, h - 2 * r);
    } else {
        fill(x0 + r, y0, w - 2 * r, r);
        fill(x0, y0 + r, w, h - 2 * r);
        fill(x0 + r, y0 + h - r, w - 2 * r, r);
    }
    SDL_Texture *q = r ? corner(r, t) : NULL;
    if (!q) return;
    tint(q, c);
    for (int i = 0; i < 4; i++) {
        SDL_FRect to = {i & 1 ? x0 + w - r : x0, i & 2 ? y0 + h - r : y0, r, r};
        SDL_RenderTextureRotated(out, q, NULL, &to, 0, NULL, (i & 1 ? SDL_FLIP_HORIZONTAL : 0) | (i & 2 ? SDL_FLIP_VERTICAL : 0));
    }
}
void ui_box(Box b, float radius, Color c) { shape(b, radius, 0, c); }
void ui_ring(Box b, float radius, float thick, Color c) { shape(b, radius, thick, c); }

void ui_triangle(float x, float y, float size, int way, Color c) {
    // Drawn as thin columns, whose ends are softened by their fraction of a pixel.
    float cx = left + x * scale, cy = top + y * scale, s = size * scale;
    int n = (int)(s * 0.87f + 0.5f);
    for (int i = 0; i < n; i++) {
        float half = s / 2 * (1 - (i + 0.5f) / n), px = SDL_roundf(cx - way * n / 3.f) + (way > 0 ? i : -i - 1);
        float y0 = cy - half, y1 = cy + half, a = SDL_ceilf(y0), b = SDL_floorf(y1);
        SDL_SetRenderDrawBlendMode(out, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(out, c.r, c.g, c.b, c.a);
        fill(px, a, 1, b - a);
        SDL_SetRenderDrawColor(out, c.r, c.g, c.b, (u8)(c.a * (a - y0)));
        fill(px, a - 1, 1, 1);
        SDL_SetRenderDrawColor(out, c.r, c.g, c.b, (u8)(c.a * (y1 - b)));
        fill(px, b, 1, 1);
    }
}
