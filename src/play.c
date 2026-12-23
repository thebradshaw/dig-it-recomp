// Optional changes to how the game plays: the jump, saving
// automatically, and the Setup menu without its Controller line.
#include "enhance.h"

#define DS sel_base[game_entry[4] >> 3]
static u16 get(u16 at) { return r16(DS, at); }

enum { STATE = 0x150A, RISE_STEP = 0x1582, JUMP_USED = 0x1580, JUMP_KEY = 0x7900 };

static int late;            // frames left in which a jump off a ledge still counts

int jump_released(void) { return cfg.jump && !(get(JUMP_KEY) & 0xFF) && get(RISE_STEP) >= 2; }

void jump_off_ledge(void) { late = 4; }

int jump_late(void) {
    if (!late) return 0;
    late--;
    if (!cfg.jump || !(get(JUMP_KEY) & 0xFF) || get(JUMP_USED)) return 0;
    late = 0;
    return 1;
}

// Copies the game in progress to its slot, as "Save game" does. The caller
// then has the game write its settings file. State 62h is a finished level;
// 12A4h is set when the game is over.
int autosave_now(void) {
    if (!cfg.autosave || get(STATE) != 0x62 || get(0x12A4)) return 0;
    u32 to = sel_base[get(0x11B4) >> 3];
    u16 off = get(0x11B2) + 0xE + get(0x1294) * 0x1AA;
    for (int i = 0; i < 0x1AA; i++) w8(to, off + i, r8(DS, 0x1296 + i));
    push16(0x37);               // the far call's return address: segment 3
    push16(0xDDBE);
    return 1;
}

// The Play menu calls a game under 1% done a new one. With autosave, show 1%
// as soon as one place on the map is done, so the save can be seen.
int game_started(void) {
    if (!cfg.autosave) return 0;
    for (int i = 0; i < 80; i++) if (r8(DS, 0x12B0 + i)) return 1;
    return 0;
}

// The Setup menu's words are part of its two pictures, just loaded here: page 5
// plain and page 6 lit up. Moves Exit up over Controller and covers its old
// place with blank stone.
void setup_picture(void) {
    for (int p = 5; p <= 6; p++) {
        u32 page = sel_base[get(0x7A60 + p * 2) >> 3];
        for (int y = 110; y < 148; y++)
            for (int x = 63; x < 121; x++)
                w8(page, y * 320 + x, y < 129 ? r8(page, (y + 19) * 320 + x) : r8(page, y * 320 + x + 80));
    }
}
