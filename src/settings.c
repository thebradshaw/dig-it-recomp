// The player's settings, kept as "name=value" lines in settings.ini in the save folder.
#include "enhance.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

// SDL scancodes: the original's keys, which the player can change.
#define KEYS {{80}, {79}, {82}, {81}, {224, 228}, {226, 230}, {44}, {40}, {41}, {67}}
// South = jump, west or right trigger = shoot, east or north = dig
#define BUTTONS {{13, -1}, {14, -1}, {11, -1}, {12, -1}, {0, -1}, {2, 101}, {1, 3}, {6, -1}, {4, -1}, {8, -1}}
static const int first_keys[A_COUNT][2] = KEYS, first_pad[A_COUNT][2] = BUTTONS;
Settings cfg = {.wide = 1, .clean_audio = 1, .jump = 1, .ropes = 1, .autosave = 1, .autofire = 1, .key = KEYS, .pad = BUTTONS};

static const struct { const char *name; size_t at; } numbers[] = {
    {"widescreen", offsetof(Settings, wide)}, {"fps", offsetof(Settings, fps)}, {"crt", offsetof(Settings, crt)},
    {"fullscreen", offsetof(Settings, fullscreen)}, {"dkc_jump", offsetof(Settings, jump)},
    {"skip_cutscenes", offsetof(Settings, skip_cutscenes)}, {"autosave", offsetof(Settings, autosave)},
    {"clean_audio", offsetof(Settings, clean_audio)}, {"autofire", offsetof(Settings, autofire)}, {"dkc_ropes", offsetof(Settings, ropes)},
};
#define NUMBERS (int)(sizeof numbers / sizeof *numbers)
static const char *const actions[A_COUNT] = {"left", "right", "up", "down", "jump", "shoot", "dig", "start", "back", "pause"};
static char path[1100];

void settings_reset_controls(void) {
    memcpy(cfg.key, first_keys, sizeof cfg.key);
    memcpy(cfg.pad, first_pad, sizeof cfg.pad);
}

int settings_set(const char *line) {
    if (!strncmp(line, "game_dir=", 9)) {
        snprintf(cfg.game_dir, sizeof cfg.game_dir, "%s", line + 9);
        cfg.game_dir[strcspn(cfg.game_dir, "\r\n")] = 0;
        return 1;
    }
    char name[32], value[64];
    if (sscanf(line, " %31[a-z_] = %63[-0-9 ,]", name, value) != 2) return 0;
    char *end;
    int a = strtol(value, &end, 10);
    int b = strtol(end + strspn(end, " ,"), NULL, 10), two = strchr(value, ',') != NULL;
    for (int i = 0; i < NUMBERS; i++)
        if (!strcmp(name, numbers[i].name)) { *(int *)((char *)&cfg + numbers[i].at) = a; return 1; }
    for (int i = 0; i < A_COUNT; i++) {
        if (strncmp(name, "key_", 4) == 0 && !strcmp(name + 4, actions[i])) {
            cfg.key[i][0] = a;
            cfg.key[i][1] = two ? b : 0;
            return 1;
        }
        if (strncmp(name, "pad_", 4) == 0 && !strcmp(name + 4, actions[i])) {
            cfg.pad[i][0] = a;
            cfg.pad[i][1] = two ? b : -1;
            return 1;
        }
    }
    return 0;
}

void settings_load(const char *dir) {
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[1200];
    int version = 1;
    while (fgets(line, sizeof line, f)) if (sscanf(line, "version=%d", &version) != 1) settings_set(line);
    fclose(f);
    if (version < 2) cfg.wide = cfg.clean_audio = cfg.jump = cfg.ropes = cfg.autosave = cfg.autofire = 1;    // these became the defaults
}

void settings_save(void) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "version=2\n");
    if (cfg.game_dir[0]) fprintf(f, "game_dir=%s\n", cfg.game_dir);
    for (int i = 0; i < NUMBERS; i++) fprintf(f, "%s=%d\n", numbers[i].name, *(int *)((char *)&cfg + numbers[i].at));
    for (int i = 0; i < A_COUNT; i++) fprintf(f, "key_%s=%d,%d\n", actions[i], cfg.key[i][0], cfg.key[i][1]);
    for (int i = 0; i < A_COUNT; i++) fprintf(f, "pad_%s=%d,%d\n", actions[i], cfg.pad[i][0], cfg.pad[i][1]);
    fclose(f);
}
