#include "pages/host/HostPage.h"

#include <algorithm>

#include "common/api/lobby/HostIdentity.h"
#include "common/lib/secret/Secret.h"
#include "common/lib/util/Util.h"
#include "entities/coop-config/CoopConfig.h"
#include "entities/game/Game.h"
#include "entities/saves/Saves.h"
#include "features/games/Games.h"
#include "features/launch/Launch.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/shell/Shell.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/question/Preflight.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

constexpr int kRows = 9;  // save, players, password, listed, friendly fire, shared life, /tp, cheats, Freeroam
std::wstring OnOff(bool on) { return on ? TR(L"Вкл.", L"On") : TR(L"Выкл.", L"Off"); }
std::wstring Allowed(bool on) { return on ? TR(L"Можно", L"Allowed") : TR(L"Нельзя", L"Banned"); }

class Host : public ui::Page {
public:
    Host() {
        Shown();
        m_password = Utf8ToWide(secret::RevealOrEmpty(coopcfg::Get("connect", "password")));  // sealed for this user (2.0.3)
        m_written = m_password;
    }
    int FirstFocus() const override { return games::kOpenGames ? 8 : 7; }  // «Создать сервер»: the options stay from the last game
    void Shown() override { m_slots = saves::List(game::UserFiles(game::CurrentDir())); }

    uint64_t FrameAt() const override {
        uint64_t at = std::max(Copied() ? m_copiedAt + kCopiedMs : 0, PassCopied() ? m_passAt + kCopiedMs : 0);
        return std::max(at, m_doneAt && GetTickCount64() - m_doneAt < kCopiedMs ? m_doneAt + kCopiedMs : 0);
    }
    bool Modal() const override { return m_preflight.Box().Open() || m_ask.Open(); }
    void Frame(ui::Ui& ui) override {
        widgets::Question& ask = m_ask.Open() ? m_ask : m_preflight.Box();
        ui.Mute(ask.Open(), ask.Under());
        Content(ui);
        ui.Mute(false);
        ask.Frame(ui);
    }

private:
    static constexpr uint64_t kCopiedMs = 1500;
    bool Copied() const { return m_copiedAt && GetTickCount64() - m_copiedAt < kCopiedMs; }
    bool PassCopied() const { return m_passAt && GetTickCount64() - m_passAt < kCopiedMs; }

    // the friends' links at the bottom right, over the host ID: the pass, a new trust key, the direct entry. Each returns
    // its focus index for the note beside the rows
    void FriendLinks(ui::Ui& ui, int& passAt, int& regenAt, int& directAt) {
        const float right = ui.W - 40;
        const bool direct = coopcfg::GetBool("lobby", "direct_friends", false);
        directAt = ui.Count();
        if (ui.Link(std::wstring(TR(L"Прямой вход доверенных друзей: ", L"Direct entry for trusted friends: ")) + (direct ? TR(L"да", L"yes") : TR(L"нет", L"no")),
                    right, ui.H - 185, Align::Right))
            coopcfg::SetBool("lobby", "direct_friends", !direct);
        regenAt = ui.Count();
        const bool done = m_doneAt && GetTickCount64() - m_doneAt < kCopiedMs;
        if (ui.Link(done ? TR(L"Новый ключ доверия готов", L"New trust key ready") : TR(L"Сменить ключ доверия", L"Regenerate the trust key"), right, ui.H - 155, Align::Right))
            m_ask.Ask(TR(L"Ключ доверия", L"Trust key"),
                      TR(L"Все выданные пропуска друзей перестанут работать: ваши закрытые игры больше не будут им видны, пока вы не дадите новый пропуск.",
                         L"Every friend's pass you gave stops working: your private games are hidden from them until you give a new pass."),
                      {TR(L"Сменить", L"Regenerate"), TR(L"Отмена", L"Cancel")}, [this](int answer) {
                          if (answer == 0 && identity::RegenerateTrust()) m_doneAt = GetTickCount64();
                      }, 1);
        passAt = ui.Count();
        if (ui.Link(PassCopied() ? TR(L"Пропуск скопирован", L"Pass copied") : TR(L"Скопировать мой пропуск друга", L"Copy my friend's pass"), right, ui.H - 125, Align::Right)) {
            identity::Key key = identity::Own();
            if (shell::CopyText(Utf8ToWide(identity::PassOf(key, coopcfg::Get("player", "name"))))) {
                identity::MarkPassShared();  // from now on a private game is announced to its holders
                m_passAt = GetTickCount64();
            }
        }
    }

    void Content(ui::Ui& ui) {
        widgets::Screen(ui, TR(L"Создать игру", L"Host a game"), Pic::Back2, TR(L"Стрелки влево и вправо - изменить", L"Left and right arrows - change"));
        int slot = coopcfg::GetInt("connect", "load_slot", 0);
        int players = std::clamp(coopcfg::GetInt("connect", "max_players", 2), 2, 8);
        bool listed = coopcfg::GetBool("lobby", "public", false);
        bool fire = coopcfg::GetBool("connect", "friendly_fire", false);
        bool life = coopcfg::GetBool("connect", "shared_life", false);
        bool tp = coopcfg::GetBool("connect", "partner_teleport", true);
        bool cheats = coopcfg::GetBool("connect", "partner_cheats", true);
        bool freeroam = coopcfg::GetBool("connect", "freeroam", false);

        const std::wstring labels[] = {TR(L"Сохранение", L"Save"),           TR(L"Игроков", L"Players"),
                                       TR(L"Пароль", L"Password"),           TR(L"В списке игр", L"In the games list"),
                                       TR(L"Урон по напарнику", L"Friendly fire"), TR(L"Общая жизнь", L"Shared life"),
                                       TR(L"/tp и /tphere", L"/tp and /tphere"), TR(L"Чит-коды", L"Cheat codes"),
                                       TR(L"Режим Freeroam", L"Freeroam mode")};
        const std::wstring values[] = {widgets::Fit(ui, style::kItem, saves::SlotLabel(slot, m_slots), widgets::ValueRoom(ui, 30, labels[0])),
                                       std::to_wstring(players),
                                       m_password.empty() ? TR(L"Нет", L"None") : m_password,
                                       listed ? TR(L"Показывать", L"Shown") : TR(L"Не показывать", L"Hidden"),
                                       OnOff(fire),
                                       OnOff(life),
                                       Allowed(tp),
                                       cheats ? TR(L"Можно", L"Allowed") : TR(L"Запрещены всем", L"Banned for all"),
                                       OnOff(freeroam)};
        std::vector<std::pair<std::wstring, std::wstring>> list;
        for (int i = 0; i < kRows; ++i) list.push_back({labels[i], values[i]});
        // nine rows since 2.1.0's Freeroam mode: a little higher, over "Create the server"
        const float x = 30, top = 122, w = widgets::RowsWidth(ui, list), h = ui.ItemHeight();

        if (int c = ui.Row(labels[0], values[0], x, top, w); c == 2) ui.Go(ui::PageId::Saves);
        else if (c) coopcfg::SetInt("connect", "load_slot", NextSlot(slot, c));
        if (int c = ui.Row(labels[1], values[1], x, top + h, w)) coopcfg::SetInt("connect", "max_players", (players - 2 + (c == -1 ? 6 : 1)) % 7 + 2);
        ui.RowField(labels[2], m_password, x, top + 2 * h, w, 32, TR(L"Нет", L"None"));
        if (m_password != m_written) {
            coopcfg::Set("connect", "password", secret::Protect(WideToUtf8(m_password)));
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
        row(8, "connect", "freeroam", freeroam);

        if (ui.Item(TR(L"Создать сервер", L"Create the server"), 30, ui.H - 180)) {
            m_preflight.Go([this, &ui] {
                m_error = launch::Start(launch::Mode::Host);
                if (m_error.empty()) launch::AfterStart(ui);
            });
        }
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
        const bool ownId = !m_id.empty();
        int passAt = -1, regenAt = -1, directAt = -1;
        if (ownId) FriendLinks(ui, passAt, regenAt, directAt);
        if (ownId) {  // with the nickname after it: the favourites' field takes both in one paste
            std::wstring line = Copied() ? TR(L"ID скопирован", L"ID copied") : TR(L"Скопировать ID хоста: ", L"Copy your host ID: ") + Utf8ToWide(m_id);
            if (ui.Link(line, ui.W - 40, ui.H - 95, Align::Right) &&
                shell::CopyText(Utf8ToWide(Trim(m_id + " " + SanitizeNickname(coopcfg::Get("player", "name"))))))
                m_copiedAt = GetTickCount64();
        }
        if (!m_error.empty()) ui.g.Text(style::kBody, 90, ui.H - 133, m_error, colour::kError);  // under "Create the server"

        // a note only where the row's name does not say it all (the players' rule: no obvious hints)
        const wchar_t* const notes[] = {
            TR(L"Перед каждой игрой лаунчер делает копию ваших сохранений. Вернуть её можно в списке слотов, он открывается по Enter.",
               L"Before each game the launcher copies your saves. Return opens the slots, a copy can be put back there."),
            TR(L"Считая вас, от 2 до 8. Больше 4 войдут только игроки с SA:Together 2.1.0 и новее.",
               L"You count too, 2 to 8. Past 4 only players with SA:Together 2.1.0 or later get in."),
            TR(L"Без пароля войдёт любой, у кого есть код.", L"Without a password anyone with the code gets in."),
            TR(L"Игру увидят все в лаунчере. Войдёт только тот, кого вы примете клавишей Y.",
               L"Everybody sees the game in the launcher. Only the one you let in with Y joins."),
            nullptr,
            TR(L"Если напарник погибнет, ваша сюжетная миссия провалится.", L"If a partner dies, your story mission fails."),
            TR(L"Команды чата: /tp переносит к игроку, /tphere зовёт его к себе.", L"Chat commands: /tp goes to a player, /tphere brings one over."),
            TR(L"Запрет действует и на вас.", L"The ban holds for you too."),
            TR(L"Мод-меню у всех, и в миссиях: транспорт, рампы, телепорт, оружие, читы. Клавиша F6.",
               L"The Mod Menu for all, in missions too: vehicles, ramps, teleport, weapons, cheats. Key: F6.")};
        int focus = ui.Focus();
        if (ownId && focus == ui.Count() - 1)
            widgets::NoteBeside(ui, x, w, top + kRows * h, TR(L"ID хоста", L"Host ID"),
                                TR(L"Дайте его друзьям. С ним в избранном они узнают ваши игры, даже если вы смените ник.",
                                   L"Give it to your friends. With it in their favorites they recognize your games, even under another nickname."));
        if (focus >= 0 && focus == passAt)
            widgets::NoteBeside(ui, x, w, top + kRows * h, TR(L"Пропуск друга", L"Friend's pass"),
                                TR(L"Дайте его только друзьям. Вставив его в «Избранные», они увидят ваши закрытые игры и будут знать, что это вы.",
                                   L"Give it to friends only. Pasted in their Favorites, it shows them your private games and proves it is you."));
        if (focus >= 0 && focus == regenAt)
            widgets::NoteBeside(ui, x, w, top + kRows * h, TR(L"Ключ доверия", L"Trust key"),
                                TR(L"Отзывает все выданные пропуска.", L"Revokes every pass given before."));
        if (focus >= 0 && focus == directAt)
            widgets::NoteBeside(ui, x, w, top + kRows * h, TR(L"Прямой вход", L"Direct entry"),
                                TR(L"Заявки доверенных друзей принимаются без вопроса. Их ID подтверждается подписью.",
                                   L"Trusted friends' requests are accepted without a question. Their ID is proven by a signature."));
        if (focus == passAt || focus == regenAt || focus == directAt) return;
        if (!games::kOpenGames && focus >= 3) ++focus;  // the row left out
        if (focus >= 0 && focus < kRows && notes[focus])
            widgets::NoteBeside(ui, x, w, top + kRows * h, labels[focus], notes[focus]);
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
    const std::string m_id = identity::Own().serverId;
    uint64_t m_copiedAt = 0, m_passAt = 0, m_doneAt = 0;
    widgets::Question m_ask;  // a new trust key: asked first
};

}  // namespace

std::unique_ptr<ui::Page> MakeHost() { return std::make_unique<Host>(); }

}  // namespace coop::launcher::pages
