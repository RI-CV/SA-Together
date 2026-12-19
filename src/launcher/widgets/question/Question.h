#pragma once
#include <functional>
#include <string>
#include <vector>

#include "shared/ui/Ui.h"

namespace coop::launcher::widgets {

// The game's question box over a page: its text and the answers as menu items, the cursor on one of them. Esc is the last
// answer. The page draws itself under it muted:
//     ui.Mute(m_ask.Open(), m_ask.Under()); ...the page...; ui.Mute(false); m_ask.Frame(ui);
class Question {
public:
    // then: the index of the answer; it may ask the next question
    void Ask(std::wstring title, std::wstring text, std::vector<std::wstring> answers, std::function<void(int)> then, int first = 0);
    bool Open() const { return m_open; }
    int Under() const { return m_under; }  // the page's focus, back when the box closes
    void Frame(ui::Ui& ui);

private:
    bool m_open = false, m_fresh = false, m_chained = false;
    int m_first = 0, m_under = 0;
    std::wstring m_title, m_text;
    std::vector<std::wstring> m_answers;
    std::function<void(int)> m_then;
};

}  // namespace coop::launcher::widgets
