#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Parrot Cart contributors
"""mkrom.py OUT.gb SIZE [SEED] -- a Game Boy ROM of our own, 32K to 8M (a
power of two), for the tests. It shows 64 bytes of a new bank in each frame
and counts frames in its battery RAM."""
import random, sys


def rom(size, seed=1, burst=False):
    r = random.Random(seed)
    b = bytearray()
    while len(b) < size:                    # data that packs to about half, as games' does
        k = r.randrange(4)
        n = r.randrange(16, 400)
        if k == 0:
            b += r.randbytes(n)
        elif k == 1 and len(b) > 40000:     # (the same again, up to 32K back)
            at = len(b) - r.randrange(n, 32769)
            b += b[at:at + n]
        elif k == 2:
            b += bytes([r.randrange(256)]) * n
        else:
            b += bytes(r.choice(b"\0\xff\x3c\x7e\x18\x81") for _ in range(n))
    del b[size:]
    b[:0x150] = bytes(0x150)
    code = bytes.fromhex(
        "f3 31feff 3e0a ea0000 3e91e040 3ee4e047 0601"      # RAM on, LCD on, b = the bank
        "210098 7d 22 7c fe9c 20f9"                         # the map: every tile
        "f044 fe90 20fa"                                    # wait for line 144
        "78 ea0020 cb3f e601 ea0030"                        # the bank (MBC5)
        "78 e63f 1e00 cb3f cb1b cb3f cb1b f680 57 210040 0e40"
        "2a 12 13 0d 20fa"                                  # 64 bytes of it, to its tiles
        "2100a0" + ("78 fe20 3001" if burst else "") + "34 04"   # count in the RAM (burst: 32 frames in 256)
        "f044 fe90 28fa")
    code += bytes([0x18, (0x100 + code.index(bytes.fromhex("f044fe9020fa")) - len(code) - 2) & 0xff])
    b[0x150:0x150 + len(code)] = code
    b[0x100:0x104] = bytes.fromhex("00c35001")
    b[0x134:0x13d] = b"ZIP TEST%d" % (seed % 10)
    b[0x147], b[0x148], b[0x149] = 0x1b, (size >> 15).bit_length() - 1, 2   # MBC5, RAM, battery
    x = 0
    for c in b[0x134:0x14d]:
        x = (x - c - 1) & 0xff
    b[0x14d] = x
    return bytes(b)


if __name__ == "__main__":
    open(sys.argv[1], "wb").write(rom(int(sys.argv[2], 0), int(sys.argv[3]) if len(sys.argv) > 3 else 1))
