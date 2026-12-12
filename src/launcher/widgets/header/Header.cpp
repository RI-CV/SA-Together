#include "widgets/header/Header.h"

#include "common/lib/util/Util.h"
#include "entities/game/Game.h"
#include "shared/ui/Page.h"
#include "shared/ui/Theme.h"

namespace launcher {

void Header::Create(HWND parent) {
    using namespace ui;
    m_title = MakeLabel(parent, Text::Title, kMargin - 2, 2, 360, 46, Font::Title);  // the logo, outlined as the game's
    SetText(m_title, L"SA:Together");
    m_sub = MakeLabel(parent, Text::Muted, kMargin + 2, 48, 560, 20, Font::Small);
    const wchar_t* codes[3] = {L"ES", L"EN", L"RU"};
    for (int i = 0; i < 3; ++i) {
        m_lang[i] = MakeButton(parent, kIdLang + i, Button::Lang, kWidth - kMargin - (3 - i) * 52 + 6, 21, 46, 30, Font::Bold);
        SetText(m_lang[i], codes[i]);
    }
    m_status = MakeLabel(parent, Text::Muted, kMargin + 2, 92, kWidth - 2 * kMargin, 22);
    m_banner = MakeButton(parent, kIdBanner, Button::Banner, kMargin, 84, kWidth - 2 * kMargin, 38, Font::Big);
    for (int i = 0; i < kTabs; ++i) m_tabs[i] = MakeButton(parent, kIdTab + i, Button::Tab, kMargin + i * 136, 132, 128, 38, Font::Bold);
    for (HWND h : {m_title, m_sub, m_status, m_lang[0], m_lang[1], m_lang[2], m_tabs[0], m_tabs[1], m_tabs[2], m_tabs[3]})
        ShowWindow(h, SW_SHOW);
}

void Header::Retext() {
    using namespace ui;
    std::string installed = game::InstalledVersion();
    std::wstring sub = installed.empty() ? Tr(S::NotInstalled) : Fmt(Tr(S::InstalledVersion), coop::Utf8ToWide(installed).c_str());
    if (game::ExeFound()) sub += std::wstring(L"   ·   ") + Tr(S::GameFound);
    SetText(m_sub, sub);
    const S tabs[kTabs] = {S::TabHome, S::TabSkins, S::TabMods, S::TabVersions};
    for (int i = 0; i < kTabs; ++i) SetText(m_tabs[i], Tr(tabs[i]));
    SetUpdate(m_update, m_version);
}

void Header::SetLang(Lang lang) {
    for (int i = 0; i < 3; ++i) ui::SetSelected(m_lang[i], i == (int)lang);
}

void Header::ShowTabs(bool on) {
    for (HWND t : m_tabs) ShowWindow(t, on ? SW_SHOW : SW_HIDE);
}

void Header::SelectTab(int tab) {
    for (int i = 0; i < kTabs; ++i) ui::SetSelected(m_tabs[i], i == tab);
}

void Header::SetUpdate(Update state, const std::string& version) {
    m_update = state;
    m_version = version;
    std::wstring v = coop::Utf8ToWide(version);
    if (state == Update::Available) {
        ui::SetText(m_banner, Fmt(Tr(S::NewVersion), v.c_str()));
        ShowWindow(m_status, SW_HIDE);
        ShowWindow(m_banner, SW_SHOW);
        InvalidateRect(m_banner, nullptr, FALSE);
        return;
    }
    ShowWindow(m_banner, SW_HIDE);
    ui::SetTextKind(m_status, state == Update::Latest ? ui::Text::Ok : ui::Text::Muted);
    ui::SetText(m_status, state == Update::Checking    ? Tr(S::Checking)
                          : state == Update::Offline   ? Tr(S::Offline)
                          : state == Update::Published ? Fmt(Tr(S::LatestIs), v.c_str())
                                                       : Fmt(Tr(S::UpToDate), v.c_str()));
    ShowWindow(m_status, SW_SHOW);
}

}  // namespace launcher
