#include "pages/setup/SetupPage.h"

#include <thread>

#include "common/lib/util/Util.h"
#include "entities/game/Game.h"
#include "features/updater/Updater.h"
#include "shared/config/Settings.h"
#include "shared/i18n/Lang.h"
#include "shared/ui/Theme.h"

namespace launcher {

namespace {
using namespace ui;
constexpr int kIdInstall = 1500, kIdPick = 1501, kIdChange = 1503;
constexpr int kTop = 136;  // no tabs on these screens
}  // namespace

void SetupPage::Create(HWND parent) {
    m_parent = parent;
    int w = kWidth - 2 * kMargin;
    m_title = Add(MakeLabel(parent, Text::Accent, kMargin, kTop, w, 32, Font::Big));
    m_text = Add(MakeLabel(parent, Text::Normal, kMargin, kTop + 40, w, 44));
    m_pick = Add(MakeButton(parent, kIdPick, Button::Primary, kMargin, kTop + 100, 440, 56, Font::Big));
    m_install = Add(MakeButton(parent, kIdInstall, Button::Primary, kMargin, kTop + 92, 560, 54, Font::Bold));
    m_other = Add(MakeButton(parent, kIdChooseOther, Button::Secondary, kMargin + 572, kTop + 92, w - 572, 54, Font::Bold));
    m_notes = Add(MakeNotes(parent, kMargin, kTop + 160, w, 210));
    m_bar = Add(MakeProgress(parent, kMargin, kTop + 384, 600, 40));
    m_change = Add(MakeButton(parent, kIdChange, Button::Secondary, kWidth - kMargin - 190, kTop + 384, 190, 40));
    Retext();
}

bool SetupPage::Visible(HWND h) const {
    bool noGame = !game::ExeFound();
    if (h == m_pick) return noGame;
    if (h == m_install || h == m_other || h == m_notes || h == m_change) return !noGame;
    if (h == m_bar) return !noGame && m_busy;
    return true;
}

void SetupPage::Retext() { Refresh(); }

void SetupPage::Refresh() {
    bool noGame = !game::ExeFound();
    SetText(m_title, Tr(noGame ? S::SetupNoGameTitle : S::SetupTitle));
    SetText(m_text, noGame ? std::wstring(Tr(S::SetupNoGameText)) : Fmt(Tr(S::SetupText), GameDir().c_str()));
    SetText(m_pick, Tr(S::PickGameFolder));
    SetText(m_change, Tr(S::ChangeFolder));
    SetText(m_other, Tr(S::ChooseOther));
    if (!m_checked) {
        SetText(m_install, Tr(S::FindingVersions));
        SetWindowTextW(m_notes, Tr(S::Checking));
    } else if (!release::LatestInstallable(m_releases)) {
        SetText(m_install, Tr(S::Retry));
        SetWindowTextW(m_notes, m_releases.empty() ? Tr(m_ok ? S::NoReleases : S::Offline) : Tr(S::NoPackages));
    } else {
        const release::Release& latest = *release::LatestInstallable(m_releases);
        SetText(m_install, Fmt(Tr(S::InstallLatest), coop::Utf8ToWide(latest.tag).c_str()));
        std::wstring notes = release::NotesText(latest);
        SetWindowTextW(m_notes, coop::Trim(coop::WideToUtf8(notes)).empty() ? Tr(S::NoNotes) : notes.c_str());
    }
    EnableWindow(m_install, m_checked && !m_busy);
    EnableWindow(m_other, m_checked && !m_releases.empty() && !m_busy);
    EnableWindow(m_change, !m_busy);
    if (m_shown) Show(true);
}

void SetupPage::SetReleases(const std::vector<release::Release>& list, bool checked, bool ok) {
    if (m_busy) return;
    m_releases = list;
    m_checked = checked;
    m_ok = ok;
    Refresh();
}

void SetupPage::PickFolder() {
    std::wstring dir = ui::PickFolder(m_parent, Tr(S::PickGameTitle));
    if (dir.empty()) return;
    if (!SetGameDir(dir)) return ui::Error(m_parent, Fmt(Tr(S::ErrNoExeThere), dir.c_str()));
    PostMessageW(m_parent, WM_COMMAND, kIdFolderChanged, 0);
}

void SetupPage::InstallLatest() {
    if (m_busy) return;
    if (!release::LatestInstallable(m_releases)) {  // the button says "Retry": the window asks GitHub again
        m_checked = false;
        Refresh();
        PostMessageW(m_parent, WM_COMMAND, kIdRetry, 0);
        return;
    }
    if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning));
    m_busy = true;
    Refresh();
    OnProgress(0, 0);
    HWND window = m_parent;
    release::Release latest = *release::LatestInstallable(m_releases);  // its .zip, not a newer one without
    std::thread([window, latest] {
        updater::Result res = updater::Install(latest, [window](int stage, int pm) {
            PostMessageW(window, WM_APP_PROGRESS, (WPARAM)stage, (LPARAM)pm);
        });
        PostMessageW(window, WM_APP_INSTALLED, 0, (LPARAM) new updater::Result(std::move(res)));
    }).detach();
}

void SetupPage::OnProgress(int stage, int perMille) {
    const release::Release* latest = release::LatestInstallable(m_releases);
    std::wstring tag = latest ? coop::Utf8ToWide(latest->tag) : L"";
    SetProgress(m_bar, perMille,
                stage == 0 ? Fmt(Tr(S::Downloading), tag.c_str(), perMille / 10) : Fmt(Tr(S::Extracting), perMille / 10));
}

bool SetupPage::OnInstalled(const updater::Result& r) {
    m_busy = false;
    bool quit = false;
    if (!r.ok) {
        ui::Error(m_parent, Fmt(Tr(S::InstallFailed), r.error.c_str()));
    } else {
        ui::Info(m_parent, Fmt(Tr(S::SetupDone), coop::Utf8ToWide(r.version).c_str(), GameDir().c_str()));
        if (r.restart) quit = updater::StartRestart();
    }
    Refresh();
    return quit;
}

bool SetupPage::OnCommand(int id) {
    switch (id) {
        case kIdPick:
        case kIdChange:
            if (!m_busy) PickFolder();
            return true;
        case kIdInstall:
            InstallLatest();
            return true;
    }
    return false;
}

}  // namespace launcher
