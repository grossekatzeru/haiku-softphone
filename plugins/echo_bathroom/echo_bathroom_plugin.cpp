/**
 * @file echo_bathroom_plugin.cpp  Эхо "туалет/ванная": маленькая комната
 * с кафелем - короткий звонкий хвост (~1 с), верхи почти не глушатся.
 */
#include "reverb_common.h"

namespace {
const sp::Param kParams[] = {
    {"rt60", 1.1, 0.2, 3, 0, "Время спада на 60 дБ, секунд (кафельная ванная 0.8-1.5)"},
    {"damping", 0.08, 0, 0.95, 0, "Глушение верхов в хвосте 0..0.95 (кафель звонкий, поэтому мало)"},
    {"dry", 0.8, 0, 1, 0, "Уровень прямого голоса (0..1)"},
    {"wet", 0.55, 0, 1.5, 0, "Уровень эха (0..1.5)"},
};
}

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "эхо-ванная"; }
SP_EXPORT_PARAMS(kParams)

SP_EXPORT void *softphone_plugin_create(int rate, const char *conf_path)
{
    sp::Conf c(conf_path, "Haiku Softphone, плагин echo_bathroom (эхо-ванная).",
               kParams, 4);
    static const double comb[4] = {7.9, 11.3, 14.7, 17.9}; // мс
    static const double ap[2] = {3.1, 1.1};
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
