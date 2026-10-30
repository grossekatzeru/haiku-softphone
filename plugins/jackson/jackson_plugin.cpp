/**
 * @file jackson_plugin.cpp  "Майкл Джексон" (шуточный): хорус-даблер.
 * Два "бэк-вокалиста" - копии голоса с плавающей задержкой (два независимых
 * НЧ-генератора), смешиваются с оригиналом.
 */
#include "plugin_util.h"

#include <vector>

namespace {

const sp::Param kParams[] = {
    {"dry", 0.65, 0, 1, 0, "Доля чистого голоса 0..1"},
    {"wet", 0.55, 0, 1, 0, "Доля двойников 0..1"},
    {"delay_ms", 14, 5, 30, 1, "Средняя задержка двойников, мс"},
    {"depth_ms", 5, 0, 10, 0.5, "Размах качания задержки, мс (не больше delay_ms-2)"},
    {"lfo1_hz", 0.43, 0.1, 2, 0, "Скорость качания первого двойника, Гц"},
    {"lfo2_hz", 0.73, 0.1, 2, 0, "Скорость качания второго двойника, Гц"},
};

struct Jackson {
    std::vector<float> buf;
    int w = 0;
    double ph1 = 0, ph2 = 0, st1 = 0, st2 = 0;
    double center = 0, depth = 0;
    float dry = 0.65f, wet = 0.55f;
};

inline float ReadFrac(const std::vector<float> &buf, int w, double delay)
{
    const int size = (int)buf.size();
    double rp = (double)w - delay;
    while (rp < 0)
        rp += size;
    int i0 = (int)rp;
    if (i0 >= size)
        i0 = 0;
    float frac = (float)(rp - i0);
    int i1 = i0 + 1 >= size ? 0 : i0 + 1;
    return buf[i0] * (1.0f - frac) + buf[i1] * frac;
}

} // namespace

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "Майкл Джексон"; }
SP_EXPORT_PARAMS(kParams)

SP_EXPORT void *softphone_plugin_create(int rate, const char *conf_path)
{
    sp::Conf c(conf_path, "Haiku Softphone, плагин jackson (хорус-даблер).", kParams, 6);
    Jackson *s = new Jackson();
    double delayMs = sp::ClampD(c("delay_ms"), 5.0, 30.0);
    double depthMs = sp::ClampD(c("depth_ms"), 0.0, delayMs - 2.0);
    s->center = delayMs * rate / 1000.0;
    s->depth = depthMs * rate / 1000.0;
    s->st1 = 2.0 * M_PI * sp::ClampD(c("lfo1_hz"), 0.05, 10.0) / rate;
    s->st2 = 2.0 * M_PI * sp::ClampD(c("lfo2_hz"), 0.05, 10.0) / rate;
    s->dry = (float)sp::ClampD(c("dry"), 0.0, 1.0);
    s->wet = (float)sp::ClampD(c("wet"), 0.0, 1.0);
    // второй двойник слышит задержку на 10% длиннее и качает на 80% размаха
    s->buf.assign((size_t)(s->center * 1.1 + s->depth) + 100, 0.0f);
    return s;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *samples, int count)
{
    Jackson *s = static_cast<Jackson *>(inst);
    if (!s)
        return;
    const int size = (int)s->buf.size();
    for (int i = 0; i < count; ++i) {
        float x = samples[i];
        s->buf[s->w] = x;

        double d1 = s->center + s->depth * sin(s->ph1);
        double d2 = s->center * 1.1 + s->depth * 0.8 * cos(s->ph2);
        s->ph1 += s->st1;
        if (s->ph1 >= 2.0 * M_PI) s->ph1 -= 2.0 * M_PI;
        s->ph2 += s->st2;
        if (s->ph2 >= 2.0 * M_PI) s->ph2 -= 2.0 * M_PI;

        float v1 = ReadFrac(s->buf, s->w, d1);
        float v2 = ReadFrac(s->buf, s->w, d2);
        if (++s->w >= size)
            s->w = 0;

        samples[i] = sp::ToS16(x * s->dry + (v1 + v2) * 0.5f * s->wet);
    }
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<Jackson *>(inst);
}
