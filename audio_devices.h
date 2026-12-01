/**
 * @file audio_devices.h  Выбор устройств ввода/вывода звука и проверка
 * (тест) микрофона и наушников.
 *
 * Пустое имя устройства = "системное по умолчанию": всё работает, как раньше
 * (микрофон из GetAudioInput, наушники через системный микшер).
 * Выбранное устройство открывается напрямую (узел Media Kit карты), поэтому
 * его формат (частота, число каналов, тип сэмпла) может быть любым:
 * преобразование 8 кГц <-> частота карты делает программа.
 */
#pragma once

#include <MediaDefs.h>
#include <MediaNode.h>
#include <Messenger.h>
#include <MediaRecorder.h>
#include <SoundPlayer.h>

#include <atomic>
#include <string>
#include <vector>

// Имена доступных входов (микрофонов) и выходов (наушников/колонок) карт.
// "Системное по умолчанию" в списки не входит - его добавляет окно.
std::vector<std::string> ListAudioInputs();
std::vector<std::string> ListAudioOutputs();

// Открывает узел устройства по имени. Узел надо вернуть через
// BMediaRoster::ReleaseNode(). Пустое имя - B_NAME_NOT_FOUND (брать системное).
status_t OpenAudioInputNode(const std::string& name, media_node* node);
status_t OpenAudioOutputNode(const std::string& name, media_node* node);

// Байт на сэмпл для формата media_raw_audio_format::format (0 - неизвестный)
size_t AudioSampleBytes(uint32 format);
// Записывает один сэмпл v (-1..1) в заданном формате
void AudioWriteSample(void* dst, uint32 format, float v);
// Пиковое значение 0..1 в буфере произвольного формата
float AudioPeak(const void* data, size_t bytes, const media_raw_audio_format& fmt);

// Громкость 0..150 % -> множитель
inline float AudioGainFactor(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 150) percent = 150;
    return percent / 100.0f;
}

// Проверка микрофона: пишет с выбранного устройства и присылает окну уровень
// (сообщение what=MSG_AUDIO_LEVEL, поле "level" 0..1 с учётом громкости).
enum { MSG_AUDIO_LEVEL = 'alvl' };

class MicTester {
public:
    explicit MicTester(BMessenger target) : fTarget(target) {}
    ~MicTester() { Stop(); }

    status_t Start(const std::string& device, int gainPercent);
    void Stop();
    bool Running() const { return fRecorder != nullptr; }
    void SetGain(int percent) { fGain.store(AudioGainFactor(percent)); }

private:
    static void RecordHook(void* cookie, bigtime_t, void* data, size_t size,
                           const media_format& format);

    BMessenger        fTarget;
    BMediaRecorder*   fRecorder = nullptr;
    media_node        fNode{};
    bool              fNodeHeld = false;
    std::atomic<float> fGain{1.0f};
    bigtime_t         fLastPost = 0;
};

// Проверка наушников: синус 440 Гц с выбранной громкостью.
class ToneTester {
public:
    ToneTester() {}
    ~ToneTester() { Stop(); }

    status_t Start(const std::string& device, int gainPercent);
    void Stop();
    bool Running() const { return fPlayer != nullptr; }
    void SetGain(int percent) { fGain.store(AudioGainFactor(percent)); }

private:
    static void PlayHook(void* cookie, void* buffer, size_t size,
                         const media_raw_audio_format& format);

    BSoundPlayer*     fPlayer = nullptr;
    media_node        fNode{};
    bool              fNodeHeld = false;
    std::atomic<float> fGain{1.0f};
    double            fPhase = 0.0;
};
