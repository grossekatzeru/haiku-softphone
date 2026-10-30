/**
 * @file tray.cpp  См. tray.h
 */
#include "tray.h"
#include "eye_icon.h"

#include <Bitmap.h>
#include <Deskbar.h>
#include <IconUtils.h>
#include <Locker.h>
#include <Autolock.h>
#include <Message.h>
#include <MessageRunner.h>
#include <Messenger.h>
#include <Roster.h>
#include <Window.h>
#include <Application.h>

#include <cmath>
#include <cstring>

bool gAppQuitting = false;

namespace {

// Состояние для ответов на MSG_TRAY_QUERY (пишет окно, читает приложение)
BLocker sStateLock("tray state");
int32 sState = TRAY_OFFLINE;
BString sTip;

// Маска трубки 16x16 (0..255), сгенерирована скриптом
const uint8 kHandset[256] = {
      0,   0,   0,   0,   0,   0,   0,   0,  39, 195, 245,  91,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,  95, 234, 255, 255, 239,  32,   0,   0,   0,
      0,   0,   0,   0,   0,  21, 166, 255, 255, 253, 252, 255, 193,   0,   0,   0,
      0,   0,   0,   0,  74, 223, 255, 252, 252, 252, 255, 251, 255, 121,   0,   0,
      0,   0,   8, 142, 255, 255, 251, 252, 255, 255, 254, 254, 252, 251,  51,   0,
      0,  52, 207, 255, 253, 252, 253, 255, 205, 124, 255, 253, 252, 254, 202,   0,
    124, 248, 255, 251, 254, 255, 255, 149,  11,   0, 158, 255, 247, 255, 221,   0,
    255, 255, 253, 254, 253, 225,  81,   0,   0,   0,  12, 213, 255, 209,  51,   0,
    255, 253, 254, 253, 249,  46,   0,   0,   0,   0,   0,  21,  77,   9,   0,   0,
    136, 255, 252, 252, 255, 170,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0, 194, 255, 252, 252, 255, 100,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,  36, 245, 252, 250, 251, 230,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0, 101, 255, 255, 255, 164,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0, 149, 225, 123,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0
};

} // namespace

// ---------------------------------------------------------------------
// Сторона приложения
// ---------------------------------------------------------------------

void TraySetState(int32 state, const char *tip)
{
    BAutolock lock(sStateLock);
    sState = state;
    sTip = tip ? tip : "";
}

void TrayGetState(int32 &state, BString &tip)
{
    BAutolock lock(sStateLock);
    state = sState;
    tip = sTip;
}

bool TrayInstalled()
{
    BDeskbar deskbar;
    return deskbar.IsRunning() && deskbar.HasItem(TRAY_ITEM_NAME);
}

void TrayInstall()
{
    BDeskbar deskbar;
    if (!deskbar.IsRunning() || !be_app)
        return;
    // Могла остаться копия от прошлого запуска (код старой версии) - заменяем
    if (deskbar.HasItem(TRAY_ITEM_NAME))
        deskbar.RemoveItem(TRAY_ITEM_NAME);

    app_info info;
    if (be_app->GetAppInfo(&info) != B_OK)
        return;
    int32 id = 0;
    deskbar.AddItem(&info.ref, &id);
}

void TrayRemove()
{
    BDeskbar deskbar;
    if (deskbar.IsRunning() && deskbar.HasItem(TRAY_ITEM_NAME))
        deskbar.RemoveItem(TRAY_ITEM_NAME);
}

// ---------------------------------------------------------------------
// Сторона Deskbar
// ---------------------------------------------------------------------

namespace {
const uint32 kTick = 'ttik';

rgb_color StateColor(int32 state, bool blink)
{
    switch (state) {
    case TRAY_REGISTERED: return (rgb_color){60, 190, 70, 255};
    case TRAY_RINGING:
        return blink ? (rgb_color){255, 150, 0, 255}
                     : (rgb_color){255, 225, 60, 255};
    case TRAY_IN_CALL:    return (rgb_color){50, 130, 255, 255};
    case TRAY_ERROR:      return (rgb_color){225, 50, 50, 255};
    default:              return (rgb_color){150, 150, 150, 255};
    }
}
} // namespace

TrayView::TrayView(BRect frame)
    : BView(frame, TRAY_ITEM_NAME, B_FOLLOW_NONE, B_WILL_DRAW)
{
    _Init();
}

TrayView::TrayView(BMessage *archive)
    : BView(archive)
{
    _Init();
}

void TrayView::_Init()
{
    fIcon = nullptr;
    fState = TRAY_OFFLINE;
    fBlink = false;
    fMissed = 0;
    fRunner = nullptr;
}

TrayView::~TrayView()
{
    delete fRunner;
    delete fIcon;
}

TrayView *TrayView::Instantiate(BMessage *archive)
{
    if (!validate_instantiation(archive, "TrayView"))
        return nullptr;
    return new TrayView(archive);
}

status_t TrayView::Archive(BMessage *into, bool deep) const
{
    status_t err = BView::Archive(into, deep);
    // Если Deskbar перезапустится, он воссоздаст значок по подписи приложения
    if (err == B_OK && !into->HasString("add_on"))
        err = into->AddString("add_on", SOFTPHONE_SIGNATURE);
    return err;
}

void TrayView::AttachedToWindow()
{
    BView::AttachedToWindow();
    if (Parent())
        SetViewColor(Parent()->ViewColor());
    else
        SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    SetLowColor(ViewColor());

    ResizeTo(15, 15);
    _RebuildIcon();

    delete fRunner;
    BMessage tick(kTick);
    fRunner = new BMessageRunner(BMessenger(this), &tick, 500000);
    // сразу узнаём состояние, не ждём полсекунды
    if (Looper())
        Looper()->PostMessage(kTick, this);
}

void TrayView::DetachedFromWindow()
{
    delete fRunner;
    fRunner = nullptr;
    BView::DetachedFromWindow();
}

void TrayView::_RebuildIcon()
{
    if (!fIcon)
        fIcon = new BBitmap(BRect(0, 0, 15, 15), B_RGBA32);
    if (fIcon->InitCheck() != B_OK)
        return;

    rgb_color dot = StateColor(fState, fBlink);
    uint8 *bits = static_cast<uint8 *>(fIcon->Bits());
    const int32 bpr = fIcon->BytesPerRow();

    // Основа: векторный глаз совы (HVIF). Если не отрисовался - запасная
    // маска трубки цветом текста.
    bool vector = BIconUtils::GetVectorIcon(kEyeIcon, sizeof(kEyeIcon), fIcon) == B_OK;
    if (!vector) {
        rgb_color ink = ui_color(B_PANEL_TEXT_COLOR);
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint8 *p = bits + y * bpr + x * 4; // B G R A
                p[0] = ink.blue; p[1] = ink.green; p[2] = ink.red;
                p[3] = kHandset[y * 16 + x];
            }
        }
    }

    // Статус-точка в правом нижнем углу: цветная, с тёмной каймой,
    // накладывается поверх основы с обычным альфа-смешиванием.
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            uint8 *p = bits + y * bpr + x * 4; // B G R A (не премультиплицированный)
            float dx = x - 11.5f, dy = y - 11.5f;
            float r = sqrtf(dx * dx + dy * dy);
            if (r < 3.0f) {
                p[0] = dot.blue; p[1] = dot.green; p[2] = dot.red; p[3] = 255;
            } else if (r < 4.2f) {
                float ra = (1.0f - (r - 3.0f) / 1.2f) * 0.82f; // сглаженный край
                float pa = p[3] / 255.0f;
                float oa = ra + pa * (1.0f - ra);
                if (oa > 0.0f) {
                    for (int c = 0; c < 3; ++c)
                        p[c] = (uint8)((20 * ra + p[c] * pa * (1.0f - ra)) / oa);
                    p[3] = (uint8)(oa * 255);
                }
            }
        }
    }
}

void TrayView::Draw(BRect)
{
    SetHighColor(ViewColor());
    FillRect(Bounds());
    if (!fIcon)
        return;
    SetDrawingMode(B_OP_ALPHA);
    SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
    DrawBitmap(fIcon, BPoint(0, 0));
    SetDrawingMode(B_OP_COPY);
}

void TrayView::MouseDown(BPoint where)
{
    int32 buttons = 0;
    if (Window() && Window()->CurrentMessage())
        Window()->CurrentMessage()->FindInt32("buttons", &buttons);

    BMessenger app(SOFTPHONE_SIGNATURE);
    if (!app.IsValid())
        return;

    if (buttons & B_SECONDARY_MOUSE_BUTTON) {
        BMessage m(MSG_TRAY_MENU);
        m.AddPoint("where", ConvertToScreen(where));
        app.SendMessage(&m);
    } else {
        app.SendMessage(MSG_TRAY_TOGGLE);
    }
}

void TrayView::MessageReceived(BMessage *msg)
{
    switch (msg->what) {
    case kTick: {
        BMessenger app(SOFTPHONE_SIGNATURE);
        if (!app.IsValid()) {
            // Приложения нет (закрылось аварийно) - не висим в лотке вечно
            if (++fMissed >= 4) {
                BDeskbar deskbar;
                deskbar.RemoveItem(TRAY_ITEM_NAME);
            }
            break;
        }
        fMissed = 0;
        if (fState == TRAY_RINGING) { // мигание
            fBlink = !fBlink;
            _RebuildIcon();
            Invalidate();
        }
        BMessage q(MSG_TRAY_QUERY);
        app.SendMessage(&q, this, 200000);
        break;
    }

    case MSG_TRAY_STATE: {
        int32 state = TRAY_OFFLINE;
        msg->FindInt32("state", &state);
        const char *tip = nullptr;
        msg->FindString("tip", &tip);

        if (state != fState) {
            fState = state;
            fBlink = false;
            _RebuildIcon();
            Invalidate();
        }
        BString t(tip ? tip : "");
        if (t != fTip) {
            fTip = t;
            SetToolTip(fTip.Length() ? fTip.String() : nullptr);
        }
        break;
    }

    default:
        BView::MessageReceived(msg);
    }
}

BView *instantiate_deskbar_item(float, float)
{
    return new TrayView(BRect(0, 0, 15, 15));
}
