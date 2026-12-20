#include "pages/mods/ModsPage.h"

#include <windows.h>

#include <algorithm>

#include "entities/game/Game.h"
#include "features/mods/Mods.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/shell/Shell.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/chrome/Scroll.h"
#include "widgets/question/Preflight.h"
#include "widgets/question/Question.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

// The other mods of the game, those that clash with SA:Together in gold with the reason beside them
class Mods : public ui::Page {
public:
    Mods() { Read(); }
    bool Modal() const override { return m_ask.Open(); }
    uint64_t FrameAt() const override { return m_scroll.FrameAt(); }

    void Frame(ui::Ui& ui) override {
        ui.Mute(m_ask.Open(), m_ask.Under());
        Content(ui);
        ui.Mute(false);
        m_ask.Frame(ui);
    }

private:
    void Content(ui::Ui& ui) {
        auto& g = ui.g;
        widgets::Screen(ui, TR(L"Моды", L"Mods"), Pic::Back6, TR(L"Enter или щелчок - включить или выключить", L"Return or click - turn on or off"));
        const int count = (int)m_items.size();
        const float w = ui.W - 384 - 60, row = ui.ItemHeight();
        if (!count)
            g.Wrapped(style::kBody, 90, 142, w - 120, TR(L"Других модов в этой папке нет.", L"There are no other mods in this folder."), colour::kDim);
        if (int at = ui.Focus(); at < count) m_shown = at;

        int toggle = -1;
        m_scroll.Begin(ui, {0, 128, 30 + w, ui.H - 224 - 128}, count, row);
        bool clash = false;
        for (int i = 0; i < count; ++i) {
            const mods::Item& m = m_items[i];
            bool bad = m.enabled && m.conflict != mods::Conflict::None;
            clash |= bad;
            if (widgets::FileRow(ui, m.file, m.enabled ? TR(L"Включён", L"Turned on") : TR(L"Выключен", L"Turned off"), 30, m_scroll.Y(i), w, bad ? colour::kGold : 0,
                                 m_scroll.Seen(i)))
                toggle = i;
        }
        m_scroll.End(ui);
        float under = count ? Details(ui, m_items[m_shown], ui.W - 384, 304) : 0;
        if (clash && ui.Link(TR(L"Выключить мешающие", L"Turn off the clashing"), ui.W - 384, under + 14)) {
            Say(widgets::DisableConflictsHere());
            Read();
            ui.Again();
            return;
        }
        if (count && ui.In().key == VK_DELETE) Delete(m_shown);

        if (!m_message.empty()) g.Text(style::kBody, 90, ui.H - 208, widgets::Fit(ui, style::kBody, m_message, w - 60), m_colour);
        float x = 30;
        const float y = ui.H - 180;
        if (widgets::Next(ui, TR(L"Добавить", L"Add"), x, y)) Add();
        if (widgets::Next(ui, TR(L"Удалить", L"Delete"), x, y, count > 0)) Delete(m_shown);
        if (widgets::Next(ui, TR(L"Открыть папку", L"Open the folder"), x, y)) shell::Open(game::CurrentDir());
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
        if (toggle >= 0) {
            DWORD error = 0;
            const mods::Item m = m_items[toggle];
            bool done = !game::Running(game::CurrentDir()) && mods::SetEnabled(m, !m.enabled, error);
            Say(done ? L"" : Failed());
            Read();
            ui.Again();
        }
    }

    // returns where it ends
    float Details(ui::Ui& ui, const mods::Item& m, float x, float y) {
        auto& g = ui.g;
        const float w = ui.W - 40 - x;
        g.Text(style::kInput, x, y, g.Fit(style::kInput, m.file, w), colour::kSelected);  // whole: the list cuts a long one
        y += g.LineHeight(style::kInput) + 2;
        y += g.Wrapped(style::kBody, x, y, w, m.folder.empty() ? std::wstring(TR(L"В папке игры", L"In the game folder")) : m.folder, colour::kGray) + 14;
        if (m.conflict == mods::Conflict::None) return y;
        y += g.Wrapped(style::kLabel, x, y, w, mods::Label(m.conflict), colour::kGold);
        return y + g.Wrapped(style::kBody, x, y, w, mods::Reason(m.conflict), colour::kGray);
    }

    void Read() {
        m_items = mods::List();
        if (m_shown >= (int)m_items.size()) m_shown = std::max(0, (int)m_items.size() - 1);
    }

    static std::wstring Failed() { return TR(L"Не получилось. Закройте игру и попробуйте ещё раз.", L"It did not work. Close the game and try again."); }
    void Say(std::wstring error) { m_message = std::move(error), m_colour = colour::kError; }

    void Add() {
        std::vector<std::wstring> files = shell::PickFiles(TR(L"Моды (.asi, .cs, .cleo)", L"Mods (.asi, .cs, .cleo)"), L"*.asi;*.cs;*.cleo");
        if (files.empty()) return;
        if (game::Running(game::CurrentDir())) return Say(Failed());
        DWORD error = 0;
        std::wstring failed;
        int added = mods::Add(files, error, failed);
        if (error) Say(Failed());
        else m_message = TR(L"Добавлено модов: ", L"Mods added: ") + std::to_wstring(added) + L".", m_colour = colour::kSelected;
        Read();
    }

    void Delete(int index) {
        const mods::Item m = m_items[index];
        m_ask.Ask(m.file, TR(L"Удалить этот мод? Его файл попадёт в корзину. Можно просто выключить его.",
                             L"Delete this mod? Its file goes to the recycle bin. You can also just turn it off."),
                  {TR(L"Удалить", L"Delete"), TR(L"Отмена", L"Cancel")},
                  [this, m](int answer) {
                      DWORD error = 0;
                      if (answer != 0) return;
                      bool done = !game::Running(game::CurrentDir()) && mods::Remove(m, error);
                      Say(done ? L"" : Failed());
                      Read();
                  }, 1);
    }

    std::vector<mods::Item> m_items;
    int m_shown = 0;
    widgets::Scroll m_scroll;
    widgets::Question m_ask;
    std::wstring m_message;
    Colour m_colour = colour::kError;
};

}  // namespace

std::unique_ptr<ui::Page> MakeMods() { return std::make_unique<Mods>(); }

}  // namespace coop::launcher::pages
