#include "recorder.h"

#include <OS.h>
#include <vector>
#include <cstring>
#include <algorithm>

static const size_t kMaxQueue = 8000;   // не больше 1 с в очереди, дальше - самое старое выбрасываем

static void put16(unsigned char *p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }
static void put32(unsigned char *p, uint32_t v)
{
    p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = v >> 24;
}

void CallRecorder::WriteHeader()
{
    unsigned char h[44];
    uint32_t data = fFrames * 4;           // 2 канала * 2 байта
    memcpy(h, "RIFF", 4);  put32(h + 4, 36 + data);
    memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16);
    put16(h + 20, 1);                      // PCM
    put16(h + 22, 2);                      // каналы
    put32(h + 24, 8000);
    put32(h + 28, 8000 * 4);
    put16(h + 32, 4);
    put16(h + 34, 16);
    memcpy(h + 36, "data", 4);  put32(h + 40, data);
    fseek(fFile, 0, SEEK_SET);
    fwrite(h, 1, sizeof(h), fFile);
}

bool CallRecorder::Start(const std::string &path)
{
    if (fFile)
        return false;
    fFile = fopen(path.c_str(), "wb");
    if (!fFile)
        return false;
    fPath = path;
    fFrames = 0;
    fMic.clear();
    fRx.clear();
    WriteHeader();                         // заглушка, уточняется в Stop()
    fStop = false;
    if (pthread_create(&fThread, nullptr, ThreadEntry, this) != 0) {
        fclose(fFile);
        fFile = nullptr;
        return false;
    }
    fThreadStarted = true;
    return true;
}

void CallRecorder::Stop()
{
    if (!fFile)
        return;
    fStop = true;
    if (fThreadStarted) {
        pthread_join(fThread, nullptr);
        fThreadStarted = false;
    }
    // остаток очередей
    pthread_mutex_lock(&fMutex);
    size_t rest = std::max(fMic.size(), fRx.size());
    pthread_mutex_unlock(&fMutex);
    WriteFrames(rest);
    WriteHeader();
    fclose(fFile);
    fFile = nullptr;
}

void CallRecorder::Add(std::deque<int16_t> &q, const int16_t *s, size_t n)
{
    pthread_mutex_lock(&fMutex);
    q.insert(q.end(), s, s + n);
    while (q.size() > kMaxQueue)
        q.pop_front();
    pthread_mutex_unlock(&fMutex);
}

void *CallRecorder::ThreadEntry(void *arg)
{
    static_cast<CallRecorder *>(arg)->Run();
    return nullptr;
}

void CallRecorder::Run()
{
    bigtime_t last = system_time();
    double owed = 0;
    while (!fStop) {
        snooze(50000);
        bigtime_t now = system_time();
        owed += (now - last) * 8000.0 / 1000000.0;
        last = now;
        size_t n = (size_t)owed;
        owed -= n;
        WriteFrames(n);
    }
}

void CallRecorder::WriteFrames(size_t n)
{
    if (!n || !fFile)
        return;
    std::vector<int16_t> out(n * 2, 0);
    pthread_mutex_lock(&fMutex);
    size_t m = std::min(n, fMic.size());
    for (size_t i = 0; i < m; ++i) out[i * 2] = fMic[i];
    fMic.erase(fMic.begin(), fMic.begin() + m);
    size_t r = std::min(n, fRx.size());
    for (size_t i = 0; i < r; ++i) out[i * 2 + 1] = fRx[i];
    fRx.erase(fRx.begin(), fRx.begin() + r);
    pthread_mutex_unlock(&fMutex);

    // WAV - little endian; на x86 Haiku порядок хостовый совпадает
    fwrite(out.data(), sizeof(int16_t), out.size(), fFile);
    fFrames += (uint32_t)n;
}
