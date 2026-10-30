/**
 * @file example_gain_plugin.cpp  Минимальный шаблон плагина: усиление.
 *
 * Скопируйте как основу для своего фильтра (эхо, фленджер, ...).
 * Конфиг не используется (config_path игнорируется), коэффициент зашит.
 */
#include "plugin_api.h"

namespace {
struct Gain { float k; };
}

SP_EXPORT int softphone_plugin_api_version(void)
{
    return SOFTPHONE_PLUGIN_API_VERSION;
}

SP_EXPORT const char *softphone_plugin_name(void) { return "gain x1.5"; }

SP_EXPORT void *softphone_plugin_create(int /*sample_rate*/, const char * /*config_path*/)
{
    Gain *g = new Gain();
    g->k = 1.5f;
    return g;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *samples, int count)
{
    const float k = static_cast<Gain *>(inst)->k;
    for (int i = 0; i < count; ++i) {
        float v = samples[i] * k;
        if (v > 32767.0f) v = 32767.0f;
        if (v < -32768.0f) v = -32768.0f;
        samples[i] = (int16_t)v;
    }
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<Gain *>(inst);
}
