#include "pages/mods/ModsPage.h"

#include "entities/game/Game.h"
#include "shared/config/Settings.h"
#include "shared/i18n/Lang.h"
#include "shared/ui/Theme.h"

namespace launcher {

namespace {
using namespace ui;
constexpr int kIdList = 1300, kIdAdd = 1301, kIdToggle = 1302, kIdDelete = 1303, kIdRefresh = 1304, kIdOpen = 1305;
constexpr int kListW = 620, kButtonsX = kMargin + kListW + 16;
}  // namespace

void ModsPage::Create(HWND parent) {
    using namespace ui;
    m_parent = parent;
    m_info = Add(MakeLabel(parent, Text::Muted, kMargin, kContentTop, kWidth - 2 * kMargin, 20));
    int top = kContentTop + 28;
    m_list = Add(MakeList(parent, kIdList, kMargin, top, kListW, kHeight - kMargin - top));
    int w = kWidth - kMargin - kButtonsX;
    m_add = Add(MakeButton(parent, kIdAdd, Button::Primary, kButtonsX, top, w, 38, Font::Bold));
    m_toggle = Add(MakeButton(parent, kIdToggle, Button::Secondary, kButtonsX, top + 48, w, 38));
    m_delete = Add(MakeButton(parent, kIdDelete, Button::Danger, kButtonsX, top + 96, w, 38));
    m_refresh = Add(MakeButton(parent, kIdRefresh, Button::Secondary, kButtonsX, top + 144, w, 38));
    m_open = Add(MakeButton(parent, kIdOpen, Button::Secondary, kButtonsX, top + 192, w, 38));
    Retext();
}

void ModsPage::Retext() {
    using namespace ui;
    SetText(m_info, Tr(S::ModsInfo));
    SetText(m_add, Tr(S::AddMod));
    SetText(m_toggle, Tr(S::ToggleItem));
    SetText(m_delete, Tr(S::Delete));
    SetText(m_refresh, Tr(S::Refresh));
    SetText(m_open, Tr(S::OpenFolder));
    SetColumns(m_list, {{Tr(S::ColMod), 300}, {Tr(S::ColFolder), 170}, {Tr(S::ColState), 120}});
    Refresh();
}

void ModsPage::Refresh() {
    int keep = ui::SelectedRow(m_list);
    m_items = mods::List();
    ui::ClearList(m_list);
    for (size_t i = 0; i < m_items.size(); ++i) {
        const auto& m = m_items[i];
        ui::AddRow(m_list, {m.file, m.folder.empty() ? Tr(S::GameRoot) : m.folder + L"\\", Tr(m.enabled ? S::StateOn : S::StateOff)},
                   (LPARAM)i);
    }
    ui::SelectRow(m_list, keep);
}

const mods::Item* ModsPage::Selected() {
    int row = ui::SelectedRow(m_list);
    if (row < 0) return ui::Info(m_parent, Tr(S::SelectFirst)), nullptr;
    size_t i = (size_t)ui::RowData(m_list, row);
    return i < m_items.size() ? &m_items[i] : nullptr;
}

void ModsPage::Toggle() {
    const mods::Item* m = Selected();
    if (!m) return;
    if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning));
    DWORD err = 0;
    if (!mods::SetEnabled(*m, !m->enabled, err)) ui::Error(m_parent, Fmt(Tr(S::ErrFile), m->file.c_str(), err));
    Refresh();
}

bool ModsPage::OnCommand(int id) {
    switch (id) {
        case kIdAdd: {
            auto files = ui::PickFiles(m_parent, Tr(S::FilterMods), L"*.asi;*.cs;*.cleo");
            if (files.empty()) return true;
            if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning)), true;
            DWORD err = 0;
            std::wstring failed;
            int added = mods::Add(files, err, failed);
            std::wstring text = Fmt(Tr(S::ModsAdded), added);
            if (err) ui::Error(m_parent, text + L"\n\n" + Fmt(Tr(S::ErrFile), failed.c_str(), err));
            else ui::Info(m_parent, text);
            Refresh();
            return true;
        }
        case kIdToggle:
            Toggle();
            return true;
        case kIdDelete: {
            const mods::Item* m = Selected();
            if (!m) return true;
            if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning)), true;
            if (!ui::Confirm(m_parent, L"", Fmt(Tr(S::ConfirmDelete), m->file.c_str()), Tr(S::Delete), Tr(S::Cancel), true))
                return true;
            DWORD err = 0;
            if (!mods::Remove(*m, err)) ui::Error(m_parent, Fmt(Tr(S::ErrFile), m->file.c_str(), err));
            Refresh();
            return true;
        }
        case kIdRefresh:
            Refresh();
            return true;
        case kIdOpen:
            ui::OpenFolder(GameDir());
            return true;
    }
    return false;
}

bool ModsPage::OnNotify(const NMHDR* nm) {
    if (nm->hwndFrom != m_list || nm->code != NM_DBLCLK) return false;
    if (ui::SelectedRow(m_list) >= 0) Toggle();
    return true;
}

}  // namespace launcher
