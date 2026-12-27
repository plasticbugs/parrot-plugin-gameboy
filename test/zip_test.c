// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart contributors
//
// zip_test.c DIR [N] -- src/gbzip.c with the zips mkzip.py made in DIR, then
// with N spoiled copies of each small one: whatever is wrong with it, it
// must end, and never write more than the size it gave
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gbzip.h"

static uint8_t *file, *got, *want;
static size_t size, want_n, got_n;
static uint32_t limit, ticks, gap_max, since;
static uint32_t reads, unread;              // sectors read; the one that fails (0: none)
uint32_t fs_lba(fs_t *fs, uint32_t k) { (void)fs; return (size_t)k * 512 < size ? k + 1 : 0; }
static bool rd(uint32_t lba, uint8_t *to) {
    const size_t at = (size_t)(lba - 1) * 512, n = size - at < 512 ? size - at : 512;
    if (++reads == unread) return false;
    memset(to, 0xAA, 512);
    memcpy(to, file + at, n);
    return true;
}
static void tick(void) { ticks++; since = 0; }
static void out(uint32_t at, const uint8_t *p, uint32_t n) {
    if (at != got_n || n > 512 || at + n > limit || (n < 512 && at + n != limit) || ((uintptr_t)p & 3)) abort();
    memcpy(got + at, p, n);
    got_n += n;
    since += n;
    if (since > gap_max) gap_max = since;
}
static fs_t fs;
static uint8_t sector[512], win[GBZIP_WIN] __attribute__((aligned(4)));
static uint16_t room[GBZIP_ROOM / 2];

static int unpack(void) {
    gbzip_t z;
    int r = gbzip_find(&fs, sector, size, &z, tick);
    got_n = 0;
    if (r) return r;
    if (z.size < GBZIP_MIN || z.size > GBZIP_MAX) abort();
    limit = z.size;
    return gbzip_unpack(&z, room, win, out, tick);
}
static uint8_t *load(const char *dir, const char *name, const char *ext, size_t *n) {
    char path[1000];
    snprintf(path, sizeof path, "%s/%s.%s", dir, name, ext);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    rewind(f);
    uint8_t *b = malloc(*n + 1);
    if (fread(b, 1, *n, f) != *n) exit(2);
    fclose(f);
    return b;
}

int main(int argc, char **argv) {
    static const char *const say[] = {"OK", "CARD", "NONE", "BAD", "LOCKED", "METHOD", "BIG"};
    char path[1000], name[100], expect[20];
    int bad = 0, zips = 0, spoiled = 0, passed = 0;
    const int n = argc > 2 ? atoi(argv[2]) : 0;
    if (argc < 2) return 2;
    fs.read = rd;
    got = malloc(GBZIP_MAX);
    snprintf(path, sizeof path, "%s/list.txt", argv[1]);
    FILE *l = fopen(path, "r");
    while (l && fscanf(l, "%99s %19s", name, expect) == 2) {
        file = load(argv[1], name, "zip", &size);
        want = load(argv[1], name, "want", &want_n);
        zips++;
        reads = 0;
        const int r = unpack();
        const bool same = !want || (got_n == want_n && !memcmp(got, want, want_n));
        if (strcmp(say[r], expect) || (!r && !want) || !same) bad++, printf("FAILED: %s.zip: %s, not %s%s\n", name, say[r], expect, same ? "" : ", other bytes");
        for (uint32_t of = reads, i = 1; !r && i <= 5; i++) {   // a card error, early or late
            reads = 0, unread = i == 5 ? of : 1 + of * i / 5;
            if (unpack() != GBZIP_CARD) bad++, printf("FAILED: %s.zip: a card error isn't seen\n", name);
            unread = 0;
        }
        srand((unsigned)zips);
        for (int k = 0; k < n && size > 100 && size < 70000; k++) {
            // a byte or two wrong, half the time in the directory at the end
            const size_t a = k & 1 ? size - 1 - (size_t)rand() % 100 : (size_t)rand() % size, b = (size_t)rand() % size;
            const uint8_t x = file[a], y = file[b];
            file[a] = (uint8_t)rand();
            if (k & 2) file[b] ^= (uint8_t)(1 << (k >> 2 & 7));
            spoiled++;
            if (unpack() == GBZIP_OK) {     // right all the same (a date, say): then it's the same game, or another in the zip
                passed++;
                if (want && got_n == want_n && memcmp(got, want, want_n)) bad++, printf("FAILED: %s.zip, spoiled: wrong bytes taken\n", name);
            }
            file[b] = y, file[a] = x;
        }
        free(file), free(want);
    }
    if (!zips) return printf("zip: no zips in %s\n", argv[1]), 1;
    if (gap_max > 512) bad++, printf("FAILED: %u bytes without a tick\n", gap_max);
    if (!bad) printf("zip: all %d right, and %d spoiled ones (%d still good)\n", zips, spoiled, passed);
    return bad != 0;
}
