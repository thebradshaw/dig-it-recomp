// What the translated game shares with this port. The host includes this file
// as usual; the text of it is also handed to the compiler that builds the game
// (compile.c), so it can only use the C language itself.
#pragma once

enum { SPRITE, SPRITE_FLIPPED, SHADOW, PIXEL, DUST, PLATFORM, GLYPH, BLIT };
enum { PLAY, MENU, MAP };      // what kind of scene

// The processor's state, the game's memory and the options, all owned by the host.
#define GAME_DATA(X) \
    X(Regs, R, R) X(Seg, S_es, S_es) X(Seg, S_cs, S_cs) X(Seg, S_ss, S_ss) X(Seg, S_ds, S_ds) X(Seg, S_fs, S_fs) X(Seg, S_gs, S_gs) \
    X(u16, R_ip, R_ip) X(u16, R_cs, R_cs) X(int, cf, cf) X(int, of, of) X(int, df, df) X(u32, zr, zr) X(s32, sg, sg) X(int, fuel, fuel) \
    X(u8, mem, mem[0]) X(u32, sel_base, sel_base[0]) \
    X(int, opt_wide, cfg.wide) X(int, opt_ropes, cfg.ropes) X(int, opt_skip_cutscenes, cfg.skip_cutscenes)

// Functions of the host: first what translated instructions use, then what patches.c uses.
#define GAME_CALLS(X) \
    X(void, setseg, (Seg *, u16)) X(int, sel_valid, (u16)) X(u8, vga_read, (u16)) X(void, vga_write, (u16, u8)) \
    X(u8, port_in8, (u16)) X(u16, port_in16, (u16)) X(void, port_out8, (u16, u8)) X(void, port_out16, (u16, u16)) \
    X(void, host_poll, (void)) X(void, host_int, (int)) X(void, host_import, (int, int)) X(void, dispatch, (u16, u16)) \
    X(void, redirect, (u16, u16)) X(void, bad_code, (int, int)) X(void, divide_error, (void)) \
    X(void, scene_begin, (int)) X(void, scene_end, (void)) X(void, scene_flip, (void)) X(void, scene_leave, (void)) \
    X(void, scene_hud, (int)) X(void, scene_layers, (int)) X(void, scene_front, (int)) X(void, scene_blit, (void)) \
    X(void, scene_sprite, (int)) X(void, scene_seen, (void)) X(void, scene_platform, (void)) X(void, scene_pixel, (void)) \
    X(void, scene_dust, (int)) X(void, scene_glyph, (void)) \
    X(void, host_sides, (int)) X(void, host_still, (int)) X(void, host_wait, (int)) X(void, host_logo, (void)) \
    X(void, host_title, (void)) X(void, host_title_frame, (int)) \
    X(int, title_first, (void)) X(int, title_last, (void)) X(int, title_inside, (int)) \
    X(int, jump_start, (void)) X(int, jump_pose, (int)) X(int, jump_landed, (void)) X(int, jump_skidding, (void)) \
    X(int, jump_released, (void)) X(void, jump_off_ledge, (void)) X(int, jump_late, (void)) \
    X(void, keys_read, (void)) X(void, keys_taken, (void)) X(int, rope_grab, (void)) X(int, rope_jump, (void)) \
    X(int, fire_again, (void)) X(void, fired, (void)) X(int, autosave_now, (void)) X(int, game_started, (void)) \
    X(void, setup_picture, (void))
