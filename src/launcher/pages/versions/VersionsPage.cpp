#include "pages/versions/VersionsPage.h"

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
constexpr int kIdList = 1400, kIdDetails = 1401, kIdInstall = 1402, kIdBack = 1403;
constexpr int kListW = 620, kButtonsX = kMargin + kListW + 16;
constexpr int kBottom = kHeight - kMargin - 40;  // the row of the install button

release::Version Installed() { return release::Version::Parse(game::InstalledVersion()); }
}  // namespace

void VersionsPage::Create(HWND parent) {
    using namespace ui;
    m_parent = parent;
    m_info = Add(MakeLabel(parent, Text::Muted, kMargin, kContentTop, kWidth - 2 * kMargin, 20));
    int top = kContentTop + 28;
    m_list = Add(MakeList(parent, kIdList, kMargin, top, kListW, kHeight - kMargin - top));
    int w = kWidth - kMargin - kButtonsX;
    m_details = Add(MakeButton(parent, kIdDetails, Button::Primary, kButtonsX, top, w, 38, Font::Bold));
    m_refresh = Add(MakeButton(parent, kIdRefresh, Button::Secondary, kButtonsX, top + 48, w, 38));
    m_setupBack = Add(MakeButton(parent, kIdSetupBack, Button::Secondary, kButtonsX, top + 96, w, 38));

    m_title = Add(MakeLabel(parent, Text::Accent, kMargin, kContentTop, kWidth - 2 * kMargin, 28, Font::Big));
    m_warn = Add(MakeLabel(parent, Text::Warning, kMargin, kContentTop + 36, kWidth - 2 * kMargin, 66, Font::Small));
    m_notes = Add(MakeNotes(parent, kMargin, kContentTop + 36, kWidth - 2 * kMargin, kBottom - 12 - kContentTop - 36));
    m_bar = Add(MakeProgress(parent, kMargin, kBottom, 440, 40));
    m_install = Add(MakeButton(parent, kIdInstall, Button::Primary, kWidth - kMargin - 360, kBottom, 228, 40, Font::Bold));
    m_back = Add(MakeButton(parent, kIdBack, Button::Secondary, kWidth - kMargin - 120, kBottom, 120, 40));
    Retext();
}

bool VersionsPage::Visible(HWND h) const {
    bool detail = h == m_title || h == m_warn || h == m_notes || h == m_bar || h == m_install || h == m_back;
    if (detail != m_detail) return false;
    if (h == m_setupBack) return m_setup;
    if (h == m_warn) return m_warnShown;
    if (h == m_bar) return m_busy;
    return true;
}

void VersionsPage::Retext() {
    using namespace ui;
    SetText(m_details, Tr(S::Details));
    SetText(m_refresh, Tr(S::Refresh));
    SetText(m_back, Tr(S::Back));
    SetText(m_setupBack, Tr(S::Back));
    SetColumns(m_list, {{Tr(S::ColVersion), 200}, {Tr(S::ColDate), 150}, {Tr(S::ColKind), 240}});
    FillList();
    if (m_detail) FillDetail();
}

void VersionsPage::SetReleases(const std::vector<release::Release>& list, bool checked) {
    if (m_busy) return;  // the release being installed stays where it is
    m_releases = list;
    m_checked = checked;
    FillList();
    if (m_detail && m_current >= m_releases.size()) ShowList();
}

void VersionsPage::FillList() {
    using namespace ui;
    SetText(m_info, !m_checked ? Tr(S::Checking) : m_releases.empty() ? Tr(S::NoReleases) : Tr(S::VersionsInfo));
    int keep = SelectedRow(m_list);
    ClearList(m_list);
    release::Version installed = Installed();
    for (size_t i = 0; i < m_releases.size(); ++i) {
        const auto& r = m_releases[i];
        int cmp = installed.Valid() ? r.version.Compare(installed) : 1;
        S kind = !r.HasPackage()    ? S::KindNoPackage
                 : !installed.Valid() ? (&r == release::LatestInstallable(m_releases) ? S::KindLatest : S::KindDowngrade)
                 : cmp == 0         ? S::KindInstalled
                 : cmp > 0          ? S::KindUpgrade
                                    : S::KindDowngrade;
        AddRow(m_list, {coop::Utf8ToWide(r.tag), coop::Utf8ToWide(r.date), Tr(kind)}, (LPARAM)i);
    }
    SelectRow(m_list, keep >= 0 ? keep : 0);
}

void VersionsPage::SetSetupMode(bool on) {
    m_setup = on;
    FillList();
    if (m_shown) Show(true);
}

void VersionsPage::ShowList() {
    m_detail = false;
    if (m_shown) Show(true);
}

void VersionsPage::ShowDetail(size_t index) {
    if (index >= m_releases.size()) return;
    m_current = index;
    m_detail = true;
    FillDetail();
    if (m_shown) Show(true);
}

void VersionsPage::FillDetail() {
    using namespace ui;
    const release::Release& r = m_releases[m_current];
    release::Version installed = Installed();
    std::wstring tag = coop::Utf8ToWide(r.tag), mine = coop::Utf8ToWide(installed.Valid() ? installed.Str() : "-");
    int cmp = installed.Valid() ? r.version.Compare(installed) : 1;
    SetText(m_title, !installed.Valid() ? Fmt(Tr(S::DetailFresh), tag.c_str())
                     : cmp == 0 ? Fmt(Tr(S::DetailSame), tag.c_str())
                     : cmp > 0 ? Fmt(Tr(S::DetailUpgrade), tag.c_str(), mine.c_str())
                               : Fmt(Tr(S::DetailDowngrade), tag.c_str(), mine.c_str()));
    m_warnShown = installed.Valid() && r.version.major != installed.major;
    if (m_warnShown) SetText(m_warn, Fmt(Tr(S::MajorWarning), installed.major, r.version.major));
    int notesTop = kContentTop + 36 + (m_warnShown ? 78 : 0);
    Place(m_notes, kMargin, notesTop, kWidth - 2 * kMargin, kBottom - 12 - notesTop);
    std::wstring notes = release::NotesText(r);
    SetWindowTextW(m_notes, coop::Trim(coop::WideToUtf8(notes)).empty() ? Tr(S::NoNotes) : notes.c_str());
    SetText(m_install, Tr(cmp == 0 ? S::Reinstall : S::Install));
    EnableWindow(m_install, !m_busy && !r.assetUrl.empty());
    EnableWindow(m_back, !m_busy);
}

void VersionsPage::StartInstall() {
    if (m_busy || m_current >= m_releases.size()) return;
    const release::Release& r = m_releases[m_current];
    if (r.assetUrl.empty()) return ui::Error(m_parent, Fmt(Tr(S::InstallFailed), Tr(S::ErrNoAsset)));
    if (game::Running()) return ui::Error(m_parent, Tr(S::ErrGameRunning));
    // older than the installed one, or with none installed than the newest published: less stable, asked first
    release::Version installed = Installed();
    if (!installed.Valid() && !m_releases.empty()) installed = m_releases.front().version;
    if (installed.Valid() && r.version.Compare(installed) < 0 &&
        !ui::Confirm(m_parent, Tr(S::DowngradeTitle), Tr(S::DowngradeText), Tr(S::YesContinue), Tr(S::Cancel), true))
        return;
    m_busy = true;
    EnableWindow(m_install, FALSE);
    EnableWindow(m_back, FALSE);
    OnProgress(0, 0);
    Show(m_shown);
    HWND window = m_parent;
    release::Release copy = r;
    std::thread([window, copy] {
        updater::Result res = updater::Install(copy, [window](int stage, int pm) {
            PostMessageW(window, ui::WM_APP_PROGRESS, (WPARAM)stage, (LPARAM)pm);
        });
        PostMessageW(window, ui::WM_APP_INSTALLED, 0, (LPARAM) new updater::Result(std::move(res)));
    }).detach();
}

void VersionsPage::OnProgress(int stage, int perMille) {
    std::wstring tag = m_current < m_releases.size() ? coop::Utf8ToWide(m_releases[m_current].tag) : L"";
    ui::SetProgress(m_bar, perMille,
                    stage == 0 ? Fmt(Tr(S::Downloading), tag.c_str(), perMille / 10) : Fmt(Tr(S::Extracting), perMille / 10));
}

bool VersionsPage::OnInstalled(const updater::Result& r) {
    m_busy = false;
    std::wstring version = coop::Utf8ToWide(r.version);
    bool quit = false;
    if (!r.ok) {
        ui::Error(m_parent, Fmt(Tr(S::InstallFailed), r.error.c_str()));
    } else if (m_setup) {
        ui::Info(m_parent, Fmt(Tr(S::SetupDone), version.c_str(), GameDir().c_str()));
        if (r.restart) quit = updater::StartRestart();
    } else if (r.restart) {
        ui::Info(m_parent, Fmt(Tr(S::InstallRestart), version.c_str()));
        quit = updater::StartRestart();
    } else {
        ui::Info(m_parent, Fmt(Tr(S::InstallDone), version.c_str()));
    }
    FillList();
    if (m_detail) FillDetail();
    Show(m_shown);
    return quit;
}

bool VersionsPage::OnCommand(int id) {
    switch (id) {
        case kIdDetails: {
            int row = ui::SelectedRow(m_list);
            if (row < 0) return ui::Info(m_parent, Tr(S::SelectFirst)), true;
            ShowDetail((size_t)ui::RowData(m_list, row));
            return true;
        }
        case kIdInstall:
            StartInstall();
            return true;
        case kIdBack:
            if (!m_busy) ShowList();
            return true;
    }
    return false;
}

bool VersionsPage::OnNotify(const NMHDR* nm) {
    if (nm->hwndFrom != m_list || nm->code != NM_DBLCLK) return false;
    int row = ui::SelectedRow(m_list);
    if (row >= 0) ShowDetail((size_t)ui::RowData(m_list, row));
    return true;
}

}  // namespace launcher
