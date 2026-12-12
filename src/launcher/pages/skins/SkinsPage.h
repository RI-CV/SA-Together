#pragma once
#include <vector>

#include "features/skins/Skins.h"
#include "shared/ui/Page.h"
#include "widgets/model-view/ModelView.h"

namespace launcher {

// The player's own skins: add .dff/.txd pairs or a folder of them, enable, disable, delete; the chosen one's model beside
// the list, its buttons below it.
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
    void UpdatePreview();
    HWND m_info = nullptr, m_list = nullptr;
    HWND m_add = nullptr, m_addFolder = nullptr, m_toggle = nullptr, m_delete = nullptr, m_open = nullptr;
    std::vector<skins::Item> m_items;
    ModelView m_view;
};

}  // namespace launcher
