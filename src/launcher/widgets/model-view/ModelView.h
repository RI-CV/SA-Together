#pragma once
#include <windows.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "shared/lib/renderware/RwModel.h"

namespace launcher {

// A skin's model in a box, drawn by the launcher itself (no Direct3D): drag to turn it, the wheel to come closer, a
// double click puts it back. Read on a thread of its own (a .txd may be tens of MB), only while the box is shown.
class ModelView {
public:
    HWND Create(HWND parent, int x, int y, int w, int h);  // logical pixels, hidden
    void Show(const std::wstring& dff, const std::wstring& txd);  // the same files, unchanged: nothing
    void Clear();
    void Retext() { Invalidate(); }

private:
    enum class State { None, Waiting, Loading, Ready, Failed };
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);
    void Start();
    void Invalidate();
    void Render(int w, int h);
    void Paint();

    HWND m_hwnd = nullptr;
    State m_state = State::None;
    std::wstring m_dff, m_txd, m_stamp;  // the files shown and their sizes and times
    unsigned m_generation = 0;
    std::unique_ptr<rw::Model> m_model;
    float m_yaw = 0, m_zoom = 1;
    bool m_dragging = false;
    int m_dragX = 0;
    float m_dragYaw = 0;
    std::vector<uint32_t> m_frame;
    int m_frameW = 0, m_frameH = 0;
    bool m_dirty = true;
};

}  // namespace launcher
