# Сборка плагина "compressor".  На Haiku:   make   и   make install
# Нужен только компилятор (gcc из системы).
CXX      ?= g++
CXXFLAGS ?= -O2 -Wall
CXXFLAGS += -fPIC -fvisibility=hidden -std=c++11 -I../common -I../..
DEST     ?= $(HOME)/config/settings/Haiku-Softphone/plugins
# Номер в имени задаёт место в цепочке (наушники)
INSTALL_AS ?= H10_compressor.so

all: compressor.so

compressor.so: compressor_plugin.cpp ../../plugin_api.h ../common/plugin_util.h ../common/reverb_common.h
	$(CXX) $(CXXFLAGS) -shared -o $@ $<

install: compressor.so
	mkdir -p $(DEST)
	cp compressor.so $(DEST)/$(INSTALL_AS)
	@echo "Установлено: $(DEST)/$(INSTALL_AS)"

uninstall:
	rm -f $(DEST)/$(INSTALL_AS)

clean:
	rm -f compressor.so
