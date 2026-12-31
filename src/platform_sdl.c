// Window, keyboard, gamepad and sound through SDL3.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "launcher.h"
#include <time.h>
#include "recomp.h"
#include <stdarg.h>
#include <stdlib.h>

extern const unsigned char icon_png[];      // made by tools/embed.py
extern const unsigned icon_png_size;

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static SDL_AudioStream *audio;
SDL_Gamepad *pad;

// ---- Keyboard: SDL scancodes to the set-1 codes a DOS keyboard sends ------

static u8 key_code(SDL_Scancode s, int *ext) {
    static const u8 main_keys[SDL_SCANCODE_COUNT] = {
        [SDL_SCANCODE_ESCAPE] = 0x01, [SDL_SCANCODE_1] = 0x02, [SDL_SCANCODE_2] = 0x03, [SDL_SCANCODE_3] = 0x04,
        [SDL_SCANCODE_4] = 0x05, [SDL_SCANCODE_5] = 0x06, [SDL_SCANCODE_6] = 0x07, [SDL_SCANCODE_7] = 0x08,
        [SDL_SCANCODE_8] = 0x09, [SDL_SCANCODE_9] = 0x0A, [SDL_SCANCODE_0] = 0x0B, [SDL_SCANCODE_MINUS] = 0x0C,
        [SDL_SCANCODE_EQUALS] = 0x0D, [SDL_SCANCODE_BACKSPACE] = 0x0E, [SDL_SCANCODE_TAB] = 0x0F, [SDL_SCANCODE_Q] = 0x10,
        [SDL_SCANCODE_W] = 0x11, [SDL_SCANCODE_E] = 0x12, [SDL_SCANCODE_R] = 0x13, [SDL_SCANCODE_T] = 0x14,
        [SDL_SCANCODE_Y] = 0x15, [SDL_SCANCODE_U] = 0x16, [SDL_SCANCODE_I] = 0x17, [SDL_SCANCODE_O] = 0x18,
        [SDL_SCANCODE_P] = 0x19, [SDL_SCANCODE_LEFTBRACKET] = 0x1A, [SDL_SCANCODE_RIGHTBRACKET] = 0x1B,
        [SDL_SCANCODE_RETURN] = 0x1C, [SDL_SCANCODE_LCTRL] = 0x1D, [SDL_SCANCODE_A] = 0x1E, [SDL_SCANCODE_S] = 0x1F,
        [SDL_SCANCODE_D] = 0x20, [SDL_SCANCODE_F] = 0x21, [SDL_SCANCODE_G] = 0x22, [SDL_SCANCODE_H] = 0x23,
        [SDL_SCANCODE_J] = 0x24, [SDL_SCANCODE_K] = 0x25, [SDL_SCANCODE_L] = 0x26, [SDL_SCANCODE_SEMICOLON] = 0x27,
        [SDL_SCANCODE_APOSTROPHE] = 0x28, [SDL_SCANCODE_GRAVE] = 0x29, [SDL_SCANCODE_LSHIFT] = 0x2A,
        [SDL_SCANCODE_BACKSLASH] = 0x2B, [SDL_SCANCODE_Z] = 0x2C, [SDL_SCANCODE_X] = 0x2D, [SDL_SCANCODE_C] = 0x2E,
        [SDL_SCANCODE_V] = 0x2F, [SDL_SCANCODE_B] = 0x30, [SDL_SCANCODE_N] = 0x31, [SDL_SCANCODE_M] = 0x32,
        [SDL_SCANCODE_COMMA] = 0x33, [SDL_SCANCODE_PERIOD] = 0x34, [SDL_SCANCODE_SLASH] = 0x35, [SDL_SCANCODE_RSHIFT] = 0x36,
        [SDL_SCANCODE_KP_MULTIPLY] = 0x37, [SDL_SCANCODE_LALT] = 0x38, [SDL_SCANCODE_SPACE] = 0x39,
        [SDL_SCANCODE_CAPSLOCK] = 0x3A, [SDL_SCANCODE_F1] = 0x3B, [SDL_SCANCODE_F2] = 0x3C, [SDL_SCANCODE_F3] = 0x3D,
        [SDL_SCANCODE_F4] = 0x3E, [SDL_SCANCODE_F5] = 0x3F, [SDL_SCANCODE_F6] = 0x40, [SDL_SCANCODE_F7] = 0x41,
        [SDL_SCANCODE_F8] = 0x42, [SDL_SCANCODE_F9] = 0x43, [SDL_SCANCODE_F10] = 0x44, [SDL_SCANCODE_KP_7] = 0x47,
        [SDL_SCANCODE_KP_8] = 0x48, [SDL_SCANCODE_KP_9] = 0x49, [SDL_SCANCODE_KP_MINUS] = 0x4A, [SDL_SCANCODE_KP_4] = 0x4B,
        [SDL_SCANCODE_KP_5] = 0x4C, [SDL_SCANCODE_KP_6] = 0x4D, [SDL_SCANCODE_KP_PLUS] = 0x4E, [SDL_SCANCODE_KP_1] = 0x4F,
        [SDL_SCANCODE_KP_2] = 0x50, [SDL_SCANCODE_KP_3] = 0x51, [SDL_SCANCODE_KP_0] = 0x52, [SDL_SCANCODE_KP_PERIOD] = 0x53,
    };
    static const u8 ext_keys[SDL_SCANCODE_COUNT] = {
        [SDL_SCANCODE_KP_ENTER] = 0x1C, [SDL_SCANCODE_RCTRL] = 0x1D, [SDL_SCANCODE_KP_DIVIDE] = 0x35,
        [SDL_SCANCODE_RALT] = 0x38, [SDL_SCANCODE_HOME] = 0x47, [SDL_SCANCODE_UP] = 0x48, [SDL_SCANCODE_PAGEUP] = 0x49,
        [SDL_SCANCODE_LEFT] = 0x4B, [SDL_SCANCODE_RIGHT] = 0x4D, [SDL_SCANCODE_END] = 0x4F, [SDL_SCANCODE_DOWN] = 0x50,
        [SDL_SCANCODE_PAGEDOWN] = 0x51, [SDL_SCANCODE_INSERT] = 0x52, [SDL_SCANCODE_DELETE] = 0x53,
    };
    *ext = ext_keys[s] != 0;
    return *ext ? ext_keys[s] : main_keys[s];
}

// ---- Actions: keys and buttons the player can choose ------------------------

// Each action presses the key the original game uses for it.
static const struct { u8 code, ext; } action_keys[A_COUNT] = {
    {0x4B, 1}, {0x4D, 1}, {0x48, 1}, {0x50, 1}, {0x1D, 0}, {0x38, 0}, {0x39, 0}, {0x1C, 0}, {0x01, 0}, {0x44, 0},
};
static u8 action_down[A_COUNT];

static int pad_pressed(int b) {
    if (!pad || b < 0) return 0;
    if (b == 100) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 12000;
    if (b == 101) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 12000;
    return b < SDL_GAMEPAD_BUTTON_COUNT && SDL_GetGamepadButton(pad, b);
}

static void read_actions(void) {
    const bool *keys = SDL_GetKeyboardState(NULL);
    int x = 0, y = 0, alt_enter = keys[SDL_SCANCODE_RETURN] && (SDL_GetModState() & SDL_KMOD_ALT);
    if (pad) {
        x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
        y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    }
    for (int i = 0; i < A_COUNT; i++) {
        int on = pad_pressed(cfg.pad[i][0]) || pad_pressed(cfg.pad[i][1]);
        for (int k = 0; k < 2; k++) {
            int c = cfg.key[i][k];
            on |= c > 0 && c < SDL_SCANCODE_COUNT && keys[c];
        }
        on |= i == A_LEFT && x < -12000;
        on |= i == A_RIGHT && x > 12000;
        on |= i == A_UP && y < -16000;
        on |= i == A_DOWN && y > 16000;
        if (i == A_START && alt_enter) on = 0;
        if (on != action_down[i]) host_key(action_keys[i].code, action_keys[i].ext, action_down[i] = on);
    }
}

static int is_bound(SDL_Scancode s) {
    for (int i = 0; i < A_COUNT; i++) if (cfg.key[i][0] == (int)s || cfg.key[i][1] == (int)s) return 1;
    return 0;
}

// Keys without an action still reach the game, for its cheats. The original's
// action keys don't, or a player who moved "jump" elsewhere would have two.
static void other_key(SDL_Scancode s, int down) {
    int ext;
    u8 c = key_code(s, &ext);
    if (!c || is_bound(s) || c == 0x1D || c == 0x38 || c == 0x39) return;
    host_key(c, ext, down);
}

// ---- Short messages over the picture ---------------------------------------

static char note[64];
static double note_until;

static void toggle(const char *name, int *setting) {
    *setting = !*setting;
    SDL_snprintf(note, sizeof note, "%s: %s", name, *setting ? "on" : "off");
    note_until = plat_time() + 2;
    settings_save();
}

static void full_screen(int on) {
    cfg.fullscreen = on;
    SDL_SetWindowFullscreen(window, on);
    settings_save();
}

static void hot_key(SDL_KeyboardEvent *k) {
    if (k->scancode == SDL_SCANCODE_F11 || (k->scancode == SDL_SCANCODE_RETURN && (k->mod & SDL_KMOD_ALT))) full_screen(!cfg.fullscreen);
    if (is_bound(k->scancode)) return;
    if (k->scancode == SDL_SCANCODE_F2) toggle("Cleaner sound", &cfg.clean_audio);
    if (k->scancode == SDL_SCANCODE_F3) toggle("Skip cutscenes", &cfg.skip_cutscenes);
    if (k->scancode == SDL_SCANCODE_F4 && !(k->mod & SDL_KMOD_ALT)) toggle("Save every level", &cfg.autosave);
    if (k->scancode == SDL_SCANCODE_F5) toggle("Wide view", &cfg.wide);
    if (k->scancode == SDL_SCANCODE_F6) {
        cfg.fps = cfg.fps == 0 ? 60 : cfg.fps == 60 ? 23 : 0;
        SDL_snprintf(note, sizeof note, "Motion: %s", cfg.fps == 0 ? "as smooth as the display" : cfg.fps == 60 ? "60 FPS" : "original");
        note_until = plat_time() + 2;
        settings_save();
    }
    if (k->scancode == SDL_SCANCODE_F7) toggle("CRT look", &cfg.crt);
    if (k->scancode == SDL_SCANCODE_F8) toggle("Country-style jump", &cfg.jump);
    if (k->scancode == SDL_SCANCODE_F12) toggle("Country-style ropes", &cfg.ropes);
    if (k->scancode == SDL_SCANCODE_F9) toggle("Autofire", &cfg.autofire);
}

// ---- Picture ----------------------------------------------------------------

static SDL_Texture *sharp, *glow, *mask;      // for the CRT look
static int mask_w, mask_h;

static SDL_Texture *target(int w, int h) {
    SDL_Texture *t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    return t;
}

// The glass bulges a little: screen position (-1 to 1) to picture position.
static void bulge(float x, float y, float *u, float *v) {
    *u = x * (1 + 0.022f * y * y);
    *v = y * (1 + 0.032f * x * x);
}

// Everything on the glass that never changes: scan lines, the coloured stripes
// of the shadow mask, darker corners. It is multiplied with the picture.
static int make_mask(int w, int h) {
    if (mask && mask_w == w && mask_h == h) return 1;
    if (mask) SDL_DestroyTexture(mask);
    mask = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    u32 *px = SDL_malloc((size_t)w * h * 4);
    if (!mask || !px) { SDL_free(px); return 0; }
    float lines = h / (float)VIEW_H, depth = lines < 2 ? 0 : lines < 3 ? 0.30f : 0.50f;
    int stripe = h >= 1800 ? 2 : 1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float u, v;
            bulge((x + 0.5f) / w * 2 - 1, (y + 0.5f) / h * 2 - 1, &u, &v);
            float line = (v + 1) / 2 * VIEW_H, wave = SDL_cosf((line - SDL_floorf(line) - 0.5f) * 2 * SDL_PI_F);
            float light = 1 - depth * (0.5f - 0.5f * wave);
            light *= 1 - 0.16f * (u * u * u * u + v * v * v * v);
            float ex = (1 - SDL_fabsf(u)) * w / 2, ey = (1 - SDL_fabsf(v)) * h / 2, r = h * 0.025f;
            float edge = ex < ey ? ex : ey;
            if (ex < r && ey < r) edge = r - SDL_sqrtf((r - ex) * (r - ex) + (r - ey) * (r - ey));
            light *= SDL_clamp(edge / (h / 400.f + 1), 0, 1);
            int c = x / stripe % 3;
            u32 out = 0;
            for (int i = 0; i < 3; i++) out = out << 8 | (u32)(255 * light * (h < 500 || i == c ? 1 : 0.82f));
            px[y * w + x] = out;
        }
    SDL_UpdateTexture(mask, NULL, px, w * 4);
    SDL_free(px);
    SDL_SetTextureBlendMode(mask, SDL_BLENDMODE_MOD);
    mask_w = w;
    mask_h = h;
    return 1;
}

static void curved(SDL_Texture *t, const SDL_FRect *dst, const SDL_FRect *part, float strength) {
    enum { N = 24 };
    static SDL_Vertex vx[(N + 1) * (N + 1)];
    static int index[N * N * 6];
    float tw, th;
    SDL_GetTextureSize(t, &tw, &th);
    int n = 0;
    for (int j = 0; j <= N; j++)
        for (int i = 0; i <= N; i++) {
            float u, v;
            bulge(i * 2.f / N - 1, j * 2.f / N - 1, &u, &v);
            SDL_Vertex *p = &vx[j * (N + 1) + i];
            p->position = (SDL_FPoint){dst->x + dst->w * i / N, dst->y + dst->h * j / N};
            p->tex_coord = (SDL_FPoint){(part->x + part->w * SDL_clamp((u + 1) / 2, 0, 1)) / tw, (part->y + part->h * SDL_clamp((v + 1) / 2, 0, 1)) / th};
            p->color = (SDL_FColor){strength, strength, strength, 1};
            if (i == N || j == N) continue;
            int a = j * (N + 1) + i, quad[6] = {a, a + 1, a + N + 1, a + 1, a + N + 2, a + N + 1};
            for (int k = 0; k < 6; k++) index[n++] = quad[k];
        }
    SDL_RenderGeometry(renderer, t, vx, (N + 1) * (N + 1), index, n);
}

static int draw_crt(int w, const SDL_FRect *dst) {
    if (!sharp) sharp = target(WIDE_W * 4, VIEW_H * 4);
    if (!glow) glow = target(WIDE_W / 4 + 1, VIEW_H / 4);
    if (!sharp || !glow || !make_mask((int)dst->w, (int)dst->h)) return 0;
    SDL_FRect src = {0, 0, w, VIEW_H}, big = {0, 0, w * 4, VIEW_H * 4}, small = {0, 0, w / 4.f, VIEW_H / 4};
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    SDL_SetRenderTarget(renderer, sharp);
    SDL_RenderTexture(renderer, texture, &src, &big);
    SDL_SetRenderTarget(renderer, glow);
    SDL_SetTextureBlendMode(sharp, SDL_BLENDMODE_NONE);
    SDL_RenderTexture(renderer, sharp, &big, &small);
    SDL_SetRenderTarget(renderer, NULL);
    curved(sharp, dst, &big, 1);
    SDL_SetTextureBlendMode(sharp, SDL_BLENDMODE_ADD);      // make up for the light the mask takes
    curved(sharp, dst, &big, 0.45f);
    SDL_RenderTexture(renderer, mask, NULL, dst);
    SDL_SetTextureBlendMode(glow, SDL_BLENDMODE_ADD);
    curved(glow, dst, &small, 0.16f);
    return 1;
}

static void draw(void) {
    static u32 frame[WIDE_W * VIEW_H];
    int w = host_picture(frame), ow, oh;
    SDL_Rect area = {0, 0, w, VIEW_H};
    SDL_UpdateTexture(texture, &area, frame, w * 4);
    SDL_GetRenderOutputSize(renderer, &ow, &oh);
    // The original's 320x200 picture filled a 4:3 screen, so a pixel is 1.2 times as high as it is wide.
    float ratio = w / (VIEW_H * 1.2f), dw = ow, dh = ow / ratio;
    if (dh > oh) { dh = oh; dw = oh * ratio; }
    SDL_FRect src = {0, 0, w, VIEW_H}, dst = {SDL_floorf((ow - dw) / 2), SDL_floorf((oh - dh) / 2), SDL_floorf(dw), SDL_floorf(dh)};
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    if (!cfg.crt || !draw_crt(w, &dst)) {
        if (!SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_PIXELART)) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_RenderTexture(renderer, texture, &src, &dst);
    }
    if (plat_time() < note_until) {
        float k = SDL_max(1, oh / 360);
        SDL_SetRenderScale(renderer, k, k);
        SDL_FRect box = {ow / k / 2 - SDL_strlen(note) * 4 - 8, oh / k - 34, SDL_strlen(note) * 8 + 16, 20};
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDebugText(renderer, box.x + 8, box.y + 6, note);
        SDL_SetRenderScale(renderer, 1, 1);
    }
    SDL_RenderPresent(renderer);
}

// ---- Platform interface ----------------------------------------------------

// The game runs in its own thread. This one, which owns the window, shows the
// newest picture at the display's own pace.
static SDL_Mutex *video;

double plat_time(void) { return SDL_GetTicksNS() / 1e9; }
long long plat_date(void) { return time(NULL); }
void plat_wait(double until) {
    double t = until - plat_time();
    if (t > 0) SDL_DelayPrecise((Uint64)(t * 1e9));
}
void plat_pump(void) {}
void plat_video_lock(void) { SDL_LockMutex(video); }
void plat_video_unlock(void) { SDL_UnlockMutex(video); }

int gamepad_event(const SDL_Event *e) {
    if (e->type == SDL_EVENT_GAMEPAD_ADDED) { if (!pad) pad = SDL_OpenGamepad(e->gdevice.which); return 1; }
    if (e->type != SDL_EVENT_GAMEPAD_REMOVED) return 0;
    if (pad && SDL_GetGamepadID(pad) == e->gdevice.which) {
        SDL_CloseGamepad(pad);
        int n = 0;                              // maybe there is another one
        SDL_JoystickID *all = SDL_GetGamepads(&n);
        pad = n ? SDL_OpenGamepad(all[0]) : NULL;
        SDL_free(all);
    }
    return 1;
}

static int closed;              // the player closed the window

static void events(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) if (!gamepad_event(&e)) switch (e.type) {
        case SDL_EVENT_QUIT: closed = 1; host_quit(0); break;
        case SDL_EVENT_KEY_DOWN:
            if (e.key.repeat) break;
            hot_key(&e.key);
            other_key(e.key.scancode, 1);
            break;
        case SDL_EVENT_KEY_UP: other_key(e.key.scancode, 0); break;
        case SDL_EVENT_RENDER_TARGETS_RESET: case SDL_EVENT_RENDER_DEVICE_RESET:
            if (sharp) SDL_DestroyTexture(sharp);
            if (glow) SDL_DestroyTexture(glow);
            if (mask) SDL_DestroyTexture(mask);
            sharp = glow = mask = NULL;
            break;
    }
    read_actions();
}

void plat_audio_lock(void) { if (audio) SDL_LockAudioStream(audio); }
void plat_audio_unlock(void) { if (audio) SDL_UnlockAudioStream(audio); }

static void SDLCALL feed(void *user, SDL_AudioStream *s, int need, int total) {
    (void)user; (void)total;
    s16 buf[512];
    while (need > 0) {                          // the stream is locked here
        audio_mix(buf, 256);
        SDL_PutAudioStreamData(s, buf, sizeof buf);
        need -= sizeof buf;
    }
}

void plat_init(const Options *o) {
    (void)o;
    if (!SDL_Init(SDL_INIT_VIDEO)) fatal("Could not start the display: %s", SDL_GetError());
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    SDL_WindowFlags f = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (!SDL_CreateWindowAndRenderer("Dig It!", 1280, 720, f, &window, &renderer))
        fatal("Could not open a window: %s", SDL_GetError());
#ifndef _WIN32  // on Windows SDL takes the program's own icon, which has a drawing for each size
    SDL_Surface *icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(icon_png, icon_png_size), true);
    if (icon) SDL_SetWindowIcon(window, icon);
    SDL_DestroySurface(icon);
#endif
    SDL_SetRenderVSync(renderer, 1);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, WIDE_W, VIEW_H);
    video = SDL_CreateMutex();
    if (!texture || !video) fatal("Could not create the picture: %s", SDL_GetError());
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
}

static void start_audio(void) {                 // the program still runs without a sound device
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 48000};
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)) audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL);
    if (!audio) SDL_Log("No sound: %s", SDL_GetError());
}

void plat_ready(void) { if (audio) SDL_ResumeAudioStreamDevice(audio); }

void plat_shutdown(void) {
    if (audio) SDL_DestroyAudioStream(audio);
    SDL_Quit();
}

void fatal(const char *fmt, ...) {
    char msg[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(msg, sizeof msg, fmt, a);
    va_end(a);
    SDL_Log("%s", msg);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Dig It!", msg, window);
    SDL_Quit();
    exit(1);
}

static SDL_AtomicInt game_over;

static int SDLCALL run_game(void *options) {
    host_run(options);
    SDL_SetAtomicInt(&game_over, 1);
    return 0;
}

// Looks for the game's files where the player said they are, in "game" next to
// this program, and in the current folder.
static void find_game(void) {
    char next_to[1024];
    const char *base = SDL_GetBasePath();
    SDL_snprintf(next_to, sizeof next_to, "%sgame", base ? base : "");
    data_set_dir(cfg.game_dir[0] && has_game(cfg.game_dir) ? cfg.game_dir : has_game(".") ? "." : next_to);
}

// The game's memory is used up after one round, so the launcher comes back as a new process.
static void start_again(int argc, char **argv) {
    char me[1100];
    const char *base = SDL_GetBasePath(), *name = argv[0], *args[8] = {me};
    for (const char *p = argv[0]; *p; p++) if (*p == '/' || *p == '\\') name = p + 1;
    SDL_snprintf(me, sizeof me, "%s%s", base ? base : "", name);
    for (int i = 1; i < argc && i < 7; i++) args[i] = argv[i];
    SDL_Process *p = SDL_CreateProcess(args, false);
    if (p) SDL_DestroyProcess(p);
}

int main(int argc, char **argv) {
    const char *paths[2] = {NULL, NULL};        // [--play] [game files] [save folder]
    int count = 0, at_once = 0;
    for (int i = 1; i < argc; i++) {
        if (!SDL_strcmp(argv[i], "--play")) at_once = 1;
        else if (count < 2) paths[count++] = argv[i];
    }
    char *save = paths[1] ? SDL_strdup(paths[1]) : SDL_GetPrefPath(NULL, "DigItRecomp");
    if (!save) fatal("Could not create a folder for saved games: %s", SDL_GetError());
    SDL_CreateDirectory(save);
    settings_load(save);
    if (paths[0]) data_set_dir(paths[0]);
    else find_game();
    Options o = {save};
    plat_init(&o);
    start_audio();
    if (!at_once || !has_game(data_dir())) {
        audio_song(NULL);
        plat_ready();
        if (!launcher_run(window, renderer, save)) { plat_shutdown(); return 0; }
        if (audio) SDL_PauseAudioStreamDevice(audio);       // until the game has set up its sound
        at_once = 0;
    }
    char error[256];
    if (!recomp_build(error, sizeof error)) fatal("%s", error);
    SDL_HideCursor();
    SDL_SetWindowFullscreen(window, cfg.fullscreen);
    SDL_PropertiesID t = SDL_CreateProperties();
    SDL_SetPointerProperty(t, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, (void *)run_game);
    SDL_SetPointerProperty(t, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, &o);
    SDL_SetStringProperty(t, SDL_PROP_THREAD_CREATE_NAME_STRING, "game");
    SDL_SetNumberProperty(t, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 16 << 20);
    SDL_Thread *game = SDL_CreateThreadWithProperties(t);
    if (!game) fatal("Could not start the game: %s", SDL_GetError());
    for (double next = 0; !SDL_GetAtomicInt(&game_over);) {
        events();
        draw();
        // Without vertical sync, or with a frame rate limit, keep the pace here.
        double step = 1.0 / (cfg.fps >= 30 ? cfg.fps : 500);
        next = SDL_max(next + step, plat_time() - step);
        plat_wait(next);
    }
    SDL_WaitThread(game, NULL);
    plat_shutdown();
    if (!closed && !at_once) start_again(argc, argv);
    return 0;
}
