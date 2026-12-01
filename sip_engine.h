/**
 * @file sip_engine.h  Вся логика SIP/RTP/захвата-воспроизведения звука
 */
#pragma once

#include <Messenger.h>
#include <Locker.h>
#include <Autolock.h>
#include <SoundPlayer.h>
#include <MediaDefs.h>
#include <MediaRoster.h>
#include <MediaRecorder.h>

#include <re.h>
#include <FileGameSound.h>

#include "plugin_host.h"
#include "events.h"
#include "recorder.h"
#include "audio_devices.h"

#include <pthread.h>
#include <atomic>
#include <vector>
#include <string>
#include <cstdint>

// Сообщения движка
enum {
    MSG_EVENT             = 'evnt', // событие движка, см. events.h
    MSG_LEVEL             = 'levl',
    MSG_OUTPUT_LEVEL     = 'olev', // Константа для правого канала (наушники)
    MSG_INCOMING          = 'inc ',
    MSG_INCOMING_CLEARED  = 'incc',
};

// Кольцевой буфер
class AudioRingBuffer {
public:
    explicit AudioRingBuffer(size_t capacitySamples)
        : fBuf(capacitySamples), fCap(capacitySamples), fHead(0), fTail(0),
          fCount(0)
    {
    }

    void Write(const int16_t *samples, size_t count)
    {
        BAutolock lock(fLock);
        for (size_t i = 0; i < count; ++i) {
            fBuf[fHead] = samples[i];
            fHead = (fHead + 1) % fCap;
            if (fCount < fCap) {
                ++fCount;
            } else {
                fTail = (fTail + 1) % fCap;
            }
        }
    }

    size_t Read(int16_t *out, size_t count)
    {
        BAutolock lock(fLock);
        size_t n = count < fCount ? count : fCount;
        for (size_t i = 0; i < n; ++i) {
            out[i] = fBuf[fTail];
            fTail = (fTail + 1) % fCap;
        }
        fCount -= n;
        return n;
    }

private:
    BLocker fLock;
    std::vector<int16_t> fBuf;
    size_t fCap;
    size_t fHead;
    size_t fTail;
    size_t fCount;
};

// Обработка звука с микрофона: сырой формат Media Kit -> моно 16 бит 8 кГц.
// Перед децимацией - ФНЧ 3.4 кГц (можно выключить, см. AudioSettings), с
// переносом состояния фильтра и фазы между буферами. Остальная обработка
// (гейт, эхо, ...) - плагины, см. plugin_host.h.
// Используется только из потока захвата Media Kit (Reset/SetAntiAlias - до
// запуска захвата).
class CaptureDsp {
public:
    CaptureDsp() { Reset(); }

    void Reset();
    void SetAntiAlias(bool on) { fAntiAlias = on; }

    bool Resample(const void *data, size_t bytes,
                  const media_raw_audio_format &fmt,
                  std::vector<int16_t> &out8k);

private:
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void SetLowpass(double fs, double fc, double q);
        float Process(float x)
        {
            float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    bool fAntiAlias = true;
    double fRate = 0;        // частота, под которую настроен фильтр
    Biquad fLp1, fLp2;       // два каскада = ФНЧ Баттерворта 4-го порядка
    double fPos = 0;         // позиция следующего выходного сэмпла
                             // (0 = первый сэмпл текущего блока, -1 = fPrev)
    float fPrev = 0;         // последний сэмпл предыдущего блока
};

// Главный класс SipEngine
class SipEngine {
public:
    SipEngine(BMessenger windowMessenger, AudioRingBuffer *ring,
              const char *registrar, const char *aor, const char *user,
              const char *pass);
    ~SipEngine();

    bool Start();
    void Stop();

    void Call(const char *destUri);
    void Hangup();
    void CloseAudio(); // Публичный метод закрытия звука
    void AnswerIncoming();
    void RejectIncoming();

    // Запись разговора: direction "In"/"Out", number - номер собеседника (для имени
    // файла). Результат приходит событиями EV_RECORD_*. Запись останавливается
    // сама при завершении звонка.
    void StartRecording(const char *direction, const char *number);
    void StopRecording();
    // Mute: собеседнику уходит тишина (индикатор микрофона не меняется)
    void SetMute(bool on) { fMute.store(on); }

    // Режим "Подробно" (флажок в окне "Инфо"): включает техничecкие строки журнала
    void SetVerbose(bool on) { fVerbose.store(on); }

private:
    static void *ThreadEntry(void *arg);
    void ThreadMain();

    static int auth_handler_s(char **user, char **pass, const char *realm, void *arg);
    int AuthHandler(char **user, char **pass, const char *realm);

    static void register_handler_s(int err, const struct sip_msg *msg, void *arg);
    void RegisterHandler(int err, const struct sip_msg *msg);

    static void connect_handler_s(const struct sip_msg *msg, void *arg);
    void ConnectHandler(const struct sip_msg *msg);

    static int desc_handler_s(struct mbuf **descp, const struct sa *, const struct sa *, void *arg);
    int DescHandler(struct mbuf **descp);

    static int offer_handler_s(struct mbuf **mbp, const struct sip_msg *msg, void *arg);
    int OfferHandler(struct mbuf **mbp, const struct sip_msg *msg);

    static int answer_handler_s(const struct sip_msg *msg, void *arg);
    int AnswerHandler(const struct sip_msg *msg);

    static void progress_handler_s(const struct sip_msg *msg, void *arg);
    void ProgressHandler(const struct sip_msg *msg);

    static void establish_handler_s(const struct sip_msg *, void *arg);
    void EstablishHandler();

    static void close_handler_s(int err, const struct sip_msg *msg, void *arg);
    void CloseHandler(int err, const struct sip_msg *msg);

    static void rtp_handler_s(const struct sa *src, const struct rtp_header *hdr, struct mbuf *mb, void *arg);
    void RtpHandler(const struct sa *src, const struct rtp_header *hdr, struct mbuf *mb);
    // Пока звонок не принят: шлём на адрес АТС тихий RTP, чтобы она узнала наш
    // внешний адрес (NAT) и прислала раннее медиа (гудки) именно нам.
    void StartEarlyRtp();
    void StopEarlyRtp();
    void EarlyRtpTick();
    static void early_rtp_tmr_h(void *arg);

    static void exit_handler_s(void *arg);

    // Режим "Подробно": движок присылает технические строки (SIP-сообщения,
    // статистика RTP). Выключен - эти данные даже не собираются.
    void PostVerbose(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
    void ResetRtpStats();
    void PostRtpStats(const char *label);
    void StartStats();
    void StopStats();
    void FinishStats();
    void StatsTick();
    static void stats_tmr_h(void *arg);
    static void trace_handler_s(bool tx, enum sip_transp tp, const struct sa *src,
                                const struct sa *dst, const uint8_t *pkt,
                                size_t len, void *arg);
    void TraceHandler(bool tx, enum sip_transp tp, const struct sa *src,
                      const struct sa *dst, const uint8_t *pkt, size_t len);

    void PostEvent(int32 code, const char *s1 = nullptr,
                   const char *s2 = nullptr, int32 n1 = 0, int32 n2 = 0);
    void PostLevel(float level);
    void PostOutputLevel(float level);
    bigtime_t fLastOutputLevelPost = 0;
    void PostIncoming(const std::string &from);
    void PostIncomingCleared();

    void StartPlayback();
    void StopPlayback();
    static void PlayProc_s(void *cookie, void *buffer, size_t size,
                           const media_raw_audio_format &format);
    void FillPlayback(void *buffer, size_t size,
                      const media_raw_audio_format &format);
    // Преобразование 8 кГц -> формат выбранной карты (частота, каналы, тип сэмпла)
    void FillPlaybackConverted(void *buffer, size_t size,
                               const media_raw_audio_format &format);
    typedef void (*PlayFunc)(void *, void *, size_t, const media_raw_audio_format &);
    // Плеер на выбранное устройство (device пусто или не открылось - системный
    // выход через микшер). Если открыт узел карты, *held = true: после удаления
    // плеера узел надо вернуть (ReleaseNode).
    BSoundPlayer *NewPlayer(const media_raw_audio_format &fmt, const char *name,
                            PlayFunc proc, const std::string &device,
                            media_node *node, bool *held);
    void ReleaseNode(media_node *node, bool *held);

    // Рингтон входящего вызова (отдельный BSoundPlayer, виден в Cortex
    // как узел "softphone ring" пока звонит)
    // kind: 0 - рингтон входящего/гудки "ожидание ответа", 1 - тихий сигнал
    // "соединяюсь" (пока АТС ещё ничего не ответила)
    void StartRingtone(int kind = 0);
    void StopRingtone();                 // останавливает и рингтон, и "соединяюсь"
    void StartConnectingSound();         // файл sounds/connecting.* или тихий сигнал
    static void heartbeat_tmr_h(void *arg);
    static void RingBufferProc(void *cookie, void *buffer, size_t size,
                               const media_raw_audio_format &format);

    void StartCapture();
    void StopCapture();
    static void RecordHook_s(void *cookie, bigtime_t timestamp, void *data, size_t size, const media_format &format);
    void OnCapturedBuffer(void *data, size_t size, const media_format &format);

    BMessenger fWin;
    AudioRingBuffer *fRing;
    std::string fRegistrar, fAor, fUser, fPass;

    pthread_t fThread;
    thread_id fSystemThread = -1;
    bool fRunning;

    struct sip *fSip;
    struct sipsess_sock *fSessSock;
    struct sdp_session *fSdp;
    struct sdp_media *fSdpMedia;
    struct sipsess *fSess;
    struct sipreg *fReg;
    struct sip_msg *fIncomingMsg = nullptr;
    struct rtp_sock *fRtp;
    struct dnsc *fDnsc;

    BSoundPlayer *fPlayer = nullptr;
    struct tmr    fEarlyTmr;                // таймер "тихого" RTP до ответа (пробивает NAT)
    bool          fEarlyActive = false;
    std::atomic<bool> fVerbose{false};
    std::atomic<bool> fMute{false};
    CallRecorder *fRec = nullptr;      // под fRecLock
    BLocker fRecLock;
    // Статистика RTP звонка (пишет поток libre, читает он же или поток окна под re_thread_enter)
    uint64_t      fRxPackets = 0, fRxBytes = 0;
    uint32_t      fRxLost = 0, fTxPackets = 0;
    bool          fSeqInit = false, fTransitInit = false, fStatsFinished = false;
    uint16_t      fLastSeq = 0;
    double        fJitter = 0;          // в единицах RTP-времени (1/8 мс)
    int64_t       fPrevTransit = 0;
    struct tmr    fStatsTmr;
    bool          fStatsActive = false;
    bool          fRtpLogged = false;       // первый RTP-пакет звонка уже записан в журнал
    bool          fRtpUnsupportedLogged = false;
    PluginChain fOutPlugins;            // цепочка наушников (H*_имя.so)
    std::string fPlaybackChain;         // для события EV_CAPTURE_STARTED
    int fPlaybackProblems = 0;
    int fPlayChannels = 1;
    std::vector<int16_t> fPlayL, fPlayR;
    std::atomic<float> fOutPeak{0.0f};  // пик выходного звука с прошлого опроса
    std::atomic<float> fOutGain{1.0f};  // громкость наушников (0..1.5)
    std::atomic<float> fInGain{1.0f};   // громкость микрофона (0..1.5)
    media_node fPlayNode{};              // узел выбранных наушников (если открыт напрямую)
    bool fPlayNodeHeld = false;
    media_node fRingNode{};
    bool fRingNodeHeld = false;
    double fResPhase = 0.0;              // позиция интерполяции 8 кГц -> частота карты
    int16_t fResTailL[2] = {0, 0}, fResTailR[2] = {0, 0};  // не использованные отсчёты 8 кГц
    int fResTailCount = 0;

    BSoundPlayer *fRingPlayer = nullptr;
    BFileGameSound *fConnFile = nullptr; // свой звуковой файл "соединяюсь"
    int fRingKind = 0;
    struct tmr fHeartbeat;           // будит цикл libre, см. ThreadMain
    BLocker fRingLock;               // Start/StopRingtone зовут из разных потоков
    uint64_t fRingPos = 0;           // позиция в сэмплах внутри такта рингтона

    BMediaRecorder *fRecorder = nullptr;
    media_node fCaptureInputNode{};
    media_format fRecordFormat{};
    bool fCaptureConnected = false;
    CaptureDsp fDsp;
    PluginChain fPlugins;
    std::string fCaptureChain;   // для события EV_CAPTURE_STARTED
    bool fCaptureAaOff = false;
    int fCaptureProblems = 0;
    std::vector<int16_t> fSendAccum;
    uint32_t fSendTs;
    bigtime_t fLastLevelPost = 0;
    BLocker fSendLock;
};
