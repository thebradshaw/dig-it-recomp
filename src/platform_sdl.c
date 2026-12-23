// Window, keyboard, gamepad and sound through SDL3.
#include "host.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdarg.h>
#include <stdlib.h>

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static SDL_AudioStream *audio;
static SDL_Gamepad *pad;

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

// ---- Gamepad: buttons press the keys the original game uses ---------------

enum { P_LEFT, P_RIGHT, P_UP, P_DOWN, P_JUMP, P_FIRE, P_USE, P_START, P_BACK, P_COUNT };
static const struct { u8 code, ext; } pad_keys[P_COUNT] = {
    {0x4B, 1}, {0x4D, 1}, {0x48, 1}, {0x50, 1}, {0x1D, 0}, {0x38, 0}, {0x39, 0}, {0x1C, 0}, {0x01, 0},   // Ctrl, Alt, Space, Enter, Esc
};
static u8 pad_down[P_COUNT];

static void read_pad(void) {
    u8 now[P_COUNT] = {0};
    if (pad) {
#define B(b) SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_##b)
        int x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        now[P_LEFT] = B(DPAD_LEFT) || x < -12000;
        now[P_RIGHT] = B(DPAD_RIGHT) || x > 12000;
        now[P_UP] = B(DPAD_UP) || y < -16000;
        now[P_DOWN] = B(DPAD_DOWN) || y > 16000;
        now[P_JUMP] = B(SOUTH);
        now[P_USE] = B(NORTH) || B(EAST);
        now[P_FIRE] = B(WEST) || SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 12000;
        now[P_START] = B(START);
        now[P_BACK] = B(BACK);
#undef B
    }
    for (int i = 0; i < P_COUNT; i++)
        if (now[i] != pad_down[i]) host_key(pad_keys[i].code, pad_keys[i].ext, pad_down[i] = now[i]);
}

// ---- Platform interface ----------------------------------------------------

double plat_time(void) { return SDL_GetTicksNS() / 1e9; }

void plat_wait(double until) {
    double t = until - plat_time();
    if (t > 0) SDL_DelayPrecise((Uint64)(t * 1e9));
}

void plat_pump(void) {
    static double last = -1;
    if (plat_time() - last < 0.001) return;
    last = plat_time();
    SDL_Event e;
    while (SDL_PollEvent(&e)) switch (e.type) {
        case SDL_EVENT_QUIT: host_quit(0); break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            int full = e.key.scancode == SDL_SCANCODE_F11 ||
                       (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT));
            if (full && e.key.down) {
                if (!e.key.repeat) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
                break;
            }
            int ext;
            u8 c = key_code(e.key.scancode, &ext);
            if (c) host_key(c, ext, e.key.down);
            break;
        }
        case SDL_EVENT_WINDOW_EXPOSED: plat_present(); break;
        case SDL_EVENT_GAMEPAD_ADDED: if (!pad) pad = SDL_OpenGamepad(e.gdevice.which); break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) { SDL_CloseGamepad(pad); pad = NULL; }
            break;
    }
    read_pad();
}

void plat_present(void) {
    void *px;
    int pitch;
    if (!SDL_LockTexture(texture, NULL, &px, &pitch)) return;
    static u32 frame[64000];
    vga_render(frame);
    for (int y = 0; y < 200; y++) memcpy((u8 *)px + y * pitch, frame + y * 320, 320 * 4);
    SDL_UnlockTexture(texture);

    // A DOS game's 320x200 picture filled a 4:3 screen.
    int w, h;
    SDL_GetRenderOutputSize(renderer, &w, &h);
    float dw = w, dh = w * 3 / 4.f;
    if (dh > h) { dh = h; dw = h * 4 / 3.f; }
    SDL_FRect dst = {(w - dw) / 2, (h - dh) / 2, dw, dh};
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, NULL, &dst);
    SDL_RenderPresent(renderer);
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
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) fatal("Could not start the display: %s", SDL_GetError());
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    if (!SDL_CreateWindowAndRenderer("Dig It!", 960, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window, &renderer))
        fatal("Could not open a window: %s", SDL_GetError());
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, 320, 200);
    if (!texture) fatal("Could not create the picture: %s", SDL_GetError());
    if (!SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_PIXELART)) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    SDL_HideCursor();
}

static void start_audio(void) {                 // the game still runs without a sound device
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 48000};
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)) audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL);
    if (audio) SDL_ResumeAudioStreamDevice(audio);
    else SDL_Log("No sound: %s", SDL_GetError());
}

void plat_ready(void) { start_audio(); }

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

static int has_game(const char *dir) {
    char p[1024];
    return find_file(dir, "DIGIT0.XRS", p, sizeof p);
}

int main(int argc, char **argv) {
    static char local[1024];
    const char *base = SDL_GetBasePath();
    const char *data = argc > 1 ? argv[1] : ".";
    if (argc < 2 && !has_game(data)) {
        SDL_snprintf(local, sizeof local, "%sgame", base ? base : "");
        data = local;
    }
    if (!has_game(data))
        fatal("The original Dig It! files were not found.\n\nPut DIGIT0.XRS to DIGIT4.XRS and DIGITX.XRS in a folder named "
              "\"game\" next to this program, or give the folder's path when you start it.");
    char *save = argc > 2 ? SDL_strdup(argv[2]) : SDL_GetPrefPath(NULL, "DigItRecomp");
    if (!save) fatal("Could not create a folder for saved games: %s", SDL_GetError());
    Options o = {data, save, argc, argv};
    plat_init(&o);
    host_run(&o);
    plat_shutdown();
    return 0;
}
