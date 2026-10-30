# Как собрать libre на Haiku

Haiku Softphone построен на [`libre`](https://github.com/baresip/re)
(SIP/SDP/RTP-стек, чистый C). Она писалась под Linux/BSD, поэтому на Haiku
нужны **четыре небольшие правки**. Все четыре найдены и проверены на реальной
Haiku (hrev60105, x86_64, gcc 13.3.0) на версии **v4.11.0** (получается
`libre.so.45.11.0`); на этой версии скрипт правок проверен и на Linux
(применяется, повторный запуск безопасен, `pif.c` и `rt.c` компилируются с
`-D__HAIKU__`, `cmake` конфигурируется). Брать другую версию можно, но тогда
правки могут не лечь без ручной подгонки.

Нужна только `libre`. Библиотека `librem` софтфону не требуется: G.711 в
нём свой.

## 1. Зависимости

```sh
pkgman install cmake openssl3_devel zlib_devel git patch
```

(`zlib` и `patch` часто уже есть. Компилятор `gcc` входит в стандартную
установку Haiku.)

## 2. Исходники нужной версии

```sh
cd ~
git clone https://github.com/baresip/re.git
cd re
git checkout v4.11.0
```

## 3. Правки под Haiku

Из папки проекта `haiku-softphone`:

```sh
libre-patches/apply_patches.sh ~/re
```

Скрипт делает три правки в исходниках (можно запускать повторно, уже
сделанное пропускается), четвёртая - флаг на шаге 4.

| # | Где | Что не так на Haiku | Правка |
|---|---|---|---|
| 1 | `src/net/posix/pif.c` | `net_if_list()` использует BSD-ioctl (`SIOCGIFCONF` и др.), которых в Haiku нет | для `__HAIKU__` реализация на `getifaddrs()` (`libre-patches/pif.c.diff`) |
| 2 | `cmake/re-config.cmake` | CMake находит `res_ninit` и добавляет `-lresolv`; такой библиотеки в Haiku нет, `libre.so` не линкуется (`cannot find -lresolv`) | `set(RESOLV_LIBRARY resolv)` только если система не Haiku |
| 3 | `src/net/rt.c` | функции `net_rt_list()` нигде нет, а загрузчик Haiku проверяет все символы сразу: программа падает при запуске (`Could not resolve symbol 'net_rt_list'`) | заглушка `net_rt_list()` (возвращает `ENOSYS`) включается и на `__HAIKU__` |
| 4 | флаг cmake | CMake находит C11 `<threads.h>`, но `mtx_init` в Haiku работает неправильно: `libre_init()` падает при создании мьютекса | `-DHAVE_THREADS=0` - libre использует свою pthread-реализацию |

Если `patch` на шаге 1 не сработал (другая версия `libre`), смотрите
`pif.c.diff` и внесите правку вручную: в начало добавить
`#include <ifaddrs.h>` под `#ifdef __HAIKU__`, а саму `net_if_list()` на
Haiku заменить циклом по `getifaddrs()` (только `AF_INET`, только с флагом
`IFF_UP`, для каждого адреса вызвать `ifh(имя, &sa, arg)`).

Правки 2 и 3 вручную, если скрипт их не нашёл:

```cmake
# cmake/re-config.cmake
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Haiku")
  set(RESOLV_LIBRARY resolv)
endif()
```

```c
/* src/net/rt.c, в самом конце файла */
#if !defined(HAVE_ROUTE_LIST) || defined(__HAIKU__)
/* We must provide a stub */
int net_rt_list(net_rt_h *rth, void *arg) { (void)rth; (void)arg; return ENOSYS; }
#endif
```

## 4. Сборка

```sh
cd ~/re
rm -rf build
cmake -B build -DCMAKE_BUILD_TYPE=Debug -DHAVE_THREADS=0
cmake --build build -j$(nproc)
```

`rm -rf build` обязателен после любых правок `cmake`-файлов: настройки
кэшируются. Получится `~/re/build/libre.so.45.11.0` (и `libre.a`).

Предупреждение `sockopt: IPV6_V6ONLY: Invalid Argument` при запуске
безвредно: Haiku не знает такой опции в этом виде, работа продолжается.

## 5. Как софтфон находит libre

Софтфон собирается с `-I ~/re/include` и `-L ~/re/build -lre` (см.
`Makefile`). Для запуска нужна библиотека во время выполнения, два способа:

**Из терминала** (без установки):

```sh
LD_LIBRARY_PATH=~/re/build ./softphone
```

**Для значка в Deskbar и запуска из Tracker** - положите библиотеку туда,
где её найдёт загрузчик:

```sh
mkdir -p ~/config/non-packaged/lib
cp -a ~/re/build/libre.so* ~/config/non-packaged/lib/
```

Значок в Deskbar - это код софтфона, загруженный в Deskbar, поэтому без
`libre.so` в стандартной папке значок не появится. После каждой пересборки
`libre` копируйте библиотеку заново: старая копия в `non-packaged/lib`
перекроет новую из `LD_LIBRARY_PATH`, и вы получите ошибки вида
`Could not resolve symbol`.

## 6. Проверка

```sh
ls -l ~/re/build/libre.so*
LD_LIBRARY_PATH=~/re/build ./softphone
```

Софтфон должен запуститься и зарегистрироваться на вашем сервере (в строке
статуса: «Готов к работе»). Если при запуске пишет `Could not resolve
symbol` - используется старая копия `libre.so` (см. шаг 5) или не применена
правка 3.

## Если что-то пошло не так

| Сообщение | Причина |
|---|---|
| `cannot find -lresolv` | не применена правка 2, или не пересоздан `build` |
| `Could not resolve symbol 'net_rt_list'` | не применена правка 3, или запускается старая `libre.so` из `non-packaged/lib` |
| падение в `libre_init()` / `mtx_init` | не указан `-DHAVE_THREADS=0` |
| ошибки про `SIOCGIFCONF`, `ifr_ifru` при компиляции `pif.c` | не применена правка 1 |
| `fatal error: openssl/...: No such file` | `pkgman install openssl3_devel` |
| `patch: command not found` | `pkgman install patch` |

Если ошибка другая - пришлите вывод сборки целиком.
