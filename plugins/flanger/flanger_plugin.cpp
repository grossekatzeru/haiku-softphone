/**
 * @file flanger_plugin.cpp  Фленджер: короткая линия задержки, время
 * которой плавно качает НЧ-генератор; звук складывается с задержанным
 * (гребенчатый фильтр, "реактивный" свист), плюс обратная связь.
 */
#include "plugin_util.h"

#include <vector>

namespace {

const sp::Param kParams[] = {
    {"rate_hz", 0.3, 0.05, 5, 0, "Скорость качания, Гц (0.1 медленно ... 3 быстро)"},
    {"delay_ms", 3.0, 0.5, 10, 0, "Средняя задержка, мс (0.5..10)"},
    {"depth_ms", 2.0, 0, 9, 0, "Размах качания задержки, мс (не больше delay_ms-0.3)"},
    {"feedback", 0.5, -0.9, 0.9, 0, "Обратная связь (-0.9..0.9; больше по модулю = звонче)"},
    {"mix", 0.5, 0, 1, 0, "Доля обработанного звука 0..1 (0.5 = самый заметный эффект)"},
};

struct Flanger {
    std::vector<float> buf;
    int w = 0;
    double phase = 0, inc = 0;
    double center = 0, depth = 0;
    float fb = 0, mix = 0.5f;
};

} // namespace

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "фленджер"; }
SP_EXPORT_PARAMS(kParams)

SP_EXPORT void *softphone_plugin_create(int rate, const char *conf_path)
{
    sp::Conf c(conf_path, "Haiku Softphone, плагин flanger (фленджер).", kParams, 5);
    Flanger *f = new Flanger();
    double delayMs = sp::ClampD(c("delay_ms"), 0.5, 10.0);
    double depthMs = sp::ClampD(c("depth_ms"), 0.0, delayMs - 0.3);
    f->center = delayMs * rate / 1000.0;
    f->depth = depthMs * rate / 1000.0;
    f->inc = sp::ClampD(c("rate_hz"), 0.01, 20.0) / rate;
    f->fb = (float)sp::ClampD(c("feedback"), -0.9, 0.9);
    f->mix = (float)sp::ClampD(c("mix"), 0.0, 1.0);
    f->buf.assign((size_t)(f->center + f->depth) + 4, 0.0f);
    return f;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *s, int n)
{
    Flanger *f = static_cast<Flanger *>(inst);
    const int size = (int)f->buf.size();
    for (int i = 0; i < n; ++i) {
        double d = f->center + f->depth * sin(2.0 * M_PI * f->phase);
        f->phase += f->inc;
        if (f->phase >= 1.0)
            f->phase -= 1.0;

        double rp = double(f->w) - d;
        while (rp < 0)
            rp += size;
        int i0 = (int)rp;
        float frac = float(rp - i0);
        int i1 = i0 + 1 >= size ? 0 : i0 + 1;
        float delayed = f->buf[i0] * (1.0f - frac) + f->buf[i1] * frac;

        float x = s[i];
        f->buf[f->w] = x + f->fb * delayed;
        if (++f->w >= size)
            f->w = 0;

        s[i] = sp::ToS16(x * (1.0f - f->mix) + delayed * f->mix);
    }
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<Flanger *>(inst);
}
