#!/bin/bash
# Regenerates the LVGL bitmap fonts in ui/fonts/ from Inter (SIL Open Font License).
# Requires: npm i lv_font_conv@1.5.2 ; Inter OTF files (fonts-inter package).
set -euo pipefail
CONV=${LV_FONT_CONV:-lv_font_conv}
FONTDIR=${INTER_DIR:-/usr/share/fonts/opentype/inter}
OUT=$(cd "$(dirname "$0")/../../ui/fonts" && pwd)
TEXT="0x20-0x7E,0xB0,0xB1,0xB7,0xD7,0x2013,0x2014,0x2022,0x2191,0x2192"
gen() { # name (= output file name = C symbol) file size range
  "$CONV" --no-compress --bpp 4 --size "$3" --font "$FONTDIR/$2" -r "$4" --format lvgl --lv-include lvgl.h -o "$OUT/$1.c" >/dev/null
}
gen font_label   Inter-Medium.otf   18 "$TEXT"
gen font_small   Inter-Medium.otf   22 "$TEXT"
gen font_mid     Inter-SemiBold.otf 30 "$TEXT"
gen font_value   Inter-Bold.otf     58 "$TEXT"
gen font_big     Inter-Bold.otf    124 "0x20,0x2C-0x39,0x2D,0xB0"
echo "fonts written to $OUT"
