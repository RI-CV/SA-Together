#include "widgets/chrome/Scroll.h"

#include <windows.h>

#include <algorithm>
#include <cmath>

namespace coop::launcher::widgets {

using namespace gfx;

void Scroll::Begin(ui::Ui& ui, const ui::Rect& box, int count, float row, bool wheel, int before) {
    m_box = box, m_row = row;
    m_most = std::max(0.0f, (float)count * row - box.h);
    const ui::Input& in = ui.In();
    float to = m_to - (wheel ? in.wheel * 2 * row : 0);
    if (in.key == VK_NEXT) to += box.h - row;
    if (in.key == VK_PRIOR) to -= box.h - row;
    if (in.key == VK_HOME) to = 0;
    if (in.key == VK_END) to = m_most;
    int focus = ui.Focus() - before;
    if (focus != m_focus && !in.moved && focus >= 0 && focus < count) {
        float y = (float)focus * row, margin = std::min(row, (box.h - row) / 2);  // clear of the fades
        to = std::clamp(to, y + row + margin - box.h, y - margin);
    }
    bool first = m_focus < 0;
    m_focus = focus;
    m_to = std::clamp(to, 0.0f, m_most);
    uint64_t now = GetTickCount64();
    m_at += (m_to - m_at) * (1 - std::exp(-(float)(now - m_since) / 60.0f));
    if (first || std::fabs(m_to - m_at) < 0.5f) m_at = m_to;
    m_since = now;
    ui.Within(box);
}

void Scroll::End(ui::Ui& ui) {
    auto& g = ui.g;
    for (int i = 0; i < 12; ++i) {  // the rows fade where the list goes on
        const Colour shade = (Colour)(230 - i * 19) << 24;
        if (m_at < m_most) g.Fill(m_box.x, m_box.y + m_box.h - 3 * (float)(i + 1), m_box.w, 3, shade);
        if (m_at > 0) g.Fill(m_box.x, m_box.y + 3 * (float)i, m_box.w, 3, shade);
    }
    ui.Within({});
    if (m_most <= 0) return;
    float part = m_box.h * m_box.h / (m_box.h + m_most), x = m_box.x + m_box.w + 6;
    g.Fill(x, m_box.y, 3, m_box.h, 0x404A5A6B);
    g.Fill(x, m_box.y + (m_box.h - part) * m_at / m_most, 3, part, colour::kNormal);
}

uint64_t Scroll::FrameAt() const { return m_at == m_to ? 0 : GetTickCount64() + 15; }

}  // namespace coop::launcher::widgets
