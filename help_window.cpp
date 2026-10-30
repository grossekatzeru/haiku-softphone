#include "help_window.h"

#include <Button.h>
#include <Catalog.h>
#include <Font.h>
#include <LayoutBuilder.h>
#include <ScrollView.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "HelpWindow"

HelpWindow::HelpWindow(BRect frame, BMessenger owner)
    : BWindow(frame, B_TRANSLATE("Help"), B_TITLED_WINDOW,
              B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS),
      fOwner(owner)
{
    BTextView* text = new BTextView("help_text");
    text->MakeEditable(false);
    text->MakeSelectable(true);
    text->SetWordWrap(true);
    text->SetInsets(10, 8, 10, 8);
    text->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    text->SetLowUIColor(B_PANEL_BACKGROUND_COLOR);

    // Название программы крупно
    BFont big(be_bold_font);
    big.SetSize(be_bold_font->Size() * 1.5f);
    text->SetFontAndColor(&big);
    text->Insert("Haiku Softphone\n");
    BFont plain(be_plain_font);
    int32 end = text->TextLength();
    text->SetFontAndColor(end, end, &plain);
    _Add(text, B_TRANSLATE("Beta version"), false);

    _Add(text, B_TRANSLATE("About the program"), true);
    _Add(text, B_TRANSLATE("A SIP softphone for Haiku OS. It registers on a SIP server (for example Asterisk or FreePBX), makes and receives calls, records conversations and improves the sound with plugins."), false);

    _Add(text, B_TRANSLATE("Audio and codecs"), true);
    _Add(text, B_TRANSLATE("Codec: G.711 µ-law (PCMU), 8 kHz, mono. G.711 A-law (PCMA) is also accepted when receiving. There is no encryption (SRTP/TLS)."), false);

    _Add(text, B_TRANSLATE("Plugins"), true);
    _Add(text, B_TRANSLATE("Sound filters work separately on the microphone and on the headphones. Choose and tune them in Settings → Audio."), false);

    _Add(text, B_TRANSLATE("SIP library"), true);
    _Add(text, B_TRANSLATE("SIP, SDP and RTP are handled by libre (re) by Alfred E. Heggestad (Creytiv.com) and contributors, now developed in the baresip project: https://github.com/baresip/re (BSD 3-Clause license)."), false);

    _Add(text, B_TRANSLATE("License"), true);
    _Add(text, B_TRANSLATE("Haiku Softphone is free software under the MIT license."), false);
    _Add(text, "Copyright \xC2\xA9 2026 Stanislav Korobov", false);

    _Add(text, B_TRANSLATE("Made with AI"), true);
    _Add(text, B_TRANSLATE("This program was created with the help of Claude, an AI assistant by Anthropic."), false);

    BScrollView* scroll = new BScrollView("help_scroll", text, 0, false, true);
    scroll->SetExplicitMinSize(BSize(460, 280));
    BButton* close = new BButton("close", B_TRANSLATE("Close"), new BMessage(B_QUIT_REQUESTED));

    BLayoutBuilder::Group<>(this, B_VERTICAL, 8)
        .SetInsets(10)
        .Add(scroll)
        .AddGroup(B_HORIZONTAL)
            .AddGlue()
            .Add(close)
        .End();
}

// Абзац; заголовок выделяется жирным и отбивается пустой строкой сверху
void HelpWindow::_Add(BTextView* view, const char* text, bool heading)
{
    BFont font(heading ? be_bold_font : be_plain_font);
    if (heading)
        view->Insert("\n");
    int32 start = view->TextLength();
    view->Insert(text);
    view->Insert("\n");
    view->SetFontAndColor(start, view->TextLength(), &font);
}

bool HelpWindow::QuitRequested()
{
    fOwner.SendMessage(MSG_HELP_CLOSED);
    return true;
}
