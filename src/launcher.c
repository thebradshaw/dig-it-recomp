// The first screen of the program: play, options, controls, the soundtrack and
// the game's files. It draws everything anew each frame. Mouse, keyboard and
// gamepad all move one "focus", which is remembered by the widget's number.
#include <SDL3/SDL.h>
#include "launcher.h"
#include "music.h"

enum { OPTIONS, CONTROLS, SOUNDTRACK, FILES, PAGES };
enum { W_PLAY = 1, W_NAV, W_QUIT = W_NAV + PAGES, W_PAGE = 100, W_MAX = 400 };      // widget numbers
#define GEOMETRY(...) ((Box){__VA_ARGS__})

static const Color ink = {17, 14, 21, 255}, panel = {20, 16, 25, 224}, card = {255, 246, 230, 16}, card_lit = {255, 246, 230, 34};
static const Color text = {246, 239, 226, 255}, quiet = {190, 180, 166, 255}, faint = {146, 137, 128, 255};
static const Color gold = {245, 181, 58, 255}, green = {82, 200, 62, 255}, off = {92, 84, 98, 255}, red = {236, 104, 84, 255};
static const Color none = {0, 0, 0, 0};

extern const unsigned char logo_png[];      // made by tools/embed.py
extern const unsigned logo_png_size;

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *logo[3];            // full size, half, a quarter: shrinking it more than twice looks rough
static const char *save_dir;
static int page, ready, result;         // result: 1 = play, 0 = quit, -1 = stay
static double now, page_time;

static void load_logo(void) {
    SDL_Surface *s = SDL_LoadPNG_IO(SDL_IOFromConstMem(logo_png, logo_png_size), true);
    for (int i = 0; i < 3; i++) {
        if (logo[i]) SDL_DestroyTexture(logo[i]);
        logo[i] = s ? SDL_CreateTextureFromSurface(renderer, s) : NULL;
        SDL_Surface *half = s ? SDL_ScaleSurface(s, s->w / 2, s->h / 2, SDL_SCALEMODE_LINEAR) : NULL;
        SDL_DestroySurface(s);
        s = half;
    }
    SDL_DestroySurface(s);
}

// ---- Widgets ----------------------------------------------------------------

typedef struct { int id; Box box; } Spot;
static Spot spots[W_MAX], old_spots[W_MAX];
static int spot_count, old_count, focus = W_PLAY, pressed, keys_used = 1;     // keys_used: show the focus ring
static float mouse_x, mouse_y, glow[W_MAX], slide[W_MAX];

static int inside(Box b, float x, float y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

static float ease(float *v, float to) {
    *v += (to - *v) * 0.22f;
    if (SDL_fabsf(to - *v) < 0.004f) *v = to;
    return *v;
}

// Registers a widget. Returns 1 when it was chosen.
static int widget(int id, Box b) {
    if (spot_count < W_MAX) spots[spot_count++] = (Spot){id, b};
    ease(&glow[id], focus == id ? 1 : 0);
    return pressed == id;
}

static void ring(int id, Box b, float radius) {
    if (keys_used && focus == id) ui_ring(GEOMETRY(b.x - 3, b.y - 3, b.w + 6, b.h + 6), radius + 3, 2, gold);
}

static int button(int id, Box b, const char *label, int strong) {
    int hit = widget(id, b);
    Color c = strong ? ui_mix((Color){226, 160, 40, 255}, (Color){255, 200, 84, 255}, glow[id]) : ui_mix(card_lit, (Color){255, 246, 230, 70}, glow[id]);
    ui_box(b, 10, c);
    ui_text(BODY, 17, b.x + b.w / 2, b.y + b.h / 2, 0.5f, strong ? ink : text, label);
    ring(id, b, 10);
    return hit;
}

// Moves the focus to the nearest widget in a direction.
static void move(int dx, int dy) {
    const Spot *from = NULL;
    keys_used = 1;
    for (int i = 0; i < old_count; i++) if (old_spots[i].id == focus) from = &old_spots[i];
    if (!from) { if (old_count) focus = old_spots[0].id; return; }
    float best = 1e9f, fx = from->box.x + from->box.w / 2, fy = from->box.y + from->box.h / 2;
    int to = focus;
    for (int i = 0; i < old_count; i++) {
        Box b = old_spots[i].box, a = from->box;
        if (old_spots[i].id == focus) continue;
        float ahead = dx ? (b.x + b.w / 2 - fx) * dx : (b.y + b.h / 2 - fy) * dy;
        float gap = dx > 0 ? b.x - (a.x + a.w) : dx < 0 ? a.x - (b.x + b.w) : dy > 0 ? b.y - (a.y + a.h) : a.y - (b.y + b.h);
        if (ahead <= 0 || gap < -1) continue;
        // How far to the side: nothing if the two overlap.
        float side = dx ? SDL_max(0, SDL_max(b.y - (a.y + a.h), a.y - (b.y + b.h))) : SDL_max(0, SDL_max(b.x - (a.x + a.w), a.x - (b.x + b.w)));
        float line = dx ? SDL_fabsf(b.y + b.h / 2 - fy) : SDL_fabsf(b.x + b.w / 2 - fx);
        float cost = gap + side * 4 + line * 0.2f;
        if (cost < best) { best = cost; to = old_spots[i].id; }
    }
    focus = to;
}

// ---- Options ----------------------------------------------------------------

static const struct { const char *name, *what, *key; int *value; } options[] = {
    {"Widescreen", "See more of the world in 16:9. Off is the original 4:3.", "F5", &cfg.wide},
    {"Smooth motion", "", "F6", &cfg.fps},
    {"CRT screen", "Curved glass, scan lines and a soft glow, like the monitors of 1996.", "F7", &cfg.crt},
    {"Full screen", "Fill the whole screen when you play.", "F11", &cfg.fullscreen},
    {"Country jump", "Jump the instant you press. Tap for a hop, hold for full height.", "F8", &cfg.jump},
    {"Country ropes", "Up grabs a rope, Jump lets go. Off: hold Jump to hang on, as in the original.", "F12", &cfg.ropes},
    {"Autofire", "Keep shooting while you hold the button. Off is one shot for each press.", "F9", &cfg.autofire},
    {"Cleaner sound", "Takes the hiss and clicks out of the sound effects. Off is the original sound.", "F2", &cfg.clean_audio},
    {"Save every level", "Saves after each level you finish. The original saves only at some points.", "F4", &cfg.autosave},
    {"Skip cutscenes", "Go straight to the action. You can still watch the intro from the game’s menu.", "F3", &cfg.skip_cutscenes},
};

static void draw_options(Box in) {
    static const struct { const char *name; int fps; } rates[4] = {{"Original", 23}, {"60", 60}, {"120", 120}, {"Display", 0}};
    enum { COUNT = sizeof options / sizeof *options };
    float w = (in.w - 16) / 2, h = (in.h - 4 * 12) / 5;
    for (int i = 0; i < COUNT; i++) {
        Box b = {in.x + i % 2 * (w + 16), in.y + i / 2 * (h + 12), w, h};
        int id = W_PAGE + i * 8, on = *options[i].value != 0;
        if (options[i].value == &cfg.fps) {
            ui_box(b, 12, card);
            ui_text(BODY, 20, b.x + 18, b.y + 26, 0, text, options[i].name);
            for (int k = 0; k < 4; k++) {
                float bw = (b.w - 36 - 3 * 6) / 4;
                Box s = {b.x + 18 + k * (bw + 6), b.y + b.h - 46, bw, 32};
                int chosen = cfg.fps == rates[k].fps;
                if (widget(id + k, s)) cfg.fps = rates[k].fps;
                float t = ease(&slide[id + k], chosen);
                ui_box(s, 8, ui_mix(ui_mix(card_lit, (Color){255, 246, 230, 70}, glow[id + k]), green, t));
                ui_text(BODY, 14.5f, s.x + s.w / 2, s.y + s.h / 2, 0.5f, chosen ? ink : text, rates[k].name);
                ring(id + k, s, 8);
            }
        } else {
            if (widget(id, b)) { *options[i].value = !on; on = !on; }
            float t = ease(&slide[id], on);
            ui_box(b, 12, ui_mix(card, card_lit, glow[id]));
            ui_text(BODY, 20, b.x + 18, b.y + 26, 0, text, options[i].name);
            ui_paragraph(14.5f, b.x + 18, b.y + 43, b.w - 36, quiet, options[i].what);
            Box s = {b.x + b.w - 18 - 46, b.y + 14, 46, 25};
            ui_box(s, 13, ui_mix(off, green, t));
            ui_box(GEOMETRY(s.x + 3 + t * 21, s.y + 3, 19, 19), 10, (Color){255, 255, 255, 255});
            ui_text(BODY, 14, s.x - 9, s.y + s.h / 2, 1, on ? green : faint, on ? "On" : "Off");
            ring(id, b, 12);
        }
        float kw = ui_text_width(BODY, 12, options[i].key) + 12, nx = b.x + 18 + ui_text_width(BODY, 20, options[i].name) + 10;
        ui_ring(GEOMETRY(nx, b.y + 17, kw, 18), 5, 1, (Color){255, 246, 230, 60});
        ui_text(BODY, 12, nx + kw / 2, b.y + 26, 0.5f, faint, options[i].key);
    }
}

// ---- Controls ---------------------------------------------------------------

static const char *const action_names[A_COUNT] = {"Left", "Right", "Up", "Down", "Jump", "Shoot", "Dig", "Choose", "Back", "Pause"};
static int listening = -1;              // action * 4 + column that waits for a key (0, 1) or a button (2, 3)

static const char *button_name(int b) {
    static const char *const labels[] = {"", "A", "B", "X", "Y", "Cross", "Circle", "Square", "Triangle"};
    static const char *const names[] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "Left stick", "Right stick", "Left bumper",
        "Right bumper", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Misc", "Paddle 1", "Paddle 2", "Paddle 3", "Paddle 4", "Touchpad"};
    if (b == 100) return "Left trigger";
    if (b == 101) return "Right trigger";
    int l = pad && b >= 0 && b < 4 ? SDL_GetGamepadButtonLabel(pad, b) : 0;
    if (l > 0 && l < (int)SDL_arraysize(labels)) return labels[l];
    return b >= 0 && b < (int)SDL_arraysize(names) ? names[b] : "Button";
}

static const char *key_name(int k) {
    static const char *const arrows[] = {"Right arrow", "Left arrow", "Down arrow", "Up arrow"};
    const char *n = SDL_GetScancodeName(k);
    if (k >= SDL_SCANCODE_RIGHT && k <= SDL_SCANCODE_UP) return arrows[k - SDL_SCANCODE_RIGHT];
    return k == SDL_SCANCODE_RETURN ? "Enter" : k == SDL_SCANCODE_ESCAPE ? "Esc" : *n ? n : "Key";
}

// Gives the waiting place its new key or button, and takes that away from any other action.
static void bind(int is_pad, int code) {
    int action = listening / 4, column = listening % 4;
    int (*all)[2] = is_pad ? cfg.pad : cfg.key, empty = is_pad ? -1 : 0;
    if (is_pad != column / 2) return;
    for (int i = 0; i < A_COUNT; i++) for (int k = 0; k < 2; k++) if (all[i][k] == code) all[i][k] = empty;
    all[action][column % 2] = code;
    listening = -1;
}

static void clear_binding(void) {
    int column = listening % 4;
    (column / 2 ? cfg.pad : cfg.key)[listening / 4][column % 2] = column / 2 ? -1 : 0;
    listening = -1;
}

static void draw_controls(Box in) {
    float name_w = 118, w = (in.w - name_w - 3 * 8 - 12) / 4, row = 45;
    ui_text(BODY, 14.5f, in.x + name_w, in.y + 8, 0, faint, "Keyboard");
    ui_text(BODY, 14.5f, in.x + name_w + 2 * w + 20, in.y + 8, 0, faint, "Gamepad");
    for (int i = 0; i < A_COUNT; i++) {
        float y = in.y + 24 + i * row;
        ui_text(BODY, 17, in.x + 4, y + 19, 0, text, action_names[i]);
        for (int k = 0; k < 4; k++) {
            int id = W_PAGE + i * 4 + k, code = k < 2 ? cfg.key[i][k] : cfg.pad[i][k - 2], set = k < 2 ? code > 0 : code >= 0;
            Box b = {in.x + name_w + k * (w + 8) + (k > 1 ? 12 : 0), y, w, row - 7};
            if (widget(id, b)) listening = i * 4 + k;
            int waits = listening == i * 4 + k;
            ui_box(b, 8, waits ? gold : ui_mix(set ? card_lit : card, (Color){255, 246, 230, 70}, glow[id]));
            const char *s = waits ? (k < 2 ? "Press a key" : "Press a button") : set ? (k < 2 ? key_name(code) : button_name(code)) : "+";
            ui_text(BODY, 15, b.x + b.w / 2, b.y + b.h / 2, 0.5f, waits ? ink : set ? text : faint, s);
            ring(id, b, 8);
        }
    }
    float y = in.y + 24 + A_COUNT * row + 8;
    char line[160];
    if (listening >= 0) SDL_strlcpy(line, "Delete leaves it empty. Click anywhere to cancel.", sizeof line);
    else if (pad) SDL_snprintf(line, sizeof line, "%.40s is connected. The left stick moves too.", SDL_GetGamepadName(pad) ? SDL_GetGamepadName(pad) : "Gamepad");
    else SDL_strlcpy(line, "No gamepad is connected. Plug one in at any time.", sizeof line);
    ui_text(BODY, 14.5f, in.x + 4, y + 19, 0, quiet, line);
    if (button(W_PAGE + 40, GEOMETRY(in.x + in.w - 170, y, 170, 38), "Reset controls", 0)) settings_reset_controls();
}

// ---- Soundtrack -------------------------------------------------------------

static const struct { const char *file, *title; } songs[] = {
    {"MAIN", "Dig It! main theme"}, {"TUNE1", "World map"}, {"TUNE2", "Dry Lands 1"}, {"TUNE3", "Dry Lands 2"},
    {"TUNE0", "Dry Lands and Frozen North"}, {"TUNE7", "Great Waters"}, {"TUNE4", "Frozen North 1"}, {"TUNE8", "Frozen North 2"},
    {"TUNE12", "Underworld map"}, {"TUNE6", "Underworld"}, {"TUNE9", "Deep in every world"}, {"TUNE5", "Spurkasaur’s lair"},
    {"TUNE10", "Bonus room 1"}, {"TUNE11", "Bonus room 2"},
    {"TUNE13", "Story"}, {"TUNE14", "Bonus games and credits"}, {"J_PIXEL", "Pixel Painters logo"}, {"J_SUPER", "Super"},
    {"J_WIN", "Win 1"}, {"J_WIN2", "Win 2"}, {"J_DIED", "Lost a life"}, {"J_GOVER2", "Game over"}, {"J_SAD", "Sad news"},
    {"J_GOVER", "Unused: Game over"}, {"J_LONG", "Unused: Long"}, {"J_LOUD", "Unused: Loud"}, {"J_SAD2", "Unused: Sad"},
};
enum { SONGS = sizeof songs / sizeof *songs };
static int song = -1;
static double song_time;

static void play(int n) {
    char name[16];
    song = n < 0 ? -1 : n % SONGS;
    if (song >= 0) SDL_snprintf(name, sizeof name, "%s.DAT", songs[song].file);
    if (!audio_song(song >= 0 ? name : NULL)) song = -1;
    song_time = now;
}

static void keep_playing(void) {        // on to the next song when one ends or starts over
    if (song < 0) return;
    plat_audio_lock();
    int over = !music_playing() || music_looped();
    plat_audio_unlock();
    if (over) play(song + 1);
}

static void draw_soundtrack(Box in) {
    enum { ROWS = (SONGS + 1) / 2 };
    float w = (in.w - 16) / 2, bar = 66, row = (in.h - bar - 12) / ROWS;
    for (int i = 0; i < SONGS; i++) {
        Box b = {in.x + i / ROWS * (w + 16), in.y + i % ROWS * row, w, row - 3};
        int id = W_PAGE + i, on = song == i;
        if (widget(id, b)) play(on ? -1 : i);
        ui_box(b, 7, on ? (Color){245, 181, 58, 46} : ui_mix(none, card_lit, glow[id]));
        char n[4];
        SDL_snprintf(n, sizeof n, "%d", i + 1);
        if (on) ui_triangle(b.x + 21, b.y + b.h / 2, 11, 1, gold);
        else ui_text(BODY, 13.5f, b.x + 28, b.y + b.h / 2, 1, faint, n);
        ui_text(BODY, 15.5f, b.x + 42, b.y + b.h / 2, 0, on ? gold : text, songs[i].title);
        ring(id, b, 7);
    }
    Box b = {in.x, in.y + in.h - bar, in.w, bar};
    ui_box(b, 12, card);
    float y = b.y + b.h / 2, x = b.x + 18;
    for (int k = 0; k < 3; k++) {
        Box s = {x + k * 54, y - 22, 46, 44};
        int id = W_PAGE + SONGS + k;
        if (widget(id, s)) play(k == 1 ? (song >= 0 ? -1 : 0) : song < 0 ? 0 : k ? song + 1 : song + SONGS - 1);
        Color c = k == 1 ? ink : text;
        ui_box(s, 10, k == 1 ? ui_mix((Color){226, 160, 40, 255}, (Color){255, 200, 84, 255}, glow[id]) : ui_mix(card_lit, (Color){255, 246, 230, 70}, glow[id]));
        float cx = s.x + s.w / 2;
        if (k == 1 && song >= 0) ui_box(GEOMETRY(cx - 7, y - 7, 14, 14), 2, c);
        else if (k == 1) ui_triangle(cx + 1, y, 18, 1, c);
        else {
            int way = k ? 1 : -1;
            ui_triangle(cx - way * 2, y, 14, way, c);
            ui_box(GEOMETRY(cx + way * 7 - 1.5f, y - 7, 3, 14), 0, c);
        }
        ring(id, s, 10);
    }
    x += 3 * 54 + 14;
    ui_text(BODY, 18, x, y, 0, song >= 0 ? text : quiet, song >= 0 ? songs[song].title : "Pick a song. They play one after another.");
    if (song >= 0) {
        char t[16];
        int s = (int)(now - song_time);
        SDL_snprintf(t, sizeof t, "%d:%02d", s / 60, s % 60);
        ui_text(BODY, 16, b.x + b.w - 22, y, 1, quiet, t);
    }
}

// ---- Game files -------------------------------------------------------------

// The system's file windows may answer from another thread, so the answer waits here.
static SDL_Mutex *answer_lock;
static char answer[1024];
static char message[256];
static int message_bad;

static void SDLCALL picked(void *user, const char *const *files, int filter) {
    (void)user; (void)filter;
    SDL_LockMutex(answer_lock);
    if (files && files[0]) SDL_strlcpy(answer, files[0], sizeof answer);
    else if (!files) SDL_strlcpy(answer, "?", sizeof answer);           // there is no such window here
    SDL_UnlockMutex(answer_lock);
}

static void say(int bad, const char *s) { message_bad = bad; SDL_strlcpy(message, s, sizeof message); }

static void use_folder(const char *dir) {
    play(-1);
    data_set_dir(dir);
    ready = has_game(dir);
    backdrop_load(renderer);
}

static void go(int to);

static void start_using(const char *dir) {
    SDL_strlcpy(cfg.game_dir, dir, sizeof cfg.game_dir);
    settings_save();
    use_folder(dir);
    say(0, "Dig It! is ready to play.");
    go(OPTIONS);                        // show the player what there is to adjust
    focus = W_PLAY;
}

// The same folder may be chosen again with other files in it, so look at the disk.
static int right_version(const char *dir) {
    char path[1100];
    size_t size = 0;
    void *exe = find_file(dir, "MAIN.EXE", path, sizeof path) ? SDL_LoadFile(path, &size) : NULL;
    int ok = exe && known_program(exe, (u32)size);
    SDL_free(exe);
    return ok;
}

#define OTHER_VERSION "This is another version of Dig It!, which this program does not know."

static int unpack_game(const char *zip) {        // 1 = done, 0 = not the game, -1 = another version
    char dir[1024];
    SDL_snprintf(dir, sizeof dir, "%s/game", save_dir);
    SDL_CreateDirectory(dir);
    int ok = zip_import(zip, dir);
    if (ok < 0) say(1, OTHER_VERSION);
    if (ok < 1) return ok;
    start_using(dir);
    return 1;
}

// "Get the game" opens a download page in the browser. The launcher then keeps
// an eye on the Downloads folder and unpacks the game's ZIP when it arrives.
#define GAME_PAGE "https://www.myabandonware.com/download/m1bj-dig-it"
enum { WATCH_FOR = 30 * 60 };           // seconds
static double watch_until, watch_next;
static SDL_Time watch_from;             // only files at least this new

static int downloads(char *out, size_t n) {
    const char *dir = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS), *home = dir ? NULL : SDL_GetUserFolder(SDL_FOLDER_HOME);
    if (!dir && !home) return 0;
    SDL_snprintf(out, n, "%s%s", dir ? dir : home, dir ? "" : "Downloads");
    SDL_PathInfo info;
    return SDL_GetPathInfo(out, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

// Tries each .zip once it has stopped growing, and again only if it changes.
static int look_for_zip(const char *dir) {
    static struct { char name[256]; SDL_Time time; Uint64 size; int tried; } known[64];
    static int at;
    int count = 0, found = 0;
    char **names = SDL_GlobDirectory(dir, "*.zip", SDL_GLOB_CASEINSENSITIVE, &count);
    for (int i = 0; names && i < count && !found; i++) {
        char path[1300];
        SDL_PathInfo info;
        SDL_snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        if (SDL_strpbrk(names[i], "/\\") || !SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE || info.modify_time < watch_from || info.size < 1 << 20) continue;
        int k = 0;
        while (k < 64 && SDL_strcmp(known[k].name, names[i])) k++;
        if (k == 64) {
            k = at++ % 64;
            SDL_strlcpy(known[k].name, names[i], sizeof known[k].name);
            known[k].size = 0;
        }
        if (known[k].size != info.size || known[k].time != info.modify_time) {      // new, or still growing
            known[k].size = info.size;
            known[k].time = info.modify_time;
            known[k].tried = 0;
        } else if (!known[k].tried) {
            known[k].tried = 1;
            found = unpack_game(path) > 0;
        }
    }
    SDL_free(names);
    return found;
}

// A ZIP that was put next to this program, or in a folder named "game" there.
static void look_beside(void) {
    const char *base = SDL_GetBasePath(), *const places[] = {"", "game"};
    for (int k = 0; base && !ready && k < 2; k++) {
        char dir[1100], path[1400];
        int count = 0;
        SDL_snprintf(dir, sizeof dir, "%s%s", base, places[k]);
        char **names = SDL_GlobDirectory(dir, "*.zip", SDL_GLOB_CASEINSENSITIVE, &count);
        for (int i = 0; names && !ready && i < count; i++) {
            SDL_snprintf(path, sizeof path, "%s/%s", dir, names[i]);
            if (!SDL_strpbrk(names[i], "/\\")) unpack_game(path);
        }
        SDL_free(names);
    }
}

static void get_game(void) {
    char dir[1024];
    if (!SDL_OpenURL(GAME_PAGE)) { say(1, "The browser did not open. Get the ZIP yourself, then drag it onto this window."); return; }
    if (!downloads(dir, sizeof dir)) { say(0, "Download the ZIP in your browser, then choose it here."); return; }
    SDL_GetCurrentTime(&watch_from);
    watch_from -= SDL_SECONDS_TO_NS(5);
    watch_until = now + WATCH_FOR;
    watch_next = 0;
    say(0, "Start the download in your browser. The game is set up here when it arrives.");
}

static void watch(void) {
    char dir[1024];
    if (now >= watch_until || now < watch_next) return;
    watch_next = now + 1;
    if (ready || (downloads(dir, sizeof dir) && look_for_zip(dir))) {
        watch_until = 0;
        if (ready) SDL_RaiseWindow(window);
    }
}

// A folder with the files, a .zip with them, or one of the files.
static void take_files(const char *path) {
    char dir[1024];
    SDL_PathInfo info;
    size_t n = SDL_strlen(path);
    if (!SDL_strcmp(path, "?")) { say(1, "The file window did not open. Drag the ZIP or the folder onto this window instead."); return; }
    if (!SDL_GetPathInfo(path, &info)) { say(1, "That could not be opened."); return; }
    if (info.type != SDL_PATHTYPE_DIRECTORY && n > 4 && !SDL_strcasecmp(path + n - 4, ".zip")) {
        if (!unpack_game(path)) say(1, "That ZIP does not hold a complete copy of Dig It!, or it is damaged.");
        return;
    }
    SDL_strlcpy(dir, path, sizeof dir);
    if (info.type != SDL_PATHTYPE_DIRECTORY) for (n = SDL_strlen(dir); n && dir[n - 1] != '/' && dir[n - 1] != '\\';) dir[--n] = 0;
    if (!has_game(dir)) { say(1, "That folder does not have all seven Dig It! files."); return; }
    if (!right_version(dir)) { say(1, OTHER_VERSION); return; }
    start_using(dir);
}

static void draw_files(Box in) {
    float y = in.y;
    y += ui_paragraph(16, in.x, y, in.w, quiet, "This program needs the files of the original 1996 game. Drag your ZIP or folder onto this window, or choose it below. The game is built from it on your computer each time you press Play.") + 20;
    float x = in.x;
    if (!ready) {
        if (button(W_PAGE + 3, GEOMETRY(x, y, 190, 48), "Get the game", 1)) get_game();
        x += 204;
    }
    if (button(W_PAGE, GEOMETRY(x, y, 190, 48), "Choose a ZIP", 0)) {
        static const SDL_DialogFileFilter zips[] = {{"ZIP files", "zip"}, {"All files", "*"}};
        SDL_ShowOpenFileDialog(picked, NULL, window, zips, 2, NULL, false);
    }
    if (button(W_PAGE + 1, GEOMETRY(x + 204, y, 190, 48), "Choose a folder", 0)) SDL_ShowOpenFolderDialog(picked, NULL, window, NULL, false);
    y += 72;
    if (message[0]) {
        Box b = {in.x, y, in.w, 44};
        Color c = message_bad ? red : green;
        ui_box(b, 10, (Color){c.r, c.g, c.b, 40});
        ui_text(BODY, 15.5f, b.x + 16, b.y + b.h / 2, 0, ui_mix(c, text, 0.35f), message);
        y += 62;
    }
    float w = (in.w - 3 * 10) / 4;
    for (int i = 0; i < GAME_FILES; i++) {
        char path[1100];
        int there = find_file(data_dir(), game_files[i], path, sizeof path);
        Box b = {in.x + i % 4 * (w + 10), y + i / 4 * 52, w, 42};
        ui_box(b, 10, card);
        ui_box(GEOMETRY(b.x + 16, b.y + 16, 10, 10), 5, there ? green : off);
        ui_text(BODY, 15.5f, b.x + 38, b.y + 21, 0, there ? text : faint, game_files[i]);
    }
    y += 122;
    if (ready) {
        ui_text(BODY, 14, in.x, y, 0, faint, "Playing from");
        y += 14;
        ui_paragraph(14.5f, in.x, y, in.w, quiet, data_dir());
    }
    ui_text(BODY, 14, in.x, in.y + in.h - 58, 0, faint, "Saved games and settings");
    ui_paragraph(14.5f, in.x, in.y + in.h - 44, in.w - 190, quiet, save_dir);
    if (button(W_PAGE + 2, GEOMETRY(in.x + in.w - 170, in.y + in.h - 48, 170, 40), "Open folder", 0)) {
        char url[1200];
        SDL_snprintf(url, sizeof url, "file://%s%s", save_dir[0] == '/' ? "" : "/", save_dir);
        for (char *p = url; *p; p++) if (*p == '\\') *p = '/';
        if (!SDL_OpenURL(url)) say(1, "The folder could not be opened.");
    }
}

// ---- The screen -------------------------------------------------------------

static void go(int to) {
    if (page != to) page_time = now;
    page = to;
    listening = -1;
    if (focus >= W_PAGE) focus = W_NAV + to;
}

static void draw(void) {
    static const char *const pages[PAGES] = {"Options", "Controls", "Soundtrack", "Game files"};
    static void (*const draw_page[PAGES])(Box) = {draw_options, draw_controls, draw_soundtrack, draw_files};
    int w, h;
    SDL_GetRenderOutputSize(renderer, &w, &h);
    ui_begin(renderer);
    backdrop_draw(renderer, w, h, now);
    spot_count = 0;

    if (logo[0]) {
        float x = 52, y = 72, x1 = x + 352, y1 = y + 352 * (float)logo[0]->h / logo[0]->w;
        ui_pixels(&x, &y);
        ui_pixels(&x1, &y1);
        int i = 2;
        while (i && (!logo[i] || logo[i]->w < x1 - x)) i--;
        SDL_RenderTexture(renderer, logo[i], NULL, &(SDL_FRect){x, y, x1 - x, y1 - y});
    } else ui_text(TITLE, 92, 54, 118, 0, gold, "Dig It!");

    Box b = {56, 232, 340, 78};
    int hit = widget(W_PLAY, b);
    ui_box(GEOMETRY(b.x, b.y + 5, b.w, b.h), 16, (Color){0, 0, 0, 90});
    ui_box(b, 16, ready ? ui_mix((Color){238, 170, 44, 255}, (Color){255, 206, 92, 255}, glow[W_PLAY]) : ui_mix(card_lit, (Color){255, 246, 230, 70}, glow[W_PLAY]));
    if (ready) {
        float tw = ui_text_width(TITLE, 40, "Play");
        ui_triangle(b.x + b.w / 2 - tw / 2 - 16, b.y + b.h / 2, 28, 1, ink);
        ui_text(TITLE, 40, b.x + b.w / 2 + 14, b.y + b.h / 2, 0.5f, ink, "Play");
    } else ui_text(TITLE, 26, b.x + b.w / 2, b.y + b.h / 2, 0.5f, text, "Add the game files");
    ring(W_PLAY, b, 16);
    if (hit) { if (ready) result = 1; else go(FILES); }

    for (int i = 0; i <= PAGES; i++) {
        int id = W_NAV + i, here = i == page;
        Box n = {56, 336 + i * 54 + (i == PAGES ? 18 : 0), 340, 46};
        if (widget(id, n)) { if (i == PAGES) result = 0; else go(i); }
        if (here) ui_box(GEOMETRY(n.x, n.y + 11, 4, 24), 2, gold);
        ui_box(n, 10, ui_mix(here ? card_lit : none, (Color){255, 246, 230, 52}, glow[id]));
        ui_text(BODY, 21, n.x + 20, n.y + n.h / 2, 0, here ? gold : text, i == PAGES ? "Quit" : pages[i]);
        if (i == FILES && !ready) ui_box(GEOMETRY(n.x + n.w - 28, n.y + 18, 10, 10), 5, red);
        if (i == SOUNDTRACK && song >= 0) ui_triangle(n.x + n.w - 24, n.y + n.h / 2, 12, 1, gold);
        ring(id, n, 10);
    }

    Box p = {452, 48, 772, 624};
    ui_box(p, 20, panel);
    ui_ring(p, 20, 1, (Color){255, 246, 230, 30});
    ui_text(TITLE, 32, p.x + 28, p.y + 42, 0, text, pages[page]);
    if (page == OPTIONS) ui_text(BODY, 14, p.x + p.w - 28, p.y + 44, 1, faint, "The keys also work while you play");
    draw_page[page](GEOMETRY(p.x + 28, p.y + 76, p.w - 56, p.h - 104));

    SDL_memcpy(old_spots, spots, sizeof spots);
    old_count = spot_count;
    pressed = 0;
    SDL_RenderPresent(renderer);
}

// ---- Input ------------------------------------------------------------------

static void point(float x, float y) {
    if (SDL_fabsf(x - mouse_x) < 0.5f && SDL_fabsf(y - mouse_y) < 0.5f) return;
    mouse_x = x;
    mouse_y = y;
    keys_used = 0;
    for (int i = 0; i < old_count; i++) if (inside(old_spots[i].box, x, y)) focus = old_spots[i].id;
}

static void choose(void) { keys_used = 1; pressed = focus; }
static void step_back(void) { keys_used = 1; focus = focus >= W_PAGE ? W_NAV + page : W_PLAY; }

static void on_event(SDL_Event *e) {
    static int stick, trigger[2];
    if (e->type == SDL_EVENT_MOUSE_MOTION || e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) SDL_ConvertEventToRenderCoordinates(renderer, e);
    gamepad_event(e);
    switch (e->type) {
    case SDL_EVENT_QUIT: result = 0; break;
    case SDL_EVENT_MOUSE_MOTION: {
        float x = e->motion.x, y = e->motion.y;
        ui_point(&x, &y);
        point(x, y);
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        float x = e->button.x, y = e->button.y;
        ui_point(&x, &y);
        point(x, y);
        if (listening >= 0) { listening = -1; break; }
        if (e->button.button != SDL_BUTTON_LEFT) break;
        for (int i = 0; i < old_count; i++) if (inside(old_spots[i].box, x, y)) pressed = focus = old_spots[i].id;
        break;
    }
    case SDL_EVENT_KEY_DOWN: {
        SDL_Scancode k = e->key.scancode;
        if (listening >= 0) {
            if (e->key.repeat) break;
            if (k == SDL_SCANCODE_DELETE) clear_binding();
            else if (listening % 4 < 2) bind(0, k);
            else if (k == SDL_SCANCODE_ESCAPE) listening = -1;
            break;
        }
        if (k == SDL_SCANCODE_LEFT) move(-1, 0);
        if (k == SDL_SCANCODE_RIGHT) move(1, 0);
        if (k == SDL_SCANCODE_UP) move(0, -1);
        if (k == SDL_SCANCODE_DOWN) move(0, 1);
        if (e->key.repeat) break;
        if (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER || k == SDL_SCANCODE_SPACE) choose();
        if (k == SDL_SCANCODE_ESCAPE) step_back();
        break;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        int b = e->gbutton.button;
        if (listening >= 0) { if (listening % 4 >= 2) bind(1, b); break; }
        if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) move(-1, 0);
        if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) move(1, 0);
        if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) move(0, -1);
        if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) move(0, 1);
        if (b == SDL_GAMEPAD_BUTTON_SOUTH) choose();
        if (b == SDL_GAMEPAD_BUTTON_EAST) step_back();
        if (b == SDL_GAMEPAD_BUTTON_START) { focus = W_PLAY; choose(); }
        if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) go((page + PAGES - 1) % PAGES);
        if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) go((page + 1) % PAGES);
        break;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        int a = e->gaxis.axis, v = e->gaxis.value;
        if (a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || a == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
            int n = a == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, on = v > 16000;
            if (on && !trigger[n] && listening >= 0 && listening % 4 >= 2) bind(1, 100 + n);
            trigger[n] = on;
        }
        if (a != SDL_GAMEPAD_AXIS_LEFTX && a != SDL_GAMEPAD_AXIS_LEFTY) break;
        int bit = a == SDL_GAMEPAD_AXIS_LEFTX ? 1 : 2, way = v > 20000 ? 1 : v < -20000 ? -1 : 0;
        if (!way && SDL_abs(v) < 12000) stick &= ~bit;
        if (way && !(stick & bit)) {
            stick |= bit;
            if (listening < 0) move(bit == 1 ? way : 0, bit == 2 ? way : 0);
        }
        break;
    }
    case SDL_EVENT_DROP_FILE: go(FILES); if (e->drop.data) take_files(e->drop.data); break;
    case SDL_EVENT_RENDER_TARGETS_RESET: case SDL_EVENT_RENDER_DEVICE_RESET: ui_forget(); load_logo(); backdrop_load(renderer); break;
    }
}

int launcher_run(SDL_Window *w, SDL_Renderer *r, const char *save) {
    window = w;
    renderer = r;
    save_dir = save;
    answer_lock = SDL_CreateMutex();
    ready = has_game(data_dir());
    page = ready ? OPTIONS : FILES;
    result = -1;
    load_logo();
    look_beside();
    backdrop_load(r);
    for (double next = 0; result < 0;) {
        now = plat_time();
        SDL_Event e;
        while (SDL_PollEvent(&e)) on_event(&e);
        char path[1024];
        SDL_LockMutex(answer_lock);
        SDL_strlcpy(path, answer, sizeof path);
        answer[0] = 0;
        SDL_UnlockMutex(answer_lock);
        if (path[0]) take_files(path);
        watch();
        keep_playing();
        draw();
        next = SDL_max(next + 1 / 125., now);           // in case the display does not set the pace
        plat_wait(next);
    }
    play(-1);
    settings_save();
    ui_forget();
    return result;
}
