/**
 * @file settings.h  Настройки софтфона
 *
 * Всё лежит в одном каталоге ~/config/settings/Haiku-Softphone/ :
 *   settings            - регистрация (сервер/AOR/логин/пароль), BMessage
 *   audio.conf          - обработка звука (текстовый файл ключ=значение)
 *   plugins/            - плагины-фильтры (*.so) и их конфиги (*.conf)
 *
 * Файлы старого расположения (~/config/settings/Haiku-Softphone-settings и
 * Haiku-Softphone-audio.conf) при первом обращении переносятся сюда
 * автоматически: регистрацию вводить заново не нужно, настройки гейта
 * становятся plugins/gate.conf.
 */
#pragma once

#include <string>

struct SipSettings {
    std::string registrar = "sip:10.100.0.200";
    std::string aor       = "sip:654@10.100.0.200";
    std::string user      = "654";
    std::string pass      = "350a";
};

// Возвращает значения по умолчанию (см. выше), если файла настроек ещё
// нет или он повреждён - никогда не возвращает ошибку по отдельности,
// это сознательный выбор ради простоты вызывающего кода.
SipSettings LoadSettings();

// NOTE: пароль хранится в файле настроек в открытом виде, как и
// одноимённое поле в UI (см. gui.cpp) показывается без маскировки.
void SaveSettings(const SipSettings &s);

// Каталоги (создаются при обращении). Без завершающего '/'.
std::string SettingsDirPath();
std::string PluginsDirPath();
std::string RecordingsDirPath();
std::string AppDirPath();        // папка с исполняемым файлом
std::string HistoryFilePath();   // call_history.txt в каталоге настроек

// Язык интерфейса (код: en ru de fr es it be eo; "" - по умолчанию, как в системе)
std::string LoadLanguage();
void SaveLanguage(const std::string& code);

// Обработка звука (файл audio.conf; создаётся с комментариями, если нет).
struct AudioSettings {
    // Фильтр нижних частот 3.4 кГц перед понижением частоты до 8 кГц.
    // Выключите (antialias=0), и шум выше 4 кГц "сложится" в слышимый
    // диапазон - собеседник услышит шипение и металлический оттенок
    // ("плохая связь"). По умолчанию включён.
    bool antialias = true;

    // Устройства по имени из Media Kit; пусто - системное по умолчанию.
    std::string inputDevice;
    std::string outputDevice;
    // Громкость в процентах, 0..150 (100 - без изменения).
    int inputGain  = 100;
    int outputGain = 100;
};

AudioSettings LoadAudioSettings();

// Записывает в audio.conf одну строку ключ=значение (остальные строки и
// комментарии сохраняются; если ключа нет - строка добавляется в конец).
void SaveAudioSetting(const std::string& key, const std::string& value);
