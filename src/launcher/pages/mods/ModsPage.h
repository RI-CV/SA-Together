#pragma once
#include <vector>

#include "features/mods/Mods.h"
#include "shared/ui/Page.h"

namespace launcher {

// The game's other mods (.asi, .cs, .cleo): add, enable, disable, delete. Those that clash with SA:Together are marked,
// the selected one's reason below the list, and one button disables them all. Under it, the recommended mods: name,
// what they do and a button to their page (installed then with Add).
class ModsPage : public ui::Page {
public:
    void Create(HWND parent) override;
    void Retext() override;
    void Refresh() override;
    bool OnCommand(int id) override;
    bool OnNotify(const NMHDR* nm) override;

protected:
    bool Visible(HWND h) const override;

private:
    const mods::Item* Selected();
    void Toggle();
    void UpdateReason();
    HWND m_info = nullptr, m_list = nullptr, m_reason = nullptr;
    HWND m_add = nullptr, m_toggle = nullptr, m_delete = nullptr, m_refresh = nullptr, m_open = nullptr, m_disable = nullptr;
    std::vector<HWND> m_recNames, m_recTexts, m_recGet;
    HWND m_recTitle = nullptr;
    bool m_reasonShown = false;
    std::vector<mods::Item> m_items;
};

}  // namespace launcher
