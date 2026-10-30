/**
 * @file plugin_api.h  Интерфейс плагинов-фильтров звука для софтфона.
 *
 * Плагин - обычная разделяемая библиотека (.so), которая экспортирует пять
 * C-функций (см. ниже). Положите её в
 *     ~/config/settings/Haiku-Softphone/plugins/
 * и софтфон при следующем звонке пропустит через неё звук.
 *
 * ДВЕ ЦЕПОЧКИ, выбор по имени файла:
 *
 *   НN_имя.so        - ЦЕПОЧКА НАУШНИКОВ (звук собеседника, идущий вам в
 *                      уши): H10_compressor.so, H20_stereo_expander.so ...
 *                      (буква H/h, необязательные цифры, "_" или "-")
 *   все остальные    - ЦЕПОЧКА МИКРОФОНА (ваш голос, уходящий собеседнику):
 *                      01_gate.so, 02_echo_church.so ...
 *
 * Внутри цепочки плагины работают друг за другом по ИМЕНИ файла (по
 * алфавиту), каждый получает на вход выход предыдущего. Пустая цепочка =
 * звук идёт без обработки. Сломался плагин - просто удалите его файл.
 *
 * Формат звука: 16 бит, 8000 Гц. process() вызывается из аудиопотока
 * кадрами обычно по 160 сэмплов (20 мс), но плагин должен принимать любой
 * count. Внутри process() не выделяйте память, не блокируйтесь и не
 * печатайте - вызов идёт в реальном времени.
 *
 * МОНО и СТЕРЕО.
 *   Обязательная softphone_plugin_process() - моно, на месте. Этого
 *   достаточно для любого фильтра (в цепочке микрофона канал всегда один).
 *
 *   Необязательная softphone_plugin_process_stereo(inst, left, right, n)
 *   делает плагин СТЕРЕО-плагином. Она вызывается ТОЛЬКО в цепочке
 *   наушников; до первого стерео-плагина left и right одинаковы (звонок
 *   по телефону моно). Как только в цепочке наушников есть хоть один
 *   стерео-плагин, приложение открывает стереовыход, а обычные моно-плагины
 *   этой цепочки получают по отдельному экземпляру на каждый канал
 *   (create() вызывается дважды; состояние каналов не смешивается).
 *   В цепочке микрофона process_stereo не вызывается (там используйте
 *   process()).
 *
 * Конфиг плагина лежит рядом. Имя берётся из имени файла без префикса:
 *     01_gate.so       -> gate.conf        (ведущее "NN_" отбрасывается)
 *     H10_compressor.so-> H_compressor.conf (у наушников префикс "H_" остаётся,
 *                                            чтобы настройки микрофона и
 *                                            наушников не смешивались)
 * Смена порядка (номера) настройки не теряет. Путь передаётся в create();
 * если файла нет, плагин сам решает - создать его с настройками по
 * умолчанию или нет.
 */
#pragma once

#include <stdint.h>

#define SOFTPHONE_PLUGIN_API_VERSION 1

#ifdef __cplusplus
extern "C" {
#endif

/* Эти функции плагин экспортирует (extern "C", видимость default): */

/* Версия API, под которую собран плагин (SOFTPHONE_PLUGIN_API_VERSION). */
typedef int (*sp_api_version_fn)(void);
/* Короткое имя для строки статуса. Указатель должен жить вечно. */
typedef const char *(*sp_name_fn)(void);
/* Создать экземпляр. NULL = не смог (плагин будет пропущен). */
typedef void *(*sp_create_fn)(int sample_rate, const char *config_path);
/* Обработать count сэмплов НА МЕСТЕ (моно). */
typedef void (*sp_process_fn)(void *instance, int16_t *samples, int count);
/* Освободить экземпляр. */
typedef void (*sp_destroy_fn)(void *instance);
/* НЕОБЯЗАТЕЛЬНО: обработать count пар сэмплов НА МЕСТЕ (стерео, цепочка
 * наушников). */
typedef void (*sp_process_stereo_fn)(void *instance, int16_t *left,
                                     int16_t *right, int count);

#define SP_SYM_API_VERSION    "softphone_plugin_api_version"
#define SP_SYM_NAME           "softphone_plugin_name"
#define SP_SYM_CREATE         "softphone_plugin_create"
#define SP_SYM_PROCESS        "softphone_plugin_process"
#define SP_SYM_PROCESS_STEREO "softphone_plugin_process_stereo"
#define SP_SYM_DESTROY        "softphone_plugin_destroy"
#define SP_SYM_PARAMS         "softphone_plugin_params"

/* НЕОБЯЗАТЕЛЬНО: описание настраиваемых параметров плагина. По нему окно
 * "Аудио параметры" рисует ползунки и создаёт конфиг, если его ещё нет.
 *   key      имя параметра в конфиге (ключ=значение)
 *   def      значение по умолчанию
 *   min,max  допустимые пределы (ползунок)
 *   step     шаг: 0 - плавно; 1 - целые; min=0,max=1,step=1 - переключатель
 *   comment  краткое пояснение (одна строка), попадает и в конфиг
 * Массив статический, живёт, пока загружен плагин. */
typedef struct sp_param {
    const char *key;
    double def, min, max, step;
    const char *comment;
} sp_param;
typedef const sp_param *(*sp_params_fn)(int *count);

#ifdef __cplusplus
}
#endif

#define SP_EXPORT extern "C" __attribute__((visibility("default")))
