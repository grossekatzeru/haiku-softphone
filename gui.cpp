/**
 * @file gui.cpp  Реализация интерфейса и нативной адресной книги
 */
#include "gui.h"
#include "settings.h"
#include "audio_window.h"
#include "help_window.h"
#include <Alert.h>
#include <LocaleRoster.h>
#include <Invoker.h>

#include <Application.h>
#include <GridLayout.h>
#include <SeparatorView.h>
#include <Clipboard.h>
#include <MenuField.h>
#include <NodeInfo.h>
#include <File.h>
#include <FindDirectory.h>
#include <GroupLayout.h>
#include <Box.h>
#include <MenuBar.h>
#include <ScrollView.h>
#include <MessageRunner.h> 
#include <Roster.h>
#include <Notification.h>
#include <PopUpMenu.h>
#include <MenuItem.h>
#include <Catalog.h>
#include <Directory.h>
#include <Font.h>
#include <Path.h>
#include <fstream>
#include <ctime>
#include <cmath>
#include <sys/stat.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "MainWindow"

// Подпись первой вкладки: внутренний номер из AOR ("sip:654@host" -> "654"),
// чтобы человек видел, под каким номером он зарегистрирован.
static BString TabLabelFromAor(const std::string &aor)
{
    BString s(aor.c_str());
    s.Trim();
    if (s.StartsWith("sips:"))
        s.Remove(0, 5);
    else if (s.StartsWith("sip:"))
        s.Remove(0, 4);
    int32 at = s.FindFirst("@");
    if (at != B_ERROR)
        s.Truncate(at);
    s.Trim();
    if (s.IsEmpty())
        return BString(B_TRANSLATE("Calls"));
    return s;
}

// "Contacts" / "Hide"
static BString ContactsLabel(bool shown)
{
    BString s;
    if (shown)
        s = B_TRANSLATE("Hide");
    else
        s = B_TRANSLATE("Contacts");
    return s;
}

// Ошибка ли это (для цвета строки журнала)
static bool IsErrorEvent(const BMessage* msg)
{
    int32 code = 0, n1 = 0, n2 = 0;
    msg->FindInt32("code", &code);
    msg->FindInt32("n1", &n1);
    msg->FindInt32("n2", &n2);
    switch (code) {
    case EV_CALL_ERROR: case EV_STARTUP_ERROR: case EV_REGISTER_ERROR:
    case EV_ANSWER_ERROR: case EV_SESSION_CLOSED_ERR: case EV_AUDIO_OUT_ERROR:
    case EV_RING_OUT_ERROR: case EV_ROSTER_UNAVAILABLE: case EV_NO_AUDIO_INPUT:
    case EV_RECORDER_CREATE_FAILED: case EV_NO_FREE_OUTPUTS:
    case EV_MIC_CONNECT_FAILED: case EV_RTP_UNSUPPORTED:
        return true;
    case EV_REGISTER_REPLY:
        return n1 < 200 || n1 >= 300;
    case EV_SESSION_CLOSED_CODE:
        return n1 >= 400;
    case EV_CAPTURE_STARTED:
        return n2 > 0;      // часть плагинов не загрузилась
    default:
        return false;
    }
}

// Цвета точки состояния - те же, что у значка в Deskbar
static rgb_color DotColor(int32 state)
{
    switch (state) {
    case TRAY_REGISTERED: return (rgb_color){60, 190, 70, 255};    // зелёный
    case TRAY_RINGING:    return (rgb_color){255, 200, 40, 255};   // жёлтый
    case TRAY_IN_CALL:    return (rgb_color){50, 130, 255, 255};   // синий
    case TRAY_ERROR:      return (rgb_color){225, 50, 50, 255};    // красный
    default:              return (rgb_color){150, 150, 150, 255};  // серый: ещё нет ответа
    }
}

void StatusTab::DrawLabel(BView* owner, BRect frame)
{
    BTab::DrawLabel(owner, frame);

    rgb_color oldColor = owner->HighColor();
    drawing_mode oldMode = owner->DrawingMode();

    const float r = 4.0f;
    BPoint c(frame.left + 3.0f + r, (frame.top + frame.bottom) / 2.0f);

    owner->SetDrawingMode(B_OP_ALPHA);
    owner->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
    owner->SetHighColor(tint_color(fDot, B_DARKEN_2_TINT));   // тёмная кайма
    owner->FillEllipse(c, r, r);
    owner->SetHighColor(fDot);
    owner->FillEllipse(c, r - 1.0f, r - 1.0f);

    owner->SetDrawingMode(oldMode);
    owner->SetHighColor(oldColor);
}

void StatusTabView::MouseMoved(BPoint where, uint32 transit, const BMessage* drag)
{
    BTabView::MouseMoved(where, transit, drag);

    // Подсказка только над полосой вкладок, а не над всем содержимым
    BString want;
    if (transit != B_EXITED_VIEW && TabFrame(0).Contains(where))
        want = fTip;
    if (want != fShown) {
        fShown = want;
        SetToolTip(want.Length() > 0 ? want.String() : (const char*)NULL);
    }
}

// --- КАСТОМНЫЙ НАДСТРОЕЧНЫЙ СПИСОК ДЛЯ ПРАВИЛЬНОГО ПРАВОГО КЛИКА МЫШИ ---
class ContactsListView : public BListView {
public:
    ContactsListView(const char* name, ContactsWindow* window) 
        : BListView(name), fWindow(window) {}

    void MouseDown(BPoint point) override {
        // Узнаем у системы, какая именно кнопка мыши была нажата
        int32 buttons = 0;
        Window()->CurrentMessage()->FindInt32("buttons", &buttons);

        // buttons == 2 означает нажатие строго ПРАВОЙ кнопки мыши
        if (buttons == 2) {
            int32 index = IndexOf(point);
            if (index >= 0) {
                Select(index); // Принудительно подсвечиваем контакт на экране
                
                // Перенаправляем команду вызова контекстного меню нашему окну
                BMessage msg(MSG_CONTACT_RIGHT_CLICK);
                msg.AddPoint("where", point);
                fWindow->PostMessage(&msg);
            }
            return; // Запрещаем базовому BListView сбрасывать выделение в серое!
        }
        
        // Если клик левый — отдаем управление стандартному системному поведению
        BListView::MouseDown(point);
    }
private:
    ContactsWindow* fWindow;
};

// Список истории звонков: правый клик открывает меню строки (в главном окне)
class HistoryListView : public BListView {
public:
    HistoryListView(const char* name, BMessenger target)
        : BListView(name), fTarget(target) {}

    void MouseDown(BPoint point) override {
        int32 buttons = 0;
        Window()->CurrentMessage()->FindInt32("buttons", &buttons);
        if (buttons == B_SECONDARY_MOUSE_BUTTON) {
            int32 index = IndexOf(point);
            if (index >= 0) {
                Select(index);
                BMessage m(MSG_HISTORY_RIGHT_CLICK);
                m.AddPoint("where", point);
                m.AddPoint("screen", ConvertToScreen(point));
                fTarget.SendMessage(&m);
            }
            return;
        }
        BListView::MouseDown(point);
    }
private:
    BMessenger fTarget;
};

// Окно "Добавить в адресную книгу": создаёт файл контакта в ~/people
class NewContactDialog : public BWindow {
public:
    NewContactDialog(BRect frame, const char* number, BMessenger target)
        : BWindow(frame, B_TRANSLATE("Add to address book"), B_TITLED_WINDOW,
                  B_NOT_RESIZABLE | B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS),
          fTarget(target)
    {
        fName = new BTextControl("name", B_TRANSLATE("Name:"), "", nullptr);
        BPopUpMenu* typeMenu = new BPopUpMenu("type");
        typeMenu->AddItem(new BMenuItem(B_TRANSLATE("Work phone"), nullptr));
        typeMenu->AddItem(new BMenuItem(B_TRANSLATE("Home phone"), nullptr));
        typeMenu->AddItem(new BMenuItem(B_TRANSLATE("Mobile phone"), nullptr));
        typeMenu->ItemAt(0)->SetMarked(true);
        fType = new BMenuField("typefield", B_TRANSLATE("Number type:"), typeMenu);
        fPhone = new BTextControl("phone", B_TRANSLATE("Number:"), number, nullptr);
        fEmail = new BTextControl("email", "Email:", "", nullptr);
        fCompany = new BTextControl("company", B_TRANSLATE("Company:"), "", nullptr);
        BButton* cancel = new BButton("cancel", B_TRANSLATE("Cancel"), new BMessage(B_QUIT_REQUESTED));
        BButton* save = new BButton("save", B_TRANSLATE("Save"), new BMessage('save'));
        save->MakeDefault(true);

        BLayoutBuilder::Group<>(this, B_VERTICAL, 8)
            .SetInsets(12)
            .AddGrid(8, 8)
                .Add(fName->CreateLabelLayoutItem(), 0, 0)
                .Add(fName->CreateTextViewLayoutItem(), 1, 0)
                .Add(fType->CreateLabelLayoutItem(), 0, 1)
                .Add(fType->CreateMenuBarLayoutItem(), 1, 1)
                .Add(fPhone->CreateLabelLayoutItem(), 0, 2)
                .Add(fPhone->CreateTextViewLayoutItem(), 1, 2)
                .Add(fEmail->CreateLabelLayoutItem(), 0, 3)
                .Add(fEmail->CreateTextViewLayoutItem(), 1, 3)
                .Add(fCompany->CreateLabelLayoutItem(), 0, 4)
                .Add(fCompany->CreateTextViewLayoutItem(), 1, 4)
            .End()
            .AddGroup(B_HORIZONTAL, 8)
                .AddGlue()
                .Add(cancel)
                .Add(save)
            .End();
        fName->MakeFocus(true);
        fName->SetExplicitMinSize(BSize(260, B_SIZE_UNSET));
    }

    void MessageReceived(BMessage* msg) override {
        if (msg->what != 'save') {
            BWindow::MessageReceived(msg);
            return;
        }
        BString name(fName->Text()), phone(fPhone->Text());
        name.Trim(); phone.Trim();
        if (name.IsEmpty())
            name = phone;
        if (name.IsEmpty())
            return;

        BPath home;
        find_directory(B_USER_DIRECTORY, &home);
        BPath dirPath(home.Path(), "people");
        create_directory(dirPath.Path(), 0755);
        BDirectory dir(dirPath.Path());

        BString fileName(name);
        fileName.ReplaceAll("/", "_");
        BString candidate = fileName;
        for (int n = 2; BEntry(&dir, candidate.String()).Exists() && n < 1000; ++n) {
            candidate = fileName;
            candidate << " " << n;
        }
        BFile file;
        if (dir.CreateFile(candidate.String(), &file, true) != B_OK)
            return;

        BNodeInfo info(&file);
        info.SetType("application/x-person");
        file.WriteAttr("META:name", B_STRING_TYPE, 0, name.String(), name.Length() + 1);
        if (!phone.IsEmpty()) {
            const char* attr = "META:wphone";
            BMenuItem* marked = fType->Menu()->FindMarked();
            int32 idx = marked ? fType->Menu()->IndexOf(marked) : 0;
            if (idx == 1) attr = "META:hphone";
            else if (idx == 2) attr = "META:mphone";
            file.WriteAttr(attr, B_STRING_TYPE, 0, phone.String(), phone.Length() + 1);
        }
        BString email(fEmail->Text()), company(fCompany->Text());
        email.Trim(); company.Trim();
        if (!email.IsEmpty())
            file.WriteAttr("META:email", B_STRING_TYPE, 0, email.String(), email.Length() + 1);
        if (!company.IsEmpty())
            file.WriteAttr("META:company", B_STRING_TYPE, 0, company.String(), company.Length() + 1);

        BMessage done(MSG_CONTACT_ADDED);
        fTarget.SendMessage(&done);
        PostMessage(B_QUIT_REQUESTED);
    }

private:
    BMessenger    fTarget;
    BTextControl* fName;
    BMenuField*   fType;
    BTextControl* fPhone;
    BTextControl* fEmail;
    BTextControl* fCompany;
};

// --- ОКНА-СПУТНИКИ: ПРИЛИПАНИЕ К ГЛАВНОМУ ОКНУ ---
void DockedWindow::FrameMoved(BPoint origin)
{
    BWindow::FrameMoved(origin);
    // Эхо наших собственных перемещений приходит почти сразу после команды;
    // всё, что позже, - пользователь потащил окно за рамку: отклеиваемся.
    if (fDocked && fMain.IsValid() && system_time() - fLastCommand > 400000) {
        fDocked = false;
        BMessage m(MSG_SAT_DETACHED);
        m.AddInt32("id", fDockId);
        fMain.SendMessage(&m);
    }
}

void DockedWindow::MessageReceived(BMessage* msg)
{
    if (msg->what == MSG_DOCK_MOVE) {
        BPoint where;
        if (msg->FindPoint("where", &where) == B_OK) {
            fDocked = true;
            fLastCommand = system_time();
            float height;
            if (msg->FindFloat("height", &height) == B_OK
                && fabsf(Bounds().Height() - height) > 0.5f)
                ResizeTo(Bounds().Width(), height);
            MoveTo(where);
        }
        return;
    }
    BWindow::MessageReceived(msg);
}

// --- РЕАЛИЗАЦИЯ НОВОГО ОКНА КОНТАКТОВ ---
ContactsWindow::ContactsWindow(BRect frame, BWindow* owner)
    : DockedWindow(frame, B_TRANSLATE("Address book"), B_FLOATING_WINDOW_LOOK, B_NORMAL_WINDOW_FEEL, 
              B_NOT_RESIZABLE | B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS)
{
    fOwner = owner;
    
    // --- ИСПРАВЛЕНО: Вместо базового BListView используем наш умный ContactsListView ---
    fContactsList = new ContactsListView("contacts_list", this);
    // ----------------------------------------------------------------------------------
    
    BScrollView* scroll = new BScrollView("scroll", fContactsList, 0, false, true);
    
    BBox* box = new BBox("box");
    box->SetLabel(B_TRANSLATE("Contacts (~/people):"));
    BLayoutBuilder::Group<>(box, B_VERTICAL, 0)
        .SetInsets(10, 15, 10, 8)
        .Add(scroll);
        
    BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
        .SetInsets(8)
        .Add(box);
        
    PopulateList();
}

bool ContactsWindow::QuitRequested() {
    fOwner->PostMessage(MSG_CONTACTS_CLOSED);
    return true; 
}

// --- ОКНО "ИНФО": ЖУРНАЛ В СТИЛЕ ИНДИКАТОРА УРОВНЯ ---
static const int32 kInfoMaxChars  = 120000;   // больше - обрезаем начало
static const int32 kInfoKeepChars = 90000;

InfoWindow::InfoWindow(BRect frame, BMessenger owner, bool verbose, bool logToFile,
                       const std::deque<LogLine>& history)
    : DockedWindow(frame, B_TRANSLATE("Info"), B_FLOATING_WINDOW_LOOK, B_NORMAL_WINDOW_FEEL,
              B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS),
      fOwner(owner)
{
    fText = new BTextView("info_text");
    fText->MakeEditable(false);
    fText->MakeSelectable(true);
    fText->SetWordWrap(true);
    fText->SetViewColor(kInfoBack);
    fText->SetLowColor(kInfoBack);
    fText->SetFontAndColor(be_fixed_font, B_FONT_ALL, &kInfoText);
    fText->SetInsets(6, 4, 6, 4);

    fScroll = new BScrollView("info_scroll", fText, 0, false, true);
    fScroll->SetExplicitMinSize(BSize(300, 140));

    fVerbose = new BCheckBox("verbose", B_TRANSLATE("Verbose"), new BMessage(MSG_INFO_OPTIONS));
    fLogFile = new BCheckBox("logfile", B_TRANSLATE("Keep a log"), new BMessage(MSG_INFO_OPTIONS));
    fVerbose->SetValue(verbose ? B_CONTROL_ON : B_CONTROL_OFF);
    fLogFile->SetValue(logToFile ? B_CONTROL_ON : B_CONTROL_OFF);

    BBox* optionsBox = new BBox("info_options");
    optionsBox->SetLabel(B_TRANSLATE("Log settings"));
    BLayoutBuilder::Group<>(optionsBox, B_HORIZONTAL, 12)
        .SetInsets(10, 15, 10, 8)
        .AddGlue()
        .Add(fVerbose)
        .Add(fLogFile);

    BButton* hideButton = new BButton("info_hide", B_TRANSLATE("Hide"),
                                      new BMessage(B_QUIT_REQUESTED));

    BLayoutBuilder::Group<>(this, B_VERTICAL, 8)
        .SetInsets(8)
        .Add(optionsBox)
        .Add(fScroll, 1.0f)
        .AddGroup(B_HORIZONTAL, 0)
            .AddGlue()
            .Add(hideButton)
        .End();

    // уже накопленные строки (окно ещё не запущено - можно трогать без Lock)
    for (std::deque<LogLine>::const_iterator it = history.begin(); it != history.end(); ++it)
        _Append(it->level, it->text.String(), false);
    // прокрутить к концу, когда окно уже показано
    PostMessage(MSG_INFO_SCROLL);
}

bool InfoWindow::QuitRequested() {
    fOwner.SendMessage(MSG_INFO_CLOSED);
    return true;
}

void InfoWindow::_Append(int32 level, const char* line, bool scroll)
{
    BScrollBar* bar = fScroll->ScrollBar(B_VERTICAL);
    float lo = 0, hi = 0;
    if (bar)
        bar->GetRange(&lo, &hi);
    // пользователь уже прокрутил вверх - не дёргаем вид вниз
    bool follow = !bar || bar->Value() >= hi - 2.0f;

    int32 len = fText->TextLength();
    if (len > kInfoMaxChars) {
        int32 cut = len - kInfoKeepChars;
        const char* t = fText->Text();
        while (cut < len && t[cut] != '\n')
            cut++;
        fText->Delete(0, cut + 1);
    }

    text_run_array run;
    run.count = 1;
    run.runs[0].offset = 0;
    run.runs[0].font = *be_fixed_font;
    run.runs[0].color = (level == LOG_ERROR) ? kInfoWarn : kInfoText;

    BString s(line);
    s << "\n";
    fText->Insert(fText->TextLength(), s.String(), s.Length(), &run);

    if (scroll && follow)
        fText->ScrollToOffset(fText->TextLength());
}

void InfoWindow::MessageReceived(BMessage* msg)
{
    switch (msg->what) {
    case MSG_INFO_LINE: {
        int32 level = LOG_INFO;
        const char* line = nullptr;
        msg->FindInt32("level", &level);
        if (msg->FindString("line", &line) == B_OK && line)
            _Append(level, line);
        break;
    }
    case MSG_INFO_OPTIONS: {
        BMessage m(MSG_INFO_OPTIONS);
        m.AddBool("verbose", fVerbose->Value() == B_CONTROL_ON);
        m.AddBool("log", fLogFile->Value() == B_CONTROL_ON);
        fOwner.SendMessage(&m);
        break;
    }
    case MSG_INFO_SCROLL:
        fText->ScrollToOffset(fText->TextLength());
        break;
    case MSG_INFO_STATE: {
        bool b;
        if (msg->FindBool("verbose", &b) == B_OK)
            fVerbose->SetValue(b ? B_CONTROL_ON : B_CONTROL_OFF);
        if (msg->FindBool("log", &b) == B_OK)
            fLogFile->SetValue(b ? B_CONTROL_ON : B_CONTROL_OFF);
        break;
    }
    default:
        DockedWindow::MessageReceived(msg);
    }
}

// Конструктор главного окна софтфона
MainWindow::MainWindow()
    : BWindow(BRect(100, 100, 600, 440), "Haiku Softphone", B_TITLED_WINDOW, 0)
{
    SipSettings s = LoadSettings();
    fIsInboundCall = false;
    fContactsWindow = nullptr; 
    fInfoWindow = nullptr;
    fDialTab = nullptr;

    fRegistrarField = new BTextControl("registrar", nullptr, s.registrar.c_str(), nullptr);
    fAorField = new BTextControl("aor", nullptr, s.aor.c_str(), nullptr);
    fUserField = new BTextControl("user", nullptr, s.user.c_str(), nullptr);
    fPassField = new BTextControl("pass", nullptr, s.pass.c_str(), nullptr);

    fPassField->TextView()->HideTyping(true); 
    fSaveButton = new BButton("save", B_TRANSLATE("Save"), new BMessage(MSG_SAVE_SETTINGS));

    fDestField = new BTextControl("dest", B_TRANSLATE("Call to:"), "", new BMessage(MSG_DEST_ENTER));

    fBackspaceButton = new BButton("btn_bksp", "⌫", new BMessage(MSG_BACKSPACE_CLICKED));
    fBackspaceButton->SetExplicitMinSize(BSize(30, 24));
    fBackspaceButton->SetExplicitMaxSize(BSize(35, 24));

    fClearAllButton = new BButton("btn_cler", "X", new BMessage(MSG_CLEAR_CLICKED));
    fClearAllButton->SetExplicitMinSize(BSize(30, 24));
    fClearAllButton->SetExplicitMaxSize(BSize(35, 24));

    fCallActionField = new BButton("call_action", B_TRANSLATE("Waiting..."), new BMessage(MSG_CALL_ACTION));
    fCallActionField->SetEnabled(false); 

    fCancelButton = new BButton("cancel_action", B_TRANSLATE("Cancel"), new BMessage(MSG_CANCEL_ACTION));
    fCancelButton->SetEnabled(false);

    fContactsButton = new BButton("contacts_btn", ContactsLabel(false).String(), new BMessage(MSG_TOGGLE_CONTACTS));

    fQuitButton = new BButton("quit_btn", B_TRANSLATE("Quit"), new BMessage(B_QUIT_REQUESTED));
    fQuitButton->SetTarget(be_app);   // закрывает приложение целиком, как "Выход" в меню значка

    fInfoButton = new BButton("info_btn", B_TRANSLATE("Info"), new BMessage(MSG_INFO_TOGGLE));

    fRecButton = new IconButton("rec_btn", IconButton::ICON_RECORD, new BMessage(MSG_REC_CLICK));
    fRecButton->SetToolTip(B_TRANSLATE("Record the call"));
    fMuteButton = new IconButton("mute_btn", IconButton::ICON_MIC, new BMessage(MSG_MUTE_CLICK));
    fMuteButton->SetToolTip(B_TRANSLATE("Mute the microphone"));

    fVu = new VuMeterView();

    fHistoryList = new HistoryListView("history_list", BMessenger(this));
    fHistoryList->SetInvocationMessage(new BMessage(MSG_HISTORY_INVOKED));
    BScrollView* historyScroll = new BScrollView("history_scroll", fHistoryList, 0, false, true);
    historyScroll->SetExplicitMinSize(BSize(160, 140));
    historyScroll->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED));

    BView* dialPadView = new BView("dialpad", B_WILL_DRAW);
    auto padGrid = BLayoutBuilder::Grid<>(dialPadView, 5, 5);
    const char* labels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "0", "#"};

    for (int i = 0; i < 12; i++) {
        BMessage* msg = new BMessage(MSG_DIAL_PAD_CLICKED);
        msg->AddString("char", labels[i]);
        BButton* numButton = new BButton(labels[i], labels[i], msg);
        numButton->SetExplicitMinSize(BSize(40, 28));
        numButton->SetExplicitMaxSize(BSize(55, 28));
        padGrid.Add(numButton, i % 3, i / 3);
    }

    fTabView = new StatusTabView("tabview");

    // BBox с индикатором уровня громкости
    BBox* vuBox = new BBox("vubox");
    vuBox->SetLabel(""); 
    
    fVu->SetExplicitMinSize(BSize(28, 120)); 
    fVu->SetExplicitMaxSize(BSize(34, B_SIZE_UNLIMITED)); 
    vuBox->SetExplicitMaxSize(BSize(42, B_SIZE_UNLIMITED)); 
    
    BLayoutBuilder::Group<>(vuBox, B_VERTICAL, 0)
        .SetInsets(2, 2, 2, 2) // Микро-инсеты для аккуратности
        .Add(fVu);

    // Кнопки: две строки в рамке BBox (растягивается по ширине, по высоте нет).
    // Сетка из 6 столбцов: верхняя строка - 2 кнопки по 3 столбца,
    // нижняя - 3 кнопки по 2 столбца; обе строки одной ширины.
    BButton* rowButtons[] = { fCallActionField, fCancelButton, fInfoButton,
                              fContactsButton, fQuitButton };
    for (BButton* bt : rowButtons) {
        bt->SetExplicitMinSize(BSize(0, B_SIZE_UNSET));
        bt->SetExplicitPreferredSize(BSize(90, B_SIZE_UNSET));
        bt->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    }
    BBox* buttonBox = new BBox("buttonbox");
    BGridLayout* btnGrid = new BGridLayout(8, 8);
    buttonBox->SetLayout(btnGrid);
    btnGrid->SetInsets(8, 8, 8, 8);
    btnGrid->AddView(fCallActionField, 0, 0, 3, 1);
    btnGrid->AddView(fCancelButton, 3, 0, 3, 1);
    btnGrid->AddView(fInfoButton, 0, 1, 2, 1);
    btnGrid->AddView(fContactsButton, 2, 1, 2, 1);
    btnGrid->AddView(fQuitButton, 4, 1, 2, 1);
    for (int c = 0; c < 6; c++)
        btnGrid->SetColumnWeight(c, 1.0f);
    buttonBox->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED,
        btnGrid->PreferredSize().height));

    // Вторая рамка под цифровой клавиатурой: "Запись" и "Mute" в два ряда
    BBox* recBox = new BBox("recbox");
    BGroupLayout* recLayout = new BGroupLayout(B_VERTICAL, 8);
    recBox->SetLayout(recLayout);
    recLayout->SetInsets(8, 8, 8, 8);
    recLayout->AddView(fRecButton);
    recLayout->AddView(fMuteButton);
    // Полноценные кнопки: высота как у обычной кнопки, ширина рамки как у клавиатуры
    const float btnH = fCancelButton->PreferredSize().height;
    const float padW = dialPadView->PreferredSize().width;
    IconButton* iconBtns[] = { fRecButton, fMuteButton };
    for (IconButton* ib : iconBtns) {
        ib->SetExplicitMinSize(BSize(40, btnH));
        ib->SetExplicitPreferredSize(BSize(padW - 16, btnH));
        ib->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, btnH));
    }
    recBox->SetExplicitMinSize(BSize(padW, B_SIZE_UNSET));
    recBox->SetExplicitPreferredSize(BSize(padW, B_SIZE_UNSET));

    recBox->SetExplicitMaxSize(BSize(padW, B_SIZE_UNSET));

    // Три полосы, между ними горизонтальные линии (отступ 8 сверху и снизу
    // даёт интервал группы): поле номера / индикатор+история+клавиатура / кнопки
    BView* dialLeftView = new BView("dialLeftView", B_WILL_DRAW);
    BLayoutBuilder::Group<>(dialLeftView, B_VERTICAL, 8)
        .SetInsets(8)
        .AddGroup(B_HORIZONTAL, 5)
            .Add(fDestField, 1.0f)
            .Add(fBackspaceButton, 0.0f)
            .Add(fClearAllButton, 0.0f)
        .End()
        .Add(new BSeparatorView(B_HORIZONTAL), 0.0f)
        .AddGroup(B_HORIZONTAL, 8, 1.0f)
            .AddGroup(B_HORIZONTAL, 6, 1.0f)
                .Add(vuBox, 0.0f)
                .Add(historyScroll, 1.0f)
            .End()
            .AddGroup(B_VERTICAL, 0, 0.0f)
                .Add(dialPadView, 0.0f)
                .AddGlue()
            .End()
        .End()
        .Add(new BSeparatorView(B_HORIZONTAL), 0.0f)
        .AddGroup(B_HORIZONTAL, 8, 0.0f)
            .Add(buttonBox, 1.0f)
            .Add(recBox, 0.0f)
        .End();

    BView* settingsView = new BView("settingsView", B_WILL_DRAW);
    BBox* boxRegistrar = new BBox("box_reg"); boxRegistrar->SetLabel(B_TRANSLATE("SIP server:")); fRegistrarField->SetLabel(nullptr);
    BLayoutBuilder::Group<>(boxRegistrar, B_VERTICAL, 0).SetInsets(10, 15, 10, 10).Add(fRegistrarField);
    BBox* boxAor = new BBox("box_aor"); boxAor->SetLabel(B_TRANSLATE("Your address (AOR):")); fAorField->SetLabel(nullptr);
    BLayoutBuilder::Group<>(boxAor, B_VERTICAL, 0).SetInsets(10, 15, 10, 10).Add(fAorField);
    BBox* boxUser = new BBox("box_user"); boxUser->SetLabel(B_TRANSLATE("Login:")); fUserField->SetLabel(nullptr);
    BLayoutBuilder::Group<>(boxUser, B_VERTICAL, 0).SetInsets(10, 15, 10, 10).Add(fUserField);
    BBox* boxPass = new BBox("box_pass"); boxPass->SetLabel(B_TRANSLATE("Password:")); fPassField->SetLabel(nullptr);
    BLayoutBuilder::Group<>(boxPass, B_VERTICAL, 0).SetInsets(10, 15, 10, 10).Add(fPassField);

    BLayoutBuilder::Group<>(settingsView, B_VERTICAL, 8)
        .SetInsets(10)
        .Add(boxRegistrar).Add(boxAor).Add(boxUser).Add(boxPass)
        .AddGlue()
        .AddGroup(B_HORIZONTAL, 0).AddGlue().Add(fSaveButton).End();

    fDialTab = new StatusTab();
    fTabView->AddTab(dialLeftView, fDialTab);
    fDialTab->SetTitle(TabLabelFromAor(s.aor).String());
    fTabView->AddTab(settingsView); fTabView->TabAt(1)->SetLabel(B_TRANSLATE("Profile"));

    // Меню: "Настройки" (пока пустое) и "О приложении" -> "Справка"
    BMenuBar* menuBar = new BMenuBar("menubar");
    BMenu* settingsMenu = new BMenu(B_TRANSLATE("Settings"));
    {
        // Локаль: "По умолчанию", линия, языки (каждый на своём языке)
        fLocaleMenu = new BMenu(B_TRANSLATE("Locale"));
        const std::string current = LoadLanguage();
        BMessage* dm = new BMessage(MSG_SET_LANGUAGE);
        dm->AddString("code", "");
        BMenuItem* def = new BMenuItem(B_TRANSLATE("Default"), dm);
        def->SetMarked(current.empty());
        fLocaleMenu->AddItem(def);
        fLocaleMenu->AddSeparatorItem();
        static const char* const kLangs[][2] = {
            {"en", "English"}, {"ru", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9"},
            {"de", "Deutsch"}, {"fr", "Fran\xC3\xA7" "ais"}, {"es", "Espa\xC3\xB1ol"},
            {"it", "Italiano"},
            {"be", "\xD0\x91\xD0\xB5\xD0\xBB\xD0\xB0\xD1\x80\xD1\x83\xD1\x81\xD0\xBA\xD0\xB0\xD1\x8F"},
            {"eo", "Esperanto"}
        };
        for (const auto& l : kLangs) {
            BMessage* lm = new BMessage(MSG_SET_LANGUAGE);
            lm->AddString("code", l[0]);
            BMenuItem* it = new BMenuItem(l[1], lm);
            it->SetMarked(current == l[0]);
            fLocaleMenu->AddItem(it);
        }
        fLocaleMenu->SetRadioMode(true);
        settingsMenu->AddItem(fLocaleMenu);
        settingsMenu->AddItem(new BMenuItem(B_TRANSLATE("Audio"), new BMessage(MSG_SHOW_AUDIO)));
    }
    menuBar->AddItem(settingsMenu);
    BMenu* aboutMenu = new BMenu(B_TRANSLATE("About"));
    aboutMenu->AddItem(new BMenuItem(B_TRANSLATE("Help"), new BMessage(MSG_SHOW_HELP)));
    menuBar->AddItem(aboutMenu);

    // Меню закреплено сверху: высота фиксирована, вес 0
    menuBar->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, menuBar->PreferredSize().height));
    BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
        .Add(menuBar, 0.0f)
        .Add(fTabView, 1.0f);
    
    // Минимальная высота - по содержимому (линии и рамки добавили высоты):
    // не меньше того, что просит раскладка
    {
        float minH = 340;
        float need = GetLayout() ? GetLayout()->MinSize().height : 0;
        if (need > minH)
            minH = need;
        this->SetSizeLimits(500, 99999, minH, 99999);
        if (Bounds().Height() < minH)
            ResizeTo(Bounds().Width(), minH);
    }

    PostMessage(MSG_REFRESH_HISTORY);
    fDestField->MakeFocus(true);     // сразу можно набирать с клавиатуры

    fRing = new AudioRingBuffer(8000);
    fEngine = new SipEngine(BMessenger(this), fRing, s.registrar.c_str(), s.aor.c_str(), s.user.c_str(), s.pass.c_str());
    fEngine->SetVerbose(fVerbose);
    fEngine->Start();

    fIsInitializing = true; 
    _SetStatus(B_TRANSLATE("Syncing with the PBX..."));

    BMessage* startMsg = new BMessage(MSG_UNLOCK_CALL_BUTTON);
    new BMessageRunner(BMessenger(this), startMsg, 3000000, 1);
}

MainWindow::~MainWindow() {
    if (fContactsWindow) {
        fContactsWindow->Lock();
        fContactsWindow->Quit();
    }
    if (fInfoWindow) {
        fInfoWindow->Lock();
        fInfoWindow->Quit();
    }
}
bool MainWindow::QuitRequested() {
    // Приложение завершается (из лотка, из Deskbar и т.п.) - закрываемся.
    if (gAppQuitting)
        return true;
    // Крестик окна: если значок в Deskbar есть, просто прячем окно - звонки
    // продолжают приниматься, выйти можно из меню значка.
    if (TrayInstalled()) {
        Hide();
        return false;
    }
    be_app->PostMessage(B_QUIT_REQUESTED);
    return true;
}

void MainWindow::ShowAndActivate() {
    if (IsHidden())
        Show();
    if (IsMinimized())
        Minimize(false);
    SetWorkspaces(B_CURRENT_WORKSPACE);
    Activate(true);
}

void MainWindow::_Notify(const char* id, const char* title, const char* body,
                         int type, bigtime_t timeout) {
    BNotification n((notification_type)type);
    n.SetGroup("Haiku Softphone");
    n.SetMessageID(id);
    n.SetTitle(title);
    n.SetContent(body);
    // Клик по уведомлению запускает приложение с аргументом: уже работающая
    // копия (single launch) получает ArgvReceived() и показывает окно.
    n.SetOnClickApp(SOFTPHONE_SIGNATURE);
    n.AddOnClickArg("--show");
    n.Send(timeout);
}

DockedWindow* MainWindow::_Satellite(int32 id) const {
    if (id == DOCK_CONTACTS)
        return fContactsWindow;
    if (id == DOCK_INFO)
        return fInfoWindow;
    return nullptr;
}

// Левая граница следующего спутника: справа от главного окна и всех прилипших
float MainWindow::_NextDockX() const {
    float x = Frame().right + 8;
    for (size_t i = 0; i < fDockOrder.size(); i++) {
        DockedWindow* w = _Satellite(fDockOrder[i]);
        if (w)
            x += w->Frame().Width() + 1 + 8;
    }
    return x;
}

void MainWindow::_DockAdd(int32 id) {
    for (size_t i = 0; i < fDockOrder.size(); i++)
        if (fDockOrder[i] == id)
            return;
    fDockOrder.push_back(id);
}

void MainWindow::_DockRemove(int32 id) {
    for (size_t i = 0; i < fDockOrder.size(); i++) {
        if (fDockOrder[i] == id) {
            fDockOrder.erase(fDockOrder.begin() + i);
            break;
        }
    }
    _RepackDock();
}

// Ставит прилипшие спутники в ряд справа от главного окна (команды уходят
// сообщениями: каждое окно двигает себя само в своём потоке).
void MainWindow::_RepackDock() {
    BRect f = Frame();
    float x = f.right + 8;
    for (size_t i = 0; i < fDockOrder.size(); i++) {
        DockedWindow* w = _Satellite(fDockOrder[i]);
        if (!w)
            continue;
        BMessage m(MSG_DOCK_MOVE);
        m.AddPoint("where", BPoint(x, f.top));
        m.AddFloat("height", f.Height());     // высота - как у главного окна
        w->PostMessage(&m);
        x += w->Frame().Width() + 1 + 8;
    }
}

// Окно снова в фокусе: курсор возвращается в поле "Кому звонить"
// (если открыта вкладка звонков, а не "Профиль")
void MainWindow::WindowActivated(bool active) {
    BWindow::WindowActivated(active);
    if (active && fTabView && fDestField && fTabView->Selection() == 0)
        fDestField->MakeFocus(true);
}

void MainWindow::FrameMoved(BPoint origin) {
    BWindow::FrameMoved(origin);
    _RepackDock();
}

void MainWindow::FrameResized(float width, float height) {
    BWindow::FrameResized(width, height);
    _RepackDock();
}

// "О приложении" -> "Справка": открывает README.md из текущей папки
// (если там нет - из папки программы).
void MainWindow::_ShowHelp() {
    if (fHelpWindow) {
        if (fHelpWindow->IsHidden())
            fHelpWindow->Show();
        fHelpWindow->Activate();
        return;
    }
    BRect f = Frame();
    fHelpWindow = new HelpWindow(BRect(f.left + 30, f.top + 40, f.left + 560, f.top + 460),
                                 BMessenger(this));
    fHelpWindow->Show();
}

int32 MainWindow::_CurrentState() const {
    if (fIsInboundCall)
        return TRAY_RINGING;
    if (fInCall)
        return TRAY_IN_CALL;
    if (fRegError)
        return TRAY_ERROR;
    if (fRegistered)
        return TRAY_REGISTERED;
    return TRAY_OFFLINE;
}

// Обновляет значок в Deskbar, точку на вкладке и подсказку над ней
void MainWindow::_UpdateTray() {
    int32 state = _CurrentState();

    if (fDialTab && fTabView) {
        fDialTab->SetDot(DotColor(state));
        fTabView->SetTip(fLastStatus.String());
        fTabView->Invalidate();
    }

    BString tip(fDialTab ? fDialTab->Title() : "");
    if (tip.Length() > 0)
        tip << ": ";
    tip << fLastStatus;
    TraySetState(state, tip.String());
}

// Новое состояние: запоминаем как "последнее сообщение" и пишем в журнал
void MainWindow::_SetStatus(const char* text, int32 level) {
    fLastStatus = text ? text : "";
    if (fLastStatus.Length() > 0)
        _AddLog(level, fLastStatus.String());
    _UpdateTray();
}

void MainWindow::_AddLog(int32 level, const char* text) {
    time_t now = time(nullptr);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char tb[16];
    strftime(tb, sizeof(tb), "%H:%M:%S", &tmv);

    LogLine l;
    l.level = level;
    l.text << tb << "  " << text;

    fLog.push_back(l);
    while (fLog.size() > 1000)
        fLog.pop_front();

    if (fInfoWindow) {
        BMessage m(MSG_INFO_LINE);
        m.AddInt32("level", level);
        m.AddString("line", l.text.String());
        fInfoWindow->PostMessage(&m);
    }
    if (fLogToFile)
        _WriteLogFile(l.text.String(), level);
}

// Дописывает строку в файл журнала (по файлу на день).
void MainWindow::_WriteLogFile(const char* line, int32 level) {
    const off_t kMaxBytes = 5 * 1024 * 1024;
    if (fLogPath.IsEmpty())
        return;

    if (fLogBytes > kMaxBytes) {
        // файл разросся - останавливаемся и говорим об этом
        fLogToFile = false;
        if (fInfoWindow) {
            BMessage st(MSG_INFO_STATE);
            st.AddBool("log", false);
            fInfoWindow->PostMessage(&st);
        }
        _AddLog(LOG_ERROR, B_TRANSLATE("Log file is full, logging stopped"));
        return;
    }

    std::ofstream f(fLogPath.String(), std::ios::app);
    if (!f.is_open())
        return;
    BString out(line);
    out << (level == LOG_ERROR ? "  [!]" : "") << "\n";
    f << out.String();
    fLogBytes += out.Length();
}

// Включает/выключает запись журнала в файл
void MainWindow::_SetLogToFile(bool on) {
    if (on == fLogToFile)
        return;

    if (on) {
        BPath dir(SettingsDirPath().c_str(), "log");
        create_directory(dir.Path(), 0755);

        time_t now = time(nullptr);
        struct tm tmv;
        localtime_r(&now, &tmv);
        char name[48];
        strftime(name, sizeof(name), "softphone-%Y-%m-%d.log", &tmv);
        BPath file(dir.Path(), name);
        fLogPath = file.Path();

        struct stat st;
        fLogBytes = (stat(fLogPath.String(), &st) == 0) ? st.st_size : 0;

        fLogToFile = true;
        BString text(B_TRANSLATE("Logging to file: %file%"));
        text.ReplaceAll("%file%", fLogPath.String());
        _AddLog(LOG_INFO, text.String());     // попадает и в файл, и на экран
    } else {
        _AddLog(LOG_INFO, B_TRANSLATE("Logging stopped"));  // последняя строка в файл
        fLogToFile = false;
    }
}

void MainWindow::MessageReceived(BMessage *msg) {
    switch (msg->what) {
    case MSG_DIAL_PAD_CLICKED: {
        const char* character;
        if (msg->FindString("char", &character) == B_OK) {
            BString currentText(fDestField->Text());
            currentText << character;
            fDestField->SetText(currentText.String());
            fDestField->MakeFocus(true);
        }
        break;
    }

    case MSG_CALL_ACTION: {
        if (fIsInboundCall) {
            fCallStartTime = time(nullptr); 
            fRecFiles.clear();
            fWeAreCalling = false; 
            _Notify("softphone-call", B_TRANSLATE("Call in progress"),
                    fRemoteNumber.String(), B_INFORMATION_NOTIFICATION, 2000000);
            fEngine->AnswerIncoming();
            fCallActionField->SetEnabled(false);
            fCancelButton->SetEnabled(false);
            fIsInboundCall = false;
            _UpdateTray();
            break;
        }

        BString target(fDestField->Text());
        target.Trim();
        if (target.IsEmpty()) break;

        fRemoteNumber = target; 
        fWeAreCalling = true;

        if (target.FindFirst("sip:") == B_ERROR && target.FindFirst("@") == B_ERROR) {
            SipSettings s = LoadSettings();
            BString server(s.registrar.c_str());
            server.Trim();
            if (server.StartsWith("sip:")) {
                server.Remove(0, 4);
                server.Trim();
            }
            if (!server.IsEmpty()) {
                BString fullUri;
                fullUri << "sip:" << target << "@" << server;
                target = fullUri;
            }
        }
        fCallStartTime = time(nullptr);
        fRecFiles.clear();
        fEngine->Call(target.String());
        
        fCallActionField->SetEnabled(false);
        fCancelButton->SetLabel(B_TRANSLATE("Cancel"));
        fCancelButton->SetEnabled(true);
        break;
    }

    // Enter в поле "Кому звонить" -> дозвон. Поле шлёт сообщение и при потере
    // фокуса, поэтому реагируем, только пока курсор в нём; входящий звонок
    // клавишей Enter не принимаем (чтобы не ответить случайно).
    case MSG_DEST_ENTER:
        if (fDestField->TextView()->IsFocus() && !fIsInboundCall
            && fCallActionField->IsEnabled())
            PostMessage(MSG_CALL_ACTION);
        break;

    case MSG_CANCEL_ACTION: {
        if (fIsInboundCall) {
            _Notify("softphone-call", B_TRANSLATE("Call declined"),
                    fRemoteNumber.String(), B_INFORMATION_NOTIFICATION, 2000000);
            fEngine->RejectIncoming();
            fCallActionField->SetLabel(B_TRANSLATE("Call"));
            fCallActionField->SetEnabled(true);
            fCancelButton->SetEnabled(false);
            fIsInboundCall = false;
            _UpdateTray();
            break;
        }

        fEngine->Hangup();
        fInCall = false;
        _SetMuted(false);
        _UpdateTray();
        int duration = (int)(time(nullptr) - fCallStartTime);
        if (duration < 0 || fCallStartTime == 0) duration = 0;
        
        _LogCall(fRemoteNumber.String(), duration, !fWeAreCalling);
        fRecFiles.clear();
        
        fCallActionField->SetLabel(B_TRANSLATE("Call"));
        fCallActionField->SetEnabled(true);  
        fCancelButton->SetLabel(B_TRANSLATE("Cancel"));
        fCancelButton->SetEnabled(false);
        fDestField->MakeFocus(true);
        break;
    }

    // --- ОКНО АДРЕСНОЙ КНИГИ (спутник главного окна) ---
    case MSG_TOGGLE_CONTACTS: {
        if (!fContactsWindow) {
            BRect mainFrame = this->Frame();
            float left = _NextDockX();
            BRect contactsFrame(left, mainFrame.top, left + 260, mainFrame.bottom);

            fContactsWindow = new ContactsWindow(contactsFrame, this);
            fContactsWindow->SetDock(BMessenger(this), DOCK_CONTACTS);
            _DockAdd(DOCK_CONTACTS);
            fContactsWindow->Show();
            fContactsButton->SetLabel(ContactsLabel(true).String());
        } else {
            fContactsWindow->Lock();
            fContactsWindow->Quit();
            fContactsWindow = nullptr;
            _DockRemove(DOCK_CONTACTS);
            fContactsButton->SetLabel(ContactsLabel(false).String());
        }
        break;
    }

    // --- ОКНО "ИНФО" (ЖУРНАЛ, спутник главного окна) ---
    case MSG_INFO_TOGGLE: {
        if (!fInfoWindow) {
            BRect mainFrame = this->Frame();
            float left = _NextDockX();
            BRect infoFrame(left, mainFrame.top, left + 420, mainFrame.bottom);

            fInfoWindow = new InfoWindow(infoFrame, BMessenger(this), fVerbose,
                                         fLogToFile, fLog);
            fInfoWindow->SetDock(BMessenger(this), DOCK_INFO);
            _DockAdd(DOCK_INFO);
            fInfoWindow->Show();
        } else {
            fInfoWindow->Lock();
            fInfoWindow->Quit();
            fInfoWindow = nullptr;
            _DockRemove(DOCK_INFO);
        }
        break;
    }

    case MSG_INFO_CLOSED:
        fInfoWindow = nullptr;
        _DockRemove(DOCK_INFO);
        break;

    // Спутник сдвинули за рамку: отклеиваем, остальные смыкаются
    case MSG_SAT_DETACHED: {
        int32 id = -1;
        if (msg->FindInt32("id", &id) == B_OK)
            _DockRemove(id);
        break;
    }

    case MSG_SHOW_HELP:
        _ShowHelp();
        break;

    case MSG_INFO_OPTIONS: {
        bool b;
        if (msg->FindBool("verbose", &b) == B_OK)
            fVerbose = b;
            if (fEngine) fEngine->SetVerbose(b);
        if (msg->FindBool("log", &b) == B_OK)
            _SetLogToFile(b);
        break;
    }

    case MSG_CONTACTS_CLOSED: {
        fContactsWindow = nullptr;
        _DockRemove(DOCK_CONTACTS);
        fContactsButton->SetLabel(ContactsLabel(false).String());
        break;
    }
    // --- ВЫЗОВ КОНКРЕТНОГО НОМЕРА ИЗ ПЛАВАЮЩЕГО МЕНЮ КОНТАКТОВ ---
    case MSG_DIAL_WORK_PHONE:
    case MSG_DIAL_HOME_PHONE:
    case MSG_DIAL_CELL_PHONE: {
        const char* number;
        if (msg->FindString("number", &number) == B_OK) {
            fDestField->SetText(number);
            this->PostMessage(MSG_CALL_ACTION); // Эмулируем клик "Вызов"
        }
        break;
    }

    // --- ПЕРЕНАПРАВЛЕНИЕ ЗАПРОСА РЕДАКТИРОВАНИЯ В АКТИВНОЕ ОКНО КОНТАКТОВ ---
    case MSG_EDIT_CONTACT_FIELD: {
        if (fContactsWindow) {
            fContactsWindow->PostMessage(msg);
        }
        break;
    }

    // --- ИНТЕГРАЦИЯ С СИСТЕМНОЙ ПОЧТОЙ HAIKU MAIL ---
    case MSG_SEND_EMAIL: {
        const char* email;
        if (msg->FindString("email", &email) == B_OK) {
            BString cmd("Mail mailto:");
            cmd << email << " &";
            system(cmd.String()); 
        }
        break;
    }

    case MSG_SAVE_SETTINGS: {
        SipSettings s;
        s.registrar = fRegistrarField->Text(); s.aor = fAorField->Text();
        s.user = fUserField->Text(); s.pass = fPassField->Text();
        SaveSettings(s);
        fDialTab->SetTitle(TabLabelFromAor(s.aor).String());
        fTabView->Invalidate();

        delete fEngine;
        fEngine = new SipEngine(BMessenger(this), fRing, s.registrar.c_str(), s.aor.c_str(), s.user.c_str(), s.pass.c_str());
        fEngine->SetVerbose(fVerbose);
        fEngine->Start();

        fCallActionField->SetEnabled(true);
        fCancelButton->SetEnabled(false);
        _SetStatus(B_TRANSLATE("Settings saved, restarting..."));
        break;
    }

    case MSG_EVENT: {
        int32 code = 0;
        msg->FindInt32("code", &code);
        if (code == EV_VERBOSE_LINE) {      // подробная строка: только в журнал
            BString t = EventText(msg);
            if (t.Length() > 0)
                _AddLog(LOG_INFO, t.String());
            break;
        }
        BString text = EventText(msg);
        bool isError = IsErrorEvent(msg) || code == EV_RECORD_ERROR;
        bool quiet = false;
        if (code == EV_RECORD_STARTED) {
            const char* path = nullptr;
            if (msg->FindString("s1", &path) == B_OK && path) {
                BString name(path);
                int32 slash = name.FindLast('/');
                if (slash >= 0)
                    name.Remove(0, slash + 1);
                if (!fRecFiles.empty())
                    fRecFiles += ";";
                fRecFiles += name.String();
            }
            fRecording = true;
            fBlinkPhase = true;
            fRecButton->SetActive(true);
            if (!fBlinkRunner)
                fBlinkRunner = new BMessageRunner(BMessenger(this),
                                                  new BMessage(MSG_REC_BLINK), 500000);
        } else if (code == EV_RECORD_STOPPED) {
            _StopBlink();
        }
        if (code == EV_CALL_ESTABLISHED) {
            fCallActionField->SetLabel(B_TRANSLATE("Call"));
            fCallActionField->SetEnabled(false);
            fCancelButton->SetLabel(B_TRANSLATE("Cancel"));
            fCancelButton->SetEnabled(true);
            fInCall = true;
            _SetMuted(false);
        } else if (code == EV_REGISTER_REPLY) {
            int32 scode = 0;
            msg->FindInt32("n1", &scode);
            quiet = fRegistered && !fVerbose && scode >= 200 && scode < 300;
            fRegistered = (scode >= 200 && scode < 300);
            fRegError = !fRegistered;
        } else if (code == EV_REGISTER_ERROR || code == EV_STARTUP_ERROR) {
            fRegistered = false;
            fRegError = true;
        } else if (code == EV_REGISTERING) {
            fRegError = false;
        } else if (code == EV_CALL_ENDED || code == EV_SESSION_CLOSED
                   || code == EV_SESSION_CLOSED_ERR
                   || code == EV_SESSION_CLOSED_CODE) {
            fInCall = false;
            _SetMuted(false);
        }
        if (text.Length() > 0 && !quiet)
            _SetStatus(text.String(), isError ? LOG_ERROR : LOG_INFO);
        else
            _UpdateTray();
        break;
    }

    case MSG_LEVEL: {
        float level;
        if (msg->FindFloat("level", &level) == B_OK) {
            fVu->SetInputLevel(level); // Левая дорожка: только микрофон!
        }
        break;
    }

    // --- ЭТОТ CASE ДЛЯ НАУШНИКОВ ---
    case MSG_OUTPUT_LEVEL: {
        float level;
        if (msg->FindFloat("level", &level) == B_OK) {
            fVu->SetOutputLevel(level); // Правая дорожка: только входящий голос собеседника
        }
        break;
    }

    case MSG_INCOMING: {
        const char *from;
        if (msg->FindString("from", &from) == B_OK) {
            if (fIsInitializing) {
                fEngine->RejectIncoming(); 
                _SetStatus(B_TRANSLATE("Skipped a stale call (the line was busy)"));
                break; 
            }

            BString text(B_TRANSLATE("Incoming call from %from%"));
            text.ReplaceAll("%from%", from);
            _SetStatus(text.String());

            fRemoteNumber = from; 
            fRemoteNumber.ReplaceAll("sip:", ""); 
            int32 atIndex = fRemoteNumber.FindFirst("@");
            if (atIndex != B_ERROR) {
                fRemoteNumber.Truncate(atIndex); 
            }
        }
        
        fIsInboundCall = true;
        _Notify("softphone-call", B_TRANSLATE("Incoming call"),
                fRemoteNumber.String(), B_IMPORTANT_NOTIFICATION, 30000000);
        fCallActionField->SetLabel(B_TRANSLATE("Answer"));
        fCallActionField->SetEnabled(true);
        fCancelButton->SetLabel(B_TRANSLATE("Decline"));
        fCancelButton->SetEnabled(true);
        _UpdateTray();
        break;
    }
    case MSG_INCOMING_CLEARED: { 
        // Звонок прекратился, а мы ни ответили, ни отклонили - пропущенный
        if (fIsInboundCall)
            _Notify("softphone-call", B_TRANSLATE("Missed call"),
                    fRemoteNumber.String(), B_INFORMATION_NOTIFICATION, 15000000);
        fIsInboundCall = false;
        fInCall = false;
        _SetMuted(false);
        
        if (!fCallActionField->IsEnabled() || fCancelButton->IsEnabled()) {
            int duration = (int)(time(nullptr) - fCallStartTime);
            if (duration < 0 || fCallStartTime == 0) duration = 0;
            _LogCall(fRemoteNumber.String(), duration, !fWeAreCalling);
        fRecFiles.clear();
           
            fEngine->CloseAudio(); 
        }

        fCallActionField->SetLabel(B_TRANSLATE("Waiting...")); 
        fCallActionField->SetEnabled(false);       
        fCancelButton->SetLabel(B_TRANSLATE("Cancel"));
        fCancelButton->SetEnabled(false);

        BMessage* interMsg = new BMessage(MSG_UNLOCK_CALL_BUTTON);
        new BMessageRunner(BMessenger(this), interMsg, 2500000, 1);
        fDestField->SetText(""); 
        fDestField->MakeFocus(true);
        _UpdateTray();
        break;
    }

    // --- ЗНАЧОК В DESKBAR ---
    case MSG_TRAY_TOGGLE_WINDOW: {
        // Не смотрим на IsActive(): клик по значку/меню в Deskbar сам снимает
        // фокус с окна, и "скрыть" никогда бы не срабатывало.
        if (IsHidden() || IsMinimized())
            ShowAndActivate();
        else
            Hide();
        break;
    }

    case MSG_SHOW_WINDOW:
        ShowAndActivate();
        break;

    case MSG_TRAY_MENU: {
        BPoint where;
        if (msg->FindPoint("where", &where) != B_OK)
            break;
        BPopUpMenu* menu = new BPopUpMenu("tray", false, false);
        BMenuItem* toggle = new BMenuItem(
            IsHidden() ? B_TRANSLATE("Show window") : B_TRANSLATE("Hide window"),
            new BMessage(MSG_TRAY_TOGGLE_WINDOW));
        toggle->SetTarget(this);
        menu->AddItem(toggle);
        menu->AddSeparatorItem();
        BMenuItem* quit = new BMenuItem(B_TRANSLATE("Quit"),
                                        new BMessage(B_QUIT_REQUESTED));
        quit->SetTarget(be_app);
        menu->AddItem(quit);
        // асинхронно: меню само удалится, окно не блокируется
        menu->Go(where, true, true, true);
        break;
    }

    case MSG_BACKSPACE_CLICKED: {
        BString text(fDestField->Text());
        int32 len = text.Length();
        if (len > 0) {
            text.Truncate(len - 1);
            fDestField->SetText(text.String());
        }
        fDestField->MakeFocus(true); 
        break;
    }

    case MSG_CLEAR_CLICKED:
        fDestField->SetText("");
        fDestField->MakeFocus(true); 
        break;

    case MSG_UNLOCK_CALL_BUTTON:
        fIsInitializing = false; 
        fCallActionField->SetLabel(B_TRANSLATE("Call"));
        fCallActionField->SetEnabled(true); 
        _SetStatus(B_TRANSLATE("Ready"));
        break;

    case MSG_SET_LANGUAGE: {
        const char* code;
        if (msg->FindString("code", &code) != B_OK)
            break;
        if (LoadLanguage() == code)
            break;
        SaveLanguage(code);
        BAlert* alert = new BAlert(B_TRANSLATE("Language"),
            B_TRANSLATE("The language will change after the program restarts."),
            B_TRANSLATE("Later"), B_TRANSLATE("Restart"));
        alert->Go(new BInvoker(new BMessage(MSG_RESTART_ANSWER), BMessenger(this)));
        break;
    }

    case MSG_RESTART_ANSWER: {
        int32 which = 0;
        if (msg->FindInt32("which", &which) == B_OK && which == 1)
            _RestartApp();
        break;
    }

    case MSG_SHOW_AUDIO: {
        if (fAudioWindow) {
            if (fAudioWindow->IsHidden())
                fAudioWindow->Show();
            fAudioWindow->Activate();
            break;
        }
        BRect f = Frame();
        fAudioWindow = new AudioWindow(BRect(f.left + 30, f.top + 40, f.left + 430, f.top + 240),
                                       BMessenger(this));
        fAudioWindow->Show();
        break;
    }

    case MSG_AUDIO_CLOSED:
        fAudioWindow = nullptr;
        break;

    case MSG_HELP_CLOSED:
        fHelpWindow = nullptr;
        break;

    case MSG_HISTORY_RIGHT_CLICK: {
        BPoint where, screen;
        if (msg->FindPoint("where", &where) != B_OK
            || msg->FindPoint("screen", &screen) != B_OK)
            break;
        HistoryItem* item = dynamic_cast<HistoryItem*>(
            fHistoryList->ItemAt(fHistoryList->IndexOf(where)));
        if (!item)
            break;

        BString recPath;
        bool hasRec = false;
        if (item->RecFile().Length() > 0) {
            recPath << RecordingsDirPath().c_str() << "/" << item->RecFile();
            hasRec = BEntry(recPath.String()).Exists();
        }

        BPopUpMenu* menu = new BPopUpMenu("history_menu", false, false);
        BMessage* m = new BMessage(MSG_DIAL_WORK_PHONE);
        m->AddString("number", item->Number().String());
        menu->AddItem(new BMenuItem(B_TRANSLATE("Call back"), m));

        m = new BMessage(MSG_HIST_PLAY);
        m->AddString("file", recPath.String());
        BMenuItem* play = new BMenuItem(B_TRANSLATE("Listen to the recording"), m);
        play->SetEnabled(hasRec);
        menu->AddItem(play);

        m = new BMessage(MSG_HIST_COPY);
        m->AddString("number", item->Number().String());
        menu->AddItem(new BMenuItem(B_TRANSLATE("Copy number"), m));

        m = new BMessage(MSG_HIST_ADD);
        m->AddString("number", item->Number().String());
        menu->AddItem(new BMenuItem(B_TRANSLATE("Add to address book..."), m));

        m = new BMessage(MSG_HIST_SHOW);
        m->AddString("file", recPath.String());
        BMenuItem* show = new BMenuItem(B_TRANSLATE("Show in Tracker"), m);
        show->SetEnabled(hasRec);
        menu->AddItem(show);

        menu->SetTargetForItems(this);
        menu->Go(screen, true, true, true);     // асинхронно, меню удалится само
        break;
    }

    case MSG_HIST_PLAY: {
        const char* path;
        entry_ref ref;
        if (msg->FindString("file", &path) == B_OK
            && get_ref_for_path(path, &ref) == B_OK) {
            BNode node(path);
            BNodeInfo(&node).SetType("audio/x-wav");
            be_roster->Launch(&ref);         // системный проигрыватель для .wav
        }
        break;
    }

    case MSG_HIST_SHOW: {
        const char* path;
        if (msg->FindString("file", &path) == B_OK) {
            BEntry e(path), parent;
            entry_ref dirRef;
            if (e.GetParent(&parent) == B_OK && parent.GetRef(&dirRef) == B_OK) {
                BMessage open(B_REFS_RECEIVED);
                open.AddRef("refs", &dirRef);
                be_roster->Launch("application/x-vnd.Be-TRAK", &open);
            }
        }
        break;
    }

    case MSG_HIST_COPY: {
        const char* number;
        if (msg->FindString("number", &number) == B_OK) {
            BClipboard clip("application/x-vnd.Be-clipboard");
            if (clip.Lock()) {
                clip.Clear();
                BMessage* data = clip.Data();
                if (data) {
                    data->AddData("text/plain", B_MIME_TYPE, number, strlen(number));
                    clip.Commit();
                }
                clip.Unlock();
            }
        }
        break;
    }

    case MSG_HIST_ADD: {
        const char* number;
        if (msg->FindString("number", &number) == B_OK) {
            BRect f = Frame();
            NewContactDialog* dlg = new NewContactDialog(
                BRect(f.left + 40, f.top + 60, f.left + 340, f.top + 260),
                number, BMessenger(this));
            dlg->Show();
        }
        break;
    }

    case MSG_CONTACT_ADDED:
        if (fContactsWindow)
            fContactsWindow->PostMessage(MSG_CONTACTS_REFRESH);
        break;

    case MSG_REC_CLICK:
        if (!fInCall || !fEngine)
            break;                       // вне разговора кнопка ничего не делает
        if (fRecording)
            fEngine->StopRecording();
        else
            fEngine->StartRecording(fWeAreCalling ? "Out" : "In", fRemoteNumber.String());
        break;

    case MSG_MUTE_CLICK:
        if (!fInCall || !fEngine)
            break;
        _SetMuted(!fMuted);
        break;

    case MSG_REC_BLINK:
        fBlinkPhase = !fBlinkPhase;
        fRecButton->SetPhase(fBlinkPhase);
        break;

    // --- ОБРАБОТКА ДВОЙНОГО КЛИКА ПО ИСТОРИИ ЗВОНКОВ ---
    case MSG_HISTORY_INVOKED: {
        int32 index = fHistoryList->CurrentSelection();
        if (index < 0) break;

        BStringItem* item = (BStringItem*)fHistoryList->ItemAt(index);
        if (!item) break;

        BString fullText(item->Text());
        
        // Находим разделитель "|", после которого гарантированно начинается номер телефона
        int32 pipeIndex = fullText.FindFirst("|");
        if (pipeIndex != B_ERROR) {
            BString extractedNumber;
            // Копируем всё, что идет после "| "
            fullText.CopyInto(extractedNumber, pipeIndex + 2, fullText.Length() - (pipeIndex + 2));
            
            // Находим секундомер ⏱️, чтобы отрезать длительность и направление разговора
            int32 watchIndex = extractedNumber.FindFirst("⏱️");
            if (watchIndex != B_ERROR) {
                extractedNumber.Truncate(watchIndex);
            }
            
            extractedNumber.Trim(); // Чистим пробелы по краям
            
            if (!extractedNumber.IsEmpty()) {
                // 1. Подставляем чистый номер в поле ввода "Кому звонить"
                fDestField->SetText(extractedNumber.String());
                
                // 2. Эмулируем нажатие кнопки "Вызов" для мгновенного набора номера!
                this->PostMessage(MSG_CALL_ACTION);
            }
        }
        break;
    }

    case MSG_REFRESH_HISTORY:
        _PopulateHistoryList();
        break;
        
    default:
        BWindow::MessageReceived(msg);
    }
}

// Запускает новую копию через 3 с (старая успеет закрыться) и завершает эту
void MainWindow::_RestartApp()
{
    app_info ai;
    if (be_app->GetAppInfo(&ai) == B_OK) {
        BPath path(&ai.ref);
        BString cmd;
        cmd << "( sleep 3; \"" << path.Path() << "\" ) >/dev/null 2>&1 &";
        system(cmd.String());
    }
    be_app->PostMessage(B_QUIT_REQUESTED);
}

void MainWindow::_SetMuted(bool on)
{
    fMuted = on;
    if (fEngine)
        fEngine->SetMute(on);
    fMuteButton->SetActive(on);
}

void MainWindow::_StopBlink()
{
    fRecording = false;
    delete fBlinkRunner;
    fBlinkRunner = nullptr;
    fRecButton->SetActive(false);
}

void MainWindow::_LogCall(const char* number, int durationSeconds, bool isInbound) {
    std::ofstream file(HistoryFilePath().c_str(), std::ios::app);
    if (!file.is_open()) return;
    
    time_t now = time(nullptr);
    struct tm* tstruct = localtime(&now);
    char timeBuf[32];
    strftime(timeBuf, sizeof(timeBuf), "%d.%m.%y / %H:%M", tstruct);
    
    char durBuf[16];
    snprintf(durBuf, sizeof(durBuf), "%02d:%02d", durationSeconds / 60, durationSeconds % 60);
    
    file << "\"" << timeBuf << "\",\"" << number << "\",\"" << durBuf << "\",\"" 
         << (isInbound ? "IN" : "OUT") << "\",\"" << fRecFiles << "\"\n";
         
    file.close();
    PostMessage(MSG_REFRESH_HISTORY);
}

void MainWindow::_PopulateHistoryList() {
    while (BListItem* item = fHistoryList->RemoveItem((int32)0)) delete item;

    std::ifstream file(HistoryFilePath().c_str());
    if (!file.is_open()) return;

    std::string line;
    std::vector<BString> lines;

    while (std::getline(file, line)) {
        if (line.empty()) continue;
        BString cleanLine(line.c_str());
        cleanLine.ReplaceAll("\"", ""); 
        lines.push_back(cleanLine);
    }
    file.close();

    for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
        BString rawLine = *it;
        std::vector<BString> f;
        {
            int32 start = 0;
            for (;;) {
                int32 comma = rawLine.FindFirst(",", start);
                if (comma == B_ERROR) {
                    BString last;
                    rawLine.CopyInto(last, start, rawLine.Length() - start);
                    f.push_back(last);
                    break;
                }
                BString part;
                rawLine.CopyInto(part, start, comma - start);
                f.push_back(part);
                start = comma + 1;
            }
        }

        if (f.size() >= 4) {
            BString dateTime = f[0];
            BString number = f[1];
            BString duration = f[2];
            BString direction = f[3];
            direction.Trim();
            bool recorded = f.size() >= 5 && f[4].Trim().Length() > 0;

            // Переводим маркер направления звонка в текстовый вид
            BString dirLabel;
            if (direction == "IN")
                dirLabel = B_TRANSLATE("Incoming");
            else
                dirLabel = B_TRANSLATE("Outgoing");

            // --- ИСПРАВЛЕНО: Строка теперь начинается сразу со времени и номера ---
            BString formattedEntry;
            formattedEntry << dateTime << "  |  " << number;
            
            // Выравниваем ширину колонки, чтобы секундомер стоял ровно при ресайзе
            while (formattedEntry.Length() < 36) {
                formattedEntry << " ";
            }
            
            // Дописываем в самый конец сначала длительность, а затем маркер направления
            formattedEntry << "   ⏱️ " << duration << "   (" << dirLabel << ")";
            if (recorded)
                formattedEntry << "  R";
            
            BString recFile;
            if (recorded) {
                recFile = f[4];
                recFile.Trim();
                int32 semi = recFile.FindFirst(";");
                if (semi != B_ERROR)
                    recFile.Truncate(semi);       // одна запись на звонок
            }
            fHistoryList->AddItem(new HistoryItem(formattedEntry.String(),
                                                  number.String(), recFile.String()));
        } else {
            fHistoryList->AddItem(new BStringItem(rawLine.String()));
        }
    }
}

// --- МЕТОДЫ ОТДЕЛЬНОГО ОКНА CONTACTSWINDOW ---

void ContactsWindow::MessageReceived(BMessage* msg) {
    switch (msg->what) {
    case MSG_CONTACT_RIGHT_CLICK: {
        BPoint point;
        if (msg->FindPoint("where", &point) == B_OK) {
            _ShowContextMenu(point);
        }
        break;
    }
    
    case MSG_CONTACTS_REFRESH:
        PopulateList();
        break;

    // --- ИСПРАВЛЕНО: Теперь окно контактов ловит команду и открывает диалог! ---
    case MSG_EDIT_CONTACT_FIELD: {
        entry_ref ref;
        const char* attrName;
        const char* fieldTitle;
        if (msg->FindRef("ref", &ref) == B_OK &&
            msg->FindString("attr", &attrName) == B_OK &&
            msg->FindString("title", &fieldTitle) == B_OK) {
            _OpenEditDialog(ref, attrName, fieldTitle);
        }
        break;
    }
    // -------------------------------------------------------------------------
    
    default:
        DockedWindow::MessageReceived(msg);
    }
}


void ContactsWindow::PopulateList() {
    while (BListItem* item = fContactsList->RemoveItem((int32)0)) delete item;

    BDirectory dir("/boot/home/people");
    if (dir.InitCheck() != B_OK) {
        fContactsList->AddItem(new BStringItem(B_TRANSLATE("The ~/people folder was not found")));
        return;
    }

    BEntry entry;
    while (dir.GetNextEntry(&entry) == B_OK) {
        if (!entry.IsFile()) continue;

        BNode node(&entry);
        if (node.InitCheck() != B_OK) continue;

        char nameBuf[256] = {0};
        node.ReadAttr("META:name", B_STRING_TYPE, 0, nameBuf, sizeof(nameBuf) - 1);

        if (strlen(nameBuf) == 0) {
            entry.GetName(nameBuf);
        }

        entry_ref ref;
        entry.GetRef(&ref);
        fContactsList->AddItem(new ContactListItem(nameBuf, ref));
    }

    if (fContactsList->IsEmpty()) {
        fContactsList->AddItem(new BStringItem(B_TRANSLATE("There are no contacts in ~/people")));
    }
}

void ContactsWindow::_ShowContextMenu(BPoint point) {
    int32 index = fContactsList->IndexOf(point);
    if (index < 0) return;

    fContactsList->Select(index);

    ContactListItem* item = dynamic_cast<ContactListItem*>(fContactsList->ItemAt(index));
    if (!item) return;

    entry_ref ref = item->GetRef();
    BNode node(&ref);

    char workPhone[128] = {0}, homePhone[128] = {0}, cellPhone[128] = {0}, email[128] = {0};
    node.ReadAttr("META:wphone", B_STRING_TYPE, 0, workPhone, sizeof(workPhone) - 1);
    node.ReadAttr("META:hphone", B_STRING_TYPE, 0, homePhone, sizeof(homePhone) - 1);
    node.ReadAttr("META:mphone", B_STRING_TYPE, 0, cellPhone, sizeof(cellPhone) - 1);
    node.ReadAttr("META:email", B_STRING_TYPE, 0, email, sizeof(email) - 1);

    BPopUpMenu* menu = new BPopUpMenu("ContactMenu", false, false);

    if (strlen(workPhone) > 0) {
        BMessage* m = new BMessage(MSG_DIAL_WORK_PHONE); m->AddString("number", workPhone);
        BString label(" "); label << B_TRANSLATE("Work") << ": " << workPhone;
        menu->AddItem(new BMenuItem(label.String(), m));
    } else {
        BMessage* m = new BMessage(MSG_EDIT_CONTACT_FIELD); m->AddRef("ref", &ref); m->AddString("attr", "META:wphone"); m->AddString("title", B_TRANSLATE("Work phone"));
        menu->AddItem(new BMenuItem(B_TRANSLATE("+ Add work phone..."), m));
    }

    if (strlen(homePhone) > 0) {
        BMessage* m = new BMessage(MSG_DIAL_HOME_PHONE); m->AddString("number", homePhone);
        BString label(" "); label << B_TRANSLATE("Home") << ": " << homePhone;
        menu->AddItem(new BMenuItem(label.String(), m));
    } else {
        BMessage* m = new BMessage(MSG_EDIT_CONTACT_FIELD); m->AddRef("ref", &ref); m->AddString("attr", "META:hphone"); m->AddString("title", B_TRANSLATE("Home phone"));
        menu->AddItem(new BMenuItem(B_TRANSLATE("+ Add home phone..."), m));
    }

    if (strlen(cellPhone) > 0) {
        BMessage* m = new BMessage(MSG_DIAL_CELL_PHONE); m->AddString("number", cellPhone);
        BString label(" "); label << B_TRANSLATE("Cell") << ": " << cellPhone;
        menu->AddItem(new BMenuItem(label.String(), m));
    } else {
        BMessage* m = new BMessage(MSG_EDIT_CONTACT_FIELD); m->AddRef("ref", &ref); m->AddString("attr", "META:mphone"); m->AddString("title", B_TRANSLATE("Mobile phone"));
        menu->AddItem(new BMenuItem(B_TRANSLATE("+ Add mobile phone..."), m));
    }

    menu->AddSeparatorItem();

    if (strlen(email) > 0) {
        BMessage* m = new BMessage(MSG_SEND_EMAIL); m->AddString("email", email);
        BString label(" "); label << B_TRANSLATE("Mail") << ": " << email;
        menu->AddItem(new BMenuItem(label.String(), m));
    } else {
        BMessage* m = new BMessage(MSG_EDIT_CONTACT_FIELD); m->AddRef("ref", &ref); m->AddString("attr", "META:email"); m->AddString("title", "Email");
        menu->AddItem(new BMenuItem(B_TRANSLATE("+ Add email..."), m));
    }

    fContactsList->ConvertToScreen(&point);
    BMenuItem* selected = menu->Go(point);
    if (selected) {
        fOwner->PostMessage(selected->Message());
    }
    delete menu;
}


class ContactEditDialog : public BWindow {
public:
    ContactEditDialog(BRect frame, entry_ref ref, const char* attr, const char* title, ContactsWindow* parent)
        : BWindow(frame, title, B_MODAL_WINDOW, B_NOT_RESIZABLE | B_AUTO_UPDATE_SIZE_LIMITS),
          fRef(ref), fAttr(attr), fParent(parent)
    {
        fInput = new BTextControl("input", B_TRANSLATE("Enter the data:"), "", nullptr);
        BButton* cancel = new BButton("cancel", B_TRANSLATE("Cancel"), new BMessage(B_QUIT_REQUESTED));
        BButton* save = new BButton("save", B_TRANSLATE("Save"), new BMessage('save'));

        BLayoutBuilder::Group<>(this, B_VERTICAL, 10)
            .SetInsets(10)
            .Add(fInput)
            .AddGroup(B_HORIZONTAL, 10)
                .AddGlue()
                .Add(cancel)
                .Add(save)
            .End();
        
        fInput->MakeFocus(true);
    }

    void MessageReceived(BMessage* msg) override {
        if (msg->what == 'save') {
            BString text(fInput->Text());
            text.Trim();
            
            if (!text.IsEmpty()) {
                BNode node(&fRef);
                if (node.InitCheck() == B_OK) {
                    node.WriteAttr(fAttr.String(), B_STRING_TYPE, 0, text.String(), text.Length() + 1);
                }
            }

            // --- ИСПРАВЛЕНО: Безопасный вызов обновления списка в духе Haiku OS ---
            // Вместо опасного прямого fParent->PopulateList() мы отправляем 
            // родительскому окну контактов официальную асинхронную команду
            BMessage refreshMsg(MSG_TOGGLE_CONTACTS); 
            // Внутреннее имя команды не важно, главное использовать PostMessage:
            fParent->PostMessage(&refreshMsg);
            // ---------------------------------------------------------------------

            PostMessage(B_QUIT_REQUESTED); // Закрываем окошко ввода
        } else {
            BWindow::MessageReceived(msg);
        }
    }


private:
    entry_ref       fRef;
    BString         fAttr;
    BTextControl*   fInput;
    ContactsWindow* fParent;
};

void ContactsWindow::_OpenEditDialog(entry_ref ref, const char* attrName, const char* fieldTitle) {
    BRect dlgFrame(200, 200, 500, 300);
    ContactEditDialog* dlg = new ContactEditDialog(dlgFrame, ref, attrName, fieldTitle, this);
    dlg->Show();
}

SipEngine* MainWindow::GetEngine() { return fEngine; }
AudioRingBuffer* MainWindow::GetRing() { return fRing; }
