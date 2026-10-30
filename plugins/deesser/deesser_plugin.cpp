/**
 * @file deesser_plugin.cpp  "Де-эссер": подавитель свистящих "с", "ш", "щ".
 * Полосовой фильтр ищет свистящий диапазон, детектор огибающей меряет его
 * уровень; когда он выше порога, весь сигнал приглушается (сжатие по ratio).
 */
#include "plugin_util.h"

namespace {

const sp::Param kParams[] = {
    {"threshold_db", -26, -45, 0, 1,
     "Порог, дБ: свист громче него подавляется. Едкое \"с\" остаётся - ПОНИЗЬТЕ (до -32), глушит обычные слова - ПОВЫСЬТЕ"},
    {"ratio", 4, 1, 10, 0.5,
     "Сила подавления: 1 = выкл, 4 = норма, 8 = жёстко"},
    {"center_hz", 3500, 2500, 3800, 100,
     "Центр полосы поиска свиста, Гц (на 8 кГц свист лежит около 3-3.8 кГц)"},
};

struct DeEsser {
    float threshold_db = -26, ratio = 4;
    float b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;   // полосовой фильтр
    float envelope = 0;
    float ga = 0, gr = 0;                                          // атака / релиз огибающей
};

} // namespace

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "де-эссер"; }
SP_EXPORT_PARAMS(kParams)

SP_EXPORT void *softphone_plugin_create(int rate, const char *conf_path)
{
    sp::Conf c(conf_path, "Haiku Softphone, плагин deesser (подавитель свистящих).", kParams, 3);
    DeEsser *s = new DeEsser();
    s->threshold_db = (float)sp::ClampD(c("threshold_db"), -60.0, 0.0);
    s->ratio = (float)sp::ClampD(c("ratio"), 1.0, 20.0);

    double fc = sp::ClampD(c("center_hz"), 1000.0, rate * 0.45);   // не выше Найквиста
    double q = 1.0;
    double w0 = 2.0 * M_PI * fc / rate, alpha = sin(w0) / (2.0 * q);
    double cw = cos(w0), a0 = 1.0 + alpha;
    s->b0 = float(alpha / a0);
    s->b2 = float(-alpha / a0);
    s->a1 = float((-2.0 * cw) / a0);
    s->a2 = float((1.0 - alpha) / a0);

    s->ga = expf(-1.0f / (0.002f * rate));    // атака ~2 мс
    s->gr = expf(-1.0f / (0.015f * rate));    // релиз ~15 мс
    return s;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *samples, int count)
{
    DeEsser *s = static_cast<DeEsser *>(inst);
    if (!s || s->ratio <= 1.0f)
        return;

    for (int i = 0; i < count; ++i) {
        float x = samples[i];

        float band = s->b0 * x + s->z1;                 // свистящий диапазон
        s->z1 = s->b1 * x - s->a1 * band + s->z2;
        s->z2 = s->b2 * x - s->a2 * band;

        float a = std::fabs(band / 32768.0f);
        float k = a > s->envelope ? s->ga : s->gr;
        s->envelope = a + k * (s->envelope - a);

        float env_db = 20.0f * log10f(s->envelope + 1e-6f);
        float gain = 1.0f;
        if (env_db > s->threshold_db) {
            float over = env_db - s->threshold_db;
            float target = s->threshold_db + over / s->ratio;
            gain = powf(10.0f, (target - env_db) / 20.0f);
        }
        samples[i] = sp::ToS16(x * gain);
    }
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<DeEsser *>(inst);
}
