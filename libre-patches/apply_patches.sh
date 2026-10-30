#!/bin/sh
# Применяет четыре правки libre (baresip/re) для Haiku.
#   использование:  libre-patches/apply_patches.sh ~/re
# Скрипт можно запускать повторно: уже применённые правки пропускаются.
# Проверено на теге v4.11.0 (даёт libre.so.45.11.0).

RE="${1:-$HOME/re}"
HERE="$(cd "$(dirname "$0")" && pwd)"

[ -f "$RE/CMakeLists.txt" ] && [ -d "$RE/src/net" ] || {
    echo "Не похоже на исходники libre: $RE" >&2
    echo "использование: $0 /путь/к/re" >&2
    exit 1
}

# 1. net_if_list(): getifaddrs() вместо BSD-ioctl (в Haiku нет SIOCGIFCONF)
PIF="$RE/src/net/posix/pif.c"
if grep -q "__HAIKU__" "$PIF"; then
    echo "[1/3] pif.c: уже применено"
elif command -v patch >/dev/null 2>&1; then
    (cd "$RE" && patch -p1 < "$HERE/pif.c.diff") || exit 1
    echo "[1/3] pif.c: применено"
elif command -v git >/dev/null 2>&1; then
    (cd "$RE" && git apply "$HERE/pif.c.diff") || exit 1
    echo "[1/3] pif.c: применено (git apply)"
else
    echo "Нет ни patch, ни git. Установите: pkgman install patch" >&2
    exit 1
fi

# 2. не линковать несуществующую libresolv
CFG="$RE/cmake/re-config.cmake"
if grep -q 'NOT CMAKE_SYSTEM_NAME STREQUAL "Haiku"' "$CFG"; then
    echo "[2/3] re-config.cmake: уже применено"
else
    sed -i 's/^\([ \t]*\)set(RESOLV_LIBRARY resolv)/\1if(NOT CMAKE_SYSTEM_NAME STREQUAL "Haiku")\n\1  set(RESOLV_LIBRARY resolv)\n\1endif()/' "$CFG"
    grep -q 'NOT CMAKE_SYSTEM_NAME STREQUAL "Haiku"' "$CFG" \
        && echo "[2/3] re-config.cmake: применено" \
        || { echo "[2/3] re-config.cmake: строка set(RESOLV_LIBRARY resolv) не найдена" >&2; exit 1; }
fi

# 3. заглушка net_rt_list(): загрузчик Haiku требует все символы сразу
RT="$RE/src/net/rt.c"
if grep -q "defined(__HAIKU__)" "$RT"; then
    echo "[3/3] rt.c: уже применено"
else
    sed -i 's/^#ifndef HAVE_ROUTE_LIST/#if !defined(HAVE_ROUTE_LIST) || defined(__HAIKU__)/' "$RT"
    grep -q "defined(__HAIKU__)" "$RT" \
        && echo "[3/3] rt.c: применено" \
        || { echo "[3/3] rt.c: строка #ifndef HAVE_ROUTE_LIST не найдена" >&2; exit 1; }
fi

echo
echo "Готово. Четвёртая правка - флаг cmake -DHAVE_THREADS=0 (см. BUILD_LIBRE_ON_HAIKU.md)."
