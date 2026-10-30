/**
 * @file echo_church_plugin.cpp  Эхо "церковь": большой гулкий зал,
 * долгий хвост (по умолчанию ~3 с), приглушённые верха.
 */
#include "reverb_common.h"

namespace {
const sp::Param kParams[] = {
    {"rt60", 3.0, 0.5, 6, 0, "Время спада гула на 60 дБ, секунд (церковь 2-5; больше = гуще и дольше)"},
    {"damping", 0.35, 0, 0.95, 0, "Глушение верхов в хвосте 0..0.95 (больше = глуше, каменные своды ~0.3-0.5)"},
    {"dry", 0.8, 0, 1, 0, "Уровень прямого голоса (0..1)"},
    {"wet", 0.6, 0, 1.5, 0, "Уровень эха (0..1.5)"},
};
}

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "эхо-церковь"; }
SP_EXPORT_PARAMS(kParams)

SP_EXPORT void *softphone_plugin_create(int rate, const char *conf_path)
{
    sp::Conf c(conf_path, "Haiku Softphone, плагин echo_church (эхо-церковь).",
               kParams, 4);
    static const double comb[4] = {61.3, 73.7, 89.9, 103.1}; // мс
    static const double ap[2] = {5.0, 1.7};
    sp::Reverb *r = new sp::Reverb();
    r->Init(rate, comb, ap, c("rt60"), c("damping"), c("dry"), c("wet"));
    return r;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *s, int n)
{
    sp::Reverb *r = static_cast<sp::Reverb *>(inst);
    for (int i = 0; i < n; ++i)
        s[i] = sp::ToS16(r->Process(s[i]));
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<sp::Reverb *>(inst);
}
