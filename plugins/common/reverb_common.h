/**
 * @file reverb_common.h  Реверберация по схеме Шрёдера (как в Freeverb):
 * 4 параллельных гребенчатых фильтра с демпфированием + 2 всепропускающих.
 * Из неё сделаны плагины "эхо-церковь" и "эхо-ванная".
 */
#pragma once

#include "plugin_util.h"

#include <vector>

namespace sp {

class Reverb {
public:
    // combMs - задержки гребенок, apMs - задержки всепропускающих (мс);
    // rt60 - время спада на 60 дБ (с); damping 0..0.95 - срез верхов в
    // хвосте (больше = глуше); dry/wet - уровни прямого и обработанного.
    void Init(int rate, const double combMs[4], const double apMs[2],
              double rt60, double damping, double dry, double wet)
    {
        fDry = (float)dry;
        fWet = (float)wet;
        fDamp = (float)ClampD(damping, 0.0, 0.95);
        rt60 = ClampD(rt60, 0.1, 20.0);
        for (int i = 0; i < 4; ++i) {
            int len = (int)(rate * combMs[i] / 1000.0);
            if (len < 2) len = 2;
            fComb[i].buf.assign(len, 0.0f);
            fComb[i].idx = 0;
            fComb[i].filt = 0;
            // g так, чтобы за rt60 секунд петля затухала на 60 дБ
            double delaySec = double(len) / rate;
            fComb[i].g = (float)pow(10.0, -3.0 * delaySec / rt60);
            // поправка, чтобы мощность на выходе гребёнки не росла с g
            fComb[i].in = (float)sqrt(1.0 - double(fComb[i].g) * fComb[i].g);
        }
        for (int i = 0; i < 2; ++i) {
            int len = (int)(rate * apMs[i] / 1000.0);
            if (len < 2) len = 2;
            fAp[i].buf.assign(len, 0.0f);
            fAp[i].idx = 0;
        }
    }

    float Process(float x)
    {
        float sum = 0;
        for (int i = 0; i < 4; ++i) {
            Comb &c = fComb[i];
            float out = c.buf[c.idx];
            c.filt = out * (1.0f - fDamp) + c.filt * fDamp;
            c.buf[c.idx] = x * c.in + c.filt * c.g;
            if (++c.idx >= (int)c.buf.size())
                c.idx = 0;
            sum += out;
        }
        float rev = sum * 0.5f; // 4 некоррелированных = амплитуда x2
        for (int i = 0; i < 2; ++i) {
            Allpass &a = fAp[i];
            float bo = a.buf[a.idx];
            float in = rev;
            rev = -in + bo;
            a.buf[a.idx] = in + bo * 0.5f;
            if (++a.idx >= (int)a.buf.size())
                a.idx = 0;
        }
        return x * fDry + rev * fWet;
    }

private:
    struct Comb {
        std::vector<float> buf;
        int idx = 0;
        float filt = 0, g = 0, in = 1;
    };
    struct Allpass {
        std::vector<float> buf;
        int idx = 0;
    };
    Comb fComb[4];
    Allpass fAp[2];
    float fDry = 1, fWet = 0.5f, fDamp = 0.2f;
};

} // namespace sp
