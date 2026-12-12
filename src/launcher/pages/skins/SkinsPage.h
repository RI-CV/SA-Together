#pragma once
#include <vector>

#include "features/skins/Skins.h"
#include "shared/ui/Page.h"

namespace launcher {

// The player's own skins: add .dff/.txd pairs or a folder of them, enable, disable, delete.
class SkinsPage : public ui::Page {
public:
    void Create(HWND parent) override;
    void Retext() override;
    void Refresh() override;
    bool OnCommand(int id) override;
    bool OnNotify(const NMHDR* nm) override;

private:
    const skins::Item* Selected();
    void Toggle();
    void Report(const skins::AddResult& r);
    HWND m_info = nullptr, m_list = nullptr;
    HWND m_add = nullptr, m_addFolder = nullptr, m_toggle = nullptr, m_delete = nullptr, m_open = nullptr;
    std::vector<skins::Item> m_items;
};

}  // namespace launcher
