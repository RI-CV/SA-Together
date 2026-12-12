#pragma once
#include <windows.h>
#include <commctrl.h>

#include <vector>

namespace launcher::ui {

// The window's layout, in logical pixels (96 DPI)
constexpr int kWidth = 860, kHeight = 580;
constexpr int kMargin = 24;
constexpr int kContentTop = 184;

// One tab of the window: its controls are children of the main window, shown while the tab is chosen.
class Page {
public:
    virtual ~Page() = default;
    virtual void Create(HWND parent) = 0;
    virtual void Retext() = 0;   // the language changed
    virtual void Refresh() {}    // read the disk again (the window came back to the front)
    virtual bool OnCommand(int id) { return false; }
    virtual bool OnNotify(const NMHDR* nm) { return false; }

    void Show(bool on) {
        m_shown = on;
        for (HWND h : m_controls) ShowWindow(h, on && Visible(h) ? SW_SHOW : SW_HIDE);
    }
    bool Shown() const { return m_shown; }

protected:
    // A control shown with the page only while it says so (a page's second view, a note)
    virtual bool Visible(HWND) const { return true; }
    HWND Add(HWND h) {
        m_controls.push_back(h);
        return h;
    }
    std::vector<HWND> m_controls;
    HWND m_parent = nullptr;
    bool m_shown = false;
};

}  // namespace launcher::ui
