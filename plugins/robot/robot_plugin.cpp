/**
 * @file robot_plugin.cpp  "Робот" (шуточный): кольцевая модуляция голоса
 * низкой несущей частотой + короткий гребенчатый фильтр с обратной связью
 * (металлический отзвук).
 */
#include "plugin_util.h"

#include <vector>

namespace {

const sp::Param kParams[] = {
    {"carrier_hz", 90, 30, 400, 1, "Несущая частота робота, Гц (ниже - грубее, выше - \"звонче\")"},
    {"mix", 0.75, 0, 1, 0, "Доля робота 0..1 (остальное - оригинал)"},
    {"feedback", 0.45, 0, 0.9, 0, "Обратная связь металлического отзвука 0..0.9"},
    {"delay_ms", 11, 2, 30, 1, "Длина отзвука, мс (резонанс около 1000/delay_ms Гц)"},
};

struct Robot {
    std::vector<float> buf;
    int w = 0;
    double phase = 0, step = 0;
    float mix = 0.75f, fb = 0.45f;
};

} // namespace

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "Робот"; }
SP_EXPORT_PARAMS(kParams)

SP_EXPORT void *softphone_plugin_create(int rate, const char *conf_path)
{
    sp::Conf c(conf_path, "Haiku Softphone, плагин robot (робот).", kParams, 4);
    Robot *s = new Robot();
    s->step = 2.0 * M_PI * sp::ClampD(c("carrier_hz"), 10.0, rate * 0.45) / rate;
    s->mix = (float)sp::ClampD(c("mix"), 0.0, 1.0);
    s->fb = (float)sp::ClampD(c("feedback"), 0.0, 0.9);
    size_t n = (size_t)(sp::ClampD(c("delay_ms"), 1.0, 50.0) * rate / 1000.0);
    s->buf.assign(n < 1 ? 1 : n, 0.0f);
    return s;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *samples, int count)
{
    Robot *s = static_cast<Robot *>(inst);
    if (!s)
        return;
    const int size = (int)s->buf.size();
    for (int i = 0; i < count; ++i) {
        float x = samples[i];

        float mod = x * (float)sin(s->phase);            // кольцевая модуляция
        s->phase += s->step;
        if (s->phase >= 2.0 * M_PI)
            s->phase -= 2.0 * M_PI;

        float robot = mod + s->buf[s->w] * s->fb;        // отзвук: самый старый сэмпл буфера
        s->buf[s->w] = robot;
        if (++s->w >= size)
            s->w = 0;

        samples[i] = sp::ToS16(x * (1.0f - s->mix) + robot * s->mix);
    }
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<Robot *>(inst);
}
