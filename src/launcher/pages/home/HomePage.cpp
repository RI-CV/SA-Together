#include "pages/home/HomePage.h"

#include "entities/game/Game.h"
#include "features/mods/Mods.h"
#include "shared/config/Settings.h"
#include "shared/i18n/Lang.h"
#include "shared/ui/Theme.h"

namespace launcher {

namespace {
constexpr int kIdPlay = 1100, kIdModToggle = 1101, kIdCloseToggle = 1102, kIdLoader = 1103;
}

void HomePage::Create(HWND parent) {
    using namespace ui;
    m_parent = parent;
    int x = kMargin, y = kContentTop + 8;
    m_play = Add(MakeButton(parent, kIdPlay, Button::Primary, x, y, 380, 64, Font::Big));
    y += 92;
    m_modToggle = Add(MakeButton(parent, kIdModToggle, Button::Toggle, x, y, 52, 28));
    m_modLabel = Add(MakeLabel(parent, Text::Normal, x + 66, y + 2, 330, 22, Font::Bold));
    m_modHint = Add(MakeLabel(parent, Text::Muted, x + 66, y + 26, 330, 36, Font::Small));
    y += 76;
    m_closeToggle = Add(MakeButton(parent, kIdCloseToggle, Button::Toggle, x, y, 52, 28));
    m_closeLabel = Add(MakeLabel(parent, Text::Normal, x + 66, y + 2, 330, 40));
    y += 64;
    m_exe = Add(MakeLabel(parent, Text::Ok, x, y, 400, 40));
    m_folder = Add(MakeLabel(parent, Text::Muted, x, kHeight - kMargin - 34, kWidth - 2 * kMargin, 34, Font::Small));
    m_tips = Add(MakeLabel(parent, Text::Normal, 456, kContentTop + 8, kWidth - kMargin - 456, 170, Font::Mono));
    m_loader = Add(MakeLabel(parent, Text::Error, 456, kContentTop + 196, kWidth - kMargin - 456, 40));
    m_loaderButton = Add(MakeButton(parent, kIdLoader, Button::Primary, 456, kContentTop + 240, 240, 38, Font::Bold));
    // where the loader's note goes: without the loader coop.asi is not loaded at all, that one first
    m_conflicts = Add(MakeLabel(parent, Text::Warning, 456, kContentTop + 196, kWidth - kMargin - 456, 84, Font::Small));
    Retext();
}

void HomePage::Retext() { Refresh(); }

bool HomePage::Visible(HWND h) const {
    if (h == m_conflicts) return m_hasConflicts;
    return (h != m_loader && h != m_loaderButton) || m_noLoader;
}

namespace {
// The clashing mods while SA:Together is on (off, they do not matter)
std::vector<mods::Item> ActiveConflicts() {
    return game::State() == game::ModState::Enabled ? mods::Conflicts() : std::vector<mods::Item>{};
}
}  // namespace

void HomePage::Refresh() {
    using namespace ui;
    game::ModState state = game::State();
    SetText(m_play, Tr(state == game::ModState::Enabled ? S::Play : S::PlayVanilla));
    EnableWindow(m_play, game::ExeFound());
    SetSelected(m_modToggle, state == game::ModState::Enabled);
    EnableWindow(m_modToggle, state != game::ModState::Missing);
    SetTextKind(m_modLabel, state == game::ModState::Enabled ? Text::Accent : Text::Normal);
    SetText(m_modLabel, Tr(state == game::ModState::Enabled ? S::ModEnabled : S::ModDisabled));
    SetText(m_modHint, Tr(state == game::ModState::Missing ? S::ModMissing : S::ModToggleHint));
    SetSelected(m_closeToggle, settings::CloseOnPlay());
    SetText(m_closeLabel, Tr(S::CloseOnPlay));
    bool exe = game::ExeFound();
    SetTextKind(m_exe, exe ? Text::Ok : Text::Error);
    SetText(m_exe, exe ? std::wstring(L"✔  ") + Tr(S::GameFound) : std::wstring(L"⚠  ") + Tr(S::GameMissing));
    SetText(m_folder, Fmt(Tr(S::GameFolder), GameDir().c_str()));
    SetText(m_tips, Tr(S::Tips));
    m_noLoader = exe && state != game::ModState::Missing && !game::AsiLoaderPresent();
    SetText(m_loader, std::wstring(L"\u26A0  ") + Tr(S::LoaderMissing));
    SetText(m_loaderButton, Tr(S::InstallLoader));
    auto conflicts = ActiveConflicts();
    m_hasConflicts = !conflicts.empty() && !m_noLoader;
    std::wstring names;
    for (size_t i = 0; i < conflicts.size() && i < 3; ++i) names += (i ? L", " : L"") + conflicts[i].file;
    if (conflicts.size() > 3) names += Fmt(L" (+%d)", (int)conflicts.size() - 3);
    SetText(m_conflicts, Fmt(Tr(S::ConflictsBanner), (int)conflicts.size(), names.c_str()));
    if (m_shown) Show(true);
}

bool HomePage::OnCommand(int id) {
    switch (id) {
        case kIdPlay: {
            DWORD err = 0;
            if (!game::ExeFound()) return ui::Error(m_parent, Tr(S::GameMissing)), true;
            if (auto conflicts = ActiveConflicts(); !conflicts.empty() && !game::Running()) {
                std::wstring list;
                for (const auto& m : conflicts)
                    list += L"•  " + m.file + L"  — " + Tr(mods::ConflictLabel(m.conflict)) + L"\n";
                if (ui::Confirm(m_parent, Tr(S::ColConflict), Fmt(Tr(S::ConflictsAsk), list.c_str()), Tr(S::DisableAndPlay),
                                Tr(S::PlayAnyway), true)) {
                    std::wstring failed;
                    mods::DisableConflicts(err, failed);
                    if (err) ui::Error(m_parent, Fmt(Tr(S::ErrFile), failed.c_str(), err));
                    err = 0;
                }
                Refresh();
            }
            if (!game::Launch(err)) return ui::Error(m_parent, Fmt(Tr(S::ErrLaunch), err)), true;
            if (settings::CloseOnPlay()) PostMessageW(m_parent, WM_CLOSE, 0, 0);
            else ShowWindow(m_parent, SW_MINIMIZE);
            return true;
        }
        case kIdModToggle: {
            if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning)), true;
            bool on = game::State() != game::ModState::Enabled;
            DWORD err = 0;
            if (!game::SetModEnabled(on, err))
                ui::Error(m_parent, Fmt(Tr(S::ErrFile), L"coop.asi", err));
            Refresh();
            return true;
        }
        case kIdLoader: {
            if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning)), true;
            DWORD err = 0;
            if (game::InstallAsiLoader(err)) ui::Info(m_parent, Tr(S::LoaderDone));
            else ui::Error(m_parent, Fmt(Tr(S::LoaderFailed), err));
            Refresh();
            return true;
        }
        case kIdCloseToggle:
            settings::SetCloseOnPlay(!settings::CloseOnPlay());
            Refresh();
            return true;
    }
    return false;
}

}  // namespace launcher
