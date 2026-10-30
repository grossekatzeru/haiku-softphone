/**
 * @file gate_plugin.cpp  Плагин "мягкий шумовой гейт".
 *
 * Тише порога - звук приглушается (шипение микрофона не уходит
 * собеседнику), громче - проходит как есть. Решение по уровню каждого
 * кадра в 20 мс (RMS), гистерезис 6 дБ, удержание 200 мс, плавное
 * изменение усиления (открытие ~5 мс, закрытие ~80 мс).
 *
 * Конфиг gate.conf (создаётся при первом запуске):
 *   gate_db=-48         порог, дБ от полной шкалы. -90 и ниже = выключен
 *   gate_floor_db=-20   на сколько дБ глушить при закрытом гейте
 *   gate_debug=0        1 = печатать уровень в stderr раз в секунду
 */
#include "plugin_api.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

struct Gate {
    int rate;
    float thrDb = -48.0f;
    float floorDb = -20.0f;
    float floorGain = 0.1f;
    bool debug = false;
    bool enabled = true;

    bool open = false;
    int hang = 0;
    float gain = 1.0f;
    int debugCount = 0;
    // накопитель, чтобы анализировать ровно по 20 мс при любом count
    int frameLen;
    int filled = 0;
    double acc = 0;
};

void LoadConfig(Gate *g, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        f = fopen(path, "w");
        if (f) {
            fprintf(f,
                "# Haiku Softphone, плагин gate (шумовой гейт).\n"
                "# Изменения применяются со следующего звонка.\n"
                "#\n"
                "# Порог в дБ от полной шкалы (RMS за 20 мс). Тише - звук\n"
                "# приглушается, громче - проходит как есть.\n"
                "# Режет начало слов/тихую речь - ПОНИЗЬТЕ (например -55).\n"
                "# Шипение в паузах ещё слышно - ПОВЫСЬТЕ (например -42).\n"
                "# -90 и ниже - гейт выключен.\n"
                "gate_db=%.0f\n"
                "#\n"
                "# Насколько приглушать при закрытом гейте (дБ, 0 = не глушить).\n"
                "gate_floor_db=%.0f\n"
                "#\n"
                "# 1 - печатать в терминал уровень микрофона раз в секунду\n"
                "# (запускайте софтфон из Терминала). Помогает подобрать порог.\n"
                "gate_debug=0\n",
                g->thrDb, g->floorDb);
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
        if (!strcmp(line, "gate_db"))
            g->thrDb = (float)v;
        else if (!strcmp(line, "gate_floor_db"))
            g->floorDb = (float)(v > 0 ? 0 : v);
        else if (!strcmp(line, "gate_debug"))
            g->debug = (v != 0);
    }
    fclose(f);
}

void Frame(Gate *g, int16_t *s, int n, float levelDb)
{
    if (levelDb >= g->thrDb) {
        g->open = true;
        g->hang = 10;
    } else if (g->open && levelDb < g->thrDb - 6.0f) {
        if (--g->hang <= 0)
            g->open = false;
    } else if (g->open) {
        g->hang = 10;
    }

    const float target = g->open ? 1.0f : g->floorGain;
    // постоянные времени пересчитаны на частоту дискретизации
    const float coefUp = 1.0f - expf(-1.0f / (0.005f * g->rate));
    const float coefDown = 1.0f - expf(-1.0f / (0.080f * g->rate));
    for (int i = 0; i < n; ++i) {
        g->gain += (target - g->gain) * (target > g->gain ? coefUp : coefDown);
        s[i] = (int16_t)(s[i] * g->gain);
    }

    if (g->debug && ++g->debugCount >= 50) {
        g->debugCount = 0;
        fprintf(stderr, "gate: level %.1f dBFS, threshold %.1f, %s\n",
                levelDb, g->thrDb, g->open ? "OPEN" : "closed");
    }
}

} // namespace

SP_EXPORT int softphone_plugin_api_version(void)
{
    return SOFTPHONE_PLUGIN_API_VERSION;
}

SP_EXPORT const char *softphone_plugin_name(void) { return "gate"; }

// Описание параметров для окна настроек (см. plugin_api.h)
static const sp_param kParams[] = {
    {"gate_db", -48, -90, 0, 1, "Порог гейта, дБ (ниже - звук глушится; -90 = выключен)"},
    {"gate_floor_db", -20, -60, 0, 1, "На сколько дБ глушить при закрытом гейте"},
    {"gate_debug", 0, 0, 1, 1, "1 - печатать уровень микрофона в терминал"},
};
SP_EXPORT const sp_param *softphone_plugin_params(int *n)
{
    *n = (int)(sizeof(kParams) / sizeof(kParams[0]));
    return kParams;
}

SP_EXPORT void *softphone_plugin_create(int sample_rate, const char *config_path)
{
    Gate *g = new Gate();
    g->rate = sample_rate;
    g->frameLen = sample_rate / 50; // 20 мс
    LoadConfig(g, config_path);
    g->enabled = g->thrDb > -90.0f;
    g->floorGain = powf(10.0f, g->floorDb / 20.0f);
    return g;
}

SP_EXPORT void softphone_plugin_process(void *inst, int16_t *samples, int count)
{
    Gate *g = static_cast<Gate *>(inst);
    if (!g->enabled)
        return;

    // Кадры анализируются по 20 мс; если count не кратен - хвост
    // обрабатывается порциями без потери состояния.
    int pos = 0;
    while (pos < count) {
        int take = g->frameLen - g->filled;
        if (take > count - pos)
            take = count - pos;
        for (int i = 0; i < take; ++i)
            g->acc += double(samples[pos + i]) * double(samples[pos + i]);
        // Для простоты (и без задержки): решение принимаем по тому, что
        // накопилось на этот момент, применяя усиление к текущему куску.
        double rms = sqrt(g->acc / double(g->filled + take)) / 32768.0;
        float levelDb = (float)(20.0 * log10(rms + 1e-9));
        Frame(g, samples + pos, take, levelDb);
        g->filled += take;
        pos += take;
        if (g->filled >= g->frameLen) {
            g->filled = 0;
            g->acc = 0;
        }
    }
}

SP_EXPORT void softphone_plugin_destroy(void *inst)
{
    delete static_cast<Gate *>(inst);
}
