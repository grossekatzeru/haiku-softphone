/**
 * @file tray.h  Значок софтфона в Deskbar (системный лоток) на основе
 * репликанта.
 *
 * Как это устроено. Deskbar загружает НАШ ЖЕ исполняемый файл как add-on
 * (так делает, например, PowerStatus), вызывает instantiate_deskbar_item()
 * и показывает полученный BView в лотке. Значок - это "тонкий клиент": раз
 * в полсекунды он спрашивает у запущенного приложения состояние
 * (MSG_TRAY_QUERY -> MSG_TRAY_STATE), рисует цветную точку на трубке,
 * а клики пересылает приложению (показать/скрыть окно, меню). Все тексты
 * (подсказка, меню) принадлежат приложению, поэтому переводятся его
 * каталогом; сам значок строк не содержит.
 */
#pragma once

#include <View.h>
#include <String.h>

class BBitmap;
class BMessageRunner;

#define SOFTPHONE_SIGNATURE "application/x-vnd.haiku-softphone"
#define TRAY_ITEM_NAME      "HaikuSoftphoneTray"

enum TrayState {
    TRAY_OFFLINE = 0,    // нет регистрации
    TRAY_REGISTERED,     // зарегистрирован, ждём звонков
    TRAY_RINGING,        // входящий звонок
    TRAY_IN_CALL,        // идёт разговор
    TRAY_ERROR           // ошибка регистрации/запуска
};

enum {
    MSG_TRAY_QUERY  = 'tqry', // значок -> приложение: "какое состояние?"
    MSG_TRAY_STATE  = 'tsta', // приложение -> значок: "state" (int32), "tip"
    MSG_TRAY_TOGGLE = 'ttgl', // клик: показать/скрыть окно
    MSG_TRAY_MENU   = 'tmnu'  // правый клик: "where" (BPoint, экранные координаты)
};

// Приложение завершается (B_QUIT_REQUESTED получен): окно в этом случае
// закрывается по-настоящему, а не прячется в лоток.
extern bool gAppQuitting;

// --- сторона приложения ---
void TrayInstall();            // (пере)ставит значок в Deskbar
void TrayRemove();
bool TrayInstalled();          // значок сейчас в Deskbar
void TraySetState(int32 state, const char *tip); // из любого потока
void TrayGetState(int32 &state, BString &tip);

// --- сторона Deskbar (реплицированный вид) ---
class TrayView : public BView {
public:
    TrayView(BRect frame);
    TrayView(BMessage *archive);
    ~TrayView() override;

    static TrayView *Instantiate(BMessage *archive);
    status_t Archive(BMessage *into, bool deep = true) const override;

    void AttachedToWindow() override;
    void DetachedFromWindow() override;
    void Draw(BRect updateRect) override;
    void MouseDown(BPoint where) override;
    void MessageReceived(BMessage *msg) override;

private:
    void _Init();
    void _RebuildIcon();

    BBitmap *fIcon;
    int32 fState;
    bool fBlink;
    int fMissed;
    BString fTip;
    BMessageRunner *fRunner;
};

extern "C" _EXPORT BView *instantiate_deskbar_item(float maxWidth,
                                                   float maxHeight);
