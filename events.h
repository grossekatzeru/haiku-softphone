/**
 * @file events.h  События движка для окна (без текста: текст и перевод - в
 * events.cpp, чтобы вся логика SIP/аудио не зависела от языка интерфейса).
 *
 * Движок шлёт окну BMessage(MSG_EVENT) с полями:
 *   "code" (int32)  - одно из значений EventCode
 *   "s1","s2"       - строки-параметры (необязательно)
 *   "n1","n2"       - числовые параметры (необязательно)
 */
#pragma once

#include <SupportDefs.h>
#include <String.h>

class BMessage;

enum EventCode {
    EV_CALL_ALREADY_ACTIVE = 1,
    EV_CALL_ERROR,          // s1 = текст ошибки
    EV_CALLING,             // s1 = URI
    EV_CALL_ENDED,
    EV_STARTUP_ERROR,       // s1 = этап запуска (англ. идентификатор), s2 = ошибка
    EV_REGISTERING,
    EV_REGISTER_ERROR,      // s1 = ошибка
    EV_REGISTER_REPLY,      // n1 = код ответа, s1 = пояснение сервера
    EV_ANSWER_ERROR,        // s1 = ошибка
    EV_INCOMING_REJECTED,
    EV_PROGRESS,            // n1 = код ответа (180/183...), s1 = пояснение
    EV_CALL_ESTABLISHED,
    EV_SESSION_CLOSED,
    EV_SESSION_CLOSED_ERR,  // s1 = ошибка
    EV_SESSION_CLOSED_CODE, // n1 = код ответа, s1 = пояснение
    EV_AUDIO_OUT_ERROR,     // s1 = ошибка
    EV_RING_OUT_ERROR,      // s1 = ошибка
    EV_ROSTER_UNAVAILABLE,
    EV_NO_AUDIO_INPUT,      // s1 = ошибка
    EV_RECORDER_CREATE_FAILED,
    EV_NO_FREE_OUTPUTS,     // s1 = ошибка
    EV_MIC_CONNECT_FAILED,  // s1 = ошибка
    EV_CAPTURE_STARTED,     // s1 = цепочка микрофона ("" = нет), s2 = цепочка наушников, n1 = 1 если ФНЧ выключен,
                            // n2 = число плагинов, которые не загрузились
    EV_RTP_FIRST,           // первый RTP-пакет звонка: s1 = откуда, n1 = тип нагрузки (payload type), n2 = байт
    EV_RTP_UNSUPPORTED,     // n1 = тип нагрузки, который мы не умеем проигрывать
    EV_RECORD_STARTED,      // s1 = путь к файлу
    EV_RECORD_STOPPED,      // s1 = путь к файлу, n1 = секунд
    EV_RECORD_ERROR,        // s1 = путь/причина
    EV_VERBOSE_LINE         // s1 = готовая техническая строка (только в режиме "Подробно", не переводится)
};

// Текст события на языке системы (через Locale Kit). msg - сообщение MSG_EVENT.
BString EventText(const BMessage *msg);
