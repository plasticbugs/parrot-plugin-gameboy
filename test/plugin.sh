#!/bin/sh
# The whole plugin (src/gb.c) on a Mac, through test/gb_host.c: plain and
# zipped games from a card image, their lists checked, their ROMs and
# pictures compared; saves and states shared by Game.gb and Game.zip; the
# messages; then macOS's fsck on the image. The ROMs are our own (mkrom.py).
#   test/plugin.sh [FAT32|ExFAT]
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
fs=${1:-ExFAT}
out=${OUT:-$(mktemp -d "${TMPDIR:-/tmp}/gb-plugin.XXXXXX")}
sdk=$here/sdk/firmware/revc
card="$out/tree/Game Boy"
mkdir -p "$card/Color"
python3 "$here/test/mkzip.py" "$out/zips"
for z in m1 m2 m8 m8stored level9 stream none locked lzma big bit8 cut1000 text odd; do cp "$out/zips/$z.zip" "$card/"; done
for g in m1 m2 m8 level9; do cp "$out/zips/$g.want" "$card/plain-$g.gb"; done
cp "$out/zips/plain.want" "$card/Swap.gb"; cp "$out/zips/plain.zip" "$card/Swap.ZIP"
cp "$out/zips/m1.zip" "$card/Color/A long name with (USA, Europe) (Rev 1) [and more in brackets than fits a line].zip"
cp "$out/zips/plain.zip" "$card/really a zip.gb"
python3 -c "import sys; sys.path.insert(0, sys.argv[1]); from mkrom import rom; open(sys.argv[2], 'wb').write(rom(0x8000, 3, True))" "$here/test" "$card/Burst.gb"
for n in 2 3 4 5 6; do cp "$card/Burst.gb" "$card/Burst$n.gb"; done
free=$((0x2007EC00 - 0x200623F0))
[ -f "$here/build/gb.elf" ] && free=$((0x2007EC00 - 0x$(arm-none-eabi-nm "$here/build/gb.elf" | awk '$3 == "__bss_end__" {print $1}')))
echo "free RAM past .bss: $free bytes"
cc -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-function -DFREE_BYTES=$free -fsanitize=address,undefined \
    -fno-sanitize-recover=undefined -DGBCV_HEAL -DMINIGB_APU_AUDIO_FORMAT_S16SYS=1 -DPEANUT_FULL_GBC_SUPPORT=1 \
    -I"$here/test/stub" -I"$sdk/sdk" -I"$here/src" -I"$here" -I"$sdk/midihello" -o "$out/gb_host" "$here/test/gb_host.c" \
    "$here/src/gbplay.c" "$here/src/gbcv.c" "$here/src/gbzip.c" "$here/vendor/minigb_apu/minigb_apu.c" "$sdk/sdplayer/fsro.c" -lm
[ "$fs" = FAT32 ] && hfs="MS-DOS FAT32" || hfs=ExFAT
hdiutil create -quiet -srcfolder "$out/tree" -volname PARROTCART -fs "$hfs" -layout MBRSPUD -size 128m -format UDTO -o "$out/card"
img=$out/card.cdr
rc=0
bad() { echo "FAILED: $*"; rc=1; }
run() {                                 # run NAME FILE FRAMES WANT-IN-THE-LOG [env...]
    n=$1 p=$2 f=$3 w=$4; shift 4
    mkdir -p "$out/$n"
    env "$@" "$out/gb_host" "$img" "/Game Boy/$p" "$f" "$out/$n" > "$out/$n/log" 2>&1 || bad "$n ($out/$n/log)"
    grep -q -- "$w" "$out/$n/log" || bad "$n: no \"$w\""
    echo "$n: $(sed -n 's/^the ROM: \(.*\) look.*/\1/p' "$out/$n/log")"
}
same() {                                # the same ROM, and pictures, as far as both go
    cmp "$out/$1/rom" "$out/$2/rom" || bad "$1 and $2: the ROMs differ"
    # (frame 0 is there or not by where in a TV frame the game started)
    [ "$(sed '/^0 /d;200q' "$out/$1/pictures.txt" | head -190)" = "$(sed '/^0 /d;200q' "$out/$2/pictures.txt" | head -190)" ] || bad "$1 and $2: the pictures differ"
    [ "$(wc -l < "$out/$1/pictures.txt")" -gt 200 ] || bad "$1: too few pictures"
}
for g in m1 m2 m8 level9; do
    run "plain-$g" "plain-$g.gb" 1500 " 0 0, watchdog 0"
    run "zip-$g" "$g.zip" 1500 " 0 0, watchdog 0"
    same "plain-$g" "zip-$g"
done
run m8stored m8stored.zip 1500 "PSRAM"; same plain-m8 m8stored
run stream stream.zip 600 "65536 bytes, in SRAM"; same plain-level9 stream
run odd odd.zip 400 "32771 bytes, in SRAM"
run long "Color/A long name with (USA, Europe) (Rev 1) [and more in brackets than fits a line].zip" 700 ".sav made"
run wrongname "really a zip.gb" 400 "32768 bytes, in SRAM"
# a save and a state from Swap.gb, then Swap.ZIP, then Swap.gb again
run swap1 Swap.gb 900 "states saved 1 loaded 0 failed 0" EV="300-380:key=5"
run swap2 Swap.ZIP 900 "states saved 0 loaded 1" EV="300-380:key=b"
run swap3 Swap.gb 400 "8192-byte .sav loaded"
run swap4 Swap.ZIP 900 "states saved 1 loaded 0 failed 0" EV="300-380:key=5"
run swap5 Swap.gb 900 "states saved 0 loaded 1" EV="300-380:key=b"
# when the .sav is written. Burst.gb changes its RAM in 32 frames, then not
# for 224: one write a second (60 frames) after the last change, whether the
# clock is even or odd, and as its 32 bits run over; a second burst, a
# second write. RESET inside that second writes it too, and RESET with
# nothing new doesn't.
saved() {                               # saved NAME WHEN...: the .sav's writes, a TV frame (give or take 6) or "out"
    n=$1; shift
    got=$(sed -n 's/^the .sav written by TV frame //p; s/^the .sav written on the way out/out/p' "$out/$n/log")
    w=$(echo "$got" | wc -w)
    [ "$w" -eq $# ] || { bad "$n: $w writes of the .sav, not $#: $(echo $got | cut -c1-60)"; return; }
    for g in $got; do
        if [ "$1" = out ] || [ "$g" = out ]; then [ "$1" = "$g" ] || bad "$n: a write at $g, not $1"
        else [ "$g" -ge $(($1 - 6)) ] && [ "$g" -le $(($1 + 6)) ] || bad "$n: a write at $g, not $1"; fi
        shift
    done
    grep -q "^the .sav on the card is the game's" "$out/$n/log" || bad "$n: the .sav isn't what the game has"
}
run even Burst.gb 240 "saves: "; saved even 94
run odd1 Burst2.gb 240 "saves: " CLOCK=1; saved odd1 94
run wrap Burst3.gb 240 "saves: " CLOCK=$((4294967296 - 333760)); saved wrap 94
run twice Burst4.gb 400 "saves: "; saved twice 94 350
run early Burst5.gb 60 "saves: "; saved early out
run during Burst6.gb 20 "saves: "; saved during out
# and Swap.gb, which never stops: every ten seconds, and at RESET
run always Swap.gb 900 "saves: "; saved always 605 out
run none none.zip 200 "GB: no game in the zip"
run locked locked.zip 200 "GB: the zip has a password"
run lzma lzma.zip 200 "GB: can't read this kind of zip"
run big big.zip 200 "GB: the game is over 8 MB"
run bit bit8.zip 200 "GB: the zip is damaged"
run cut cut1000.zip 200 "GB: the zip is damaged"
run text text.zip 200 "GB: the zip is damaged"
run nopsram m1.zip 200 "GB: the PSRAM didn't answer" NOPSRAM=1
run reset m8.zip 100 "RESET at TV frame 100"
run cardout m8.zip 200 "GB: a card read failed" CARD_OUT="60-200"
dev=$(hdiutil attach -nomount -readonly "$img" | awk '$1 ~ /s[0-9]+$/ {d = $1} END {print d}')
if [ "$fs" = FAT32 ]; then fsck_msdos -n "$dev"; else fsck_exfat -n "$dev"; fi > "$out/fsck.log" 2>&1 || bad "fsck ($out/fsck.log)"
hdiutil detach -quiet "${dev%s[0-9]*}"
mkdir -p "$out/mnt"
hdiutil attach -quiet -readonly -nobrowse -mountpoint "$out/mnt" "$img"
ls -l "$out/mnt/Game Boy" "$out/mnt/Game Boy/Color" > "$out/ls.txt"
for z in "$card"/*.*; do cmp "$z" "$out/mnt/Game Boy/$(basename "$z")" || bad "$z changed"; done
[ "$(ls "$out/mnt/Game Boy" | grep -c '^Swap\.')" = 4 ] || bad "Swap has more than one save and state"
hdiutil detach -quiet "$out/mnt"
[ $rc = 0 ] && echo "plugin: all right on $fs"
[ -n "$OUT" ] || rm -rf "$out"
exit $rc
