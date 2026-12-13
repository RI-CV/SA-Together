#include "pages/mods/ModsPage.h"

#include "entities/game/Game.h"
#include "shared/config/Settings.h"
#include "shared/i18n/Lang.h"
#include "shared/ui/Theme.h"

namespace launcher {

namespace {
using namespace ui;
constexpr int kIdList = 1300, kIdAdd = 1301, kIdToggle = 1302, kIdDelete = 1303, kIdRefresh = 1304, kIdOpen = 1305,
              kIdDisable = 1306, kIdRecommended = 1310;  // + the recommended mod's index
constexpr int kReasonH = 66;  // the selected conflict's reason, below the list
constexpr int kRecHeadH = 24, kRecRowH = 54;  // the recommended mods: their title, then one row each
constexpr int kListW = 620, kButtonsX = kMargin + kListW + 16;
}  // namespace

void ModsPage::Create(HWND parent) {
    using namespace ui;
    m_parent = parent;
    m_info = Add(MakeLabel(parent, Text::Muted, kMargin, kContentTop, kWidth - 2 * kMargin, 20));
    int top = kContentTop + 28;
    const auto& recommended = mods::RecommendedMods();
    int recTop = kHeight - kMargin - kRecHeadH - kRecRowH * (int)recommended.size(), reasonTop = recTop - 10 - kReasonH;
    m_list = Add(MakeList(parent, kIdList, kMargin, top, kListW, reasonTop - 8 - top));
    m_reason = Add(MakeLabel(parent, Text::Warning, kMargin, reasonTop, kListW, kReasonH, Font::Small));
    int w = kWidth - kMargin - kButtonsX;
    // the list's buttons, ending above the recommended mods
    m_add = Add(MakeButton(parent, kIdAdd, Button::Primary, kButtonsX, top, w, 34, Font::Bold));
    m_toggle = Add(MakeButton(parent, kIdToggle, Button::Secondary, kButtonsX, top + 42, w, 34));
    m_delete = Add(MakeButton(parent, kIdDelete, Button::Danger, kButtonsX, top + 84, w, 34));
    m_refresh = Add(MakeButton(parent, kIdRefresh, Button::Secondary, kButtonsX, top + 126, w, 34));
    m_open = Add(MakeButton(parent, kIdOpen, Button::Secondary, kButtonsX, top + 168, w, 34));
    m_disable = Add(MakeButton(parent, kIdDisable, Button::Danger, kButtonsX, top + 216, w, 34));
    m_recTitle = Add(MakeLabel(parent, Text::Accent, kMargin, recTop, kWidth - 2 * kMargin, kRecHeadH - 4, Font::Bold));
    for (size_t i = 0; i < recommended.size(); ++i) {
        int y = recTop + kRecHeadH + kRecRowH * (int)i;
        m_recNames.push_back(Add(MakeLabel(parent, Text::Normal, kMargin, y, kListW, 18, Font::Bold)));
        m_recTexts.push_back(Add(MakeLabel(parent, Text::Muted, kMargin, y + 18, kListW, kRecRowH - 20, Font::Small)));
        m_recGet.push_back(Add(MakeButton(parent, kIdRecommended + (int)i, Button::Secondary, kButtonsX, y + 6, w, 34)));
    }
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
    SetText(m_disable, Tr(S::DisableConflicts));
    SetText(m_recTitle, Tr(S::RecommendedTitle));
    const auto& recommended = mods::RecommendedMods();
    for (size_t i = 0; i < recommended.size(); ++i) {
        SetText(m_recNames[i], recommended[i].title);
        SetText(m_recTexts[i], Tr(recommended[i].description));
        SetText(m_recGet[i], Tr(S::RecommendedGet));
    }
    SetColumns(m_list, {{Tr(S::ColMod), 175}, {Tr(S::ColFolder), 110}, {Tr(S::ColState), 90}, {Tr(S::ColConflict), 215}});
    Refresh();
}

void ModsPage::Refresh() {
    int keep = ui::SelectedRow(m_list);
    m_items = mods::List();
    ui::ClearList(m_list);
    for (size_t i = 0; i < m_items.size(); ++i) {
        const auto& m = m_items[i];
        ui::AddRow(m_list, {m.file, m.folder.empty() ? Tr(S::GameRoot) : m.folder + L"\\", Tr(m.enabled ? S::StateOn : S::StateOff),
                            m.conflict == mods::Conflict::None ? L"" : Tr(mods::ConflictLabel(m.conflict))},
                   (LPARAM)i);
    }
    ui::SelectRow(m_list, keep);
    EnableWindow(m_disable, !mods::Conflicts().empty());
    UpdateReason();
}

bool ModsPage::Visible(HWND h) const { return h != m_reason || m_reasonShown; }

void ModsPage::UpdateReason() {
    int row = ui::SelectedRow(m_list);
    size_t i = row < 0 ? m_items.size() : (size_t)ui::RowData(m_list, row);
    m_reasonShown = i < m_items.size() && m_items[i].conflict != mods::Conflict::None;
    if (m_reasonShown) ui::SetText(m_reason, Tr(mods::ConflictReason(m_items[i].conflict)));
    if (m_shown) Show(true);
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
    const auto& recommended = mods::RecommendedMods();
    if (id >= kIdRecommended && id < kIdRecommended + (int)recommended.size())
        return ui::OpenLink(recommended[(size_t)(id - kIdRecommended)].url), true;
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
        case kIdDisable: {
            if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning)), true;
            DWORD err = 0;
            std::wstring failed;
            int done = mods::DisableConflicts(err, failed);
            std::wstring text = Fmt(Tr(S::ConflictsDisabled), done);
            if (err) ui::Error(m_parent, text + L"\n\n" + Fmt(Tr(S::ErrFile), failed.c_str(), err));
            else ui::Info(m_parent, text);
            Refresh();
            return true;
        }
    }
    return false;
}

bool ModsPage::OnNotify(const NMHDR* nm) {
    if (nm->hwndFrom != m_list) return false;
    if (nm->code == LVN_ITEMCHANGED) {
        auto* lv = (const NMLISTVIEW*)nm;
        if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_SELECTED)) UpdateReason();
        return true;
    }
    if (nm->code != NM_DBLCLK) return false;
    if (ui::SelectedRow(m_list) >= 0) Toggle();
    return true;
}

}  // namespace launcher
