#include "shared/ui/Theme.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <uxtheme.h>

#include <algorithm>
#include <cstdint>
#include <map>

#include "shared/i18n/Lang.h"
#include "shared/ui/Page.h"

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
HBRUSH g_bg = nullptr;  // the window's gradient: a brush one pixel wide, in the window's client coordinates
constexpr int kHeaderH = 72;
constexpr COLORREF kBlack = RGB(0, 0, 0), kWhite = RGB(255, 255, 255), kInk = RGB(24, 17, 4);  // ink: text on gold

HBRUSH Brush(COLORREF c) {
    auto it = g_brushes.find(c);
    if (it != g_brushes.end()) return it->second;
    return g_brushes[c] = CreateSolidBrush(c);
}

COLORREF Mix(COLORREF a, COLORREF b, int percentB) {
    auto ch = [&](int s) { return (((a >> s) & 0xFF) * (100 - percentB) + ((b >> s) & 0xFF) * percentB) / 100; };
    return RGB(ch(0), ch(8), ch(16));
}

// The window's background under a control's rectangle r (in the control's coordinates)
void FillBack(HDC dc, HWND control, const RECT& r) {
    POINT at{0, 0};
    MapWindowPoints(control, GetParent(control), &at, 1);
    SetBrushOrgEx(dc, -at.x, -at.y, nullptr);
    FillRect(dc, &r, g_bg);
}

void Gradient(HDC dc, const RECT& r, COLORREF top, COLORREF bottom) {
    int h = r.bottom - r.top;
    for (int y = 0; y < h; ++y) {
        RECT row{r.left, r.top + y, r.right, r.top + y + 1};
        FillRect(dc, &row, Brush(Mix(top, bottom, h > 1 ? y * 100 / (h - 1) : 0)));
    }
}

// A square card with a micro-bevel: a 1 px border, a lit top edge and a darker bottom one
void Card(HDC dc, RECT r, COLORREF top, COLORREF bottom, COLORREF border) {
    FrameRect(dc, &r, Brush(border));
    InflateRect(&r, -1, -1);
    Gradient(dc, r, top, bottom);
    RECT lit{r.left, r.top, r.right, r.top + 1}, shade{r.left, r.bottom - 1, r.right, r.bottom};
    FillRect(dc, &lit, Brush(Mix(top, kWhite, 22)));
    FillRect(dc, &shade, Brush(Mix(bottom, kBlack, 35)));
}

// The game's title lettering: a black outline and drop shadow, the letters filled top to bottom. In the DC's font.
void OutlinedText(HDC dc, const std::wstring& text, const RECT& r, bool centre, COLORREF top, COLORREF bottom, int outline) {
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &size);
    int x = centre ? (r.left + r.right - size.cx) / 2 : r.left + outline, y = (r.top + r.bottom - size.cy) / 2;
    auto path = [&](int dx, int dy) {
        BeginPath(dc);
        TextOutW(dc, x + dx, y + dy, text.c_str(), (int)text.size());
        EndPath(dc);
    };
    SetBkMode(dc, TRANSPARENT);
    LOGBRUSH ink{BS_SOLID, kBlack, 0};
    HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_JOIN_ROUND | PS_ENDCAP_ROUND, outline * 2, &ink, 0, nullptr);
    HGDIOBJ oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(BLACK_BRUSH));
    path(outline, outline);  // the shadow
    StrokeAndFillPath(dc);
    path(0, 0);
    StrokePath(dc);
    path(0, 0);
    int saved = SaveDC(dc);
    SelectClipPath(dc, RGN_AND);
    Gradient(dc, RECT{x, y, x + size.cx, y + size.cy}, top, bottom);
    RestoreDC(dc, saved);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

std::wstring Upper(std::wstring s) {
    if (!s.empty()) CharUpperBuffW(s.data(), (DWORD)s.size());  // the accents and Cyrillic too
    return s;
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
    FillBack(dc, di->hwndItem, r);
    HFONT font = (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0);
    if (font != g_fonts[(int)Font::Big] && font != g_fonts[(int)Font::Title]) font = g_fonts[(int)Font::Bold];  // condensed
    std::wstring text = Upper(WindowText(di->hwndItem));  // the menus' capitals
    COLORREF fg = kText;
    int spacing = Px(1);
    switch (b.kind) {
        case Button::Primary:
        case Button::Banner: {
            COLORREF top = disabled ? kPanelHi : pressed ? kAmber : b.hover ? Mix(kAmberHi, kWhite, 18) : kAmberHi;
            COLORREF bottom = disabled ? kPanel : pressed ? Mix(kAmber, kBlack, 30) : Mix(kAmber, kBlack, 14);
            Card(dc, r, top, bottom, disabled ? kLine : RGB(12, 9, 3));
            fg = disabled ? kMuted : kInk;
            break;
        }
        case Button::Secondary:
        case Button::Danger: {
            COLORREF accent = b.kind == Button::Danger ? kDanger : kAmber;
            COLORREF border = b.hover && !disabled ? Mix(accent, kPanel, 35) : b.kind == Button::Danger ? Mix(kDanger, kPanel, 55) : kLine;
            Card(dc, r, pressed ? kPanel : b.hover ? kPanelHi : Mix(kPanel, kWhite, 3), kPanel, border);
            if (b.hover && !disabled) {  // the game's marker beside the item under the pointer
                RECT mark{r.left + 1, r.top + 1, r.left + 1 + Px(3), r.bottom - 1};
                FillRect(dc, &mark, Brush(accent));
            }
            fg = disabled ? kMuted : b.kind == Button::Danger ? kDanger : kText;
            break;
        }
        case Button::Tab: {
            fg = b.selected ? kAmberHi : b.hover ? kText : kMuted;
            spacing = Px(2);
            if (b.selected || b.hover) {  // a gold bar, glowing upwards when chosen
                RECT bar{r.left + Px(8), r.bottom - Px(b.selected ? 3 : 1), r.right - Px(8), r.bottom};
                FillRect(dc, &bar, Brush(b.selected ? kAmber : Mix(kAmber, kBg, 55)));
                for (int i = 1; b.selected && i <= 3; ++i) {
                    RECT glow{bar.left, bar.top - i * Px(2), bar.right, bar.top - (i - 1) * Px(2)};
                    FillRect(dc, &glow, Brush(Mix(kAmber, kBg, 70 + i * 8)));
                }
            }
            break;
        }
        case Button::Lang: {
            Card(dc, r, b.selected ? kAmberHi : b.hover ? kPanelHi : kPanel, b.selected ? Mix(kAmber, kBlack, 14) : kPanel,
                 b.selected ? RGB(12, 9, 3) : kLine);
            fg = b.selected ? kInk : kText;
            break;
        }
        case Button::Toggle: {
            int h = r.bottom - r.top;
            COLORREF track = b.selected ? (b.hover ? kAmberHi : kAmber) : (b.hover ? Mix(kPanelHi, kText, 10) : kPanelHi);
            Card(dc, r, track, b.selected ? Mix(track, kBlack, 15) : Mix(track, kBlack, 25), b.selected ? RGB(12, 9, 3) : kLine);
            int d = h - Px(10);
            int x = b.selected ? r.right - Px(5) - d : r.left + Px(5);
            RECT knob{x, r.top + Px(5), x + d, r.top + Px(5) + d};
            Card(dc, knob, b.selected ? kWhite : kMuted, b.selected ? RGB(220, 220, 220) : Mix(kMuted, kBlack, 25), kBlack);
            return;
        }
    }
    if (pressed && b.kind != Button::Tab) OffsetRect(&r, 0, 1);
    HGDIOBJ oldFont = SelectObject(dc, font);
    bool display = font == g_fonts[(int)Font::Big] || font == g_fonts[(int)Font::Title];
    if (display && !disabled && (b.kind == Button::Primary || b.kind == Button::Banner)) {
        OutlinedText(dc, text, r, true, kWhite, RGB(222, 222, 222), Px(2));  // Play: the game's title lettering
    } else {
        SetTextCharacterExtra(dc, spacing);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, fg);
        DrawTextW(dc, text.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SetTextCharacterExtra(dc, 0);
    }
    SelectObject(dc, oldFont);
}

void DrawWarning(const DRAWITEMSTRUCT* di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    FillBack(dc, di->hwndItem, r);
    Card(dc, r, Mix(kAmberDark, kAmber, 6), kAmberDark, Mix(kAmber, kAmberDark, 50));
    RECT bar{r.left + 1, r.top + 1, r.left + 1 + Px(3), r.bottom - 1};
    FillRect(dc, &bar, Brush(kAmber));
    RECT t{r.left + Px(16), r.top + Px(8), r.right - Px(12), r.bottom - Px(8)};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kAmberHi);
    HGDIOBJ oldFont = SelectObject(dc, (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
    DrawTextW(dc, WindowText(di->hwndItem).c_str(), -1, &t, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, oldFont);
}

// The logo: the title lettering in gold
void DrawLogo(const DRAWITEMSTRUCT* di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    FillBack(dc, di->hwndItem, r);
    HGDIOBJ oldFont = SelectObject(dc, (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
    OutlinedText(dc, Upper(WindowText(di->hwndItem)), r, false, kAmberHi, RGB(200, 128, 28), Px(2));
    SelectObject(dc, oldFont);
}

// A progress bar as the game's stat bars (respect, stamina): black frame, dark track, the gold part with a lit edge
void DrawBar(const DRAWITEMSTRUCT* di, int perMille) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    FillBack(dc, di->hwndItem, r);
    FrameRect(dc, &r, Brush(kBlack));
    RECT in = r;
    InflateRect(&in, -1, -1);
    FrameRect(dc, &in, Brush(kLine));
    InflateRect(&in, -Px(2), -Px(2));
    Gradient(dc, in, RGB(16, 16, 19), RGB(30, 30, 35));
    if (perMille > 0) {
        RECT f = in;
        f.right = in.left + (int)((long long)(in.right - in.left) * (perMille > 1000 ? 1000 : perMille) / 1000);
        Gradient(dc, f, kAmberHi, Mix(kAmber, kBlack, 25));
        RECT lit{f.left, f.top, f.right, f.top + 1};
        FillRect(dc, &lit, Brush(Mix(kAmberHi, kWhite, 35)));
    }
    std::wstring text = Upper(WindowText(di->hwndItem));
    SetBkMode(dc, TRANSPARENT);
    SetTextCharacterExtra(dc, Px(1));
    HGDIOBJ oldFont = SelectObject(dc, (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
    UINT flags = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
    RECT shadow = r;
    OffsetRect(&shadow, 1, 1);
    SetTextColor(dc, kBlack);
    DrawTextW(dc, text.c_str(), -1, &shadow, flags);
    SetTextColor(dc, kText);
    DrawTextW(dc, text.c_str(), -1, &r, flags);
    SetTextCharacterExtra(dc, 0);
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
    auto make = [](int size, int weight, const wchar_t* face) {
        return CreateFontW(-Px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    // The first face of each list that Windows has with every letter of the three languages; Windows' own fonts, none
    // shipped (Pricedown and Bank Gothic, the game's, may not be given away, and Pricedown has no Cyrillic):
    // the display face as the game's titles, the condensed one as its menus, Segoe UI for reading
    auto pick = [&](std::initializer_list<const wchar_t*> faces, int weight) -> const wchar_t* {
        static const wchar_t sample[] = L"ÁÉÍÓÚÑñ¿¡ЖЁЯжёяЙй";
        for (const wchar_t* face : faces) {
            HFONT f = make(20, weight, face);
            HGDIOBJ old = SelectObject(dc, f);
            wchar_t got[LF_FACESIZE] = {};
            GetTextFaceW(dc, LF_FACESIZE, got);
            WORD glyphs[32] = {};
            int n = (int)wcslen(sample);
            bool all = !_wcsicmp(got, face) && GetGlyphIndicesW(dc, sample, n, glyphs, GGI_MARK_NONEXISTING_GLYPHS) == (DWORD)n;
            for (int i = 0; all && i < n; ++i) all = glyphs[i] != 0xFFFF;
            SelectObject(dc, old);
            DeleteObject(f);
            if (all) return face;
        }
        return L"Segoe UI";
    };
    const wchar_t* display = pick({L"Impact", L"Arial Black", L"Segoe UI Black"}, FW_NORMAL);
    const wchar_t* condensed = pick({L"Bahnschrift SemiBold Condensed", L"Bahnschrift SemiBold", L"Franklin Gothic Medium Cond"}, FW_SEMIBOLD);
    ReleaseDC(nullptr, dc);
    g_fonts[(int)Font::Normal] = make(14, FW_NORMAL, L"Segoe UI");
    g_fonts[(int)Font::Small] = make(12, FW_NORMAL, L"Segoe UI");
    g_fonts[(int)Font::Bold] = make(16, FW_SEMIBOLD, condensed);
    g_fonts[(int)Font::Title] = make(34, FW_NORMAL, display);
    g_fonts[(int)Font::Big] = make(23, FW_NORMAL, display);
    g_fonts[(int)Font::Mono] = make(14, FW_NORMAL, L"Consolas");

    // the background: the header's strip, then #121215 down to #0A0A0C, one column the brush repeats across
    int h = Px(kHeight);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), 1, -h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HBITMAP column = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (column && bits) {
        auto lerp = [](COLORREF a, COLORREF b, float t) {
            auto ch = [&](int s) { return (int)(((a >> s) & 0xFF) + (((int)((b >> s) & 0xFF)) - (int)((a >> s) & 0xFF)) * t + 0.5f); };
            return (uint32_t)ch(0) << 16 | (uint32_t)ch(8) << 8 | (uint32_t)ch(16);  // BGRA from a COLORREF
        };
        int header = Px(kHeaderH);
        for (int y = 0; y < h; ++y)
            ((uint32_t*)bits)[y] = y < header ? lerp(RGB(30, 30, 35), kHeader, (float)y / header)
                                              : lerp(kBgTop, kBgBottom, (float)(y - header) / std::max(1, h - header));
        g_bg = CreatePatternBrush(column);
        DeleteObject(column);
    }
    if (!g_bg) g_bg = Brush(kBg);
}

int Px(int logical) { return MulDiv(logical, g_dpi, 96); }
HFONT GetFont(Font f) { return g_fonts[(int)f]; }
HBRUSH BgBrush() { return g_bg; }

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
    DWORD style = kind == Text::Warning || kind == Text::Title ? SS_OWNERDRAW : SS_LEFT | SS_NOPREFIX;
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
        InvalidateRect(control, nullptr, TRUE);  // an owner-drawn note is not drawn again by its new text alone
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
        auto label = g_labels.find(di->hwndItem);
        if (label != g_labels.end() && label->second == Text::Title) DrawLogo(di);
        else DrawWarning(di);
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
    // the window's gradient under the label, from where the label lies
    POINT at{0, 0};
    MapWindowPoints(control, GetParent(control), &at, 1);
    SetBrushOrgEx(dc, -at.x, -at.y, nullptr);
    SetTextColor(dc, fg);
    SetBkColor(dc, kBg);
    SetBkMode(dc, TRANSPARENT);
    return g_bg;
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

void OpenLink(const std::wstring& url) { ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }

}  // namespace launcher::ui
