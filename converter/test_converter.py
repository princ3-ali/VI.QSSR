"""Compare the page's conversion with prepare_for_vi_qssr.py on made-up modules.

No PS5 file is needed. The container step of the script runs vivr-qssr's C++ tool,
so it is repeated here in Python from that tool's source.
"""
# SPDX-License-Identifier: GPL-3.0-or-later
import base64
import contextlib
import hashlib
import io
import json
from pathlib import Path
import random
import re
import runpy
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
S = runpy.run_path(str(HERE / "prepare_for_vi_qssr.py"))
NODE = r"""
const page=require("fs").readFileSync(process.argv[1],"utf8");
const core=/<script id="core">([\s\S]*?)<\/script>/.exec(page);
const Q=new Function((core?core[1]:page)+";return QSSR")();
const out=JSON.parse(require("fs").readFileSync(0,"utf8")).map(x=>{
  const data=new Uint8Array(Buffer.from(x.data,"base64"));
  try { if (x.way==="new") { const m=Q.readModule(data), r=Q.mark(data,m);
      return {file:Buffer.from(r.file).toString("base64"),input:m.input,output:r.output,same:r.proven,report:[]}; }
    const r=Q.convert(data,x.way==="old");
    return {file:Buffer.from(r.file).toString("base64"),input:r.input,output:r.output,same:r.same,report:r.report}; }
  catch(e) { if(!(e instanceof Q.Refused)) throw e; return {refused:e.message}; }});
console.log(JSON.stringify(out));
"""


def module(rng):
    """A PRX with imports called through stubs, called directly and stored as pointers."""
    nids = list(S["SHIM_AT"]) + list(S["RENAME"]) + [e[0] for e in S["EXTRA"]]
    used = rng.sample(nids, rng.randint(1, len(nids)))
    others = ["%011d" % i for i in range(rng.randint(0, 5))]
    names = used + others
    rng.shuffle(names)
    text = bytearray(rng.randbytes(rng.randint(0x900, 0x7800)))
    for bad in (b"\xff\x25", b"\xff\x15"):
        while bad in text:
            text[text.find(bad)] = 0x11
    code_va, code_off = 0, 0x4000
    data_va = ((len(text) + 0x3FFF) & ~0x3FFF) + rng.choice([0, 0x4000])
    strings, at = bytearray(b"\0"), {}
    for n in names:
        at[n] = len(strings)
        strings += n.encode() + b"#B#C\0"
    for n in S["EXPORTS"]:
        at[n] = len(strings)
        strings += n + b"#A#A\0"
    symbols = struct.pack("<IBBHQQ", 0, 0, 0, 0, 0, 0)
    index = {}
    for n in names:
        index[n] = len(symbols) // 24
        symbols += struct.pack("<IBBHQQ", at[n], 0x12, 0, 0, 0, 0)
    for i, n in enumerate(S["EXPORTS"]):
        symbols += struct.pack("<IBBHQQ", at[n], 0x12, 0, 3, 0x100 + i * 32, 16)
    slots_at = 0x40
    rela, plt, free = b"", b"", list(range(0x400, len(text) - 16, 16))
    rng.shuffle(free)
    for i, n in enumerate(names):
        slot = data_va + slots_at + i * 8
        way = rng.choice(["stub", "direct", "pointer", "stub+pointer"])
        if "pointer" in way:
            kind = rng.choice([1, 6])
            rela += struct.pack("<QQq", slot + 0x800, index[n] << 32 | kind, 0)
        if way == "pointer":
            continue
        plt += struct.pack("<QQq", slot, index[n] << 32 | 7, 0)
        a = free.pop()
        text[a:a + 6] = (b"\xff\x25" if "stub" in way else b"\xff\x15") + struct.pack("<i", slot - (a + 6))
        for _ in range(rng.randint(0, 3)):
            b = free.pop()
            text[b:b + 5] = rng.choice([b"\xe8", b"\xe9"]) + struct.pack("<i", a - (b + 5))
    data = bytearray(0x1400)
    where = {}
    for key, blob in (("str", bytes(strings)), ("sym", symbols), ("rela", rela), ("plt", plt)):
        where[key] = data_va + len(data)
        data += blob + bytes(-len(blob) % 16)
    tags = [(5, where["str"]), (6, where["sym"]), (0x6100003F, len(symbols))]
    tags += [(7, where["rela"]), (8, len(rela))] if rela else []
    tags += [(23, where["plt"]), (2, len(plt))] if plt else []
    rng.shuffle(tags)
    dyn_at = len(data)
    data += b"".join(struct.pack("<QQ", *t) for t in tags) + bytes(16)
    dyn_size = len(data) - dyn_at
    data_off = code_off + (((len(text) + 15) & ~15) if rng.random() < .6 else ((len(text) + 0x7FFF) & ~0x3FFF))
    lib = struct.pack("<4I", 1, 2, 3, 4) + struct.pack("<II", *rng.choice([S["KNOWN"], (0x12000001, 0x12000062)])) + rng.randbytes(40)
    lib_off = data_off + len(data)
    lib_off += -lib_off % 16
    records = rng.randbytes(rng.randint(1, 90)) if rng.random() < .8 else b""
    rec_off = lib_off + len(lib)
    ph = [(1, 5, code_off, code_va, len(text), len(text)), (1, 6, data_off, data_va, len(data), len(data) + rng.choice([0, 512])),
          (2, 6, data_off + dyn_at, data_va + dyn_at, dyn_size, dyn_size), (S["PT_DYNLIBDATA"], 4, lib_off, 0, len(lib), 0)]
    # The library table has to be inside a stored segment to survive the container.
    ph.append((1, 4, lib_off, data_va + 0x40000, len(lib), len(lib)))
    if records:
        ph.append((S["PT_VERSION"], 0, rec_off, 0, len(records), 0))
    head = b"\x7fELF\x02\x01\x01\x09" + bytes(8) + struct.pack("<HHIQQQIHHHHHH", 0xFE18, 62, 1, 0, 64, 0, 0, 64, 56, len(ph), 64, 0, 0)
    out = bytearray(rec_off + len(records))
    out[:len(head)] = head
    for i, (t, f, off, va, size, mem) in enumerate(ph):
        out[64 + i * 56:120 + i * 56] = struct.pack("<IIQQQQQQ", t, f, off, va, va, size, mem, 0x4000)
    for off, blob in ((code_off, text), (data_off, data), (lib_off, lib), (rec_off, records)):
        out[off:off + len(blob)] = blob
    return bytes(out)


def container(elf):
    """ps5::self::sign with its default options."""
    ph = [struct.unpack_from("<IIQQQQQQ", elf, 64 + i * 56) for i in range(struct.unpack_from("<H", elf, 56)[0])]
    keep = [(i, p[2], p[5]) for i, p in enumerate(ph) if p[5] and p[0] in (1, 0x61000000, 0x61000010, 0x6FFFFF00)]
    heads = elf[:64 + 56 * len(ph)]
    start = 32 + 64 * len(keep) + len(heads)
    start += -start % 16
    header_size = start + 0x70
    meta = 2 * len(keep) * 0x50 + 0x50 + 0x200
    body, entries = bytearray(), b""
    base = header_size + meta
    for k, (i, off, size) in enumerate(keep):
        digest = -(-size // 0x4000) * 32
        entries += struct.pack("<QQQQ", (2 * k + 1) << 20 | 0x10004, base + len(body), digest, digest)
        body += bytes(digest)
        entries += struct.pack("<QQQQ", i << 20 | 0x2804, base + len(body), size, size)
        body += elf[off:off + size]
        end = base + len(body)
        body += bytes(-end % 16)
    declared = base + len(body)
    front = struct.pack("<I4BIHHQHH4x", 0xEEF51454, 0, 1, 1, 0x12, 0x101, header_size, meta, declared, 2 * len(keep), 0x22) + entries + heads
    front += bytes(start - len(front)) + struct.pack("<QQQQ", 0x3100000000000002, 1, 0, 0) + hashlib.sha256(elf).digest()
    front += struct.pack("<Q", 3) + bytes(0x28)
    tail = bytearray(meta)
    struct.pack_into("<I", tail, 2 * len(keep) * 0x50 + 0x30, 0x10000)
    version = b"".join(elf[p[2]:p[2] + p[5]] for p in ph if p[0] == S["PT_VERSION"])
    whole = bytearray(front + tail + body)
    whole[end:] = version + bytes(max(0, declared - end - len(version)))
    return bytes(whole)


def script(data, old):
    with contextlib.redirect_stdout(io.StringIO()) as said:
        elf = S["add_missing"](S["lower_versions"](data)[0], S["with_extra"]() if old else None)
        result = S["place_version_records"](container(elf), elf)
        S["check_like_vi_qssr"](result)
    return result, dict((n, int(c)) for n, c in re.findall(r"  (\S+): .*? from (\d+) place", said.getvalue()))


def main():
    page = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent / "docs" / "index.html"
    rng = random.Random(740)
    good, bad = [], []
    for _ in range(400):
        m = module(rng)
        way = rng.choice(["mid", "old"])
        try:
            good.append((way, m, *script(m, way == "old")))
            if rng.random() < .3:                           # the same module, fake-signed
                signed = S["place_version_records"](container(m), m)
                assert S["unwrap"](signed) == m
                good.append((way, signed, *good[-1][2:]))
                good.append(("new", signed, S["relabel"](signed)[0], {}))
                good.append(("new", m, S["place_version_records"](container(S["relabel"](m)[1]), S["relabel"](m)[1]), {}))
        except ValueError:
            bad.append((way, m))
    unfit, bad, base = bad, [], good[0][1]
    for at in (0, 4, 16, 18, 32, 54):                       # not a decrypted PS5 module
        bad.append(base[:at] + bytes([base[at] ^ 1]) + base[at + 1:])
    signed = S["place_version_records"](container(base), base)
    for bit in (2, 8):                                      # encrypted, compressed
        bad.append(signed[:64] + bytes([signed[64] | bit]) + signed[65:])
    bad += [signed[:n] for n in (40, 200, 900, len(signed) // 2)]
    bad += [base[:n] for n in (0, 10, 64, 200, len(base) // 2, len(base) - 1)]
    bad += [base.replace(b"qK6Ll0jePDs", b"qK6Ll0jePDx"), good[0][2], b"\x14\x54\xf5\xee" + bytes(100), rng.randbytes(5000), base + b"x"]
    bad = unfit + [(way, m) for m in bad for way in ("mid", "old", "new")]
    run = subprocess.run(["node", "-e", NODE, str(page)], text=True, capture_output=True,
                         input=json.dumps([{"way": x[0], "data": base64.b64encode(x[1]).decode()} for x in good + bad]))
    assert run.returncode == 0, run.stderr[-2000:]
    answers = json.loads(run.stdout)
    for (way, m, want, uses), got in zip(good, answers):
        assert "refused" not in got, got
        assert base64.b64decode(got["file"]) == want
        assert got["input"] == hashlib.sha256(m).hexdigest() and got["output"] == hashlib.sha256(want).hexdigest()
        assert {r["name"]: r["uses"] for r in got["report"]} == uses and not got["same"]
    for got in answers[len(good):]:
        assert "refused" in got, got.get("output")
    print(f"{len(good)} modules converted to the same bytes, {len(bad)} unusable files refused")
    for text in sorted({a["refused"] for a in answers[len(good):]}):
        print("  ", text)


if __name__ == "__main__":
    main()
