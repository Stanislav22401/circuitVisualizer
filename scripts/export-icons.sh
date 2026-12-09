#!/usr/bin/env bash
#
# export-icons.sh — экспорт иконочных глифов circuitjs1 в PNG.
#
# Источник: war/font/fontello.ttf (иконки меню) и war/font/runstopbtn.ttf
# (кнопка запуска). Коды глифов берутся из config.json / config_RunStopBtn.json.
#
# Результат: res/icons/<имя>.png (32x32, прозрачный фон, чёрный контур).
#
# Требуется ImageMagick (команда convert).

set -euo pipefail

# Путь к исходным шрифтам circuitjs1 (при необходимости поправьте).
SRC="${1:-/home/mova/Документы/circuitjs1/war/font}"
OUT="$(cd "$(dirname "$0")/.." && pwd)/res/icons"
SIZE=32

mkdir -p "$OUT"

export_glyph() {
    local font="$1" code="$2" name="$3"
    local dec=$((16#$code))
    local ch
    ch=$(printf "\\U$(printf '%08X' "$dec")")
    convert -font "$font" -pointsize 256 \
        "label:$ch" \
        -background none -fill black \
        -trim +repage -resize "${SIZE}x${SIZE}" \
        -gravity center -background none -extent "${SIZE}x${SIZE}" \
        "$OUT/$name.png" 2>/dev/null
    echo "  $name.png (U+$code)"
}

echo "== fontello =="
while read -r name code; do
    export_glyph "$SRC/fontello.ttf" "$code" "$name"
done <<'EOF'
folder F115
doc-text F0F6
dropbox F330
floppy E800
export E803
microchip F2DB
magic F0D0
back-in-time E801
print E804
info-circled E809
ccw E802
cw E805
scissors E806
copy F0C5
paste F0EA
clone F24D
select-all E810
zoom-in E80A
zoom-out E80B
zoom-11 E807
target E808
lines E80E
columns E80D
object-group F247
object-ungroup F248
docsx E80F
resize-full-alt F0B2
window E811
doc-new E813
none E74E
book-open 1F4D6
license 1F4F0
link 1F517
fullscreen E0B8
exit E741
search E812
image E814
flip-y E816
flip-x E817
flip-x-y F047
hdd F0A0
server F233
download E815
quote E811
EOF

echo "== runstopbtn =="
while read -r name code; do
    export_glyph "$SRC/runstopbtn.ttf" "$code" "$name"
done <<'EOF'
stop E800
play E801
pause E802
EOF

echo "Готово: $(ls "$OUT" | wc -l) иконок в $OUT"
