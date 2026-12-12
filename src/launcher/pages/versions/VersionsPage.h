#pragma once
#include <vector>

#include "entities/release/Release.h"
#include "shared/ui/Page.h"

namespace launcher {

namespace updater {
struct Result;
}

// GitHub's releases: the list (upgrade or downgrade to any of them) and one release's view, with its notes, the
// warnings and the install with its progress.
class VersionsPage : public ui::Page {
public:
    static constexpr int kIdRefresh = 1404;    // handled by the window: it asks GitHub again
    static constexpr int kIdSetupBack = 1405;  // handled by the window: back to the first installation's screen

    void Create(HWND parent) override;
    void Retext() override;
    bool OnCommand(int id) override;
    bool OnNotify(const NMHDR* nm) override;

    void SetReleases(const std::vector<release::Release>& list, bool checked);
    void ShowList();
    void ShowDetail(size_t index);
    bool Busy() const { return m_busy; }
    // the list picked from the first installation's screen: a way back, and no installed version to compare with
    void SetSetupMode(bool on);
    void OnProgress(int stage, int perMille);
    // true when the launcher has to quit for its own update
    bool OnInstalled(const updater::Result& r);

protected:
    bool Visible(HWND h) const override;

private:
    void FillList();
    void FillDetail();
    void StartInstall();
    HWND m_info = nullptr, m_list = nullptr, m_details = nullptr, m_refresh = nullptr, m_setupBack = nullptr;
    HWND m_title = nullptr, m_warn = nullptr, m_notes = nullptr, m_bar = nullptr, m_install = nullptr, m_back = nullptr;
    std::vector<release::Release> m_releases;
    bool m_checked = false, m_detail = false, m_busy = false, m_warnShown = false, m_setup = false;
    size_t m_current = 0;
};

}  // namespace launcher
