#pragma once
#include <windows.h>

#include <string>

#include "shared/i18n/Lang.h"

namespace launcher {

// The top of the window: the name, the installed version, the language buttons (ES | EN | RU), the line of the update
// check (or the banner of a new version) and the tabs.
class Header {
public:
    static constexpr int kIdLang = 1000;  // + 0 ES, 1 EN, 2 RU
    static constexpr int kIdBanner = 1010;
    static constexpr int kIdTab = 1020;  // + 0..3
    static constexpr int kTabs = 4;

    enum class Update { Checking, Latest, Offline, Available, Published /* no mod installed: the newest one */ };

    void Create(HWND parent);
    void Retext();  // the language changed, or the installed version
    void SetLang(Lang lang);
    void SelectTab(int tab);
    void ShowTabs(bool on);  // hidden on the first installation's screens
    void SetUpdate(Update state, const std::string& version);  // version: the newest, or the installed one

private:
    HWND m_title = nullptr, m_sub = nullptr, m_status = nullptr, m_banner = nullptr;
    HWND m_lang[3] = {}, m_tabs[kTabs] = {};
    Update m_update = Update::Checking;
    std::string m_version;
};

}  // namespace launcher
