/**
 * @file lowcut_plugin.cpp  "Low-cut": фильтр высоких частот (срезает басовый
 * гул, "бубнение" и удары по микрофону). Бикуад Баттерворта 2-го порядка
 * (RBJ Audio EQ Cookbook), частота среза настраивается.
 */
#include "plugin_util.h"

namespace {

const sp::Param kParams[] = {
    {"cutoff_hz", 100, 50, 250, 1,
     "Частота среза, Гц (ниже неё звук срезается): 50 едва заметно, 100 норма, 250 телефонный"},
};

struct LowCut {
    sp::Biquad bq;
};

} // namespace

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "low-cut"; }
SP_EXPORT_PARAMS(kParams)

SP_EXPORT void *softphone_plugin_create(int rate, const char *conf_path)
{
    sp::Conf c(conf_path, "Haiku Softphone, плагин lowcut (срез низких частот).", kParams, 1);
    LowCut *s = new LowCut();
    double fc = sp::ClampD(c("cutoff_hz"), 20.0, rate * 0.4);
    s->bq.SetHighpass(rate, fc, 0.7071);
    return s;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *samples, int count)
{
    LowCut *s = static_cast<LowCut *>(inst);
    if (!s)
        return;
    for (int i = 0; i < count; ++i)
        samples[i] = sp::ToS16(s->bq.Process((float)samples[i]));
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<LowCut *>(inst);
}
