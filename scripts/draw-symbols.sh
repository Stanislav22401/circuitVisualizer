#!/usr/bin/env bash
#
# draw-symbols.sh — рисование иконок компонентов схемы (палитра toolbar).
#
# В шрифтах circuitjs1 нет символов компонентов, поэтому они рисуются
# векторно средствами ImageMagick.
#
# Результат: res/icons/elm_<тип>.png (32x32, прозрачный фон, чёрный контур).
#
# Требуется ImageMagick (команда convert).

set -euo pipefail

OUT="$(cd "$(dirname "$0")/.." && pwd)/res/icons"
S=32
mkdir -p "$OUT"

# Общий префикс команд рисования.
IC() { # IC <файл> <опции draw...>
    local out="$1"; shift
    convert -size ${S}x${S} xc:none -fill none \
        -stroke black -strokewidth 2 "$@" \
        "$OUT/$out"
}

# Резистор — зигзаг.
IC elm_resistor.png -draw "polyline 3,16 6,16 8,9 12,23 16,9 20,23 24,9 26,16 29,16"
# Провод — прямая линия.
IC elm_wire.png -draw "line 3,16 29,16"
# Земля — вертикаль и три полосы.
IC elm_ground.png \
    -draw "line 16,4 16,17" \
    -draw "line 6,17 26,17" -draw "line 10,21 22,21" -draw "line 14,25 18,25"
# Источник DC — батарея (длинная и короткая пластины).
IC elm_voltage_dc.png \
    -draw "line 16,3 16,12" -draw "line 7,12 25,12" \
    -draw "line 12,20 20,20" -draw "line 16,20 16,29"
# Источник синуса — окружность с волной.
IC elm_voltage_sine.png \
    -draw "circle 16,16 16,3" \
    -draw "polyline 8,16 11,11 14,21 17,11 20,21 23,16 25,16"
# Конденсатор — две пластины.
IC elm_capacitor.png \
    -draw "line 16,3 16,12" -draw "line 7,12 25,12" \
    -draw "line 7,20 25,20" -draw "line 16,20 16,29"
# Катушка — четыре полукруглые петли.
IC elm_inductor.png \
    -draw "path 'M 2,16 A 3.5,4 0 0 1 9,16 A 3.5,4 0 0 1 16,16 A 3.5,4 0 0 1 23,16 A 3.5,4 0 0 1 30,16'"
# Выключатель — разомкнутый ключ.
IC elm_switch.png \
    -draw "line 3,16 12,16" -draw "line 20,16 29,16" \
    -draw "line 12,16 21,8" -draw "circle 12,16 12,16" -draw "circle 20,16 20,16"
# Диод — треугольник и катод.
IC elm_diode.png \
    -draw "line 3,16 10,16" -draw "line 22,16 29,16" \
    -draw "polygon 10,8 10,24 22,16" -draw "line 22,8 22,24"
# Транзистор — окружность, база, коллектор/эмиттер.
IC elm_transistor.png \
    -draw "circle 18,16 18,5" \
    -draw "line 3,16 12,16" -draw "line 12,10 12,22" \
    -draw "line 12,12 22,7" -draw "line 12,20 22,25" \
    -draw "line 22,7 26,7" -draw "line 22,25 26,25"

echo "Готово: $(ls "$OUT"/elm_*.png | wc -l) иконок компонентов в $OUT"
