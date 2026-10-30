/**
 * @file light_hall_plugin.cpp  Плагин "Светлый, лёгкий холл" для НАУШНИКОВ
 * Haiku Softphone (цепочка H*_имя.so). Самодостаточный: заголовки софтфона
 * для сборки не нужны.
 *
 * Стерео-ревербератор по схеме Schroeder/Moorer ("Freeverb"):
 *   - вход: ваш стерео-сигнал (например, с H20_stereo_expander) сохраняется
 *     как есть (dry), а реверберация строится от его моно-суммы;
 *   - 8 параллельных гребёнчатых фильтров с демпфированием + 4 последовательных
 *     all-pass фильтра на каждый канал; длины для левого и правого канала
 *     немного разные - хвост получается широким и "обнимающим";
 *   - предзадержка, чтобы голос оставался чётким, а холл начинался чуть позже;
 *   - "светлый": слабое демпфирование верхних частот, хвост короткий (~1 с).
 *
 * Порядок в цепочке наушников: H10_compressor -> H20_stereo_expander ->
 * H30_light_hall (холл ПОСЛЕДНИМ, он получает стерео от экспандера).
 */
#include <stdint.h>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <vector>

#define SOFTPHONE_PLUGIN_API_VERSION 1
#define SP_EXPORT extern "C" __attribute__((visibility("default")))

namespace {

struct Comb {
    std::vector<float> buf;
    int idx = 0;
    float filt = 0.0f;
    void Init(int n) { buf.assign(n < 1 ? 1 : n, 0.0f); idx = 0; filt = 0.0f; }
    inline float Tick(float x, float fb, float damp)
    {
        float y = buf[idx];
        filt = y * (1.0f - damp) + filt * damp;   // ФНЧ в петле = демпфирование
        buf[idx] = x + filt * fb;
        if (++idx >= (int)buf.size()) idx = 0;
        return y;
    }
};

struct Allpass {
    std::vector<float> buf;
    int idx = 0;
    void Init(int n) { buf.assign(n < 1 ? 1 : n, 0.0f); idx = 0; }
    inline float Tick(float x)
    {
        const float g = 0.5f;
        float b = buf[idx];
        float y = b - x;
        buf[idx] = x + b * g;
        if (++idx >= (int)buf.size()) idx = 0;
        return y;
    }
};

struct Hall {
    int rate = 8000;
    // настройки
    float room = 0.55f;       // 0..1 размер/длина хвоста
    float damp = 0.15f;       // 0..1 демпфирование верхов (мало = светлее)
    float wet = 0.22f;        // 0..1 уровень реверберации
    float predelay_ms = 12.0f;
    float width = 1.0f;       // 0..1 стереоширина хвоста

    static const int kCombs = 8, kAllpass = 4;
    Comb cl[kCombs], cr[kCombs];
    Allpass al[kAllpass], ar[kAllpass];
    std::vector<float> pre;   // линия предзадержки
    int preIdx = 0, preLen = 1;
    float fb = 0.8f;
    float wet1 = 0, wet2 = 0; // левый/правый микс с учётом ширины
};

float Clamp(double v, double lo, double hi) { return (float)(v < lo ? lo : (v > hi ? hi : v)); }

void LoadConfig(Hall *h, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        f = fopen(path, "w");
        if (f) {
            fprintf(f,
                "# Haiku Softphone, плагин light_hall (светлый, лёгкий холл).\n"
                "# Только для наушников: файл H<номер>_light_hall.so.\n"
                "# Изменения применяются со следующего звонка.\n"
                "#\n"
                "# room: размер холла = длина хвоста, 0..1 (0.55 = около секунды).\n"
                "room=%.2f\n"
                "#\n"
                "# damp: гашение верхних частот в хвосте, 0..1. Мало - \"светлый\"\n"
                "# воздушный звук, много - тёплый и глухой.\n"
                "damp=%.2f\n"
                "#\n"
                "# wet: уровень реверберации, 0..1. 0.15-0.30 - лёгкий холл,\n"
                "# выше - голос теряется в эхе.\n"
                "wet=%.2f\n"
                "#\n"
                "# predelay_ms: пауза перед началом холла, 0..60 мс. Чем больше,\n"
                "# тем чётче голос.\n"
                "predelay_ms=%.1f\n"
                "#\n"
                "# width: стереоширина хвоста, 0 (моно) .. 1 (максимум).\n"
                "width=%.2f\n",
                h->room, h->damp, h->wet, h->predelay_ms, h->width);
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
        if (!strcmp(line, "room"))             h->room = Clamp(v, 0.0, 1.0);
        else if (!strcmp(line, "damp"))        h->damp = Clamp(v, 0.0, 0.95);
        else if (!strcmp(line, "wet"))         h->wet = Clamp(v, 0.0, 1.0);
        else if (!strcmp(line, "predelay_ms")) h->predelay_ms = Clamp(v, 0.0, 60.0);
        else if (!strcmp(line, "width"))       h->width = Clamp(v, 0.0, 1.0);
    }
    fclose(f);
}

inline float Clip(float v)
{
    return v > 32767.0f ? 32767.0f : (v < -32768.0f ? -32768.0f : v);
}

// Один отсчёт: вход - стерео пара, выход - ТОЛЬКО реверберация (wet)
inline void Tick(Hall *h, float inL, float inR, float &wetL, float &wetR)
{
    float mono = 0.5f * (inL + inR);

    // предзадержка
    float x = h->pre[h->preIdx];
    h->pre[h->preIdx] = mono;
    if (++h->preIdx >= h->preLen) h->preIdx = 0;

    const float in = x * 0.06f; // нормировка суммы 8 гребёнок
    float sl = 0, sr = 0;
    for (int i = 0; i < Hall::kCombs; ++i) {
        sl += h->cl[i].Tick(in, h->fb, h->damp);
        sr += h->cr[i].Tick(in, h->fb, h->damp);
    }
    for (int i = 0; i < Hall::kAllpass; ++i) {
        sl = h->al[i].Tick(sl);
        sr = h->ar[i].Tick(sr);
    }
    // ширина: 1 = каналы независимы, 0 = оба канала = среднее
    wetL = sl * h->wet1 + sr * h->wet2;
    wetR = sr * h->wet1 + sl * h->wet2;
}

} // namespace

SP_EXPORT int softphone_plugin_api_version(void) { return SOFTPHONE_PLUGIN_API_VERSION; }
SP_EXPORT const char *softphone_plugin_name(void) { return "светлый холл"; }

// Описание параметров для окна настроек (см. plugin_api.h)
struct SpParam { const char *key; double def, min, max, step; const char *comment; };
static const SpParam kParams[] = {
    {"room", 0.55, 0, 1, 0, "Размер холла = длина хвоста"},
    {"damp", 0.15, 0, 0.95, 0, "Гашение верхов в хвосте (мало - светлее)"},
    {"wet", 0.22, 0, 1, 0, "Уровень реверберации"},
    {"predelay_ms", 12, 0, 60, 1, "Пауза перед началом холла, мс"},
    {"width", 1, 0, 1, 0, "Стереоширина хвоста (0 - моно)"},
};
SP_EXPORT const SpParam *softphone_plugin_params(int *n)
{
    *n = (int)(sizeof(kParams) / sizeof(kParams[0]));
    return kParams;
}

SP_EXPORT void *softphone_plugin_create(int sample_rate, const char *config_path)
{
    Hall *h = new Hall();
    h->rate = sample_rate;
    LoadConfig(h, config_path);

    // Длины линий Freeverb (для 44.1 кГц), пересчитанные на нашу частоту.
    // Правый канал сдвинут на 23 (в тех же единицах) - разные хвосты L и R.
    static const int combT[Hall::kCombs] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
    static const int allT[Hall::kAllpass] = {556, 441, 341, 225};
    const double k = sample_rate / 44100.0;
    for (int i = 0; i < Hall::kCombs; ++i) {
        h->cl[i].Init((int)lround(combT[i] * k));
        h->cr[i].Init((int)lround((combT[i] + 23) * k));
    }
    for (int i = 0; i < Hall::kAllpass; ++i) {
        h->al[i].Init((int)lround(allT[i] * k));
        h->ar[i].Init((int)lround((allT[i] + 23) * k));
    }

    h->preLen = (int)lround(sample_rate * h->predelay_ms / 1000.0);
    if (h->preLen < 1) h->preLen = 1;
    h->pre.assign(h->preLen, 0.0f);

    // room 0..1 -> обратная связь 0.70..0.93 (хвост ~0.5..3 с)
    h->fb = 0.70f + 0.23f * h->room;
    // уровень: wet * 3 - как в Freeverb (сумма гребёнок "тихая")
    float w = h->wet * 3.0f;
    h->wet1 = w * (0.5f + 0.5f * h->width);
    h->wet2 = w * (0.5f - 0.5f * h->width);
    return h;
}

SP_EXPORT void softphone_plugin_process_stereo(void *instance, int16_t *left,
                                               int16_t *right, int count)
{
    Hall *h = static_cast<Hall *>(instance);
    if (!h || h->wet <= 0.0f)
        return;
    const float dry = 1.0f - 0.35f * h->wet; // чуть убавляем сухой, чтобы не разгонять уровень
    for (int i = 0; i < count; ++i) {
        float l = left[i], r = right[i], wl, wr;
        Tick(h, l, r, wl, wr);
        left[i]  = (int16_t)Clip(l * dry + wl);
        right[i] = (int16_t)Clip(r * dry + wr);
    }
}

/* Моно-вариант (если плагин положили в цепочку микрофона): тот же холл,
 * оба канала сводятся в один. */
SP_EXPORT void softphone_plugin_process(void *instance, int16_t *samples, int count)
{
    Hall *h = static_cast<Hall *>(instance);
    if (!h || h->wet <= 0.0f)
        return;
    const float dry = 1.0f - 0.35f * h->wet;
    for (int i = 0; i < count; ++i) {
        float x = samples[i], wl, wr;
        Tick(h, x, x, wl, wr);
        samples[i] = (int16_t)Clip(x * dry + 0.5f * (wl + wr));
    }
}

SP_EXPORT void softphone_plugin_destroy(void *instance)
{
    delete static_cast<Hall *>(instance);
}
