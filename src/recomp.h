// Translates the original program, on the player's computer, from the player's
// own copy of MAIN.EXE. See docs/ARCHITECTURE.md.
#pragma once
#include "x86.h"

typedef struct { int seg, off; const char *code; } Patch;
extern const Patch patches[];               // patches.c
extern const int patch_count;
extern const u16 extra_entries[][2];
extern const int extra_entry_count;

// recomp.c: turns MAIN.EXE into C. Returns the text (free it), or NULL.
// Also fills in game_segs and game_entry.
char *recomp_translate(const u8 *exe, u32 size, char *error, int error_size);

// compile.c: translates the player's MAIN.EXE and compiles it in memory. Returns
// 1 if the game can run, or 0 and a sentence for the player.
int recomp_build(char *error, int error_size);
