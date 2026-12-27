// gb_host: the Game Boy plugin (gb.c, as it is) on the Mac. The cart's side
// is made up around it: a disk image as the card (fsro.c, the same writer),
// 8 MB as the PSRAM, the free RAM the cart build leaves, a clock that runs
// only as gb.c asks it the time (card reads and writes take time too), and
// the console, which takes each list gb.c publishes at the next TV frame and
// runs the last again when there's none.
//
//   gb_host card.img /gbc/game.gbc frames out_dir      (or a .zip)
//
// Every list published is played into a model VDP and checked against the
// encoder's copy of VRAM, and its time against the kernel's budgets; the
// lists the console runs (repeats too) go to out_dir/lists.bin, each
// game picture's checksum (with the cart RAM's) to out_dir/pictures.txt, the
// ROM as it was loaded to out_dir/rom, the last screen's VRAM to
// out_dir/vram.bin, and the console's VRAM after the lists must equal
// the model's (a list run twice changes nothing). The watchdog must never
// go unfed for its 4 s. After the last frame, RESET: gb.c's exit hook runs
// (the .sav's last changes), the image is written back, and the note the
// menu would show is printed.
//
// The script, in the environment (TV frames, inclusive):
//   EV="150-155:key=6;330-2000:joy=d,fire=1"  the console's report as read
//              (low = pressed: joy N E S W in bits 0-3, fire bit 0 left /
//              1 right, key the keypad's code: 6 #, 9 *, 5 '7', B '9')
//   PAD0="from-to:hex;..."   pad 0 plugged in, holding gamepad.h's buttons
//   CARD_OUT="from-to"       the card out of the slot
//   NOPSRAM=1                no PSRAM answers
//   CLOCK=us                 the clock starts here (32 bits of it are seen)
// Exit status: 3 if a check failed.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cvframes.h"
#include "cvpad.h"
#include "cvpsram.h"
#include "cvsd.h"
#include "gbplay.h"
#include "hardware/watchdog.h"

#ifndef FREE_BYTES
#define FREE_BYTES (0x2007EC00u - 0x200623F0u)   // the cart build's (plugin.sh reads it from gb.elf)
#endif
uint8_t __bss_end__[FREE_BYTES];
#define GB_FREE_END (__bss_end__ + FREE_BYTES)
uint8_t host_psram[CVPSRAM_SIZE];

#define main gb_main
#include "../src/gb.c"
#undef main

// ---- the script --------------------------------------------------------------------
typedef struct { uint32_t from, to; int what; uint32_t v; } ev_t;   // what: 0 joy 1 fire 2 key 3 pad 4 card out
static ev_t evs[256];
static int nev;
static bool pad_plugged;

static void parse(const char *s, int what_default) {
    while (s && *s && nev < 256) {
        unsigned a, b;
        int n = 0;
        if (sscanf(s, "%u-%u:%n", &a, &b, &n) < 2) break;
        s += n;
        for (;;) {                               // name=hex, ... (or just hex for PAD0)
            ev_t e = {a, b, what_default, 0};
            char nm[8] = "";
            unsigned v;
            if (what_default < 0) {
                if (sscanf(s, "%7[a-z]=%x%n", nm, &v, &n) < 2) break;
                e.what = !strcmp(nm, "joy") ? 0 : !strcmp(nm, "fire") ? 1 : 2;
            } else if (what_default == 3) {
                if (sscanf(s, "%x%n", &v, &n) < 1) break;
            } else { v = 1; n = 0; }
            e.v = v;
            evs[nev++] = e;
            s += n;
            if (*s != ',') break;
            s++;
        }
        while (*s && *s != ';') s++;
        if (*s == ';') s++;
    }
}

static uint32_t tv;                              // TV frames the console has started
static uint8_t rep[3];
static uint32_t pad_buttons;
static bool card_out;

static void script(void) {
    rep[0] = 0xF; rep[1] = 0x3; rep[2] = 0xF;
    pad_buttons = 0;
    card_out = false;
    for (int i = 0; i < nev; i++) {
        const ev_t *e = &evs[i];
        if (tv < e->from || tv > e->to) continue;
        if (e->what <= 2) rep[e->what] = (uint8_t)e->v;
        else if (e->what == 3) pad_buttons |= e->v;
        else card_out = true;
    }
}

// ---- the VDP, twice: lists as published (checked against the encoder), and
// as the console runs them -----------------------------------------------------------
enum { C_START = 480, C_RUN_VB = 106, C_BYTE_VB = 23, C_RUN_ACT = 106, C_BYTE_ACT = 31,
       C_PSG = 75, C_PSG_BYTE = 52, C_REG = 114, C_END_VB = 54, C_END = 52,
       VB_LIMIT = 70 * 228 - 600, LIST_LIMIT = 262 * 228 - 1200 };
typedef struct { uint8_t vram[0x4000], reg[8]; } vdp_t;
static vdp_t chk_vdp, con_vdp;
static struct {
    uint32_t lists, bad_lists, vram_diff, index_bad, con_diff, over_vb, over_all, t_vb_max, t_max, wd_fired;
} chk;

static bool play_list(vdp_t *v, const uint8_t *l, size_t n, bool timed) {
    size_t i = 0;
    bool vb = true;
    uint32_t t = C_START, t_vb = 0;
    for (;;) {
        if (i >= n) return false;
        uint8_t c = l[i++];
        if (c == 0) {
            if (vb) { vb = false; t += C_END_VB; t_vb = t; continue; }
            t += C_END;
            break;
        }
        if (c == 1) {
            if (i + 3 > n) return false;
            uint16_t a = (uint16_t)(l[i] | (l[i + 1] & 0x3F) << 8);
            if ((l[i + 1] & 0xC0) != 0x40) return false;
            int k = l[i + 2];
            if (i + 3 + (size_t)k > n) return false;
            for (int j = 0; j < k; j++) v->vram[(a + j) & 0x3FFF] = l[i + 3 + j];
            i += 3 + (size_t)k;
            t += vb ? C_RUN_VB + k * C_BYTE_VB : C_RUN_ACT + k * C_BYTE_ACT;
        } else if (c == 2) {
            if (i + 1 > n) return false;
            int k = l[i];
            i += 1 + (size_t)k;
            t += C_PSG + C_PSG_BYTE * k;
        } else if (c == 3) {
            if (i + 2 > n || !(l[i + 1] & 0x80)) return false;
            v->reg[l[i + 1] & 7] = l[i];
            i += 2;
            t += C_REG;
        } else return false;
    }
    if (i != n) return false;
    if (timed) {
        if (t_vb > chk.t_vb_max) chk.t_vb_max = t_vb;
        if (t > chk.t_max) chk.t_max = t;
        if (t_vb > VB_LIMIT) chk.over_vb++;
        if (t > LIST_LIMIT) chk.over_all++;
    }
    return true;
}

static void check_vram(void) {
    const gbcv_enc_t *e = &gbplay_enc;
    const uint8_t *vram = chk_vdp.vram;
    bool diff = memcmp(vram + 0x1800, e->vram_names, 768) != 0;
    for (int t = 0; t < 3 && !diff; t++)
        for (int s = 0; s < 256 && !diff; s++)
            diff = memcmp(vram + t * 0x800 + s * 8, e->pat[t][s], 8) || memcmp(vram + 0x2000 + t * 0x800 + s * 8, e->pat[t][s] + 8, 8);
    if (diff && !chk.vram_diff) printf("FIRST VRAM DIFF at TV frame %u\n", tv);
    if (diff) chk.vram_diff++;
    if (!e->has_target && gbcv_check_index(e)) chk.index_bad++;
}

// ---- the console --------------------------------------------------------------------
#define TV_US 16688u                             // 262 x 228 T at 3.579545 MHz, near enough
static uint64_t vnow, next_tv;
static uint8_t pub[GBCV_LIST_MAX], last[GBCV_LIST_MAX];
static size_t pub_n, last_n;
static bool ready, finishing, reset_due;
static FILE *lists_out, *pictures;
static const char *out_dir;
static uint32_t frames;
static void finish(void);

static void console_frame(void) {
    static uint32_t was;
    tv++;
    if (sav_writes != was) printf("the .sav written by TV frame %u\n", tv);
    was = sav_writes;
    if (ready) { memcpy(last, pub, pub_n); last_n = pub_n; ready = false; }
    static const uint8_t empty[2] = {0, 0};
    const uint8_t *l = last_n ? last : empty;
    size_t n = last_n ? last_n : 2;
    play_list(&con_vdp, l, n, false);
    uint8_t h[2] = {(uint8_t)n, (uint8_t)(n >> 8)};
    fwrite(h, 1, 2, lists_out);
    fwrite(l, 1, n, lists_out);
    if (!ready && memcmp(&con_vdp, &chk_vdp, sizeof con_vdp)) chk.con_diff++;
    script();
    if (tv >= frames) reset_due = true;          // RESET: cvf_task goes back, between frames, as on the cart
}

uint32_t time_us_32(void) {
    vnow += 10;
    if (!finishing)
        while (vnow >= next_tv) { next_tv += TV_US; console_frame(); }
    return (uint32_t)vnow;
}

static host_watchdog_t wd;
host_watchdog_t *watchdog_hw = &wd;
static uint64_t fed, wd_us;
void watchdog_update(void) {
    if (wd.ctrl && vnow - fed > wd_us && !chk.wd_fired++) printf("FAIL: the watchdog would have fired by TV frame %u\n", tv);
    fed = vnow;
}
void watchdog_enable(uint32_t ms, bool p) { (void)p; wd.ctrl = 1; wd_us = ms * 1000ull; fed = vnow; }

// ---- cvframes.h ---------------------------------------------------------------------
static cvl_t blk;
static void (*exit_fn)(void);
static char note_reset[33], note_block[33];
void cvf_start(const cvf_config_t *c) { (void)c; }
void cvf_task(uint32_t now) { (void)now; if (reset_due) finish(); }
void cvf_note(const char *s) { memset(note_reset, 0, sizeof note_reset); if (s) strncpy(note_reset, s, 32); }
void cvf_note_now(void) { memcpy(note_block, note_reset, sizeof note_block); blk.magic = CVL_RETURN; }
void cvf_on_exit(void (*fn)(void)) { exit_fn = fn; }
void cvf_menu_now(void) { printf("cvf_menu_now\n"); exit(3); }
uint32_t cvf_frames(void) { time_us_32(); return tv; }
void cvf_input(uint8_t *joy, uint8_t *fire, uint8_t *key) { *joy = rep[0]; *fire = rep[1]; *key = rep[2]; }
bool cvf_waiting(void) { return ready; }
bool cvf_console_on(void) { return true; }
const cvl_t *cvf_launch(void) { return blk.magic == CVL_LAUNCH ? &blk : NULL; }

bool cvf_publish(const uint8_t *l, size_t n) {
    if (ready || n > sizeof pub) return false;
    memcpy(pub, l, n);
    pub_n = n;
    ready = true;
    chk.lists++;
    if (!play_list(&chk_vdp, l, n, true)) chk.bad_lists++;
    check_vram();
    if (playing) {
        uint32_t h = 2166136261u;
        for (size_t i = 0; i < sizeof gbplay_shades; i++) h = (h ^ (gbplay_shades[i] & 15)) * 16777619u;
        for (size_t i = 0; i < sizeof cart_ram; i++) h = (h ^ cart_ram[i]) * 16777619u;
        fprintf(pictures, "%u %08x\n", seen_frames - f0, h);
    }
    return true;
}

// ---- cvpad.h ------------------------------------------------------------------------
void cvpad_init(void) {}
void cvpad_task(void) {}
bool cvpad_get(int n, gamepad_t *p) {
    if (n != 0 || !pad_plugged) return false;
    memset(p, 0, sizeof *p);
    p->buttons = pad_buttons;
    return true;
}
int cvpad_count(void) { return pad_plugged; }
const char *cvpad_kind(int n) { return n == 0 && pad_plugged ? "TEST PAD" : NULL; }
uint32_t cvpad_dirs(const gamepad_t *p) { return p->buttons & (GP_UP | GP_DOWN | GP_LEFT | GP_RIGHT); }

// ---- cvsd.h: the image --------------------------------------------------------------
static uint8_t *img;
static size_t img_size;
static cvsd_info_t info;
static uint32_t reads, writes;
bool cvsd_card_in(void) { return !card_out; }
bool cvsd_init(void) { return !card_out; }
bool cvsd_read(uint32_t lba, uint8_t *buf) {
    vnow += 250;
    if (card_out || (uint64_t)lba * 512 + 512 > img_size) return false;
    memcpy(buf, img + (size_t)lba * 512, 512);
    reads++;
    return true;
}
bool cvsd_write(uint32_t lba, const uint8_t *buf) {
    vnow += 1000;
    if (card_out || (uint64_t)lba * 512 + 512 > img_size) return false;
    memcpy(img + (size_t)lba * 512, buf, 512);
    writes++;
    return true;
}
const cvsd_info_t *cvsd_info(void) { return &info; }
int cvsd_open_launched(fs_t *f, const cvl_t *b, bool writable, fs_file_t *out) {
    cvsd_launched_file(b, out);
    if (!b->path[0]) return FS_ENOFILE;
    if (!cvsd_card_in() || !cvsd_init()) return FS_EIO;
    int r = fs_mount(f, cvsd_read);
    if (r != FS_OK) return r;
    if (writable) fs_set_writer(f, cvsd_write);
    return fs_open(f, out);
}

static bool no_psram;
bool cvpsram_init(void) { return !no_psram; }
const uint8_t *cvpsram_id(void) { static const uint8_t id[8] = {0x0D, 0x5D}; return id; }

// ---- the run ------------------------------------------------------------------------
static const char *img_path;

static void finish(void) {
    finishing = true;
    fclose(lists_out);
    fclose(pictures);
    char p[600];
    snprintf(p, sizeof p, "%s/vram.bin", out_dir);
    FILE *f = fopen(p, "wb");
    if (!f || fwrite(con_vdp.vram, 1, sizeof con_vdp.vram, f) != sizeof con_vdp.vram) exit(2);
    fclose(f);
    if (playing) {
        snprintf(p, sizeof p, "%s/rom", out_dir);
        f = fopen(p, "wb");
        if (!f || fwrite(rom, 1, rom_n, f) != rom_n) exit(2);
        fclose(f);
    }
    printf("RESET at TV frame %u\n", tv);
    const uint32_t before = sav_writes;
    if (exit_fn) exit_fn();
    if (sav_writes != before) printf("the .sav written on the way out\n");
    if (sav_writes && card_here && fs_open(&fs, &sav_file) == FS_OK) {   // the card has what the game has
        uint32_t k = 0;
        for (; k < sav_ram / 512; k++) {
            gbplay_sav_get(k, sav_buf);
            if (memcmp(img + (size_t)fs_lba(&fs, k) * 512, sav_buf, 512)) break;
        }
        printf("the .sav on the card is %s\n", k == sav_ram / 512 ? "the game's" : "NOT THE GAME'S");
    }
    f = fopen(img_path, "r+b");
    if (!f || fwrite(img, 1, img_size, f) != img_size) { perror(img_path); exit(2); }
    fclose(f);
    printf("the ROM: %s, %lu bytes, in %s, from TV frame %u | %s look | %llu Game Boy frames, %u pictures, %u errors\n", name,
           (unsigned long)rom_n, rom == host_psram ? "the PSRAM" : "SRAM", f0, gbcv_looks[gbplay_stats.look].id,
           (unsigned long long)gbplay_stats.gb_frames, gbplay_stats.pictures, gbplay_stats.errors);
    printf("saves: %s | .sav writes %u (failed %u), states saved %u loaded %u failed %u | card: %u reads, %u writes\n",
           sav_msg, sav_writes, sav_fails, st_saves, st_loads, st_fails, reads, writes);
    printf("the menu's note: \"%s\" | the block's (a watchdog reboot's): \"%s\"\n", note_reset, note_block);
    printf("check: %u lists, %u unreadable, %u with VRAM != the encoder's copy, index wrong %u, console VRAM != the lists' %u, "
           "vblank part at most %u T (limit %u), whole list %u T (limit %u), over %u %u, watchdog %u\n",
           chk.lists, chk.bad_lists, chk.vram_diff, chk.index_bad, chk.con_diff, chk.t_vb_max, VB_LIMIT, chk.t_max,
           LIST_LIMIT, chk.over_vb, chk.over_all, chk.wd_fired);
    exit(chk.bad_lists || chk.vram_diff || chk.index_bad || chk.con_diff || chk.wd_fired || chk.over_vb || chk.over_all ? 3 : 0);
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "gb_host card.img /path/on/card.gbc frames out_dir\n"); return 2; }
    img_path = argv[1];
    frames = (uint32_t)atoi(argv[3]);
    FILE *f = fopen(img_path, "rb");
    if (!f) { perror(img_path); return 2; }
    fseek(f, 0, SEEK_END);
    img_size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    img = malloc(img_size);
    if (fread(img, 1, img_size, f) != img_size) { perror(img_path); return 2; }
    fclose(f);
    char p[600];
    snprintf(p, sizeof p, "%s/lists.bin", argv[4]);
    lists_out = fopen(p, "wb");
    out_dir = argv[4];
    snprintf(p, sizeof p, "%s/pictures.txt", argv[4]);
    pictures = fopen(p, "w");
    if (!lists_out || !pictures) { perror(p); return 2; }
    parse(getenv("EV"), -1);
    parse(getenv("PAD0"), 3);
    parse(getenv("CARD_OUT"), 4);
    pad_plugged = getenv("PAD0") != NULL;
    no_psram = getenv("NOPSRAM") != NULL;
    script();

    static fs_t lfs;                             // the menu's side: the launch block for the file
    fs_file_t e;
    if (fs_mount(&lfs, cvsd_read) || fs_find(&lfs, argv[2], &e) || e.is_dir) { fprintf(stderr, "%s: not on the image\n", argv[2]); return 2; }
    blk.magic = CVL_LAUNCH;
    blk.api = CVL_API;
    strcpy(blk.plugin, "parrotcart.gameboy");
    snprintf(blk.path, sizeof blk.path, "%s", argv[2]);
    blk.file_size = e.size;
    blk.file_clus = e.first_clus;
    blk.file_contig = e.contig;
    cvl_seal(&blk);
    vnow = getenv("CLOCK") ? strtoull(getenv("CLOCK"), NULL, 0) : 0;
    next_tv = vnow + TV_US;
    gb_main();
    return 0;
}
