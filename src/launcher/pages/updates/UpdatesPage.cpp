#include "pages/updates/UpdatesPage.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "common/lib/util/Util.h"
#include "entities/game/Game.h"
#include "entities/release/Releases.h"
#include "features/update/Update.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/shell/Shell.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/question/Question.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

constexpr float kLeft = 90, kText = 736;         // the notes' column, as wide as the site's
constexpr float kRowX = 30, kRowW = kText + 120;  // a version's row: its date ends where the text does
constexpr float kIndent = 20;                    // an item's text stands right of its dot
constexpr float kCodePad = 5;                    // the grey box of `code` around its text
// From this version on the updates are signed and the secrets sealed (HISTORIAL, 2.0.3): a yellow mark with a padlock.
// Older ones get a red one: they lack those protections and some of their faults are fixed since
constexpr const char* kSaferSince = "2.0.3";
constexpr Colour kSaferBack = 0xFFE0B030, kSaferText = 0xFF1C1C1C;
constexpr Colour kOlderBack = colour::kError, kOlderText = colour::kWhite;
constexpr Colour kLatestBack = 0xFF4CB860, kLatestText = 0xFF0E1E10;  // the newest one, always green whatever its age
constexpr Colour kPreBack = 0xFF9B5FD6, kPreText = 0xFF140A22;  // a test (pre2.1.0): purple, not a version
constexpr Style kMark{Face::Text, 16.0f, false, 1.25f};  // the text font: the menu's capitals were too wide for Russian

// The mark right of a version's name in its row: green on the newest, else yellow or red by its age
void SafetyMark(Painter& g, const std::string& version, bool latest, bool pre, float x, float y) {
    if (pre) {
        const std::wstring text = L"pre";
        const float h = g.LineHeight(kMark) + 4, w = g.Width(kMark, text) + 20;
        g.Fill(x, y, w, h, kPreBack);
        g.Text(kMark, x + 10, y + 2, text, kPreText);
        return;
    }
    const bool safer = release::Compare(version, kSaferSince) >= 0;
    std::wstring text = latest  ? TR(L"Последняя версия", L"Latest version")
                        : safer ? TR(L"Надёжнее", L"Safer")
                                : TR(L"Менее надёжная", L"Less safe");
    const float h = g.LineHeight(kMark) + 4, lock = safer ? 18 : 0, w = g.Width(kMark, text) + 20 + lock;
    g.Fill(x, y, w, h, latest ? kLatestBack : safer ? kSaferBack : kOlderBack);
    const Colour ink = latest ? kLatestText : safer ? kSaferText : kOlderText;
    if (safer) {  // a padlock: its body and the shackle over it
        float lx = x + 9, ly = y + h / 2 - 1;
        g.Fill(lx, ly, 12, 9, ink);
        g.Line(lx + 2.5f, ly, lx + 2.5f, ly - 4, 2, ink);
        g.Line(lx + 9.5f, ly, lx + 9.5f, ly - 4, 2, ink);
        g.Line(lx + 2.5f, ly - 4, lx + 4.5f, ly - 7, 2, ink);
        g.Line(lx + 9.5f, ly - 4, lx + 7.5f, ly - 7, 2, ink);
        g.Line(lx + 4.5f, ly - 7, lx + 7.5f, ly - 7, 2, ink);
    }
    g.Text(kMark, x + 10 + lock, y + 2, text, ink);
}

std::wstring Day(const std::string& iso) {  // 2026-12-04 -> 04/12/2026, 2026-12-04, 04.12.2026
    int month = iso.size() == 10 ? atoi(iso.c_str() + 5) : 0;
    if (month < 1 || month > 12) return Utf8ToWide(iso);
    std::string year = iso.substr(0, 4), day = iso.substr(8);
    if (Russian()) return Utf8ToWide(day + "." + iso.substr(5, 2) + "." + year);
    if (CurrentLanguage() == Language::Spanish) return Utf8ToWide(day + "/" + iso.substr(5, 2) + "/" + year);
    return Utf8ToWide(iso);  // "Dec 13, 2026" did not fit beside the chosen version
}

// The text of one version as the site shows it, set in lines once: its lists under their headings, the **title** of an
// item and `code` in the menu's light blue
class Notes {
public:
    float height = 0;

    void Set(Painter& g, const release::Release& r, bool installed) {
        if (m_set && m_of == r && m_installed == installed) return;
        m_of = r, m_installed = installed, m_set = true;
        m_lines.clear();
        height = 6;
        if (installed) Plain(TR(L"Эта версия стоит у вас.", L"This is the version you have."), colour::kSelected);
        const auto& notes = r.Notes(!Russian());
        if (notes.empty()) Plain(TR(L"Список изменений на странице версии.", L"The changes are on the version's page."), colour::kDim);
        for (const release::Section& s : notes) {
            height += 8;
            m_lines.push_back({height, false, {{0, 0, Utf8ToWide(s.title), Look::Heading}}});
            height += g.LineHeight(style::kLabel) + 10;
            for (const std::string& item : s.items) Item(g, Utf8ToWide(item));
            height += 6;
        }
    }

    // from y down; only the lines between top and bottom
    void Draw(Painter& g, float y, float top, float bottom) const {
        const float lh = g.LineHeight(style::kBody);
        for (const Line& l : m_lines) {
            float at = y + l.y;
            if (at + lh < top || at > bottom) continue;
            if (l.dot) g.Dot(kLeft + 7, at + lh / 2, 2, colour::kGray);
            for (const Piece& p : l.pieces) {
                if (p.look == Look::Heading) {
                    g.Text(style::kLabel, kLeft, at, p.text, colour::kSelected);
                    continue;
                }
                if (p.look == Look::Code) g.Fill(kLeft + p.x - kCodePad, at + 2, p.w + 2 * kCodePad, lh - 4, 0x1FFFFFFF);
                g.Text(style::kBody, kLeft + p.x, at, p.text,
                       p.look == Look::Text ? colour::kGray : p.look == Look::Dim ? colour::kDim : colour::kSelected);
            }
        }
    }

private:
    enum class Look { Text, Title, Code, Heading, Dim };
    struct Piece {
        float x, w;
        std::wstring text;
        Look look;
    };
    struct Line {
        float y;
        bool dot;
        std::vector<Piece> pieces;
    };

    void Plain(const wchar_t* text, Colour c) {
        m_lines.push_back({height, false, {{0, 0, text, c == colour::kDim ? Look::Dim : Look::Title}}});
        height += Gfx().LineHeight(style::kBody) + 6;
    }

    // Words over lines no wider than the column. A word may be of several pieces («`[voice]`,»), they stay together.
    void Item(Painter& g, const std::wstring& s) {
        const float gap = g.Width(style::kBody, L" ");
        m_lines.push_back({height, true, {}});
        float x = kIndent;  // where the line ends so far
        std::vector<Piece> word;
        std::wstring text;
        bool title = false, code = false;
        auto cut = [&] {
            if (text.empty()) return;
            Look look = code ? Look::Code : title ? Look::Title : Look::Text;
            word.push_back({0, g.Width(style::kBody, text), text, look});
            text.clear();
        };
        auto place = [&] {
            float w = 0;
            for (const Piece& p : word) w += p.w + (p.look == Look::Code ? 2 * kCodePad : 0);
            if (x > kIndent && x + gap + w > kText) {
                height += g.LineHeight(style::kBody);
                m_lines.push_back({height, false, {}});
                x = kIndent;
            }
            std::vector<Piece>& line = m_lines.back().pieces;
            bool first = x > kIndent;  // a space stands before the word's first piece
            for (Piece& p : word) {
                if (first && !line.empty() && line.back().look == p.look) {  // one run of one look is drawn at once
                    Piece& run = line.back();
                    run.text += L" " + p.text, run.w += gap + p.w;
                    x = run.x + run.w + (run.look == Look::Code ? kCodePad : 0);
                } else {
                    if (first) x += gap;
                    if (p.look == Look::Code) x += kCodePad;
                    p.x = x, x += p.w + (p.look == Look::Code ? kCodePad : 0);
                    line.push_back(std::move(p));
                }
                first = false;
            }
            word.clear();
        };
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == L'`') {
                cut(), code = !code;
            } else if (!code && s.compare(i, 2, L"**") == 0) {
                cut(), title = !title, ++i;
            } else if (s[i] == L' ') {
                cut();
                if (!word.empty()) place();
            } else {
                text += s[i];
            }
        }
        cut();
        if (!word.empty()) place();
        height += g.LineHeight(style::kBody) + 4;
    }

    release::Release m_of;
    bool m_installed = false, m_set = false;
    std::vector<Line> m_lines;
};

// The releases as the game's list of saves, newest first; the open one shows its whole text under it (the site's
// «Обновления»). The list is GitHub's, so a new version comes into it by itself.
class Updates : public ui::Page {
public:
    Updates() { release::Fetch(); }
    bool Busy() const override { return update::Working() || release::Status() == release::State::Loading; }
    uint64_t FrameAt() const override { return m_at == m_to ? 0 : GetTickCount64() + 15; }

    bool Modal() const override { return m_ask.Open(); }
    void Frame(ui::Ui& ui) override {
        ui.Mute(m_ask.Open(), m_ask.Under());
        Content(ui);
        ui.Mute(false);
        m_ask.Frame(ui);
    }

private:
    void Content(ui::Ui& ui) {
        auto& g = ui.g;
        widgets::Screen(ui, TR(L"Обновления", L"Updates"), Pic::Back2, L"");
        const auto& all = release::All();
        if (all.empty()) {
            bool loading = release::Status() == release::State::Loading;
            g.Text(style::kBody, kLeft, 150,
                   loading ? TR(L"Загружаем список версий...", L"Loading the versions...") : TR(L"Нет связи с GitHub.", L"No connection to GitHub."),
                   loading ? colour::kDim : colour::kError);
            if (!loading && ui.Link(TR(L"Повторить", L"Try again"), kLeft, 184)) release::Fetch();
        } else {
            List(ui, all);
        }
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
        if (m_run) Progress(ui, 480, ui.H - 106);
    }

    // how the installation goes, beside «Назад»
    void Progress(ui::Ui& ui, float x, float y) {
        update::Status up = update::Get();
        if (up.phase == update::Phase::Working)
            widgets::Status(ui, x, y, 400, TR(L"Установка ", L"Installing ") + Utf8ToWide(up.latest), colour::kSelected,
                            up.total ? std::to_wstring(up.done >> 20) + TR(L" из ", L" of ") + std::to_wstring(up.total >> 20) + TR(L" МБ", L" MB") : L"",
                            up.total ? (float)up.done / (float)up.total : 0.02f);
        else if (up.phase == update::Phase::Failed)
            ui.g.Wrapped(style::kBody, x, y, 420, up.error, colour::kError);
        else if (up.phase == update::Phase::Done)
            ui.g.Text(style::kBody, x, y, TR(L"Готово: стоит версия ", L"Done: the version is ") + Utf8ToWide(game::Current().mod), colour::kSelected);
    }

    // than: newer than the mod there is (1), the same (0), older (-1)
    void Put(const release::Release& r, int than) {
        auto run = [this, version = r.version, than] {
            m_run = true;
            if (than == 0) update::Run(true);
            else update::Run(false, version);
        };
        const game::Check& c = game::Current();
        std::wstring name = L"SA:Together " + Utf8ToWide(r.version), text;
        if (c.foreign) text = TR(L"В этой папке стоит другой кооперативный мод. SA:Together заменит его, настройки и сохранения останутся.",
                                 L"This folder has another co-op mod. SA:Together takes its place, your settings and saves stay.");
        else if (than < 0) text = TR(L"Старая версия может работать хуже и не понимать новые файлы. Лаунчер больше не будет сам обновлять эту папку.",
                                     L"An older version may be less stable and not understand newer files. The launcher stops updating this folder by itself.");
        if (!c.foreign && !c.mod.empty() && c.mod != "?" && c.mod.substr(0, c.mod.find('.')) != r.version.substr(0, r.version.find('.')))
            text += (text.empty() ? L"" : L"\n") + std::wstring(TR(L"Играть вместе можно только с той же версией у всех.", L"To play together everybody needs the same version."));
        if (text.empty()) return run();
        m_ask.Ask(name, text, {TR(L"Установить", L"Install"), TR(L"Отмена", L"Cancel")},
                  [run](int answer) {
                      if (answer == 0) run();
                  }, than < 0 ? 1 : 0);
    }

    void List(ui::Ui& ui, const std::vector<release::Release>& all) {
        auto& g = ui.g;
        const float top = 128, bottom = ui.H - 124, view = bottom - top, row = ui.ItemHeight();
        const int count = (int)all.size();
        if (m_open >= count) m_open = -1;
        const float links = g.LineHeight(style::kSmall) + 14;  // what can be done with the open version, right under its row
        float body = 0;  // its links and its text
        if (m_open >= 0) {
            m_notes.Set(g, all[m_open], all[m_open].version == game::Current().mod);
            body = links + m_notes.height + 18;
        }
        auto rowY = [&](int i) { return i * row + (m_open >= 0 && i > m_open ? body : 0); };
        const float most = std::max(0.0f, rowY(count - 1) + row + (m_open == count - 1 ? body : 0) - view);

        // the wheel and the keys move the list, a focus moved by the keyboard brings its row into sight
        const ui::Input& in = ui.In();
        float to = m_to - in.wheel * 90;
        if (in.key == VK_NEXT) to += view - row;
        if (in.key == VK_PRIOR) to -= view - row;
        if (in.key == VK_HOME) to = 0;
        if (in.key == VK_END) to = most;
        const float linkY = m_open >= 0 ? rowY(m_open) + row + 4 : 0;
        int focus = ui.Focus();
        // the keyboard's way: the rows down to the open one, its two links, the other rows
        const bool onLink = m_open >= 0 && (focus == m_open + 1 || focus == m_open + 2);
        const int at = m_open >= 0 && focus > m_open ? focus - 2 : focus;
        if (focus != m_focus && !in.moved && (onLink || at < count)) {
            float y = onLink ? linkY : rowY(at);
            to = std::clamp(to, y + 2 * row - view, y - row);  // clear of the fades
        }
        m_focus = focus;
        m_to = std::clamp(to, 0.0f, most);
        uint64_t now = GetTickCount64();
        m_at += (m_to - m_at) * (1 - std::exp((float)(m_since - (int64_t)now) / 60.0f));
        if (std::fabs(m_to - m_at) < 0.5f) m_at = m_to;
        m_since = (int64_t)now;

        int chosen = -1, latest = -1;
        for (int i = 0; i < count; ++i)
            if (!all[i].pre && (latest < 0 || release::Compare(all[i].version, all[latest].version) > 0)) latest = i;
        ui.Within({0, top, kRowX + kRowW, view});
        for (int i = 0; i < count; ++i) {
            const release::Release& r = all[i];
            float y = top + rowY(i) - m_at;
            std::wstring name = TR(L"Версия ", L"Version ") + Utf8ToWide(r.version);  // "SA:Together" left no room for the mark
            // the date in the small letters at the row's end: in the item's size it left no room for the mark
            if (ui.Row(name, L"", kRowX, y, kRowW)) chosen = i;
            const float small = g.LineHeight(style::kSmall);
            SafetyMark(g, r.version, i == latest, r.pre, ui.ItemWidth(name) + kRowX + 18, y + (row - g.LineHeight(kMark) - 4) / 2);
            const bool lit = ui.Focus() == (m_open >= 0 && i > m_open ? i + 2 : i);
            g.Text(style::kSmall, kRowX + kRowW - 60, y + (row - small) / 2, Day(r.date), lit ? colour::kSelected : colour::kNormal,
                   Edge::Bold, Align::Right);
            if (i != m_open) continue;
            const std::string& have = game::Current().mod;
            int than = have.empty() || have == "?" ? 1 : release::Compare(r.version, have);
            std::wstring put = than > 0 ? TR(L"Установить", L"Install") : than < 0 ? TR(L"Вернуть эту версию", L"Go back to this version") : TR(L"Переустановить", L"Install again");
            if (r.pre) {  // a test is installed by hand: its zip, unsigned, is not the launcher's to put
                put = TR(L"Скачать архив (ручная установка)", L"Download the zip (manual install)");
                if (ui.Link(put, kLeft, top + linkY - m_at) && !r.zipUrl.empty()) shell::Open(Utf8ToWide(r.zipUrl));
            } else if (ui.Link(put, kLeft, top + linkY - m_at) && !update::Working()) {
                Put(r, than);
            }
            if (ui.Link(TR(L"Подробно на GitHub", L"Details on GitHub"), kLeft + g.Width(style::kSmall, put) + 40, top + linkY - m_at)) shell::Open(Utf8ToWide(r.url));
            m_notes.Draw(g, y + row + links, top, bottom);
        }
        for (int i = 0; i < 12; ++i) {  // the text fades where it goes on, above and below
            const Colour shade = (Colour)(230 - i * 19) << 24;
            if (m_at < most) g.Fill(0, bottom - 3 * (i + 1), kRowX + kRowW, 3, shade);
            if (m_at > 0) g.Fill(0, top + 3 * i, kRowX + kRowW, 3, shade);
        }
        ui.Within({});
        if (most > 0) {  // where in the list we are
            ui.hint = TR(L"Колесо или PgUp и PgDn - листать", L"Wheel or PgUp and PgDn - scroll");
            float part = view * view / (view + most);
            g.Fill(kLeft + kText + 24, top, 3, view, 0x404A5A6B);
            g.Fill(kLeft + kText + 24, top + (view - part) * m_at / most, 3, part, colour::kNormal);
        }
        if (chosen >= 0) {  // opened: its row comes up, the text under it
            m_open = chosen == m_open ? -1 : chosen;
            m_at = m_to = std::max(0, chosen - 1) * row;
            m_focus = chosen;
            ui.SetFocus(chosen);  // the links are elsewhere now: the cross stays on its row
        }
    }

    Notes m_notes;
    widgets::Question m_ask;
    bool m_run = false;  // an installation was started here: how it goes stays on the page
    int m_open = 0, m_focus = 0;   // the open version, -1: none; the focus of the last pass
    float m_at = 0, m_to = 0;      // the list's top: shown, and where it glides to
    int64_t m_since = 0;           // GetTickCount64() of the last pass
};

}  // namespace

std::unique_ptr<ui::Page> MakeUpdates() { return std::make_unique<Updates>(); }

}  // namespace coop::launcher::pages
