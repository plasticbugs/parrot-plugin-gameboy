// flicker_test.c: what gbplay.c does with things a game shows on some frames
// only, on made-up pictures (no ROM). gbplay.c is included, so its insides
// can be called: draw_line() with a line's pixels as Peanut-GB gives them,
// and Peanut-GB's own __gb_draw_line() with sprites in OAM.
//   test/run.sh
#include <stdio.h>
#include <stdlib.h>

#include "src/gbplay.c"

static struct gb_s *g;
static int fails;
#define CHECK(ok, ...) do { if (!(ok)) { fails++; printf("FAILED: " __VA_ARGS__); printf("\n"); } } while (0)

static void start(void) {
    memset(g, 0, sizeof *g);
    memset(gbplay_shades, 0, sizeof gbplay_shades);
    memset(objs, 0, sizeof objs);
    memset(bg_was, 0, sizeof bg_was);
    memset(quiet, 0, sizeof quiet);
    gbp = g;
    held_init();
    blend_new = true;
    blended = bg_proof = bg_layers = 0;
    since_missed = 2;
    bg_near = 4;
    gbplay_blend = true;
    g->hram_io[IO_LCDC] = 0x93;
    g->hram_io[IO_BGP] = 0xE4;
}

static void frame_end(void) { frame_over(true); }

static uint8_t pic[GBCV_H][GBCV_W];                // a frame's pixels: a shade, | 0x80 a sprite's
static void frame(void) {
    for (int y = 0; y < GBCV_H; y++) {
        pgb_sprites_any = false;
        for (int x = 0; x < GBCV_W; x++) pgb_sprites_any |= pic[y][x] >= 0x20;
        draw_line(g, pic[y], (uint_fast8_t)y);
    }
    frame_end();
}
static int shown(int x, int y) { return gbplay_shades[y * GBCV_W + x] & 3; }
static void clear(uint8_t v) { memset(pic, v, sizeof pic); }
static void box(int x, int y, int w, int h, uint8_t v) {
    for (int r = y; r < y + h; r++)
        for (int c = x; c < x + w; c++)
            if (r >= 0 && r < GBCV_H && c >= 0 && c < GBCV_W) pic[r][c] = v;
}
static bool as_drawn(void) {
    for (int y = 0; y < GBCV_H; y++)
        for (int x = 0; x < GBCV_W; x++)
            if (shown(x, y) != (pic[y][x] & 3)) return false;
    return true;
}

// a sprite here in frame f of a turn of `turn` frames if bit f of `on` is set
static void turns(int turn, unsigned on, int want_on, int want_off) {
    start();
    for (int f = 0; f < 40; f++) {
        const bool here = on >> (f % turn) & 1;
        clear(0);
        if (here) box(41, 30, 8, 16, 0x83);
        frame();
        if (f < 12) continue;
        const int s = shown(44, 34);
        CHECK(s == (here ? want_on : want_off), "a sprite in frames %X of %d: shade %d at frame %d", on, turn, s, f);
        CHECK(shown(60, 34) == 0, "a pixel with no sprite changed");
    }
}

// no trail, at any speed: a box across, one up, and one with holes across.
// (One at a time: where two cross, a pixel can have a sprite in turns.)
static void moving(void) {
    for (int kind = 0; kind < 3; kind++)
        for (int v = 1; v < 12; v++) {
            start();
            for (int f = 0; f < 60; f++) {
                clear(1);
                if (kind == 0) box(-8 + f * v, 50, 8, 8, 0x83);
                if (kind == 1) box(40, 140 - f * v, 16, 16, 0x82);
                for (int i = 0; kind == 2 && i < 64; i++)
                    if ((i ^ i >> 3) & 1) box(-8 + f * v + i % 8, 80 + i / 8, 1, 1, 0x83);
                frame();
                CHECK(as_drawn(), "kind %d moving %d a frame left a trail at frame %d", kind, v, f);
            }
        }
}

// two maps in turns. layers: two pictures, else one drawn in both (its scroll
// moves on each frame)
static void maps(bool layers, bool scrolled) {
    start();
    for (int f = 0; f < 60; f++) {
        const int odd = f & 1;
        g->hram_io[IO_LCDC] = odd ? 0x9B : 0x93;
        g->hram_io[IO_SCY] = (uint8_t)(!layers ? f : scrolled ? (odd ? 100 : 20) + f / 4 : 0);
        clear(0);
        if (!layers) box(20, 100 - f, 30, 9, 3);
        else if (odd) box(20, 20, 30, 9, 3);
        else box(80, 20, 30, 9, 2);
        box(100, 90, 8, 8, 0x83);                  // a sprite, in every frame
        frame();
        if (f < 12) continue;
        if (!layers) { CHECK(as_drawn(), "a picture drawn in two maps was blended at frame %d", f); continue; }
        CHECK(shown(25, 24) == 2 && shown(85, 24) == 1 && shown(130, 24) == 0,
              "two backgrounds: %d %d at frame %d", shown(25, 24), shown(85, 24), f);
        CHECK(shown(103, 93) == 3, "the sprite in front of them: %d", shown(103, 93));
    }
}

// two backgrounds, once they are seen, with `miss` frames not drawn and then
// two that are, again and again: the second of the two has both, at any speed
// a game scrolls them
static void maps_missed(int miss, int speed, bool colour) {
    start();
    if (colour) {
        gbcv_init(&gbplay_enc, &gbcv_looks[GBCV_LOOK_COLOUR]);
        g->cgb.cgbMode = 1;
        pal_ok = false;
        g->cgb.fixPalette[2] = g->cgb.fixPalette[3] = g->cgb.fixPalette[33] = 0x7FFF;
    }
    int seen = 0;
    for (int f = 0; f < 600; f++) {
        const int odd = f & 1, k = f < 20 ? miss : (f - 20) % (miss + 2);
        g->hram_io[IO_LCDC] = odd ? 0x9B : 0x93;
        g->hram_io[IO_SCY] = (uint8_t)((odd ? 100 : 20) + f * speed / 2);
        if (k < miss) { frame_over(false); continue; }
        clear(0);
        if (odd) box(20, 20, 30, 9, 3);
        else box(80, 20, 30, 9, 2);
        box(100, 90, 8, 8, colour ? 33 : 0x83);    // a sprite, in every frame
        if (f % 2) box(60, 90, 8, 8, colour ? 33 : 0x83);    // and one in every other
        frame();
        if (f < 20 || k != miss + 1) continue;
        seen++;
        const int a = colour ? 14 : 2, b = colour ? 14 : 1, d = colour ? 15 : 3, m = colour ? 15 : 3;
        CHECK((gbplay_shades[24 * GBCV_W + 25] & m) == a && (gbplay_shades[24 * GBCV_W + 85] & m) == b,
              "two backgrounds, %d frames missed, speed %d: %d %d at frame %d", miss, speed, gbplay_shades[24 * GBCV_W + 25] & m, gbplay_shades[24 * GBCV_W + 85] & m, f);
        CHECK((gbplay_shades[93 * GBCV_W + 103] & m) == d, "a sprite in front of them, %d frames missed", miss);
        CHECK((gbplay_shades[93 * GBCV_W + 63] & m) == a, "a sprite in every other frame, %d frames missed: %d at frame %d", miss, gbplay_shades[93 * GBCV_W + 63] & m, f);
    }
    CHECK(seen > 100, "only %d pictures", seen);
}

// n sprites side by side on the same lines, the list turned by `by` each frame
static void ten(int n, int by, int want) {
    start();
    memset(&g->vram[VRAM_TILES_1], 0xFF, 16);      // tile 0: all shade 3
    g->display.lcd_draw_line = draw_line;
    for (int i = 0; i < 4; i++) g->display.sp_palette[i] = g->display.sp_palette[i + 4] = g->display.bg_palette[i] = (uint8_t)i;
    g->hram_io[IO_LCDC] = 0x82;                    // sprites alone
    for (int f = 0; f < 60; f++) {
        memset(g->oam, 0, sizeof g->oam);
        for (int i = 0; i < n; i++) {
            uint8_t *o = &g->oam[4 * ((i + f * by) % n)];
            o[0] = 16 + 40;
            o[1] = (uint8_t)(8 + 10 * (n - 1 - i));  // the first in the list the furthest right
        }
        for (int y = 0; y < GBCV_H; y++) { g->hram_io[IO_LY] = (uint8_t)y; __gb_draw_line(g); }
        frame_end();
        if (f < 12) continue;
        int seen = 0;
        for (int i = 0; i < n; i++) seen += shown(10 * i + 4, 44) == 3;
        CHECK(seen == want, "%d sprites on a line, turned by %d: %d of them shown at frame %d", n, by, seen, f);
        if (!by && n > 10) CHECK(shown(4, 44) == 0 && shown(10 * (n - 1) + 4, 44) == 3, "not the first ten in the list");
    }
}

static void off(void) {                            // keypad 6: as it is
    start();
    gbplay_blend = false;
    for (int f = 0; f < 30; f++) {
        clear(0);
        g->hram_io[IO_LCDC] = f & 1 ? 0x9B : 0x93;
        if (f & 1) box(10, 10, 20, 20, 0x83), box(50, 10, 20, 20, 2);
        frame();
        CHECK(as_drawn(), "switched off, but something was blended at frame %d", f);
    }
}

// noise, against the rules a pixel at a time
static void noise(void) {
    static uint8_t hist[GBCV_H][GBCV_W], own[GBCV_H][GBCV_W], pic_h[GBCV_H][GBCV_W];
    start();
    memset(hist, 0, sizeof hist);
    uint32_t r = 1;
    for (int f = 0; f < 300; f++) {
        for (int y = 0; y < GBCV_H; y++)
            for (int x = 0; x < GBCV_W; x++) {
                r = r * 1664525u + 1013904223u;
                const int turn = 1 + (x / 7 + y / 5) % 5;
                bool s = x % 11 < 6 && f % turn < 1 + y % 3;
                if (!(r >> 20 & 63)) s = !s;
                pic[y][x] = (uint8_t)((r >> 28 & 3) | (s ? 0x80 : 0));
            }
        frame();
        int bad = 0;
        for (int y = 0; y < GBCV_H; y++)
            for (int x = 0; x < GBCV_W; x++) {
                const int p = pic[y][x] & 3, s = pic[y][x] >> 7;
                if (!(x & 3))
                    for (int k = 0; k < 4; k++) {
                        const int now = pic[y][x + k] >> 7;
                        pic_h[y][x + k] = f ? (uint8_t)(hist[y][x + k] << 1 | now) : (uint8_t)(now * 255);
                    }
                const unsigned h = pic_h[y][x];
                unsigned all = 0;                  // the four, and those above them
                for (int k = 0; k < 4; k++) all |= pic_h[y][(x & ~3) + k] | (y ? pic_h[y - 1][(x & ~3) + k] : 0);
                hist[y][x] = (uint8_t)h;
                (void)s;
                int want = p, keep = p;
                if (((h & 15) == 5 || (h & 15) == 10) && !(all & 5 && all & 10)) want = (p + own[y][x] + 1) / 2;
                if (!(all & 1) && held[h >> 3] >> (h & 7) & 1) want = keep = own[y][x];
                own[y][x] = (uint8_t)keep;
                if (f && shown(x, y) != want) bad++;
            }
        CHECK(!bad, "noise: %d pixels unlike the rules at frame %d", bad, f);
    }
}

#if PEANUT_FULL_GBC_SUPPORT
static void colours(void) {                        // a Color game: a sprite in every other frame, over black
    start();
    gbcv_init(&gbplay_enc, &gbcv_looks[GBCV_LOOK_COLOUR]);
    g->cgb.cgbMode = 1;
    pal_ok = false;
    g->cgb.fixPalette[33] = 0x7FFF;                // white; the rest black
    for (int f = 0; f < 30; f++) {
        clear(0);
        if (f & 1) box(8, 8, 8, 8, 33);
        box(100, 8, 8, 8, 33);
        frame();
        if (f < 12) continue;
        const int c = gbplay_shades[10 * GBCV_W + 10] & 15, w = gbplay_shades[10 * GBCV_W + 102] & 15, b = gbplay_shades[0] & 15;
        CHECK(c == 14 && w == 15 && b == 1, "colours %d %d %d at frame %d", c, w, b, f);
    }
    gbcv_offer_colours(&gbplay_enc, gbplay_shades, 1);
    CHECK(gbplay_enc.latest[GBCV_COLS + 1][8] == 0xEE, "the encoder has %02X for grey", gbplay_enc.latest[GBCV_COLS + 1][8]);
}
#endif

int main(void) {
    g = calloc(1, sizeof *g);
    if (!g) return 2;
    turns(1, 1, 3, 3);              // always there
    turns(2, 1, 2, 2);              // every other frame: halfway, in both
    turns(3, 3, 3, 3);              // two of three, one of three, three of four: there
    turns(3, 1, 3, 3);
    turns(4, 7, 3, 3);
    turns(4, 3, 3, 0);              // two and two, and slower: it blinks
    turns(6, 7, 3, 0);
    turns(8, 15, 3, 0);
    moving();
    maps(true, true);
    maps(true, false);
    maps(false, false);
    for (int miss = 1; miss <= 2; miss++)
        for (int speed = 0; speed <= 4; speed++) {
            maps_missed(miss, speed, false);
#if PEANUT_FULL_GBC_SUPPORT
            maps_missed(miss, speed, true);
#endif
        }
    ten(10, 0, 10);
    ten(14, 0, 10);                 // always the same ten: as on the Game Boy
    ten(14, 4, 14);                 // in turns: all of them
    ten(12, 1, 12);
    off();
    noise();
#if PEANUT_FULL_GBC_SUPPORT
    colours();
#endif
    free(g);
    if (!fails) printf("flicker: all as it should be\n");
    return fails != 0;
}
