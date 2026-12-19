#include "widgets/question/Question.h"

#include <windows.h>

#include <algorithm>
#include <utility>

#include "shared/lib/i18n/Lang.h"

namespace coop::launcher::widgets {

using namespace gfx;

void Question::Ask(std::wstring title, std::wstring text, std::vector<std::wstring> answers, std::function<void(int)> then, int first) {
    m_title = std::move(title), m_text = std::move(text), m_answers = std::move(answers), m_then = std::move(then);
    m_first = first;
    m_open = m_fresh = true;
}

void Question::Frame(ui::Ui& ui) {
    if (!m_open) return;
    if (std::exchange(m_fresh, false)) {  // asked in this pass: the next one draws it with the cursor on its answer
        if (!std::exchange(m_chained, false)) m_under = ui.Focus();
        ui.SetFocus(m_first);
        return;
    }
    auto& g = ui.g;
    constexpr float kPad = 44, kTextW = 700, kW = kTextW + 2 * kPad;
    const float titleH = g.LineHeight(style::kCard) + 16, textH = g.Wrapped(style::kInput, 0, 0, kTextW, m_text, 0, false);
    const float h = kPad + titleH + textH + 24 + (float)m_answers.size() * ui.ItemHeight() + kPad - 12;
    const float x = (ui.W - kW) / 2, y = std::max(20.0f, (ui.H - h) / 2);
    g.Fill(0, 0, ui.W, ui.H, colour::kOverlay);
    g.Fill(x - 2, y - 2, kW + 4, h + 4, colour::kNormal);
    g.Fill(x, y, kW, h, colour::kBlack);
    g.Text(style::kCard, x + kPad, y + kPad, m_title, colour::kSelected);
    g.Wrapped(style::kInput, x + kPad, y + kPad + titleH, kTextW, m_text, colour::kGray);
    int chosen = -1;
    float ay = y + kPad + titleH + textH + 24;
    for (int i = 0; i < (int)m_answers.size(); ++i, ay += ui.ItemHeight())
        if (ui.Item(m_answers[i], x + kPad - 12, ay)) chosen = i;
    if (chosen < 0 && ui.In().key == VK_ESCAPE) chosen = (int)m_answers.size() - 1, ui::Play(ui::Sound::Back);
    ui.hint = TR(L"Enter или щелчок - выбрать", L"Return or click - select");
    if (chosen < 0) return;
    m_open = false;
    auto then = std::move(m_then);
    then(chosen);
    if (m_open) m_chained = true;
    if (m_open) return Frame(ui);
    ui.SetFocus(m_under);
}

}  // namespace coop::launcher::widgets
