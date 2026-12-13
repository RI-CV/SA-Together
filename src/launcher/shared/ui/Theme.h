#pragma once
#include <windows.h>

#include <string>
#include <vector>

namespace launcher::ui {

// SA:Together's look, after San Andreas' own menus: near-black surfaces in a faint gradient, light text, gold accents,
// square cards with a micro-bevel. The logo and Play in a heavy display face with a black outline, the buttons and
// tabs in condensed capitals, long texts in Segoe UI (Theme.cpp: the faces and their fallbacks).
constexpr COLORREF kBgTop = RGB(18, 18, 21);    // #121215
constexpr COLORREF kBgBottom = RGB(10, 10, 12); // #0A0A0C
constexpr COLORREF kBg = RGB(14, 14, 17);
constexpr COLORREF kHeader = RGB(24, 24, 28);
constexpr COLORREF kPanel = RGB(26, 26, 30);
constexpr COLORREF kPanelHi = RGB(40, 40, 46);
constexpr COLORREF kLine = RGB(46, 46, 52);
constexpr COLORREF kText = RGB(242, 242, 242);  // #F2F2F2
constexpr COLORREF kMuted = RGB(150, 150, 158);
constexpr COLORREF kAmber = RGB(229, 169, 59);   // #E5A93B, the gold
constexpr COLORREF kAmberHi = RGB(245, 185, 66); // #F5B942, hover and selection
constexpr COLORREF kAmberDark = RGB(58, 42, 14);
constexpr COLORREF kDanger = RGB(229, 72, 77);
constexpr COLORREF kOk = RGB(61, 214, 140);

// Window messages of the launcher's own (worker threads -> the main window)
constexpr UINT WM_APP_RELEASES = WM_APP + 1;   // the GitHub check ended
constexpr UINT WM_APP_PROGRESS = WM_APP + 2;   // wParam: 0 download, 1 install; lParam: per mille
constexpr UINT WM_APP_INSTALLED = WM_APP + 3;  // lParam: a heap updater::Result, the receiver deletes it

enum class Font { Normal, Small, Bold, Title, Big, Mono };
enum class Button { Primary, Secondary, Danger, Tab, Lang, Toggle, Banner };
enum class Text { Normal, Muted, Title, Accent, Ok, Error, Warning /* a boxed amber note */ };

void Init();  // the system DPI, fonts and brushes
int Px(int logical);  // logical pixels (96 DPI) to the screen's
HFONT GetFont(Font f);
HBRUSH BgBrush();

HWND MakeButton(HWND parent, int id, Button kind, int x, int y, int w, int h, Font font = Font::Normal);
void SetSelected(HWND button, bool on);  // the selected tab or language, a toggle that is on
bool IsSelected(HWND button);
HWND MakeLabel(HWND parent, Text kind, int x, int y, int w, int h, Font font = Font::Normal);
void SetTextKind(HWND label, Text kind);
HWND MakeList(HWND parent, int id, int x, int y, int w, int h);
void SetColumns(HWND list, const std::vector<std::pair<const wchar_t*, int>>& columns);  // titles and logical widths
void ClearList(HWND list);
void AddRow(HWND list, const std::vector<std::wstring>& cells, LPARAM data);
int SelectedRow(HWND list);  // -1 when none
LPARAM RowData(HWND list, int row);
void SelectRow(HWND list, int row);
HWND MakeNotes(HWND parent, int x, int y, int w, int h);  // a read-only scrolling text
HWND MakeProgress(HWND parent, int x, int y, int w, int h);
void SetProgress(HWND bar, int perMille, const std::wstring& text);

void SetText(HWND control, const std::wstring& text);
void Place(HWND control, int x, int y, int w, int h);  // logical pixels

// The window's handlers: the owner-drawn buttons, boxes and bar, and the colours of the system's controls.
bool DrawItem(const DRAWITEMSTRUCT* di);
HBRUSH CtlColor(HDC dc, HWND control);
LRESULT ListCustomDraw(LPARAM lp);  // a list's NM_CUSTOMDRAW: its selected row in amber

// Dialogs in the current language
void Info(HWND owner, const std::wstring& text);
void Error(HWND owner, const std::wstring& text);
bool Confirm(HWND owner, const std::wstring& title, const std::wstring& text, const std::wstring& yes,
             const std::wstring& no, bool warning);
std::vector<std::wstring> PickFiles(HWND owner, const wchar_t* filterName, const wchar_t* patterns);
std::wstring PickFolder(HWND owner, const wchar_t* title);
void OpenFolder(const std::wstring& path);
void OpenLink(const std::wstring& url);  // in the default browser

}  // namespace launcher::ui
