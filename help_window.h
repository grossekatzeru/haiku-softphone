/**
 * @file help_window.h  Окно "Справка": что это за программа, кодеки, плагины,
 * на чём построен SIP, лицензия. Текст переводится (B_TRANSLATE).
 */
#pragma once

#include <Window.h>
#include <Messenger.h>
#include <TextView.h>

enum { MSG_HELP_CLOSED = 'hlcl' };   // окно закрыто (окно -> главное)

class HelpWindow : public BWindow {
public:
    HelpWindow(BRect frame, BMessenger owner);
    bool QuitRequested() override;

private:
    void _Add(BTextView* view, const char* text, bool heading);
    BMessenger fOwner;
};
