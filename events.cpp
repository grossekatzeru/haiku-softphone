/**
 * @file events.cpp  Тексты событий движка. Исходный язык строк - английский,
 * переводы берутся из системных каталогов Haiku (см. locales/).
 */
#include "events.h"

#include <Catalog.h>
#include <Message.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "Events"

namespace {

BString Fill(const char *pattern, const char *name1, const BString &v1,
             const char *name2 = nullptr, const BString *v2 = nullptr)
{
    BString s(pattern);
    s.ReplaceAll(name1, v1.String());
    if (name2 && v2)
        s.ReplaceAll(name2, v2->String());
    return s;
}

BString Str(const BMessage *m, const char *name)
{
    const char *v = nullptr;
    if (m->FindString(name, &v) != B_OK || !v)
        return BString();
    return BString(v);
}

BString Num(const BMessage *m, const char *name)
{
    int32 n = 0;
    m->FindInt32(name, &n);
    BString s;
    s << n;
    return s;
}

} // namespace

BString EventText(const BMessage *msg)
{
    int32 code = 0;
    msg->FindInt32("code", &code);

    switch (code) {
    case EV_CALL_ALREADY_ACTIVE:
        return BString(B_TRANSLATE("A call is already in progress"));
    case EV_CALL_ERROR:
        return Fill(B_TRANSLATE("Call error: %error%"), "%error%", Str(msg, "s1"));
    case EV_CALLING:
        return Fill(B_TRANSLATE("Calling <%uri%>..."), "%uri%", Str(msg, "s1"));
    case EV_CALL_ENDED:
        return BString(B_TRANSLATE("Call ended"));
    case EV_STARTUP_ERROR: {
        BString err = Str(msg, "s2");
        return Fill(B_TRANSLATE("Startup error (%stage%): %error%"), "%stage%",
                    Str(msg, "s1"), "%error%", &err);
    }
    case EV_REGISTERING:
        return BString(B_TRANSLATE("Registering..."));
    case EV_REGISTER_ERROR:
        return Fill(B_TRANSLATE("Registration error: %error%"), "%error%",
                    Str(msg, "s1"));
    case EV_REGISTER_REPLY: {
        BString reason = Str(msg, "s1");
        return Fill(B_TRANSLATE("Registration: %code% %reason%"), "%code%",
                    Num(msg, "n1"), "%reason%", &reason);
    }
    case EV_ANSWER_ERROR:
        return Fill(B_TRANSLATE("Error answering the call: %error%"), "%error%",
                    Str(msg, "s1"));
    case EV_INCOMING_REJECTED:
        return BString(B_TRANSLATE("Incoming call declined"));
    case EV_PROGRESS: {
        BString reason = Str(msg, "s1");
        BString text = Fill(B_TRANSLATE("Progress: %code% %reason%"), "%code%",
                            Num(msg, "n1"), "%reason%", &reason);
        // что АТС ответила в SDP (строка "m=audio ..."), если это было
        BString media = Str(msg, "s2");
        if (media.Length() > 0)
            text << " [" << media << "]";
        return text;
    }
    case EV_CALL_ESTABLISHED:
        return BString(B_TRANSLATE("Call established"));
    case EV_SESSION_CLOSED:
        return BString(B_TRANSLATE("Session closed"));
    case EV_SESSION_CLOSED_ERR:
        return Fill(B_TRANSLATE("Session closed: %error%"), "%error%",
                    Str(msg, "s1"));
    case EV_SESSION_CLOSED_CODE: {
        BString reason = Str(msg, "s1");
        return Fill(B_TRANSLATE("Session closed: %code% %reason%"), "%code%",
                    Num(msg, "n1"), "%reason%", &reason);
    }
    case EV_AUDIO_OUT_ERROR:
        return Fill(B_TRANSLATE("No audio output: %error%"), "%error%",
                    Str(msg, "s1"));
    case EV_RING_OUT_ERROR:
        return Fill(B_TRANSLATE("Ringtone: no audio output: %error%"), "%error%",
                    Str(msg, "s1"));
    case EV_ROSTER_UNAVAILABLE:
        return BString(B_TRANSLATE("Media Roster is unavailable"));
    case EV_NO_AUDIO_INPUT:
        return Fill(B_TRANSLATE("No audio input (microphone): %error%"),
                    "%error%", Str(msg, "s1"));
    case EV_RECORDER_CREATE_FAILED:
        return BString(B_TRANSLATE("Could not create the media recorder"));
    case EV_NO_FREE_OUTPUTS:
        return Fill(B_TRANSLATE("The audio input has no free outputs: %error%"),
                    "%error%", Str(msg, "s1"));
    case EV_MIC_CONNECT_FAILED:
        return Fill(B_TRANSLATE("Could not connect the microphone: %error%"),
                    "%error%", Str(msg, "s1"));
    case EV_RECORD_STARTED:
        return Fill(B_TRANSLATE("Recording started: %file%"), "%file%", Str(msg, "s1"));
    case EV_RECORD_STOPPED:
        return Fill(B_TRANSLATE("Recording saved: %file%"), "%file%", Str(msg, "s1"));
    case EV_RECORD_ERROR:
        return Fill(B_TRANSLATE("Could not start recording: %file%"), "%file%", Str(msg, "s1"));
    case EV_VERBOSE_LINE:
        return Str(msg, "s1");
    case EV_RTP_FIRST: {
        BString pt = Num(msg, "n1");
        BString from = Str(msg, "s1");
        BString text = Fill(B_TRANSLATE("First RTP packet: payload type %pt%, %n% bytes, from %from%"),
                            "%pt%", pt, "%n%", nullptr);
        text.ReplaceAll("%n%", Num(msg, "n2").String());
        text.ReplaceAll("%from%", from.String());
        return text;
    }
    case EV_RTP_UNSUPPORTED:
        return Fill(B_TRANSLATE("Unsupported audio codec from the PBX (payload type %pt%)"),
                    "%pt%", Num(msg, "n1"));
    case EV_CAPTURE_STARTED: {
        BString info;
        BString chain = Str(msg, "s1");
        if (chain.Length() > 0)
            info = Fill(B_TRANSLATE("filters: %chain%"), "%chain%", chain);
        else
            info = B_TRANSLATE("no filters");

        BString outChain = Str(msg, "s2");
        if (outChain.Length() > 0)
            info << "; " << Fill(B_TRANSLATE("headphones: %chain%"), "%chain%",
                                 outChain);

        int32 aaOff = 0, problems = 0;
        msg->FindInt32("n1", &aaOff);
        msg->FindInt32("n2", &problems);
        if (aaOff) {
            info << "; " << B_TRANSLATE("low-pass filter OFF");
        }
        if (problems > 0) {
            BString n;
            n << problems;
            info << "; "
                 << Fill(B_TRANSLATE("plugins failed to load: %n% (see terminal)"),
                         "%n%", n);
        }
        return Fill(B_TRANSLATE("Microphone capture started (%info%)"), "%info%",
                    info);
    }
    }
    return BString();
}
