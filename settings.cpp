/**
 * @file settings.cpp  См. settings.h
 */
#include "settings.h"

#include <Directory.h>
#include <Entry.h>
#include <File.h>
#include <Path.h>
#include <FindDirectory.h>
#include <Application.h>
#include <Roster.h>
#include <fstream>
#include <Message.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static BPath BaseSettingsDir()
{
    BPath path;
    find_directory(B_USER_SETTINGS_DIRECTORY, &path);
    return path;
}

// Создаёт каталоги и один раз за запуск переносит файлы старого места.
static void EnsureLayout()
{
    static bool done = false;
    if (done)
        return;
    done = true;

    BPath base = BaseSettingsDir();
    BPath dir(base.Path(), "Haiku-Softphone");
    BPath plugins(dir.Path(), "plugins");
    create_directory(dir.Path(), 0755);
    create_directory(plugins.Path(), 0755);

    // старая регистрация -> Haiku-Softphone/settings
    {
        BPath oldReg(base.Path(), "Haiku-Softphone-settings");
        BPath newReg(dir.Path(), "settings");
        BEntry oldE(oldReg.Path()), newE(newReg.Path());
        if (oldE.Exists() && !newE.Exists()) {
            BDirectory d(dir.Path());
            oldE.MoveTo(&d, "settings");
        }
    }
    // старые настройки гейта -> plugins/gate.conf (те же ключи)
    {
        BPath oldAudio(base.Path(), "Haiku-Softphone-audio.conf");
        BPath newGate(plugins.Path(), "gate.conf");
        BEntry oldE(oldAudio.Path()), newE(newGate.Path());
        if (oldE.Exists() && !newE.Exists()) {
            BDirectory d(plugins.Path());
            oldE.MoveTo(&d, "gate.conf");
        }
    }
}

std::string SettingsDirPath()
{
    EnsureLayout();
    BPath p(BaseSettingsDir().Path(), "Haiku-Softphone");
    return p.Path();
}

std::string PluginsDirPath()
{
    EnsureLayout();
    BPath p(BaseSettingsDir().Path(), "Haiku-Softphone/plugins");
    return p.Path();
}

// Папка программы (там лежит исполняемый файл), без завершающего '/'
std::string AppDirPath()
{
    app_info ai;
    if (be_app && be_app->GetAppInfo(&ai) == B_OK) {
        BEntry app(&ai.ref), dir;
        BPath p;
        if (app.GetParent(&dir) == B_OK && dir.GetPath(&p) == B_OK)
            return p.Path();
    }
    return std::string();
}

// История звонков лежит в каталоге настроек (программа может стоять в
// каталоге только для чтения). Старый файл из текущего каталога переносится.
std::string HistoryFilePath()
{
    BPath p(SettingsDirPath().c_str(), "call_history.txt");
    std::string path = p.Path();
    std::ifstream probe(path.c_str());
    if (!probe.is_open()) {
        std::ifstream old("call_history.txt");
        if (old.is_open()) {
            std::ofstream out(path.c_str(), std::ios::binary);
            out << old.rdbuf();
        }
    }
    return path;
}

std::string RecordingsDirPath()
{
    EnsureLayout();
    BPath p(BaseSettingsDir().Path(), "Haiku-Softphone/recordings");
    create_directory(p.Path(), 0755);
    return p.Path();
}

// Язык интерфейса, выбранный в меню ("" - как в системе). Файл "language".
std::string LoadLanguage()
{
    BPath p(SettingsDirPath().c_str(), "language");
    FILE* f = fopen(p.Path(), "r");
    if (!f)
        return std::string();
    char buf[16] = {0};
    if (!fgets(buf, sizeof(buf), f))
        buf[0] = 0;
    fclose(f);
    std::string s(buf);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
        s.pop_back();
    return s;
}

void SaveLanguage(const std::string& code)
{
    BPath p(SettingsDirPath().c_str(), "language");
    if (code.empty()) {
        remove(p.Path());
        return;
    }
    FILE* f = fopen(p.Path(), "w");
    if (f) {
        fputs(code.c_str(), f);
        fputc('\n', f);
        fclose(f);
    }
}

static BPath SettingsFilePath()
{
    BPath p(SettingsDirPath().c_str(), "settings");
    return p;
}

SipSettings LoadSettings()
{
    SipSettings s; // значения по умолчанию, если файла ещё нет
    BFile file(SettingsFilePath().Path(), B_READ_ONLY);
    if (file.InitCheck() != B_OK)
        return s;

    BMessage msg;
    if (msg.Unflatten(&file) != B_OK)
        return s;

    const char *v;
    if (msg.FindString("registrar", &v) == B_OK) s.registrar = v;
    if (msg.FindString("aor", &v) == B_OK) s.aor = v;
    if (msg.FindString("user", &v) == B_OK) s.user = v;
    if (msg.FindString("pass", &v) == B_OK) s.pass = v;
    return s;
}

void SaveSettings(const SipSettings &s)
{
    BFile file(SettingsFilePath().Path(),
              B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
    if (file.InitCheck() != B_OK)
        return;

    BMessage msg;
    msg.AddString("registrar", s.registrar.c_str());
    msg.AddString("aor", s.aor.c_str());
    msg.AddString("user", s.user.c_str());
    msg.AddString("pass", s.pass.c_str());
    msg.Flatten(&file);
}

AudioSettings LoadAudioSettings()
{
    AudioSettings a;
    BPath path(SettingsDirPath().c_str(), "audio.conf");

    FILE *f = fopen(path.Path(), "r");
    if (!f) {
        f = fopen(path.Path(), "w");
        if (f) {
            fprintf(f,
                "# Haiku Softphone: обработка звука с микрофона.\n"
                "# Изменения применяются со следующего звонка.\n"
                "#\n"
                "# Фильтр нижних частот 3.4 кГц перед понижением частоты до\n"
                "# 8 кГц. 1 - включён (чистый звук), 0 - выключен: шум выше\n"
                "# 4 кГц сворачивается в слышимый диапазон, собеседник слышит\n"
                "# шипение и металлический оттенок (\"плохая связь\").\n"
                "antialias=1\n"
                "#\n"
                "# Остальные фильтры - плагины в каталоге plugins/ (см.\n"
                "# plugin_api.h). Порядок задаёт номер в имени файла.\n"
                "#\n"
                "# Устройства и громкость (их задаёт окно Настройки - Аудио):\n"
                "# input_device=, output_device= - имя устройства в Media Kit,\n"
                "# пусто - системное по умолчанию; input_gain=, output_gain= -\n"
                "# громкость в процентах, 0..150, 100 - без изменения.\n");
            fclose(f);
        }
        return a;
    }

    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        std::string text(eq + 1);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
            text.pop_back();
        double val = atof(text.c_str());
        if (!strcmp(line, "antialias"))
            a.antialias = (val != 0);
        else if (!strcmp(line, "input_device"))
            a.inputDevice = text;
        else if (!strcmp(line, "output_device"))
            a.outputDevice = text;
        else if (!strcmp(line, "input_gain"))
            a.inputGain = std::max(0, std::min(150, (int)val));
        else if (!strcmp(line, "output_gain"))
            a.outputGain = std::max(0, std::min(150, (int)val));
    }
    fclose(f);
    return a;
}

void SaveAudioSetting(const std::string& key, const std::string& value)
{
    BPath path(SettingsDirPath().c_str(), "audio.conf");
    LoadAudioSettings();                       // создаёт файл с комментариями, если его нет

    std::vector<std::string> lines;
    if (FILE *f = fopen(path.Path(), "r")) {
        char buf[512];
        while (fgets(buf, sizeof(buf), f)) {
            std::string s(buf);
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r'))
                s.pop_back();
            lines.push_back(s);
        }
        fclose(f);
    }

    bool found = false;
    const std::string prefix = key + "=";
    for (std::string &s : lines) {
        if (!s.empty() && s[0] != '#' && s.compare(0, prefix.size(), prefix) == 0) {
            s = prefix + value;
            found = true;
        }
    }
    if (!found)
        lines.push_back(prefix + value);

    if (FILE *f = fopen(path.Path(), "w")) {
        for (const std::string &s : lines)
            fprintf(f, "%s\n", s.c_str());
        fclose(f);
    }
}
