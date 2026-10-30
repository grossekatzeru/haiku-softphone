/**
 * @file recorder.h  Запись разговора в стерео WAV (8 кГц, 16 бит):
 * левый канал - микрофон (то, что слышит собеседник), правый - голос собеседника.
 *
 * AddMic/AddRx можно звать из разных потоков. Данные копятся в очередях, а
 * отдельный поток по часам (каждые 50 мс) пишет в файл ровно столько кадров,
 * сколько прошло времени; недостающее добивается тишиной. Так звук не
 * блокируется диском и каналы не "уплывают" друг от друга.
 */
#pragma once

#include <pthread.h>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>

class CallRecorder {
public:
    CallRecorder() {}
    ~CallRecorder() { Stop(); }

    // Открывает файл и запускает поток записи. false - файл не создан.
    bool Start(const std::string &path);
    // Дописывает остаток, закрывает файл, правит заголовок WAV.
    void Stop();

    void AddMic(const int16_t *s, size_t n) { Add(fMic, s, n); }
    void AddRx(const int16_t *s, size_t n) { Add(fRx, s, n); }

    const std::string &Path() const { return fPath; }
    double Seconds() const { return fFrames / 8000.0; }

private:
    void Add(std::deque<int16_t> &q, const int16_t *s, size_t n);
    static void *ThreadEntry(void *arg);
    void Run();
    void WriteFrames(size_t n);
    void WriteHeader();

    FILE *fFile = nullptr;
    std::string fPath;
    pthread_t fThread;
    bool fThreadStarted = false;
    volatile bool fStop = false;
    pthread_mutex_t fMutex = PTHREAD_MUTEX_INITIALIZER;
    std::deque<int16_t> fMic, fRx;
    uint32_t fFrames = 0;
};
