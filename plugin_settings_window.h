/**
 * @file plugin_settings_window.h  Универсальное окно настроек плагина.
 *
 * Плагин сам описывает свои параметры (softphone_plugin_params: ключ, значение
 * по умолчанию, пределы, шаг, пояснение), окно рисует по ним ползунки
 * (переключатель для параметров 0..1 с шагом 1) и пишет конфиг плагина
 * (ключ=значение). Нет конфига - он создаётся сразу, со значениями по
 * умолчанию.
 */
#pragma once

#include <Window.h>
#include <Slider.h>

#include <string>
#include <vector>

#include "plugin_host.h"

enum {
    MSG_PS_SLIDER = 'psls',   // "idx"
    MSG_PS_CHECK  = 'pchk',  // "idx"
    MSG_PS_SAVE   = 'pssv',
    MSG_PS_RESET  = 'psrs'
};

class PluginSettingsWindow : public BWindow {
public:
    // soPath - установленный файл плагина, confPath - его конфиг
    PluginSettingsWindow(BRect frame, const std::string& soPath,
                         const std::string& confPath);
    void MessageReceived(BMessage* msg) override;

private:
    class ParamSlider;
    void _FromValue(int idx);

    std::string fConf, fTitle;
    std::vector<PluginParamInfo> fParams;
    std::vector<double> fValues;
    std::vector<BView*> fControls;   // BSlider* или BCheckBox*
};
