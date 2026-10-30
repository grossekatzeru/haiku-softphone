# Сборка плагина "example_gain".  На Haiku:   make   и   make install
# Нужен только компилятор (gcc из системы).
CXX      ?= g++
CXXFLAGS ?= -O2 -Wall
CXXFLAGS += -fPIC -fvisibility=hidden -std=c++11 -I../common -I../..
DEST     ?= $(HOME)/config/settings/Haiku-Softphone/plugins
# Номер в имени задаёт место в цепочке (микрофон)
INSTALL_AS ?= 09_example_gain.so

all: example_gain.so

example_gain.so: example_gain_plugin.cpp ../../plugin_api.h ../common/plugin_util.h ../common/reverb_common.h
	$(CXX) $(CXXFLAGS) -shared -o $@ $<

install: example_gain.so
	mkdir -p $(DEST)
	cp example_gain.so $(DEST)/$(INSTALL_AS)
	@echo "Установлено: $(DEST)/$(INSTALL_AS)"

uninstall:
	rm -f $(DEST)/$(INSTALL_AS)

clean:
	rm -f example_gain.so
