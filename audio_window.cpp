#include "audio_window.h"
#include "settings.h"
#include "plugin_host.h"
#include "plugin_settings_window.h"

#include <Alert.h>
#include <Application.h>
#include <Box.h>
#include <Button.h>
#include <Catalog.h>
#include <Entry.h>
#include <LayoutBuilder.h>
#include <Menu.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <Roster.h>

#include <algorithm>
#include <dirent.h>
#include <fstream>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "AudioWindow"

namespace {

const int kMaxRows = 9;       // номера 10..90

bool EndsWithSo(const std::string& n)
{
    return n.size() > 3 && n.compare(n.size() - 3, 3, ".so") == 0;
}

// "H10_compressor.so" / "01_gate.so" / "gate.so" -> "compressor" / "gate" / "gate"
std::string BaseName(std::string f)
{
    if (EndsWithSo(f))
        f.erase(f.size() - 3);
    size_t i = 0;
    if (IsPlaybackPluginFile(f + ".so"))
        i = 1;
    size_t j = i;
    while (j < f.size() && f[j] >= '0' && f[j] <= '9')
        ++j;
    if (j > i && j < f.size() && (f[j] == '_' || f[j] == '-'))
        return f.substr(j + 1);
    return f;
}

// Где искать готовые плагины: <папка программы>/plugins (установленный пакет),
// затем <папка выше>/plugins (дерево сборки)
std::vector<std::string> SourceDirs()
{
    std::vector<std::string> dirs;
    std::string app = AppDirPath();
    if (app.empty())
        return dirs;
    dirs.push_back(BPath(app.c_str(), "plugins").Path());
    BEntry appDir(app.c_str()), up;
    BPath upPath;
    if (appDir.GetParent(&up) == B_OK && up.GetPath(&upPath) == B_OK)
        dirs.push_back(BPath(upPath.Path(), "plugins").Path());
    return dirs;
}

bool IsDir(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::vector<std::string> ListDir(const std::string& dir)
{
    std::vector<std::string> out;
    if (DIR* d = opendir(dir.c_str())) {
        while (struct dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (!n.empty() && n[0] != '.')
                out.push_back(n);
        }
        closedir(d);
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool CopyFile(const std::string& from, const std::string& to)
{
    std::ifstream in(from.c_str(), std::ios::binary);
    std::ofstream out(to.c_str(), std::ios::binary | std::ios::trunc);
    if (!in || !out)
        return false;
    out << in.rdbuf();
    out.flush();
    return out.good();
}

} // namespace

AudioWindow::AudioWindow(BRect frame, BMessenger owner)
    : BWindow(frame, B_TRANSLATE("Audio parameters"), B_TITLED_WINDOW,
              B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS),
      fOwner(owner)
{
    // что можно поставить: ../plugins/*.so и ../plugins/*/*.so
    std::set<std::string> seen;
    for (const std::string& src : SourceDirs()) {
        for (const std::string& n : ListDir(src)) {
            std::string path = src + "/" + n;
            if (EndsWithSo(n)) {
                std::string b = BaseName(n);
                if (seen.insert(b).second)
                    fAvailable.push_back({b, path});
            } else if (IsDir(path)) {
                for (const std::string& m : ListDir(path)) {
                    if (!EndsWithSo(m))
                        continue;
                    std::string b = BaseName(m);
                    if (seen.insert(b).second)
                        fAvailable.push_back({b, path + "/" + m});
                }
            }
        }
    }

    // что уже установлено
    for (int chain = 0; chain < 2; ++chain) {
        std::vector<std::string> files;
        for (const std::string& n : ListDir(PluginsDirPath()))
            if (EndsWithSo(n) && IsPlaybackPluginFile(n) == (chain == 1))
                files.push_back(n);
        for (const std::string& n : files) {
            std::string b = BaseName(n);
            if (std::find(fNames[chain].begin(), fNames[chain].end(), b)
                == fNames[chain].end())
                fNames[chain].push_back(b);
        }
    }

    BBox* boxes[2];
    const char* titles[2] = { B_TRANSLATE("Microphone"), B_TRANSLATE("Headphones") };
    for (int c = 0; c < 2; ++c) {
        fRows[c] = new BGroupView(B_VERTICAL, 6);
        boxes[c] = new BBox(c == 0 ? "box_mic" : "box_phones");
        boxes[c]->SetLabel(titles[c]);
        BLayoutBuilder::Group<>(boxes[c], B_VERTICAL, 0)
            .SetInsets(10, 15, 10, 10)
            .Add(fRows[c]);
        boxes[c]->SetExplicitMinSize(BSize(380, B_SIZE_UNSET));
    }

    fHint = new BStringView("hint", B_TRANSLATE("Changes apply from the next call"));
    fHint->SetHighUIColor(B_PANEL_TEXT_COLOR, B_DARKEN_2_TINT);
    BButton* close = new BButton("close", B_TRANSLATE("Close"), new BMessage(B_QUIT_REQUESTED));

    BLayoutBuilder::Group<>(this, B_VERTICAL, 10)
        .SetInsets(10)
        .Add(boxes[0])
        .Add(boxes[1])
        .AddGroup(B_HORIZONTAL, 8)
            .Add(fHint)
            .AddGlue()
            .Add(close)
        .End();

    _Rebuild(0);
    _Rebuild(1);
}

AudioWindow::~AudioWindow()
{
    delete fRebuildRunner[0];
    delete fRebuildRunner[1];
}

// Строки нельзя удалять прямо в обработчике выбора пункта: меню ещё
// заканчивает свою работу в собственном потоке (окно зависало). Поэтому
// перерисовка - отдельным сообщением чуть позже.
void AudioWindow::_RebuildLater(int chain)
{
    delete fRebuildRunner[chain];
    BMessage m(MSG_AUDIO_REBUILD);
    m.AddInt32("chain", chain);
    fRebuildRunner[chain] = new BMessageRunner(BMessenger(this), &m, 150000, 1);
}

bool AudioWindow::QuitRequested()
{
    fOwner.SendMessage(MSG_AUDIO_CLOSED);
    return true;
}

void AudioWindow::_Hint(const char* text)
{
    fHint->SetText(text);
}

// Пересоздаёт строки панели: заполненные + одна пустая в конце
void AudioWindow::_Rebuild(int chain)
{
    BGroupView* rows = fRows[chain];
    std::vector<BView*> old;
    for (BView* child = rows->ChildAt(0); child; child = child->NextSibling())
        old.push_back(child);
    for (BView* child : old) {
        child->RemoveSelf();
        delete child;
    }

    const int count = (int)fNames[chain].size();
    const int total = std::min(count + 1, kMaxRows);

    for (int row = 0; row < total; ++row) {
        const bool filled = row < count;
        const std::string current = filled ? fNames[chain][row] : std::string();

        BPopUpMenu* menu = new BPopUpMenu(B_TRANSLATE("Select plugin..."), true, true);
        std::vector<std::string> options;
        for (const Source& s : fAvailable)
            options.push_back(s.name);
        if (filled && std::find(options.begin(), options.end(), current) == options.end())
            options.push_back(current);      // установлен, но в ../plugins его нет

        for (const std::string& name : options) {
            BMessage* m = new BMessage(MSG_AUDIO_PICK);
            m->AddInt32("chain", chain);
            m->AddInt32("row", row);
            m->AddString("name", name.c_str());
            BMenuItem* item = new BMenuItem(name.c_str(), m);
            bool usedElsewhere = false;
            for (int r = 0; r < count; ++r)
                if (r != row && fNames[chain][r] == name)
                    usedElsewhere = true;
            item->SetEnabled(!usedElsewhere);
            item->SetTarget(this);
            menu->AddItem(item);
            if (name == current)
                item->SetMarked(true);
        }

        BMenuField* field = new BMenuField("plugin", nullptr, menu);

        BMessage* rm = new BMessage(MSG_AUDIO_REMOVE);
        rm->AddInt32("chain", chain);
        rm->AddInt32("row", row);
        BButton* minus = new BButton("minus", "-", rm);
        BMessage* cm = new BMessage(MSG_AUDIO_CONF);
        cm->AddInt32("chain", chain);
        cm->AddInt32("row", row);
        BButton* conf = new BButton("conf", "\xE2\xAC\xA1", cm);   // ⬡
        for (BButton* b : { minus, conf }) {
            b->SetTarget(this);
            b->SetExplicitMinSize(BSize(28, B_SIZE_UNSET));
            b->SetExplicitMaxSize(BSize(34, B_SIZE_UNSET));
            b->SetEnabled(filled);
        }

        BGroupView* line = new BGroupView(B_HORIZONTAL, 6);
        line->GroupLayout()->AddView(field, 1.0f);
        line->GroupLayout()->AddView(minus, 0.0f);
        line->GroupLayout()->AddView(conf, 0.0f);
        rows->GroupLayout()->AddView(line);
    }
    rows->InvalidateLayout();
}

// Приводит папку плагинов в соответствие со списком строк
void AudioWindow::_Apply(int chain)
{
    const bool playback = (chain == 1);
    const std::string dir = PluginsDirPath();
    const std::vector<std::string>& want = fNames[chain];

    // 1. текущие файлы цепочки: освобождаем под временные имена нужные, лишние удаляем
    std::set<std::string> kept;
    for (const std::string& n : ListDir(dir)) {
        if (!EndsWithSo(n) || IsPlaybackPluginFile(n) != playback)
            continue;
        std::string base = BaseName(n);
        bool wanted = std::find(want.begin(), want.end(), base) != want.end();
        if (wanted && kept.insert(base).second)
            rename((dir + "/" + n).c_str(), (dir + "/.swap_" + base + ".so").c_str());
        else
            unlink((dir + "/" + n).c_str());
    }

    // 2. ставим под новыми номерами; новые - копируем из ../plugins
    bool ok = true;
    for (size_t i = 0; i < want.size(); ++i) {
        char prefix[16];
        snprintf(prefix, sizeof(prefix), "%s%d_", playback ? "H" : "", (int)(i + 1) * 10);
        std::string target = dir + "/" + prefix + want[i] + ".so";
        std::string swap = dir + "/.swap_" + want[i] + ".so";
        if (kept.count(want[i])) {
            rename(swap.c_str(), target.c_str());
            continue;
        }
        const Source* src = nullptr;
        for (const Source& s : fAvailable)
            if (s.name == want[i])
                src = &s;
        if (!src || !CopyFile(src->path, target)) {
            ok = false;
            unlink(target.c_str());
        } else {
            // конфиг сразу, со значениями по умолчанию (если у плагина есть параметры)
            std::string conf = PluginConfigPath(dir, prefix + want[i] + ".so");
            if (access(conf.c_str(), F_OK) != 0) {
                std::vector<PluginParamInfo> params;
                std::string nm, err;
                if (ReadPluginParams(target, params, nm, err) && !params.empty()) {
                    std::vector<double> vals;
                    for (const PluginParamInfo& p : params)
                        vals.push_back(p.def);
                    WritePluginConfig(conf, "Haiku Softphone, " + (nm.empty() ? want[i] : nm),
                                      params, vals);
                }
            }
        }
    }
    _Hint(ok ? B_TRANSLATE("Changes apply from the next call")
             : B_TRANSLATE("Could not copy a plugin (see the plugins folder of the program)"));
}

void AudioWindow::MessageReceived(BMessage* msg)
{
    switch (msg->what) {
    case MSG_AUDIO_PICK: {
        int32 chain, row;
        const char* name;
        if (msg->FindInt32("chain", &chain) != B_OK || msg->FindInt32("row", &row) != B_OK
            || msg->FindString("name", &name) != B_OK || chain < 0 || chain > 1)
            break;
        std::vector<std::string>& v = fNames[chain];
        if (row < (int32)v.size())
            v[row] = name;
        else
            v.push_back(name);
        _Apply(chain);
        _RebuildLater(chain);
        break;
    }
    case MSG_AUDIO_REMOVE: {
        int32 chain, row;
        if (msg->FindInt32("chain", &chain) != B_OK || msg->FindInt32("row", &row) != B_OK
            || chain < 0 || chain > 1)
            break;
        std::vector<std::string>& v = fNames[chain];
        if (row >= 0 && row < (int32)v.size())
            v.erase(v.begin() + row);
        _Apply(chain);
        _RebuildLater(chain);
        break;
    }
    case MSG_AUDIO_REBUILD: {
        int32 chain;
        if (msg->FindInt32("chain", &chain) == B_OK && chain >= 0 && chain <= 1)
            _Rebuild(chain);
        break;
    }
    case MSG_AUDIO_CONF: {
        int32 chain, row;
        if (msg->FindInt32("chain", &chain) != B_OK || msg->FindInt32("row", &row) != B_OK
            || chain < 0 || chain > 1 || row < 0 || row >= (int32)fNames[chain].size())
            break;
        // установленный файл этого плагина в папке настроек
        const std::string dir = PluginsDirPath();
        std::string so;
        for (const std::string& n : ListDir(dir))
            if (EndsWithSo(n) && IsPlaybackPluginFile(n) == (chain == 1)
                && BaseName(n) == fNames[chain][row])
                so = n;
        if (so.empty())
            break;
        BRect f = Frame();
        PluginSettingsWindow* w = new PluginSettingsWindow(
            BRect(f.left + 40, f.top + 40, f.left + 520, f.top + 300),
            dir + "/" + so, PluginConfigPath(dir, so));
        w->Show();
        break;
    }
    default:
        BWindow::MessageReceived(msg);
    }
}
