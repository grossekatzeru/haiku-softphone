/**
 * @file badline_plugin.cpp  "Плохая связь": имитация плохого канала, чтобы
 * вежливо сказать "что-то со связью, я перезвоню".
 *
 * Состав эффекта (каждый кусок настраивается или отключается нулём):
 *  - провалы: голос пропадает на 40-250 мс;
 *  - заикание: кусок голоса повторяется (потеря пакетов);
 *  - плавающая громкость (замирание сигнала);
 *  - сужение полосы 300-2800 Гц (глухой "телефонный" тембр);
 *  - шипение линии и треск (редкие щелчки).
 * Параметр intensity масштабирует всё сразу (0 = выкл, 1 = как задано).
 * Ставьте плагин ПОСЛЕДНИМ в цепочке (после гейта и эха).
 */
#include "plugin_util.h"

namespace {

const sp::Param kParams[] = {
    {"intensity", 1.0, 0, 2, 0, "Общая сила эффекта 0..2 (0 = выключено)"},
    {"dropout_per_min", 10, 0, 60, 1, "Сколько раз в минуту голос пропадает"},
    {"dropout_min_ms", 40, 10, 500, 1, "Минимальная длина провала, мс"},
    {"dropout_max_ms", 250, 20, 1000, 1, "Максимальная длина провала, мс"},
    {"stutter_per_min", 8, 0, 60, 1, "Сколько раз в минуту голос \"заедает\" (повтор куска)"},
    {"stutter_min_ms", 60, 10, 500, 1, "Минимальная длина заикания, мс"},
    {"stutter_max_ms", 180, 20, 1000, 1, "Максимальная длина заикания, мс"},
    {"fade_depth", 0.4, 0, 1, 0, "Глубина плавающей громкости 0..1"},
    {"bandlimit", 1, 0, 1, 1, "1 = сузить полосу 300-2800 Гц (глухой тембр), 0 = нет"},
    {"noise_db", -36, -90, -20, 1, "Шипение линии, дБ от полной шкалы (-30 громко, -45 тихо, -90 нет)"},
    {"crackle_per_sec", 3, 0, 20, 1, "Треск: щелчков в секунду"},
    {"crackle_db", -14, -40, 0, 1, "Громкость щелчков, дБ от полной шкалы"},
};

struct Bad {
    int rate;
    sp::Rng rng;
    double intensity;
    float dropoutP, stutterP, cracklP;
    int dropMin, dropMax, stutMin, stutMax;
    float fadeDepth, noiseAmp, crackAmp;
    bool band;

    // состояние
    int muteLeft = 0;
    float gain = 1.0f;
    static const int kHist = 200;      // 25 мс при 8 кГц
    int16_t hist[kHist];
    int histPos = 0;
    int16_t loop[kHist];
    int loopPos = 0, stutterLeft = 0;
    double fadeP1 = 0, fadeP2 = 0;
    sp::Biquad hp, lp;
};

int RandRange(sp::Rng &r, int lo, int hi)
{
    if (hi <= lo)
        return lo;
    return lo + (int)(r.Uni() * (hi - lo + 1));
}

} // namespace

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "плохая связь"; }
SP_EXPORT_PARAMS(kParams)

SP_EXPORT void *softphone_plugin_create(int rate, const char *conf_path)
{
    sp::Conf c(conf_path, "Haiku Softphone, плагин badline (плохая связь).",
               kParams, 12);
    Bad *b = new Bad();
    b->rate = rate;
    b->rng.Seed(sp::TimeSeed());
    b->intensity = sp::ClampD(c("intensity"), 0.0, 2.0);
    const double k = b->intensity;
    b->dropoutP = float(c("dropout_per_min") * k / 60.0 / rate);
    b->stutterP = float(c("stutter_per_min") * k / 60.0 / rate);
    b->cracklP = float(c("crackle_per_sec") * k / rate);
    b->dropMin = (int)(c("dropout_min_ms") * rate / 1000.0);
    b->dropMax = (int)(c("dropout_max_ms") * rate / 1000.0);
    b->stutMin = (int)(c("stutter_min_ms") * rate / 1000.0);
    b->stutMax = (int)(c("stutter_max_ms") * rate / 1000.0);
    b->fadeDepth = (float)sp::ClampD(c("fade_depth") * k, 0.0, 0.95);
    b->noiseAmp = (float)(32767.0 * pow(10.0, c("noise_db") / 20.0) * k);
    b->crackAmp = (float)(32767.0 * pow(10.0, c("crackle_db") / 20.0));
    b->band = c("bandlimit") != 0 && k > 0;
    memset(b->hist, 0, sizeof(b->hist));
    memset(b->loop, 0, sizeof(b->loop));
    b->hp.SetHighpass(rate, 300.0, 0.7071);
    b->lp.SetLowpass(rate, 2800.0, 0.7071);
    return b;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *s, int n)
{
    Bad *b = static_cast<Bad *>(inst);
    if (b->intensity <= 0.0)
        return;

    const float rampCoef = 1.0f - expf(-1.0f / (0.002f * b->rate)); // ~2 мс
    for (int i = 0; i < n; ++i) {
        const int16_t in = s[i];

        // история входа (для заикания)
        b->hist[b->histPos] = in;
        if (++b->histPos >= Bad::kHist)
            b->histPos = 0;

        // новые события
        if (b->muteLeft <= 0 && b->rng.Uni() < b->dropoutP)
            b->muteLeft = RandRange(b->rng, b->dropMin, b->dropMax);
        if (b->stutterLeft <= 0 && b->muteLeft <= 0
            && b->rng.Uni() < b->stutterP) {
            b->stutterLeft = RandRange(b->rng, b->stutMin, b->stutMax);
            for (int k = 0; k < Bad::kHist; ++k)  // снимок последних 25 мс
                b->loop[k] = b->hist[(b->histPos + k) % Bad::kHist];
            b->loopPos = 0;
        }

        float v = in;
        if (b->stutterLeft > 0) {
            v = b->loop[b->loopPos];
            if (++b->loopPos >= Bad::kHist)
                b->loopPos = 0;
            --b->stutterLeft;
        }

        // плавающая громкость: две медленные "несинхронные" волны
        if (b->fadeDepth > 0) {
            b->fadeP1 += 0.31 / b->rate;
            b->fadeP2 += 0.113 / b->rate;
            double w = 0.5 * (sin(2 * M_PI * b->fadeP1) + sin(2 * M_PI * b->fadeP2));
            v *= float(1.0 - b->fadeDepth * (0.5 + 0.5 * w));
        }

        // провал с короткими плавными краями
        const float target = b->muteLeft > 0 ? 0.0f : 1.0f;
        if (b->muteLeft > 0)
            --b->muteLeft;
        b->gain += (target - b->gain) * rampCoef;
        v *= b->gain;

        if (b->band)
            v = b->lp.Process(b->hp.Process(v));

        // шипение линии и треск добавляются ПОСЛЕ провалов - как в жизни,
        // линия шумит и когда голос пропал
        v += b->rng.Bi() * b->noiseAmp;
        if (b->rng.Uni() < b->cracklP)
            v += b->rng.Bi() * b->crackAmp;

        s[i] = sp::ToS16(v);
    }
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<Bad *>(inst);
}
