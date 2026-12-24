// Optional changes to how the game plays: the jump, saving
// automatically, and the Setup menu without its Controller line.
#include "enhance.h"

#define DS sel_base[game_entry[4] >> 3]
static u16 get(u16 at) { return r16(DS, at); }

enum { STATE = 0x150A, RISE_STEP = 0x1582, JUMP_USED = 0x1580, JUMP_KEY = 0x7900,
       FACING = 0x152E, SPEED = 0x1584, FRAME = 0x7A5E, UP_KEY = 0x78FB,
        LEFT_KEY = 0x78FD, RIGHT_KEY = 0x78FE, POSE = 0x153A };
enum { STAND = 0, RISE = 3 };

static int held(u16 key) { return get(key) & 0xFF; }

static int late;            // frames left in which a jump off a ledge still counts

static void leap(void) {
    int way = held(RIGHT_KEY) ? 1 : held(LEFT_KEY) ? -1 : 0;
    if (way) w16(DS, FACING, (u16)way);
    w16(DS, SPEED, (u16)(way * 6));
    w16(DS, RISE_STEP, 0);
    w16(DS, JUMP_USED, 0xFFFF);
    w16(DS, 0x1514, get(0x1512));       // the high jump, if the player has it
    w16(DS, STATE, RISE);
}

// The original crouches for four frames before it leaves the ground.
int jump_start(void) {
    if (cfg.jump) leap();
    return cfg.jump;
}

// The three pictures of that crouch show during the first frames of the rise.
int jump_pose(int pose) { return cfg.jump && get(RISE_STEP) <= 3 ? 19 + get(RISE_STEP) : pose; }

// It also stands still for three frames after a landing. Any key ends that.
int jump_landed(void) {
    if (!cfg.jump || get(POSE) != 30 || !(held(LEFT_KEY) || held(RIGHT_KEY) || held(JUMP_KEY))) return 0;
    w16(DS, STATE, STAND);
    return 1;
}

int jump_skidding(void) { return cfg.jump && held(JUMP_KEY) && !get(JUMP_USED); }

int jump_released(void) { return cfg.jump && !(get(JUMP_KEY) & 0xFF) && get(RISE_STEP) >= 2; }

void jump_off_ledge(void) { late = 4; }

int jump_late(void) {
    if (!late) return 0;
    late--;
    if (!cfg.jump || !(get(JUMP_KEY) & 0xFF) || get(JUMP_USED)) return 0;
    late = 0;
    return 1;
}

// In the original the player holds on to a rope only while Jump is held. Here Up
// takes hold, from the ground too, and a new press of Jump lets go: with a leap
// if Left or Right is held, else with a drop.
enum { ROPE_PAUSE = 8 };    // frames before a rope can be taken again, to get clear of the last one
static u16 left_rope;
static int jump_still_held; // since before the rope
static int up_still_held;   // since a drop, which would else end on the same rope

int rope_grab(void) {
    if (!held(UP_KEY)) up_still_held = 0;
    if (!held(UP_KEY) || up_still_held || (u16)(get(FRAME) - left_rope) < ROPE_PAUSE) return 0;
    jump_still_held = held(JUMP_KEY);
    return 1;
}

// 0 = stay, 1 = drop, 2 = leaping already
int rope_jump(void) {
    if (!held(JUMP_KEY)) jump_still_held = 0;
    if (!held(JUMP_KEY) || jump_still_held) return 0;
    left_rope = get(FRAME);
    w16(DS, JUMP_USED, 0xFFFF);
    if (!held(LEFT_KEY) && !held(RIGHT_KEY)) return up_still_held = 1;
    leap();
    return 2;
}

// The original shoots once for each press, or every third frame with the rapid
// fire that the player can find. Autofire is slower than that, so that it stays
// worth finding: about as fast as a quick thumb.
enum { AUTOFIRE_FRAMES = 5 };
static u16 last_shot;
void fired(void) { last_shot = get(FRAME); }
int fire_again(void) { return cfg.autofire && (u16)(get(FRAME) - last_shot) >= AUTOFIRE_FRAMES; }

// After a choice in a menu or on the map, the original waits until its key is
// let go, or the next screen would take it for another choice. Now the next
// screen opens at once, and menus don't see the key until it is pressed again.
// Levels do: the player can come in shooting.
enum { FIRST_KEY = 0x78FF, BUTTONS = 4, KEYS = 6, ANY_BUTTON = 0x7906 };    // four buttons, Enter, Esc
static int used;            // a bit for each key

void keys_read(void) {      // the game just read the keyboard
    int any = 0;
    for (int i = 0; i < KEYS; i++) {
        if (!held(FIRST_KEY + i)) used &= ~(1 << i);
        else if (!(used >> i & 1)) any |= i < BUTTONS;
        else if (i >= BUTTONS) w8(DS, FIRST_KEY + i, 0);
    }
    w8(DS, ANY_BUTTON, any ? 0xFF : 0);
}

void keys_taken(void) {
    for (int i = 0; i < KEYS; i++) if (held(FIRST_KEY + i)) used |= 1 << i;
    for (int i = BUTTONS; i < KEYS; i++) w8(DS, FIRST_KEY + i, 0);
    w8(DS, ANY_BUTTON, 0);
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
