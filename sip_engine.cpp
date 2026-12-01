/**
 * @file sip_engine.cpp  См. sip_engine.h
 */
#include "sip_engine.h"
#include "settings.h"
#include "audio_devices.h"

#define DEBUG_MODULE "softphone"
#define DEBUG_LEVEL 7
#include <re_dbg.h>

#include <strings.h>
#include <Entry.h>
#include <Path.h>
#include <Node.h>
#include <NodeInfo.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <ctime>
#include <cctype>
#include <algorithm>

namespace {

// G.711 µ-law <-> 16-bit linear PCM.
int16_t ulaw2linear(unsigned char u_val)
{
    static const int BIAS = 0x84;
    int t;

    u_val = ~u_val;
    t = ((u_val & 0x0f) << 3) + BIAS;
    t <<= (u_val & 0x70) >> 4;

    return (int16_t)((u_val & 0x80) ? (BIAS - t) : (t - BIAS));
}

// G.711 A-law -> 16-bit linear (на случай, если АТС пришлёт PCMA)
int16_t alaw2linear(unsigned char a_val)
{
    int t, seg;

    a_val ^= 0x55;
    t = (a_val & 0x0f) << 4;
    seg = (a_val & 0x70) >> 4;
    switch (seg) {
    case 0:  t += 8; break;
    case 1:  t += 0x108; break;
    default: t += 0x108; t <<= seg - 1;
    }
    return (int16_t)((a_val & 0x80) ? t : -t);
}

unsigned char linear2ulaw(int16_t sample)
{
    static const int BIAS = 0x84;
    static const int CLIP = 32635;
    int sign, exponent, mantissa;
    unsigned char ulawbyte;

    sign = (sample < 0) ? 0x80 : 0x00;
    if (sign)
        sample = (int16_t)-sample;
    if (sample > CLIP)
        sample = CLIP;
    sample += BIAS;

    exponent = 7;
    for (int mask = 0x4000; (sample & mask) == 0 && exponent > 0; mask >>= 1)
        --exponent;

    mantissa = (sample >> (exponent + 3)) & 0x0F;
    ulawbyte = (unsigned char)~(sign | (exponent << 4) | mantissa);
    return ulawbyte;
}

static inline int16_t ClipToInt16(float v)
{
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)v;
}

// Пиковый уровень сигнала прямо на "сырых" данных из BMediaRecorder
float ComputePeakLevel(const void *data, size_t bytes, const media_raw_audio_format &fmt)
{
    if (fmt.channel_count == 0)
        return 0.0f;

    float peak = 0.0f;
    if (fmt.format == media_raw_audio_format::B_AUDIO_FLOAT) {
        size_t n = bytes / sizeof(float);
        const float *p = static_cast<const float *>(data);
        for (size_t i = 0; i < n; ++i) {
            float v = std::fabs(p[i]);
            if (v > peak) peak = v;
        }
    }
    else if (fmt.format == media_raw_audio_format::B_AUDIO_SHORT) {
        size_t n = bytes / sizeof(int16_t);
        const int16_t *p = static_cast<const int16_t *>(data);
        for (size_t i = 0; i < n; ++i) {
            float v = std::fabs(p[i] / 32768.0f);
            if (v > peak) peak = v;
        }
    }
    else if (fmt.format == media_raw_audio_format::B_AUDIO_INT) {
        size_t n = bytes / sizeof(int32_t);
        const int32_t *p = static_cast<const int32_t *>(data);
        for (size_t i = 0; i < n; ++i) {
            float v = std::fabs(p[i] / 2147483648.0f);
            if (v > peak) peak = v;
        }
    }
    else if (fmt.format == media_raw_audio_format::B_AUDIO_UCHAR) {
        size_t n = bytes;
        const uint8_t *p = static_cast<const uint8_t *>(data);
        for (size_t i = 0; i < n; ++i) {
            float v = std::fabs((p[i] - 128) / 128.0f);
            if (v > peak) peak = v;
        }
    }
    return peak > 1.0f ? 1.0f : peak;
}

// "Что дала система" -> моно float в единицах 16-битного сэмпла (±32768)
bool ToMonoFloat(const void *data, size_t bytes,
                 const media_raw_audio_format &fmt, std::vector<float> &mono)
{
    if (fmt.channel_count == 0 || fmt.frame_rate <= 0)
        return false;

    size_t sampleSize;
    switch (fmt.format) {
    case media_raw_audio_format::B_AUDIO_FLOAT: sampleSize = sizeof(float); break;
    case media_raw_audio_format::B_AUDIO_SHORT: sampleSize = sizeof(int16_t); break;
    case media_raw_audio_format::B_AUDIO_INT:   sampleSize = sizeof(int32_t); break;
    case media_raw_audio_format::B_AUDIO_UCHAR: sampleSize = sizeof(uint8_t); break;
    default: return false;
    }

    size_t bytesPerFrame = sampleSize * fmt.channel_count;
    size_t frames = bytes / bytesPerFrame;
    if (!frames) return false;

    mono.resize(frames);
    switch (fmt.format) {
    case media_raw_audio_format::B_AUDIO_FLOAT: {
        const float *p = static_cast<const float *>(data);
        for (size_t i = 0; i < frames; ++i) {
            float sum = 0;
            for (uint32 c = 0; c < fmt.channel_count; ++c)
                sum += p[i * fmt.channel_count + c];
            mono[i] = (sum / fmt.channel_count) * 32767.0f;
        }
        break;
    }
    case media_raw_audio_format::B_AUDIO_INT: {
        const int32_t *p = static_cast<const int32_t *>(data);
        for (size_t i = 0; i < frames; ++i) {
            double sum = 0;
            for (uint32 c = 0; c < fmt.channel_count; ++c)
                sum += p[i * fmt.channel_count + c] / 65536.0;
            mono[i] = float(sum / fmt.channel_count);
        }
        break;
    }
    case media_raw_audio_format::B_AUDIO_UCHAR: {
        const uint8_t *p = static_cast<const uint8_t *>(data);
        for (size_t i = 0; i < frames; ++i) {
            int32_t sum = 0;
            for (uint32 c = 0; c < fmt.channel_count; ++c)
                sum += (int32_t(p[i * fmt.channel_count + c]) - 128) * 256;
            mono[i] = float(sum) / fmt.channel_count;
        }
        break;
    }
    default: {
        const int16_t *p = static_cast<const int16_t *>(data);
        for (size_t i = 0; i < frames; ++i) {
            int32_t sum = 0;
            for (uint32 c = 0; c < fmt.channel_count; ++c)
                sum += p[i * fmt.channel_count + c];
            mono[i] = float(sum) / fmt.channel_count;
        }
        break;
    }
    }
    return true;
}

// Поиск дубликатов сетевых пакетов по Call-ID
bool SameCallId(const struct pl &a, const struct pl &b)
{
    return a.l == b.l && (a.l == 0 || 0 == memcmp(a.p, b.p, a.l));
}

} // namespace
// ---------------------------------------------------------------------
// CaptureDsp: ресемплер с ФНЧ и шумовой гейт
// ---------------------------------------------------------------------

void CaptureDsp::Biquad::SetLowpass(double fs, double fc, double q)
{
    // Фильтр нижних частот по формулам RBJ Audio EQ Cookbook
    const double w0 = 2.0 * M_PI * fc / fs;
    const double alpha = sin(w0) / (2.0 * q);
    const double cw = cos(w0);
    const double a0 = 1.0 + alpha;
    b0 = float(((1.0 - cw) / 2.0) / a0);
    b1 = float((1.0 - cw) / a0);
    b2 = b0;
    a1 = float((-2.0 * cw) / a0);
    a2 = float((1.0 - alpha) / a0);
    z1 = z2 = 0;
}

void CaptureDsp::Reset()
{
    fRate = 0;
    fPos = 0;
    fPrev = 0;
}

bool CaptureDsp::Resample(const void *data, size_t bytes,
                          const media_raw_audio_format &fmt,
                          std::vector<int16_t> &out8k)
{
    std::vector<float> x;
    if (!ToMonoFloat(data, bytes, fmt, x))
        return false;

    const double rate = fmt.frame_rate;
    const bool lp = fAntiAlias && rate > 8100.0;
    if (rate != fRate) {
        // Частота изменилась (или первый буфер): настраиваем фильтр заново.
        // Два каскада с добротностями Баттерворта 4-го порядка, срез 3.4 кГц
        // - как у телефонного канала, всё выше отбрасывается ДО децимации,
        // иначе оно сворачивается в слышимый диапазон (алиасинг = шипение).
        fRate = rate;
        fPos = 0;
        fPrev = 0;
        if (rate > 8100.0) { // фильтр настраиваем всегда, включение - флагом
            fLp1.SetLowpass(rate, 3400.0, 0.5412);
            fLp2.SetLowpass(rate, 3400.0, 1.3066);
        }
    }

    const size_t n = x.size();
    if (lp) {
        for (size_t i = 0; i < n; ++i)
            x[i] = fLp2.Process(fLp1.Process(x[i]));
    }

    // Линейная интерполяция с переносом фазы между буферами: позиция
    // выходного сэмпла не обнуляется на границе буфера, поэтому нет
    // разрывов (и дробления сигнала с периодом буфера).
    const double step = rate / 8000.0;
    out8k.clear();
    out8k.reserve((size_t)(n / step) + 2);
    while (fPos < double(n) - 1.0) {
        long i0 = (long)floor(fPos);
        double frac = fPos - double(i0);
        float s0 = (i0 < 0) ? fPrev : x[(size_t)i0];
        float s1 = x[(size_t)(i0 + 1)];
        float s = float(s0 * (1.0 - frac) + s1 * frac);
        if (s > 32767.0f) s = 32767.0f;
        if (s < -32768.0f) s = -32768.0f;
        out8k.push_back((int16_t)s);
        fPos += step;
    }
    fPos -= double(n);
    fPrev = x[n - 1];
    return true;
}

// ---------------------------------------------------------------------
// SipEngine Implementation
// ---------------------------------------------------------------------

SipEngine::SipEngine(BMessenger windowMessenger, AudioRingBuffer *ring,
                     const char *registrar, const char *aor,
                     const char *user, const char *pass)
    : fWin(windowMessenger)
    , fRing(ring)
    , fRegistrar(registrar)
    , fAor(aor)
    , fUser(user)
    , fPass(pass)
    , fRunning(false)
    , fSip(nullptr)
    , fSessSock(nullptr)
    , fSdp(nullptr)
    , fSdpMedia(nullptr)
    , fSess(nullptr)
    , fReg(nullptr)
    , fRtp(nullptr)
    , fDnsc(nullptr)
    , fSendTs(0)
{
    tmr_init(&fEarlyTmr);
    tmr_init(&fHeartbeat);
    tmr_init(&fStatsTmr);
}

SipEngine::~SipEngine()
{
    Stop();
}

bool SipEngine::Start()
{
    fRunning = true;
    return 0 == pthread_create(&fThread, nullptr, &ThreadEntry, this);
}

void SipEngine::Stop()
{
    if (!fRunning)
        return;
        
    re_thread_enter();
    re_cancel(); // Выставляем флаг отмены для libre
    re_thread_leave();
    
    snooze(10000); // Даем потоку 10 мс, чтобы выйти самостоятельно
    
    // Мгновенно выгружаем зависший поток сети силами ядра Haiku OS
    if (fSystemThread >= 0)
        kill_thread(fSystemThread);
    StopRingtone();
    
    StopPlayback();
    StopCapture();
    
    fRunning = false;
}

void SipEngine::Call(const char *destUri)
{
    re_thread_enter();

    if (fSess) {
        re_thread_leave();
        PostEvent(EV_CALL_ALREADY_ACTIVE);
        return;
    }

    fRtpLogged = false;
    fRtpUnsupportedLogged = false;
    fMute.store(false);
    ResetRtpStats();

    int err = sipsess_connect(&fSess, fSessSock, destUri, fUser.c_str(),
                          fAor.c_str(), fUser.c_str(), nullptr, 0,
                          "application/sdp", auth_handler_s, this, false,
                          nullptr, desc_handler_s, offer_handler_s,
                          answer_handler_s, progress_handler_s,
                          establish_handler_s, nullptr, nullptr,
                          close_handler_s, this, nullptr);

    re_thread_leave();

    if (err) {
        PostEvent(EV_CALL_ERROR, strerror(err));
    } else {
        PostEvent(EV_CALLING, destUri);
        StartConnectingSound();   // до первого ответа АТС (180/183) в наушниках была бы тишина
    }
}

void SipEngine::Hangup()
{
    StopRecording();
    StopRingtone();
    re_thread_enter();
    StopEarlyRtp();
    FinishStats();
    if (fSess) {
        fSess = (struct sipsess *)mem_deref(fSess);
    }
    re_thread_leave();
    StopPlayback();
    StopCapture();
    PostEvent(EV_CALL_ENDED);
}

void SipEngine::CloseAudio()
{
    StopRecording();
    StopPlayback();
    StopCapture();
}

void *SipEngine::ThreadEntry(void *arg)
{
    static_cast<SipEngine *>(arg)->ThreadMain();
    return nullptr;
}

void SipEngine::ThreadMain()
{
    fSystemThread = find_thread(nullptr); // Запоминаем истинный ID потока для kill_thread
    dbg_init(DBG_DEBUG, DBG_ALL);

    int err = libre_init();
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "re init", strerror(err));
        return;
    }

    struct sa nsv[16];
    uint32_t nsc = RE_ARRAY_SIZE(nsv);
    err = dns_srv_get(nullptr, 0, nsv, &nsc);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "DNS", strerror(err));
        goto out;
    }

    err = dnsc_alloc(&fDnsc, nullptr, nsv, nsc);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "DNS client", strerror(err));
        goto out;
    }

    err = sip_alloc(&fSip, fDnsc, 32, 32, 32,
                    "haiku-softphone v0.1", exit_handler_s, this);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "SIP", strerror(err));
        goto out;
    }

    struct sa laddr;
    err = net_default_source_addr_get(AF_INET, &laddr);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "local address", strerror(err));
        goto out;
    }
    sa_set_port(&laddr, 0);

    err = sip_transp_add(fSip, SIP_TRANSP_UDP, &laddr);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "transport", strerror(err));
        goto out;
    }

    sip_set_trace_handler(fSip, trace_handler_s);   // arg = this (его мы передали в sip_alloc)

    err = sipsess_listen(&fSessSock, fSip, 32, connect_handler_s, this);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "session listen", strerror(err));
        goto out;
    }

    err = rtp_listen(&fRtp, IPPROTO_UDP, &laddr, 10000, 30000, true,
                     rtp_handler_s, nullptr, this);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "RTP listen", strerror(err));
        goto out;
    }

    err = sdp_session_alloc(&fSdp, &laddr);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "SDP session", strerror(err));
        goto out;
    }

    err = sdp_media_add(&fSdpMedia, fSdp, "audio",
                        sa_port(rtp_local(fRtp)), "RTP/AVP");
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "SDP media", strerror(err));
        goto out;
    }

    err = sdp_format_add(nullptr, fSdpMedia, false, "0", "PCMU", 8000, 1,
                         nullptr, nullptr, nullptr, false, nullptr);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "SDP format", strerror(err));
        goto out;
    }

    {
        char la[64] = "?";
        sa_ntop(&laddr, la, sizeof(la));
        PostVerbose("Local address %s, RTP port %d, DNS servers: %u", la,
                    (int)sa_port(rtp_local(fRtp)), (unsigned)nsc);
    }

    err = sipreg_alloc(&fReg, fSip, fRegistrar.c_str(), fAor.c_str(),
                       fUser.c_str(), fAor.c_str(), 60, fUser.c_str(),
                       nullptr, 0, 0, auth_handler_s, this, false,
                       register_handler_s, this, nullptr, nullptr);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "register alloc", strerror(err));
        goto out;
    }

    err = sipreg_send(fReg);
    if (err) {
        PostEvent(EV_STARTUP_ERROR, "register send", strerror(err));
        goto out;
    }

    PostEvent(EV_REGISTERING);
    // Цикл libre на Haiku работает через select(): набор сокетов и ближайший
    // таймер он берёт ОДИН РАЗ перед ожиданием. Звонок, ответ и отбой запускают
    // таймеры/сокеты из потока окна, и без "пинка" цикл заметил бы их только при
    // срабатывании самого дальнего таймера (обновление регистрации, ~50 с).
    // Поэтому будим цикл каждые 25 мс - заметно только на задержке звонка.
    tmr_start(&fHeartbeat, 25, heartbeat_tmr_h, this);
    re_main(nullptr);

out:
    tmr_cancel(&fHeartbeat);
    mem_deref(fReg); mem_deref(fSess); mem_deref(fIncomingMsg);
    StopEarlyRtp();
    StopStats();
    mem_deref(fSdp); mem_deref(fRtp); mem_deref(fSessSock);
    mem_deref(fSip); mem_deref(fDnsc); libre_close();
}

int SipEngine::auth_handler_s(char **user, char **pass, const char *realm, void *arg)
{
    return static_cast<SipEngine *>(arg)->AuthHandler(user, pass, realm);
}

int SipEngine::AuthHandler(char **user, char **pass, const char * /*realm*/)
{
    int err = 0;
    err |= str_dup(user, fUser.c_str());
    err |= str_dup(pass, fPass.c_str());
    return err;
}

void SipEngine::register_handler_s(int err, const struct sip_msg *msg, void *arg)
{
    static_cast<SipEngine *>(arg)->RegisterHandler(err, msg);
}

void SipEngine::RegisterHandler(int err, const struct sip_msg *msg)
{
    if (err)
        PostEvent(EV_REGISTER_ERROR, strerror(err));
    else
        PostEvent(EV_REGISTER_REPLY, std::string(msg->reason.p, msg->reason.l).c_str(), nullptr, (int32)msg->scode);
}

void SipEngine::connect_handler_s(const struct sip_msg *msg, void *arg)
{
    static_cast<SipEngine *>(arg)->ConnectHandler(msg);
}

// Защищенный ConnectHandler от ретрансмиссий INVITE
void SipEngine::ConnectHandler(const struct sip_msg *msg)
{
    if (fIncomingMsg) {
        if (SameCallId(msg->callid, fIncomingMsg->callid)) {
            // Повторный сетевой пакет. Дублируем 180 Ringing и не сбрасываем вызов!
            (void)sip_treply(nullptr, fSip, msg, 180, "Ringing");
            return;
        }
        (void)sip_treply(nullptr, fSip, msg, 486, "Busy Here");
        return;
    }

    if (fSess) {
        (void)sip_treply(nullptr, fSip, msg, 486, "Busy Here");
        return;
    }

    fIncomingMsg = (struct sip_msg *)mem_ref((void *)msg);
    std::string from(msg->from.auri.p, msg->from.auri.l);

    (void)sip_treply(nullptr, fSip, msg, 180, "Ringing");
    PostIncoming(from);
    StartRingtone();
}
void SipEngine::AnswerIncoming()
{
    fMute.store(false);
    re_thread_enter();
    fRtpLogged = false;
    fRtpUnsupportedLogged = false;
    ResetRtpStats();
    if (!fIncomingMsg) {
        re_thread_leave();
        return;
    }

    StopRingtone();

    bool gotOffer = mbuf_get_left(fIncomingMsg->mb) > 0;
    int err = 0;
    if (gotOffer)
        err = sdp_decode(fSdp, fIncomingMsg->mb, true);

    struct mbuf *mb = nullptr;
    if (!err)
        err = sdp_encode(&mb, fSdp, !gotOffer);

    if (!err) {
        err = sipsess_accept(&fSess, fSessSock, fIncomingMsg, 200, "OK",
                             REL100_DISABLED, fUser.c_str(),
                             "application/sdp", mb, auth_handler_s, this,
                             false, offer_handler_s, answer_handler_s,
                             establish_handler_s, nullptr, nullptr,
                             close_handler_s, this, nullptr);
    }
    mem_deref(mb);
    fIncomingMsg = (struct sip_msg *)mem_deref(fIncomingMsg);
    re_thread_leave();

    // Успешный ответ НЕ шлёт MSG_INCOMING_CLEARED: окно после него
    // закрывает аудио (CloseAudio), логирует звонок и сбрасывает кнопки,
    // а разговор в этот момент только начинается.
    if (err) {
        PostEvent(EV_ANSWER_ERROR, strerror(err));
        PostIncomingCleared();
    }
}

void SipEngine::RejectIncoming()
{
    StopRingtone();
    re_thread_enter();
    if (fIncomingMsg) {
        (void)sip_treply(nullptr, fSip, fIncomingMsg, 486, "Busy Here");
        fIncomingMsg = (struct sip_msg *)mem_deref(fIncomingMsg);
    }
    re_thread_leave();
    PostEvent(EV_INCOMING_REJECTED);
    PostIncomingCleared();
}

int SipEngine::desc_handler_s(struct mbuf **descp, const struct sa *, const struct sa *, void *arg)
{
    return static_cast<SipEngine *>(arg)->DescHandler(descp);
}

int SipEngine::DescHandler(struct mbuf **descp)
{
    return sdp_encode(descp, fSdp, true);
}

int SipEngine::offer_handler_s(struct mbuf **mbp, const struct sip_msg *msg, void *arg)
{
    return static_cast<SipEngine *>(arg)->OfferHandler(mbp, msg);
}

int SipEngine::OfferHandler(struct mbuf **mbp, const struct sip_msg *msg)
{
    bool gotOffer = mbuf_get_left(msg->mb) > 0;
    if (gotOffer) {
        int err = sdp_decode(fSdp, msg->mb, true);
        if (err)
            return err;
    }
    return sdp_encode(mbp, fSdp, !gotOffer);
}

int SipEngine::answer_handler_s(const struct sip_msg *msg, void *arg)
{
    return static_cast<SipEngine *>(arg)->AnswerHandler(msg);
}

int SipEngine::AnswerHandler(const struct sip_msg *msg)
{
    return sdp_decode(fSdp, msg->mb, false);
}

void SipEngine::progress_handler_s(const struct sip_msg *msg, void *arg)
{
    static_cast<SipEngine *>(arg)->ProgressHandler(msg);
}

void SipEngine::ProgressHandler(const struct sip_msg *msg)
{
    const bool hasBody = msg->mb && mbuf_get_left(msg->mb) > 0;

    // АТС ответила (180/183) - сигнал "соединяюсь" больше не нужен
    if (msg->scode >= 180)
        StopRingtone();

    // Для журнала: что АТС предлагает в SDP ("m=audio порт RTP/AVP кодеки")
    std::string mline;
    if (hasBody) {
        std::string body((const char *)mbuf_buf(msg->mb), mbuf_get_left(msg->mb));
        size_t pos = body.find("m=audio");
        if (pos != std::string::npos) {
            size_t end = body.find_first_of("\r\n", pos);
            mline = body.substr(pos, end == std::string::npos ? end : end - pos);
        }
    }
    PostEvent(EV_PROGRESS, std::string(msg->reason.p, msg->reason.l).c_str(),
              mline.empty() ? nullptr : mline.c_str(), (int32)msg->scode,
              hasBody ? (int32)mbuf_get_left(msg->mb) : 0);

    // Гудки до ответа абонента:
    //  - 183 Session Progress (или 180 с SDP): "раннее медиа" - АТС сама шлёт
    //    RTP с гудками/музыкой/голосовым меню, нужно только проигрывать его;
    //  - 180 Ringing без SDP: АТС ничего не шлёт, гудки играет сам телефон.
    if ((msg->scode == 183 || msg->scode == 180) && hasBody) {
        // Узнаём адрес RTP АТС из SDP и сразу шлём ей тишину: за NAT АТС иначе
        // не знает нашего внешнего адреса и ранние гудки уходят "в никуда".
        (void)sdp_decode(fSdp, msg->mb, false);
        StartEarlyRtp();
        StopRingtone();
        StartPlayback();
    } else if ((msg->scode == 183 || msg->scode == 180) && !fPlayer) {
        StartRingtone();   // АТС медиа не шлёт (нет SDP) - гудки играем сами
    }
}

void SipEngine::establish_handler_s(const struct sip_msg *, void *arg)
{
    static_cast<SipEngine *>(arg)->EstablishHandler();
}

// ---------------------------------------------------------------------
// Режим "Подробно": технические строки журнала
// ---------------------------------------------------------------------

void SipEngine::PostVerbose(const char *fmt, ...)
{
    if (!fVerbose.load())
        return;
    char buf[640];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    PostEvent(EV_VERBOSE_LINE, buf);
}

void SipEngine::trace_handler_s(bool tx, enum sip_transp tp, const struct sa *src,
                                const struct sa *dst, const uint8_t *pkt,
                                size_t len, void *arg)
{
    static_cast<SipEngine *>(arg)->TraceHandler(tx, tp, src, dst, pkt, len);
}

// Одна строка на SIP-сообщение: направление, первая строка, транспорт и адреса,
// размер, и заголовки Reason/Warning, если есть. Заголовки авторизации в журнал
// не попадают совсем.
void SipEngine::TraceHandler(bool tx, enum sip_transp tp, const struct sa *src,
                             const struct sa *dst, const uint8_t *pkt, size_t len)
{
    if (!fVerbose.load() || !pkt || len < 8)
        return;

    std::string msg((const char *)pkt, len);
    size_t eol = msg.find_first_of("\r\n");
    std::string first = msg.substr(0, eol == std::string::npos ? msg.size() : eol);
    if (first.size() > 160)
        first.resize(160);

    std::string extra;
    size_t headersEnd = msg.find("\r\n\r\n");
    size_t pos = eol;
    while (pos != std::string::npos && (headersEnd == std::string::npos || pos < headersEnd)) {
        while (pos < msg.size() && (msg[pos] == '\r' || msg[pos] == '\n'))
            ++pos;
        size_t e = msg.find_first_of("\r\n", pos);
        std::string line = msg.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        if (line.size() > 5 && (strncasecmp(line.c_str(), "Reason:", 7) == 0
                                || strncasecmp(line.c_str(), "Warning:", 8) == 0)) {
            if (line.size() > 120)
                line.resize(120);
            extra += "  [" + line + "]";
        }
        pos = e;
    }

    char a[64] = "?", b[64] = "?";
    int pa = 0, pb = 0;
    if (src) { sa_ntop(src, a, sizeof(a)); pa = (int)sa_port(src); }
    if (dst) { sa_ntop(dst, b, sizeof(b)); pb = (int)sa_port(dst); }
    PostVerbose("SIP %s %s  (%s %s:%d %s %s:%d, %u B)%s", tx ? "->" : "<-",
                first.c_str(), sip_transp_name(tp), a, pa, tx ? "->" : "<-", b, pb,
                (unsigned)len, extra.c_str());
}

void SipEngine::ResetRtpStats()
{
    fRxPackets = fRxBytes = 0;
    fRxLost = fTxPackets = 0;
    fSeqInit = fTransitInit = false;
    fStatsFinished = false;
    fLastSeq = 0;
    fJitter = 0;
    fPrevTransit = 0;
}

void SipEngine::PostRtpStats(const char *label)
{
    PostVerbose("RTP %s: rx %llu pkt (%llu B), lost %u, jitter %.1f ms; tx %u pkt",
                label, (unsigned long long)fRxPackets, (unsigned long long)fRxBytes,
                (unsigned)fRxLost, fJitter / 8.0, (unsigned)fTxPackets);
}

void SipEngine::stats_tmr_h(void *arg)
{
    static_cast<SipEngine *>(arg)->StatsTick();
}

void SipEngine::StatsTick()
{
    if (!fStatsActive)
        return;
    if (fVerbose.load())
        PostRtpStats("stats");
    tmr_start(&fStatsTmr, 5000, stats_tmr_h, this);
}

// Вызывается, когда звонок принят: описание медиа и раз в 5 с статистика RTP
void SipEngine::StartStats()
{
    if (fVerbose.load()) {
        const struct sa *dst = fSdpMedia ? sdp_media_raddr(fSdpMedia) : nullptr;
        char a[64] = "?";
        if (dst)
            sa_ntop(dst, a, sizeof(a));
        PostVerbose("Media: PCMU/8000 mono, local RTP port %d, remote %s:%d",
                    fRtp ? (int)sa_port(rtp_local(fRtp)) : 0, a,
                    dst ? (int)sa_port(dst) : 0);
    }
    fStatsActive = true;
    tmr_start(&fStatsTmr, 5000, stats_tmr_h, this);
}

void SipEngine::StopStats()
{
    fStatsActive = false;
    tmr_cancel(&fStatsTmr);
}

// Конец звонка: останавливаем таймер и один раз пишем итог
void SipEngine::FinishStats()
{
    StopStats();
    if (!fStatsFinished && (fRxPackets || fTxPackets)) {
        fStatsFinished = true;
        if (fVerbose.load())
            PostRtpStats("total");
    }
}

void SipEngine::heartbeat_tmr_h(void *arg)
{
    SipEngine *self = static_cast<SipEngine *>(arg);
    tmr_start(&self->fHeartbeat, 25, heartbeat_tmr_h, self);
}

void SipEngine::early_rtp_tmr_h(void *arg)
{
    static_cast<SipEngine *>(arg)->EarlyRtpTick();
}

void SipEngine::EarlyRtpTick()
{
    if (!fEarlyActive)
        return;

    const struct sa *dst = fSdpMedia ? sdp_media_raddr(fSdpMedia) : nullptr;
    if (fSess && fRtp && dst && sa_isset(dst, SA_ALL)) {
        const size_t kFrame = 160;
        struct mbuf *mb = mbuf_alloc(RTP_HEADER_SIZE + kFrame);
        if (mb) {
            mb->pos = RTP_HEADER_SIZE;
            for (size_t i = 0; i < kFrame; ++i)
                mbuf_write_u8(mb, 0xff);          // µ-law тишина
            mb->pos = RTP_HEADER_SIZE;
            (void)rtp_send(fRtp, dst, false, false, 0, fSendTs,
                           tmr_jiffies_rt_usec(), mb);
            mem_deref(mb);
        }
        fSendTs += (uint32_t)kFrame;
        ++fTxPackets;
    }
    tmr_start(&fEarlyTmr, 20, early_rtp_tmr_h, this);
}

void SipEngine::StartEarlyRtp()
{
    if (fEarlyActive)
        return;
    fEarlyActive = true;
    tmr_start(&fEarlyTmr, 20, early_rtp_tmr_h, this);
}

void SipEngine::StopEarlyRtp()
{
    fEarlyActive = false;
    tmr_cancel(&fEarlyTmr);
}

void SipEngine::EstablishHandler()
{
    StopEarlyRtp();    // дальше RTP шлёт захват с микрофона
    StartStats();
    StopRingtone();    // локальные гудки (если играли) - ответили
    PostEvent(EV_CALL_ESTABLISHED);
    StartPlayback();
    StartCapture();
}

void SipEngine::close_handler_s(int err, const struct sip_msg *msg, void *arg)
{
    static_cast<SipEngine *>(arg)->CloseHandler(err, msg);
}

void SipEngine::CloseHandler(int err, const struct sip_msg *msg)
{
    if (err)
        PostEvent(EV_SESSION_CLOSED_ERR, strerror(err));
    else if (msg)
        PostEvent(EV_SESSION_CLOSED_CODE, std::string(msg->reason.p, msg->reason.l).c_str(), nullptr, (int32)msg->scode);
    else
        PostEvent(EV_SESSION_CLOSED);
    fSess = nullptr;
    StopRecording();
    StopEarlyRtp();
    FinishStats();
    StopRingtone();
    PostIncomingCleared();
}

void SipEngine::rtp_handler_s(const struct sa *src, const struct rtp_header *hdr, struct mbuf *mb, void *arg)
{
    static_cast<SipEngine *>(arg)->RtpHandler(src, hdr, mb);
}

void SipEngine::RtpHandler(const struct sa *src, const struct rtp_header *hdr, struct mbuf *mb)
{
    size_t n = mbuf_get_left(mb);

    // Первый пакет звонка записываем в журнал: откуда, какой кодек, сколько байт
    if (!fRtpLogged && src) {
        fRtpLogged = true;
        char addr[64] = "?";
        sa_ntop(src, addr, sizeof(addr));
        std::string from = std::string(addr) + ":" + std::to_string((int)sa_port(src));
        PostEvent(EV_RTP_FIRST, from.c_str(), nullptr, (int32)hdr->pt, (int32)n);
    }

    // Статистика приёма: пакеты, потери по номерам, джиттер (RFC 3550)
    ++fRxPackets;
    fRxBytes += n;
    {
        if (!fSeqInit) {
            fSeqInit = true;
            fLastSeq = hdr->seq;
        } else {
            uint16_t diff = (uint16_t)(hdr->seq - fLastSeq);
            if (diff != 0 && diff < 0x8000) {
                if (diff > 1)
                    fRxLost += diff - 1;
                fLastSeq = hdr->seq;
            }
        }
        int64_t arrive = (int64_t)(tmr_jiffies_rt_usec() / 125);   // 1/8 мс = 1 тик RTP при 8 кГц
        int64_t transit = arrive - (int64_t)hdr->ts;
        if (fTransitInit) {
            double d = (double)(transit - fPrevTransit);
            if (d < 0) d = -d;
            fJitter += (d - fJitter) / 16.0;
        }
        fPrevTransit = transit;
        fTransitInit = true;
    }

    // Умеем проигрывать PCMU (0) и PCMA (8); G.722/Opus и прочее - нет
    const bool ulaw = (hdr->pt == 0);
    const bool alaw = (hdr->pt == 8);
    if (!ulaw && !alaw) {
        if (!fRtpUnsupportedLogged) {
            fRtpUnsupportedLogged = true;
            PostEvent(EV_RTP_UNSUPPORTED, nullptr, nullptr, (int32)hdr->pt);
        }
        return;
    }
    if (!fRing || !n)
        return;
    const uint8_t *payload = mbuf_buf(mb);
    std::vector<int16_t> pcm(n);
    for (size_t i = 0; i < n; ++i)
        pcm[i] = ulaw ? ulaw2linear(payload[i]) : alaw2linear(payload[i]);

    {   // запись: голос собеседника (до плагинов наушников)
        BAutolock rl(fRecLock);
        if (fRec)
            fRec->AddRx(pcm.data(), pcm.size());
    }

    // Уровень берём с того, что реально ушло в наушники (после плагинов)
    PostOutputLevel(fOutPeak.exchange(0.0f));

    fRing->Write(pcm.data(), pcm.size());
}

void SipEngine::exit_handler_s(void *arg)
{
    (void)arg;
    re_cancel();
}

void SipEngine::PostEvent(int32 code, const char *s1, const char *s2,
                          int32 n1, int32 n2)
{
    BMessage msg(MSG_EVENT);
    msg.AddInt32("code", code);
    if (s1)
        msg.AddString("s1", s1);
    if (s2)
        msg.AddString("s2", s2);
    if (n1)
        msg.AddInt32("n1", n1);
    if (n2)
        msg.AddInt32("n2", n2);
    fWin.SendMessage(&msg);
}

void SipEngine::PostLevel(float level)
{
    bigtime_t now = system_time();
    if (now - fLastLevelPost < 50000)
        return;
    fLastLevelPost = now;

    BMessage msg(MSG_LEVEL);
    msg.AddFloat("level", level);
    fWin.SendMessage(&msg);
}

void SipEngine::PostOutputLevel(float level)
{
    bigtime_t now = system_time();
    // Троттлинг 50 мс, чтобы анимация правого столбика работала плавно и без задержек интерфейса
    if (now - fLastOutputLevelPost < 50000)
        return;
    fLastOutputLevelPost = now;

    BMessage msg(MSG_OUTPUT_LEVEL); // Имя константы 'olev', которую мы добавили в gui.h
    msg.AddFloat("level", level);
    fWin.SendMessage(&msg);
}

void SipEngine::PostIncoming(const std::string &from)
{
    BMessage msg(MSG_INCOMING);
    msg.AddString("from", from.c_str());
    fWin.SendMessage(&msg);
}

void SipEngine::PostIncomingCleared()
{
    BMessage msg(MSG_INCOMING_CLEARED);
    fWin.SendMessage(&msg);
}

void SipEngine::StartPlayback()
{
    if (fPlayer)
        return;

    // Цепочка наушников: H*_имя.so. Нужен хоть один стерео-плагин - открываем
    // стереовыход, иначе остаёмся на моно, как раньше.
    fPlaybackChain.clear();
    fPlaybackProblems = 0;
    {
        std::vector<std::string> plog =
            fOutPlugins.Load(PluginsDirPath(), 8000, PLUGIN_PLAYBACK);
        for (const std::string &line : plog) {
            fprintf(stderr, "плагин (наушники): %s\n", line.c_str());
            if (line.rfind("загружен", 0) != 0)
                ++fPlaybackProblems;
        }
        if (fOutPlugins.Count())
            fPlaybackChain = fOutPlugins.Describe();
    }
    fPlayChannels = fOutPlugins.HasStereo() ? 2 : 1;
    fPlayL.assign(4096, 0);
    fPlayR.assign(4096, 0);
    fOutPeak.store(0.0f);
    fResPhase = 0.0;
    fResTailCount = 0;

    const AudioSettings audio = LoadAudioSettings();
    fOutGain.store(AudioGainFactor(audio.outputGain));

    media_raw_audio_format fmt = media_raw_audio_format::wildcard;
    fmt.frame_rate    = 8000;
    fmt.channel_count = fPlayChannels;
    fmt.format        = media_raw_audio_format::B_AUDIO_SHORT;
    fmt.byte_order    = B_MEDIA_HOST_ENDIAN;
    fmt.buffer_size   = 160 * sizeof(int16_t) * fPlayChannels; // 20 мс

    fPlayer = NewPlayer(fmt, "softphone", PlayProc_s, audio.outputDevice,
                        &fPlayNode, &fPlayNodeHeld);
    if (fPlayer->InitCheck() != B_OK) {
        PostEvent(EV_AUDIO_OUT_ERROR, strerror(fPlayer->InitCheck()));
        delete fPlayer;
        fPlayer = nullptr;
        ReleaseNode(&fPlayNode, &fPlayNodeHeld);
        fOutPlugins.Unload();
        return;
    }
    fPlayer->Start();
    fPlayer->SetHasData(true);
}

void SipEngine::StopPlayback()
{
    if (!fPlayer)
        return;
    fPlayer->Stop();
    delete fPlayer; // поток колбэка остановлен - плагины можно выгружать
    fPlayer = nullptr;
    ReleaseNode(&fPlayNode, &fPlayNodeHeld);
    fOutPlugins.Unload();
}

void SipEngine::ReleaseNode(media_node *node, bool *held)
{
    if (!*held)
        return;
    if (BMediaRoster *roster = BMediaRoster::Roster())
        roster->ReleaseNode(*node);
    *held = false;
}

BSoundPlayer *SipEngine::NewPlayer(const media_raw_audio_format &fmt, const char *name,
                                   PlayFunc proc,
                                   const std::string &device, media_node *node,
                                   bool *held)
{
    *held = false;
    if (!device.empty()) {
        if (OpenAudioOutputNode(device, node) == B_OK) {
            *held = true;
            media_multi_audio_format any = media_multi_audio_format::wildcard;
            BSoundPlayer *p = new BSoundPlayer(*node, &any, name, nullptr, proc,
                                               nullptr, this);
            if (p->InitCheck() == B_OK)
                return p;
            fprintf(stderr, "устройство вывода '%s': %s, берём системное\n",
                    device.c_str(), strerror(p->InitCheck()));
            delete p;
            ReleaseNode(node, held);
        } else {
            fprintf(stderr, "устройство вывода '%s' не найдено, берём системное\n",
                    device.c_str());
        }
    }
    return new BSoundPlayer(&fmt, name, proc, nullptr, this);
}

void SipEngine::PlayProc_s(void *cookie, void *buffer, size_t size,
                           const media_raw_audio_format &format)
{
    static_cast<SipEngine *>(cookie)->FillPlayback(buffer, size, format);
}

// Колбэк BSoundPlayer: берёт моно из кольцевого буфера, прогоняет через
// плагины наушников и отдаёт в моно или стерео.
void SipEngine::FillPlayback(void *buffer, size_t size,
                             const media_raw_audio_format &format)
{
    // Системный выход через микшер: 8 кГц, 16 бит - как заказывали. Выбранная
    // карта может дать любой формат - тогда преобразуем.
    if (format.format != media_raw_audio_format::B_AUDIO_SHORT
        || (format.frame_rate > 0 && format.frame_rate != 8000)) {
        FillPlaybackConverted(buffer, size, format);
        return;
    }

    int16_t *out = static_cast<int16_t *>(buffer);
    const size_t channels = format.channel_count ? format.channel_count : 1;
    size_t frames = size / (sizeof(int16_t) * channels);
    if (frames > fPlayL.size())
        frames = fPlayL.size(); // не должно случаться: буфер 160 кадров
    int16_t *l = fPlayL.data();
    int16_t *r = fPlayR.data();

    size_t got = fRing ? fRing->Read(l, frames) : 0;
    if (got < frames)
        memset(l + got, 0, (frames - got) * sizeof(int16_t));

    if (channels >= 2) {
        memcpy(r, l, frames * sizeof(int16_t));
        fOutPlugins.ProcessStereo(l, r, frames);
    } else {
        fOutPlugins.Process(l, frames);
    }

    const float gain = fOutGain.load(std::memory_order_relaxed);
    if (gain != 1.0f) {
        for (size_t i = 0; i < frames; ++i) {
            l[i] = ClipToInt16(l[i] * gain);
            if (channels >= 2)
                r[i] = ClipToInt16(r[i] * gain);
        }
    }

    int peak = 0;
    for (size_t i = 0; i < frames; ++i) {
        int a = l[i] < 0 ? -(int)l[i] : l[i];
        if (a > peak) peak = a;
        if (channels >= 2) {
            int b = r[i] < 0 ? -(int)r[i] : r[i];
            if (b > peak) peak = b;
            out[i * channels] = l[i];
            out[i * channels + 1] = r[i];
            for (size_t c = 2; c < channels; ++c)
                out[i * channels + c] = 0;
        } else {
            out[i] = l[i];
        }
    }
    float p = peak / 32768.0f;
    if (p > 1.0f) p = 1.0f;
    if (p > fOutPeak.load(std::memory_order_relaxed))
        fOutPeak.store(p, std::memory_order_relaxed);

    // Если system дал буфер больше, чем наш лимит - остаток тишиной
    size_t doneBytes = frames * channels * sizeof(int16_t);
    if (doneBytes < size)
        memset(static_cast<char *>(buffer) + doneBytes, 0, size - doneBytes);
}

// Выбранная карта: другая частота (например 48 кГц), число каналов и тип
// сэмпла. Берём из кольца столько 8-кГц отсчётов, сколько нужно, прогоняем
// через плагины и громкость и растягиваем линейной интерполяцией; фаза
// интерполяции переносится между буферами.
void SipEngine::FillPlaybackConverted(void *buffer, size_t size,
                                      const media_raw_audio_format &format)
{
    const size_t bytes = AudioSampleBytes(format.format);
    const size_t channels = format.channel_count ? format.channel_count : 1;
    if (bytes == 0) {
        memset(buffer, 0, size);
        return;
    }
    double rate = format.frame_rate > 0 ? format.frame_rate : 8000.0;
    if (rate < 8000.0)
        rate = 8000.0;
    const double step = 8000.0 / rate;                 // отсчётов 8 кГц на кадр карты

    size_t frames = size / (bytes * channels);
    // Нужны отсчёты x[0..M-1], M = floor(phase + (frames-1)*step) + 2: выход k
    // лежит между x[i] и x[i+1], i = floor(phase + k*step). В начале буфера
    // уже есть "хвост" прошлого (1-2 отсчёта), остальное берём из кольца.
    const size_t kMaxIn = fPlayL.size() - 6;
    while (frames > 0 && (size_t)floor(fResPhase + (frames - 1) * step) + 2 > kMaxIn)
        --frames;
    if (frames == 0) {
        memset(buffer, 0, size);
        return;
    }
    const size_t M = (size_t)floor(fResPhase + (frames - 1) * step) + 2;
    const size_t t = (size_t)fResTailCount;
    const size_t nNew = M > t ? M - t : 0;

    int16_t *l = fPlayL.data() + t;
    int16_t *r = fPlayR.data() + t;
    const bool stereo = channels >= 2;
    if (nNew > 0) {
        size_t got = fRing ? fRing->Read(l, nNew) : 0;
        if (got < nNew)
            memset(l + got, 0, (nNew - got) * sizeof(int16_t));
        if (stereo) {
            memcpy(r, l, nNew * sizeof(int16_t));
            fOutPlugins.ProcessStereo(l, r, nNew);
        } else {
            fOutPlugins.Process(l, nNew);
        }

        const float gain = fOutGain.load(std::memory_order_relaxed);
        int peak = 0;
        for (size_t i = 0; i < nNew; ++i) {
            l[i] = ClipToInt16(l[i] * gain);
            peak = std::max(peak, l[i] < 0 ? -(int)l[i] : (int)l[i]);
            if (stereo) {
                r[i] = ClipToInt16(r[i] * gain);
                peak = std::max(peak, r[i] < 0 ? -(int)r[i] : (int)r[i]);
            }
        }
        float pk = peak / 32768.0f;
        if (pk > 1.0f) pk = 1.0f;
        if (pk > fOutPeak.load(std::memory_order_relaxed))
            fOutPeak.store(pk, std::memory_order_relaxed);
    }
    for (size_t i = 0; i < t; ++i) {       // хвост прошлого буфера - в начало
        fPlayL[i] = fResTailL[i];
        fPlayR[i] = fResTailR[i];
    }
    const int16_t *xl = fPlayL.data();
    const int16_t *xr = fPlayR.data();

    uint8_t *out = static_cast<uint8_t *>(buffer);
    double pos = fResPhase;
    for (size_t k = 0; k < frames; ++k, pos += step) {
        const size_t i = (size_t)floor(pos);
        const float frac = (float)(pos - (double)i);
        const float vl = (xl[i] * (1.0f - frac) + xl[i + 1] * frac) / 32768.0f;
        const float vr = stereo
            ? (xr[i] * (1.0f - frac) + xr[i + 1] * frac) / 32768.0f : vl;
        uint8_t *frame = out + k * channels * bytes;
        for (size_t c = 0; c < channels; ++c)
            AudioWriteSample(frame + c * bytes, format.format,
                             c == 0 ? vl : (c == 1 ? vr : 0.0f));
    }

    // дальше начнём с x[shift]; всё, что правее (1-2 отсчёта), запоминаем
    const size_t shift = (size_t)floor(pos);
    fResPhase = pos - (double)shift;
    size_t left = M > shift ? M - shift : 0;
    if (left > 2)
        left = 2;
    for (size_t i = 0; i < left; ++i) {
        fResTailL[i] = xl[shift + i];
        fResTailR[i] = xr[shift + i];
    }
    fResTailCount = (int)left;

    const size_t doneBytes = frames * channels * bytes;
    if (doneBytes < size)
        memset(out + doneBytes, 0, size - doneBytes);
}

// Рингтон: 440+480 Гц, "дзынь-дзынь" 0.4 с + пауза 0.2 с + 0.4 с, затем
// тишина до конца 4-секундного такта. Генерируется прямо в колбэке.
void SipEngine::RingBufferProc(void *cookie, void *buffer, size_t size,
                               const media_raw_audio_format &format)
{
    SipEngine *self = static_cast<SipEngine *>(cookie);
    const size_t bytes = AudioSampleBytes(format.format);
    const size_t channels = format.channel_count ? format.channel_count : 1;
    if (bytes == 0) {
        memset(buffer, 0, size);
        return;
    }
    const size_t frames = size / (bytes * channels);
    const double rate = format.frame_rate > 0 ? format.frame_rate : 8000.0;
    const double kTp = 6.283185307179586;
    const float gain = self->fOutGain.load(std::memory_order_relaxed);
    uint8_t *out = static_cast<uint8_t *>(buffer);

    // Время считаем в секундах, поэтому тон не зависит от частоты карты.
    for (size_t i = 0; i < frames; ++i) {
        const double t = double(self->fRingPos++) / rate;
        float v = 0.0f;

        if (self->fRingKind == 1) {
            // "Соединяюсь": тихое "пи-пип" (740 и 880 Гц по 90 мс) раз в 2 секунды
            const double cyc = fmod(t, 2.0);
            double f = 0, q = 0;
            if (cyc < 0.09)                      { f = 740.0; q = cyc; }
            else if (cyc >= 0.2 && cyc < 0.29)   { f = 880.0; q = cyc - 0.2; }
            if (f > 0) {
                double env = 1.0;
                if (q < 0.005) env = q / 0.005;
                else if (q > 0.09 - 0.005) env = (0.09 - q) / 0.005;
                v = (float)(sin(kTp * f * cyc) * env * 0.18);
            }
        } else {
            // 440+480 Гц, "дзынь-дзынь" 0.4 с + пауза 0.2 с + 0.4 с, затем
            // тишина до конца 4-секундного такта
            const double cyc = fmod(t, 4.0);
            const bool on = (cyc < 0.4) || (cyc >= 0.6 && cyc < 1.0);
            if (on) {
                const double q = (cyc < 0.4) ? cyc : cyc - 0.6;   // позиция внутри звонка
                double env = 1.0;                                    // плавные края ~5 мс
                if (q < 0.005) env = q / 0.005;
                else if (q > 0.4 - 0.005) env = (0.4 - q) / 0.005;
                v = (float)(0.5 * (sin(kTp * 440.0 * cyc) + sin(kTp * 480.0 * cyc))
                            * env * 0.4);
            }
        }
        v *= gain;
        for (size_t ch = 0; ch < channels; ++ch)
            AudioWriteSample(out + (i * channels + ch) * bytes, format.format, v);
    }
    const size_t done = frames * channels * bytes;
    if (done < size)
        memset(out + done, 0, size - done);
}

void SipEngine::StartRingtone(int kind)
{
    BAutolock lock(fRingLock);
    if (fRingPlayer)
        return;
    fRingKind = kind;

    media_raw_audio_format fmt = media_raw_audio_format::wildcard;
    fmt.frame_rate    = 8000;
    fmt.channel_count = 1;
    fmt.format        = media_raw_audio_format::B_AUDIO_SHORT;
    fmt.byte_order    = B_MEDIA_HOST_ENDIAN;
    fmt.buffer_size   = 320;

    fRingPos = 0;
    const AudioSettings audio = LoadAudioSettings();
    fOutGain.store(AudioGainFactor(audio.outputGain));
    BSoundPlayer *p = NewPlayer(fmt, "softphone ring", RingBufferProc,
                                audio.outputDevice, &fRingNode, &fRingNodeHeld);
    if (p->InitCheck() != B_OK) {
        PostEvent(EV_RING_OUT_ERROR, strerror(p->InitCheck()));
        delete p;
        ReleaseNode(&fRingNode, &fRingNodeHeld);
        return;
    }
    p->Start();
    p->SetHasData(true);
    fRingPlayer = p;
}

void SipEngine::StopRingtone()
{
    BAutolock lock(fRingLock);
    if (fConnFile) {
        fConnFile->StopPlaying();
        delete fConnFile;
        fConnFile = nullptr;
    }
    if (!fRingPlayer)
        return;
    fRingPlayer->Stop();
    delete fRingPlayer;
    fRingPlayer = nullptr;
    ReleaseNode(&fRingNode, &fRingNodeHeld);
}

// Звук на время соединения. Если в
//   ~/config/settings/Haiku-Softphone/sounds/
// лежит connecting.wav (или .mp3/.ogg/.flac/.aiff) - играет он (по кругу, паузы
// между повторами делайте в самом файле). Иначе - тихий сигнал "пи-пип".
void SipEngine::StartConnectingSound()
{
    BAutolock lock(fRingLock);
    if (fConnFile || fRingPlayer)
        return;

    static const char *kExt[] = { "wav", "mp3", "ogg", "flac", "aiff" };
    // сначала свой файл пользователя, затем звук из папки программы (пакет)
    std::vector<std::string> dirs;
    dirs.push_back(BPath(SettingsDirPath().c_str(), "sounds").Path());
    std::string appDir = AppDirPath();
    if (!appDir.empty())
        dirs.push_back(BPath(appDir.c_str(), "sounds").Path());
    for (size_t d = 0; d < dirs.size(); ++d) {
        for (size_t i = 0; i < sizeof(kExt) / sizeof(kExt[0]); ++i) {
            std::string name = std::string("connecting.") + kExt[i];
            BPath file(dirs[d].c_str(), name.c_str());
            BEntry entry(file.Path());
            entry_ref ref;
            if (entry.InitCheck() != B_OK || !entry.Exists() || entry.GetRef(&ref) != B_OK)
                continue;
            BFileGameSound *g = new BFileGameSound(&ref, true);
            if (g->InitCheck() == B_OK && g->StartPlaying() == B_OK) {
                fConnFile = g;
                return;
            }
            delete g;
        }
    }
    StartRingtone(1);
}

void SipEngine::StartCapture()
{
    if (fCaptureConnected)
        return;

    BMediaRoster *roster = BMediaRoster::Roster();
    if (!roster) {
        PostEvent(EV_ROSTER_UNAVAILABLE);
        return;
    }

    const AudioSettings as = LoadAudioSettings();
    fInGain.store(AudioGainFactor(as.inputGain));

    status_t err = OpenAudioInputNode(as.inputDevice, &fCaptureInputNode);
    if (err != B_OK) {
        if (!as.inputDevice.empty())
            fprintf(stderr, "устройство ввода '%s' не найдено, берём системное\n",
                    as.inputDevice.c_str());
        err = roster->GetAudioInput(&fCaptureInputNode);
    }
    if (err != B_OK) {
        PostEvent(EV_NO_AUDIO_INPUT, strerror(err));
        return;
    }

    fRecorder = new BMediaRecorder("Softphone mic", B_MEDIA_RAW_AUDIO);
    if (fRecorder->InitCheck() != B_OK) {
        PostEvent(EV_RECORDER_CREATE_FAILED);
        delete fRecorder;
        fRecorder = nullptr;
        roster->ReleaseNode(fCaptureInputNode);
        return;
    }

    media_format acceptFormat;
    memset(&acceptFormat, 0, sizeof(acceptFormat));
    acceptFormat.type = B_MEDIA_RAW_AUDIO;
    acceptFormat.u.raw_audio = media_raw_audio_format::wildcard;
    fRecorder->SetAcceptedFormat(acceptFormat);
    fRecorder->SetHooks(&SipEngine::RecordHook_s, nullptr, this);

    media_output output;
    int32 count = 0;
    err = roster->GetFreeOutputsFor(fCaptureInputNode, &output, 1, &count, B_MEDIA_RAW_AUDIO);
    if (err != B_OK || count < 1) {
        PostEvent(EV_NO_FREE_OUTPUTS, strerror(err));
        goto fail;
    }

    fRecordFormat.type = B_MEDIA_RAW_AUDIO;
    fRecordFormat.u.raw_audio = output.format.u.raw_audio;

    err = fRecorder->Connect(fCaptureInputNode, &output, &fRecordFormat);
    if (err != B_OK) {
        PostEvent(EV_MIC_CONNECT_FAILED, strerror(err));
        fRecorder->SetHooks(nullptr, nullptr, nullptr);
        goto fail;
    }

    {
        fDsp.Reset();
        fDsp.SetAntiAlias(as.antialias);

        std::vector<std::string> plog =
            fPlugins.Load(PluginsDirPath(), 8000);
        size_t problems = 0;
        for (const std::string &line : plog) {
            fprintf(stderr, "плагин: %s\n", line.c_str());
            if (line.rfind("загружен", 0) != 0) // строки об успехе начинаются так
                ++problems;
        }
        fCaptureChain = fPlugins.Count() ? fPlugins.Describe() : std::string();
        fCaptureAaOff = !as.antialias;
        fCaptureProblems = (int)problems;
    }
    fRecorder->Start();
    fCaptureConnected = true;
    {
        BAutolock lock(fSendLock);
        fSendAccum.clear();
    }
    PostEvent(EV_CAPTURE_STARTED, fCaptureChain.c_str(), fPlaybackChain.c_str(),
              fCaptureAaOff ? 1 : 0, fCaptureProblems + fPlaybackProblems);
    return;

fail:
    delete fRecorder;
    fRecorder = nullptr;
    roster->ReleaseNode(fCaptureInputNode);
}

void SipEngine::StopCapture()
{
    if (!fCaptureConnected)
        return;

    if (fRecorder) {
        fRecorder->Stop(true);
        fRecorder->Disconnect();
        fRecorder->SetHooks(nullptr, nullptr, nullptr);
        delete fRecorder;
        fRecorder = nullptr;
    }
    {
        BAutolock lock(fSendLock); // поток захвата уже остановлен
        fPlugins.Unload();
    }

    BMediaRoster *roster = BMediaRoster::Roster();
    if (roster)
        roster->ReleaseNode(fCaptureInputNode); // Честно отпускаем системный микрофон

    fCaptureConnected = false;
    PostLevel(0.0f);

    // Вчерашний идеальный фикс: микропауза 50 мс, чтобы освободить аудио-вход для всей системы
    snooze(50000); 
}

void SipEngine::RecordHook_s(void *cookie, bigtime_t, void *data, size_t size, const media_format &format)
{
    static_cast<SipEngine *>(cookie)->OnCapturedBuffer(data, size, format);
}

void SipEngine::OnCapturedBuffer(void *data, size_t size, const media_format &format)
{
    const float gain = fInGain.load(std::memory_order_relaxed);
    PostLevel(std::min(1.0f, ComputePeakLevel(data, size, format.u.raw_audio) * gain));

    std::vector<int16_t> pcm8k;
    if (!fDsp.Resample(data, size, format.u.raw_audio, pcm8k))
        return;
    if (gain != 1.0f) {
        for (int16_t &s : pcm8k)
            s = ClipToInt16(s * gain);
    }

    static const size_t kFrameSamples = 160;

    std::vector<int16_t> toSend;
    BAutolock lock(fSendLock);
    fSendAccum.insert(fSendAccum.end(), pcm8k.begin(), pcm8k.end());
    while (fSendAccum.size() >= kFrameSamples) {
        toSend.assign(fSendAccum.begin(), fSendAccum.begin() + kFrameSamples);
        fSendAccum.erase(fSendAccum.begin(), fSendAccum.begin() + kFrameSamples);
        fPlugins.Process(toSend.data(), kFrameSamples);
        if (fMute.load())
            std::fill(toSend.begin(), toSend.end(), (int16_t)0);   // собеседнику - тишина
        {   // запись: то, что уходит собеседнику (после плагинов и Mute)
            BAutolock rl(fRecLock);
            if (fRec)
                fRec->AddMic(toSend.data(), kFrameSamples);
        }

        re_thread_enter();
        if (fSess && fRtp) {
            struct mbuf *mb = mbuf_alloc(RTP_HEADER_SIZE + kFrameSamples);
            if (mb) {
                mb->pos = RTP_HEADER_SIZE;
                for (size_t i = 0; i < kFrameSamples; ++i)
                    mbuf_write_u8(mb, linear2ulaw(toSend[i]));
                mb->pos = RTP_HEADER_SIZE;

                const struct sa *dst = sdp_media_raddr(fSdpMedia);
                if (dst) {
                    (void)rtp_send(fRtp, dst, false, false, 0, fSendTs, tmr_jiffies_rt_usec(), mb);
                }
                mem_deref(mb);
            }
            fSendTs += (uint32_t)kFrameSamples;
            ++fTxPackets;
        }
        re_thread_leave();
    }
}

// ---- Запись разговора ----

static std::string SafeNumber(const char *number)
{
    std::string s;
    for (const char *p = number ? number : ""; *p; ++p) {
        unsigned char ch = (unsigned char)*p;
        if (isalnum(ch) || ch == '+' || ch == '-' || ch == '.' || ch == '_')
            s += (char)ch;
        else if (ch == '@')
            break;                  // адрес сервера в имя не нужен
        else
            s += '_';
    }
    if (s.empty())
        s = "unknown";
    return s;
}

void SipEngine::StartRecording(const char *direction, const char *number)
{
    BAutolock lock(fRecLock);
    if (fRec)
        return;
    if (!fSess) {
        PostEvent(EV_RECORD_ERROR, "no call");
        return;
    }
    time_t now = time(nullptr);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", &tmv);

    std::string path = RecordingsDirPath() + "/" + (direction ? direction : "Out")
                       + "-" + stamp + "-" + SafeNumber(number) + ".wav";
    CallRecorder *r = new CallRecorder();
    if (!r->Start(path)) {
        delete r;
        PostEvent(EV_RECORD_ERROR, path.c_str());
        return;
    }
    fRec = r;
    PostEvent(EV_RECORD_STARTED, path.c_str());
}

void SipEngine::StopRecording()
{
    CallRecorder *r;
    {
        BAutolock lock(fRecLock);
        r = fRec;
        fRec = nullptr;
    }
    if (!r)
        return;
    r->Stop();
    std::string path = r->Path();
    {   // тип файла, чтобы Tracker и проигрыватель узнавали его
        BNode node(path.c_str());
        BNodeInfo(&node).SetType("audio/x-wav");
    }
    int32 sec = (int32)(r->Seconds() + 0.5);
    delete r;
    PostEvent(EV_RECORD_STOPPED, path.c_str(), nullptr, sec);
}
