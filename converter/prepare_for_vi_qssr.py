#!/usr/bin/env python3
"""Prepare your own libScePsmlMfsr2b.prx, decrypted or fake-signed, for VI.QSSR.

Run it from the root of the extracted vivr-qssr source folder, with your firmware:

    python3 ~/Downloads/prepare_for_vi_qssr.py ~/Downloads/decrypted.prx --firmware 7.40

It does the same job as vivr-qssr's native/tools/prepare_qssr.py (GPL-3.0-or-later,
from which the tool commands come), with three differences:
  * it marks the module as SDK 4.00 instead of 2.00
  * it does not insist on one exact build of the module, so nobody has confirmed
    the result for your build
  * it puts the trailing version records where VI.QSSR expects them
Below 12.00 it also adds replacements for system functions that the firmware does not
have. From 12.00 on only the version is changed. The input file is never changed.
"""
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

NAME = "libScePsmlMfsr2b.prx"
KNOWN = (0x13590001, 0x13000062)    # version fields in the build vivr-qssr supports
LOWERED = (0x09040001, 0x04000031)  # SDK 4.00, as the GTA VI backports have
PT_LOAD, PT_DYNAMIC, PT_DYNLIBDATA, PT_VERSION = 1, 2, 0x61000002, 0x6FFFFF01
SELF_MAGICS = (0xEEF51454, 0x1D3D154F)
# The eight functions VI.QSSR needs (src/qssr/exports.h)
EXPORTS = (b"qK6Ll0jePDs", b"P8Nv6GNg6Ik", b"xzuzGRZyEtc", b"gSu+8EdfrVI",
           b"+f2lu7RLR8w", b"TYJO30eBgDU", b"SRRwSchoJ8Q", b"PZazHznDmRk")


# --- Replacements for functions firmware 7.40 lacks ------------------------------
# Machine code built from SHIM_SOURCE with: clang -target x86_64-linux-gnu -Os -fPIC
# -ffreestanding -fno-builtin -fno-jump-tables -mno-sse (each function 16-byte aligned).
# Packet and structure layouts follow what the AnyPS5 project documents.
SHIM = bytes.fromhex(
    "4885ff7403c6070031c0c3ccccccccccb80c006c8a4885ff74150fb64f01c1e10881f9003700007506488977"
    "0831c0c3b80c006c8a4885ff74320fb64f01c1e10881f9003700007523b8fff0ffbf234704400fb6ce89cac1"
    "e21ec1e10709d181e1000f004009c1894f0431c0c3ccccccb80c006c8a4885ff74290fb64f01c1e10881f900"
    "370000751ab8fff0ffff2347044080e60f400fb6cec1e10809c1894f0431c0c3cccccccccccccccccccccccc"
    "b80c006c8a4885ff74290fb64f01c1e10881f900370000751ab8fffffff92347044080e603400fb6cec1e119"
    "09c1894f0431c0c3cccccccccccccccccccccccc0fb6465b4885c07423488b4e1831d2813cd1c2010000750c"
    "8b74d10483e60f83fe02740c48ffc24839d075e331c0eb05b808000000890731c0c3cccccccccccc55415741"
    "56415541545350488b47104885c90f84f1000000448b02443942040f85e4000000443942080f85da00000044"
    "39420c0f85d00000004889cb4989f44989fe488b4f1840b50141b900feff034989c744894424044c39cb41bd"
    "00feff034c0f42eb4889ca4829c24883fa1b7f3c498b46204885c00f848f000000418b763083c607498b5628"
    "4c89f7ffd041b900feff03448b442404498b4610498b4e184889ca4829c24883fa1c7c60488d501c40f6c501"
    "4c0f45f831f64c39eb400f95c6c1e61f81c6000030c04b8d3c2c49895610c700005005c089700444894008c7"
    "400c000000004489601049c1ec2031ed44896014448968184889d04989fc4c29eb0f8550ffffffeb034989c7"
    "4c89f84883c4085b415c415d415e415f5dc3cccc31c04839f7740d8b0f39c10f47c14883c704ebeec3cccccc"
    "cccccccccccccccc4889f84839f77411483910740c4883c0084839f075f24889f0c3"
)
SHIM_AT = {
    "BfBDZGbti7A": ("sceAgcGetIsTrinityMode", 0x0),
    "6nths4DHNrs": ("sceAgcCbMemsetExclusive", 0x130),
    "fPSCdQxgpSw": ("sceAgcWriteDataPatchSetAddressOrOffset", 0x10),
    "d4NZIlguzv0": ("sceAgcAsyncWriteDataPatchSetAddressOrOffset", 0x10),
    "tmy-+rBpspY": ("sceAgcWriteDataPatchSetDst", 0x30),
    "EJBA4dbmvfg": ("sceAgcAsyncWriteDataPatchSetDst", 0x70),
    "eAy8eGNsCuU": ("sceAgcWriteDataPatchSetCachePolicy", 0xb0),
    "y5K5tPktiL8": ("sceAgcAsyncWriteDataPatchSetCachePolicy", 0xb0),
    "ICkECTBxrMw": ("sceAgcGetGsPrimPayload", 0xf0),
    "fxmF53LHALE": ("__std_max_4u", 0x250),
    "3sssb+7Wn9M": ("__std_find_trivial_8", 0x270),
}
# Firmware 4.03 lacks nine more. Only the first is ever called by QSSR.
EXTRA = (
    ("tU5e3f9gSiU", "sceKernelIsTrinityMode", "31c0c3"),                # xor eax,eax; ret: not a Pro
    # if ((packet[0] >> 8 & 0xff) != 0x58) return 0x8a6c000c;
    # packet[1] = (packet[1] & 0x7fffffff) | engine << 31; return 0;
    ("W0WEyog0f74", "sceAgcAcquireMemSetEngine", "b80c006c8a807f015875118b47040fbaf01fc1e61f09f089470431c0c3"),
    ("hFQ9pUxoLQ4", "sceAgcGetSemaphoreLabel", "b849006c8ac3"),         # return 0x8a6c0049
    ("NKIzURsgV7I", "sceAgcGetGsOversubscription", "b80c006c8ac3"),     # return 0x8a6c000c
    # mov rax,[rdi+0x10]; ret: the buffer's next free place, with nothing recorded
    ("-KRzWekV120", "sceAgcDcbSetIndexSize_0600", "488b4710c3"),
    ("pxx-GoOSdw4", "sceAgcAcbSetMarkerSpan", "488b4710c3"),
    ("8Kly1JrJUlw", "sceAgcAcbPushMarkerSpan", "488b4710c3"),
    ("BYcSvEsINWU", "sceAgcDcbSetMarkerSpan", "488b4710c3"),
    ("N7M3+N-sBCw", "sceAgcDcbPushMarkerSpan", "488b4710c3"),
)


def with_extra():
    """SHIM and SHIM_AT with the nine added. Equal code is stored once."""
    code, at, seen = bytearray(SHIM), dict(SHIM_AT), {}
    for nid, name, text in EXTRA:
        if text not in seen:
            code += b"\xcc" * (-len(code) % 16)
            seen[text] = len(code)
            code += bytes.fromhex(text)
        at[nid] = (name, seen[text])
    return bytes(code), at


# Newer shader-mapping functions, pointed at the older versions of the same functions
# (ps5-tools does this for the first). Upscaling should not need them.
RENAME = {
    "dbOlWdppb4o": ("sceAgcCreateInterpolantMapping_10000", "pdEV7bI6COI"),
    "vieBRwlh1Lw": ("sceAgcUpdateInterpolantMapping_10000", "SbuY2jN+axQ"),
}


def need(ok, message):
    if not ok:
        raise ValueError(message)


def program_headers(elf, base=0):
    """Return (type, flags, offset, vaddr, filesz) for every program header."""
    need(elf[base:base + 6] == b"\x7fELF\x02\x01", "This is not a decrypted 64-bit module")
    kind, machine = struct.unpack_from("<HH", elf, base + 16)
    phoff, = struct.unpack_from("<Q", elf, base + 32)
    stride, count = struct.unpack_from("<HH", elf, base + 54)
    need(kind == 0xFE18 and machine == 62, "This is not a PS5 PRX module")
    need(phoff == 64 and stride == 56 and 0 < count <= 64, "Unexpected program header layout")
    result = []
    for i in range(count):
        t, f, off, va, _pa, size, _mem, _align = struct.unpack_from("<IIQQQQQQ", elf, base + 64 + i * 56)
        result.append((t, f, off, va, size))
    return result


def lower_versions(data):
    """Change only the two loader version fields. Return (new bytes, old values)."""
    headers = program_headers(data)
    for t, _f, off, _va, size in headers:
        need(not size or off + size <= len(data), "The file is cut short. Download it again")
    missing = [n.decode() for n in EXPORTS if n not in data]
    need(not missing, "This module lacks functions VI.QSSR needs: " + ", ".join(missing))
    tables = [off for t, _f, off, _va, size in headers if t == PT_DYNLIBDATA and size >= 24]
    need(len(tables) == 1, "Could not find the module's version fields")
    at = tables[0] + 16
    old = struct.unpack_from("<II", data, at)
    if old != LOWERED:
        # Refuse anything that does not look like two SDK versions.
        need(all(0x0100 <= v >> 16 <= 0x1FFF for v in old),
             "Unexpected version fields: 0x%08x 0x%08x. Nothing was changed" % old)
    elf = bytearray(data)
    struct.pack_into("<II", elf, at, *LOWERED)
    return bytes(elf), old


def add_missing(data, added=None):
    """Put SHIM after the module's code and point the missing imports at it."""
    SHIM, SHIM_AT = added or (globals()["SHIM"], globals()["SHIM_AT"])
    headers = program_headers(data)
    execs = [i for i, h in enumerate(headers) if h[0] == PT_LOAD and h[1] & 1]
    need(len(execs) == 1, "Expected one code segment")
    code_i = execs[0]
    _t, _f, code_off, code_va, code_size = headers[code_i]
    memsz, = struct.unpack_from("<Q", data, 64 + code_i * 56 + 40)
    need(memsz == code_size, "Unexpected code segment size")
    loads = [h for h in headers if h[0] == PT_LOAD and h[4]]

    def at(va):
        for _t, _f, off, start, size in loads:
            if start <= va < start + size:
                return off + va - start
        raise ValueError("A table points outside the file")

    dyn_off, dyn_size = next((h[2], h[4]) for h in headers if h[0] == PT_DYNAMIC)
    tags = {}
    for i in range(dyn_size // 16):
        tag, value = struct.unpack_from("<QQ", data, dyn_off + i * 16)
        if not tag:
            break
        tags.setdefault(tag, value)

    def tag(*names):
        return next((tags[n] for n in names if n in tags), 0)

    strings, symbols = at(tag(5, 0x61000035)), at(tag(6, 0x61000039))
    tables = [(tag(23, 0x61000029), tag(2, 0x6100002D)), (tag(7, 0x6100002F), tag(8, 0x61000031))]
    wanted, name_at = {}, {}  # symbol index -> code, code -> position of its name
    for i in range(tag(0x6100003F) // 24):
        name, _info, _other, section = struct.unpack_from("<IBBH", data, symbols + i * 24)
        code = data[strings + name:strings + name + 12].decode("latin1")
        if not section and code[11:] == "#" and (code[:11] in SHIM_AT or code[:11] in RENAME):
            wanted[i] = code[:11]
            name_at[code[:11]] = strings + name
    need(wanted, "None of the known missing functions are used by this module")

    # Place the new code in the unused end of the code segment's last page.
    end = code_va + code_size
    shim_va = (end + 15) & ~15
    grow = shim_va - end + len(SHIM)
    room = min([(end + 0x3FFF) & ~0x3FFF] + [h[3] for h in headers if h[0] == PT_LOAD and h[3] >= end]) - end
    need(grow <= room, f"No space for the replacements ({grow} bytes needed, {room} free)")

    out = bytearray(data)
    text = data[code_off:code_off + code_size]
    slots, pointers = {}, {}
    for table, size in tables:
        for i in range(size // 24 if table else 0):
            entry = at(table) + i * 24
            slot, info, addend = struct.unpack_from("<QQq", data, entry)
            code = wanted.get(info >> 32)
            if not code:
                continue
            kind = info & 0xFFFFFFFF
            if kind == 7:                       # called through a jump stub
                slots[slot] = code
            elif kind in (1, 6):                # address stored directly
                pointers[code] = pointers.get(code, 0) + 1
                if code in SHIM_AT:
                    need(kind == 6 or not addend, "Unexpected relocation")
                    struct.pack_into("<QQq", out, entry, slot, 8, shim_va + SHIM_AT[code][1])
            else:
                raise ValueError(f"Unexpected relocation type {kind}")

    stubs, direct = {}, {}
    for op in (b"\xff\x25", b"\xff\x15"):       # jmp [slot] and call [slot]
        i = text.find(op)
        while i >= 0:
            if i + 6 <= len(text):
                code = slots.get(code_va + i + 6 + struct.unpack_from("<i", text, i + 2)[0])
                if code and op == b"\xff\x25":
                    stubs[code_va + i] = code
                elif code:
                    direct[code] = direct.get(code, 0) + 1
                if code in SHIM_AT:
                    target = shim_va + SHIM_AT[code][1] - (code_va + i + 5)
                    out[code_off + i:code_off + i + 6] = (
                        (b"\xe9" if op == b"\xff\x25" else b"\xe8") + struct.pack("<i", target) + b"\x90")
            i = text.find(op, i + 1)
    lost = [c for c in set(slots.values()) if c not in stubs.values() and c not in direct]
    need(not lost, "Could not find where these are called: " + ", ".join(lost))

    calls = dict(direct)
    for i, byte in enumerate(text[:-4]):
        if byte in (0xE8, 0xE9):
            code = stubs.get(code_va + i + 5 + struct.unpack_from("<i", text, i + 1)[0])
            if code:
                calls[code] = calls.get(code, 0) + 1

    print("Replacements:")
    for code in sorted(set(wanted.values()), key=lambda c: (c in RENAME, c)):
        used = calls.get(code, 0) + pointers.get(code, 0)
        if code in RENAME:
            name, older = RENAME[code]
            out[name_at[code]:name_at[code] + 11] = older.encode()
            note = "uses the older version"
        else:
            name, note = SHIM_AT[code][0], "added"
        print(f"  {name}: {note}, called from {used} place{'' if used == 1 else 's'}")

    # Make room in the file if the next segment follows too closely.
    file_end = code_off + code_size
    after = [h[2] for h in headers if h[4] and h[2] >= file_end]
    if after and min(after) < file_end + grow:
        cut = min(after)
        out[cut:cut] = bytes(0x4000)
        for i, h in enumerate(headers):
            if h[2] >= cut:
                struct.pack_into("<Q", out, 64 + i * 56 + 8, h[2] + 0x4000)
        struct.pack_into("<Q", out, 40, 0)      # section table is not used
        struct.pack_into("<HHH", out, 58, 0, 0, 0)
    out.extend(bytes(max(0, file_end + grow - len(out))))
    out[file_end:file_end + grow] = b"\xcc" * (shim_va - end) + SHIM
    struct.pack_into("<QQ", out, 64 + code_i * 56 + 32, code_size + grow, code_size + grow)
    return bytes(out)


def place_version_records(wrapped, elf):
    """VI.QSSR requires these records to start exactly at the declared file size."""
    declared, = struct.unpack_from("<Q", wrapped, 16)
    count, = struct.unpack_from("<H", wrapped, 24)
    records = [elf[off:off + size] for t, _f, off, _va, size in program_headers(elf) if t == PT_VERSION]
    need(len(records) <= 1, "Unexpected version records")
    ends = []
    for i in range(count):
        _flags, off, stored, _size = struct.unpack_from("<QQQQ", wrapped, 32 + i * 32)
        ends.append(off + stored)
    end = max(ends)
    need(end <= declared and end <= len(wrapped), "Unexpected container layout")
    return wrapped[:end] + bytes(declared - end) + (records[0] if records else b"")


def check_like_vi_qssr(data):
    """Repeat VI.QSSR's structural checks from src/qssr/prx.h."""
    magic, = struct.unpack_from("<I", data, 0)
    size, count = struct.unpack_from("<QH", data, 16)
    need(magic in SELF_MAGICS and 0 < count <= 64 and size <= len(data), "Bad container header")
    segments = [struct.unpack_from("<QQQQ", data, 32 + i * 32) for i in range(count)]
    headers = program_headers(data, 32 + count * 32)
    dyn = code = None
    for i, (t, f, _off, _va, filesz) in enumerate(headers):
        if t == PT_DYNAMIC:
            dyn = i
        if t == PT_LOAD and f & 1:
            code = i
        if t == PT_VERSION:
            need(filesz == len(data) - size, "Version records are in the wrong place")
    need(dyn is not None and code is not None, "Missing code or dynamic segment")
    dyn_va, dyn_size = headers[dyn][3], headers[dyn][4]
    need(dyn_size and dyn_size % 16 == 0, "Bad dynamic segment")
    has_code = has_meta = False
    for flags, off, stored, full in segments:
        need(off + stored <= size, "A segment is out of range")
        index = (flags >> 20) & 0xFFF
        if not flags & 0x800 or index >= len(headers):
            continue
        t, _f, _off, va, filesz = headers[index]
        if index == code and stored and full == filesz:
            has_code = True
        if t == PT_LOAD and va <= dyn_va and dyn_va + dyn_size <= va + filesz and not has_meta:
            need(stored == full == filesz <= 1024 * 1024, "Metadata segment is not plaintext")
            has_meta = True
    need(has_code and has_meta, "Missing code or metadata in the container")


def wrap(elf, root, work):
    sources = sorted((root / "native" / "tool").glob("*.cpp"))
    need(sources, "Run this from the vivr-qssr folder (native/tool was not found here)")
    src, dst, back = work / "title.prx", work / "wrapped.prx", work / "check.prx"
    src.write_bytes(elf)
    tool = work / "ps5-native-tool"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O2", *map(str, sources),
                    "-lz", "-o", str(tool)], check=True)
    subprocess.run([str(tool), "self", "--sign", "--in", str(src), "--out", str(dst)],
                   check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(tool), "self", "--extract", "--file", str(dst), "--out", str(back)],
                   check=True, stdout=subprocess.DEVNULL)
    need(back.read_bytes() == elf, "Round-trip check failed")
    return dst.read_bytes()

SHIM_SOURCE = r"""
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
"""


def unwrap(data):
    """Take the plain module out of a fake-signed file. Encrypted files are refused."""
    bad = "The signed file is damaged or cut short"
    need(len(data) >= 0x60, bad)
    declared, count = struct.unpack_from("<QH", data, 16)
    at = 32 + count * 32
    need(0 < count <= 64 and at + 64 <= len(data) and declared <= len(data), bad)
    segments = [struct.unpack_from("<QQQQ", data, 32 + i * 32) for i in range(count)]
    need(not any(flags & 0xA for flags, *_ in segments), "This module is encrypted, and this script cannot decrypt it")
    need(data[at:at + 6] == b"\x7fELF\x02\x01" and struct.unpack_from("<Q", data, at + 32)[0] == 64, bad)
    number = struct.unpack_from("<H", data, at + 56)[0]
    head = 64 + number * 56
    need(at + head <= len(data), bad)
    headers = [struct.unpack_from("<IIQQQQ", data, at + 64 + i * 56) for i in range(number)]
    size = max([head] + [h[2] + h[5] for h in headers])
    need(size <= 1 << 26, bad)
    out, have = bytearray(size), set()
    out[:head] = data[at:at + head]
    for flags, off, stored, full in segments:
        if not flags & 0x800:
            continue
        index = (flags >> 20) & 0xFFF
        need(index < number and index not in have, bad)
        _t, _f, to, _va, _pa, filesz = headers[index]
        need(stored == full == filesz and off + stored <= declared, bad)
        out[to:to + filesz] = data[off:off + stored]
        have.add(index)
    need(all(h[0] != PT_LOAD or not h[5] or i in have for i, h in enumerate(headers)), bad)
    versions = [h for h in headers if h[0] == PT_VERSION]
    if versions:
        need(len(versions) == 1 and versions[0][5] == len(data) - declared,
             "The signed file has unexpected version records")
        out[versions[0][2]:versions[0][2] + versions[0][5]] = data[declared:]
    return bytes(out)


def relabel(data):
    """Change only the version fields, in the file as it is."""
    plain = unwrap(data) if struct.unpack_from("<I", data.ljust(4, b"\0"))[0] in SELF_MAGICS else data
    lowered, old = lower_versions(plain)
    need(old[1] > LOWERED[1], "The version in this file was changed already. Use the original module")
    if plain is data:
        return None, lowered, old
    at = [off for t, _f, off, _va, size in program_headers(plain) if t == PT_DYNLIBDATA and size >= 24][0]
    need(data.count(plain[at:at + 24]) == 1, "The version fields were not found in this file")
    out = bytearray(data)
    struct.pack_into("<II", out, data.index(plain[at:at + 24]) + 16, *LOWERED)
    return bytes(out), lowered, old


def main():
    parser = argparse.ArgumentParser(description="Prepare a decrypted QSSR module for VI.QSSR")
    parser.add_argument("source", type=Path, help="your module, decrypted or fake-signed")
    parser.add_argument("--out", type=Path, default=Path.home() / "Downloads" / "VI-QSSR-ready")
    parser.add_argument("--firmware", type=float, required=True, help="your PS5's firmware, for example 7.40")
    args = parser.parse_args()
    need(args.firmware == 4.03 or args.firmware >= 7, "Below 7.00 only 4.03 is supported")
    data = args.source.expanduser().read_bytes()
    print(f"Input:  {len(data)} bytes, SHA-256 {hashlib.sha256(data).hexdigest()}")
    signed = struct.unpack_from("<I", data.ljust(4, b"\0"))[0] in SELF_MAGICS
    need((unwrap(data) if signed else data).find(SHIM) < 0,
         "This is a converted copy. Use the original module, before any conversion")
    if args.firmware >= 12:
        result, elf, old = relabel(data)
    else:
        result = None
        elf, old = lower_versions(unwrap(data) if signed else data)
        elf = add_missing(elf, with_extra() if args.firmware == 4.03 else None)
    note = "same as the known build" if old == KNOWN else "different from the known build"
    print("Version fields: 0x%08x 0x%08x (%s)" % (*old, note))
    if result is None:
        with tempfile.TemporaryDirectory(prefix="vi-qssr-") as directory:
            result = place_version_records(wrap(elf, Path.cwd(), Path(directory)), elf)
    check_like_vi_qssr(result)
    args.out.mkdir(parents=True, exist_ok=True)
    target = args.out / NAME
    target.write_bytes(result)
    print(f"Output: {len(result)} bytes, SHA-256 {hashlib.sha256(result).hexdigest()}")
    print(f"Saved:  {target}")
    print(f"Copy it to /data/VI-QSSR/{NAME} on the PS5 with the game closed.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, struct.error, subprocess.CalledProcessError) as error:
        sys.exit(f"Not prepared: {error}")
