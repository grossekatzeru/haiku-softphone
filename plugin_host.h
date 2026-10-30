/**
 * @file plugin_host.h  Загрузка цепочки плагинов-фильтров (см. plugin_api.h)
 */
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

#include "plugin_api.h"

// Какая цепочка: микрофон (файлы "NN_имя.so") или наушники ("HNN_имя.so").
enum PluginKind {
    PLUGIN_CAPTURE = 0,
    PLUGIN_PLAYBACK = 1
};

// Относится ли файл к цепочке наушников: "H10_name.so", "h_name.so".
bool IsPlaybackPluginFile(const std::string &file);

// ---- Параметры плагина для окна настроек (по softphone_plugin_params) ----
struct PluginParamInfo {
    std::string key, comment;
    double def = 0, min = 0, max = 1, step = 0;
};

// Путь конфига плагина: dir/<имя без номера>.conf для файла "10_gate.so" и т.п.
std::string PluginConfigPath(const std::string &dir, const std::string &file);

// Загружает .so на время вызова и читает список параметров и имя. false -
// не загрузился (err). Пустой список - плагин не описывает параметров.
bool ReadPluginParams(const std::string &soPath,
                      std::vector<PluginParamInfo> &out, std::string &name,
                      std::string &err);

// Значения из конфига (ключ=значение) поверх значений по умолчанию.
std::vector<double> ReadPluginValues(const std::string &confPath,
                                     const std::vector<PluginParamInfo> &params);

// Пишет конфиг (с комментариями и пределами). false - файл не создан.
bool WritePluginConfig(const std::string &confPath, const std::string &title,
                       const std::vector<PluginParamInfo> &params,
                       const std::vector<double> &values);

class PluginChain {
public:
    PluginChain() {}
    ~PluginChain() { Unload(); }

    // Загружает из каталога все *.so нужного вида (по алфавиту). Возвращает
    // строки лога для человека (что загружено, что пропущено и почему).
    // Пустой каталог или его отсутствие - не ошибка: цепочка просто пустая.
    std::vector<std::string> Load(const std::string &dir, int sampleRate,
                                  PluginKind kind = PLUGIN_CAPTURE);

    void Unload();

    // Моно: пропускает кадр через цепочку на месте. Пустая цепочка - ничего
    // не делает. Плагин, бросивший C++-исключение, отключается до конца
    // звонка.
    void Process(int16_t *samples, size_t count);

    // Стерео (цепочка наушников): left/right на входе обычно одинаковы.
    // Стерео-плагины получают оба канала, моно-плагины - каждый канал своим
    // экземпляром.
    void ProcessStereo(int16_t *left, int16_t *right, size_t count);

    size_t Count() const { return fItems.size(); }
    // true, если есть хоть один плагин с softphone_plugin_process_stereo
    bool HasStereo() const { return fHasStereo; }
    // "gate -> echo" для строки статуса
    std::string Describe() const;

private:
    struct Item {
        std::string file;
        std::string name;
        intptr_t handle = 0;     // image_id (Haiku) или dlopen-хэндл
        sp_process_fn process = nullptr;
        sp_process_stereo_fn process_stereo = nullptr;
        sp_destroy_fn destroy = nullptr;
        sp_create_fn create = nullptr;
        void *inst = nullptr;
        void *inst2 = nullptr;   // второй канал для моно-плагина в стерео-цепочке
        std::string conf;
        bool enabled = true;
    };
    std::vector<Item> fItems;
    bool fHasStereo = false;
    int fRate = 8000;
};
