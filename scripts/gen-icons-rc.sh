#!/usr/bin/env bash
#
# gen-icons-rc.sh — генерация res/icons.rc и res/icons.h со списком
# PNG-иконок как RCDATA-ресурсов с числовыми идентификаторами.
#
# Результат:
#   res/icons.rc — ресурсы (ID RCDATA "icons/<файл>.png")
#   res/icons.h  — макросы IDR_ICON_<ИМЯ> для C-кода
#
# Не редактировать вручную: см. scripts/gen-icons-rc.sh.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ICONDIR="$ROOT/res/icons"
RC="$ROOT/res/icons.rc"
H="$ROOT/res/icons.h"

# Базовый идентификатор ресурсов иконок.
BASE=4000

{
    echo "/* res/icons.rc — автогенерируемый список иконок (RCDATA). */"
    echo "/* Не редактировать вручную: см. scripts/gen-icons-rc.sh. */"
    echo ""
} > "$RC"

{
    echo "/* res/icons.h — автогенерируемые идентификаторы иконок. */"
    echo "/* Не редактировать вручную: см. scripts/gen-icons-rc.sh. */"
    echo "#ifndef CV_ICONS_H"
    echo "#define CV_ICONS_H"
    echo ""
} > "$H"

id=$BASE
for f in "$ICONDIR"/*.png; do
    name="$(basename "$f" .png)"
    # Имя макроса: небуквенные символы -> подчёркивание, в верхний регистр.
    macro="IDR_ICON_$(echo "$name" | tr '[:lower:]-' '[:upper:]_')"
    echo "$id RCDATA \"icons/$name.png\"" >> "$RC"
    printf '#define %-28s %d\n' "$macro" "$id" >> "$H"
    id=$((id + 1))
done

{
    echo ""
    echo "#define IDR_ICON_COUNT $((id - BASE))"
    echo ""
    echo "#endif /* CV_ICONS_H */"
} >> "$H"

echo "Готово: $RC и $H ($((id - BASE)) иконок)"
