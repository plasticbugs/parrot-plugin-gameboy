// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart contributors
//
// gbzip.c -- see gbzip.h.
#include "gbzip.h"

static fs_t *fs;
static uint8_t *sec;                    // sector k of the file
static uint32_t k, size;
static int why;                         // what went wrong (GBZIP_OK: nothing yet)
static void (*tick)(void);

static int byte(uint32_t at) {
    if (why) return 0;
    if (at >= size) {
        why = GBZIP_BAD;
        return 0;
    }
    if (at / 512 != k) {
        k = at / 512;
        const uint32_t lba = fs_lba(fs, k);
        if (!lba || !fs->read(lba, sec)) {
            why = GBZIP_CARD;
            return 0;
        }
        if (tick) tick();
    }
    return sec[at % 512];
}
static uint32_t get(uint32_t at, int n) {   // n bytes, the low one first
    uint32_t v = 0;
    for (int i = 0; i < n; i++) v |= (uint32_t)byte(at + (uint32_t)i) << 8 * i;
    return v;
}

// a name in the zip, n bytes: a .gb or .gbc, and not what a Mac adds
// (__MACOSX/..., ._Game.gb)
static bool is_game(uint32_t at, uint32_t n) {
    static const char mac[] = "__MACOSX/";
    uint32_t base = at, m = 0;
    char e[4] = {0};                        // the last four, in lower case
    for (uint32_t i = 0; i < n && !why; i++) {
        const char c = (char)byte(at + i);
        if (m == i && m < 9 && c == mac[m]) m++;
        if (c == '/' || c == '\\') base = at + i + 1;
        e[0] = e[1], e[1] = e[2], e[2] = e[3];
        e[3] = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
    }
    const uint32_t len = at + n - base;     // (a folder's is 0: its name ends in /)
    const bool gb = e[1] == '.' && e[2] == 'g' && e[3] == 'b', gbc = e[0] == '.' && e[1] == 'g' && e[2] == 'b' && e[3] == 'c';
    return m != 9 && ((gb && len > 3) || (gbc && len > 4)) && get(base, 2) != 0x5f2e;   // "._"
}

// a zip64 zip's 64-bit numbers for the 32-bit ones that are all ones, in the
// entry's extra field, in this order
static void big_numbers(uint32_t at, uint32_t end, uint32_t *const v[3]) {
    while (at + 4 <= end && !why) {
        const uint32_t id = get(at, 2), n = get(at + 2, 2);
        at += 4;
        if (id == 1) {
            for (int i = 0; i < 3; i++) {
                if (*v[i] != 0xffffffffu) continue;
                if (at + 8 > end) return;
                if (!get(at + 4, 4)) *v[i] = get(at, 4);   // (else over 4 GB: too big as it is)
                at += 8;
            }
            return;
        }
        at += n;
    }
}

int gbzip_find(fs_t *f, uint8_t *sector, uint64_t bytes, gbzip_t *z, void (*tick_)(void)) {
    fs = f, sec = sector, k = ~0u, why = GBZIP_OK, tick = tick_;
    size = (uint32_t)bytes;
    if (bytes > 0xffffffffu) return GBZIP_METHOD;
    if (size < 22) return GBZIP_BAD;
    // the end record, with a comment after it, or not
    uint32_t end = size - 22, dir = 0, left = 0;
    const uint32_t stop = end > 0xffff ? end - 0xffff : 0;
    for (;; end--) {
        if (byte(end) == 'P' && get(end, 4) == 0x06054b50 && end + 22 + get(end + 20, 2) <= size) {
            left = get(end + 10, 2), dir = get(end + 16, 4);
            if ((left == 0xffff || dir == 0xffffffffu) && end >= 20 && get(end - 20, 4) == 0x07064b50) {
                const uint32_t e64 = get(end - 12, 4);     // zip64's own end record
                if (get(e64, 4) == 0x06064b50 && !get(e64 + 52, 4)) left = get(e64 + 32, 4), dir = get(e64 + 48, 4);
            }
            if (why || !left || (dir < end && get(dir, 4) == 0x02014b50)) break;
        }
        if (why || end == stop) return why ? why : GBZIP_BAD;
    }
    int result = GBZIP_NONE;                // or the first game's trouble, if none can be played
    for (uint32_t at = dir; left && !why; left--) {
        if (get(at, 4) != 0x02014b50) return why ? why : GBZIP_BAD;
        const uint32_t name = get(at + 28, 2), extra = get(at + 30, 2), next = at + 46 + name + extra + get(at + 32, 2);
        if (why || next > end) return why ? why : GBZIP_BAD;
        if (is_game(at + 46, name)) {
            const uint32_t flags = get(at + 8, 2), how = get(at + 10, 2);
            uint32_t local = get(at + 42, 4);
            *z = (gbzip_t){.crc = get(at + 16, 4), .packed = get(at + 20, 4), .size = get(at + 24, 4), .deflated = how == 8};
            big_numbers(at + 46 + name, at + 46 + name + extra, (uint32_t *const[3]){&z->size, &z->packed, &local});
            int r = GBZIP_OK;
            if (z->size > GBZIP_MAX) r = GBZIP_BIG;
            else if (z->size < GBZIP_MIN) r = GBZIP_NONE;
            else if (flags & 1) r = GBZIP_LOCKED;
            else if (how && how != 8) r = GBZIP_METHOD;
            else if (local >= dir || get(local, 4) != 0x04034b50) r = GBZIP_BAD;
            else {
                z->at = local + 30 + get(local + 26, 2) + get(local + 28, 2);
                if (z->at > dir || z->packed > dir - z->at || (!how && z->packed != z->size)) r = GBZIP_BAD;
            }
            if (why || !r) break;
            if (result == GBZIP_NONE) result = r;
        }
        at = next;
        if (left == 1) return why ? why : result;
    }
    return why ? why : left ? GBZIP_OK : result;
}

// ---- unpacking --------------------------------------------------------------------------
static uint32_t in, in_end;                 // the next packed byte, in the zip, and past the last
static uint32_t held;                       // bits read and not used: n_held of them
static int n_held;
static uint8_t *win;                        // the last 32K unpacked, by at % 32K
static uint32_t done, want, crc;            // bytes unpacked, of how many
static void (*out)(uint32_t at, const uint8_t *p, uint32_t n);

static void give(uint32_t at, uint32_t n) { // n bytes from at (512, or fewer at the end), unpacked: out
    static const uint32_t t[16] = {0, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
                                   0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c};
    const uint8_t *const p = win + at % GBZIP_WIN;
    uint32_t c = crc;
    for (uint32_t i = 0; i < n; i++) {
        c ^= p[i];
        c = c >> 4 ^ t[c & 15];
        c = c >> 4 ^ t[c & 15];
    }
    crc = c;
    out(at, p, n);
    if (tick) tick();
}
static void put(uint8_t v) {                // (never past `want`: the callers see to it)
    win[done++ % GBZIP_WIN] = v;
    if (!(done % 512)) give(done - 512, 512);
}
// ---- deflate (RFC 1951) ---
// A code is known by how many symbols have each length, and the symbols in
// order. Its short ones, nearly all of what's read, are in a table too, by
// the next 9 bits: the symbol << 4 and its length (0: a longer one, which is
// read a bit at a time).
#define QUICK 9
typedef struct { uint16_t count[16], symbol[288], quick[1 << QUICK]; } code_t;
typedef struct { code_t sym, dist; uint8_t length[320]; } room_t;
_Static_assert(sizeof(room_t) <= GBZIP_ROOM, "GBZIP_ROOM");

// The bits come in ahead of their use, 25 or more of them; past the end
// they're 0, and using one of those is what's wrong (n_held < 0).
static inline void fill(void) {
    while (n_held <= 24 && in < in_end) {
        const uint32_t v = in / 512 == k ? sec[in % 512] : (uint32_t)byte(in);
        in++;
        held |= v << n_held;
        n_held += 8;
    }
}
static inline void use(int n) {
    held >>= n;
    n_held -= n;
    if (n_held < 0 && !why) why = GBZIP_BAD;
}
static uint32_t bits(int n) {               // 16 at most
    if (n_held < n) fill();
    const uint32_t v = held & ((1u << n) - 1);
    use(n);
    return v;
}
static unsigned symbol(const code_t *c) {
    if (n_held < 15) fill();
    const unsigned q = c->quick[held & ((1 << QUICK) - 1)];
    if (q) {
        use((int)(q & 15));
        return q >> 4;
    }
    int code = 0, first = 0, at = 0;
    for (int len = 1; len < 16; len++) {
        code |= (int)(held >> (len - 1) & 1);
        const int n = c->count[len];
        if (code - n < first) {
            use(len);
            return c->symbol[at + code - first];
        }
        at += n;
        first = (first + n) << 1;
        code <<= 1;
    }
    if (!why) why = GBZIP_BAD;
    return 256;
}
static void code_from(code_t *c, const uint8_t *length, unsigned n) {
    uint16_t at[16];
    int left = 1;
    for (int l = 0; l < 16; l++) c->count[l] = 0;
    for (unsigned s = 0; s < n; s++) c->count[length[s]]++;
    at[1] = 0;
    for (int l = 1; l < 16; l++) {
        left = left * 2 - c->count[l];
        if (left < 0) {                     // (more codes than there can be)
            if (!why) why = GBZIP_BAD;
            return;
        }
        if (l < 15) at[l + 1] = (uint16_t)(at[l] + c->count[l]);
    }
    for (unsigned s = 0; s < n; s++)
        if (length[s]) c->symbol[at[length[s]]++] = (uint16_t)s;
    for (unsigned i = 0; i < 1 << QUICK; i++) c->quick[i] = 0;
    unsigned code = 0, i = 0;
    for (unsigned l = 1; l <= QUICK; l++, code <<= 1)
        for (unsigned m = c->count[l]; m; m--, code++) {
            unsigned q = 0;                 // (a code's first bit is the lowest)
            for (unsigned b = 0; b < l; b++) q |= (code >> b & 1) << (l - 1 - b);
            for (const uint16_t v = (uint16_t)(c->symbol[i++] << 4 | l); q < 1 << QUICK; q += 1u << l) c->quick[q] = v;
        }
}

static bool inflate(room_t *r) {            // false: it isn't deflate (or `why` says)
    for (bool last = false; !last && !why;) {
        last = bits(1);
        const uint32_t kind = bits(2);
        if (kind == 0) {
            use(n_held & 7);                // (what's left of the byte)
            uint32_t n = bits(16);
            if ((n ^ bits(16)) != 0xffff || n > want - done) return false;
            while (n-- && !why) put((uint8_t)bits(8));
            continue;
        }
        if (kind == 3) return false;
        unsigned nsym = 288, ndist = 30;
        if (kind == 1) {
            for (unsigned s = 0; s < 318; s++) r->length[s] = s < 144 ? 8 : s < 256 ? 9 : s < 280 ? 7 : s < 288 ? 8 : 5;
        } else {
            static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            nsym = bits(5) + 257, ndist = bits(5) + 1;
            const unsigned n = bits(4) + 4;
            if (nsym > 286 || ndist > 30) return false;
            for (unsigned s = 0; s < 19; s++) r->length[order[s]] = s < n ? (uint8_t)bits(3) : 0;
            code_from(&r->sym, r->length, 19);
            for (unsigned s = 0; s < nsym + ndist && !why;) {
                const unsigned v = symbol(&r->sym);
                if (v < 16) {
                    r->length[s++] = (uint8_t)v;
                    continue;
                }
                const uint8_t again = v == 16 && s ? r->length[s - 1] : 0;
                unsigned times = v == 16 ? 3 + bits(2) : v == 17 ? 3 + bits(3) : 11 + bits(7);
                if ((v == 16 && !s) || s + times > nsym + ndist) return false;
                while (times--) r->length[s++] = again;
            }
        }
        if (why) return false;
        code_from(&r->sym, r->length, nsym);
        code_from(&r->dist, r->length + nsym, ndist);
        while (!why) {
            unsigned v = symbol(&r->sym);
            if (v == 256) break;
            if (v < 256) {
                if (done == want) return false;
                put((uint8_t)v);
                continue;
            }
            v -= 257;
            if (v > 28) return false;
            int e = v < 8 || v == 28 ? 0 : (int)(v - 4) >> 2;
            uint32_t n = v == 28 ? 258 : v < 8 ? 3 + v : 3 + ((4 + (v & 3)) << e);
            n += bits(e);
            v = symbol(&r->dist);
            if (v > 29) return false;
            e = v < 4 ? 0 : (int)(v - 2) >> 1;
            uint32_t back = v < 4 ? 1 + v : 1 + ((2 + (v & 1)) << e);
            back += bits(e);
            if (why || back > done || n > want - done) return false;
            while (n) {                     // (as put() does, up to 512 bytes at once)
                uint32_t m = 512 - done % 512, from = done - back;
                if (m > n) m = n;
                uint8_t *const w = win, *o = w + done % GBZIP_WIN;
                done += m, n -= m;
                while (m--) *o++ = w[from++ % GBZIP_WIN];
                if (!(done % 512)) give(done - 512, 512);
            }
        }
    }
    return !why && done == want;
}

int gbzip_unpack(const gbzip_t *z, void *room, uint8_t *window,
                 void (*out_)(uint32_t at, const uint8_t *p, uint32_t n), void (*tick_)(void)) {
    in = z->at, in_end = z->at + z->packed, held = 0, n_held = 0;
    win = window, done = 0, want = z->size, crc = ~0u;
    out = out_, tick = tick_, why = GBZIP_OK;
    bool ok = true;
    if (z->deflated) ok = inflate(room);
    else while (done < want && !why) put((uint8_t)byte(in++));
    if (why) return why;
    if (!ok) return GBZIP_BAD;
    if (done % 512) give(done & ~511u, done % 512);
    return crc == ~z->crc ? GBZIP_OK : GBZIP_BAD;
}
