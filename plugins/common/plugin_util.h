/**
 * @file plugin_util.h  Общие мелочи для плагинов: конфиг, ГСЧ, фильтры.
 *
 * Всё header-only, чтобы каждый плагин собирался одной командой в один .so.
 */
#pragma once

#include "plugin_api.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>

namespace sp {

// Описание одного параметра: источник правды и для значения по умолчанию, и
// для комментариев в автоматически создаваемом конфиге.
typedef ::sp_param Param;   // см. plugin_api.h: key, def, min, max, step, comment

// Конфиг "ключ=значение". Если файла нет - создаётся с комментариями.
// Экспорт описания параметров (окно настроек) из статического массива Param
#define SP_EXPORT_PARAMS(arr) \
    SP_EXPORT const sp_param *softphone_plugin_params(int *n) \
    { \
        *n = (int)(sizeof(arr) / sizeof((arr)[0])); \
        return arr; \
    }

class Conf {
public:
    Conf(const char *path, const char *title, const Param *params, int n)
    {
        for (int i = 0; i < n; ++i)
            fVals[params[i].key] = params[i].def;

        FILE *f = fopen(path, "r");
        if (!f) {
            f = fopen(path, "w");
            if (f) {
                fprintf(f, "# %s\n# Изменения применяются со следующего звонка.\n\n",
                        title);
                for (int i = 0; i < n; ++i)
                    fprintf(f, "# %s\n%s=%g\n\n", params[i].comment,
                            params[i].key, params[i].def);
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
            std::string key(line);
            while (!key.empty() && (key.back() == ' ' || key.back() == '\t'))
                key.pop_back();
            if (fVals.count(key))
                fVals[key] = atof(eq + 1);
        }
        fclose(f);
    }

    double operator()(const char *key) const
    {
        std::map<std::string, double>::const_iterator it = fVals.find(key);
        return it == fVals.end() ? 0.0 : it->second;
    }

private:
    std::map<std::string, double> fVals;
};

inline double ClampD(double v, double lo, double hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

inline int16_t ToS16(float v)
{
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)v;
}

// Быстрый ГСЧ xorshift32
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed = 0) { Seed(seed); }
    void Seed(uint32_t seed) { s = seed ? seed : 2463534242u; }
    uint32_t Next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float Uni() { return (Next() >> 8) * (1.0f / 16777216.0f); }       // [0,1)
    float Bi() { return Uni() * 2.0f - 1.0f; }                         // [-1,1)
};

inline uint32_t TimeSeed()
{
    return (uint32_t)time(nullptr) ^ 0x9E3779B9u;
}

// Бикуад (RBJ Audio EQ Cookbook)
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void SetLowpass(double fs, double fc, double q)
    {
        double w0 = 2.0 * M_PI * fc / fs, alpha = sin(w0) / (2.0 * q);
        double cw = cos(w0), a0 = 1.0 + alpha;
        b0 = float(((1.0 - cw) / 2.0) / a0);
        b1 = float((1.0 - cw) / a0);
        b2 = b0;
        a1 = float((-2.0 * cw) / a0);
        a2 = float((1.0 - alpha) / a0);
    }
    void SetHighpass(double fs, double fc, double q)
    {
        double w0 = 2.0 * M_PI * fc / fs, alpha = sin(w0) / (2.0 * q);
        double cw = cos(w0), a0 = 1.0 + alpha;
        b0 = float(((1.0 + cw) / 2.0) / a0);
        b1 = float(-(1.0 + cw) / a0);
        b2 = b0;
        a1 = float((-2.0 * cw) / a0);
        a2 = float((1.0 - alpha) / a0);
    }
    float Process(float x)
    {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

} // namespace sp
