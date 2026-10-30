# Сборка плагина "jackson".  На Haiku:   make   и   make install
# Нужен только компилятор (gcc из системы).
CXX      ?= g++
CXXFLAGS ?= -O2 -Wall
CXXFLAGS += -fPIC -fvisibility=hidden -std=c++11 -I../common -I../..
DEST     ?= $(HOME)/config/settings/Haiku-Softphone/plugins
# Номер в имени задаёт место в цепочке (микрофон)
INSTALL_AS ?= 40_jackson.so

all: jackson.so

jackson.so: jackson_plugin.cpp ../../plugin_api.h ../common/plugin_util.h ../common/reverb_common.h
	$(CXX) $(CXXFLAGS) -shared -o $@ $<

install: jackson.so
	mkdir -p $(DEST)
	cp jackson.so $(DEST)/$(INSTALL_AS)
	@echo "Установлено: $(DEST)/$(INSTALL_AS)"

uninstall:
	rm -f $(DEST)/$(INSTALL_AS)

clean:
	rm -f jackson.so
