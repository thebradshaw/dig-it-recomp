# How it works

## Translation
This happens on the player's computer each time the game starts, and takes about half a second. Nothing translated is stored or shipped.

`src/recomp.c` follows every call and jump in the player's MAIN.EXE from its entry point and writes one C function per call target, named `f_<segment>_<offset>`. MAIN.EXE is a 16-bit protected-mode program with five code segments. `src/patches.c` lists the few things that can't be found by following calls: functions reached through stored pointers. The one jump table is in `recomp.c`.

`src/compile.c` hands the C to TinyCC (`third_party/tinycc`), which compiles it in memory. The text of `src/patch.h` and `src/x86.h` goes in front of it; `tools/embed.py` puts both into the program. The new code reaches the host only through the pointers listed in `patch.h`.

The addresses belong to one version of MAIN.EXE, so `known_program` in `src/data.c` checks it first.

Registers (`R`), segment registers (`S_xx`), flags and the stack behave as on a real 386. Memory is one 16 MB array; a selector is an index into `sel_base`.

A call pushes a real return address. A return pops it into `R_cs:R_ip` and returns from the C function. If the address isn't the caller's, the original was using `ret` as a jump, and `redirect` follows it.

## Changing the game
`patches` in `src/patches.c` puts a line of C in front of one instruction. It can read the registers, jump to another instruction of the same function, and call what `src/patch.h` lists; a new function of the host has to be added there. Translation fails if a patch is never reached, so a wrong address can't go unnoticed.

`src/play.c` holds the changes to how the game plays: the jump, ropes, autofire, keys held from one screen to the next, autosave and the Setup menu. Each one follows a setting in `cfg`, which patches see as `opt_...` (`src/settings.c`).

## Gameplay picture
The original draws a 320x200 picture about 23 times a second. Patches note down what goes into each picture, and `src/scene.c` draws the same things again: wider, and at any moment between two of the game's frames.

- `scene_begin` and `scene_end` enclose one frame. The game waits after drawing, so the newest frame is on the screen before the original would show it, and smooth motion adds no delay.
- Moving things are matched with the previous frame by the place in the code that drew them.
- Logos, story scenes and bonus games are shown as the original drew them.
- Worlds 1 and 3 use the VGA card's planes ([7A54] = 1). Worlds 2 and 4 use plain memory ([7A54] = 0), sway each line, and have darker shadows. **Test both kinds.** The map before a level chooses the kind, so set the world ([129E]) before the map opens.
- `digit-headless` can compare this picture with the original's, pixel by pixel (`compare`). Known differences: the original cuts sprites one line early at the bottom, leaves a few pixels at the left edge when a line sways, and halves a shadow in worlds 2 and 4 when it touches an edge.

In the window, the game runs in its own thread. The main thread handles input and draws at the display's rate.

The menu and the world maps are recorded and drawn the same way (`scene_begin(MENU)` and `scene_begin(MAP)`). The menu's level is only 640 wide with two boards in it, so for the wide view `src/cave.c` moves the boards apart and builds more cave between and beside them. It lays rocks and stalactites from the uncovered parts of the cave next to each other, cuts each along the line where it differs least from its neighbour, and lets the path run on in front. It works out only where each pixel comes from, once, when the menu opens; the animals follow the new path (`floor_under` in `src/scene.c`).

The company logo and the title are in `src/title.c`. Their walls are lit in the middle and dark at the edges. For the wide view it stretches that light over the whole width and paints more wall: paw prints at the pattern's own distance, or rock put together from pieces of the picture's rock. The title is a movie. Its creatures move evenly and their poses repeat, so `creatures` lists where each one is, `title_open` cuts the poses out of the movie, and `title_draw` places them at any time and any width. In the wide view the movie's counter starts earlier and ends later, so that the first and the last of them can cross the sides too. In 4:3 at the original frame rate the result is the movie, pixel by pixel, except for the last sliver of a few creatures that the movie leaves out as they walk off.

Other pictures (story, bonus games) are 4:3. `fill_sides` in `src/host.c` continues them outwards from their own edges. Fades are interpolated between the game's palette steps, but not when one picture replaces another. The original timed them with a counting loop; `host_wait` takes its place.

## Launcher

`src/launcher.c` runs in the program's window before the game does. `src/ui.c` draws its text and shapes, `src/backdrop.c` reads the maps from the player's files, and `src/zip.c` unpacks a ZIP with those files. The logo is this project's own drawing, `res/logo.svg`; `res/logo.png` is that at 1428 pixels wide. After the game ends the program starts itself again, because the game's memory can't be reset.

## Host
`src/host.c` stands in for DOS, the DPMI extender, the BIOS and the VGA card.

- Time: the game counts ticks of a 140 Hz timer owned by the sound driver. When it asks for the time again and nothing has changed, it is waiting, so `host_idle` shows the picture and sleeps until the next tick.
- Keyboard: key events are given to the game's own interrupt handler at safe points.
- Files: the player's files are only read. The game writes `DIGIT.CFG` (settings and saved games) to the save folder. Folder names in DOS paths are ignored.
- `src/data.c` repairs a known damaged copy of DIGIT2.XRS in memory.

## Sound
The original driver was in DIGIT.EXE and was called through interrupt 81h. `src/audio.c` implements the same functions, numbered by SI.

| SI | Function |
|---|---|
| 0, 1 | set, read tick counter BX |
| 10 | play effect BX at volume AX |
| 11 | choose devices |
| 12, 13, 14 | driver, effects, music available |
| 15 | volumes: BX music, AX effects, 0 to 10 |
| 16 | is music playing |
| 17 | play the loaded song |
| 18, 19, 1A | fade out, wait for the end, stop |
| 1B | load a song by name |
| 1C, 1D, 1E | load a song to a slot, choose a slot, play a slot |

With `clean_audio`, effects are resampled once at the start with a windowed sinc, faded at both ends and gated. Loud peaks are rounded instead of cut, and music is the same on both sides.
