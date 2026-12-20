#pragma once
// Tiny immediate-mode widgets for the co-op menus (mouse + keyboard), laid out as the game's own menus and in the mod's
// own colours: dark neutral panels, an amber accent for the selected item and the titles, grey for the rest.
#include <cstdint>
#include <string>

namespace coop::ui::w {

// the mod's palette, all of it here (the names kept from the game's frontend palette it replaced: kSaBlue is the accent)
constexpr uint32_t kSaBlue = 0xFFF2B53A;    // the accent: selected item, titles, the panels' header bar
constexpr uint32_t kSaSlate = 0xFF6E6E74;   // other items
constexpr uint32_t kSaMuted = 0xFF9C9CA3;   // captions and hints (a lighter grey for small text)
constexpr uint32_t kSaGreen = 0xFF5FA04E;   // the money green, lifted for text on black
constexpr uint32_t kSaRed = 0xFFC8282D;     // a little brighter than the health bar, for text on black
constexpr uint32_t kSaLine = 0xFF3A3A40;    // separators, field borders
constexpr uint32_t kSaPanel = 0xFF0E0E10;   // a window's background (at the opacity the player chose)
constexpr uint32_t kSaField = 0xFF19191C;   // text boxes, list rows
constexpr uint32_t kSaRowLit = 0xFF2C2620;  // the list row chosen or under the mouse: the accent, faint
constexpr uint32_t kSaTrack = 0xFF222226;   // a slider's or scroll bar's track
constexpr uint32_t kSaOff = 0xFF3E3E44;     // an item that cannot be used

// The colours of TextBox and of the dragged Slider, the mod's amber unless a window sets its own while it draws (the F9
// window has the game's). boxed: a text box with its whole outline, else only the line under it
struct Look {
    uint32_t accent = kSaBlue, item = kSaSlate, muted = kSaMuted, line = kSaLine, field = kSaField, track = kSaTrack;
    bool boxed = true;
};
void SetLook(const Look& look);

void BeginFrame();  // call once per frame before widgets
void EndFrame();

// Returns the y where the content starts (below the title).
float Panel(float x, float y, float w, float h, const char* asciiTitle);
void Label(float x, float y, const std::string& utf8, uint32_t argb = 0xFFE0E0E0, bool small = false);
// A menu item (text, no box). lit = drawn as the selected item, big = the large menu font. Returns true when clicked.
bool Button(const char* id, float x, float y, float w, float h, const std::string& label, bool enabled = true,
            bool lit = false, bool big = false);
bool Tab(const char* id, float x, float y, float w, float h, const std::string& label, bool active, bool small = false);
// Single-line text box. Returns true when Enter was pressed inside it.
bool TextBox(const char* id, float x, float y, float w, float h, std::wstring& value, size_t maxLen,
             bool password = false, bool digitsOnly = false, const char* placeholder = nullptr);
// "< text >" selector. Returns -1/+1 when an arrow was clicked, 0 otherwise.
int Selector(const char* id, float x, float y, float w, float h, const std::string& text);
bool Checkbox(const char* id, float x, float y, const std::string& label, bool& value);
// A slider in (x, y, w, h): a long track and a big knob, min to max in steps of step. A press anywhere on the track puts the
// knob there and drags it while the button is held, the value changing as it moves; the wheel and the left and right
// arrows move it a step while keys (the caller's area under the cursor). mark: a value with a tick on the track (none:
// below min); dim: drawn greyed, still working. Returns true when the value changed.
bool Slider(const char* id, float x, float y, float w, float h, int& value, int min, int max, int step, bool keys,
            int mark = -1, bool dim = false);
// A bar dragged with the mouse, value within lo and hi. True once, when it is let go (the moment to save it).
bool Slider(const char* id, float x, float y, float w, float h, float& value, float lo, float hi);
// a window's background at the opacity the player chose (the F9 window's keys page)
uint32_t Background(uint32_t argb);

void SetFocus(const char* id);
bool AnyTextFocused();
void DrawCursor();
std::wstring ClipboardText();

}  // namespace coop::ui::w
