#include "shared/ui/Theme.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <uxtheme.h>

#include <map>

#include "shared/i18n/Lang.h"

namespace launcher::ui {

namespace {

struct ButtonInfo {
    Button kind;
    bool selected = false;
    bool hover = false;
};

int g_dpi = 96;
HFONT g_fonts[6] = {};
std::map<HWND, ButtonInfo> g_buttons;
std::map<HWND, Text> g_labels;
std::map<HWND, int> g_bars;  // per mille
std::map<COLORREF, HBRUSH> g_brushes;
HWND g_notes = nullptr;

HBRUSH Brush(COLORREF c) {
    auto it = g_brushes.find(c);
    if (it != g_brushes.end()) return it->second;
    return g_brushes[c] = CreateSolidBrush(c);
}

COLORREF Mix(COLORREF a, COLORREF b, int percentB) {
    auto ch = [&](int s) { return (((a >> s) & 0xFF) * (100 - percentB) + ((b >> s) & 0xFF) * percentB) / 100; };
    return RGB(ch(0), ch(8), ch(16));
}

void FillRound(HDC dc, const RECT& r, COLORREF fill, COLORREF border, int radius) {
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, Brush(fill));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

std::wstring WindowText(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(n, L'\0');
    if (n) GetWindowTextW(h, s.data(), n + 1);
    return s;
}

LRESULT CALLBACK ButtonProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    switch (msg) {
        case WM_MOUSEMOVE: {
            auto it = g_buttons.find(h);
            if (it != g_buttons.end() && !it->second.hover) {
                it->second.hover = true;
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
                TrackMouseEvent(&t);
                InvalidateRect(h, nullptr, FALSE);
            }
            break;
        }
        case WM_MOUSELEAVE: {
            auto it = g_buttons.find(h);
            if (it != g_buttons.end()) {
                it->second.hover = false;
                InvalidateRect(h, nullptr, FALSE);
            }
            break;
        }
        case WM_SETCURSOR:
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        case WM_LBUTTONDBLCLK:  // an owner-drawn button takes a quick second click for a double click: a click it is
            msg = WM_LBUTTONDOWN;
            break;
        case WM_NCDESTROY:
            g_buttons.erase(h);
            break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

void DrawButton(const DRAWITEMSTRUCT* di, ButtonInfo& b) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    bool pressed = di->itemState & ODS_SELECTED, disabled = di->itemState & ODS_DISABLED;
    COLORREF back = b.kind == Button::Lang ? kHeader : kBg;
    FillRect(dc, &r, Brush(back));
    std::wstring text = WindowText(di->hwndItem);
    COLORREF fg = kText;
    int radius = Px(10);
    switch (b.kind) {
        case Button::Primary:
        case Button::Banner: {
            COLORREF fill = disabled ? kPanelHi : pressed ? Mix(kAmber, RGB(0, 0, 0), 15) : b.hover ? kAmberHi : kAmber;
            FillRound(dc, r, fill, fill, radius);
            fg = disabled ? kMuted : RGB(24, 18, 8);
            break;
        }
        case Button::Secondary:
        case Button::Danger: {
            COLORREF fill = pressed ? kPanel : b.hover ? kPanelHi : kPanel;
            COLORREF border = b.kind == Button::Danger ? Mix(kDanger, kPanel, 40) : kLine;
            FillRound(dc, r, fill, border, radius);
            fg = disabled ? kMuted : b.kind == Button::Danger ? kDanger : kText;
            break;
        }
        case Button::Tab: {
            fg = b.selected ? kAmber : b.hover ? kText : kMuted;
            if (b.selected) {
                RECT bar{r.left + Px(8), r.bottom - Px(3), r.right - Px(8), r.bottom};
                FillRect(dc, &bar, Brush(kAmber));
            }
            break;
        }
        case Button::Lang: {
            COLORREF fill = b.selected ? kAmber : b.hover ? kPanelHi : kPanel;
            FillRound(dc, r, fill, b.selected ? kAmber : kLine, Px(8));
            fg = b.selected ? RGB(24, 18, 8) : kText;
            break;
        }
        case Button::Toggle: {
            int h = r.bottom - r.top;
            COLORREF track = b.selected ? (b.hover ? kAmberHi : kAmber) : (b.hover ? Mix(kPanelHi, kText, 10) : kPanelHi);
            FillRound(dc, r, track, track, h);
            int d = h - Px(8);
            int x = b.selected ? r.right - Px(4) - d : r.left + Px(4);
            HGDIOBJ oldBrush = SelectObject(dc, Brush(b.selected ? RGB(255, 255, 255) : kMuted));
            HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
            Ellipse(dc, x, r.top + Px(4), x + d + 1, r.top + Px(4) + d + 1);
            SelectObject(dc, oldPen);
            SelectObject(dc, oldBrush);
            return;
        }
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fg);
    HGDIOBJ oldFont = SelectObject(dc, (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
    if (pressed && b.kind != Button::Tab) OffsetRect(&r, 0, 1);
    DrawTextW(dc, text.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, oldFont);
}

void DrawWarning(const DRAWITEMSTRUCT* di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    FillRect(dc, &r, Brush(kBg));
    FillRound(dc, r, kAmberDark, Mix(kAmber, kAmberDark, 50), Px(10));
    RECT bar{r.left, r.top + Px(6), r.left + Px(4), r.bottom - Px(6)};
    FillRect(dc, &bar, Brush(kAmber));
    RECT t{r.left + Px(16), r.top + Px(8), r.right - Px(12), r.bottom - Px(8)};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kAmberHi);
    HGDIOBJ oldFont = SelectObject(dc, (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
    DrawTextW(dc, WindowText(di->hwndItem).c_str(), -1, &t, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, oldFont);
}

void DrawBar(const DRAWITEMSTRUCT* di, int perMille) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    FillRect(dc, &r, Brush(kBg));
    FillRound(dc, r, kPanel, kLine, Px(10));
    if (perMille > 0) {
        RECT f = r;
        f.right = r.left + (int)((long long)(r.right - r.left) * (perMille > 1000 ? 1000 : perMille) / 1000);
        if (f.right - f.left >= Px(10)) FillRound(dc, f, kAmber, kAmber, Px(10));
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, perMille >= 500 ? RGB(24, 18, 8) : kText);
    HGDIOBJ oldFont = SelectObject(dc, (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
    DrawTextW(dc, WindowText(di->hwndItem).c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, oldFont);
}

HWND Child(HWND parent, const wchar_t* cls, DWORD style, int x, int y, int w, int h, int id, Font font) {
    HWND hwnd = CreateWindowExW(0, cls, L"", WS_CHILD | style, Px(x), Px(y), Px(w), Px(h), parent,
                                (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(hwnd, WM_SETFONT, (WPARAM)GetFont(font), FALSE);
    return hwnd;
}

}  // namespace

void Init() {
    HDC dc = GetDC(nullptr);
    g_dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(nullptr, dc);
    auto make = [](int size, int weight, const wchar_t* face) {
        return CreateFontW(-Px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    g_fonts[(int)Font::Normal] = make(14, FW_NORMAL, L"Segoe UI");
    g_fonts[(int)Font::Small] = make(12, FW_NORMAL, L"Segoe UI");
    g_fonts[(int)Font::Bold] = make(15, FW_SEMIBOLD, L"Segoe UI");
    g_fonts[(int)Font::Title] = make(26, FW_BOLD, L"Segoe UI");
    g_fonts[(int)Font::Big] = make(19, FW_BOLD, L"Segoe UI");
    g_fonts[(int)Font::Mono] = make(14, FW_NORMAL, L"Consolas");
}

int Px(int logical) { return MulDiv(logical, g_dpi, 96); }
HFONT GetFont(Font f) { return g_fonts[(int)f]; }
HBRUSH BgBrush() { return Brush(kBg); }

HWND MakeButton(HWND parent, int id, Button kind, int x, int y, int w, int h, Font font) {
    HWND b = Child(parent, L"BUTTON", BS_OWNERDRAW | WS_TABSTOP, x, y, w, h, id, font);
    g_buttons[b] = ButtonInfo{kind};
    SetWindowSubclass(b, ButtonProc, 1, 0);
    return b;
}

void SetSelected(HWND button, bool on) {
    auto it = g_buttons.find(button);
    if (it == g_buttons.end() || it->second.selected == on) return;
    it->second.selected = on;
    InvalidateRect(button, nullptr, FALSE);
}

bool IsSelected(HWND button) {
    auto it = g_buttons.find(button);
    return it != g_buttons.end() && it->second.selected;
}

HWND MakeLabel(HWND parent, Text kind, int x, int y, int w, int h, Font font) {
    DWORD style = kind == Text::Warning ? SS_OWNERDRAW : SS_LEFT | SS_NOPREFIX;
    HWND l = Child(parent, L"STATIC", style, x, y, w, h, 0, font);
    g_labels[l] = kind;
    return l;
}

void SetTextKind(HWND label, Text kind) {
    g_labels[label] = kind;
    InvalidateRect(label, nullptr, TRUE);
}

HWND MakeList(HWND parent, int id, int x, int y, int w, int h) {
    HWND l = Child(parent, WC_LISTVIEWW, LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP,
                   x, y, w, h, id, Font::Normal);
    ListView_SetExtendedListViewStyle(l, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    ListView_SetBkColor(l, kPanel);
    ListView_SetTextBkColor(l, kPanel);
    ListView_SetTextColor(l, kText);
    SetWindowTheme(l, L"DarkMode_Explorer", nullptr);  // dark scroll bars where Windows has them (10 1809+)
    SetWindowTheme(ListView_GetHeader(l), L"DarkMode_ItemsView", nullptr);
    return l;
}

void SetColumns(HWND list, const std::vector<std::pair<const wchar_t*, int>>& columns) {
    HWND header = ListView_GetHeader(list);
    int have = header ? Header_GetItemCount(header) : 0;
    for (size_t i = 0; i < columns.size(); ++i) {
        LVCOLUMNW c{};
        c.mask = LVCF_TEXT | LVCF_WIDTH;
        c.pszText = (LPWSTR)columns[i].first;
        c.cx = Px(columns[i].second);
        if ((int)i < have) SendMessageW(list, LVM_SETCOLUMNW, i, (LPARAM)&c);
        else SendMessageW(list, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
    }
}

void ClearList(HWND list) { ListView_DeleteAllItems(list); }

void AddRow(HWND list, const std::vector<std::wstring>& cells, LPARAM data) {
    LVITEMW it{};
    it.mask = LVIF_TEXT | LVIF_PARAM;
    it.iItem = ListView_GetItemCount(list);
    it.pszText = (LPWSTR)cells[0].c_str();
    it.lParam = data;
    int row = (int)SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&it);
    for (size_t i = 1; i < cells.size(); ++i) {
        LVITEMW sub{};
        sub.iSubItem = (int)i;
        sub.pszText = (LPWSTR)cells[i].c_str();
        SendMessageW(list, LVM_SETITEMTEXTW, row, (LPARAM)&sub);
    }
}

int SelectedRow(HWND list) { return ListView_GetNextItem(list, -1, LVNI_SELECTED); }

LPARAM RowData(HWND list, int row) {
    LVITEMW it{};
    it.mask = LVIF_PARAM;
    it.iItem = row;
    SendMessageW(list, LVM_GETITEMW, 0, (LPARAM)&it);
    return it.lParam;
}

void SelectRow(HWND list, int row) {
    if (row < 0 || row >= ListView_GetItemCount(list)) return;
    ListView_SetItemState(list, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(list, row, FALSE);
}

HWND MakeNotes(HWND parent, int x, int y, int w, int h) {
    HWND e = Child(parent, L"EDIT", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, x, y, w, h, 0, Font::Normal);
    SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(Px(12), Px(12)));
    SetWindowTheme(e, L"DarkMode_Explorer", nullptr);
    g_notes = e;
    return e;
}

HWND MakeProgress(HWND parent, int x, int y, int w, int h) {
    HWND b = Child(parent, L"STATIC", SS_OWNERDRAW, x, y, w, h, 0, Font::Bold);
    g_bars[b] = 0;
    return b;
}

void SetProgress(HWND bar, int perMille, const std::wstring& text) {
    g_bars[bar] = perMille;
    SetWindowTextW(bar, text.c_str());
    InvalidateRect(bar, nullptr, FALSE);
}

void SetText(HWND control, const std::wstring& text) {
    SetWindowTextW(control, text.c_str());
    if (g_labels.count(control)) {  // a transparent label leaves the old text under the new one
        RECT r;
        GetWindowRect(control, &r);
        HWND parent = GetParent(control);
        MapWindowPoints(nullptr, parent, (POINT*)&r, 2);
        InvalidateRect(parent, &r, TRUE);
    }
}

void Place(HWND control, int x, int y, int w, int h) {
    SetWindowPos(control, nullptr, Px(x), Px(y), Px(w), Px(h), SWP_NOZORDER | SWP_NOACTIVATE);
}

bool DrawItem(const DRAWITEMSTRUCT* di) {
    if (di->CtlType == ODT_BUTTON) {
        auto it = g_buttons.find(di->hwndItem);
        if (it == g_buttons.end()) return false;
        DrawButton(di, it->second);
        return true;
    }
    if (di->CtlType == ODT_STATIC) {
        if (auto bar = g_bars.find(di->hwndItem); bar != g_bars.end()) {
            DrawBar(di, bar->second);
            return true;
        }
        DrawWarning(di);
        return true;
    }
    return false;
}

HBRUSH CtlColor(HDC dc, HWND control) {
    if (control == g_notes) {
        SetTextColor(dc, kText);
        SetBkColor(dc, kPanel);
        return Brush(kPanel);
    }
    COLORREF fg = kText;
    auto it = g_labels.find(control);
    if (it != g_labels.end()) {
        switch (it->second) {
            case Text::Muted: fg = kMuted; break;
            case Text::Title:
            case Text::Accent: fg = kAmber; break;
            case Text::Ok: fg = kOk; break;
            case Text::Error: fg = kDanger; break;
            default: break;
        }
    }
    // the header's labels lie on its strip
    RECT r;
    GetWindowRect(control, &r);
    MapWindowPoints(nullptr, GetParent(control), (POINT*)&r, 2);
    COLORREF back = r.bottom <= Px(76) ? kHeader : kBg;
    SetTextColor(dc, fg);
    SetBkColor(dc, back);
    SetBkMode(dc, TRANSPARENT);
    return Brush(back);
}

LRESULT ListCustomDraw(LPARAM lp) {
    auto* cd = (NMLVCUSTOMDRAW*)lp;
    if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
    if (cd->nmcd.dwDrawStage != CDDS_ITEMPREPAINT) return CDRF_DODEFAULT;
    bool selected = ListView_GetItemState(cd->nmcd.hdr.hwndFrom, (int)cd->nmcd.dwItemSpec, LVIS_SELECTED) & LVIS_SELECTED;
    cd->nmcd.uItemState &= ~(CDIS_SELECTED | CDIS_FOCUS);
    cd->clrText = selected ? kAmberHi : kText;
    cd->clrTextBk = selected ? kAmberDark : kPanel;
    return CDRF_NEWFONT;
}

namespace {

int Dialog(HWND owner, const std::wstring& title, const std::wstring& text, PCWSTR icon,
           const std::vector<std::pair<int, std::wstring>>& buttons, int defaultButton) {
    std::vector<TASKDIALOG_BUTTON> b;
    for (auto& [id, label] : buttons) b.push_back({id, label.c_str()});
    TASKDIALOGCONFIG c{};
    c.cbSize = sizeof c;
    c.hwndParent = owner;
    c.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
    c.pszWindowTitle = L"SA:Together";
    c.pszMainIcon = icon;
    c.pszMainInstruction = title.empty() ? nullptr : title.c_str();
    c.pszContent = text.c_str();
    c.cButtons = (UINT)b.size();
    c.pButtons = b.data();
    c.nDefaultButton = defaultButton;
    int pressed = IDCANCEL;
    if (FAILED(TaskDialogIndirect(&c, &pressed, nullptr, nullptr))) {
        UINT type = buttons.size() > 1 ? MB_OKCANCEL : MB_OK;
        pressed = MessageBoxW(owner, text.c_str(), L"SA:Together", type | MB_ICONINFORMATION) == IDOK ? IDOK : IDCANCEL;
        if (buttons.size() > 1 && pressed == IDOK) pressed = buttons[0].first;
    }
    return pressed;
}

}  // namespace

void Info(HWND owner, const std::wstring& text) { Dialog(owner, L"", text, TD_INFORMATION_ICON, {{IDOK, L"OK"}}, IDOK); }

void Error(HWND owner, const std::wstring& text) { Dialog(owner, L"", text, TD_ERROR_ICON, {{IDOK, L"OK"}}, IDOK); }

bool Confirm(HWND owner, const std::wstring& title, const std::wstring& text, const std::wstring& yes,
             const std::wstring& no, bool warning) {
    return Dialog(owner, title, text, warning ? TD_WARNING_ICON : TD_INFORMATION_ICON, {{IDYES, yes}, {IDCANCEL, no}},
                  warning ? IDCANCEL : IDYES) == IDYES;
}

std::vector<std::wstring> PickFiles(HWND owner, const wchar_t* filterName, const wchar_t* patterns) {
    std::vector<std::wstring> out;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return out;
    COMDLG_FILTERSPEC spec{filterName, patterns};
    d->SetFileTypes(1, &spec);
    DWORD opts = 0;
    d->GetOptions(&opts);
    d->SetOptions(opts | FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
    if (SUCCEEDED(d->Show(owner))) {
        IShellItemArray* items = nullptr;
        if (SUCCEEDED(d->GetResults(&items))) {
            DWORD n = 0;
            items->GetCount(&n);
            for (DWORD i = 0; i < n; ++i) {
                IShellItem* item = nullptr;
                PWSTR path = nullptr;
                if (SUCCEEDED(items->GetItemAt(i, &item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    out.emplace_back(path);
                    CoTaskMemFree(path);
                }
                if (item) item->Release();
            }
            items->Release();
        }
    }
    d->Release();
    return out;
}

std::wstring PickFolder(HWND owner, const wchar_t* title) {
    std::wstring out;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return out;
    DWORD opts = 0;
    d->GetOptions(&opts);
    d->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    d->SetTitle(title);
    IShellItem* item = nullptr;
    PWSTR path = nullptr;
    if (SUCCEEDED(d->Show(owner)) && SUCCEEDED(d->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        out = path;
        CoTaskMemFree(path);
    }
    if (item) item->Release();
    d->Release();
    return out;
}

void OpenFolder(const std::wstring& path) {
    CreateDirectoryW(path.c_str(), nullptr);
    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

}  // namespace launcher::ui
