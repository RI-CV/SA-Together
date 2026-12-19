#include "pages/host/HostPage.h"

#include <algorithm>

#include "common/lib/util/Util.h"
#include "entities/coop-config/CoopConfig.h"
#include "entities/game/Game.h"
#include "entities/saves/Saves.h"
#include "features/games/Games.h"
#include "features/launch/Launch.h"
#include "shared/lib/i18n/Lang.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/question/Preflight.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

std::wstring OnOff(bool on) { return on ? TR(L"Вкл.", L"On") : TR(L"Выкл.", L"Off"); }
std::wstring Allowed(bool on) { return on ? TR(L"Можно", L"Allowed") : TR(L"Нельзя", L"Banned"); }

class Host : public ui::Page {
public:
    Host() {
        Shown();
        m_password = Utf8ToWide(coopcfg::Get("connect", "password"));
        m_written = m_password;
    }
    int FirstFocus() const override { return games::kOpenGames ? 8 : 7; }  // «Создать сервер»: the options stay from the last game
    void Shown() override { m_slots = saves::List(game::UserFiles(game::CurrentDir())); }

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
        widgets::Screen(ui, TR(L"Создать игру", L"Host a game"), Pic::Back2, TR(L"Стрелки влево и вправо - изменить", L"Left and right arrows - change"));
        int slot = coopcfg::GetInt("connect", "load_slot", 0);
        int players = std::clamp(coopcfg::GetInt("connect", "max_players", 2), 2, 4);
        bool listed = coopcfg::GetBool("lobby", "public", false);
        bool fire = coopcfg::GetBool("connect", "friendly_fire", false);
        bool life = coopcfg::GetBool("connect", "shared_life", false);
        bool tp = coopcfg::GetBool("connect", "partner_teleport", true);
        bool cheats = coopcfg::GetBool("connect", "partner_cheats", true);

        const std::wstring labels[] = {TR(L"Сохранение", L"Save"),           TR(L"Игроков", L"Players"),
                                       TR(L"Пароль", L"Password"),           TR(L"В списке игр", L"In the games list"),
                                       TR(L"Урон по напарнику", L"Friendly fire"), TR(L"Общая жизнь", L"Shared life"),
                                       TR(L"/tp и /tphere", L"/tp and /tphere"), TR(L"Чит-коды", L"Cheat codes")};
        const std::wstring values[] = {widgets::Fit(ui, style::kItem, saves::SlotLabel(slot, m_slots), widgets::ValueRoom(ui, 30, labels[0])),
                                       std::to_wstring(players),
                                       m_password.empty() ? TR(L"Нет", L"None") : m_password,
                                       listed ? TR(L"Показывать", L"Shown") : TR(L"Не показывать", L"Hidden"),
                                       OnOff(fire),
                                       OnOff(life),
                                       Allowed(tp),
                                       cheats ? TR(L"Можно", L"Allowed") : TR(L"Запрещены всем", L"Banned for all")};
        std::vector<std::pair<std::wstring, std::wstring>> list;
        for (int i = 0; i < 8; ++i) list.push_back({labels[i], values[i]});
        const float x = 30, top = 140, w = widgets::RowsWidth(ui, list), h = ui.ItemHeight();

        if (int c = ui.Row(labels[0], values[0], x, top, w); c == 2) ui.Go(ui::PageId::Saves);
        else if (c) coopcfg::SetInt("connect", "load_slot", NextSlot(slot, c));
        if (int c = ui.Row(labels[1], values[1], x, top + h, w)) coopcfg::SetInt("connect", "max_players", (players - 2 + (c == -1 ? 2 : 1)) % 3 + 2);
        ui.RowField(labels[2], m_password, x, top + 2 * h, w, 32, TR(L"Нет", L"None"));
        if (m_password != m_written) {
            coopcfg::Set("connect", "password", WideToUtf8(m_password));
            m_written = m_password;
        }
        float y = top + 3 * h;
        auto row = [&](int i, const char* section, const char* key, bool on) {
            if (ui.Row(labels[i], values[i], x, y, w)) coopcfg::SetBool(section, key, !on);
            y += h;
        };
        if (games::kOpenGames) row(3, "lobby", "public", listed);
        row(4, "connect", "friendly_fire", fire);
        row(5, "connect", "shared_life", life);
        row(6, "connect", "partner_teleport", tp);
        row(7, "connect", "partner_cheats", cheats);

        if (ui.Item(TR(L"Создать сервер", L"Create the server"), 30, ui.H - 180)) {
            m_preflight.Go([this, &ui] {
                m_error = launch::Start(launch::Mode::Host);
                if (m_error.empty()) launch::AfterStart(ui);
            });
        }
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
        if (!m_error.empty()) ui.g.Text(style::kBody, 90, ui.H - 226, m_error, colour::kError);

        // a note only where the row's name does not say it all (the players' rule: no obvious hints)
        const wchar_t* const notes[] = {
            TR(L"Перед каждой игрой лаунчер делает копию ваших сохранений. Вернуть её можно в списке слотов, он открывается по Enter.",
               L"Before each game the launcher copies your saves. Return opens the slots, a copy can be put back there."),
            TR(L"Считая вас.", L"You count too."),
            TR(L"Без пароля войдёт любой, у кого есть код.", L"Without a password anyone with the code gets in."),
            TR(L"Игру увидят все в лаунчере. Войдёт только тот, кого вы примете клавишей Y.",
               L"Everybody sees the game in the launcher. Only the one you let in with Y joins."),
            nullptr,
            TR(L"Если напарник погибнет, ваша сюжетная миссия провалится.", L"If a partner dies, your story mission fails."),
            TR(L"Команды чата: /tp переносит к игроку, /tphere зовёт его к себе.", L"Chat commands: /tp goes to a player, /tphere brings one over."),
            TR(L"Запрет действует и на вас.", L"The ban holds for you too.")};
        int focus = ui.Focus();
        if (!games::kOpenGames && focus >= 3) ++focus;  // the row left out
        if (focus >= 0 && focus < 8 && notes[focus])
            widgets::NoteBeside(ui, x, w, top + 8 * h, labels[focus], notes[focus]);
    }

    // the saves there are, a new game and the choice in the game's menu, in turn
    int NextSlot(int slot, int step) const {
        std::vector<int> order;
        for (const saves::Slot& s : m_slots)
            if (s.exists) order.push_back(s.number);
        order.push_back(-1);
        order.push_back(0);
        int at = (int)(std::find(order.begin(), order.end(), slot) - order.begin());
        int n = (int)order.size();
        if (at >= n) at = step > 0 ? -1 : 0;
        return order[(at + (step > 0 ? 1 : -1) + n) % n];
    }

    std::vector<saves::Slot> m_slots;
    widgets::Preflight m_preflight;
    std::wstring m_password, m_written, m_error;
};

}  // namespace

std::unique_ptr<ui::Page> MakeHost() { return std::make_unique<Host>(); }

}  // namespace coop::launcher::pages
