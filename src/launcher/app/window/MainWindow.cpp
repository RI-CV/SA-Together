#include "app/window/MainWindow.h"

#include <commctrl.h>

#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "common/config/version/Version.h"
#include "entities/game/Game.h"
#include "entities/release/Release.h"
#include "features/updater/Updater.h"
#include "pages/home/HomePage.h"
#include "pages/mods/ModsPage.h"
#include "pages/skins/SkinsPage.h"
#include "pages/versions/VersionsPage.h"
#include "shared/config/Settings.h"
#include "shared/i18n/Lang.h"
#include "shared/ui/Page.h"
#include "shared/ui/Theme.h"
#include "widgets/header/Header.h"

namespace launcher {

namespace {

constexpr const wchar_t* kClass = L"SATogetherLauncher";

Header g_header;
HomePage g_home;
SkinsPage g_skins;
ModsPage g_mods;
VersionsPage g_versions;
ui::Page* const g_pages[] = {&g_home, &g_skins, &g_mods, &g_versions};
int g_tab = 0;

// The GitHub check's answer, from its thread
std::mutex g_mutex;
std::vector<release::Release> g_fetched;
bool g_fetchOk = false, g_fetching = false;

void StartFetch(HWND window) {
    if (g_fetching) return;
    g_fetching = true;
    g_header.SetUpdate(Header::Update::Checking, "");
    std::thread([window] {
        std::vector<release::Release> list;
        std::string why;
        bool ok = release::Fetch(list, why);
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_fetched = std::move(list);
            g_fetchOk = ok;
        }
        PostMessageW(window, ui::WM_APP_RELEASES, 0, 0);
    }).detach();
}

void OnReleases() {
    std::vector<release::Release> list;
    bool ok;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        list = g_fetched;
        ok = g_fetchOk;
    }
    g_fetching = false;
    g_versions.SetReleases(list, true);
    if (!ok) return g_header.SetUpdate(Header::Update::Offline, "");
    // newer than the installed mod (or than this launcher, with no mod installed)
    release::Version mine = release::Version::Parse(game::InstalledVersion());
    if (!mine.Valid()) mine = release::Version::Parse(COOP_VERSION_STR);
    if (!list.empty() && list.front().version.Compare(mine) > 0)
        g_header.SetUpdate(Header::Update::Available, list.front().tag);
    else
        g_header.SetUpdate(Header::Update::Latest, "v" + mine.Str());
}

void SelectTab(int tab) {
    g_tab = tab;
    g_header.SelectTab(tab);
    for (int i = 0; i < Header::kTabs; ++i) g_pages[i]->Show(i == tab);
}

void SetLanguage(Lang lang) {
    settings::SetLanguage(lang);
    g_header.SetLang(lang);
    g_header.Retext();
    for (auto* p : g_pages) p->Retext();
    SelectTab(g_tab);
}

void RefreshAll() {
    g_header.Retext();
    for (auto* p : g_pages) p->Refresh();
}

void Paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT r;
    GetClientRect(hwnd, &r);
    FillRect(dc, &r, ui::BgBrush());
    RECT header{0, 0, r.right, ui::Px(72)};
    HBRUSH hb = CreateSolidBrush(ui::kHeader);
    FillRect(dc, &header, hb);
    DeleteObject(hb);
    RECT accent{0, ui::Px(72), r.right, ui::Px(74)};
    HBRUSH ab = CreateSolidBrush(ui::kAmber);
    FillRect(dc, &accent, ab);
    DeleteObject(ab);
    RECT line{ui::Px(ui::kMargin), ui::Px(170), r.right - ui::Px(ui::kMargin), ui::Px(171)};
    HBRUSH lb = CreateSolidBrush(ui::kLine);
    FillRect(dc, &line, lb);
    DeleteObject(lb);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_header.Create(hwnd);
            for (auto* p : g_pages) p->Create(hwnd);
            g_header.SetLang(CurrentLang());
            g_header.Retext();
            SelectTab(0);
            StartFetch(hwnd);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            Paint(hwnd);
            return 0;
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
            return (LRESULT)ui::CtlColor((HDC)wp, (HWND)lp);
        case WM_DRAWITEM:
            if (ui::DrawItem((const DRAWITEMSTRUCT*)lp)) return TRUE;
            break;
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id >= Header::kIdLang && id < Header::kIdLang + 3) return SetLanguage((Lang)(id - Header::kIdLang)), 0;
            if (id >= Header::kIdTab && id < Header::kIdTab + Header::kTabs) return SelectTab(id - Header::kIdTab), 0;
            if (id == Header::kIdBanner) {
                SelectTab(3);
                g_versions.ShowDetail(0);
                return 0;
            }
            if (id == VersionsPage::kIdRefresh) return StartFetch(hwnd), 0;
            for (auto* p : g_pages)
                if (p->Shown() && p->OnCommand(id)) return 0;
            break;
        }
        case WM_NOTIFY: {
            auto* nm = (const NMHDR*)lp;
            if (nm->code == NM_CUSTOMDRAW) {
                wchar_t cls[32];
                GetClassNameW(nm->hwndFrom, cls, 32);
                if (!_wcsicmp(cls, WC_LISTVIEWW)) return ui::ListCustomDraw(lp);
                break;
            }
            for (auto* p : g_pages)
                if (p->Shown() && p->OnNotify(nm)) return 0;
            break;
        }
        case WM_ACTIVATEAPP:  // back from the game or the explorer: what is on the disk may have changed
            if (wp && !g_versions.Busy()) RefreshAll();
            break;
        case ui::WM_APP_RELEASES:
            OnReleases();
            return 0;
        case ui::WM_APP_PROGRESS:
            g_versions.OnProgress((int)wp, (int)lp);
            return 0;
        case ui::WM_APP_INSTALLED: {
            std::unique_ptr<updater::Result> r((updater::Result*)lp);
            bool quit = g_versions.OnInstalled(*r);
            if (quit) {
                DestroyWindow(hwnd);
                return 0;
            }
            RefreshAll();
            OnReleases();  // the banner against the version now installed
            return 0;
        }
        case WM_CLOSE:
            if (g_versions.Busy()) return ui::Info(hwnd, Tr(S::Busy)), 0;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int RunMainWindow(HINSTANCE instance) {
    ui::Init();
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = ui::BgBrush();
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT r{0, 0, ui::Px(ui::kWidth), ui::Px(ui::kHeight)};
    AdjustWindowRect(&r, style, FALSE);
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    HWND hwnd = CreateWindowExW(0, kClass, L"SA:Together", style, x, y, w, h, nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 1;
    // a dark title bar where Windows has one (DWMWA_USE_IMMERSIVE_DARK_MODE, 10 20H1+), loaded by name
    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
        using SetAttr = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
        if (auto set = (SetAttr)(void*)GetProcAddress(dwm, "DwmSetWindowAttribute")) {
            BOOL dark = TRUE;
            set(hwnd, 20, &dark, sizeof dark);
        }
    }
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}

}  // namespace launcher
