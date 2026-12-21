#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace coop::ui {

// The keys under a call in the middle of the screen: Y and N, or right and left on the D-pad with the game set to a pad
// (they are its own yes and no to people in the street, and answer the calls too: core::PadAnswers). No `no`: Y alone
std::string AnswerHint(const char* yes, const char* no = nullptr);
// the answers the last hint made offers, once: 0 no hint since, 1 yes alone, 2 yes and no
int TakeAnswers();

// Window-procedure level input. The game reads the keyboard only through window messages
// (WM_KEYDOWN/UP) and the mouse through DirectInput, so:
//  * keyboard capture = swallowing the messages;
//  * mouse capture    = skipping CPad::UpdateMouse (hooked in Patches) and not re-centring the cursor.
struct InputState {
    // per-frame event queues (filled by the window procedure, consumed by the UI each frame)
    std::vector<int> keyDowns;   // virtual keys (incl. auto-repeat)
    std::vector<wchar_t> chars;  // typed characters
    float mouseX = 0, mouseY = 0;  // in back-buffer pixels
    bool lmb = false;
    bool lmbPressed = false;   // went down this frame
    bool lmbReleased = false;
    int wheel = 0;
    bool ctrl = false, shift = false;
};

class Input {
public:
    void Install(void* hwnd);
    bool Installed() const { return m_hwnd != nullptr; }

    // While set, keyboard messages never reach the game.
    void SetKeyboardCapture(bool on);
    // While set, the game does not receive mouse input and the cursor is free.
    void SetMouseCapture(bool on);
    bool KeyboardCaptured() const { return m_kbCapture; }
    bool MouseCaptured() const { return m_mouseCapture; }
    // Captured while the game holds the mouse exclusively (its fullscreen play, unless Windows' cursor is seen moving, or
    // the game's reading moving while Windows' cursor stands): our cursor moves by the game's own reading of the mouse
    bool CursorFromGameMouse() const;
    // While captured, CPad::UpdateMouse (Patches) gives the game's reading of the mouse here every frame
    void FeedGameMouse(float dx, float dy, bool lmb, int wheel);
    // The mouse's side buttons as keys of the F9 window's keys page (VK_XBUTTON1 back, VK_XBUTTON2 forward). The game's
    // DirectInput holding the mouse exclusively keeps them from Windows (no message, no GetAsyncKeyState), and its own
    // reading has them: CPad::UpdateMouse (Patches) gives that reading here every frame, a press of either one goes to
    // core::OnKeyDown, and the answer is the buttons it took (bit 0 back, bit 1 forward), kept from the game till let go.
    uint8_t FeedSideButtons(bool gameBack, bool gameForward);
    bool SideButtonHeld(int vk) const;  // VK_XBUTTON1 or 2 down, by Windows or the game's reading; false for other keys

    InputState& State() { return m_state; }
    void EndFrame();  // clears per-frame events

    // What was typed since the last call, for the chat: it reads in the game's step (CommonFrame), the windows read
    // where they are drawn. A frame mod drawing frames between the game's 30 Hz steps (#167) had the keys of a frame
    // that was only drawn cleared before the chat's turn.
    struct Typed {
        std::vector<int> keyDowns;
        std::vector<wchar_t> chars;
        int wheel = 0;
    };
    Typed TakeTyped() { return std::exchange(m_typed, {}); }
    void UpdateMouse(float backBufferW, float backBufferH);

    void* Hwnd() const { return m_hwnd; }
    // Called by the window procedure. Returns true if the message must not reach the game.
    bool OnMessage(unsigned msg, uintptr_t wParam, intptr_t lParam);

    // Clears the game's keyboard state so no key stays "held" after capture starts.
    static void ClearGameKeys();

private:
    void* m_hwnd = nullptr;
    bool m_kbCapture = false;
    bool m_mouseCapture = false;
    bool m_fromGame = false;          // the cursor below is ours (CursorFromGameMouse)
    float m_gameX = 0, m_gameY = 0;  // in client pixels
    bool m_gameLmb = false;
    // Windows' cursor stands still while the game reads the mouse moving: DirectInput holds it exclusively, whatever the
    // game says of its fullscreen (UpdateMouse)
    bool m_heldByGame = false;
    // Windows' cursor moves under our windows though the game says it is in fullscreen (a borderless window of
    // WidescreenFix's), and the game's reading may stand still meanwhile: ours follows Windows' (UpdateMouse)
    bool m_osMoving = false;
    float m_gameMotion = 0;     // how far the game's reading moved since Windows' cursor last did, in client pixels
    long m_osX = 0, m_osY = 0;  // Windows' cursor at the last frame, in client pixels
    bool m_osKnown = false;     // false: the next frame only takes its place (we put it somewhere ourselves)
    bool m_sideDown[2] = {}, m_sideTaken[2] = {};  // back and forward: held, and their press taken by a key of ours
    InputState m_state;
    Typed m_typed;
};

Input& In();

}  // namespace coop::ui
