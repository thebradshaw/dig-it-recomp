// Facts about MAIN.EXE that the translator can't discover by itself, and this
// port's own changes to the game.
#include "recomp.h"

// Functions reached only through stored pointers.
const u16 extra_entries[][2] = {
    {1, 0x2C06}, {1, 0x2A3F},                               // exit procedures
    {1, 0x39CC}, {1, 0x303A}, {1, 0x306A}, {1, 0x308F}, {1, 0x30AF},    // text file drivers
    {2, 0x24D9},                                            // keyboard interrupt
    {5, 0x0385}, {5, 0x03BD}, {5, 0x046A}, {5, 0x049B},     // CRT text driver
    {2, 0x26C4}, {1, 0x0002}, {3, 0xE4BC},                  // unit exit procedures
};
const int extra_entry_count = sizeof extra_entries / sizeof *extra_entries;

// C code run just before the instruction at an address. It sees the game's
// registers and may jump to other instructions of the same function (goto Lxxxx).
// It can use what patch.h lists.
const Patch patches[] = {
    // Setup menu: the launcher sets the controller, so leave item 5 out.
    {1, 0x188D, "if(r16(S_ss.base,(u16)(R.bp-2))==5)goto L189e;"},
    {1, 0x192A, "goto L193c;"},
    {1, 0x0709, "setup_picture();"},
    {1, 0x0882, "if(R.ax==6)goto L0868;"},
    {1, 0x19B6, "if(r16(S_ss.base,(u16)(R.bp-4))==5)w16(S_ss.base,(u16)(R.bp-4),r16(S_ss.base,(u16)(R.bp-6))==6?4:6);"},

    // Note down everything a gameplay frame draws, for scene.c.
    {3, 0xAAF1, "scene_begin(PLAY);"},
    {3, 0xACCD, "scene_begin(PLAY);"},
    {3, 0xDEBE, "scene_begin(MENU);"},                          // the menu's two boards
    {3, 0xDF4C, "scene_end();"},
    {2, 0x0B87, "scene_begin(MAP);"},                           // the map of a world
    {2, 0x0E3D, "scene_end();"},
    // Full-screen pictures in the wide view.
    // The animated title. In the wide view it starts earlier and ends later than
    // the movie, so that its creatures can cross all of it.
    {1, 0x285B, "host_title();"},
    {1, 0x2877, "w16(S_ss.base,(u16)(R.bp-2),(u16)title_first());"},
    {1, 0x2896, "{int n=(s16)r16(S_ss.base,(u16)(R.bp-2));host_title_frame(n);if(!title_inside(n))goto L289b;}"},
    {1, 0x28BB, "if((s16)r16(S_ss.base,(u16)(R.bp-2))<title_last())goto L2879;goto L28c2;"},
    {2, 0x15EA, "host_still(0x15);"},                           // a story picture without its text
    {3, 0xAC92, "scene_end();"},                                // the frame is drawn, now the game waits
    {3, 0xAE3B, "scene_end();"},
    {3, 0x9EA0, "scene_end();"},                                // the last frame before the player dies
    {4, 0x097B, "scene_flip();"},                               // another page is shown
    {4, 0x0990, "if(!(R.bx&0xff))scene_flip();"},               // the same where the card has only one
    {4, 0x09B9, "if(!(R.bx&0xff))scene_flip();"},
    {3, 0xD999, "scene_leave();"},                              // the level is over
    {3, 0x79F3, "scene_hud(1);"},
    {3, 0x7B10, "scene_hud(0);"},
    {4, 0x0846, "scene_layers(0);"},
    {4, 0x085A, "scene_layers(1);"},
    {4, 0x0885, "scene_layers(2);"},
    {4, 0x086E, "scene_front(-1);"},
    {2, 0x0CEE, "scene_front(0x18);"},
    {4, 0x29DB, "scene_blit();"},
    {3, 0x1049, "scene_sprite(SPRITE);"},
    {3, 0x1099, "scene_seen();"},
    {3, 0x109B, "scene_sprite(SPRITE_FLIPPED);"},
    {3, 0x10EB, "scene_seen();"},
    {3, 0x10ED, "scene_sprite(SHADOW);"},
    {4, 0x2E8F, "scene_platform();"},
    {3, 0x55CB, "scene_pixel();"},
    {3, 0x2144, "scene_dust(0x82);"},
    {2, 0x03AD, "scene_dust(0x80);"},
    {4, 0x0EE4, "scene_glyph();"},
    // Donkey Kong Country-style jump: let go early for a short hop, and jump
    // just after running off a ledge. Held down, it is the original's jump.
    {3, 0x6AB3, "if(jump_released())goto L6ad7;"},
    {3, 0x68C9, "if(jump_start())goto L68ff;"},                 // no waiting before take-off
    {3, 0x6AD2, "R.ax=jump_pose(R.ax);"},                       // the crouch plays in the air instead
    {3, 0x7838, "if(jump_landed())goto L77a9;"},                // nor a pause after landing
    {3, 0x6E06, "if(jump_skidding()){push16(0x6ea4);f_3_68c8();goto L6ea4;}"},
    {3, 0x6FBB, "jump_off_ledge();"},
    {3, 0x6AFB, "if(jump_late()){push16(0x6c17);f_3_68c8();goto L6c17;}"},
    // Donkey Kong Country-style ropes: Up takes hold, a press of Jump lets go.
    {3, 0x6758, "if(opt_ropes){if(rope_grab())goto L675f;goto L67d0;}"},
    {3, 0x6C1A, "if(opt_ropes){int j=rope_jump();if(j==0)goto L6c3a;if(j==2)goto L6d03;goto L6c21;}"},
    {3, 0x6DB4, "if(opt_ropes&&rope_grab()){push16(0x6db4);f_3_674e();if(R.ax)goto L6e02;}"}, // standing
    {3, 0x6F29, "if(opt_ropes&&rope_grab()){push16(0x6f29);f_3_674e();if(R.ax)goto L6fbe;}"}, // running
    // Go on to the next screen without waiting for the key to be let go.
    {2, 0x26C1, "keys_read();"},
    {2, 0x1410, "keys_taken();"},
    {1, 0x23E6, "keys_taken();"},
    {2, 0x1274, "keys_taken();"},                               // the map opens: not into a level at once
    // Autofire: shoot again while the button is held.
    {3, 0x563A, "if(fire_again())goto L565b;"},
    {3, 0x56DA, "fired();"},
    // Cutscenes: the story before a new game (the menu's Intro still shows it),
    // the ones between worlds, and the company logo at the start.
    {1, 0x27C7, "if(opt_skip_cutscenes)goto L27ca;"},
    {3, 0xDAFF, "if(opt_skip_cutscenes){R.sp+=14;goto Ldb04;}"},
    {3, 0xDFA1, "if(opt_skip_cutscenes&&r16(S_ss.base,R.sp)==0x2819){R_ip=pop16();R_cs=pop16();R.sp+=8;return;}if(r16(S_ss.base,R.sp)==0x2819)host_logo();else host_sides(22);"},
    // Back to the map after a finished level.
    {2, 0x00AA, "if(!R.ax&&game_started())R.ax=1;"},
    {3, 0xDDBE, "if(autosave_now())f_2_00ce();"},

    {4, 0x03B3, "host_wait(10);goto L03ba;"},                   // one step of fading in
    {4, 0x03DB, "host_wait(10);goto L03e2;"},                   // and out

    // Collectables outside the original view are skipped; widen that to what 16:9 can show.
    {3, 0x17E0, "if(opt_wide){w16(S_ss.base,(u16)(R.bp-2),r16(S_ss.base,(u16)(R.bp-2))-107);w16(S_ss.base,(u16)(R.bp-6),R.ax+107);}"},
};
const int patch_count = sizeof patches / sizeof *patches;
