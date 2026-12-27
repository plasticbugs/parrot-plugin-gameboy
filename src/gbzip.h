// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart contributors
//
// gbzip.h -- a game in a .zip: the first .gb or .gbc in it that can be
// played. From the Atari 2600 plugin's a26zip.c, but the zip is read from
// the card as it's unpacked and the game comes out 512 bytes at a time, so
// neither has to be in memory whole: an 8 MB game fills the PSRAM.
//
// Plain C: test/zip_test.c runs it on a computer.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "../sdplayer/fsro.h"

#define GBZIP_MIN  0x8000u              // a game's size, unpacked
#define GBZIP_MAX  0x800000u
#define GBZIP_ROOM 3584                 // bytes to work in, 2-byte aligned
#define GBZIP_WIN  0x8000u              // and the last 32K unpacked, 4-byte aligned

enum { GBZIP_OK = 0,
       GBZIP_CARD,                      // the card didn't read
       GBZIP_NONE,                      // no .gb or .gbc in it
       GBZIP_BAD,                       // it isn't a whole zip, or the game didn't come out right
       GBZIP_LOCKED,                    // the game needs a password
       GBZIP_METHOD,                    // packed in a way this can't read
       GBZIP_BIG };                     // the game is over GBZIP_MAX

typedef struct {
    uint32_t at, packed, size, crc;     // where its bytes are in the zip, how many, and unpacked
    bool deflated;
} gbzip_t;

// The open file (fs_open), size bytes long: its game into z. sector: 512
// bytes, kept for gbzip_unpack. tick() is called for every sector read.
int gbzip_find(fs_t *fs, uint8_t *sector, uint64_t size, gbzip_t *z, void (*tick)(void));
// The game, unpacked: out() gets it in order, 512 bytes at a time (n is less
// only at the end; p is 4-byte aligned). tick() is called for every 512
// bytes read or unpacked. GBZIP_OK only if the size and the CRC-32 are right.
int gbzip_unpack(const gbzip_t *z, void *room, uint8_t *window,
                 void (*out)(uint32_t at, const uint8_t *p, uint32_t n), void (*tick)(void));
