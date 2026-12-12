#include "pages/skins/SkinsPage.h"

#include "entities/game/Game.h"
#include "shared/i18n/Lang.h"
#include "shared/ui/Theme.h"

namespace launcher {

namespace {
using namespace ui;
constexpr int kIdList = 1200, kIdAdd = 1201, kIdAddFolder = 1202, kIdToggle = 1203, kIdDelete = 1204, kIdOpen = 1205;
constexpr int kListW = 440, kSideX = kMargin + kListW + 16, kSideW = kWidth - kMargin - kSideX;
constexpr int kButtonH = 32, kGap = 6, kHalfW = (kSideW - kGap) / 2;
}  // namespace

void SkinsPage::Create(HWND parent) {
    using namespace ui;
    m_parent = parent;
    m_info = Add(MakeLabel(parent, Text::Muted, kMargin, kContentTop, kWidth - 2 * kMargin, 20));
    int top = kContentTop + 28, bottom = kHeight - kMargin;
    m_list = Add(MakeList(parent, kIdList, kMargin, top, kListW, bottom - top));
    // the model on top, the buttons in three rows under it
    int rows = bottom - 3 * kButtonH - 2 * kGap;
    Add(m_view.Create(parent, kSideX, top, kSideW, rows - 10 - top));
    m_add = Add(MakeButton(parent, kIdAdd, Button::Primary, kSideX, rows, kHalfW, kButtonH, Font::Bold));
    m_addFolder = Add(MakeButton(parent, kIdAddFolder, Button::Secondary, kSideX + kHalfW + kGap, rows, kHalfW, kButtonH));
    rows += kButtonH + kGap;
    m_toggle = Add(MakeButton(parent, kIdToggle, Button::Secondary, kSideX, rows, kHalfW, kButtonH));
    m_delete = Add(MakeButton(parent, kIdDelete, Button::Danger, kSideX + kHalfW + kGap, rows, kHalfW, kButtonH));
    rows += kButtonH + kGap;
    m_open = Add(MakeButton(parent, kIdOpen, Button::Secondary, kSideX, rows, kSideW, kButtonH));
    Retext();
}

void SkinsPage::Retext() {
    using namespace ui;
    SetText(m_info, Tr(S::SkinsInfo));
    SetText(m_add, Tr(S::AddSkins));
    SetText(m_addFolder, Tr(S::AddSkinFolder));
    SetText(m_toggle, Tr(S::ToggleItem));
    SetText(m_delete, Tr(S::Delete));
    SetText(m_open, Tr(S::OpenFolder));
    SetColumns(m_list, {{Tr(S::ColSkin), 200}, {Tr(S::ColState), 105}, {Tr(S::ColFiles), 105}});
    m_view.Retext();
    Refresh();
}

void SkinsPage::Refresh() {
    int keep = ui::SelectedRow(m_list);
    m_items = skins::List();
    ui::ClearList(m_list);
    for (size_t i = 0; i < m_items.size(); ++i) {
        const auto& s = m_items[i];
        ui::AddRow(m_list, {s.name, Tr(s.enabled ? S::StateOn : S::StateOff), Tr(s.complete ? S::FilesOk : S::FilesNoTxd)},
                   (LPARAM)i);
    }
    ui::SelectRow(m_list, keep);
    UpdatePreview();
}

void SkinsPage::UpdatePreview() {
    int row = ui::SelectedRow(m_list);
    size_t i = row >= 0 ? (size_t)ui::RowData(m_list, row) : m_items.size();
    if (i >= m_items.size()) return m_view.Clear();
    m_view.Show(skins::PathOf(m_items[i], L".dff"), skins::PathOf(m_items[i], L".txd"));
}

const skins::Item* SkinsPage::Selected() {
    int row = ui::SelectedRow(m_list);
    if (row < 0) return ui::Info(m_parent, Tr(S::SelectFirst)), nullptr;
    size_t i = (size_t)ui::RowData(m_list, row);
    return i < m_items.size() ? &m_items[i] : nullptr;
}

void SkinsPage::Toggle() {
    const skins::Item* s = Selected();
    if (!s) return;
    if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning));
    DWORD err = 0;
    if (!skins::SetEnabled(*s, !s->enabled, err)) ui::Error(m_parent, Fmt(Tr(S::ErrFile), s->name.c_str(), err));
    Refresh();
}

void SkinsPage::Report(const skins::AddResult& r) {
    std::wstring text = Fmt(Tr(S::SkinsAdded), r.added);
    if (!r.missingTxd.empty()) {
        std::wstring names;
        for (auto& n : r.missingTxd) names += (names.empty() ? L"" : L", ") + n;
        text += L"\n\n" + Fmt(Tr(S::SkinsNoTxd), names.c_str());
    }
    if (r.error) return ui::Error(m_parent, text + L"\n\n" + Fmt(Tr(S::ErrFile), r.failed.c_str(), r.error));
    ui::Info(m_parent, text);
}

bool SkinsPage::OnCommand(int id) {
    switch (id) {
        case kIdAdd: {
            auto files = ui::PickFiles(m_parent, Tr(S::FilterSkins), L"*.dff;*.txd");
            if (files.empty()) return true;
            Report(skins::AddFiles(files));
            Refresh();
            return true;
        }
        case kIdAddFolder: {
            std::wstring dir = ui::PickFolder(m_parent, Tr(S::PickSkinFolder));
            if (dir.empty()) return true;
            Report(skins::AddFolder(dir));
            Refresh();
            return true;
        }
        case kIdToggle:
            Toggle();
            return true;
        case kIdDelete: {
            const skins::Item* s = Selected();
            if (!s) return true;
            if (!ui::Confirm(m_parent, L"", Fmt(Tr(S::ConfirmDeleteSkin), s->name.c_str()), Tr(S::Delete), Tr(S::Cancel), true))
                return true;
            DWORD err = 0;
            if (!skins::Remove(*s, err)) ui::Error(m_parent, Fmt(Tr(S::ErrFile), s->name.c_str(), err));
            Refresh();
            return true;
        }
        case kIdOpen:
            ui::OpenFolder(skins::Folder());
            return true;
    }
    return false;
}

bool SkinsPage::OnNotify(const NMHDR* nm) {
    if (nm->hwndFrom != m_list) return false;
    if (nm->code == LVN_ITEMCHANGED) {
        auto* lv = (const NMLISTVIEW*)nm;
        if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_SELECTED)) UpdatePreview();
        return true;
    }
    if (nm->code != NM_DBLCLK) return false;
    if (ui::SelectedRow(m_list) >= 0) Toggle();
    return true;
}

}  // namespace launcher
