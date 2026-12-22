#include "pages/join/JoinPage.h"

#include <windows.h>

#include <algorithm>
#include <utility>

#include "common/api/lobby/Favorites.h"
#include "common/api/lobby/HostIdentity.h"
#include "common/api/nat-traversal/NatTraversal.h"
#include "common/lib/util/Util.h"
#include "entities/coop-config/CoopConfig.h"
#include "entities/game/Game.h"
#include "features/games/Games.h"
#include "features/invite-link/InviteLink.h"
#include "features/launch/Launch.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/shell/Shell.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/chrome/Scroll.h"
#include "widgets/question/Preflight.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

bool IsCode(const std::string& s) {
    nat::Endpoint ep;
    uint64_t secret;
    return nat::ParseInviteCode(s, ep, secret);
}

bool IsAddress(const std::string& s) {
    nat::Endpoint ep;
    return nat::Endpoint::Parse(s.find(':') == std::string::npos ? s + ":7788" : s, ep);
}

const wchar_t* BadLink() { return TR(L"Эта ссылка не подходит. Попросите у хоста новую.", L"This link does not work. Ask the host for a new one."); }

constexpr float kHostW = 230;
struct Columns { float w[4]; };  // host, mission (the rest), players, language: the kit's «Game row»

enum Tab { kByCode, kPublic, kFavorites, kTabs };

class Join : public ui::Page {
public:
    Join() {
        const wchar_t* pasted = TR(L"Вставлено из буфера обмена", L"Pasted from the clipboard");
        std::string clip = Trim(WideToUtf8(shell::ClipboardText())), link = invitelink::Take();
        lobby::Game game;
        if (!link.empty()) {  // opened in the browser, which has asked the player already: the request goes by itself (15.12)
            if (lobby::ParseLink(link, m_link) == 1) m_byLink = m_askNow = true;
            else m_error = BadLink();
        } else if (lobby::ParseLink(clip, game) == 1) {  // alone or in the message it was copied with
            m_address = Utf8ToWide(lobby::Link(game)), m_from = pasted;
        } else if (IsCode(clip) || IsAddress(clip)) {
            m_address = Utf8ToWide(clip), m_from = pasted;
        } else {
            m_address = Utf8ToWide(coopcfg::Get("connect", "host"));
            if (m_address == L"127.0.0.1") m_address.clear();  // the mod's default: nobody joins it
        }
    }
    ~Join() override { games::Forget(); }
    // a pasted code: Enter joins at once
    int FirstFocus() const override { return m_byLink ? 0 : (games::kOpenGames ? kTabs : 0) + (m_address.empty() ? 0 : 2); }
    uint64_t FrameAt() const override { return m_scroll.FrameAt(); }
    bool Busy() const override { return games::Status() == games::State::Loading || games::Asked() == games::Answer::Waiting; }

    bool Modal() const override { return m_preflight.Box().Open() || m_notice.Open(); }
    void Frame(ui::Ui& ui) override {
        widgets::Question& ask = m_notice.Open() ? m_notice : m_preflight.Box();
        ui.Mute(ask.Open(), ask.Under());
        Content(ui);
        ui.Mute(false);
        // both: a box asked during this pass takes the page's focus now, before the page is muted under it (else the
        // muted page shows focus 0, the first tab, and the tabs open it)
        m_notice.Frame(ui);
        m_preflight.Box().Frame(ui);
    }

private:
    void Content(ui::Ui& ui) {
        widgets::Screen(ui, TR(L"Подключиться", L"Join a game"), Pic::Back6, TR(L"Enter или щелчок - выбрать", L"Return or click - select"));
        if (m_byLink) return ByLink(ui);
        if (games::kOpenGames) {
            int open = widgets::Tabs(ui, {TR(L"По коду", L"With a code"), TR(L"Открытые", L"Public"), TR(L"Избранные", L"Favorites")}, m_tab, m_tabFocus);
            if (open >= 0) Open((Tab)open), ui.Again();
        }
        if (m_tab == kByCode) ByCode(ui);
        else List(ui);
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
    }

    void Open(Tab tab) {
        if (tab == kByCode) games::Forget();  // a request goes with its list
        m_tab = tab;
        m_error.clear(), m_chosen.clear();
        m_scroll = {};
    }

    void ByCode(ui::Ui& ui) {
        auto& g = ui.g;
        const float y = 190;
        bool enter = ui.Field(TR(L"Код или адрес", L"Invite code or address"), m_address, 90, y, 480, 256,
                              L"XXXXX-XXXXX-XXXXX-XXXXX");
        enter |= ui.Field(TR(L"Пароль", L"Password"), m_password, 620, y, 260, 32, TR(L"Нет", L"None"));
        float under = y + g.LineHeight(style::kLabel) + 6 + g.LineHeight(style::kInput) + 9 + 6;
        if (m_from) g.Text(style::kBody, 90, under, m_from, colour::kDim);
        if (ui.Item(TR(L"Подключиться", L"Join"), 30, y + 104) || enter) Connect(ui);
        if (!m_error.empty()) g.Wrapped(style::kBody, 90, y + 152, std::min(820.0f, ui.W - 130), m_error, colour::kError);
    }

    // an invite link's page: no form and no list, only how its request goes
    void ByLink(ui::Ui& ui) {
        if (std::exchange(m_askNow, false)) Ask(m_link);
        ui.g.Text(style::kLabel, 90, 148, TR(L"Приглашение по ссылке", L"Invite by a link"), colour::kDim);
        if (m_error.empty()) Request(ui, 178);
        else ui.g.Wrapped(style::kBody, 90, 178, std::min(820.0f, ui.W - 130), m_error, colour::kError);
        if (!m_byLink) return ui.Again();  // the game starts: the form for the next time
        if (games::Asked() != games::Answer::Waiting && ui.Item(TR(L"Попробовать ещё раз", L"Try again"), 30, 252)) {
            m_askNow = true;
            ui.Again();
        }
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
    }

    void Connect(ui::Ui& ui) {
        std::string address = Trim(WideToUtf8(m_address));
        if (address.empty()) return void(m_error = TR(L"Вставьте код или адрес.", L"Paste the invite code or the address."));
        if (int link = lobby::ParseLink(address, m_link)) {  // the field takes a link too, when the browser did not open it
            if (link < 0) return void(m_error = BadLink());
            m_byLink = m_askNow = true;
            return ui.Again();
        }
        if (nat::IsOldInviteCode(address))
            return void(m_error = TR(L"Это код прошлой версии мода. Попросите хоста обновить мод.", L"This is a code of an older version of the mod. Ask the host to update it."));
        m_preflight.Go([this, &ui, address, password = WideToUtf8(m_password)] { Start(ui, address, password); });
    }

    void Ask(const games::Game& game, const std::string& serverId = "") {
        // the host's yes would go to a launcher that cannot start the game
        if (game::Running(game::CurrentDir()))
            return void(m_error = TR(L"Игра уже запущена. Подключиться можно в ней, в окне F9.", L"The game is already running. Join from its F9 window."));
        if (game::CurrentDir().empty() || game::Current().mod.empty())
            return void(m_error = TR(L"Мод не установлен.", L"The mod is not installed."));
        m_error.clear();
        games::Ask(game, coopcfg::Get("player", "name", "Player"), serverId);
        ui::Play(ui::Sound::Select);
    }

    void Start(ui::Ui& ui, const std::string& address, const std::string& password, bool fromList = false) {
        m_error = launch::Start(launch::Mode::Join, address, password, fromList);
        if (!m_error.empty()) return ui.Again();  // after the host's yes nothing else draws the page again
        m_byLink = false;
        launch::AfterStart(ui);
    }

    // the open games, or the favourite hosts looked up among them: what to look for, the lines, and under them what can be
    // done with the one chosen
    void List(ui::Ui& ui) {
        auto& g = ui.g;
        const bool waiting = games::Asked() == games::Answer::Waiting, favorites = m_tab == kFavorites;
        if ((!m_refreshed || GetTickCount64() - m_refreshed > 20000) && !waiting) Refresh();
        const float x = 30, tx = x + 60, w = ui.W - 384 - 16 - x, right = x + w;  // clear of the screen's picture
        const float top = 182, value = top + g.LineHeight(style::kLabel) + 9;

        const std::wstring was = m_filter.text;
        ui.Field(TR(L"Поиск", L"Search"), m_filter.text, tx, top, 280, 32, TR(L"Хост или миссия", L"Host or mission"));
        if (m_filter.text != was) ui.Again();
        if (favorites) {
            // the id, the nickname, or both as the host's own window copies them (common/api/lobby/HostIdentity.h)
            bool add = ui.Field(TR(L"ID, пропуск или точный ник", L"ID, pass or exact nickname"), m_add, tx + 320, top, 340, 120,
                                TR(L"SAT-XXXX-... или пропуск", L"SAT-XXXX-... or a pass"));
            add |= ui.Link(TR(L"Добавить", L"Add"), tx + 680, value);
            if (add) Add();
        } else {
            std::wstring language = m_filter.language.empty() ? TR(L"Все", L"All") : Utf8ToWide(m_filter.language);
            language = std::wstring(TR(L"Язык", L"Language")) + L": " + language;
            if (ui.Link(language, tx + 320, top)) m_filter.NextLanguage();
            std::wstring only = std::wstring(TR(L"Только доступные", L"Only available")) + L": " +
                                (m_filter.onlyAvailable ? TR(L"Вкл.", L"On") : TR(L"Выкл.", L"Off"));
            if (ui.Link(only, tx + 320, value)) m_filter.onlyAvailable = !m_filter.onlyAvailable;
        }

        m_own = identity::Own().serverId;  // our own favourite: "You (this PC)"
        const std::vector<games::Game> list = games::List();
        const std::vector<favorites::Row> rows = favorites ? favorites::FavoriteRows(list, games::Known(), m_filter) : favorites::PublicRows(list, m_filter);
        const wchar_t* heads[] = {TR(L"Хост", L"Host"), TR(L"Миссия", L"Mission"), TR(L"Игроки", L"Players"), TR(L"Язык", L"Language")};
        Columns cols{{kHostW, 0, g.Width(style::kLabel, heads[2]) + 24, g.Width(style::kLabel, heads[3])}};
        cols.w[1] = right - tx - cols.w[0] - cols.w[2] - cols.w[3];
        float y = 258, cx = tx;
        for (int i = 0; i < 4; ++i) {
            g.Text(style::kLabel, cx, y, heads[i], colour::kDim);
            cx += cols.w[i];
        }
        y += 24;
        if (rows.empty()) g.Wrapped(style::kBody, tx, y + 8, right - tx, Empty(list.empty()), colour::kDim);
        const float rowH = favorites ? 48.0f : 38.0f;
        m_scroll.Begin(ui, {x, y, w, ui.H - 200 - y}, (int)rows.size(), rowH, true, ui.Count());
        for (int i = 0; i < (int)rows.size(); ++i) {
            const favorites::Row& row = rows[i];
            const ui::Rect r{x, m_scroll.Y(i), w, rowH};
            const bool chosen = ui.Area(r), focused = ui.Focus() == ui.Count() - 1;  // Area took the last index
            if (chosen && m_chosen != row.key) {
                m_chosen = row.key;
                m_error.clear();
                if (!waiting) games::Forget();  // the answer of another host
                ui::Play(ui::Sound::Select);
            }
            if (m_scroll.Seen(i)) Line(ui, row, r, cols, focused, favorites);
        }
        m_scroll.End(ui);
        Chosen(ui, favorites::Find(rows, m_chosen));
        if (ui.Link(TR(L"Обновить", L"Refresh"), right, ui.H - 95, Align::Right)) Refresh();
        if (const size_t blocked = favorites::BlockedList().size();
            blocked && ui.Link(TR(L"Заблокированные: ", L"Blocked: ") + std::to_wstring(blocked), right - ui.g.Width(style::kSmall, TR(L"Обновить", L"Refresh")) - 40, ui.H - 95, Align::Right))
            BlockedBox();
    }

    const wchar_t* Empty(bool none) const {
        if (m_tab == kFavorites)
            return !favorites::List().empty() ? TR(L"В избранном никого не нашлось.", L"No favorite matches the search.")
                                              : TR(L"В избранном пока никого. Сохраните хоста из открытых игр или добавьте его по ID или нику.",
                                                   L"No favorites yet. Save a host from the public games, or add one by ID or nickname.");
        if (!none) return TR(L"Под фильтры не подходит ни одна игра.", L"No game matches the filters.");
        return games::Status() == games::State::Loading ? TR(L"Загружаем список...", L"Loading the list...")
               : games::Status() == games::State::Failed ? TR(L"Список не загрузился. Нет связи с сервером списка.", L"The list did not load. No connection to its server.")
                                                         : TR(L"Открытых игр пока нет.", L"No open games yet.");
    }

    void Line(ui::Ui& ui, const favorites::Row& row, const ui::Rect& r, const Columns& cols, bool focused, bool favorites) {
        auto& g = ui.g;
        const games::Game& game = row.game;
        if (row.key == m_chosen) g.Fill(r.x, r.y, r.w, r.h, 0x20ACCBF1);
        if (focused) g.Picture(Pic::Cross, r.x, r.y - 1, 40, 65);
        const Colour c = focused || row.key == m_chosen ? colour::kSelected : row.Listed() && game.Compatible() ? colour::kGray : colour::kNormal;
        std::wstring cells[] = {Utf8ToWide(row.who.Name()), L"-", L"-", L"-"};
        if (row.Listed()) {
            cells[1] = !game.Compatible() ? TR(L"Другая версия мода: ", L"Another version of the mod: ") + Utf8ToWide(game.modVersion)
                       : game.mission.empty() ? L"-" : Utf8ToWide(game.mission);
            cells[2] = std::to_wstring(game.players) + L"/" + std::to_wstring(game.max);
            cells[3] = game.language == "en" ? L"EN" : game.language == "es" ? L"ES" : L"RU";
        }
        const bool idOnly = row.who.host.empty();  // longer than its column, which the mission's empty one lends
        if (idOnly) cells[1].clear();
        float x = r.x + 60;
        const float y = r.y + (favorites ? 4 : 8);
        for (int i = 0; i < 4; ++i) {
            const Style& s = i < 2 ? style::kBody : style::kCard;  // the menu face has no small letters: a nickname keeps its own
            g.Text(s, x, i < 2 ? y - 1 : y, i < 2 ? widgets::Fit(ui, s, cells[i], cols.w[i] + (i == 0 && idOnly ? cols.w[1] : 0) - 14) : cells[i], c);
            x += cols.w[i];
        }
        if (!favorites) return;
        // whether it plays, in a public game or a private one (a trusted friend's sealed announcement)
        std::wstring state = row.Listed() ? (game.privateGame ? TR(L"В сети · Закрытая", L"Online · Private") : TR(L"В сети · Открытая", L"Online · Public"))
                             : row.presence == favorites::Presence::NotSeen ? TR(L"Не видно", L"Not visible")
                                                                            : TR(L"Состояние неизвестно", L"Unknown status");
        if (row.Listed()) state += row.possible ? TR(L", возможное совпадение", L", possible match") : TR(L", ID подтверждён", L", ID confirmed");
        if (!m_own.empty() && row.who.serverId == m_own) state = TR(L"Вы (этот ПК) · ", L"You (this PC) · ") + state;
        else if (row.trusted) state = TR(L"Доверенный друг · ", L"Trusted friend · ") + state;
        g.Text(style::kBody, r.x + 60, r.y + 22, state, row.trusted && row.Listed() ? colour::kSelected : row.Listed() ? colour::kDim : colour::kSmallIdle);
    }

    // under the list: how the request goes, and the two things to do with the line chosen
    void Chosen(ui::Ui& ui, const favorites::Row* row) {
        const bool waiting = games::Asked() == games::Answer::Waiting;
        const float line = ui.H - 190, y = ui.H - 160;
        if (!m_error.empty()) ui.g.Text(style::kBody, 90, line, m_error, colour::kError);
        else if (games::Asked() != games::Answer::None) Request(ui, line);
        else if (row && row->Full()) ui.g.Text(style::kBody, 90, line, TR(L"В этой игре нет мест.", L"This game is full."), colour::kDim);
        else if (row && row->presence == favorites::Presence::NotSeen)
            ui.g.Text(style::kBody, 90, line, TR(L"Возможно, хост играет без списка или не в игре.", L"The host may be playing privately, or not playing."), colour::kDim);
        if (!row) return;
        const wchar_t* ask = TR(L"Попроситься", L"Ask to join");
        const bool can = row->CanAsk() && !waiting;
        if (ui.Item(ask, 30, y, can, true) && can) {
            // a public game's host gets our address: told first, unless it is a trusted friend's
            if (row->game.privateGame || row->trusted) Ask(row->game, row->ProofId());
            else IpNotice(row->game, row->ProofId());
        }
        float side = 30 + ui.ItemWidth(ask) + 48;
        auto link = [&](const wchar_t* label) {
            bool hit = ui.Link(label, side, y + 15);
            side += ui.g.Width(style::kSmall, label) + 32;
            return hit;
        };
        const std::string id = row->possible ? "" : row->favorite ? row->who.serverId : row->game.ServerId();
        if (row->favorite) {
            if (link(TR(L"Убрать", L"Remove"))) RemoveBox(row->who);
            // kept by the nickname alone, and this host has an id: from now on it is known by that
            if (row->CanTakeId() && link(TR(L"Сохранить его ID", L"Save its ID"))) Kept(favorites::Add(row->who.host, row->game.ServerId()));
            if (!id.empty() && link(row->trusted ? TR(L"Не доверять", L"Remove trust") : TR(L"Доверять", L"Trust")))
                Kept(favorites::SetTrusted(id, row->who.host, !row->trusted));
        } else if (favorites::CanKeep(row->who.host) && link(TR(L"В избранное", L"Save to favorites"))) {
            Kept(favorites::Add(row->who.host, row->who.serverId));
        }
        if (!id.empty() && id != m_own && link(TR(L"Заблокировать", L"Block"))) BlockBox(id, row->who.host);
    }

    // Removing and blocking ask first: both drop the favourite with the friend's pass, which only the friend gives again
    void RemoveBox(const favorites::Favorite& who) {
        m_notice.Ask(TR(L"Убрать из избранного", L"Remove from favorites"),
                     Utf8ToWide(who.Name()) +
                         TR(L" будет убран из избранного вместе с пропуском друга, если он был. Чтобы снова видеть его закрытые игры, "
                            L"понадобится новый пропуск.",
                            L" will be removed from your favorites, with the friend's pass if there was one. To see their private "
                            L"games again you will need their pass once more."),
                     {TR(L"Убрать", L"Remove"), TR(L"Отмена", L"Cancel")}, [this, who](int answer) {
                         if (answer == 0 && Kept(favorites::Remove(who))) m_chosen.clear();
                     }, 1);
    }
    void BlockBox(const std::string& id, const std::string& host) {
        const std::wstring name = Utf8ToWide(host.empty() ? id : host);
        m_notice.Ask(TR(L"Заблокировать", L"Block"),
                     name + TR(L": его игры не будут показываться, а заявки в ваши игры будут отклоняться без вопроса. Он также будет "
                               L"убран из избранного вместе с пропуском друга. Разблокировать можно в «Заблокированные», но пропуск "
                               L"не вернётся.",
                               L": their games will be hidden and their requests to your games dropped without asking you. They "
                               L"will also be removed from your favorites, with the friend's pass. You can unblock them under "
                               L"«Blocked», but the pass does not come back."),
                     {TR(L"Заблокировать", L"Block"), TR(L"Отмена", L"Cancel")}, [this, id, host](int answer) {
                         if (answer == 0 && Kept(favorites::Block(id, host))) m_chosen.clear();
                     }, 1);
    }

    // The direct connection's notice before a request to a public game: the host and maybe others see the player's IP
    void IpNotice(const games::Game& game, const std::string& serverId) {
        m_notice.Ask(TR(L"Прямое подключение", L"Direct connection"),
                     TR(L"Чтобы играть в этой открытой игре, ваш компьютер подключится напрямую к хосту. Ваш IP-адрес увидит хост и, "
                        L"в некоторых случаях, другие игроки. По нему можно примерно определить ваше местоположение или направить "
                        L"вам нежелательный трафик. В SA:Together нет ретранслятора, который скрывает IP: если вы не хотите его "
                        L"показывать, играйте только с людьми, которым доверяете.",
                        L"To play this public game, your computer will connect directly to the host. Your IP address will be visible "
                        L"to the host and, in some cases, to other players. It could be used to estimate your approximate location or "
                        L"to send you unwanted traffic. SA:Together has no relay that hides the IP: if you prefer not to show it, play "
                        L"only with people you trust."),
                     {TR(L"Продолжить с прямым подключением", L"Continue with a direct connection"), TR(L"Отмена", L"Cancel")},
                     [this, game, serverId](int answer) {
                         if (answer == 0) Ask(game, serverId);
                     }, 1);
    }

    // The blocked server_ids: one let back in by its line, or all at once
    void BlockedBox() {
        constexpr size_t kLines = 4;  // the box's height: more go by "Unblock all"
        const std::vector<favorites::BlockedOne> blocked = favorites::BlockedList();
        std::wstring names;
        std::vector<std::wstring> answers;
        for (const favorites::BlockedOne& b : blocked) {
            names += (names.empty() ? L"" : L", ") + Utf8ToWide(b.host.empty() ? b.serverId : b.host + " (" + b.serverId + ")");
            if (answers.size() < kLines) answers.push_back(Utf8ToWide(b.host.empty() ? b.serverId : b.host));
        }
        const size_t each = answers.size();
        if (blocked.size() > 1) answers.push_back(TR(L"Разблокировать всех", L"Unblock all"));
        answers.push_back(TR(L"Закрыть", L"Close"));
        m_notice.Ask(TR(L"Заблокированные", L"Blocked"),
                     TR(L"Их игры не показываются, их заявки в ваши игры отклоняются без вопроса: ", L"Their games are hidden and their requests to your games are dropped: ") +
                         names + TR(L". Выберите, кого разблокировать.", L". Choose whom to unblock."),
                     answers, [blocked, each](int answer) {
                         if (answer < (int)each) favorites::Unblock(blocked[answer].serverId);
                         else if (answer == (int)each && blocked.size() > 1)
                             for (const favorites::BlockedOne& b : blocked) favorites::Unblock(b.serverId);
                     }, (int)answers.size() - 1);
    }

    void Add() {
        identity::Pass pass;  // a friend's pass: a trusted friend, its private games shown
        if (identity::ParsePass(WideToUtf8(m_add), pass)) {
            if (!favorites::AddPass(pass)) return void(m_error = TR(L"Не удалось записать избранное.", L"Could not save the favorites."));
            m_add.clear(), m_error.clear();
            return Refresh();
        }
        std::string id, host;
        if (!identity::ParseShared(WideToUtf8(m_add), id, host))
            return void(m_error = TR(L"Проверьте: ID вида SAT-XXXX-XXXX-XXXX-XXXX или ник от 2 до 20 символов без пробелов.",
                                     L"Check it: an ID like SAT-XXXX-XXXX-XXXX-XXXX, or a nickname of 2 to 20 characters without spaces."));
        if (Kept(favorites::Add(host, id))) m_add.clear();
    }
    bool Kept(bool ok) {
        m_error = ok ? L"" : TR(L"Не удалось записать избранное.", L"Could not save the favorites.");
        return ok;
    }

    void Refresh() {
        games::Refresh();
        m_refreshed = GetTickCount64();
    }

    // the answer of the host asked: its code starts the game at once
    void Request(ui::Ui& ui, float y) {
        std::wstring host = m_byLink ? TR(L"Хост", L"The host") : Utf8ToWide(games::AskedHost());  // an invite link names nobody
        std::wstring line;
        Colour c = colour::kSelected;
        switch (games::Asked()) {
        case games::Answer::None: return;
        case games::Answer::Waiting:
            line = m_byLink ? TR(L"Заявка отправлена. Игра откроется, когда хост вас впустит.", L"The request is sent. The game opens when the host lets you in.")
                            : TR(L"Заявка отправлена. Ждём ответа хоста ", L"The request is sent. Waiting for the host ") + host + L".";
            break;
        case games::Answer::Yes: {
            std::string code = games::Code(), password = games::Password();
            const bool fromList = games::AskedPublic();
            games::Forget();
            ui::Play(ui::Sound::Start);
            Start(ui, code, password, fromList);
            return;
        }
        case games::Answer::No:
            line = host + TR(L" не принял заявку.", L" did not let you in."), c = colour::kError;
            break;
        case games::Answer::Silent:
            line = host + (m_byLink ? TR(L" не ответил. Попробуйте ещё раз. Если не поможет, попросите код.",
                                         L" did not answer. Try again. If that does not help, ask for the code.")
                                    : TR(L" не ответил. Возможно, он сейчас в миссии.", L" did not answer. Maybe the host is in a mission."));
            c = colour::kError;
            break;
        case games::Answer::NotProven:
            line = host + TR(L" не подтвердил свой ID хоста. Подключение отменено.", L" could not prove the host ID. The game was not joined.");
            c = colour::kError;
            break;
        }
        ui.g.Text(style::kBody, 90, y, line, c);
    }

    lobby::Listed m_link;  // an invite link's game
    bool m_byLink = false, m_askNow = false;
    std::wstring m_address, m_password, m_error;
    widgets::Preflight m_preflight;
    widgets::Question m_notice;  // the direct connection's notice, the blocked ones
    const wchar_t* m_from = nullptr;  // where the field's text came from, when not from coop.ini
    ULONGLONG m_refreshed = 0;
    Tab m_tab = kByCode;
    int m_tabFocus = -1;
    favorites::Filter m_filter;
    std::string m_own;       // our own server_id
    std::wstring m_add;      // the server_id or the nickname typed for the favourites
    std::string m_chosen;    // the line chosen (favorites::Row::key)
    widgets::Scroll m_scroll;
};

}  // namespace

std::unique_ptr<ui::Page> MakeJoin() { return std::make_unique<Join>(); }

}  // namespace coop::launcher::pages
