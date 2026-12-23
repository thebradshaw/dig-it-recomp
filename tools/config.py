"""Facts about MAIN.EXE that the translator can't discover by itself."""
import struct

# Functions reached only through stored pointers.
EXTRA_ENTRIES = {
    (1, 0x2C06), (1, 0x2A3F),                              # exit procedures
    (1, 0x39CC), (1, 0x303A), (1, 0x306A), (1, 0x308F), (1, 0x30AF),  # text file drivers
    (2, 0x24D9),                                           # keyboard interrupt
    (5, 0x0385), (5, 0x03BD), (5, 0x046A), (5, 0x049B),   # CRT text driver
    (2, 0x26C4), (1, 0x0002), (3, 0xE4BC),               # unit exit procedures
}

# Functions replaced by hand-written code named hook_<segment>_<offset>.
HOOKS = set()

# C code run just before the instruction at an address. It sees the game's
# registers and may jump to other instructions of the same function (goto Lxxxx).
_WIDE = 'if(cfg.wide)'
PATCHES = {
    # Setup menu: the launcher sets the controller, so leave item 5 out.
    (1, 0x188D): 'if(r16(S_ss.base,(u16)(R.bp-2))==5)goto L189e;',
    (1, 0x192A): 'goto L193c;',
    (1, 0x19B6): 'if(r16(S_ss.base,(u16)(R.bp-4))==5)w16(S_ss.base,(u16)(R.bp-4),r16(S_ss.base,(u16)(R.bp-6))==6?4:6);',

    # Note down everything a gameplay frame draws, for scene.c.
    (3, 0xAAF1): 'scene_begin();',
    (3, 0xACCD): 'scene_begin();',
    (3, 0xAC92): 'scene_end();',                                # the frame is drawn, now the game waits
    (3, 0xAE3B): 'scene_end();',
    (3, 0x9EA0): 'scene_end();',                                # the last frame before the player dies
    (4, 0x097B): 'scene_flip();',                               # another page is shown
    (3, 0x79F3): 'scene_hud(1);',
    (3, 0x7B10): 'scene_hud(0);',
    (4, 0x0846): 'scene_layers(0);',
    (4, 0x085A): 'scene_layers(1);',
    (4, 0x086E): 'scene_front();',
    (3, 0x1049): 'scene_sprite(SPRITE);',
    (3, 0x1099): 'scene_seen();',
    (3, 0x109B): 'scene_sprite(SPRITE_FLIPPED);',
    (3, 0x10EB): 'scene_seen();',
    (3, 0x10ED): 'scene_sprite(SHADOW);',
    (4, 0x2E8F): 'scene_platform();',
    (4, 0x24DB): 'scene_pixel();',
    (3, 0x2144): 'scene_dust();',
    (4, 0x0DC4): 'scene_glyph();',
    # Collectables outside the original view are skipped; widen that to what 16:9 can show.
    (3, 0x17E0): _WIDE + '{w16(S_ss.base,(u16)(R.bp-2),r16(S_ss.base,(u16)(R.bp-2))-107);w16(S_ss.base,(u16)(R.bp-6),R.ax+107);}',
}

# Indirect jumps: address of the jump -> function returning its targets.
JUMP_TABLES = {
    (4, 0x2A26): lambda seg: list(struct.unpack_from('<8H', seg, 0x29EE)),
}
