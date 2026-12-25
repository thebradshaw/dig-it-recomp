// Stands in for DOS, the DPMI extender, the BIOS and the VGA card.
#include "host.h"
#include "enhance.h"
#include <ctype.h>
#include <setjmp.h>
#ifdef _WIN32       // jump out of the game's code without looking for exception handlers in it
#undef setjmp
#define setjmp(buffer) _setjmp(buffer, NULL)
#endif
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#else
#include <sys/stat.h>
#endif

Regs R;
Seg S_es, S_cs, S_ss, S_ds, S_fs, S_gs;
u16 R_ip, R_cs;
int cf, of, df, fuel;
u32 zr;
s32 sg;
u8 mem[MEM_SIZE];
u32 sel_base[8192];
static u32 sel_size[8192];

static Options opt;
static jmp_buf quit_jmp;
static int quit_code;
static volatile int quitting;

#define FUEL 200000

// ---- Selectors and memory --------------------------------------------------

static u32 heap_top = 0x200000;
static u16 next_sel = 0x1007;
#define FREE_MAX 512
static struct { u32 base, size; } free_blocks[FREE_MAX];
static int free_count;

static void define(u16 sel, u32 base, u32 size) { sel_base[sel >> 3] = base; sel_size[sel >> 3] = size; }

int sel_valid(u16 sel) { return sel_size[sel >> 3] != 0; }

void setseg(Seg *s, u16 sel) {
    s->sel = sel;
    s->base = sel_base[sel >> 3];
    if (sel > 3 && !sel_size[sel >> 3]) fatal("Bad selector %04x loaded", sel);
}

static u16 alloc(u32 size) {
    size = (size + 15) & ~15u;
    if (!size) size = 16;
    u32 base = 0;
    for (int i = 0; i < free_count && !base; i++)
        if (free_blocks[i].size == size) {
            base = free_blocks[i].base;
            free_blocks[i] = free_blocks[--free_count];
        }
    if (!base) {
        if (heap_top + size > MEM_SIZE) return 0;
        base = heap_top;
        heap_top += size;
    }
    memset(mem + base, 0, size);
    u16 sel = next_sel;
    for (u32 o = 0; o < size; o += 0x10000, next_sel += 8) define(next_sel, base + o, size - o);
    if (next_sel > 0xFF00) next_sel = 0x1007;
    return sel;
}

static void release(u16 sel) {
    u32 size = sel_size[sel >> 3];
    if (size && free_count < FREE_MAX) {
        free_blocks[free_count].base = sel_base[sel >> 3];
        free_blocks[free_count++].size = size;
    }
    for (u32 o = 0; o < size; o += 0x10000) sel_size[(sel >> 3) + (o >> 16)] = 0;
}

// ---- Control flow ----------------------------------------------------------

void host_quit(int code) { quitting = 1; quit_code = code; }
int host_quitting(void) { return quitting; }

void bad_code(int seg, int off) { fatal("Untranslated code reached at %d:%04x", seg, off); }
void divide_error(void) { fatal("Division error in the game code"); }

void dispatch(u16 sel, u16 off) {
    int lo = 0, hi = game_func_count;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        const GameFunc *g = &game_funcs[m];
        if (g->sel < sel || (g->sel == sel && g->off < off)) lo = m + 1;
        else hi = m;
    }
    if (lo == game_func_count || game_funcs[lo].sel != sel || game_funcs[lo].off != off)
        fatal("Jump to unknown code %d:%04x", sel >> 4, off);
    game_funcs[lo].fn();
}

// A ret that doesn't go back to its caller is really a jump. Follow it until
// something does return to the caller.
void redirect(u16 want_cs, u16 want_ip) {
    while (R_cs != want_cs || R_ip != want_ip) dispatch(R_cs, R_ip);
}

// ---- VGA -------------------------------------------------------------------

static u8 planes[4][0x10000], latch[4], dac[768];
static u8 seq[8] = {0, 0, 15, 0, 14}, gc[16], crtc[32];
static u8 seq_i, gc_i, crtc_i;
static int dac_w, dac_r, dirty = 1;

// What a picture's sides show in the wide view: the picture itself, folded over
// (see fill_sides), or what title.c paints for the company logo and the title.
enum { FOLDED, LOGO, TITLE };
enum { FOLD = 14 };
static int side_fold = FOLD, next_fold = FOLD, sides, next_sides, backdrop;
static int movie_frame;                 // of the title
void host_sides(int fold) { side_fold = next_fold = fold; }
void host_logo(void) { if (logo_open()) next_sides = LOGO; }
void host_title(void) { if (title_open()) { sides = TITLE; movie_frame = -EARLY; } }
void host_title_frame(int n) { movie_frame = n; }

static void set_mode13(void) {
    memset(planes, 0, sizeof planes);
    scene_leave();
    side_fold = next_fold;
    sides = next_sides;
    next_sides = FOLDED;
    next_fold = FOLD;
    backdrop = 0;
    memset(crtc, 0, sizeof crtc);
    crtc[0x13] = 40;
    seq[2] = 15;
    seq[4] = 14;            // chain-4: one byte per pixel
    gc[5] = 0x40;
    gc[8] = 0xFF;
    dirty = 1;
}

u8 vga_read(u16 a) {
    if (seq[4] & 8) return planes[a & 3][a & 0xFFFC];
    for (int p = 0; p < 4; p++) latch[p] = planes[p][a];
    return latch[gc[4] & 3];
}

void vga_write(u16 a, u8 v) {
    dirty = 1;
    if (seq[4] & 8) { planes[a & 3][a & 0xFFFC] = v; return; }
    int latched = (gc[5] & 3) == 1;
    for (int p = 0; p < 4; p++)
        if (seq[2] >> p & 1) planes[p][a] = latched ? latch[p] : (v & gc[8]) | (latch[p] & ~gc[8]);
}

// What the window shows: colour numbers and palette, copied when the game waits.
static u8 shown[NORMAL_W * VIEW_H], still[NORMAL_W * VIEW_H], shown_dac[768], old_dac[768];
static double dac_time, movie_time;
static int shown_sides, shown_movie;

void host_still(int page) {
    memcpy(still, mem + sel_base[r16(sel_base[game_entry[4] >> 3], 0x7A60 + page * 2) >> 3], sizeof still);
    backdrop = 1;
}

static void present(void) {
    if (!dirty) return;
    dirty = 0;
    plat_video_lock();
    int chained = seq[4] & 8;
    u16 start = crtc[0x0C] << 8 | crtc[0x0D];
    u8 *q = shown;
    for (int y = 0; y < VIEW_H; y++) {
        u16 row = chained ? 0 : start + y * crtc[0x13] * 2;
        for (int x = 0; x < NORMAL_W; x++)
            *q++ = chained ? planes[x & 3][(y * 320 + x) & 0xFFFC] : planes[x & 3][(u16)(row + x / 4)];
    }
    shown_sides = sides;
    if (shown_movie != movie_frame) { shown_movie = movie_frame; movie_time = plat_time(); }
    if (memcmp(shown_dac, dac, sizeof dac)) {
        // Only the small steps of a fade are smoothed. A bigger change belongs to
        // another picture, which must not show in the colours of the one before.
        // Black is black at once, too: the next picture may already be there.
        int step = 0, lit = 0;
        for (int i = 0; i < 768; i++) lit |= dac[i];
        for (int i = 0; i < 768; i++) if (abs(dac[i] - shown_dac[i]) > step) step = abs(dac[i] - shown_dac[i]);
        memcpy(old_dac, lit && step <= 12 ? shown_dac : dac, sizeof dac);
        memcpy(shown_dac, dac, sizeof dac);
        dac_time = plat_time();
    }
    plat_video_unlock();
}

// Fills the sides of a 4:3 picture for the wide view: the picture turned around,
// getting darker outwards. Only its outer side_fold columns are used, over and
// over, so that no lettering shows up there. A story picture uses the one without
// its text (backdrop); what differs from that fades in and out near the seam.
static void fill_sides(u32 *out, const u32 *pal) {
    enum { SIDE = (WIDE_W - NORMAL_W) / 2, RIM = 2, SEAM = 8 };       // many pictures have a black rim
    const u8 *from = backdrop ? still : shown;
    for (int y = 0; y < VIEW_H; y++)
        for (int i = 0; i < WIDE_W; i++) {
            int x = i - SIDE, m = x;
            int away = x < RIM ? RIM - x : x >= NORMAL_W - RIM ? x - NORMAL_W + RIM + 1 : 0;   // from the picture
            if (away) {
                int k = (away - 1) % (2 * side_fold);
                if (k >= side_fold) k = 2 * side_fold - 1 - k;
                m = x < RIM ? RIM + k : NORMAL_W - 1 - RIM - k;
            }
            int in = x < NORMAL_W - 1 - x ? x : NORMAL_W - 1 - x;               // from its nearest edge
            u32 c = pal[from[y * NORMAL_W + m]], keep = 256 - away * 150 / SIDE;
            if (!away && (!backdrop || in >= SEAM)) { out[y * WIDE_W + i] = pal[shown[y * NORMAL_W + x]]; continue; }
            u32 d = away ? 0 : pal[shown[y * NORMAL_W + x]], share = away ? 0 : in * 256 / SEAM, mixed = 0xFF;
            for (int k = 16; k >= 0; k -= 8)
                mixed = mixed << 8 | (((c >> k & 255) * keep >> 8) * (256 - share) + (d >> k & 255) * share) >> 8;
            out[y * WIDE_W + i] = mixed;
        }
}

int host_picture(u32 *out) {
    static u8 px[WIDE_W * VIEW_H];
    u32 pal[256];
    plat_video_lock();
    double now = plat_time(), t = cfg.fps == 23 ? 1 : (now - dac_time) * TICK_HZ / 6;   // fades step once per frame
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    for (int i = 0; i < 256; i++) {
        pal[i] = 0xFF;
        for (int k = 0; k < 3; k++) {
            double v = old_dac[i * 3 + k] + (shown_dac[i * 3 + k] - old_dac[i * 3 + k]) * t;
            pal[i] = pal[i] << 8 | (u32)(v * 255 / 63 + 0.5);
        }
    }
    int w = cfg.wide ? WIDE_W : NORMAL_W, ready = scene_ready();
    if (ready) scene_draw(px, w, now);
    else if (shown_sides == TITLE) {
        double part = cfg.fps == 23 ? 0 : (now - movie_time) * TICK_HZ / 7;     // a frame of it takes 7 ticks
        title_draw(px, w, shown_movie + (part < 0 ? 0 : part > 1 ? 1 : part));
        ready = 1;
    } else if (shown_sides == LOGO && cfg.wide) {
        logo_draw(px);
        ready = 1;
    }
    if (!ready && cfg.wide) fill_sides(out, pal);
    else for (int i = 0; i < w * VIEW_H; i++) out[i] = pal[(ready ? px : shown)[i]];
    plat_video_unlock();
    return w;
}

// Test aid: compares scene.c's picture with the one the game drew.
int host_compare(int box[4]) {
    static u8 px[NORMAL_W * VIEW_H];
    if (scene_ready() != 2) return -1;
    u32 ds = sel_base[game_entry[4] >> 3];
    u16 page = r16(ds, 0xCF60);                     // where the game just drew
    int planar = r16(ds, 0x7A54);
    const u8 *flat = mem + sel_base[r16(ds, 0x7B20) >> 3];
    scene_draw(px, NORMAL_W, 1e18);
    int n = 0;
    box[0] = box[1] = 999;
    box[2] = box[3] = -1;
    for (int i = 0; i < NORMAL_W * VIEW_H; i++) {
        int x = i % NORMAL_W, y = i / NORMAL_W;
        if (px[i] == (planar ? planes[x & 3][(u16)(page + y * 80 + x / 4)] : flat[i])) continue;
        n++;
        if (x < box[0]) box[0] = x;
        if (y < box[1]) box[1] = y;
        if (x > box[2]) box[2] = x;
        if (y > box[3]) box[3] = y;
    }
    return n;
}

// ---- Time, input and presentation ------------------------------------------

typedef struct { u8 code, ext, down; } Key;
static Key keys[64];
static _Atomic unsigned key_head, key_tail;     // filled by the window's thread, emptied by the game's
static u8 port60;
static u16 counters_at[8];
static double vbl_state;

void host_key(u8 code, int ext, int down) {
    if (key_head - key_tail >= 64) return;
    keys[key_head % 64] = (Key){code, ext, down};
    key_head++;
}

static u64 ticks(void) { return (u64)(plat_time() * TICK_HZ); }

static struct { u16 sel, off; } vec[256];

static void interrupt(int n) {
    if (!vec[n].sel) return;
    Regs r = R;
    Seg e = S_es, s = S_ss, d = S_ds, f = S_fs, g = S_gs;
    u16 ip = R_ip, cs = R_cs;
    int c = cf, o = of, dd = df;
    u32 z = zr;
    s32 sn = sg;
    push16(getflags());
    push16(0);
    push16(0);
    dispatch(vec[n].sel, vec[n].off);
    R = r; S_es = e; S_ss = s; S_ds = d; S_fs = f; S_gs = g;
    R_ip = ip; R_cs = cs; cf = c; of = o; df = dd; zr = z; sg = sn;
}

static void deliver_keys(void) {
    static int busy;
    if (busy) return;
    busy = 1;
    while (key_tail != key_head) {
        Key k = keys[key_tail % 64];
        key_tail++;
        if (k.ext) { port60 = 0xE0; interrupt(9); }
        port60 = k.code | (k.down ? 0 : 0x80);
        interrupt(9);
    }
    busy = 0;
}

static u32 bios_extra;

static void service(void) {
    fuel = FUEL;
    u32 t = (u32)(plat_time() * 18.2065) + bios_extra;
    memcpy(mem + 0x46C, &t, 4);
    if (quitting) longjmp(quit_jmp, 1);
    plat_pump();
    deliver_keys();
}

// Reached after many backward jumps with no other service call. The BIOS clock
// moves one step each time as well as with real time: the Borland start-up code
// times a loop against it, and overflows on fast machines otherwise
// ("Runtime error 200").
void host_poll(void) { bios_extra++; service(); }

// Called when the game is waiting for time to pass.
void host_idle(void) {
    present();
    plat_wait((ticks() + 1.001) / TICK_HZ);
    service();
}

// The original timed its fades by counting in a loop, far too fast here.
void host_wait(int ms) {
    present();
    plat_wait(plat_time() + ms / 1000.0);
    service();
}

// ---- Ports -----------------------------------------------------------------

u8 port_in8(u16 p) {
    switch (p) {
    case 0x60: return port60;
    case 0x3C5: return seq[seq_i & 7];
    case 0x3CF: return gc[gc_i & 15];
    case 0x3D5: return crtc[crtc_i & 31];
    case 0x3C9: { u8 v = dac[dac_r]; dac_r = (dac_r + 1) % 768; return v; }
    case 0x3DA: {                      // vertical retrace, 70 times a second
        double t = plat_time() * 70;
        double phase = t - (u64)t;
        if (phase >= 0.05 && vbl_state == phase) plat_wait(((u64)t + 1.001) / 70);
        vbl_state = phase;
        present();
        service();
        return phase < 0.05 ? 9 : 0;
    }
    case 0x201: return 0xFF;           // no DOS joystick; pads are mapped to keys
    }
    return 0;
}
u16 port_in16(u16 p) { return port_in8(p) | port_in8(p + 1) << 8; }

void port_out8(u16 p, u8 v) {
    switch (p) {
    case 0x3C4: seq_i = v; break;
    case 0x3C5: seq[seq_i & 7] = v; break;
    case 0x3CE: gc_i = v; break;
    case 0x3CF: gc[gc_i & 15] = v; break;
    case 0x3D4: crtc_i = v; break;
    case 0x3D5: crtc[crtc_i & 31] = v; dirty = 1; break;
    case 0x3C7: dac_r = v * 3; break;
    case 0x3C8: dac_w = v * 3; break;
    case 0x3C9: dac[dac_w] = v & 63; dac_w = (dac_w + 1) % 768; dirty = 1; break;
    }
}
void port_out16(u16 p, u16 v) { port_out8(p, v); port_out8(p + 1, v >> 8); }

// ---- Files -----------------------------------------------------------------

// A handle is either a file in the save folder or one of the game's own files.
typedef struct { FILE *f; const GameFile *g; u32 pos; } File;
static File files[32];

static int in_use(int h) { return h < 32 && (files[h].f || files[h].g); }

// The game writes to C:\DIGIT. Only the last part of any path is used, so
// nothing outside the save and data folders can be touched.
static void dos_name(u32 base, u16 off, char *out, size_t n) {
    size_t k = 0;
    for (u8 c; (c = r8(base, off)); off++) {
        if (c == '\\' || c == '/' || c == ':') k = 0;
        else if (k + 1 < n) out[k++] = toupper(c);
    }
    out[k] = 0;
    if (!strcmp(out, "..")) out[0] = 0;
}

static void dos_error(int code) { R.ax = code; cf = 1; }

static void dos_open(int create) {
    char name[64], path[1024];
    dos_name(S_ds.base, R.dx, name, sizeof name);
    if (!name[0]) { dos_error(2); return; }
    int h = 5;
    while (in_use(h)) h++;
    if (h == 32) { dos_error(4); return; }
    if (create) {
        if (!find_file(opt.save_dir, name, path, sizeof path)) snprintf(path, sizeof path, "%s/%s", opt.save_dir, name);
        files[h].f = fopen(path, "wb+");
    } else if (find_file(opt.save_dir, name, path, sizeof path)) {
        files[h].f = fopen(path, (R.al & 3) ? "rb+" : "rb");
    } else {
        files[h].g = data_open(name);
        files[h].pos = 0;
    }
    if (!in_use(h)) { dos_error(2); return; }
    R.ax = h;
    cf = 0;
}

static void int21(void) {
    FILE *f = R.bx < 32 ? files[R.bx].f : NULL;
    const GameFile *g = R.bx < 32 ? files[R.bx].g : NULL;
    cf = 0;
    switch (R.ah) {
    case 0x09: for (u16 o = R.dx; r8(S_ds.base, o) != '$'; o++) fputc(r8(S_ds.base, o), stderr); break;
    case 0x0E: R.al = 26; break;
    case 0x19: R.al = 2; break;
    case 0x1A: break;
    case 0x25: vec[R.al].sel = S_ds.sel; vec[R.al].off = R.dx; break;
    case 0x2A: case 0x2C: {
        time_t t = plat_date();
        struct tm *m = localtime(&t);
        if (R.ah == 0x2A) { R.cx = m->tm_year + 1900; R.dh = m->tm_mon + 1; R.dl = m->tm_mday; R.al = m->tm_wday; }
        else { R.ch = m->tm_hour; R.cl = m->tm_min; R.dh = m->tm_sec; R.dl = 0; }
        break;
    }
    case 0x30: R.ax = 0x0006; break;
    case 0x35: R.bx = vec[R.al].off; setseg(&S_es, vec[R.al].sel); break;
    case 0x39: case 0x3A: case 0x3B: break;
    case 0x3C: dos_open(1); break;
    case 0x3D: dos_open(0); break;
    case 0x3E: if (f) fclose(f); if (f || g) files[R.bx] = (File){0}; break;
    case 0x3F: {
        if (g) {
            u32 *p = &files[R.bx].pos, n = *p < g->size ? g->size - *p : 0;
            if (n > R.cx) n = R.cx;
            for (u32 i = 0; i < n; i++) w8(S_ds.base, R.dx + i, g->data[*p + i]);
            *p += n;
            R.ax = n;
            break;
        }
        if (!f) { if (R.bx < 5) R.ax = 0; else dos_error(6); break; }
        u16 n = 0;
        for (int c; n < R.cx && (c = fgetc(f)) != EOF; n++) w8(S_ds.base, R.dx + n, c);
        R.ax = n;
        break;
    }
    case 0x40:
        if (R.bx < 5) { for (u16 i = 0; i < R.cx; i++) fputc(r8(S_ds.base, R.dx + i), stderr); R.ax = R.cx; break; }
        if (!f) { dos_error(6); break; }
        fseek(f, 0, SEEK_CUR);
        for (u16 i = 0; i < R.cx; i++) fputc(r8(S_ds.base, R.dx + i), f);
        fflush(f);
        R.ax = R.cx;
        break;
    case 0x42: {
        if (g) {
            u32 p = (R.al == 0 ? 0 : R.al == 1 ? files[R.bx].pos : g->size) + ((u32)R.cx << 16 | R.dx);
            files[R.bx].pos = p;
            R.ax = p;
            R.dx = p >> 16;
            break;
        }
        if (!f) { dos_error(6); break; }
        fseek(f, (s32)((u32)R.cx << 16 | R.dx), R.al == 0 ? SEEK_SET : R.al == 1 ? SEEK_CUR : SEEK_END);
        u32 p = ftell(f);
        R.ax = p;
        R.dx = p >> 16;
        break;
    }
    case 0x44: R.dx = R.bx < 5 ? 0x80 : 0; break;
    case 0x47: w8(S_ds.base, R.si, 'D'); for (int i = 0; i < 6; i++) w8(S_ds.base, R.si + i, "DIGIT"[i]); break;
    case 0x4C: host_quit(R.al); longjmp(quit_jmp, 1);
    case 0x4E: {                       // find first; the game only asks if a file exists
        char name[64], path[1024];
        dos_name(S_ds.base, R.dx, name, sizeof name);
        if (!find_file(opt.save_dir, name, path, sizeof path) && !find_file(data_dir(), name, path, sizeof path)) dos_error(18);
        break;
    }
    case 0x4F: dos_error(18); break;
    default: fatal("DOS function %02x is not implemented", R.ah);
    }
}

// ---- Interrupts and imports ------------------------------------------------

// Int 81h was the sound driver. It arrives through DPMI as a block of
// real-mode registers at ES:DI.
static void driver_call(void) {
    static u16 polled[8];
    u32 b = S_es.base;
    u16 o = R.di;
    Regs save = R;
    R.si = r16(b, o + 4); R.bx = r16(b, o + 16); R.dx = r16(b, o + 20); R.cx = r16(b, o + 24); R.ax = r16(b, o + 28);
    int c = R.bx & 7;
    if (R.si == 0) {
        counters_at[c] = (u16)ticks() - R.ax;
        polled[c] = 0xFFFF;
    } else if (R.si == 1) {
        u16 v = (u16)ticks() - counters_at[c];
        if (v == polled[c]) { host_idle(); v = (u16)ticks() - counters_at[c]; }
        polled[c] = v;
        R.ax = v;
    } else {
        audio_call();
    }
    w16(b, o + 28, R.ax);
    R = save;
    cf = 0;
}

void host_int(int n) {
    switch (n) {
    case 0x10:
        if (R.ah == 0 && (R.al & 0x7F) == 0x13) set_mode13();
        else if (R.ah == 0x0F) { R.ax = 0x5003; R.bh = 0; }
        else if (R.ah == 0x03) R.dx = 0;
        else if (R.ax == 0x1130) R.dl = 24;
        else if (R.ax == 0x1A00) { R.al = 0x1A; R.bx = 8; }
        break;
    case 0x16: if (R.ah == 1) zr = 0; else R.ax = 0; break;
    case 0x21: int21(); break;
    case 0x2F: break;
    case 0x31:
        cf = 0;
        switch (R.ax) {
        case 0x0200: case 0x0202: case 0x0204: R.cx = vec[R.bl].sel; R.dx = vec[R.bl].off; break;
        case 0x0205: vec[R.bl].sel = R.cx; vec[R.bl].off = R.dx; break;
        case 0x0201: case 0x0203: break;
        case 0x0300: if (R.bl == 0x81) driver_call(); else fatal("Real-mode interrupt %02x", R.bl); break;
        case 0x0303: R.cx = R.dx = 0; break;
        case 0x0400: R.ax = 0x005A; R.bx = 5; R.cl = 4; R.dx = 0x0870; break;
        default: fatal("DPMI function %04x is not implemented", R.ax);
        }
        break;
    default: fatal("Interrupt %02x is not implemented", n);
    }
}

void host_import(int module, int ord) {
    if (module == 1 && ord == 91) return;                 // InitTask
    if (module == 2 && ord == 5) {                        // allocate a block
        u16 po = pop16(), ps = pop16();
        pop16(); pop16(); pop16();
        u32 size = pop16();
        size |= (u32)pop16() << 16;
        u16 sel = alloc(size);
        w16(sel_base[ps >> 3], po, sel);
        R.ax = sel ? 0 : 8;
        return;
    }
    if (module == 2 && ord == 6) { release(pop16()); R.ax = 0; return; }
    if (module == 2 && ord == 21) { pop16(); pop16(); u32 n = MEM_SIZE - heap_top; R.ax = n; R.dx = n >> 16; return; }
    fatal("Import %d.%d is not implemented", module, ord);
}

// The game only writes text to report a problem before it exits.
static void show_text(void) {
    for (int y = 0; y < 25; y++) {
        char line[81];
        int n = 0;
        for (int x = 0; x < 80; x++) {
            u8 c = mem[0xB8000 + y * 160 + x * 2];
            line[x] = c < 32 || c > 126 ? ' ' : c;
            if (line[x] != ' ') n = x + 1;
        }
        line[n] = 0;
        if (n) fprintf(stderr, "%s\n", line);
    }
}

// ---- Start-up --------------------------------------------------------------

void host_run(const Options *o) {
    opt = *o;
    mkdir(opt.save_dir, 0755);
    u32 base = 0x100000;
    for (int i = 0; i < game_seg_count; i++, base += 0x10000) {
        const GameSeg *s = &game_segs[i];
        memcpy(mem + base, s->data, s->used);
        define(s->sel, base, s->size);
        define(s->sel + 8, base, s->size);                // writable alias
    }
    define(0x207, 0x400, 0x300);
    define(0x20F, VGA_BASE, 0x10000);
    define(0x217, 0xB0000, 0x8000);
    define(0x21F, 0xB8000, 0x8000);
    define(0x227, 0x1000, 0x100);                         // program segment prefix
    define(0x22F, 0x2000, 0x100);                         // environment
    memcpy(mem + 0x2000, "\0\0\1\0C:\\DIGIT\\MAIN.EXE", 22);
    mem[0x102C] = 0x2F; mem[0x102D] = 0x02;
    memcpy(mem + 0x1080, "\5 *<:)\r", 7);                 // what DIGIT.EXE passed to MAIN.EXE

    mem[0x449] = 3;                                       // BIOS: 80-column colour text
    mem[0x44A] = 80;
    mem[0x463] = 0xD4;
    mem[0x464] = 0x03;
    mem[0x484] = 24;

    audio_init();
    plat_ready();
    setseg(&S_cs, game_entry[0]);
    setseg(&S_ss, game_entry[2]);
    setseg(&S_ds, game_entry[4]);
    setseg(&S_es, 0x227);
    R.sp = game_entry[3];
    fuel = FUEL;
    if (!setjmp(quit_jmp)) {
        dispatch(game_entry[0], game_entry[1]);
    }
    show_text();
    for (int i = 0; i < 32; i++) if (files[i].f) fclose(files[i].f);
}
