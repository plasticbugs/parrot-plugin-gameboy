#!/bin/sh
# The tests that need no ROM: test/run.sh
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
out=$(mktemp -d "${TMPDIR:-/tmp}/gb-test.XXXXXX")
trap 'rm -rf "$out"' EXIT
cc -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-sign-compare \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -DGBCV_HEAL -DMINIGB_APU_AUDIO_FORMAT_S16SYS=1 -DPEANUT_FULL_GBC_SUPPORT=1 \
    -I"$here" -I"$here/src" -o "$out/flicker_test" \
    "$here/test/flicker_test.c" "$here/src/gbcv.c" "$here/vendor/minigb_apu/minigb_apu.c" -lm
"$out/flicker_test"
python3 "$here/test/mkzip.py" "$out/zips"
cc -O1 -g -std=gnu11 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -I"$here/src" -I"$here/sdk/firmware/revc/sdk" -o "$out/zip_test" "$here/test/zip_test.c" "$here/src/gbzip.c"
"$out/zip_test" "$out/zips" 300
