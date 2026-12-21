#pragma once
#include <string>

namespace coop::ui {

void RenderOverlay();   // status line, the contest's board, flow status

// The question in the middle of the screen that waits for a Y or N, for the F9 window that hides it
struct Call {
    std::string text, hint;
    int answers = 0;  // 1: yes alone, 2: yes and no; 0: nothing is asked
};
Call PendingCall();
bool AnswerCall(bool yes);  // false: nothing took it

}  // namespace coop::ui
