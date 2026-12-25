// The parts of a 16-bit protected-mode x86 that translated code relies on.
// One simplification: the parity and auxiliary-carry flags don't exist, because
// the game never reads them.
//
// Both this program and the game it builds on the player's computer use this
// file. The second time it is read by TinyCC, without any other headers, after
// patch.h (see compile.c).
#pragma once
#ifndef __TINYC__
#include <stdint.h>
#include <string.h>
#endif

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef signed char s8;
typedef short s16;
typedef int s32;
typedef long long s64;

typedef struct {
    union { u32 eax; u16 ax; struct { u8 al, ah; }; };
    union { u32 ebx; u16 bx; struct { u8 bl, bh; }; };
    union { u32 ecx; u16 cx; struct { u8 cl, ch; }; };
    union { u32 edx; u16 dx; struct { u8 dl, dh; }; };
    union { u32 esi; u16 si; };
    union { u32 edi; u16 di; };
    union { u32 ebp; u16 bp; };
    union { u32 esp; u16 sp; };
} Regs;
typedef struct { u32 base; u16 sel; } Seg;
typedef struct { u16 sel, off; void (*fn)(void); } GameFunc;
typedef struct { u16 sel; const u8 *data; u32 used, size; } GameSeg;

#define MEM_SIZE 0x1000000u
#define VGA_BASE 0xA0000u
#define SF (sg < 0)

#ifdef __TINYC__
// The host is out of reach for direct references, so everything goes through
// pointers that game_link fills in, in the order of the two lists.
#define X(type, name, place) static type *link_##name;
GAME_DATA(X)
#undef X
#define X(type, name, args) static type (*name) args;
GAME_CALLS(X)
#undef X
void game_link(void *const *p) {
#define X(type, name, rest) link_##name = *p++;
    GAME_DATA(X)
#undef X
#define X(type, name, rest) name = *p++;
    GAME_CALLS(X)
#undef X
}
#define R (*link_R)
#define S_es (*link_S_es)
#define S_cs (*link_S_cs)
#define S_ss (*link_S_ss)
#define S_ds (*link_S_ds)
#define S_fs (*link_S_fs)
#define S_gs (*link_S_gs)
#define R_ip (*link_R_ip)
#define R_cs (*link_R_cs)
#define cf (*link_cf)
#define of (*link_of)
#define df (*link_df)
#define zr (*link_zr)
#define sg (*link_sg)
#define fuel (*link_fuel)
#define mem link_mem
#define sel_base link_sel_base
#define opt_wide (*link_opt_wide)
#define opt_ropes (*link_opt_ropes)
#define opt_skip_cutscenes (*link_opt_skip_cutscenes)
#else
extern Regs R;
extern Seg S_es, S_cs, S_ss, S_ds, S_fs, S_gs;
extern u16 R_ip, R_cs;         // return address popped by the last ret
extern int cf, of, df;         // carry, overflow, direction
extern u32 zr;                 // zero flag is set when zr == 0
extern s32 sg;                 // sign flag is set when sg < 0
extern int fuel;               // counts down to the next host_poll
extern u8 mem[MEM_SIZE];
extern u32 sel_base[8192];

void setseg(Seg *s, u16 sel);
int sel_valid(u16 sel);
u8 vga_read(u16 off);
void vga_write(u16 off, u8 v);
u8 port_in8(u16 port);
u16 port_in16(u16 port);
void port_out8(u16 port, u8 v);
void port_out16(u16 port, u16 v);
void host_poll(void);
void host_int(int n);
void host_import(int module, int ordinal);
void dispatch(u16 sel, u16 off);
void redirect(u16 want_cs, u16 want_ip);
void bad_code(int seg, int off);
void divide_error(void);

extern const GameFunc *game_funcs;      // the translated functions, sorted by address
extern int game_func_count;
extern const GameSeg *game_segs;
extern int game_seg_count;
extern u16 game_entry[5];               // cs, ip, ss, sp, ds
#endif

#define POLL() do { if (--fuel < 0) host_poll(); } while (0)

static inline u8 r8(u32 b, u16 o) { u32 a = b + o; return a - VGA_BASE < 0x10000 ? vga_read(a - VGA_BASE) : mem[a & (MEM_SIZE - 1)]; }
static inline void w8(u32 b, u16 o, u8 v) { u32 a = b + o; if (a - VGA_BASE < 0x10000) vga_write(a - VGA_BASE, v); else mem[a & (MEM_SIZE - 1)] = v; }
static inline u16 r16(u32 b, u16 o) { return r8(b, o) | r8(b, o + 1) << 8; }
static inline void w16(u32 b, u16 o, u16 v) { w8(b, o, v); w8(b, o + 1, v >> 8); }
static inline u32 r32(u32 b, u16 o) { return r16(b, o) | (u32)r16(b, o + 2) << 16; }
static inline void w32(u32 b, u16 o, u32 v) { w16(b, o, v); w16(b, o + 2, v >> 16); }

static inline void push16(u16 v) { R.sp -= 2; w16(S_ss.base, R.sp, v); }
static inline u16 pop16(void) { u16 v = r16(S_ss.base, R.sp); R.sp += 2; return v; }
static inline void push32(u32 v) { R.sp -= 4; w32(S_ss.base, R.sp, v); }
static inline u32 pop32(void) { u32 v = r32(S_ss.base, R.sp); R.sp += 4; return v; }
static inline void pusha16(void) { u16 s = R.sp; push16(R.ax); push16(R.cx); push16(R.dx); push16(R.bx); push16(s); push16(R.bp); push16(R.si); push16(R.di); }
static inline void popa16(void) { R.di = pop16(); R.si = pop16(); R.bp = pop16(); pop16(); R.bx = pop16(); R.dx = pop16(); R.cx = pop16(); R.ax = pop16(); }
static inline void pusha32(void) { u32 s = R.esp; push32(R.eax); push32(R.ecx); push32(R.edx); push32(R.ebx); push32(s); push32(R.ebp); push32(R.esi); push32(R.edi); }
static inline void popa32(void) { R.edi = pop32(); R.esi = pop32(); R.ebp = pop32(); pop32(); R.ebx = pop32(); R.edx = pop32(); R.ecx = pop32(); R.eax = pop32(); }

static inline u32 swap32(u32 v) { return v >> 24 | (v >> 8 & 0xFF00) | (v << 8 & 0xFF0000) | v << 24; }
static inline u16 getflags(void) { return 0x202 | cf | (zr == 0) << 6 | SF << 7 | df << 10 | of << 11; }
static inline void setflags(u16 f) { cf = f & 1; zr = !(f & 0x40); sg = f & 0x80 ? -1 : 0; df = f >> 10 & 1; of = f >> 11 & 1; }

#define ARITH(W) \
static inline u##W res##W(u##W r) { zr = r; sg = (s##W)r; return r; } \
static inline u##W add##W(u##W a, u##W b) { u##W r = a + b; cf = r < a; of = (u##W)((a ^ r) & (b ^ r)) >> (W - 1); return res##W(r); } \
static inline u##W sub##W(u##W a, u##W b) { u##W r = a - b; cf = a < b; of = (u##W)((a ^ b) & (a ^ r)) >> (W - 1); return res##W(r); } \
static inline u##W adc##W(u##W a, u##W b) { u64 t = (u64)a + b + cf; u##W r = t; cf = t >> W & 1; of = (u##W)((a ^ r) & (b ^ r)) >> (W - 1); return res##W(r); } \
static inline u##W sbb##W(u##W a, u##W b) { u64 t = (u64)a - b - cf; u##W r = t; cf = t >> W & 1; of = (u##W)((a ^ b) & (a ^ r)) >> (W - 1); return res##W(r); } \
static inline u##W and##W(u##W a, u##W b) { cf = of = 0; return res##W(a & b); } \
static inline u##W or##W(u##W a, u##W b) { cf = of = 0; return res##W(a | b); } \
static inline u##W xor##W(u##W a, u##W b) { cf = of = 0; return res##W(a ^ b); } \
static inline u##W inc##W(u##W a) { int c = cf; u##W r = add##W(a, 1); cf = c; return r; } \
static inline u##W dec##W(u##W a) { int c = cf; u##W r = sub##W(a, 1); cf = c; return r; } \
static inline u##W neg##W(u##W a) { return sub##W(0, a); } \
static inline u##W shl##W(u##W a, u8 c) { c &= 31; if (!c) return a; u64 t = (u64)a << c; cf = t >> W & 1; u##W r = t; of = (r >> (W - 1)) ^ cf; return res##W(r); } \
static inline u##W shr##W(u##W a, u8 c) { c &= 31; if (!c) return a; cf = (u64)a >> (c - 1) & 1; of = a >> (W - 1); return res##W((u64)a >> c); } \
static inline u##W sar##W(u##W a, u8 c) { c &= 31; if (!c) return a; s64 t = (s##W)a; cf = t >> (c - 1) & 1; of = 0; return res##W(t >> c); } \
static inline u##W rol##W(u##W a, u8 c) { if (!(c & 31)) return a; c &= W - 1; if (c) a = a << c | a >> (W - c); cf = a & 1; of = (a >> (W - 1)) ^ cf; return a; } \
static inline u##W ror##W(u##W a, u8 c) { if (!(c & 31)) return a; c &= W - 1; if (c) a = a >> c | a << (W - c); cf = a >> (W - 1); of = (a >> (W - 1) ^ a >> (W - 2)) & 1; return a; } \
static inline u##W rcl##W(u##W a, u8 c) { for (c &= 31; c; c--) { int t = a >> (W - 1); a = a << 1 | cf; cf = t; } of = (a >> (W - 1)) ^ cf; return a; } \
static inline u##W rcr##W(u##W a, u8 c) { for (c &= 31; c; c--) { int t = a & 1; a = a >> 1 | (u##W)cf << (W - 1); cf = t; } of = (a >> (W - 1) ^ a >> (W - 2)) & 1; return a; } \
static inline u##W imul##W(u##W a, u##W b) { s64 t = (s64)(s##W)a * (s##W)b; cf = of = t != (s##W)t; return t; }
ARITH(8)
ARITH(16)
ARITH(32)

static inline u16 shld16(u16 a, u16 b, u8 c) { c &= 31; if (!c) return a; cf = a >> (16 - c) & 1; return res16(a << c | b >> (16 - c)); }
static inline u16 shrd16(u16 a, u16 b, u8 c) { c &= 31; if (!c) return a; cf = a >> (c - 1) & 1; return res16(a >> c | b << (16 - c)); }
static inline u32 shld32(u32 a, u32 b, u8 c) { c &= 31; if (!c) return a; cf = a >> (32 - c) & 1; return res32(a << c | b >> (32 - c)); }
static inline u32 shrd32(u32 a, u32 b, u8 c) { c &= 31; if (!c) return a; cf = a >> (c - 1) & 1; return res32(a >> c | b << (32 - c)); }

static inline void mul_a8(u8 v) { R.ax = R.al * v; cf = of = R.ah != 0; }
static inline void mul_a16(u16 v) { u32 t = (u32)R.ax * v; R.ax = t; R.dx = t >> 16; cf = of = R.dx != 0; }
static inline void mul_a32(u32 v) { u64 t = (u64)R.eax * v; R.eax = t; R.edx = t >> 32; cf = of = R.edx != 0; }
static inline void imul_a8(u8 v) { R.ax = (s8)R.al * (s8)v; cf = of = (s16)R.ax != (s8)R.al; }
static inline void imul_a16(u16 v) { s32 t = (s32)(s16)R.ax * (s16)v; R.ax = t; R.dx = t >> 16; cf = of = t != (s16)t; }
static inline void imul_a32(u32 v) { s64 t = (s64)(s32)R.eax * (s32)v; R.eax = t; R.edx = t >> 32; cf = of = t != (s32)t; }
#define DIVIDE(NAME, NUM, DEN, Q, MOD, LIMIT) \
static inline void NAME(DEN v) { NUM n = (NUM)(Q); if (!v || (v == (DEN)-1 && (DEN)-1 < 0 && n == (NUM)((NUM)1 << (sizeof(NUM) == 8 ? 63 : 31)))) { divide_error(); return; } NUM q = n / v, m = n % v; if (q != (LIMIT)q) { divide_error(); return; } MOD; }
DIVIDE(div_a8, u32, u8, R.ax, (R.al = q, R.ah = m), u8)
DIVIDE(div_a16, u32, u16, (u32)R.dx << 16 | R.ax, (R.ax = q, R.dx = m), u16)
DIVIDE(div_a32, u64, u32, (u64)R.edx << 32 | R.eax, (R.eax = q, R.edx = m), u32)
DIVIDE(idiv_a8, s32, s8, (s16)R.ax, (R.al = q, R.ah = m), s8)
DIVIDE(idiv_a16, s32, s16, (s32)((u32)R.dx << 16 | R.ax), (R.ax = q, R.dx = m), s16)
DIVIDE(idiv_a32, s64, s32, (s64)((u64)R.edx << 32 | R.eax), (R.eax = q, R.edx = m), s32)

// String operations. rep: 0 = once, 1 = rep/repe, 2 = repne.
#define STRINGS(W, A) \
static inline void movs##W(u32 src, int rep) { int d = df ? -W / 8 : W / 8; if (rep && !R.cx) return; do { w##W(S_es.base, R.di, r##W(src, R.si)); R.si += d; R.di += d; } while (rep && --R.cx); } \
static inline void stos##W(int rep) { int d = df ? -W / 8 : W / 8; if (rep && !R.cx) return; do { w##W(S_es.base, R.di, A); R.di += d; } while (rep && --R.cx); } \
static inline void lods##W(u32 src, int rep) { int d = df ? -W / 8 : W / 8; if (rep && !R.cx) return; do { A = r##W(src, R.si); R.si += d; } while (rep && --R.cx); } \
static inline void outs##W(int rep) { int d = df ? -W / 8 : W / 8; if (rep && !R.cx) return; do { port_out8(R.dx, r8(S_ds.base, R.si)); R.si += d; } while (rep && --R.cx); } \
static inline void scas##W(int rep) { int d = df ? -W / 8 : W / 8; if (rep && !R.cx) return; do { sub##W(A, r##W(S_es.base, R.di)); R.di += d; } while (rep && --R.cx && (rep == 1) == (zr == 0)); } \
static inline void cmps##W(u32 src, int rep) { int d = df ? -W / 8 : W / 8; if (rep && !R.cx) return; do { sub##W(r##W(src, R.si), r##W(S_es.base, R.di)); R.si += d; R.di += d; } while (rep && --R.cx && (rep == 1) == (zr == 0)); }
STRINGS(8, R.al)
STRINGS(16, R.ax)
STRINGS(32, R.eax)
