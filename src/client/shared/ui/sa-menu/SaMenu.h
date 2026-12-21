#pragma once
// The F9 window's look: San Andreas' own menu pages. A dark sheet without frames, the items one under another at the
// left with the cross beside the open one, and at the right rows of a name and its value that light up as a whole under
// the mouse. The colours are the game's, as the launcher has them (src/launcher/shared/gfx/Painter.h), the greys lighter
// for small text on black. The emote wheel and the messages over the game keep the mod's amber (shared/ui/widgets).
#include <cstdint>
#include <string>
#include <vector>

#include "shared/ui/renderer/Renderer.h"

namespace coop::ui::sa {

constexpr uint32_t kLit = 0xFFACCBF1;    // the open item, what the mouse is on, the titles
constexpr uint32_t kItem = 0xFF8295AA;   // the other items: the game's 4A5A6B, lighter
constexpr uint32_t kText = 0xFFE1E1E1;   // values, what is typed
constexpr uint32_t kName = 0xFFB6C4D4;   // the rows' names, notes
constexpr uint32_t kQuiet = 0xFF7F91A5;  // the column's caption, the version
constexpr uint32_t kOff = 0xFF556270;    // what cannot be used
constexpr uint32_t kGold = 0xFFE2C063;   // the mission titles' cream: the invite code
constexpr uint32_t kError = 0xFFE05252;  // the game's C83232, lifted for text on black
constexpr uint32_t kGood = 0xFF6FAE5E;   // the money's green, lifted too
constexpr uint32_t kLine = 0xFF26313C;   // separators, the line under a text box
constexpr uint32_t kField = 0xFF111820;  // a text box
constexpr uint32_t kSheet = 0xFF05070A;  // the window, at the opacity the player chose
constexpr uint32_t kGlow = 0x20ACCBF1;   // over the row under the mouse

// the shared text boxes and bars in these colours while it lives
struct Look {
    Look();
    ~Look();
};

// An item of the column at the left: active draws the cross beside it
bool Item(float x, float y, float w, float h, const std::string& label, bool active, bool enabled = true, bool lit = false);
// A small item with its text at (x, y): right puts its right end there. The room around it takes clicks too
bool Small(float x, float y, const std::string& label, bool active = false, bool right = false);

// The page at the right, filled from its top down
struct Page {
    float x, y, w, bottom;
    float start;  // y of its first row
    std::string hint;   // what the row under the mouse does: the window's bottom line
    bool lit = false;   // the last row drawn is under the mouse

    float RowHeight() const;
    void Gap(float units);  // of a 1080p screen
    void Title(const std::string& text);
    void Section(const std::string& text);
    void Note(const std::string& text, uint32_t colour = kName, FontId font = FONT_SMALL, bool centre = false);
    void Error(const std::string& text, bool centre = false);  // a long one in the small letters

    // A row's name and the light over it; true under the mouse. The caller draws the rest and moves y
    // height: 0 of one line
    bool Row(const std::string& name, bool enabled = true, float height = 0);
    void Hint(const std::string& text) { if (lit) hint = text; }  // of the last row drawn
    // small items in a line, in two when they do not fit; the one clicked, -1: none
    int Tabs(const std::vector<std::string>& names, int active);
    // an action of the page's last line at y, right: where it ends, moved to the end of the next one leftwards
    bool Act(float& right, const std::string& label, bool enabled = true);
    bool Fold(const std::string& name, const std::string& value, bool& open);  // a row that opens those under it
    // -1 or 1: a click on "<", or on ">" and the rest of the row
    int Choice(const std::string& name, const std::string& value, bool dim = false);
    bool Switch(const std::string& name, bool& value, const char* on, const char* off);
    void Fixed(const std::string& name, const std::string& value);  // nothing to choose
    bool Key(const std::string& name, const std::string& key, bool waiting);
    // true when the bar is let go
    bool Bar(const char* id, const std::string& name, const std::string& shown, float& value, float lo, float hi, bool dim = false);
    // true on Enter
    bool Field(const char* id, const std::string& name, std::wstring& value, size_t maxLen);
    bool Action(const std::string& name);  // a row that does something at once
    bool Main(const std::string& label, bool enabled);  // the page's one big action
};

// text no wider than max: as it is, in the small letters (font changes then), or cut with "..." at its end
std::string Fit(const std::string& text, float max, FontId& font);

void AddCross();  // the item's cross among the fonts' pictures, once

}  // namespace coop::ui::sa
