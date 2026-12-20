#pragma once
#include <cstdint>

#include "shared/ui/Ui.h"

namespace coop::launcher::widgets {

// A list of rows of one height that does not fit its place: the wheel, PgUp and PgDn, Home and End move it, and the row the
// keyboard walks to comes into sight. Its rows are the first items of the page, or those after the first few (before).
class Scroll {
public:
    // Between Begin and End the rows show only inside box; wheel: the mouse is not over something else that takes it
    void Begin(ui::Ui& ui, const ui::Rect& box, int count, float row, bool wheel = true, int before = 0);
    float Y(int i) const { return m_box.y + (float)i * m_row - m_at; }
    bool Seen(int i) const { return Y(i) + m_row > m_box.y && Y(i) < m_box.y + m_box.h; }
    void End(ui::Ui& ui);
    uint64_t FrameAt() const;  // for the page's: the list glides

private:
    ui::Rect m_box;
    float m_row = 45, m_at = 0, m_to = 0, m_most = 0;
    int m_focus = -1;
    uint64_t m_since = 0;
};

}  // namespace coop::launcher::widgets
