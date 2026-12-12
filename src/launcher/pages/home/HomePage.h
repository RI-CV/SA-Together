#pragma once
#include "shared/ui/Page.h"

namespace launcher {

// Play, the mod's switch (coop.asi <-> coop.asi.disabled) and what the launcher does when the game starts.
class HomePage : public ui::Page {
public:
    void Create(HWND parent) override;
    void Retext() override;
    void Refresh() override;
    bool OnCommand(int id) override;

protected:
    bool Visible(HWND h) const override;

private:
    HWND m_play = nullptr, m_modToggle = nullptr, m_modLabel = nullptr, m_modHint = nullptr;
    HWND m_closeToggle = nullptr, m_closeLabel = nullptr, m_exe = nullptr, m_folder = nullptr, m_tips = nullptr;
    HWND m_loader = nullptr, m_loaderButton = nullptr;  // no ASI loader: the game would not load coop.asi
    bool m_noLoader = false;
};

}  // namespace launcher
