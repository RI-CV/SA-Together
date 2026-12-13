#include "pages/mods/ModsPage.h"

#include <algorithm>

#include "entities/game/Game.h"
#include "shared/config/Settings.h"
#include "shared/i18n/Lang.h"
#include "shared/ui/Theme.h"

namespace launcher {

namespace {
using namespace ui;
constexpr int kIdList = 1300, kIdAdd = 1301, kIdToggle = 1302, kIdDelete = 1303, kIdRefresh = 1304, kIdOpen = 1305,
              kIdDisable = 1306, kIdRecommended = 1310;  // + the recommended mod's index
constexpr int kReasonH = 66;  // the selected conflict's reason, below the list (in the recommended mods' place)
// The recommended mods: their title, then two to a row, each its name with its download button, and what it does
constexpr int kRecHeadH = 22, kRecRowH = 80, kRecCols = 2, kRecGap = 16;
constexpr int kGetW = 96;
constexpr int kListW = 620, kButtonsX = kMargin + kListW + 16;
}  // namespace

void ModsPage::Create(HWND parent) {
    using namespace ui;
    m_parent = parent;
    m_info = Add(MakeLabel(parent, Text::Muted, kMargin, kContentTop, kWidth - 2 * kMargin, 20));
    int top = kContentTop + 28;
    const auto& recommended = mods::RecommendedMods();
    int recRows = ((int)recommended.size() + kRecCols - 1) / kRecCols;
    int recTop = kHeight - kMargin - kRecHeadH - kRecRowH * recRows;
    m_list = Add(MakeList(parent, kIdList, kMargin, top, kListW, recTop - 12 - top));
    m_reason = Add(MakeLabel(parent, Text::Warning, kMargin, recTop, kListW, kReasonH, Font::Small));
    int w = kWidth - kMargin - kButtonsX;
    // the list's buttons, ending above the recommended mods
    m_add = Add(MakeButton(parent, kIdAdd, Button::Primary, kButtonsX, top, w, 34, Font::Bold));
    m_toggle = Add(MakeButton(parent, kIdToggle, Button::Secondary, kButtonsX, top + 42, w, 34));
    m_delete = Add(MakeButton(parent, kIdDelete, Button::Danger, kButtonsX, top + 84, w, 34));
    m_refresh = Add(MakeButton(parent, kIdRefresh, Button::Secondary, kButtonsX, top + 126, w, 34));
    m_open = Add(MakeButton(parent, kIdOpen, Button::Secondary, kButtonsX, top + 168, w, 34));
    m_disable = Add(MakeButton(parent, kIdDisable, Button::Danger, kButtonsX, top + 216, w, 34));
    m_recTitle = Add(MakeLabel(parent, Text::Accent, kMargin, recTop, kListW, kRecHeadH - 4, Font::Bold));
    int cellW = (kListW - kRecGap * (kRecCols - 1)) / kRecCols;
    for (size_t i = 0; i < recommended.size(); ++i) {
        int x = kMargin + (cellW + kRecGap) * ((int)i % kRecCols), y = recTop + kRecHeadH + kRecRowH * ((int)i / kRecCols);
        m_recNames.push_back(Add(MakeLabel(parent, Text::Normal, x, y + 3, cellW - kGetW - 8, 18, Font::Bold)));
        m_recGet.push_back(
            Add(MakeButton(parent, kIdRecommended + (int)i, Button::Secondary, x + cellW - kGetW, y, kGetW, 24, Font::Small)));
        m_recTexts.push_back(Add(MakeLabel(parent, Text::Muted, x, y + 26, cellW, kRecRowH - 28, Font::Small)));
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

// The selected conflict's reason takes the recommended mods' place while it is shown
bool ModsPage::Visible(HWND h) const {
    if (h == m_reason) return m_reasonShown;
    auto in = [h](const std::vector<HWND>& v) { return std::find(v.begin(), v.end(), h) != v.end(); };
    bool recommended = h == m_recTitle || in(m_recNames) || in(m_recTexts) || in(m_recGet);
    return !(recommended && m_reasonShown);
}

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
