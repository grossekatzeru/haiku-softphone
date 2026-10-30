/**
 * @file gui.h  Описание графического интерфейса софтфона
 */
#pragma once

#include <Window.h>
#include <TextControl.h>
#include <Button.h>
#include <StringView.h>
#include <ListView.h>
#include <TabView.h>
#include <CheckBox.h>
#include <MenuBar.h>
#include <Menu.h>
#include <TextView.h>
#include <ScrollView.h>
#include <Messenger.h>
#include <Box.h>
#include <LayoutBuilder.h>
#include <Entry.h>
#include <Directory.h>
#include <Node.h>
#include <PopUpMenu.h>
#include <MenuItem.h>
#include <MessageRunner.h>
#include <String.h>
#include <string>
#include <deque>
#include <vector>

#include "sip_engine.h"
#include "tray.h"

// Константы сообщений интерфейса софтфона
enum {
    MSG_DIAL_PAD_CLICKED    = 'dpad',
    MSG_CALL_ACTION         = 'clac',
    MSG_CANCEL_ACTION       = 'cnac',
    MSG_SAVE_SETTINGS       = 'save',
    MSG_REFRESH_HISTORY     = 'rfhi',
    MSG_UNLOCK_CALL_BUTTON  = 'unlk',
    MSG_BACKSPACE_CLICKED   = 'bksp',
    MSG_CLEAR_CLICKED       = 'cler',

//    MSG_OUTPUT_LEVEL        = 'olev',  // Для правой дорожки (Наушники)
    MSG_HISTORY_INVOKED     = 'hinv', // Двойной клик по истории звонков
    MSG_TOGGLE_CONTACTS     = 'tgct', // Вызов окна контактов
    MSG_CONTACT_RIGHT_CLICK = 'ctrc', // Правый клик по контакту
    MSG_DIAL_WORK_PHONE     = 'dlwk', // Набор: Рабочий
    MSG_DIAL_HOME_PHONE     = 'dlhm', // Набор: Домашний
    MSG_DIAL_CELL_PHONE     = 'dlcl', // Набор: Мобильный
    MSG_EDIT_CONTACT_FIELD  = 'edct', // Редактирование поля BFS
    MSG_SEND_EMAIL          = 'seml', // Написать письмо через Mail
    MSG_CONTACTS_CLOSED     = 'ctcl', // Сигнал закрытия окна контактов
    MSG_TRAY_TOGGLE_WINDOW  = 'ttgw', // Показать/скрыть окно (значок в Deskbar)
    MSG_SHOW_WINDOW         = 'shwn', // Показать окно (повторный запуск, уведомление)
    MSG_INFO_TOGGLE         = 'tgin', // Кнопка "Инфо": показать/закрыть окно журнала
    MSG_INFO_CLOSED         = 'incl', // Окно журнала закрыто (окно -> главное)
    MSG_INFO_LINE           = 'inln', // Новая строка журнала (главное -> окно): "level", "line"
    MSG_INFO_OPTIONS        = 'inop', // Флажки изменены (окно -> главное): "verbose", "log"
    MSG_INFO_STATE          = 'inst', // Выставить флажки (главное -> окно): "verbose", "log"
    MSG_INFO_SCROLL         = 'insc', // Прокрутить журнал к концу (окно -> себе)
    MSG_DOCK_MOVE           = 'dkmv', // Главное окно -> спутник: "where" (BPoint) - встать сюда
    MSG_SAT_DETACHED        = 'sdet', // Спутник -> главное: окно сдвинули за рамку, "id"
    MSG_SHOW_HELP           = 'help', // Меню "О приложении" -> "Справка"
    MSG_DEST_ENTER          = 'dsen', // Enter в поле "Кому звонить"
    MSG_REC_CLICK           = 'rcck', // Кнопка записи
    MSG_MUTE_CLICK          = 'mtck', // Кнопка Mute
    MSG_REC_BLINK           = 'rcbl', // Таймер мигания кнопки записи
    MSG_HISTORY_RIGHT_CLICK = 'hrcl', // Правый клик по истории: "where", "screen"
    MSG_HIST_PLAY           = 'hpla', // Прослушать запись: "file"
    MSG_HIST_COPY           = 'hcpy', // Скопировать номер: "number"
    MSG_HIST_ADD            = 'hadd', // В адресную книгу: "number"
    MSG_HIST_SHOW           = 'hshw', // Показать запись в Tracker: "file"
    MSG_CONTACT_ADDED       = 'ctad', // Диалог создал контакт (диалог -> главное окно)
    MSG_CONTACTS_REFRESH    = 'ctrf', // Обновить список контактов
    MSG_SET_LANGUAGE        = 'slng', // Меню "Локаль": "code" ("" - по умолчанию)
    MSG_RESTART_ANSWER      = 'rsan', // Ответ на "перезапустить?" ("which": 1 - да)
    MSG_SHOW_AUDIO          = 'shau'  // Меню "Аудио": показать окно параметров
};

// Цвета окна "Инфо" - те же, что у индикатора уровня (VuMeterView)
static const rgb_color kInfoBack = {12, 36, 12, 255};     // фон индикатора
static const rgb_color kInfoText = {80, 240, 80, 255};    // горящие полосы
static const rgb_color kInfoWarn = {240, 130, 40, 255};   // верхние полосы: ошибки

// Уровень строки журнала
enum { LOG_INFO = 0, LOG_ERROR = 1 };

struct LogLine {
    int32   level;
    BString text;    // уже с временем: "12:34:56  текст"
};

// Аутентичный двухканальный динамический индикатор BeOS (Микрофон / Наушники)
class VuMeterView : public BView {
public:
    VuMeterView() : BView("vumeter", B_WILL_DRAW) {
        fInputLevel = 0.0f;
        fOutputLevel = 0.0f;
        fLevelCount = 0;
        fOldLevels = nullptr;
        
        fBackColor = (rgb_color){12, 36, 12};    
        fLowColor  = (rgb_color){40, 120, 40};   
        fHighColor = (rgb_color){240, 255, 240}; 
    }

    ~VuMeterView() override {
        if (fOldLevels) {
            for (int32 i = 0; i < fLevelCount; i++) delete[] fOldLevels[i];
            delete[] fOldLevels;
        }
    }

    // Два независимых метода установки уровней
    void SetInputLevel(float lvl) { fInputLevel = lvl; Invalidate(); }
    void SetOutputLevel(float lvl) { fOutputLevel = lvl; Invalidate(); }
    
    void Draw(BRect updateRect) override {
        float viewHeight = Bounds().Height();
        float step = 2.0f; // Шаг 2px (1px линия + 1px отступ)
        int32 requiredCount = (int32)(viewHeight / step);
        if (requiredCount < 1) requiredCount = 1;

        // Динамическое пересоздание двумерного массива при ресайзе окна
        if (requiredCount != fLevelCount) {
            if (fOldLevels) {
                for (int32 i = 0; i < fLevelCount; i++) delete[] fOldLevels[i];
                delete[] fOldLevels;
            }
            fLevelCount = requiredCount;
            fOldLevels = new rgb_color*[fLevelCount];
            for (int32 i = 0; i < fLevelCount; i++) {
                fOldLevels[i] = new rgb_color[2]; // [0] - Микрофон, [1] - Наушники
                fOldLevels[i][0] = fOldLevels[i][1] = fBackColor;
            }
        }

        // Вычисляем целевые пики для обоих каналов
        int32 targetInput = (int32)(fInputLevel * fLevelCount);
        if (targetInput >= fLevelCount) targetInput = fLevelCount - 1;

        int32 targetOutput = (int32)(fOutputLevel * fLevelCount);
        if (targetOutput >= fLevelCount) targetOutput = fLevelCount - 1;

        // --- МАТЕМАТИКА ФОСФОРНОГО СПАДА ДЛЯ ОБОИХ КАНАЛОВ ---
        for (int32 ch = 0; ch < 2; ch++) { // ch=0 (Mic), ch=1 (Phones)
            int32 target = (ch == 0) ? targetInput : targetOutput;
            
            for (int32 i = 0; i < fLevelCount; i++) {
                if (i < target) {
                    fOldLevels[i][ch] = (rgb_color){80, 240, 80}; 
                }
                if (i == target && target > 0) {
                    fOldLevels[i][ch] = fHighColor; 
                }
                if (i > target) {
                    if (fOldLevels[i][ch].red >= 85) {
                        fOldLevels[i][ch].red  = (fOldLevels[i][ch].red - 15 > fBackColor.red)  ? fOldLevels[i][ch].red - 15  : fBackColor.red;
                        fOldLevels[i][ch].blue = (fOldLevels[i][ch].blue - 15 > fBackColor.blue) ? fOldLevels[i][ch].blue - 15 : fBackColor.blue;
                    } else {
                        fOldLevels[i][ch].red   = (fOldLevels[i][ch].red - 7 > fBackColor.red)    ? fOldLevels[i][ch].red - 7    : fBackColor.red;
                        fOldLevels[i][ch].blue  = (fOldLevels[i][ch].blue - 7 > fBackColor.blue)   ? fOldLevels[i][ch].blue - 7   : fBackColor.blue;
                        fOldLevels[i][ch].green = (fOldLevels[i][ch].green - 14 > fBackColor.green) ? fOldLevels[i][ch].green - 14 : fBackColor.green;
                    }
                }
            }
        }
        
        // --- ОТРИСОВКА ДВУХ СДВОЕННЫХ ДОРОЖЕК ---
        SetHighColor(fBackColor);
        FillRect(Bounds());

        BeginLineArray(fLevelCount * 2);
        for (int32 i = 0; i < fLevelCount; i++) {
            float bottom = viewHeight - (i * step) - 1;
            float top = bottom; 
            
            // Распределяем координаты: Дорожка 1 (Mic) слева, Дорожка 2 (Phones) справа
            float mid = Bounds().Width() / 2.0f;
            
            BPoint startMic(Bounds().left + 2, top);
            BPoint endMic(mid - 2, top);
            
            BPoint startPhones(mid + 2, top);
            BPoint endPhones(Bounds().right - 2, top);

            // Обрабатываем цвета Mic
            rgb_color colorMic = fOldLevels[i][0];
            if (colorMic.red == fBackColor.red && colorMic.green == fBackColor.green) colorMic = fLowColor;
            if (i >= (int32)(fLevelCount * 0.85) && colorMic.red != fLowColor.red) colorMic = (rgb_color){240, 130, 40};

            // Обрабатываем цвета Phones
            rgb_color colorPhones = fOldLevels[i][1];
            if (colorPhones.red == fBackColor.red && colorPhones.green == fBackColor.green) colorPhones = fLowColor;
            if (i >= (int32)(fLevelCount * 0.85) && colorPhones.red != fLowColor.red) colorPhones = (rgb_color){240, 130, 40};

            AddLine(startMic, endMic, colorMic);
            AddLine(startPhones, endPhones, colorPhones);
        }
        EndLineArray();
    }

private:
    float       fInputLevel;
    float       fOutputLevel;
    int32       fLevelCount;
    rgb_color** fOldLevels;
    rgb_color   fBackColor;
    rgb_color   fLowColor;
    rgb_color   fHighColor;
};

// Вкладка с цветной точкой состояния слева от внутреннего номера.
// Метка вкладки получает ведущие пробелы - в них рисуется точка, так что
// ширина вкладки считается обычным способом.
class StatusTab : public BTab {
public:
    StatusTab() : BTab(), fDot((rgb_color){150, 150, 150, 255}) {}

    void SetTitle(const char* title) {
        fTitle = title;
        BString s("    ");
        s << title;
        SetLabel(s.String());
    }
    const char* Title() const { return fTitle.String(); }
    void SetDot(rgb_color c) { fDot = c; }

    void DrawLabel(BView* owner, BRect frame) override;

private:
    BString   fTitle;
    rgb_color fDot;
};

// BTabView, показывающий подсказку (последнее сообщение) над полосой вкладок
class StatusTabView : public BTabView {
public:
    StatusTabView(const char* name) : BTabView(name) {}
    void SetTip(const char* tip) { fTip = tip; fShown = "\x01"; }
    void MouseMoved(BPoint where, uint32 transit, const BMessage* drag) override;
private:
    BString fTip;
    BString fShown;   // что сейчас установлено как подсказка (чтобы не пересоздавать)
};

// Строка истории звонков: помнит номер и имя файла записи (если была)
class HistoryItem : public BStringItem {
public:
    HistoryItem(const char* text, const char* number, const char* recFile)
        : BStringItem(text), fNumber(number), fRecFile(recFile) {}
    const BString& Number() const { return fNumber; }
    const BString& RecFile() const { return fRecFile; }   // "" - записи нет
private:
    BString fNumber, fRecFile;
};

class ContactListItem : public BStringItem {
public:
    ContactListItem(const char* name, entry_ref ref)
        : BStringItem(name), fRef(ref) {}
    entry_ref GetRef() const { return fRef; }
private:
    entry_ref fRef;
};

// Окна-спутники ("Контакты", "Инфо") прилипают к главному окну: главное окно
// двигает их вместе с собой. Если спутник сдвинули за рамку (а не мы),
// он отклеивается и дальше живёт сам, пока его не откроют заново.
enum { DOCK_CONTACTS = 0, DOCK_INFO = 1 };

class DockedWindow : public BWindow {
public:
    DockedWindow(BRect frame, const char* title, window_look look,
                 window_feel feel, uint32 flags)
        : BWindow(frame, title, look, feel, flags),
          fDocked(false), fDockId(-1), fLastCommand(0) {}

    // Вызывать до Show(): окно считается прилипшим
    void SetDock(BMessenger main, int32 id) {
        fMain = main;
        fDockId = id;
        fDocked = true;
        fLastCommand = system_time();
    }

    void FrameMoved(BPoint origin) override;
    void MessageReceived(BMessage* msg) override;

private:
    BMessenger fMain;
    bool       fDocked;
    int32      fDockId;
    bigtime_t  fLastCommand;   // когда главное окно в последний раз двигало нас
};

class ContactsWindow : public DockedWindow {
public:
    ContactsWindow(BRect frame, BWindow* owner);
    bool QuitRequested() override;
    void MessageReceived(BMessage* msg) override;
    void PopulateList();
private:
    void _ShowContextMenu(BPoint point);
    void _OpenEditDialog(entry_ref ref, const char* attrName, const char* fieldTitle);
    
    BListView* fContactsList;
    BWindow*   fOwner; 
};

// Окно "Инфо": журнал работы в стиле индикатора (тёмно-зелёный фон, зелёный текст)
class InfoWindow : public DockedWindow {
public:
    InfoWindow(BRect frame, BMessenger owner, bool verbose, bool logToFile,
               const std::deque<LogLine>& history);
    bool QuitRequested() override;
    void MessageReceived(BMessage* msg) override;
private:
    void _Append(int32 level, const char* line, bool scroll = true);

    BMessenger   fOwner;
    BTextView*   fText;
    BScrollView* fScroll;
    BCheckBox*   fVerbose;
    BCheckBox*   fLogFile;
};

// Кнопка с рисунком вместо подписи. Рисуется кодом поверх обычной кнопки.
//  ICON_RECORD: красный круг; пока идёт запись, мигает красным/серым (SetBlink)
//  ICON_MIC:    чёрный микрофон; при Mute - красный, перечёркнутый (SetActive)
class IconButton : public BButton {
public:
    enum Kind { ICON_RECORD, ICON_MIC };

    IconButton(const char* name, Kind kind, BMessage* message)
        : BButton(name, "", message), fKind(kind) {}

    // ICON_RECORD: идёт запись; ICON_MIC: микрофон выключен
    void SetActive(bool on) { if (fActive != on) { fActive = on; fPhase = true; Invalidate(); } }
    void SetPhase(bool on)  { if (fPhase != on) { fPhase = on; Invalidate(); } }
    bool IsActive() const   { return fActive; }

    void Draw(BRect updateRect) override
    {
        BButton::Draw(updateRect);
        BRect b = Bounds();
        float s = (b.Height() < b.Width() ? b.Height() : b.Width()) - 10;
        if (s < 8) s = 8;
        BPoint c((b.left + b.right) / 2, (b.top + b.bottom) / 2);

        SetDrawingMode(B_OP_ALPHA);
        SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
        if (fKind == ICON_RECORD) {
            rgb_color col = (fActive && !fPhase) ? (rgb_color){150, 150, 150, 255}
                                                 : (rgb_color){220, 30, 30, 255};
            SetHighColor(col);
            FillEllipse(c, s * 0.32f, s * 0.32f);
        } else {
            rgb_color col = fActive ? (rgb_color){220, 30, 30, 255}
                                    : (rgb_color){0, 0, 0, 255};
            SetHighColor(col);
            float w = s * 0.36f, h = s * 0.52f;
            float top = c.y - s * 0.42f;
            BRect cap(c.x - w / 2, top, c.x + w / 2, top + h);
            FillRoundRect(cap, w / 2, w / 2);
            SetPenSize(1.6f);
            float arcY = top + h * 0.55f;
            float rx = w * 0.85f, ry = h * 0.45f + rx * 0.5f;
            StrokeArc(BPoint(c.x, arcY), rx, ry, 180, 180);
            float stemTop = arcY + ry, stemEnd = stemTop + s * 0.12f;
            StrokeLine(BPoint(c.x, stemTop), BPoint(c.x, stemEnd));
            StrokeLine(BPoint(c.x - w * 0.55f, stemEnd), BPoint(c.x + w * 0.55f, stemEnd));
            if (fActive) {
                SetPenSize(2.2f);
                StrokeLine(BPoint(c.x - s * 0.5f, c.y - s * 0.5f),
                           BPoint(c.x + s * 0.5f, c.y + s * 0.5f));
            }
            SetPenSize(1.0f);
        }
        SetDrawingMode(B_OP_COPY);
    }

private:
    Kind fKind;
    bool fActive = false;
    bool fPhase = true;     // фаза мигания: true - красный
};

class AudioWindow;
class HelpWindow;

class MainWindow : public BWindow {
public:
    MainWindow();
    ~MainWindow() override;

    bool QuitRequested() override;
    void MessageReceived(BMessage *msg) override;
    void FrameMoved(BPoint origin) override;
    void FrameResized(float width, float height) override;
    void WindowActivated(bool active) override;

    SipEngine*       GetEngine();
    AudioRingBuffer* GetRing();

    // Показать окно (если спрятано в Deskbar) и вынести на передний план
    void ShowAndActivate();

private:
    void _LogCall(const char* number, int durationSeconds, bool isInbound);
    void _SetMuted(bool on);
    void _RestartApp();
    void _StopBlink();
    void _Notify(const char* id, const char* title, const char* body,
                 int type, bigtime_t timeout);
    void _UpdateTray();
    void _ShowHelp();
    float _NextDockX() const;
    DockedWindow* _Satellite(int32 id) const;
    void _DockAdd(int32 id);
    void _DockRemove(int32 id);
    void _RepackDock();
    int32 _CurrentState() const;
    void _SetStatus(const char* text, int32 level = LOG_INFO);
    void _AddLog(int32 level, const char* text);
    void _WriteLogFile(const char* line, int32 level);
    void _SetLogToFile(bool on);
    void _PopulateHistoryList();

    BTextControl*    fRegistrarField;
    BTextControl*    fAorField;
    BTextControl*    fUserField;
    BTextControl*    fPassField;
    BButton*         fSaveButton;

    BTextControl*    fDestField;
    BButton*         fBackspaceButton;
    BButton*         fClearAllButton;
    BButton*         fCallActionField;
    BButton*         fCancelButton;
    BButton*         fContactsButton; 
    BButton*         fInfoButton;
    BButton*         fQuitButton;
    IconButton*      fRecButton;
    IconButton*      fMuteButton;
    bool             fRecording = false;
    bool             fMuted = false;
    bool             fBlinkPhase = true;
    BMessageRunner*  fBlinkRunner = nullptr;
    std::string      fRecFiles;          // записи текущего звонка, через ';'
    VuMeterView*     fVu;
    BListView*       fHistoryList;
    StatusTabView*   fTabView;
    StatusTab*       fDialTab;

    ContactsWindow*  fContactsWindow; 
    InfoWindow*      fInfoWindow;
    AudioWindow*     fAudioWindow = nullptr;
    HelpWindow*      fHelpWindow = nullptr;
    BMenu*           fLocaleMenu = nullptr;
    std::vector<int32> fDockOrder;   // прилипшие спутники по порядку слева направо

    // Журнал в памяти (последние строки) и запись в файл
    std::deque<LogLine> fLog;
    BString          fLastStatus;
    bool             fVerbose = false;     // пока только флажок: ничего не меняет
    bool             fLogToFile = false;
    BString          fLogPath;
    off_t            fLogBytes = 0;

    SipEngine*       fEngine;
    AudioRingBuffer* fRing;

    time_t           fCallStartTime;
    bool             fIsInboundCall;
    bool             fWeAreCalling;
    BString          fRemoteNumber;
    bool             fIsInitializing;

    // Состояние для значка в Deskbar
    bool             fRegistered = false;
    bool             fRegError = false;
    bool             fInCall = false;
};
