#pragma once
#include <vector>

#include "features/mods/Mods.h"
#include "shared/ui/Page.h"

namespace launcher {

// The game's other mods (.asi, .cs, .cleo): add, enable, disable, delete.
class ModsPage : public ui::Page {
public:
    void Create(HWND parent) override;
    void Retext() override;
    void Refresh() override;
    bool OnCommand(int id) override;
    bool OnNotify(const NMHDR* nm) override;

private:
    const mods::Item* Selected();
    void Toggle();
    HWND m_info = nullptr, m_list = nullptr;
    HWND m_add = nullptr, m_toggle = nullptr, m_delete = nullptr, m_refresh = nullptr, m_open = nullptr;
    std::vector<mods::Item> m_items;
};

}  // namespace launcher
