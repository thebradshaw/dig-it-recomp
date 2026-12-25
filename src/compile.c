// Builds the game in memory when the player starts it: recomp.c translates the
// player's MAIN.EXE to C, and TinyCC, which is part of this program, compiles
// that. Nothing translated is ever stored or shipped.
#include "recomp.h"
#include "enhance.h"
#include "host.h"
#include "libtcc.h"
#include <stdio.h>
#include <stdlib.h>

extern const unsigned char patch_h[], x86_h[];          // made by tools/embed.py
extern const unsigned patch_h_size, x86_h_size;

const GameFunc *game_funcs;
int game_func_count;

// Checks that patch.h and the host agree on every function.
#define X(type, name, args) static type (*const call_##name) args = name;
GAME_CALLS(X)
#undef X

#ifdef _WIN32
// TinyCC calls __chkstk for large stack frames. On Windows it lives in TinyCC's
// runtime library, which is not included, so it is built along with the game
// (from TinyCC's win32/lib/chkstk.S).
static const char stack_probe[] =
    "__asm__(\".globl __chkstk\\n__chkstk:\\n xchg (%rsp),%rbp\\n push %rbp\\n lea 8(%rsp),%rbp\\n push %rcx\\n mov %rbp,%rcx\\n"
    " movslq %eax,%rax\\nP0:\\n sub $4096,%rcx\\n test %rax,(%rcx)\\n sub $4096,%rax\\n cmp $4096,%rax\\n jge P0\\n"
    " sub %rax,%rcx\\n test %rax,(%rcx)\\n mov %rsp,%rax\\n mov %rcx,%rsp\\n mov (%rax),%rcx\\n jmp *8(%rax)\\n\");\n";
#endif

static void on_error(void *message, const char *s) { if (!*(char *)message) snprintf(message, 200, "%s", s); }

static int compile(const char *source, char *error, int error_size) {
    char message[200] = "";
    TCCState *s = tcc_new();                            // kept for as long as the game runs
    if (!s) { snprintf(error, error_size, "The compiler did not start."); return 0; }
    tcc_set_error_func(s, message, on_error);
    tcc_set_options(s, "-nostdlib -nostdinc -w");
    tcc_set_output_type(s, TCC_OUTPUT_MEMORY);
    tcc_add_symbol(s, "memcpy", memcpy);                // TinyCC may call these to copy and clear structures
    tcc_add_symbol(s, "memmove", memmove);
    tcc_add_symbol(s, "memset", memset);
    void (*link)(void *const *) = NULL;
    if (tcc_compile_string(s, source) >= 0
#ifdef _WIN32
        && tcc_compile_string(s, stack_probe) >= 0
#endif
        && tcc_relocate(s) >= 0) link = (void (*)(void *const *))tcc_get_symbol(s, "game_link");
    if (!link) { snprintf(error, error_size, "The game could not be built: %s.", message); tcc_delete(s); return 0; }
    void *const all[] = {
#define X(type, name, place) &place,
        GAME_DATA(X)
#undef X
#define X(type, name, args) (void *)call_##name,
        GAME_CALLS(X)
#undef X
    };
    link(all);
    game_funcs = tcc_get_symbol(s, "game_funcs");
    game_func_count = *(const int *)tcc_get_symbol(s, "game_func_count");
    return 1;
}

int recomp_build(char *error, int error_size) {
    const GameFile *exe = data_open("MAIN.EXE");
    if (!exe) { snprintf(error, error_size, "MAIN.EXE is missing from the game's files."); return 0; }
    if (!known_program(exe->data, exe->size)) { snprintf(error, error_size, "This MAIN.EXE is not the version of Dig It! that this program knows."); return 0; }
    char *game = recomp_translate(exe->data, exe->size, error, error_size);
    if (!game) return 0;
    u32 n = strlen(game), head = patch_h_size + x86_h_size;
    char *source = malloc(head + n + 3);
    int ok = 0;
    if (source) {
        memcpy(source, patch_h, patch_h_size);
        memcpy(source + patch_h_size, x86_h, x86_h_size);
        memcpy(source + head, game, n + 1);
        ok = compile(source, error, error_size);
    } else snprintf(error, error_size, "Out of memory.");
    free(source);
    free(game);
    return ok;
}
