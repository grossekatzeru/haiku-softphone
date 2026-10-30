# Сборка плагина "stereo_expander".  На Haiku:   make   и   make install
# Нужен только компилятор (gcc из системы).
CXX      ?= g++
CXXFLAGS ?= -O2 -Wall
CXXFLAGS += -fPIC -fvisibility=hidden -std=c++11 -I../common -I../..
DEST     ?= $(HOME)/config/settings/Haiku-Softphone/plugins
# Номер в имени задаёт место в цепочке (наушники)
INSTALL_AS ?= H20_stereo_expander.so

all: stereo_expander.so

stereo_expander.so: stereo_expander_plugin.cpp ../../plugin_api.h ../common/plugin_util.h ../common/reverb_common.h
	$(CXX) $(CXXFLAGS) -shared -o $@ $<

install: stereo_expander.so
	mkdir -p $(DEST)
	cp stereo_expander.so $(DEST)/$(INSTALL_AS)
	@echo "Установлено: $(DEST)/$(INSTALL_AS)"

uninstall:
	rm -f $(DEST)/$(INSTALL_AS)

clean:
	rm -f stereo_expander.so
