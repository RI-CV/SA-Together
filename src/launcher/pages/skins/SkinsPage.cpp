#include "pages/skins/SkinsPage.h"

#include <windows.h>

#include <algorithm>

#include "entities/art/Art.h"
#include "entities/game/Game.h"
#include "features/skins/Skins.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/shell/Shell.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/chrome/Scroll.h"
#include "widgets/model-view/ModelView.h"
#include "widgets/question/Question.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

// The player's own skins, the one under the cursor standing on the right as in the game's wardrobe
class Skins : public ui::Page {
public:
    Skins() { Read(); }
    bool Busy() const override { return m_model.Busy(); }
    bool Modal() const override { return m_ask.Open(); }
    uint64_t FrameAt() const override {
        uint64_t a = m_scroll.FrameAt(), b = m_model.FrameAt();
        return !a ? b : !b ? a : std::min(a, b);
    }

    void Frame(ui::Ui& ui) override {
        ui.Mute(m_ask.Open(), m_ask.Under());
        Content(ui);
        ui.Mute(false);
        m_ask.Frame(ui);
    }

private:
    void Content(ui::Ui& ui) {
        auto& g = ui.g;
        g.Picture(art::Stage(), ui.W - 500, 0, 500, ui.H - 180);  // Grove Street, the model stands on its ground
        widgets::Title(ui, L"Skins");
        const ui::Rect stage{ui.W - 500, 110, 470, ui.H - 304};  // above the line of actions
        const int count = (int)m_items.size();
        const float w = std::min(760.0f, stage.x - 40), row = ui.ItemHeight();
        if (!count)
            g.Wrapped(style::kBody, 90, 142, w - 120,
                      TR(L"Своих скинов пока нет. Добавьте файлы .dff и .txd с одинаковым именем. В игре они появятся в окне F4.",
                         L"No skins of yours yet. Add a .dff and a .txd of the same name. In the game they are in the F4 window."),
                      colour::kDim);
        if (int at = ui.Focus(); at < count) m_shown = at;
        if (m_shown < count) m_model.Show(skins::PathOf(m_items[m_shown], L".dff"), skins::PathOf(m_items[m_shown], L".txd"));
        else m_model.Clear();
        m_model.Frame(ui, stage);

        int toggle = -1;
        m_scroll.Begin(ui, {0, 128, 30 + w, ui.H - 224 - 128}, count, row, !ui.Over(stage));
        for (int i = 0; i < count; ++i) {
            const skins::Item& s = m_items[i];
            std::wstring value = !s.complete ? TR(L"Нет .txd", L"No .txd") : s.enabled ? TR(L"Включён", L"Turned on") : TR(L"Выключен", L"Turned off");
            int change = widgets::FileRow(ui, s.name, value, 30, m_scroll.Y(i), w, s.complete ? 0 : colour::kError, m_scroll.Seen(i));
            if (change == 2) toggle = i;
            else if (change) m_model.Turn((float)change * 0.4f);
        }
        m_scroll.End(ui);
        if (count && ui.In().key == VK_DELETE) Delete(m_shown);

        if (!m_message.empty()) g.Text(style::kBody, 90, ui.H - 208, widgets::Fit(ui, style::kBody, m_message, stage.x - 110), m_colour);
        float x = 30;
        const float y = ui.H - 180;
        if (widgets::Next(ui, TR(L"Добавить", L"Add"), x, y))
            Added(skins::AddFiles(shell::PickFiles(TR(L"Скины (.dff и .txd)", L"Skins (.dff and .txd)"), L"*.dff;*.txd")));
        if (widgets::Next(ui, TR(L"Добавить папку", L"Add a folder"), x, y)) {
            std::wstring dir = shell::PickFolder();
            if (!dir.empty()) Added(skins::AddFolder(dir));
        }
        if (widgets::Next(ui, TR(L"Удалить", L"Delete"), x, y, count > 0)) Delete(m_shown);
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
        ui.hint = TR(L"Enter - вкл или выкл, стрелки или мышь - повернуть", L"Return - on or off, arrows or mouse - turn");
        if (toggle >= 0) {
            DWORD error = 0;
            const skins::Item s = m_items[toggle];
            if (skins::SetEnabled(s, !s.enabled, error)) m_message.clear();
            else Failed();
            Read();
            ui.Again();
        }
    }

    void Read() {
        m_items = skins::List();
        if (m_shown >= (int)m_items.size()) m_shown = std::max(0, (int)m_items.size() - 1);
    }

    void Failed() { m_message = TR(L"Не получилось. Закройте игру и попробуйте ещё раз.", L"It did not work. Close the game and try again."), m_colour = colour::kError; }

    void Added(const skins::AddResult& r) {
        if (!r.added && r.missingTxd.empty() && !r.error) return;  // nothing was picked
        Read();
        m_colour = colour::kSelected;
        m_message = TR(L"Добавлено скинов: ", L"Skins added: ") + std::to_wstring(r.added) + L".";
        if (!r.missingTxd.empty()) {
            m_message += TR(L" Без .txd не добавлены: ", L" Not added without a .txd: ");
            for (size_t i = 0; i < r.missingTxd.size(); ++i) m_message += (i ? L", " : L"") + r.missingTxd[i];
            m_colour = colour::kError;
        }
        if (r.error) Failed();
    }

    void Delete(int index) {
        const skins::Item s = m_items[index];
        m_ask.Ask(s.name, TR(L"Удалить этот скин? Его файлы попадут в корзину.", L"Delete this skin? Its files go to the recycle bin."),
                  {TR(L"Удалить", L"Delete"), TR(L"Отмена", L"Cancel")},
                  [this, s](int answer) {
                      DWORD error = 0;
                      if (answer != 0) return;
                      if (skins::Remove(s, error)) m_message.clear();
                      else Failed();
                      Read();
                  }, 1);
    }

    std::vector<skins::Item> m_items;
    int m_shown = 0;
    widgets::Scroll m_scroll;
    widgets::ModelView m_model;
    widgets::Question m_ask;
    std::wstring m_message;
    Colour m_colour = colour::kSelected;
};

}  // namespace

std::unique_ptr<ui::Page> MakeSkins() { return std::make_unique<Skins>(); }

}  // namespace coop::launcher::pages
