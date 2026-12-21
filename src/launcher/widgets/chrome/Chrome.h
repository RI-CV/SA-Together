#pragma once
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "shared/ui/Ui.h"

namespace coop::launcher::widgets {

// A screen of the game menu, as the site draws it: its picture in the top right corner and the gothic title.
void Screen(ui::Ui& ui, std::wstring_view title, gfx::Pic pic, std::wstring_view hint);
void Title(ui::Ui& ui, std::wstring_view title, std::wstring_view hint = {});  // without a picture
std::wstring ArtMode();  // whose pictures the menu shows, in words

// The loading bar with its two labels (the «Status» component): progress 0..1, or below 0 for an empty bar. A left label
// too long for the bar (an error) wraps upwards; returns the top of the label, where a link above it may go.
float Status(ui::Ui& ui, float x, float y, float w, std::wstring_view left, gfx::Colour leftColour, std::wstring_view right,
             float progress);

// How wide the value of a row at x with this label may be so that the row ends before the screen's picture (09.12: a
// save's title and a folder's name ran under it)
float ValueRoom(ui::Ui& ui, float x, std::wstring_view label);

// The text cut to maxW with "..." (the game's fonts have no ellipsis); front: cut from the start (a path keeps its end)
std::wstring Fit(ui::Ui& ui, const gfx::Style& s, std::wstring text, float maxW, bool front = false);
constexpr float kStatusHeight = 41;

// What is new in a version: a title and the items as a list. All of it stays above bottom: an item keeps two lines at
// most, the last ones are left out when there is no room.
void News(ui::Ui& ui, float x, float y, float w, float bottom, std::wstring_view title, const std::vector<std::wstring>& items);

// The rows of a list are one width: the longest label and value with a gap, never under the kit's 640.
float RowsWidth(ui::Ui& ui, std::initializer_list<std::pair<std::wstring_view, std::wstring_view>> rows);
float RowsWidth(ui::Ui& ui, const std::vector<std::pair<std::wstring, std::wstring>>& rows);

// A row of a file, cut where its value begins and without the signs the menu face has not; unseen: it only keeps its place
// on the keyboard's way
int FileRow(ui::Ui& ui, const std::wstring& name, std::wstring_view value, float x, float y, float w, gfx::Colour valueColour, bool seen);
// An item beside the one before: x goes on to the next one's place
bool Next(ui::Ui& ui, std::wstring_view label, float& x, float y, bool enabled = true);
// The parts of a page side by side under its title, the first items of the page: the arrows walk them and open each at
// once, the mouse by a click. The one to open, -1: none. focus: the page's, the focus of the last pass, -1 at first
int Tabs(ui::Ui& ui, const std::vector<std::wstring>& names, int active, int& focus);

// A titled note in the corner, as the game's help box; returns its height.
float Note(ui::Ui& ui, float x, float y, float w, std::wstring_view title, std::wstring_view text);
// The note right of a list of rows when the screen has room for it there (under the art), under the list otherwise.
void NoteBeside(ui::Ui& ui, float listX, float listW, float listBottom, std::wstring_view title, std::wstring_view text);

}  // namespace coop::launcher::widgets
