// What this port adds to the original game: player settings, and the native
// drawing of gameplay (scene.c). Called from patches listed in tools/config.py.
#pragma once
#include "x86.h"

enum { A_LEFT, A_RIGHT, A_UP, A_DOWN, A_JUMP, A_SHOOT, A_DIG, A_START, A_BACK, A_PAUSE, A_COUNT };

typedef struct {
    int wide;              // 16:9 instead of 4:3
    int fps;               // 0 = as fast as the display, 23 = like the original, or a limit such as 60
    int crt;               // look of an old monitor
    int fullscreen;
    int jump;              // 1 = Donkey Kong Country-style jump
    int ropes;             // 1 = Donkey Kong Country-style: Up takes hold, Jump lets go
    int autofire;          // keep shooting while the button is held
    int skip_cutscenes;
    int autosave;
    char game_dir[1024];   // the player's game files, empty = the folder next to the program
    int clean_audio;       // smooth out the hiss and clicks of the 8-bit sounds
    int key[A_COUNT][2];   // SDL scancodes, 0 = none
    int pad[A_COUNT][2];   // SDL gamepad buttons, 100 = left trigger, 101 = right trigger, -1 = none
} Settings;
extern Settings cfg;
void settings_reset_controls(void);
void settings_load(const char *dir);
void settings_save(void);
int settings_set(const char *line);      // "name=value"; 0 if there is no such setting

#define NORMAL_W 320
#define WIDE_W 427         // 200 lines of 1.2:1 pixels at 16:9
#define VIEW_H 200

enum { SPRITE, SPRITE_FLIPPED, SHADOW, PIXEL, DUST, PLATFORM, GLYPH, BLIT };
enum { PLAY, MENU, MAP };      // what kind of scene
void scene_begin(int kind);
void scene_end(void);
void scene_flip(void);
void scene_leave(void);
void scene_hud(int on);
void scene_layers(int parallax);
void scene_front(int page);
void scene_blit(void);
void host_sides(int fold);               // how the next pictures' sides are filled, see fill_sides
void host_still(int page);
void host_wait(int ms);
void host_logo(void);
void host_title(void);
void host_title_frame(int n);
// cave.c
#define CAVE_SIDE ((WIDE_W - NORMAL_W) / 2)     // how far the wide menu goes on beyond the original's ends
#define CAVE_GAP (WIDE_W - NORMAL_W)            // how much further apart its two boards are
#define CAVE_WIDTH (2 * WIDE_W)                 // one screen for each board
void cave_open(void);
void cave_from(int at, int y, int *x, int *from_y);
void menu_pixel(int x, int y, u8 *near, u8 *mask);
// title.c
enum { EARLY = 100 };                    // a frame before any creature is in view
int logo_open(void);                     // these get ready; 0 if the pictures are missing
int title_open(void);
int title_first(void);
int title_last(void);
int title_inside(int frame);             // is this frame in the original movie?
void logo_draw(u8 *out);                 // WIDE_W x 200 colour numbers
void title_draw(u8 *out, int width, double time);
void scene_sprite(int kind);
void scene_seen(void);
void scene_platform(void);
void scene_pixel(void);
void scene_dust(int color);
void scene_glyph(void);
// play.c
int jump_start(void);
int jump_pose(int pose);
int jump_landed(void);
int jump_skidding(void);
int jump_released(void);
void jump_off_ledge(void);
int jump_late(void);
void keys_read(void);
void keys_taken(void);
int rope_grab(void);
int rope_jump(void);
int fire_again(void);
void fired(void);
int autosave_now(void);
int game_started(void);
void setup_picture(void);

int scene_ready(void);                              // 1 = a recorded frame is showing, 2 = and the game has not yet flipped to it
void scene_draw(u8 *out, int width, double now);    // width x 200 colour numbers
