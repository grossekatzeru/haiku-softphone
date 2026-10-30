# Сборка плагина "светлый холл".  На Haiku:   make   и   make install
# Нужен только компилятор (gcc из системы), заголовки софтфона не требуются.
CXX      ?= g++
CXXFLAGS ?= -O2 -Wall
CXXFLAGS += -fPIC -fvisibility=hidden -std=c++11
DEST     ?= $(HOME)/config/settings/Haiku-Softphone/plugins
# Номер задаёт место в цепочке наушников (после экспандера H20)
INSTALL_AS ?= H30_light_hall.so

all: light_hall.so

light_hall.so: light_hall_plugin.cpp
	$(CXX) $(CXXFLAGS) -shared -o $@ $<

install: light_hall.so
	mkdir -p $(DEST)
	cp light_hall.so $(DEST)/$(INSTALL_AS)
	@echo "Установлено: $(DEST)/$(INSTALL_AS)"

uninstall:
	rm -f $(DEST)/$(INSTALL_AS)

clean:
	rm -f light_hall.so
