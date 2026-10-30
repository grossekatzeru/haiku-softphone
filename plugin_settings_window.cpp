#include "plugin_settings_window.h"

#include <Button.h>
#include <Catalog.h>
#include <CheckBox.h>
#include <Font.h>
#include <GridLayout.h>
#include <GroupLayout.h>
#include <GroupView.h>
#include <LayoutBuilder.h>
#include <SpaceLayoutItem.h>
#include <StringView.h>

#include <cmath>
#include <cstdio>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "PluginSettings"

namespace {

bool IsSwitch(const PluginParamInfo& p)
{
    return p.min == 0 && p.max == 1 && p.step == 1;
}

// Шаг ползунка: свой или 1/200 диапазона, если "плавно"
double UnitOf(const PluginParamInfo& p)
{
    return p.step > 0 ? p.step : (p.max - p.min) / 200.0;
}

int32 PosOf(const PluginParamInfo& p, double v)
{
    double u = UnitOf(p);
    return u > 0 ? (int32)floor((v - p.min) / u + 0.5) : 0;
}

}

// Ползунок, показывающий в подписи "ключ: значение"
class PluginSettingsWindow::ParamSlider : public BSlider {
public:
    ParamSlider(const PluginParamInfo& p, BMessage* msg)
        : BSlider("param", p.key.c_str(), msg, 0, 1, B_HORIZONTAL, B_BLOCK_THUMB),
          fInfo(p)
    {
        int32 n = PosOf(p, p.max);
        if (n < 1) n = 1;
        SetLimitLabels(Fmt(p.min).c_str(), Fmt(p.max).c_str());
        SetLimits(0, n);
        SetValue(0);
    }

    const char* UpdateText() const override
    {
        double v = fInfo.min + Value() * UnitOf(fInfo);
        if (v > fInfo.max) v = fInfo.max;
        snprintf(fText, sizeof(fText), "%s = %g", fInfo.key.c_str(), v);
        return fText;
    }

    double Real() const
    {
        double v = fInfo.min + Value() * UnitOf(fInfo);
        return v > fInfo.max ? fInfo.max : v;
    }

private:
    static std::string Fmt(double v)
    {
        char b[32];
        snprintf(b, sizeof(b), "%g", v);
        return b;
    }
    PluginParamInfo fInfo;
    mutable char fText[96];
};

PluginSettingsWindow::PluginSettingsWindow(BRect frame, const std::string& soPath,
                                           const std::string& confPath)
    : BWindow(frame, B_TRANSLATE("Plugin settings"), B_TITLED_WINDOW,
              B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS),
      fConf(confPath)
{
    std::string name, err;
    ReadPluginParams(soPath, fParams, name, err);
    fTitle = "Haiku Softphone, " + (name.empty() ? std::string("plugin") : name);
    SetTitle((std::string(B_TRANSLATE("Plugin settings")) + ": " + name).c_str());

    BGroupLayout* root = new BGroupLayout(B_VERTICAL, 10);
    SetLayout(root);
    root->SetInsets(12);

    if (fParams.empty()) {
        root->AddView(new BStringView("none",
            err.empty() ? B_TRANSLATE("This plugin has no adjustable parameters")
                        : err.c_str()));
    } else {
        fValues = ReadPluginValues(fConf, fParams);
        // конфига нет - создаём сразу, со значениями по умолчанию
        FILE* probe = fopen(fConf.c_str(), "r");
        if (probe)
            fclose(probe);
        else
            WritePluginConfig(fConf, fTitle, fParams, fValues);

        const int cols = fParams.size() > 6 ? 2 : 1;
        BGridLayout* grid = new BGridLayout(16, 10);
        root->AddItem(grid);

        BFont small(be_plain_font);
        small.SetSize(small.Size() * 0.85f);

        for (size_t i = 0; i < fParams.size(); ++i) {
            const PluginParamInfo& p = fParams[i];
            BView* control;
            if (IsSwitch(p)) {
                BMessage* m = new BMessage(MSG_PS_CHECK);
                m->AddInt32("idx", (int32)i);
                BCheckBox* cb = new BCheckBox("param", p.key.c_str(), m);
                cb->SetValue(fValues[i] >= 0.5 ? B_CONTROL_ON : B_CONTROL_OFF);
                control = cb;
            } else {
                BMessage* m = new BMessage(MSG_PS_SLIDER);
                m->AddInt32("idx", (int32)i);
                ParamSlider* s = new ParamSlider(p, m);
                s->SetValue(PosOf(p, fValues[i]));
                s->SetModificationMessage(new BMessage(*m));
                s->SetExplicitMinSize(BSize(240, B_SIZE_UNSET));
                control = s;
            }
            control->SetToolTip(p.comment.c_str());
            fControls.push_back(control);

            BStringView* hint = new BStringView("hint", p.comment.c_str());
            hint->SetFont(&small);
            hint->SetHighUIColor(B_PANEL_TEXT_COLOR, B_DARKEN_2_TINT);
            hint->SetExplicitMinSize(BSize(0, B_SIZE_UNSET));   // длинный текст обрезается

            BGroupView* cell = new BGroupView(B_VERTICAL, 2);
            cell->GroupLayout()->AddView(control);
            cell->GroupLayout()->AddView(hint);
            int row = (int)i / cols, col = (int)i % cols;
            if (cols == 2) {            // колонки заполняются сверху вниз
                int half = (int)(fParams.size() + 1) / 2;
                row = (int)i % half;
                col = (int)i / half;
            }
            grid->AddView(cell, col, row);
        }
    }

    BButton* save = new BButton("save", B_TRANSLATE("Save"), new BMessage(MSG_PS_SAVE));
    BButton* reset = new BButton("reset", B_TRANSLATE("Reset"), new BMessage(MSG_PS_RESET));
    BButton* close = new BButton("close", B_TRANSLATE("Close"), new BMessage(B_QUIT_REQUESTED));
    reset->SetEnabled(!fParams.empty());
    save->SetEnabled(!fParams.empty());
    BGroupView* buttons = new BGroupView(B_HORIZONTAL, 8);
    buttons->GroupLayout()->AddView(new BStringView("note",
        B_TRANSLATE("Changes apply from the next call")));
    buttons->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
    buttons->GroupLayout()->AddView(reset);
    buttons->GroupLayout()->AddView(save);
    buttons->GroupLayout()->AddView(close);
    root->AddView(buttons);
}

// значение fValues[idx] -> элемент управления
void PluginSettingsWindow::_FromValue(int idx)
{
    if (idx < 0 || idx >= (int)fControls.size())
        return;
    if (BCheckBox* cb = dynamic_cast<BCheckBox*>(fControls[idx]))
        cb->SetValue(fValues[idx] >= 0.5 ? B_CONTROL_ON : B_CONTROL_OFF);
    else if (BSlider* s = dynamic_cast<BSlider*>(fControls[idx]))
        s->SetValue(PosOf(fParams[idx], fValues[idx]));
}

void PluginSettingsWindow::MessageReceived(BMessage* msg)
{
    switch (msg->what) {
    case MSG_PS_SLIDER:
    case MSG_PS_CHECK: {
        int32 idx;
        if (msg->FindInt32("idx", &idx) != B_OK || idx < 0 || idx >= (int32)fParams.size())
            break;
        if (msg->what == MSG_PS_CHECK) {
            BCheckBox* cb = dynamic_cast<BCheckBox*>(fControls[idx]);
            if (cb)
                fValues[idx] = cb->Value() == B_CONTROL_ON ? 1 : 0;
        } else if (ParamSlider* s = dynamic_cast<ParamSlider*>(fControls[idx])) {
            fValues[idx] = s->Real();
        }
        break;
    }
    case MSG_PS_RESET:
        for (size_t i = 0; i < fParams.size(); ++i) {
            fValues[i] = fParams[i].def;
            _FromValue((int)i);
        }
        break;
    case MSG_PS_SAVE:
        WritePluginConfig(fConf, fTitle, fParams, fValues);
        break;
    default:
        BWindow::MessageReceived(msg);
    }
}
