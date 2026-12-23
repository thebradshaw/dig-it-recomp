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


// Some copies of DIGIT2.XRS in circulation have one byte too many inside
// LVL283F.MPF and lost one inside LVL515F.MPF, which breaks the eleven levels
// stored between them. The lost byte's value is a guess; it affects one pixel.
static void repair_digit2(GameFile *f) {
    enum { EXTRA = 3275036, LOST = 4952063, FULL = 4961557, CHECK = 0xBCD706F2 };
    if (f->size != FULL) return;
    u32 h = 2166136261u;                    // FNV-1a of the damaged file
    for (u32 i = 0; i < f->size; i++) h = (h ^ f->data[i]) * 16777619u;
    if (h != CHECK) return;
    memmove(f->data + EXTRA, f->data + EXTRA + 1, LOST - EXTRA);
    f->data[LOST] = 0x33;
}

static struct { char name[16]; GameFile file; } cache[16];
static int cached;
static char dir[1024];

const char *const game_files[GAME_FILES] = {"DIGIT0.XRS", "DIGIT1.XRS", "DIGIT2.XRS", "DIGIT3.XRS", "DIGIT4.XRS", "DIGITX.XRS"};

int has_game(const char *where) {
    char p[1100];
    for (int i = 0; i < GAME_FILES; i++) if (!find_file(where, game_files[i], p, sizeof p)) return 0;
    return 1;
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
