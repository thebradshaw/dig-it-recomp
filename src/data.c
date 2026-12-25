// Reads the player's own copies of the game's files.
#include "host.h"
#include <ctype.h>
#include <stdlib.h>
#ifndef _WIN32
#include <dirent.h>
#endif

int find_file(const char *dir, const char *name, char *out, size_t n) {
    snprintf(out, n, "%s/%s", dir, name);
    FILE *f = fopen(out, "rb");
    if (f) { fclose(f); return 1; }
#ifndef _WIN32                          // DOS file names ignore case
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    int ok = 0;
    while (!ok && (e = readdir(d))) {
        const char *a = e->d_name, *b = name;
        while (*a && toupper((u8)*a) == toupper((u8)*b)) a++, b++;
        if (!*a && !*b) { snprintf(out, n, "%s/%s", dir, e->d_name); ok = 1; }
    }
    closedir(d);
    return ok;
#else
    return 0;
#endif
}

static u32 hash(const GameFile *f) {      // FNV-1a
    u32 h = 2166136261u;
    for (u32 i = 0; i < f->size; i++) h = (h ^ f->data[i]) * 16777619u;
    return h;
}

// Some copies of DIGIT2.XRS in circulation have one byte too many inside
// LVL283F.MPF and lost one inside LVL515F.MPF, which breaks the eleven levels
// stored between them. The lost byte's value is a guess; it affects one pixel.
static void repair_digit2(GameFile *f) {
    enum { EXTRA = 3275036, LOST = 4952063, FULL = 4961557, DAMAGED = 0xBCD706F2 };
    if (f->size != FULL || hash(f) != DAMAGED) return;
    memmove(f->data + EXTRA, f->data + EXTRA + 1, LOST - EXTRA);
    f->data[LOST] = 0x33;
}

static struct { char name[16]; GameFile file; } cache[16];
static int cached;
static char dir[1024];

const char *const game_files[GAME_FILES] = {"DIGIT0.XRS", "DIGIT1.XRS", "DIGIT2.XRS", "DIGIT3.XRS", "DIGIT4.XRS", "DIGITX.XRS", "MAIN.EXE"};

int has_game(const char *where) {
    char p[1100];
    for (int i = 0; i < GAME_FILES; i++) if (!find_file(where, game_files[i], p, sizeof p)) return 0;
    return 1;
}

// Is this the MAIN.EXE that the addresses in patches.c belong to?
int known_program(const u8 *data, u32 size) {
    return size == 135936 && hash(&(GameFile){(u8 *)data, size}) == 0xA7CA03AC;
}

void data_set_dir(const char *where) {      // before the game runs
    while (cached) free(cache[--cached].file.data);
    snprintf(dir, sizeof dir, "%s", where);
}
const char *data_dir(void) { return dir; }

const GameFile *data_open(const char *name) {
    char path[1024];
    for (int i = 0; i < cached; i++)
        if (!strcmp(cache[i].name, name)) return &cache[i].file;
    if (cached == 16 || strlen(name) > 15 || !find_file(dir, name, path, sizeof path)) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    GameFile g = {0};
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    if (n > 0) g.data = malloc(n);
    if (!g.data || fread(g.data, 1, n, f) != (size_t)n) { fclose(f); free(g.data); return NULL; }
    fclose(f);
    g.size = n;
    if (!strcmp(name, "DIGIT2.XRS")) repair_digit2(&g);
    strcpy(cache[cached].name, name);
    cache[cached].file = g;
    return &cache[cached++].file;
}

static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }

u8 *xrs_load(const char *archive, const char *name, u32 *size) {
    const GameFile *g = data_open(archive);
    if (!g || g->size < 2) return NULL;
    u32 count = g->data[0] | g->data[1] << 8, base = 2 + count * 32, len = strlen(name);
    if (base > g->size) return NULL;
    for (u32 i = 0; i < count; i++) {
        const u8 *e = g->data + 2 + i * 32;
        if (e[0] != len || memcmp(e + 1, name, len)) continue;
        u32 off = le32(e + 13), n = le32(e + 17);
        if (off > g->size - base || n > g->size - base - off) return NULL;
        u8 *copy = malloc(n + 1);
        if (copy) { memcpy(copy, g->data + base + off, n); *size = n; }
        return copy;
    }
    return NULL;
}

enum { PICTURE = 320 * 200 };

// One 320x200 picture of an .MPF or .SPF file, drawn over what is in `pic`. The
// packing is the original's: see seg4:29FE. Returns where the next one starts.
static const u8 *unpack(const u8 *s, const u8 *end, u8 *pic) {
    int at = 0;
    while (at < PICTURE && end - s >= 34) {
        int op = *s >> 5, n = *s & 31, big = n << 8 | s[1], from, count;
        switch (op) {
        case 0: if (at + n + 1 > PICTURE) return NULL; memcpy(pic + at, s + 1, n + 1); at += n + 1; s += n + 2; break;
        case 1: at += big + 1; s += 2; break;
        case 2: at += n + 1; s += 1; break;
        case 3: if (at + 2 * big > PICTURE) return NULL; for (int i = 0; i < 2 * big; i++) pic[at++] = s[2 + (i & 1)]; s += 4; break;
        case 4: if (at + big + 1 > PICTURE) return NULL; memset(pic + at, s[2], big + 1); at += big + 1; s += 3; break;
        case 5: if (at + n + 1 > PICTURE) return NULL; memset(pic + at, s[1], n + 1); at += n + 1; s += 2; break;
        default:
            from = op == 6 ? at - big - 1 : s[1] | s[2] << 8;
            count = op == 6 ? s[2] + 1 : n + 1;
            s += 3;
            if (from < 0 || from + count > PICTURE || at + count > PICTURE) return NULL;
            for (; count >= 4; count -= 4, at += 4, from += 4) { u8 four[4]; memcpy(four, pic + from, 4); memcpy(pic + at, four, 4); }
            while (count--) pic[at++] = pic[from++];
        }
    }
    return at == PICTURE ? s : NULL;
}

// Reads the first `count` pictures of a file in DIGIT0.XRS, one after the other,
// each drawn over the one before. `pal` gets the file's colours.
u8 *pictures_load(const char *name, int count, u8 *pal) {
    u32 size;
    u8 *file = xrs_load("DIGIT0.XRS", name, &size), *all = calloc(count, PICTURE);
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
        if (i) memcpy(all + i * PICTURE, all + (i - 1) * PICTURE, PICTURE);
        if (next > file + size || !unpack(s + 2, next + 34, all + i * PICTURE)) goto bad;
        s = next;
    }
    free(file);
    return all;
bad:
    free(file);
    free(all);
    return NULL;
}
