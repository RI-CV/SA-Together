#include "pages/main/MainPage.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <iterator>
#include <random>

#include "common/lib/util/Util.h"
#include "entities/art/Art.h"
#include "entities/game/Game.h"
#include "entities/release/Releases.h"
#include "entities/settings/Settings.h"
#include "features/mods/Mods.h"
#include "features/update/Update.h"
#include "shared/lib/i18n/Lang.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/question/Preflight.h"
#include "widgets/question/Question.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

constexpr float kStatusW = 436;  // the bar over «Начать игру» in the left column

// The characters of the loading screens, cut out as PNGs of 2x, where the design's Figma frames «01 Главная»,
// «01 Главная-1» ... «01 Главная-7» put them (10.12): in the bottom right corner, two of them 40 px off the edge.
// One at a time: every 15 s another one, chosen at random, dissolves in over a second.
constexpr art::Place kHeroes[] = {
    {Pic::Screen11, 0, 520, 651},  {Pic::Screen15, 0, 581, 651}, {Pic::Screen07, 40, 389, 647}, {Pic::Screen09, 40, 404, 651},
    {Pic::Screen14, 0, 584, 652},  {Pic::Screen01, 0, 520, 651}, {Pic::Screen02, 0, 520, 651},  {Pic::Screen04, 0, 448, 651},
};
constexpr uint64_t kHeroStays = 15000, kHeroFades = 1000;  // ms
int g_fixedHero = -1;                                       // FixHeroes

std::wstring Mb(uint64_t bytes) {
    return std::to_wstring((bytes + (1 << 19)) >> 20) + TR(L" МБ", L" MB");
}

void RelaunchAsAdmin() {
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    if ((INT_PTR)ShellExecuteW(nullptr, L"runas", self, nullptr, nullptr, SW_SHOWNORMAL) > 32) ExitProcess(0);
}

class Main : public ui::Page {
public:
    Main() : m_rng(g_fixedHero >= 0 ? (unsigned)g_fixedHero : std::random_device{}()) {
        Cast();
    }
    uint64_t FrameAt() const override { return m_next >= 0 ? GetTickCount64() + 15 : m_heroes.size() > 1 ? m_heroAt : 0; }
    void Shown() override {  // back from a page over it: the character stays a whole wait again
        m_clashDir.clear();
        Cast();
        if (m_next < 0) m_heroAt = GetTickCount64() + kHeroStays;
    }
    bool Busy() const override {
        return update::Working() || m_bannerUntil > GetTickCount64() || release::Status() == release::State::Loading;
    }

    bool Modal() const override { return m_ask.Open(); }
    void Frame(ui::Ui& ui) override {
        ui.Mute(m_ask.Open(), m_ask.Under());
        Content(ui);
        ui.Mute(false);
        m_ask.Frame(ui);
    }

private:
    void Content(ui::Ui& ui) {
        update::Tick();
        auto& g = ui.g;
        const float W = ui.W, H = ui.H;
        // On the right the Vinewood picture stretched into a 3:2 box in the top corner and over it, in the bottom corner, a
        // character of the loading screens (kHeroes). On the left the logo and one list, as the game's own menu and every
        // other screen here; what is new and the mod's state under it.
        const Pic back = art::Backdrop(Pic::Back8);
        g.Picture(back, W - 482, 0, 482, 321, !art::IsOwn(back));
        Heroes(ui);
        g.Picture(Pic::Logo, 52, 36, 400, 400 / g.Aspect(Pic::Logo));

        update::Status up = update::Get();
        const game::Check& game = game::Current();
        std::wstring problem = Problem(game);
        // the installed mod's version in the bottom right corner, over the character (none before it is installed)
        if (!game.mod.empty() && game.mod != "?")
            g.Text(style::kBody, W - 24, H - 36, L"v" + Utf8ToWide(game.mod), colour::kWhite, Edge::Bold,
                   Align::Right);

        // the start, or what the player must do first
        bool working = up.phase == update::Phase::Working;
        std::wstring startLabel = TR(L"Начать игру", L"Start game");
        ui::PageId startTo = ui::PageId::Start;
        if (game::CurrentDir().empty() || !game.files || game.exeKind == game::Exe::Missing || game.exeKind == game::Exe::Other) {
            startLabel = TR(L"Выбрать папку", L"Choose the folder"), startTo = ui::PageId::Folders;
        } else if (game.mod.empty()) {
            startLabel = TR(L"Установить", L"Install"), startTo = ui::PageId::Install;
        }
        bool canStart = startTo != ui::PageId::Start || (!working && problem.empty());
        const std::pair<std::wstring, ui::PageId> menu[] = {{startLabel, startTo},
                                                            {L"Skins", ui::PageId::Skins},
                                                            {TR(L"Моды", L"Mods"), ui::PageId::Mods},
                                                            {TR(L"Обновления", L"Updates"), ui::PageId::Updates},
                                                            {TR(L"Настройки", L"Options"), ui::PageId::Settings},
                                                            {TR(L"Помощь", L"Help"), ui::PageId::Help}};
        float y = 150;
        for (const auto& [label, page] : menu) {
            if (ui.Item(label, 0, y, page != startTo || canStart)) ui.Go(page);
            y += ui.ItemHeight();
        }
        const float barTop = Bar(ui, up, problem, 60, H - 78);
        // the news: the newest release's list, as the site shows it
        if (const release::Release* r = release::Latest()) {
            std::vector<std::wstring> items;
            for (auto& i : release::Titles(*r, !Russian())) items.push_back(Utf8ToWide(i));
            std::wstring title = TR(L"Что нового в ", L"What is new in ") + Utf8ToWide(r->version);
            widgets::News(ui, 60, y + 16, 460, barTop - 8, title, items);
        }
        if (up.phase == update::Phase::Done && !m_bannerShown) {
            m_bannerShown = true;
            m_bannerUntil = GetTickCount64() + 4500;
            ui::Play(ui::Sound::Mission);
        }
        if (m_bannerUntil > GetTickCount64()) Banner(ui, up);
        // no key hint here: the corner is the picture's side (the user's layout of 09.12)
    }

    // who stands on the screen: the game's characters, the player's or both (entities/art)
    void Cast() {
        std::vector<art::Place> cast;
        for (int i : art::Heroes()) cast.push_back(art::PlaceOf(art::All()[i]));
        if (cast.empty() || art::Current() == art::Mode::Mixed) cast.insert(cast.end(), std::begin(kHeroes), std::end(kHeroes));
        auto same = [](const art::Place& a, const art::Place& b) { return a.pic == b.pic && a.right == b.right && a.h == b.h && a.down == b.down; };
        if (std::equal(cast.begin(), cast.end(), m_heroes.begin(), m_heroes.end(), same)) return;
        m_heroes = std::move(cast);
        m_next = -1;
        m_hero = (int)((g_fixedHero >= 0 ? (unsigned)g_fixedHero : m_rng()) % m_heroes.size());
    }

    void Heroes(ui::Ui& ui) {
        uint64_t now = GetTickCount64();
        const int count = (int)m_heroes.size();
        if (m_next < 0 && count > 1 && now >= m_heroAt) {
            if (now - m_heroAt >= kHeroFades) m_heroAt = now + kHeroStays;  // back from minimized: a whole wait first
            else m_next = (m_hero + 1 + (int)(m_rng() % (unsigned)(count - 1))) % count;  // any but the one shown
        }
        float t = m_next < 0 ? 0 : (float)(now - m_heroAt) / kHeroFades;
        if (t >= 1) m_hero = m_next, m_next = -1, m_heroAt = now + kHeroStays;
        const art::Place& a = m_heroes[m_hero];
        float ax = ui.W - a.right - a.w, ay = ui.H - a.h + a.down;
        if (m_next < 0) return ui.g.Picture(a.pic, ax, ay, a.w, a.h);
        const art::Place& b = m_heroes[m_next];
        t = t * t * (3 - 2 * t);  // eased at both ends
        ui.g.Mix(a.pic, ax, ay, a.w, a.h, b.pic, ui.W - b.right - b.w, ui.H - b.h + b.down, b.w, b.h, t);
    }

    static std::wstring Problem(const game::Check& c) {
        if (game::CurrentDir().empty() || !c.files) return TR(L"Игра не найдена", L"The game is not found");
        if (c.exeKind == game::Exe::Other) return TR(L"Нужна GTA SA 1.0 US", L"GTA SA 1.0 US is needed");
        if (c.inModloader) return TR(L"Уберите coop.asi из modloader", L"Take coop.asi out of modloader");
        return L"";
    }

    // What the player should know before the game starts, one at a time, with the way to put it right
    struct Notice {
        const wchar_t *text = nullptr, *link = nullptr;
        std::function<void(ui::Ui&)> act;
    };
    Notice Find(const game::Check& c) {
        if (c.mod.empty()) return {};
        if (c.disabled)
            return {TR(L"Мод выключен", L"The mod is off"), TR(L"Включить", L"Turn on"), [](ui::Ui&) {
                        DWORD error = 0;
                        game::SetModEnabled(true, error);
                    }};
        if (c.loader != game::Loader::Present)
            return {TR(L"Нет загрузчика ASI", L"No ASI loader"), TR(L"Установить загрузчик", L"Install the loader"), [this](ui::Ui&) {
                        if (std::wstring problem = widgets::PutLoaderHere(); !problem.empty())
                            m_ask.Ask(TR(L"Не получилось", L"It did not work"), problem, {TR(L"Понятно", L"All right")}, [](int) {});
                    }};
        if (const settings::Folder* f = settings::Current(); c.scaled && f && !f->noDisplay)
            return {TR(L"Экран увеличен", L"The screen is enlarged"), TR(L"Исправить запуск", L"Fix the start"), [this](ui::Ui&) {
                        m_ask.Ask(TR(L"Экран увеличен", L"The screen is enlarged"), widgets::DisplayText(),
                                  {TR(L"Исправить", L"Fix"), TR(L"Не сейчас", L"Not now")}, [](int answer) {
                                      if (answer == 0) return void(widgets::FixDisplayHere(true));
                                      if (settings::Folder* here = settings::Current()) here->noDisplay = true, settings::Save();
                                  });
                    }};
        if (m_clashDir != game::CurrentDir()) m_clash = !mods::Conflicts().empty(), m_clashDir = game::CurrentDir();
        if (m_clash) return {TR(L"Есть мешающие моды", L"Some mods clash"), TR(L"Посмотреть моды", L"See the mods"), [](ui::Ui& ui) { ui.Go(ui::PageId::Mods); }};
        return {};
    }

    // another co-op mod gives way to SA:Together in its folder
    void Replace() {
        m_ask.Ask(L"SA:Together", TR(L"В этой папке стоит другой кооперативный мод. SA:Together заменит его, настройки и сохранения останутся.",
                                     L"This folder has another co-op mod. SA:Together takes its place, your settings and saves stay."),
                  {TR(L"Заменить", L"Change"), TR(L"Отмена", L"Cancel")}, [](int answer) {
                      if (answer == 0) update::Run(false);
                  });
    }

    // Returns where it begins: the news stay above
    float Bar(ui::Ui& ui, const update::Status& up, const std::wstring& problem, float x, float y) {
        const game::Check& game = game::Current();
        std::wstring version = game.mod.empty() ? L"" : TR(L"Версия ", L"Version ") + Utf8ToWide(game.mod);
        if (!problem.empty()) {
            return widgets::Status(ui, x, y, kStatusW, problem, colour::kError, L"", -1);
        }
        float top = y;
        constexpr float kLink = 30;
        switch (up.phase) {
        case update::Phase::Working:
            top = widgets::Status(ui, x, y, kStatusW,
                            (up.install ? TR(L"Установка ", L"Installing ") : TR(L"Обновление ", L"Updating to ")) + Utf8ToWide(up.latest),
                            colour::kSelected, up.total ? Mb(up.done) + TR(L" из ", L" of ") + Mb(up.total) : L"",
                            up.total ? (float)up.done / (float)up.total : 0.02f);
            break;
        case update::Phase::Failed:
            top = widgets::Status(ui, x, y, kStatusW, up.error, colour::kError, L"", -1);
            if (up.needsAdmin) {
                if (ui.Link(TR(L"Запустить от администратора", L"Run as administrator"), x, top - kLink)) RelaunchAsAdmin();
            } else if (ui.Link(TR(L"Повторить", L"Try again"), x, top - kLink)) {
                update::Retry();
            }
            return top - kLink;
        case update::Phase::Available:
            if (game.foreign) {  // another mod, not an older version of this one
                top = widgets::Status(ui, x, y, kStatusW, TR(L"Здесь другой мод", L"Another mod here"), colour::kSelected, version, 0);
                if (ui.Link(TR(L"Заменить на SA:Together", L"Change to SA:Together"), x, top - kLink)) Replace();
                return top - kLink;
            }
            top = widgets::Status(ui, x, y, kStatusW, TR(L"Вышла версия ", L"Version ") + Utf8ToWide(up.latest) + TR(L"", L" is out"),
                                  colour::kSelected, L"", 0);
            if (!game.mod.empty() && ui.Link(TR(L"Обновить", L"Update"), x, top - kLink)) update::Run(false);
            return top - kLink;
        default:
            if (Notice notice = Find(game); notice.text) {
                top = widgets::Status(ui, x, y, kStatusW, notice.text, colour::kGold, L"", 1);
                if (ui.Link(notice.link, x, top - kLink)) notice.act(ui);
                return top - kLink;
            }
            top = widgets::Status(ui, x, y, kStatusW, game.mod.empty() ? TR(L"Мод не установлен", L"The mod is not installed") : TR(L"Всё готово", L"All set"),
                            game.mod.empty() ? colour::kError : colour::kSelected, version, game.mod.empty() ? 0 : 1);
        }
        return top;
    }

    void Banner(ui::Ui& ui, const update::Status& up) {
        auto& g = ui.g;
        float cx = ui.W / 2, y = 250;
        g.Text(style::kPassed, cx, y, TR(L"Миссия пройдена!", L"Mission passed!"), colour::kGold, Edge::Bold, Align::Center);
        y += g.LineHeight(style::kPassed) + 6;
        g.Text(style::kPrice, cx, y, L"SA:Together " + Utf8ToWide(up.latest) + (up.install ? TR(L" установлен", L" installed") : TR(L" обновлён", L" updated")),
               colour::kWhite, Edge::Bold, Align::Center);
        y += g.LineHeight(style::kPrice) + 6;
        g.Text(style::kPriceSmall, cx, y, TR(L"Респект +", L"Respect +"), colour::kWhite, Edge::Bold, Align::Center);
    }

    widgets::Question m_ask;
    std::wstring m_clashDir;  // the folder whose mods m_clash tells of
    bool m_clash = false;
    bool m_bannerShown = false;
    ULONGLONG m_bannerUntil = 0;
    std::minstd_rand m_rng;
    std::vector<art::Place> m_heroes;
    int m_hero = 0, m_next = -1;                      // m_heroes: shown, dissolving in (-1: none)
    uint64_t m_heroAt = GetTickCount64() + kHeroStays;  // the next change; during one, when it began
};

}  // namespace

std::unique_ptr<ui::Page> MakeMain() { return std::make_unique<Main>(); }

void FixHeroes(int n) { g_fixedHero = n; }

}  // namespace coop::launcher::pages
