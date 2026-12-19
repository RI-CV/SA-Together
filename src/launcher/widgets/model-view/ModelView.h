#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "shared/lib/renderware/RwModel.h"
#include "shared/ui/Ui.h"

namespace coop::launcher::widgets {

// A skin's model standing on the screen as the characters of the main one, drawn by the launcher itself (no Direct3D): the
// mouse drags it round and its wheel brings it closer. Read off the window's thread (a .txd may be tens of MB).
class ModelView {
public:
    void Show(const std::wstring& dff, const std::wstring& txd);  // the same files, unchanged: nothing
    void Clear();
    void Turn(float angle);
    void Frame(ui::Ui& ui, const ui::Rect& box);
    bool Busy() const { return m_state == State::Loading; }
    uint64_t FrameAt() const { return m_state == State::Waiting ? m_readAt : 0; }

private:
    enum class State { None, Waiting, Loading, Ready, Failed };
    void Read();
    void Render(int w, int h);

    State m_state = State::None;
    std::wstring m_dff, m_txd, m_stamp;  // the files shown and their sizes and times
    std::shared_ptr<unsigned> m_asked = std::make_shared<unsigned>(0);  // the last reading: an earlier one's model is dropped
    uint64_t m_readAt = 0;
    std::unique_ptr<rw::Model> m_model;
    float m_yaw = 0, m_zoom = 1;
    std::vector<uint32_t> m_frame;
    int m_w = 0, m_h = 0;
    bool m_dirty = true;
};

}  // namespace coop::launcher::widgets
