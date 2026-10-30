# Сборка плагина "echo_bathroom".  На Haiku:   make   и   make install
# Нужен только компилятор (gcc из системы).
CXX      ?= g++
CXXFLAGS ?= -O2 -Wall
CXXFLAGS += -fPIC -fvisibility=hidden -std=c++11 -I../common -I../..
DEST     ?= $(HOME)/config/settings/Haiku-Softphone/plugins
# Номер в имени задаёт место в цепочке (микрофон)
INSTALL_AS ?= 02_echo_bathroom.so

all: echo_bathroom.so

echo_bathroom.so: echo_bathroom_plugin.cpp ../../plugin_api.h ../common/plugin_util.h ../common/reverb_common.h
	$(CXX) $(CXXFLAGS) -shared -o $@ $<

install: echo_bathroom.so
	mkdir -p $(DEST)
	cp echo_bathroom.so $(DEST)/$(INSTALL_AS)
	@echo "Установлено: $(DEST)/$(INSTALL_AS)"

uninstall:
	rm -f $(DEST)/$(INSTALL_AS)

clean:
	rm -f echo_bathroom.so
