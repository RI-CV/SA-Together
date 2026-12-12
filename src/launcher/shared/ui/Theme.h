#pragma once
#include <windows.h>

#include <string>
#include <vector>

namespace launcher::ui {

// SA:Together's look: near-black surfaces, light text, amber accents.
constexpr COLORREF kBg = RGB(17, 17, 19);
constexpr COLORREF kHeader = RGB(24, 24, 27);
constexpr COLORREF kPanel = RGB(32, 32, 36);
constexpr COLORREF kPanelHi = RGB(48, 48, 54);
constexpr COLORREF kLine = RGB(52, 52, 58);
constexpr COLORREF kText = RGB(234, 234, 236);
constexpr COLORREF kMuted = RGB(150, 150, 158);
constexpr COLORREF kAmber = RGB(245, 166, 35);
constexpr COLORREF kAmberHi = RGB(255, 190, 80);
constexpr COLORREF kAmberDark = RGB(64, 46, 16);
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

}  // namespace launcher::ui
