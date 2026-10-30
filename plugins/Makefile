# Общая сборка: вызывает make в папке каждого плагина.
# Каждый плагин собирается и ставится и по отдельности: cd gate && make install
PLUGINS = lowcut deesser gate echo_church echo_bathroom flanger badline jackson robot \
          example_gain compressor stereo_expander light_hall

all clean:
	@for d in $(PLUGINS); do $(MAKE) -C $$d $@ || exit 1; done

# Рекомендуемый набор: микрофон - lowcut, deesser, gate; наушники - compressor, stereo_expander, light_hall
install:
	@for d in lowcut deesser gate compressor stereo_expander light_hall; do $(MAKE) -C $$d install || exit 1; done

.PHONY: all clean install
