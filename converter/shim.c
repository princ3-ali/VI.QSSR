/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Replacements for functions PS5 firmware 7.40 does not export. No data section:
   PS5 code pages may be execute-only, so nothing here may read its own code. */
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long long u64;
typedef struct CB { u32 *bottom, *top, *up, *down; int (*grow)(struct CB *, u32, void *); void *user; u32 reserved; } CB;
#define F(n) __attribute__((section(".text." #n), used, noinline))
static inline int is_write(const u32 *p) { return p && ((p[0] >> 8) & 0xff) == 0x37; }

F(a_trinity) int agc_is_trinity(u8 *out) { if (out) *out = 0; return 0; }

/* WRITE_DATA packets: dword 1 is control, dwords 2..3 the address */
F(b_addr) int wd_addr(u32 *p, u64 a) {
    if (!is_write(p)) return (int)0x8a6c000c;
    p[2] = (u32)a; p[3] = (u32)(a >> 32); return 0;
}
F(c_dst) int wd_dst(u32 *p, u8 d) {
    if (!is_write(p)) return (int)0x8a6c000c;
    p[1] = (p[1] & ~0x40000f00u) | ((d & 1u) << 30) | ((d & 0x1eu) << 7); return 0;
}
F(d_adst) int wd_dst_async(u32 *p, u8 d) {
    if (!is_write(p)) return (int)0x8a6c000c;
    p[1] = (p[1] & ~0xf00u) | ((d & 0xfu) << 8); return 0;
}
F(e_cache) int wd_cache(u32 *p, u8 c) {
    if (!is_write(p)) return (int)0x8a6c000c;
    p[1] = (p[1] & ~(3u << 25)) | ((c & 3u) << 25); return 0;
}

/* Shader header: context registers at +0x18, their count at +0x5b */
F(f_prim) int gs_prim_payload(u32 *out, const u8 *gs) {
    const u32 *r = *(const u32 *const *)(gs + 0x18); u32 v = 0;
    for (u32 i = 0, n = gs[0x5b]; i < n; i++)
        if (r[2 * i] == 0x1c2 && (r[2 * i + 1] & 15) == 2) { v = 8; break; }
    *out = v; return 0;
}

/* Sony's version runs a compute shader. This uses the command processor's own
   fill, which can only repeat a single 32-bit value. */
F(g_memset) u32 *cb_memset(CB *cb, u64 dst, const u32 *pat, u64 size) {
    u32 *first = cb->up, v = pat[0];
    if (!size || pat[1] != v || pat[2] != v || pat[3] != v) return first;
    int started = 0;
    while (size) {
        u32 n = size > 0x3fffe00 ? 0x3fffe00 : (u32)size;
        if (cb->down - cb->up < (long)7) {
            if (!cb->grow) return first;
            cb->grow(cb, 7 + cb->reserved, cb->user);
            if (cb->down - cb->up < (long)7) return first;
        }
        u32 *p = cb->up; cb->up = p + 7;
        if (!started) { first = p; started = 1; }
        size -= n;
        p[0] = 0xc0055000; p[1] = (3u << 20) | (2u << 29) | (size ? 0 : 1u << 31);
        p[2] = v; p[3] = 0; p[4] = (u32)dst; p[5] = (u32)(dst >> 32); p[6] = n;
        dst += n;
    }
    return first;
}

F(h_max) u32 std_max_4u(const u32 *a, const u32 *e) { u32 m = 0; for (; a != e; a++) if (*a > m) m = *a; return m; }
F(i_find) const u64 *std_find_8(const u64 *a, const u64 *e, u64 v) { for (; a != e; a++) if (*a == v) break; return a; }
