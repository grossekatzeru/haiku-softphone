#include "audio_devices.h"

#include <MediaAddOn.h>
#include <MediaRoster.h>
#include <Message.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

bool OwnNode(const char* name)
{
    return strncmp(name, "softphone", 9) == 0 || strncmp(name, "Softphone", 9) == 0;
}

void AddUnique(std::vector<std::string>& v, const char* name)
{
    if (!name || !*name || OwnNode(name))
        return;
    if (std::find(v.begin(), v.end(), name) == v.end())
        v.push_back(name);
}

media_format RawAudioFormat()
{
    media_format fmt;                    // конструктор обнуляет структуру
    fmt.type = B_MEDIA_RAW_AUDIO;
    fmt.u.raw_audio = media_raw_audio_format::wildcard;
    return fmt;
}

// input = true: источники звука (микрофоны), иначе приёмники (наушники)
std::vector<std::string> ListNodes(bool input)
{
    std::vector<std::string> names;
    BMediaRoster* roster = BMediaRoster::Roster();
    if (!roster)
        return names;

    media_format fmt = RawAudioFormat();
    const uint64 kinds = input ? (B_BUFFER_PRODUCER | B_PHYSICAL_INPUT)
                               : (B_BUFFER_CONSUMER | B_PHYSICAL_OUTPUT);

    live_node_info infos[64];
    int32 count = 64;
    if (roster->GetLiveNodes(infos, &count, input ? nullptr : &fmt,
                             input ? &fmt : nullptr, nullptr, kinds) == B_OK) {
        for (int32 i = 0; i < count; ++i)
            AddUnique(names, infos[i].name);
    }

    // спящие узлы: карты, не выбранные "по умолчанию" в настройках Медиа
    dormant_node_info dinfos[32];
    int32 dcount = 32;
    if (roster->GetDormantNodes(dinfos, &dcount, input ? nullptr : &fmt,
                                input ? &fmt : nullptr, nullptr, kinds) == B_OK) {
        for (int32 i = 0; i < dcount; ++i)
            AddUnique(names, dinfos[i].name);
    }
    return names;
}

status_t OpenNode(bool input, const std::string& name, media_node* node)
{
    if (name.empty())
        return B_NAME_NOT_FOUND;
    BMediaRoster* roster = BMediaRoster::Roster();
    if (!roster)
        return B_ERROR;

    media_format fmt = RawAudioFormat();
    const uint64 kinds = input ? (B_BUFFER_PRODUCER | B_PHYSICAL_INPUT)
                               : (B_BUFFER_CONSUMER | B_PHYSICAL_OUTPUT);

    live_node_info infos[64];
    int32 count = 64;
    if (roster->GetLiveNodes(infos, &count, input ? nullptr : &fmt,
                             input ? &fmt : nullptr, nullptr, kinds) == B_OK) {
        for (int32 i = 0; i < count; ++i) {
            if (name == infos[i].name)
                return roster->GetNodeFor(infos[i].node.node, node);
        }
    }

    dormant_node_info dinfos[32];
    int32 dcount = 32;
    if (roster->GetDormantNodes(dinfos, &dcount, input ? nullptr : &fmt,
                                input ? &fmt : nullptr, nullptr, kinds) == B_OK) {
        for (int32 i = 0; i < dcount; ++i) {
            if (name == dinfos[i].name)
                return roster->InstantiateDormantNode(dinfos[i], node);
        }
    }
    return B_NAME_NOT_FOUND;
}

} // namespace

std::vector<std::string> ListAudioInputs()  { return ListNodes(true); }
std::vector<std::string> ListAudioOutputs() { return ListNodes(false); }

status_t OpenAudioInputNode(const std::string& name, media_node* node)
{
    return OpenNode(true, name, node);
}

status_t OpenAudioOutputNode(const std::string& name, media_node* node)
{
    return OpenNode(false, name, node);
}

size_t AudioSampleBytes(uint32 format)
{
    switch (format) {
    case media_raw_audio_format::B_AUDIO_FLOAT: return sizeof(float);
    case media_raw_audio_format::B_AUDIO_INT:   return sizeof(int32);
    case media_raw_audio_format::B_AUDIO_SHORT: return sizeof(int16);
    case media_raw_audio_format::B_AUDIO_UCHAR: return sizeof(uint8);
    case media_raw_audio_format::B_AUDIO_CHAR:  return sizeof(int8);
    }
    return 0;
}

void AudioWriteSample(void* dst, uint32 format, float v)
{
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    switch (format) {
    case media_raw_audio_format::B_AUDIO_FLOAT:
        *static_cast<float*>(dst) = v;
        break;
    case media_raw_audio_format::B_AUDIO_INT:
        *static_cast<int32*>(dst) = (int32)(v * 2147483647.0f);
        break;
    case media_raw_audio_format::B_AUDIO_SHORT:
        *static_cast<int16*>(dst) = (int16)(v * 32767.0f);
        break;
    case media_raw_audio_format::B_AUDIO_UCHAR:
        *static_cast<uint8*>(dst) = (uint8)(128.0f + v * 127.0f);
        break;
    case media_raw_audio_format::B_AUDIO_CHAR:
        *static_cast<int8*>(dst) = (int8)(v * 127.0f);
        break;
    }
}

float AudioPeak(const void* data, size_t bytes, const media_raw_audio_format& fmt)
{
    float peak = 0.0f;
    switch (fmt.format) {
    case media_raw_audio_format::B_AUDIO_FLOAT: {
        const float* p = static_cast<const float*>(data);
        for (size_t i = 0, n = bytes / sizeof(float); i < n; ++i)
            peak = std::max(peak, std::fabs(p[i]));
        break;
    }
    case media_raw_audio_format::B_AUDIO_SHORT: {
        const int16* p = static_cast<const int16*>(data);
        for (size_t i = 0, n = bytes / sizeof(int16); i < n; ++i)
            peak = std::max(peak, std::fabs(p[i] / 32768.0f));
        break;
    }
    case media_raw_audio_format::B_AUDIO_INT: {
        const int32* p = static_cast<const int32*>(data);
        for (size_t i = 0, n = bytes / sizeof(int32); i < n; ++i)
            peak = std::max(peak, std::fabs(p[i] / 2147483648.0f));
        break;
    }
    case media_raw_audio_format::B_AUDIO_UCHAR: {
        const uint8* p = static_cast<const uint8*>(data);
        for (size_t i = 0; i < bytes; ++i)
            peak = std::max(peak, std::fabs((p[i] - 128) / 128.0f));
        break;
    }
    case media_raw_audio_format::B_AUDIO_CHAR: {
        const int8* p = static_cast<const int8*>(data);
        for (size_t i = 0; i < bytes; ++i)
            peak = std::max(peak, std::fabs(p[i] / 128.0f));
        break;
    }
    }
    return peak > 1.0f ? 1.0f : peak;
}

// ---- Проверка микрофона ----

status_t MicTester::Start(const std::string& device, int gainPercent)
{
    if (fRecorder)
        return B_OK;
    BMediaRoster* roster = BMediaRoster::Roster();
    if (!roster)
        return B_ERROR;

    SetGain(gainPercent);

    status_t err = OpenAudioInputNode(device, &fNode);
    if (err != B_OK)
        err = roster->GetAudioInput(&fNode);    // не выбрано или пропало: системный
    if (err != B_OK)
        return err;
    fNodeHeld = true;

    fRecorder = new BMediaRecorder("softphone mic test", B_MEDIA_RAW_AUDIO);
    if (fRecorder->InitCheck() != B_OK) {
        err = fRecorder->InitCheck();
        goto fail;
    }

    {
        media_format accept = RawAudioFormat();
        fRecorder->SetAcceptedFormat(accept);
        fRecorder->SetHooks(&MicTester::RecordHook, nullptr, this);

        media_output output;
        int32 count = 0;
        err = roster->GetFreeOutputsFor(fNode, &output, 1, &count, B_MEDIA_RAW_AUDIO);
        if (err != B_OK || count < 1) {
            if (err == B_OK)
                err = B_BUSY;           // вход занят (идёт звонок?)
            goto fail;
        }
        media_format format = RawAudioFormat();
        format.u.raw_audio = output.format.u.raw_audio;
        err = fRecorder->Connect(fNode, &output, &format);
        if (err != B_OK)
            goto fail;
    }
    fLastPost = 0;
    err = fRecorder->Start();
    if (err != B_OK) {
        fRecorder->Disconnect();
        goto fail;
    }
    return B_OK;

fail:
    fRecorder->SetHooks(nullptr, nullptr, nullptr);
    delete fRecorder;
    fRecorder = nullptr;
    roster->ReleaseNode(fNode);
    fNodeHeld = false;
    return err;
}

void MicTester::Stop()
{
    if (fRecorder) {
        fRecorder->Stop(true);
        fRecorder->Disconnect();
        fRecorder->SetHooks(nullptr, nullptr, nullptr);
        delete fRecorder;
        fRecorder = nullptr;
    }
    if (fNodeHeld) {
        if (BMediaRoster* roster = BMediaRoster::Roster())
            roster->ReleaseNode(fNode);
        fNodeHeld = false;
    }
}

void MicTester::RecordHook(void* cookie, bigtime_t, void* data, size_t size,
                           const media_format& format)
{
    MicTester* self = static_cast<MicTester*>(cookie);
    const bigtime_t now = system_time();
    if (now - self->fLastPost < 40000)      // не чаще 25 раз в секунду
        return;
    self->fLastPost = now;

    float level = AudioPeak(data, size, format.u.raw_audio) * self->fGain.load();
    if (level > 1.0f) level = 1.0f;
    BMessage m(MSG_AUDIO_LEVEL);
    m.AddFloat("level", level);
    self->fTarget.SendMessage(&m);
}

// ---- Проверка наушников ----

status_t ToneTester::Start(const std::string& device, int gainPercent)
{
    if (fPlayer)
        return B_OK;
    SetGain(gainPercent);
    fPhase = 0.0;

    BSoundPlayer* p = nullptr;
    if (OpenAudioOutputNode(device, &fNode) == B_OK) {
        fNodeHeld = true;
        media_multi_audio_format fmt = media_multi_audio_format::wildcard;
        p = new BSoundPlayer(fNode, &fmt, "softphone tone", nullptr, &ToneTester::PlayHook,
                             nullptr, this);
        if (p->InitCheck() != B_OK) {
            delete p;
            p = nullptr;
            if (BMediaRoster* roster = BMediaRoster::Roster())
                roster->ReleaseNode(fNode);
            fNodeHeld = false;
        }
    }
    if (!p) {                                   // не выбрано или не открылось: системный выход
        media_raw_audio_format fmt = media_raw_audio_format::wildcard;
        fmt.frame_rate    = 44100;
        fmt.channel_count = 2;
        fmt.format        = media_raw_audio_format::B_AUDIO_SHORT;
        fmt.byte_order    = B_MEDIA_HOST_ENDIAN;
        fmt.buffer_size   = 2048 * sizeof(int16) * 2;
        p = new BSoundPlayer(&fmt, "softphone tone", &ToneTester::PlayHook, nullptr, this);
        if (p->InitCheck() != B_OK) {
            status_t err = p->InitCheck();
            delete p;
            return err;
        }
    }
    fPlayer = p;
    fPlayer->Start();
    fPlayer->SetHasData(true);
    return B_OK;
}

void ToneTester::Stop()
{
    if (fPlayer) {
        fPlayer->Stop();
        delete fPlayer;
        fPlayer = nullptr;
    }
    if (fNodeHeld) {
        if (BMediaRoster* roster = BMediaRoster::Roster())
            roster->ReleaseNode(fNode);
        fNodeHeld = false;
    }
}

void ToneTester::PlayHook(void* cookie, void* buffer, size_t size,
                          const media_raw_audio_format& format)
{
    ToneTester* self = static_cast<ToneTester*>(cookie);
    const size_t bytes = AudioSampleBytes(format.format);
    const size_t channels = format.channel_count ? format.channel_count : 1;
    if (bytes == 0) {
        memset(buffer, 0, size);
        return;
    }
    const size_t frames = size / (bytes * channels);
    const double rate = format.frame_rate > 0 ? format.frame_rate : 44100.0;
    const double step = 2.0 * M_PI * 440.0 / rate;
    const float amp = 0.25f * self->fGain.load();   // 100 % = -12 дБ от полной шкалы

    uint8* out = static_cast<uint8*>(buffer);
    for (size_t i = 0; i < frames; ++i) {
        float v = (float)sin(self->fPhase) * amp;
        self->fPhase += step;
        if (self->fPhase > 2.0 * M_PI)
            self->fPhase -= 2.0 * M_PI;
        for (size_t c = 0; c < channels; ++c)
            AudioWriteSample(out + (i * channels + c) * bytes, format.format, v);
    }
    const size_t done = frames * channels * bytes;
    if (done < size)
        memset(out + done, 0, size - done);
}
