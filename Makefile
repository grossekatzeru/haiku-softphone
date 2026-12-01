## Haiku Softphone - сборка через makefile-engine Haiku.
##
##   make                 собрать программу
##   make catkeys         собрать locales/en.catkeys из исходников
##   tools/mkcatkeys.sh   создать locales/ru|de|fr|es|it|be|eo.catkeys из translations/
##   make bindcatalogs    вшить каталоги переводов в программу
##   make clean
##
## Библиотека libre ожидается в ~/re (заголовки ~/re/include, сборка
## ~/re/build); при запуске: LD_LIBRARY_PATH=~/re/build ./softphone

NAME = softphone
TYPE = APP
APP_MIME_SIG = application/x-vnd.haiku-softphone

SRCS = main.cpp gui.cpp sip_engine.cpp settings.cpp plugin_host.cpp events.cpp tray.cpp recorder.cpp audio_window.cpp audio_devices.cpp plugin_settings_window.cpp help_window.cpp

RDEFS = softphone.rdef
RSRCS =

LIBS = be media game network localestub ssl crypto pthread re $(STDCPPLIBS)
LIBPATHS = $(HOME)/re/build
LOCAL_INCLUDE_PATHS =

OPTIMIZE := FULL
LOCALES = en ru de fr es it be eo
DEFINES =
WARNINGS = ALL
SYMBOLS :=
DEBUGGER :=
COMPILER_FLAGS = -std=c++17 -I$(HOME)/re/include
LINKER_FLAGS =

DEVEL_DIRECTORY := \
	$(shell findpaths -r "makefile_engine" B_FIND_PATH_DEVELOP_DIRECTORY)
include $(DEVEL_DIRECTORY)/etc/makefile-engine
