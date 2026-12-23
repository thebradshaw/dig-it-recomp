# Dig It! Recomp

Runs the 1996 DOS game *Dig It!* (Pixel Painters) natively on Windows and Linux.

The original program is translated from machine code to C, so the gameplay is the original's. The DOS, VGA, keyboard and Sound Blaster parts are new.

This repository holds no game files and no code translated from the game. You need your own copy.

## Build

You need CMake, a C compiler (GCC, Clang or MinGW), Python 3 and `pip install capstone`. SDL3 is downloaded if it isn't installed.

    cmake -B build -DMAIN_EXE=/path/to/MAIN.EXE
    cmake --build build

For Windows, from Linux with MinGW installed, add `-DCMAKE_TOOLCHAIN_FILE=cmake-mingw.cmake`.

## Play

Put `DIGIT0.XRS` to `DIGIT4.XRS` and `DIGITX.XRS` in a folder named `game` next to the program, or pass the folder:

    build/digit /path/to/game

| Key | Gamepad | Action |
|---|---|---|
| Arrows | D-pad or left stick | Move |
| Ctrl | A | Jump |
| Alt | X or right trigger | Shoot |
| Space | B or Y | Dig |
| Enter | Start | Choose |
| Esc | Back | Back or quit |
| F11 or Alt+Enter | | Full screen |

These switch an option on or off while you play:

| Key | Option |
|---|---|
| F2 | Cleaner sound: less hiss, no clicks |
| F3 | Skip cutscenes. The menu's Intro still plays it |
| F4 | Autosave after each finished level |
| F5 | Wide view (16:9) or the original 4:3 |
| F6 | Motion: as smooth as the display, 60 FPS, or the original's 23 |
| F7 | CRT look |
| F8 | Donkey Kong Country-style jump: let go early for a short hop, and jump just after leaving a ledge |

Options, keys and gamepad buttons are kept in `settings.ini` in the save folder. Keys are SDL scancodes and buttons are SDL gamepad buttons (100 and 101 are the triggers).

## Tests

`digit-headless DATA_DIR SAVE_DIR < script` plays without a window on a simulated clock. The script format is at the top of `src/platform_headless.c`.

## Third-party code

- `third_party/nuked`: Nuked OPL3 by Nuke.YKT, LGPL 2.1 or later
- `src/music.c`: based on AdPlug's LOUDNESS player by Simon Peter, LGPL 2.1 or later
