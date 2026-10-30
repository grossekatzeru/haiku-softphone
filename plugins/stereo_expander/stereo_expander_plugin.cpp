/**
 * @file stereo_expander_plugin.cpp  Плагин "Стерео-объём" для НАУШНИКОВ
 * (цепочка H*_имя.so). Автор идеи и первой версии - пользователь; здесь
 * переделан в настоящий стерео-плагин.
 *
 * Телефонный звонок моно, настоящего стерео в нём нет. Плагин делает
 * "псевдо-стерео": короткая задержка (~18 мс) подмешивается в левый и
 * правый каналы с ПРОТИВОПОЛОЖНЫМ знаком:
 *     L = x + a*d,   R = x - a*d,   где d = x, задержанный на delay_ms
 * Гребёнчатые фильтры в каналах получаются зеркальными, мозг считает голос
 * "широким". Сумма L+R даёт исходный моно-голос (при сведении в моно ничего
 * не портится).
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

struct StereoExpanderState {
    int rate;
    float width;       // 0..1
    float delay_ms;    // 5..40
    float *delay_buffer;
    int buffer_size;
    int write_index;
    int delay_samples;
    float gain;        // нормировка по уровню
};

static void LoadConfig(StereoExpanderState *g, const char *path)
{
    g->width = 0.70f;
    g->delay_ms = 18.0f;

    FILE *f = fopen(path, "r");
    if (!f) {
        f = fopen(path, "w");
        if (f) {
            fprintf(f,
                "# Haiku Softphone, плагин stereo_expander (псевдо-стерео).\n"
                "# Только для наушников: файл H<номер>_stereo_expander.so.\n"
                "# Изменения применяются со следующего звонка.\n"
                "#\n"
                "# width: ширина стереобазы (0.0 - моно ... 1.0 - максимум).\n"
                "# Слишком большие значения утомляют слух, 0.6..0.8 - комфортно.\n"
                "width=%.2f\n"
                "#\n"
                "# delay_ms: задержка в мс (5..40). Больше - просторнее, но\n"
                "# голос становится \"гулким\"; около 18 - естественный объём.\n"
                "delay_ms=%.1f\n",
                g->width, g->delay_ms);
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
        if (!strcmp(line, "width"))
            g->width = (float)(v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v));
        else if (!strcmp(line, "delay_ms"))
            g->delay_ms = (float)(v < 5.0 ? 5.0 : (v > 40.0 ? 40.0 : v));
    }
    fclose(f);
}

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "стерео-объём"; }

// Описание параметров для окна настроек (см. plugin_api.h)
static const sp_param kParams[] = {
    {"width", 0.7, 0, 1, 0, "Ширина стереобазы (0 - моно, 1 - максимум)"},
    {"delay_ms", 18, 5, 40, 1, "Задержка между каналами, мс (больше - просторнее)"},
};
SP_EXPORT const sp_param *softphone_plugin_params(int *n)
{
    *n = (int)(sizeof(kParams) / sizeof(kParams[0]));
    return kParams;
}

SP_EXPORT void *softphone_plugin_create(int sample_rate, const char *config_path)
{
    StereoExpanderState *s = new StereoExpanderState();
    s->rate = sample_rate;
    LoadConfig(s, config_path);

    s->delay_samples = (int)(sample_rate * s->delay_ms / 1000.0f);
    if (s->delay_samples < 1)
        s->delay_samples = 1;
    s->buffer_size = s->delay_samples + 1;
    s->delay_buffer = new float[s->buffer_size];
    memset(s->delay_buffer, 0, s->buffer_size * sizeof(float));
    s->write_index = 0;

    float a = s->width * 0.5f;
    s->gain = 1.0f / sqrtf(1.0f + a * a);
    return s;
}

static inline int16_t Clip16(float v)
{
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)v;
}

/* Обязательная моно-функция: у стерео-эффекта в моно смысла нет - ничего
 * не меняем (так плагин безвреден, если его по ошибке положили в цепочку
 * микрофона). */
SP_EXPORT void softphone_plugin_process(void *instance, int16_t *samples, int count)
{
    (void)instance; (void)samples; (void)count;
}

SP_EXPORT void softphone_plugin_process_stereo(void *instance, int16_t *left,
                                               int16_t *right, int count)
{
    StereoExpanderState *s = static_cast<StereoExpanderState *>(instance);
    if (!s || s->width <= 0.0f)
        return;
    const float a = s->width * 0.5f;

    for (int i = 0; i < count; ++i) {
        // вход - сумма каналов (на входе они обычно равны)
        float x = 0.5f * ((float)left[i] + (float)right[i]);

        s->delay_buffer[s->write_index] = x;
        int ri = s->write_index - s->delay_samples;
        if (ri < 0) ri += s->buffer_size;
        float d = s->delay_buffer[ri];
        if (++s->write_index >= s->buffer_size)
            s->write_index = 0;

        left[i]  = Clip16((x + a * d) * s->gain);
        right[i] = Clip16((x - a * d) * s->gain);
    }
}

SP_EXPORT void softphone_plugin_destroy(void *instance)
{
    StereoExpanderState *s = static_cast<StereoExpanderState *>(instance);
    if (s) {
        delete[] s->delay_buffer;
        delete s;
    }
}
