/**
 * @file compressor_plugin.cpp  Самостоятельный плагин "Компрессор речи" для Haiku Softphone
 */
#include <stdint.h>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstdio>

#define SOFTPHONE_PLUGIN_API_VERSION 1
#define SP_EXPORT extern "C" __attribute__((visibility("default")))
// описание параметра для окна настроек (то же, что sp_param в plugin_api.h)
struct sp_param { const char *key; double def, min, max, step; const char *comment; };

// Структура внутреннего состояния компрессора
struct CompressorState {
    int rate;
    
    // Настраиваемые параметры из файла конфигурации
    float threshold_db;
    float ratio;
    float attack_ms;
    float release_ms;
    float make_up_gain_db;
    
    // Внутренние переменные динамики процессора
    float envelope;
    float makeup_gain;
};

// Функция безопасного разбора параметров конфигурации по принципу gate_plugin
static void LoadConfig(CompressorState *g, const char *path)
{
    // Значения по умолчанию (оптимальные для выравнивания тихой и громкой речи)
    g->threshold_db = -24.0f;     // Порог срабатывания
    g->ratio = 3.0f;              // Мягкое сжатие 3:1
    g->attack_ms = 5.0f;          // Быстрая атака 5 мс
    g->release_ms = 150.0f;       // Плавное восстановление 150 мс
    g->make_up_gain_db = 8.0f;    // Подтягиваем тихий звук на +8 дБ

    FILE *f = fopen(path, "r");
    if (!f) {
        // Если файла конфига нет — создаем его с подробными русскими комментариями
        f = fopen(path, "w");
        if (f) {
            fprintf(f,
                "# Haiku Softphone, плагин compressor (Компрессор речи).\n"
                "# Изменения применяются со следующего звонка.\n"
                "#\n"
                "# threshold_db: Порог в дБ, выше которого звук начинает сжиматься (-40..0).\n"
                "threshold_db=%.1f\n"
                "#\n"
                "# ratio: Коэффициент сжатия громких звуков (1.0 = выкл, 3.0 = средне, 10.0 = лимитер).\n"
                "ratio=%.1f\n"
                "#\n"
                "# attack_ms: Как быстро компрессор зажимает громкий всплеск звука в миллисекундах.\n"
                "attack_ms=%.1f\n"
                "#\n"
                "# release_ms: Как плавно возвращается громкость после падения сигнала в миллисекундах.\n"
                "release_ms=%.1f\n"
                "#\n"
                "# make_up_gain_db: На сколько дБ принудительно поднять общую громкость (+0..+20).\n"
                "# Идеально вытягивает тихий шепот, когда человек говорит далеко от микрофона.\n"
                "make_up_gain_db=%.1f\n",
                g->threshold_db, g->ratio, g->attack_ms, g->release_ms, g->make_up_gain_db);
            fclose(f);
        }
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        double v = atof(eq + 1);
        if (!strcmp(line, "threshold_db"))       g->threshold_db = (float)v;
        else if (!strcmp(line, "ratio"))          g->ratio = (float)(v < 1.0 ? 1.0 : v);
        else if (!strcmp(line, "attack_ms"))      g->attack_ms = (float)(v < 0.1 ? 0.1 : v);
        else if (!strcmp(line, "release_ms"))     g->release_ms = (float)(v < 1.0 ? 1.0 : v);
        else if (!strcmp(line, "make_up_gain_db")) g->make_up_gain_db = (float)v;
    }
    fclose(f);
}

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "компрессор"; }

// Описание параметров для окна настроек (см. plugin_api.h)
static const sp_param kParams[] = {
    {"threshold_db", -24, -40, 0, 1, "Порог, дБ: выше него звук сжимается"},
    {"ratio", 3, 1, 10, 0.5, "Степень сжатия (1 = выкл, 10 = лимитер)"},
    {"attack_ms", 5, 0.1, 100, 0.1, "Как быстро зажимается громкий звук, мс"},
    {"release_ms", 150, 1, 1000, 1, "Как плавно возвращается громкость, мс"},
    {"make_up_gain_db", 8, 0, 20, 1, "Подъём общей громкости, дБ"},
};
SP_EXPORT const sp_param *softphone_plugin_params(int *n)
{
    *n = (int)(sizeof(kParams) / sizeof(kParams[0]));
    return kParams;
}

SP_EXPORT void *softphone_plugin_create(int sample_rate, const char *config_path)
{
    CompressorState *state = new CompressorState();
    state->rate = sample_rate;
    state->envelope = 0.0f;
    
    LoadConfig(state, config_path);
    
    // Переводим компенсацию громкости из дБ в коэффициент умножения шкалы PCM
    state->makeup_gain = powf(10.0f, state->make_up_gain_db / 20.0f);
    
    return state;
}

SP_EXPORT void softphone_plugin_process(void *instance, int16_t *samples, int count)
{
    CompressorState *state = static_cast<CompressorState *>(instance);
    if (!state || state->ratio <= 1.0f) return;

    // Рассчитываем коэффициенты времени атаки и спада на основе частоты дискретизации
    float ga = expf(-1.0f / (state->attack_ms * 0.001f * state->rate));
    float gr = expf(-1.0f / (state->release_ms * 0.001f * state->rate));

    for (int i = 0; i < count; ++i) {
        float input = samples[i] / 32768.0f; // Нормализуем PCM к диапазону ±1.0
        float abs_input = std::fabs(input);

        // Интегрируем огибающую пикового детектора уровня
        if (abs_input > state->envelope) {
            state->envelope = abs_input + ga * (state->envelope - abs_input);
        } else {
            state->envelope = abs_input + gr * (state->envelope - abs_input);
        }

        // Переводим текущий уровень огибающей в логарифмические дБ шкалы Full Scale
        float env_db = 20.0f * log10f(state->envelope + 1e-6f);
        float gain_reduction = 1.0f;

        // Если сигнал превысил порог — вычисляем математику сжатия динамического диапазона
        if (env_db > state->threshold_db) {
            float overshoot = env_db - state->threshold_db;
            float target_db = state->threshold_db + (overshoot / state->ratio);
            gain_reduction = powf(10.0f, (target_db - env_db) / 20.0f);
        }

        // Применяем сжатие, умножаем на автоматическую компенсацию Make-up и возвращаем в 16-бит
        float compressed = input * gain_reduction * state->makeup_gain;
        float final_v = compressed * 32768.0f;

        // Финальный защитный лимитер от жесткого цифрового клиппинга
        if (final_v > 32767.0f) final_v = 32767.0f;
        if (final_v < -32768.0f) final_v = -32768.0f;

        samples[i] = (int16_t)final_v;
    }
}

SP_EXPORT void softphone_plugin_destroy(void *instance)
{
    CompressorState *state = static_cast<CompressorState *>(instance);
    if (state) {
        delete state;
    }
}

