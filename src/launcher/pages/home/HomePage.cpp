#include "pages/home/HomePage.h"

#include "entities/game/Game.h"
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
    Retext();
}

void HomePage::Retext() { Refresh(); }

bool HomePage::Visible(HWND h) const { return (h != m_loader && h != m_loaderButton) || m_noLoader; }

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
    if (m_shown) Show(true);
}

bool HomePage::OnCommand(int id) {
    switch (id) {
        case kIdPlay: {
            DWORD err = 0;
            if (!game::ExeFound()) return ui::Error(m_parent, Tr(S::GameMissing)), true;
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
