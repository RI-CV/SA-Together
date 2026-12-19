#pragma once
#include <functional>
#include <string>

#include "widgets/question/Question.h"

namespace coop::launcher::widgets {

// What may keep the game from starting, asked before it starts: no ASI loader, the enlarged screen of Windows, mods that
// clash with SA:Together. The page shows the box as any Question.
class Preflight {
public:
    void Go(std::function<void()> start);  // start: at once when there is nothing to ask
    Question& Box() { return m_ask; }
    const Question& Box() const { return m_ask; }

private:
    void Next();

    Question m_ask;
    std::function<void()> m_start;
    int m_step = 0;
};

// The questions by themselves, for the pages that offer the same: done runs after the answer
std::wstring DisplayText();              // why the display setting is needed
bool FixDisplayHere(bool on);            // of the current folder's exe
std::wstring PutLoaderHere();            // what went wrong, empty when the loader is in
std::wstring DisableConflictsHere();     // the same

}  // namespace coop::launcher::widgets
