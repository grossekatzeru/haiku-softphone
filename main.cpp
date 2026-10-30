/**
 * @file main.cpp  Точка входа и чистый выход из приложения
 */
#include "gui.h"
#include "sip_engine.h"
#include "tray.h"

#include <Application.h>
#include <Catalog.h>
#include <LocaleRoster.h>
#include <Roster.h>
#include "settings.h"

// Язык из меню "Настройки" -> "Локаль" вместо системного: загружаем каталог
// программы для выбранного языка. Пусто - остаётся системный.
static void ApplyLanguageOverride()
{
    std::string lang = LoadLanguage();
    if (lang.empty())
        return;
    app_info ai;
    if (be_app->GetAppInfo(&ai) != B_OK)
        return;
    // тот же каталог, который использует B_TRANSLATE
    BCatalog* catalog = BLocaleRoster::Default()->GetCatalog();
    if (catalog)
        catalog->SetTo(ai.ref, lang.c_str(), 0);
}

class SoftphoneApp : public BApplication {
public:
    SoftphoneApp() : BApplication(SOFTPHONE_SIGNATURE)
    {
        ApplyLanguageOverride();
        fMainWindow = new MainWindow();
        fMainWindow->Show();
    }

    void ReadyToRun() override
    {
        // Значок в Deskbar. Нет Deskbar - работаем как обычное окно.
        TrayInstall();
    }

    // Запуск с аргументами (клик по уведомлению) в уже работающую копию
    void ArgvReceived(int32, char **) override
    {
        if (fMainWindow)
            fMainWindow->PostMessage(MSG_SHOW_WINDOW);
    }

    // Повторный запуск (из Tracker, по клику на уведомление) не создаёт вторую
    // копию, а показывает окно уже работающей: см. ресурс app_flags в
    // softphone.rdef (B_SINGLE_LAUNCH).
    void MessageReceived(BMessage *msg) override
    {
        switch (msg->what) {
        case B_SILENT_RELAUNCH:
            fMainWindow->PostMessage(MSG_SHOW_WINDOW);
            break;

        case MSG_TRAY_QUERY: { // значок в Deskbar спрашивает состояние
            BMessage reply(MSG_TRAY_STATE);
            int32 state;
            BString tip;
            TrayGetState(state, tip);
            reply.AddInt32("state", state);
            reply.AddString("tip", tip.String());
            msg->SendReply(&reply);
            break;
        }

        case MSG_TRAY_TOGGLE:
            fMainWindow->PostMessage(MSG_TRAY_TOGGLE_WINDOW);
            break;

        case MSG_TRAY_MENU:
            fMainWindow->PostMessage(msg);
            break;

        default:
            BApplication::MessageReceived(msg);
        }
    }

    void DispatchMessage(BMessage *msg, BHandler *target) override
    {
        // Дальше окно должно закрываться по-настоящему, а не прятаться в лоток
        if (msg->what == B_QUIT_REQUESTED)
            gAppQuitting = true;
        BApplication::DispatchMessage(msg, target);
    }

    // Каноничный метод завершения работы BApplication в Haiku OS
    void Quit() override
    {
        gAppQuitting = true;
        TrayRemove();

        if (fMainWindow) {
            // Извлекаем указатели на движки из окна, пока оно закрывается
            SipEngine* engine = fMainWindow->GetEngine();
            AudioRingBuffer* ring = fMainWindow->GetRing();

            // Принудительно останавливаем сетевой поток libre и медиа-ноды
            if (engine) {
                engine->Stop(); // Остановит pthread и дождется завершения
                delete engine;
            }
            if (ring) {
                delete ring;
            }
        }
        
        // Вызываем базовый метод Quit для окончательного закрытия процесса
        BApplication::Quit();
    }

private:
    MainWindow* fMainWindow;
};

int main()
{
    SoftphoneApp app;
    app.Run();
    return 0;
}
