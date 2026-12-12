#pragma once
#include <vector>

#include "entities/release/Release.h"
#include "shared/ui/Page.h"

namespace launcher {

namespace updater {
struct Result;
}

// The first installation: shown while there is no gta_sa.exe in the game folder (a launcher run from Downloads picks
// the folder) or no SA:Together in it. Offers the latest release in one click, with its notes, or another one.
class SetupPage : public ui::Page {
public:
    static constexpr int kIdChooseOther = 1502;  // handled by the window: the list of releases
    static constexpr int kIdFolderChanged = 1504;  // sent to the window after a new game folder
    static constexpr int kIdRetry = 1505;          // sent to the window: ask GitHub again

    void Create(HWND parent) override;
    void Retext() override;
    void Refresh() override;
    bool OnCommand(int id) override;

    void SetReleases(const std::vector<release::Release>& list, bool checked, bool ok);
    bool Busy() const { return m_busy; }
    void OnProgress(int stage, int perMille);
    bool OnInstalled(const updater::Result& r);  // true when the launcher has to quit for its own update

protected:
    bool Visible(HWND h) const override;

private:
    void PickFolder();
    void InstallLatest();
    HWND m_title = nullptr, m_text = nullptr, m_pick = nullptr, m_change = nullptr;
    HWND m_install = nullptr, m_other = nullptr, m_notes = nullptr, m_bar = nullptr;
    std::vector<release::Release> m_releases;
    bool m_checked = false, m_ok = false, m_busy = false;
};

}  // namespace launcher
