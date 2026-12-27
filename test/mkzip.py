#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Parrot Cart contributors
"""mkzip.py DIR [GAME.gb ...] -- zips for zip_test.c, with ROMs of our own
(mkrom.py) in them, or the games given. list.txt says what each should give:
NAME RESULT, and NAME.want is the game (from the Atari 2600 plugin's
mkzip.py)"""
import io, os, sys, zipfile, zlib
from mkrom import rom

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
listing = []
STORED, DEFLATED = zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED
text = b"A game of our own.\r\n" * 90


def save(name, data, result, want=None):
    open(f"{out}/{name}.zip", "wb").write(data)
    if result == "OK":
        open(f"{out}/{name}.want", "wb").write(want)
    listing.append(f"{name} {result}\n")


def pack(files, how=DEFLATED, level=6, comment=b"", stream=False, zip64=False):
    b = io.BytesIO()

    class Pipe(io.RawIOBase):               # can't seek: sizes after the data (data descriptors)
        def writable(self): return True
        def write(self, d): return b.write(d)

    with zipfile.ZipFile(Pipe() if stream else b, "w", how, compresslevel=level) as z:
        z.comment = comment
        for n, d in files:
            i = zipfile.ZipInfo(n, (2026, 12, 26, 0, 0, 0))
            i.compress_type = how
            with z.open(i, "w", force_zip64=zip64) as f:
                f.write(d)
    return b.getvalue()


def patch(b, at, v, n=4):
    b[at:at + n] = v.to_bytes(n, "little")


def deflated(data, level=9, strategy=0, wbits=-15):
    c = zlib.compressobj(level, zlib.DEFLATED, wbits, 9, strategy)
    return c.compress(data) + c.flush()


def raw(name, data, packed, how=8, flags=0, all64=False):   # a zip by hand
    n, crc = name.encode(), zlib.crc32(data)
    F = 0xffffffff
    s = lambda *a: b"".join(v.to_bytes(k, "little") for v, k in a)
    x = s((1, 2), (24, 2), (len(data), 8), (len(packed), 8), (0, 8)) if all64 else b""
    sizes = [(F, 4), (F, 4)] if all64 else [(len(packed), 4), (len(data), 4)]
    local = b"PK\3\4" + s((45, 2), (flags, 2), (how, 2), (0, 4), (crc, 4), *sizes, (len(n), 2), (len(x), 2)) + n + x + packed
    cd = b"PK\1\2" + s((45, 2), (45, 2), (flags, 2), (how, 2), (0, 4), (crc, 4), *sizes, (len(n), 2), (len(x), 2),
                       (0, 2), (0, 2), (0, 2), (0, 4), (F if all64 else 0, 4)) + n + x
    end = b""
    if all64:
        end = b"PK\6\6" + s((44, 8), (45, 2), (45, 2), (0, 4), (0, 4), (1, 8), (1, 8), (len(cd), 8), (len(local), 8))
        end += b"PK\6\7" + s((0, 4), (len(local) + len(cd), 8), (1, 4))
    tail = [(0xffff, 2), (0xffff, 2), (F, 4), (F, 4)] if all64 else [(1, 2), (1, 2), (len(cd), 4), (len(local), 4)]
    return local + cd + end + b"PK\5\6" + s((0, 2), (0, 2), *tail, (0, 2))


if len(sys.argv) > 2:                       # games: each one stored and at three levels, among junk
    for g, path in enumerate(sys.argv[2:]):
        data, name = open(path, "rb").read(), os.path.basename(path)
        for how, level in ((STORED, 0), (DEFLATED, 1), (DEFLATED, 6), (DEFLATED, 9)):
            save(f"g{g}-{level}", pack([("info.txt", text), ("ROMs/", b""), ("ROMs/" + name, data)], how, level), "OK", data)
else:
    a, b64 = rom(0x8000, 1), rom(0x10000, 2)
    save("plain", pack([("Test (World).gb", a)]), "OK", a)
    save("stored", pack([("test.gbc", a)], STORED), "OK", a)
    save("level1", pack([("test.gb", b64)], level=1), "OK", b64)
    save("level9", pack([("test.gb", b64)], level=9), "OK", b64)
    save("second", pack([("readme.txt", text), ("test.gb", a), ("other.gb", b64)]), "OK", a)
    save("comment", pack([("test.gb", a)], comment=b"PK\5\6? No, a comment. " * 60), "OK", a)
    save("longcomment", pack([("test.gb", a)], comment=b"x" * 65535), "OK", a)
    save("folder", pack([("games.gb/", b""), ("games.gb/a.b/test.gb", b64)]), "OK", b64)
    save("upper", pack([("TEST.GBC", a)]), "OK", a)
    save("mac", pack([("__MACOSX/", b""), ("__MACOSX/._test.gb", b64), ("._x.gb", b64), ("__MACOSX/y.gb", b64), ("test.gb", a)]), "OK", a)
    save("trailing", pack([("test.gb", a)]) + b"\0" * 700, "OK", a)
    save("stream", pack([("test.gb", b64)], stream=True), "OK", b64)
    save("streamstored", pack([("x.txt", text), ("test.gb", a)], STORED, stream=True), "OK", a)
    save("force64", pack([("test.gb", a)], zip64=True), "OK", a)
    save("all64", raw("test.gb", a, deflated(a), all64=True), "OK", a)
    save("fixed", raw("test.gb", a, deflated(a, strategy=zlib.Z_FIXED)), "OK", a)
    save("huffman", raw("test.gb", b64, deflated(b64, strategy=zlib.Z_HUFFMAN_ONLY)), "OK", b64)
    save("storedblocks", raw("test.gb", b64, deflated(b64, level=0)), "OK", b64)
    save("many", pack([(f"docs/{i}.txt", b"hi") for i in range(3000)] + [("z/test.gb", a)]), "OK", a)
    odd = a + b"\1\2\3"
    save("odd", pack([("test.gb", odd)]), "OK", odd)
    save("afterbad", pack([("tiny.gb", text), ("test.gb", a)]), "OK", a)
    for mb in (1, 2, 4, 8):
        m = rom(mb << 20, 10 + mb)
        save(f"m{mb}", pack([("big.gbc", m)]), "OK", m)
        save(f"m{mb}stored", pack([("big.gbc", m)], STORED), "OK", m)
    save("zeros", pack([("big.gb", bytes(8 << 20))]), "OK", bytes(8 << 20))
    save("none", pack([("readme.txt", text), ("test.nes", a), ("gb", a), (".gb", a)]), "NONE")
    save("empty", pack([]), "NONE")
    save("big", pack([("big.gb", bytes((8 << 20) + 1))]), "BIG")
    save("locked", raw("test.gb", a, deflated(a), flags=1), "LOCKED")
    save("deflate64", raw("test.gb", a, deflated(a), how=9), "METHOD")
    save("lzma", pack([("test.gb", a)], zipfile.ZIP_LZMA, None), "METHOD")
    save("bzip2", pack([("test.gb", a)], zipfile.ZIP_BZIP2), "METHOD")
    save("text", text, "BAD")
    save("gb", a, "BAD")
    save("short", b"PK\3\4", "BAD")
    p = pack([("test.gb", b64)])
    for n in (30, 1000, len(p) // 2, len(p) - 60, len(p) - 1):
        save(f"cut{n}", p[:n], "BAD")
    for how in (STORED, DEFLATED):
        d = bytearray(pack([("test.gb", b64)], how))
        d[len(d) // 2] ^= 4
        save(f"bit{how}", bytes(d), "BAD")
    d = bytearray(p)                        # the wrong CRC, and a size a byte out
    d[d.rindex(b"PK\1\2") + 16] ^= 1
    save("crc", bytes(d), "BAD")
    for by in (-1, 1):
        d = bytearray(p)
        patch(d, d.rindex(b"PK\1\2") + 24, len(b64) + by)
        save(f"size{by}", bytes(d), "BAD")
open(f"{out}/list.txt", "w").writelines(listing)
