/**
 * @file audio_window.h  Окно "Аудио параметры": цепочки плагинов микрофона и
 * наушников. На каждый плагин одна строка (список, "-", шестигранник);
 * пустая строка внизу появляется сразу, как заполнена предыдущая. Порядок
 * строк = порядок в цепочке; файлы в папке плагинов получают номера по
 * позиции (10_имя.so, 20_...; для наушников H10_имя.so ...). Плагины
 * копируются из ../plugins (каталог выше папки программы).
 */
#pragma once

#include <Window.h>
#include <Messenger.h>
#include <StringView.h>
#include <GroupView.h>
#include <MessageRunner.h>

#include <string>
#include <vector>

#include "audio_devices.h"

class BButton;
class BMenuField;
class GainSlider;
class LevelView;

enum {
    MSG_AUDIO_PICK   = 'apck',   // выбран плагин: "chain", "row", "name"
    MSG_AUDIO_REMOVE = 'arem',   // кнопка "-": "chain", "row"
    MSG_AUDIO_CONF   = 'acfg',   // шестигранник: "chain", "row"
    MSG_AUDIO_REBUILD = 'arbd', // перерисовать панель (отложенно): "chain"
    MSG_AUDIO_CLOSED = 'aucl',   // окно закрыто (окно -> главное)
    MSG_AUDIO_DEVICE = 'adev',   // выбрано устройство: "chain", "name" ("" - системное)
    MSG_AUDIO_GAIN_LIVE = 'aglv', // ползунок двигают: "chain"
    MSG_AUDIO_GAIN_SAVE = 'agsv', // ползунок отпустили: "chain"
    MSG_AUDIO_MIC_TEST  = 'amtt', // кнопка "Тест" микрофона
    MSG_AUDIO_TONE_TEST = 'attt', // кнопка "Тест" наушников
    MSG_AUDIO_TONE_STOP = 'atts'  // синус сам выключается через 3 секунды
};

class AudioWindow : public BWindow {
public:
    AudioWindow(BRect frame, BMessenger owner);
    ~AudioWindow() override;
    bool QuitRequested() override;
    void MessageReceived(BMessage* msg) override;

private:
    struct Source { std::string name, path; };

    void _StopTests();
    void _Rebuild(int chain);
    void _Apply(int chain);
    void _Hint(const char* text);

    BMessenger   fOwner;
    BGroupView*  fRows[2];                 // 0 - микрофон, 1 - наушники
    std::vector<std::string> fNames[2];    // имена плагинов по порядку (пусто - нет)
    std::vector<Source>      fAvailable;   // что есть в ../plugins
    BStringView* fHint;
    GainSlider*  fGain[2] = { nullptr, nullptr };
    LevelView*   fLevel = nullptr;               // уровень микрофона
    BButton*     fTestButton[2] = { nullptr, nullptr };
    MicTester*   fMic = nullptr;
    ToneTester*  fTone = nullptr;
    BMessageRunner* fToneRunner = nullptr;
    BMessageRunner* fRebuildRunner[2] = { nullptr, nullptr };
    void _RebuildLater(int chain);
};
