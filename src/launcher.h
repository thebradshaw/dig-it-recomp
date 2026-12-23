// The launcher's own parts; see launcher.c.
#pragma once
#include "enhance.h"
#include "host.h"

int zip_import(const char *zip, const char *dir);       // zip.c: copies the game's files into dir

#ifdef SDL_h_
extern SDL_Gamepad *pad;                                // platform_sdl.c: the one in use, or NULL
int gamepad_event(const SDL_Event *e);                  // keeps track of it, 1 if the event was about that

// Runs the launcher in the program's window. Returns 1 to play, 0 to quit.
int launcher_run(SDL_Window *window, SDL_Renderer *renderer, const char *save_dir);

// ui.c: text and shapes, in units of a 1280x720 screen that is fitted into the window
typedef struct { float x, y, w, h; } Box;
typedef struct { u8 r, g, b, a; } Color;
enum { BODY, TITLE };                                   // typefaces
void ui_begin(SDL_Renderer *renderer);
void ui_forget(void);                                   // the graphics device lost its textures
void ui_point(float *x, float *y);                      // window coordinates to units
float ui_text_width(int face, float size, const char *text);
void ui_text(int face, float size, float x, float middle, float align, Color c, const char *text);  // align: 0 left, 0.5 centre, 1 right
float ui_paragraph(float size, float x, float y, float width, Color c, const char *text);           // returns its height
void ui_box(Box b, float radius, Color c);
void ui_ring(Box b, float radius, float thick, Color c);
void ui_triangle(float x, float y, float size, int way, Color c);                                   // way: 1 right, -1 left
Color ui_mix(Color a, Color b, float t);

// backdrop.c: the game's own scenery behind the launcher, from the player's files
void backdrop_load(SDL_Renderer *renderer);             // again after the game files changed
void backdrop_draw(SDL_Renderer *renderer, int w, int h, double now);
int backdrop_logo(SDL_Renderer *renderer, float x, float y, float width);   // pixels; 0 if there is none
#endif
