/**
 * @file plugin_host.cpp  См. plugin_host.h
 */
#include "plugin_host.h"

#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>

#ifdef __HAIKU__
#include <image.h>
#include <OS.h>
#else
#include <dlfcn.h>
#endif

bool IsPlaybackPluginFile(const std::string &file)
{
    if (file.size() < 5 || (file[0] != 'H' && file[0] != 'h'))
        return false;
    size_t i = 1;
    while (i < file.size() && file[i] >= '0' && file[i] <= '9')
        ++i;
    return i + 1 < file.size() && (file[i] == '_' || file[i] == '-');
}

namespace {

// "01_gate" -> "gate"; "gate" -> "gate"; "01" -> "01";
// наушники: "H10_compressor" -> "H_compressor"
std::string ConfigBaseName(const std::string &file)
{
    std::string base = file;
    if (base.size() > 3 && base.compare(base.size() - 3, 3, ".so") == 0)
        base.erase(base.size() - 3);
    bool playback = IsPlaybackPluginFile(file);
    size_t i = 0;
    if (playback)
        ++i; // буква H
    while (i < base.size() && base[i] >= '0' && base[i] <= '9')
        ++i;
    if (i > 0 && i < base.size() && (base[i] == '_' || base[i] == '-'))
        return (playback ? std::string("H_") : std::string()) + base.substr(i + 1);
    return base;
}

// Загрузка модуля и поиск символа: Haiku - add-on API, иначе dlopen
// (второй вариант нужен только чтобы проверять загрузчик на обычном Linux).
bool OpenModule(const std::string &path, intptr_t &handle, std::string &err)
{
#ifdef __HAIKU__
    image_id img = load_add_on(path.c_str());
    if (img < 0) {
        err = std::string("не загрузился: ") + strerror(img);
        return false;
    }
    handle = (intptr_t)img;
    return true;
#else
    void *h = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char *e = dlerror();
        err = std::string("не загрузился: ") + (e ? e : "?");
        return false;
    }
    handle = (intptr_t)h;
    return true;
#endif
}

void *FindSymbol(intptr_t handle, const char *name)
{
#ifdef __HAIKU__
    void *p = nullptr;
    if (get_image_symbol((image_id)handle, name, B_SYMBOL_TYPE_TEXT, &p) != B_OK)
        return nullptr;
    return p;
#else
    return dlsym((void *)handle, name);
#endif
}

void CloseModule(intptr_t handle)
{
#ifdef __HAIKU__
    unload_add_on((image_id)handle);
#else
    dlclose((void *)handle);
#endif
}

} // namespace

std::vector<std::string> PluginChain::Load(const std::string &dir,
                                           int sampleRate, PluginKind kind)
{
    Unload();
    fRate = sampleRate;
    std::vector<std::string> log;

    std::vector<std::string> files;
    if (DIR *d = opendir(dir.c_str())) {
        while (struct dirent *e = readdir(d)) {
            std::string n = e->d_name;
            if (n.size() > 3 && n[0] != '.'
                && n.compare(n.size() - 3, 3, ".so") == 0
                && IsPlaybackPluginFile(n) == (kind == PLUGIN_PLAYBACK))
                files.push_back(n);
        }
        closedir(d);
    }
    std::sort(files.begin(), files.end());

    for (const std::string &f : files) {
        std::string path = dir + "/" + f;
        std::string err;
        Item it;
        it.file = f;

        if (!OpenModule(path, it.handle, err)) {
            log.push_back(f + ": " + err);
            continue;
        }

        sp_api_version_fn ver = (sp_api_version_fn)FindSymbol(it.handle, SP_SYM_API_VERSION);
        sp_name_fn name = (sp_name_fn)FindSymbol(it.handle, SP_SYM_NAME);
        it.create = (sp_create_fn)FindSymbol(it.handle, SP_SYM_CREATE);
        it.process = (sp_process_fn)FindSymbol(it.handle, SP_SYM_PROCESS);
        it.process_stereo =
            (sp_process_stereo_fn)FindSymbol(it.handle, SP_SYM_PROCESS_STEREO);
        it.destroy = (sp_destroy_fn)FindSymbol(it.handle, SP_SYM_DESTROY);

        if (!ver || !it.create || !it.process || !it.destroy) {
            log.push_back(f + ": не плагин (нет нужных функций)");
            CloseModule(it.handle);
            continue;
        }
        if (ver() != SOFTPHONE_PLUGIN_API_VERSION) {
            char b[96];
            snprintf(b, sizeof(b), ": версия API %d, нужна %d", ver(),
                     SOFTPHONE_PLUGIN_API_VERSION);
            log.push_back(f + b);
            CloseModule(it.handle);
            continue;
        }

        it.conf = dir + "/" + ConfigBaseName(f) + ".conf";
        try {
            it.inst = it.create(sampleRate, it.conf.c_str());
        } catch (...) {
            it.inst = nullptr;
        }
        if (!it.inst) {
            log.push_back(f + ": create() не удался");
            CloseModule(it.handle);
            continue;
        }

        const char *nm = name ? name() : nullptr;
        it.name = (nm && *nm) ? nm : ConfigBaseName(f);
        // Стерео-обработка имеет смысл только в цепочке наушников
        if (kind != PLUGIN_PLAYBACK)
            it.process_stereo = nullptr;
        if (it.process_stereo)
            fHasStereo = true;
        log.push_back("загружен " + f + " (" + it.name +
                      (it.process_stereo ? ", стерео" : "") + ")");
        fItems.push_back(it);
    }

    // Стерео-цепочка: моно-плагинам нужен свой экземпляр на правый канал.
    // Создаём заранее - в process() выделять память нельзя.
    if (fHasStereo) {
        for (Item &it : fItems) {
            if (it.process_stereo)
                continue;
            try {
                it.inst2 = it.create(fRate, it.conf.c_str());
            } catch (...) {
                it.inst2 = nullptr;
            }
            if (!it.inst2) {
                it.enabled = false;
                log.push_back(it.file + ": второй экземпляр (правый канал) "
                              "не создался - плагин отключён");
            }
        }
    }
    return log;
}

void PluginChain::Unload()
{
    for (size_t i = fItems.size(); i-- > 0;) {
        Item &it = fItems[i];
        try {
            if (it.inst2 && it.destroy)
                it.destroy(it.inst2);
            if (it.inst && it.destroy)
                it.destroy(it.inst);
        } catch (...) {
        }
        CloseModule(it.handle);
    }
    fItems.clear();
    fHasStereo = false;
}

void PluginChain::Process(int16_t *samples, size_t count)
{
    for (Item &it : fItems) {
        if (!it.enabled)
            continue;
        try {
            it.process(it.inst, samples, (int)count);
        } catch (...) {
            it.enabled = false;
            fprintf(stderr, "плагин %s бросил исключение - отключён\n",
                    it.file.c_str());
        }
    }
}

void PluginChain::ProcessStereo(int16_t *left, int16_t *right, size_t count)
{
    for (Item &it : fItems) {
        if (!it.enabled)
            continue;
        try {
            if (it.process_stereo) {
                it.process_stereo(it.inst, left, right, (int)count);
            } else {
                it.process(it.inst, left, (int)count);
                if (it.inst2)
                    it.process(it.inst2, right, (int)count);
            }
        } catch (...) {
            it.enabled = false;
            fprintf(stderr, "плагин %s бросил исключение - отключён\n",
                    it.file.c_str());
        }
    }
}

std::string PluginChain::Describe() const
{
    std::string s;
    for (const Item &it : fItems) {
        if (!s.empty())
            s += " -> ";
        s += it.name;
    }
    return s;
}

// ---- Параметры плагина для окна настроек ----

std::string PluginConfigPath(const std::string &dir, const std::string &file)
{
    return dir + "/" + ConfigBaseName(file) + ".conf";
}

bool ReadPluginParams(const std::string &soPath,
                      std::vector<PluginParamInfo> &out, std::string &name,
                      std::string &err)
{
    out.clear();
    name.clear();
    intptr_t handle = 0;
    if (!OpenModule(soPath, handle, err))
        return false;
    sp_params_fn pf = (sp_params_fn)FindSymbol(handle, SP_SYM_PARAMS);
    sp_name_fn nf = (sp_name_fn)FindSymbol(handle, SP_SYM_NAME);
    if (nf) {
        const char *n = nf();
        if (n)
            name = n;
    }
    if (pf) {
        int n = 0;
        const sp_param *p = pf(&n);
        for (int i = 0; p && i < n; ++i) {
            PluginParamInfo info;
            info.key = p[i].key ? p[i].key : "";
            info.comment = p[i].comment ? p[i].comment : "";
            info.def = p[i].def;
            info.min = p[i].min;
            info.max = p[i].max;
            info.step = p[i].step;
            if (!info.key.empty())
                out.push_back(info);
        }
    }
    CloseModule(handle);
    return true;
}

std::vector<double> ReadPluginValues(const std::string &confPath,
                                     const std::vector<PluginParamInfo> &params)
{
    std::vector<double> v;
    for (const PluginParamInfo &p : params)
        v.push_back(p.def);
    FILE *f = fopen(confPath.c_str(), "r");
    if (!f)
        return v;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r')
            continue;
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        std::string key(line);
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t'))
            key.pop_back();
        for (size_t i = 0; i < params.size(); ++i)
            if (params[i].key == key) {
                double x = atof(eq + 1);
                v[i] = x < params[i].min ? params[i].min
                       : (x > params[i].max ? params[i].max : x);
            }
    }
    fclose(f);
    return v;
}

bool WritePluginConfig(const std::string &confPath, const std::string &title,
                       const std::vector<PluginParamInfo> &params,
                       const std::vector<double> &values)
{
    FILE *f = fopen(confPath.c_str(), "w");
    if (!f)
        return false;
    fprintf(f, "# %s\n# Изменения применяются со следующего звонка.\n\n", title.c_str());
    for (size_t i = 0; i < params.size(); ++i) {
        const PluginParamInfo &p = params[i];
        double v = i < values.size() ? values[i] : p.def;
        fprintf(f, "# %s [%g .. %g, по умолчанию %g]\n%s=%g\n\n",
                p.comment.c_str(), p.min, p.max, p.def, p.key.c_str(), v);
    }
    fclose(f);
    return true;
}
