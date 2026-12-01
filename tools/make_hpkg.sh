#!/bin/bash
# Собирает пакет haiku_softphone-<версия>-1-x86_64.hpkg (для Haiku).
#
#   tools/make_hpkg.sh                  собрать всё и упаковать
#   tools/make_hpkg.sh --no-build       упаковать то, что уже собрано
#   tools/make_hpkg.sh --stage-only     только подготовить каталог пакета
#   VERSION=1.0.1 tools/make_hpkg.sh
#   LIBRE_DIR=~/re/build tools/make_hpkg.sh     где лежит libre.so
#
# Что кладётся в пакет (корень пакета = /boot/system):
#   apps/Haiku-Softphone/softphone         программа (с иконкой и каталогами переводов)
#   apps/Haiku-Softphone/plugins/*.so      готовые плагины (плоско)
#   apps/Haiku-Softphone/sounds/           место для звука connecting.* по умолчанию
#   apps/Haiku-Softphone/README*.md, LICENSE, BUILD_LIBRE_ON_HAIKU.md
#   lib/libre.so*                          библиотека libre (на неё нужен и значок Deskbar)
#   data/deskbar/menu/Applications/        ссылка на программу для меню Deskbar
#
# Запускать на Haiku из любого места; нужны: bash, make, g++, package.

set -e

NAME=haiku_softphone
VERSION="${VERSION:-1.0.0}"          # формат Haiku: X.Y.Z (предрелиз - X.Y.Z~beta1)
REVISION="${REVISION:-1}"
ARCH="${ARCH:-$(getarch 2>/dev/null || uname -m)}"
PACKAGER="Stanislav Korobov <grossekatze1@gmail.com>"
LIBRE_DIR="${LIBRE_DIR:-$HOME/re/build}"
APPDIR_NAME="Haiku-Softphone"

BUILD=1
STAGE_ONLY=0
for a in "$@"; do
    case "$a" in
        --no-build)   BUILD=0 ;;
        --stage-only) STAGE_ONLY=1 ;;
        -h|--help)    sed -n '2,19p' "$0"; exit 0 ;;
        *) echo "Неизвестный параметр: $a (см. --help)" >&2; exit 2 ;;
    esac
done

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
STAGE="$ROOT/package-build/stage"
OUT="$ROOT/package-build/${NAME}-${VERSION}-${REVISION}-${ARCH}.hpkg"

step() { echo; echo "==> $*"; }
die()  { echo "Ошибка: $*" >&2; exit 1; }

# ---------------------------------------------------------------- сборка
if [ "$BUILD" = 1 ]; then
    step "Программа"
    make catkeys
    tools/mkcatkeys.sh
    make
    make bindcatalogs
    step "Плагины"
    make -C plugins
fi

# ----------------------------------------------------- что именно упаковываем
BIN=""
for c in ./softphone objects.*/softphone; do
    if [ -f "$c" ] && { [ -z "$BIN" ] || [ "$c" -nt "$BIN" ]; }; then BIN="$c"; fi
done
[ -n "$BIN" ] || die "не найден собранный softphone (запустите без --no-build)"

ls "$LIBRE_DIR"/libre.so* >/dev/null 2>&1 \
    || die "в $LIBRE_DIR нет libre.so (задайте LIBRE_DIR=...)"

# -------------------------------------------------------------- каталог пакета
step "Каталог пакета: $STAGE"
rm -rf "$ROOT/package-build"
APP="$STAGE/apps/$APPDIR_NAME"
mkdir -p "$APP/plugins" "$APP/sounds" "$STAGE/lib" \
         "$STAGE/data/deskbar/menu/Applications"

cp "$BIN" "$APP/softphone"
chmod +x "$APP/softphone"

n=0
for so in plugins/*/*.so; do
    [ -f "$so" ] || continue
    cp "$so" "$APP/plugins/"
    n=$((n + 1))
done
[ "$n" -gt 0 ] || echo "Предупреждение: плагины не найдены (make -C plugins)" >&2
echo "Плагинов: $n"

cp README.md README.en.md README.it.md LICENSE BUILD_LIBRE_ON_HAIKU.md "$APP/"
cp sounds/README.txt "$APP/sounds/README.txt"

cp -a "$LIBRE_DIR"/libre.so* "$STAGE/lib/"
ln -sf "../../../../apps/$APPDIR_NAME/softphone" \
    "$STAGE/data/deskbar/menu/Applications/Haiku Softphone"

# -------------------------------------------------------------- .PackageInfo
INFO="$ROOT/package-build/.PackageInfo"
cat > "$INFO" <<EOF
name			$NAME
version			$VERSION-$REVISION
architecture		$ARCH
summary			"SIP softphone for Haiku"
description		"A SIP softphone for Haiku OS built on libre and the Media Kit: registration on Asterisk or FreePBX, calls, call recording, sound filter plugins for the microphone and the headphones, a Deskbar icon, an interface in eight languages."
packager		"$PACKAGER"
vendor			"Stanislav Korobov"
copyrights {
	"2026 Stanislav Korobov"
}
licenses {
	"MIT"
}
provides {
	$NAME = $VERSION
	app:Haiku_Softphone = $VERSION
}
requires {
	haiku
	openssl3
}
EOF
cp "$INFO" "$STAGE/.PackageInfo"

echo "Содержимое:"
(cd "$STAGE" && find . -not -name '.PackageInfo' | sort)

if [ "$STAGE_ONLY" = 1 ]; then
    echo; echo "Подготовлено (без упаковки): $STAGE"
    exit 0
fi

# ------------------------------------------------------------------- пакет
command -v package >/dev/null 2>&1 || die "нет команды package (запускайте на Haiku)"
step "Упаковка"
package create -C "$STAGE" -i "$INFO" "$OUT"
step "Готово"
ls -l "$OUT"
package list "$OUT" | head -40
echo
echo "Установка для себя:    cp \"$OUT\" ~/config/packages/"
echo "Установка в систему:   cp \"$OUT\" /boot/system/packages/"
