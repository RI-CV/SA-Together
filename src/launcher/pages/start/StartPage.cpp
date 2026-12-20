#include "pages/start/StartPage.h"

#include "entities/game/Game.h"
#include "entities/settings/Settings.h"
#include "features/launch/Launch.h"
#include "shared/lib/i18n/Lang.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/question/Preflight.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

class Start : public ui::Page {
public:
    bool Modal() const override { return m_preflight.Box().Open(); }
    void Frame(ui::Ui& ui) override {
        widgets::Question& ask = m_preflight.Box();
        ui.Mute(ask.Open(), ask.Under());
        Content(ui);
        ui.Mute(false);
        ask.Frame(ui);
    }

private:
    void Content(ui::Ui& ui) {
        widgets::Screen(ui, TR(L"Начать игру", L"Start game"), Pic::Back3, TR(L"Enter или щелчок - выбрать", L"Return or click - select"));
        auto& s = settings::Get();
        const settings::Folder* f = settings::Current();
        std::wstring label = TR(L"Папка игры", L"Game folder"), name = f ? f->name : TR(L"Не выбрана", L"Not chosen");
        name = widgets::Fit(ui, style::kItem, name, widgets::ValueRoom(ui, 30, label));  // the row stays clear of the picture
        const game::Check& c = game::Current();
        std::wstring state = c.disabled ? TR(L"Выключен", L"Turned off") : TR(L"Включён", L"Turned on");
        const float w = widgets::RowsWidth(ui, {{label, name}, {L"SA:Together", state}});
        const bool off = c.disabled;
        const float step = ui.ItemHeight() + 14;  // their names say it all: no line under them
        float y = 136;
        if (ui.Item(TR(L"Создать игру", L"Host a game"), 30, y, !off)) ui.Go(ui::PageId::Host);
        y += step;
        if (ui.Item(TR(L"Подключиться", L"Join a game"), 30, y, !off)) ui.Go(ui::PageId::Join);
        y += step;
        if (ui.Option(off ? TR(L"Играть без мода", L"Play without the mod") : TR(L"Играть одному", L"Play alone"),
                      off ? TR(L"Обычная игра с вашими другими модами. Сохранения остаются.", L"The plain game with your other mods. Your saves stay.")
                          : TR(L"Окно SA:Together в игре открывается клавишей F9.", L"In the game F9 opens the SA:Together window."), 30, y))
            m_preflight.Go([this, &ui] {
                m_error = launch::Start(launch::Mode::Solo);
                if (m_error.empty()) launch::AfterStart(ui);
            });
        // what the game starts with, under what starts it
        int change = ui.Row(label, name, 30, 372, w);
        if (change == 2) {
            ui.Go(ui::PageId::Folders);
        } else if (change && s.folders.size() > 1) {
            int n = (int)s.folders.size();
            settings::Use(s.folders[(s.current + change + n) % n].path);
            game::Recheck();
            m_error.clear();
        }

        if (!c.mod.empty() && ui.Row(c.foreign ? TR(L"Другой мод", L"Another mod") : L"SA:Together", state, 30, 372 + ui.ItemHeight(), w)) {
            DWORD error = 0;
            m_error = game::Running(game::CurrentDir()) ? TR(L"Сначала закройте игру.", L"Close the game first.")
                      : game::SetModEnabled(c.disabled, error)
                          ? L""
                          : TR(L"Не получилось переименовать coop.asi.", L"Could not rename coop.asi.");
        }
        if (!m_error.empty()) ui.g.Text(style::kBody, 90, ui.H - 154, m_error, colour::kError);
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
    }

    std::wstring m_error;
    widgets::Preflight m_preflight;
};

}  // namespace

std::unique_ptr<ui::Page> MakeStart() { return std::make_unique<Start>(); }

}  // namespace coop::launcher::pages
