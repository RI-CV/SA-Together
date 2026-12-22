#include "widgets/chrome/Chrome.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "entities/art/Art.h"
#include "shared/lib/i18n/Lang.h"

namespace coop::launcher::widgets {

using namespace gfx;

void Screen(ui::Ui& ui, std::wstring_view title, Pic pic, std::wstring_view hint) {
    const Pic shown = art::Backdrop(pic);
    const float w = 384, h = art::IsOwn(shown) ? w : w / ui.g.Aspect(shown);
    ui.g.Picture(shown, ui.W - w, 0, w, h);
    Title(ui, title, hint);
}

void Title(ui::Ui& ui, std::wstring_view title, std::wstring_view hint) {
    ui.g.Text(style::kTitle, 60, 42, title, colour::kSelected, Edge::Thin);
    ui.hint.assign(hint);
}

std::wstring ArtMode() {
    return art::Current() == art::Mode::Game  ? TR(L"Из игры", L"The game's art")
           : art::Current() == art::Mode::Own ? TR(L"Мои", L"Mine")
                                              : TR(L"Вместе", L"Mixed");
}

float Status(ui::Ui& ui, float x, float y, float w, std::wstring_view left, Colour leftColour, std::wstring_view right,
             float progress) {
    auto& g = ui.g;
    // the label keeps clear of the right one and wraps upwards: the bar stays on the line of «Начать игру»
    float avail = w - (right.empty() ? 0 : g.Width(style::kLabel, right) + 16);
    float top = y - (g.Wrapped(style::kLabel, x, y, avail, left, leftColour, false) - g.LineHeight(style::kLabel));
    g.Wrapped(style::kLabel, x, top, avail, left, leftColour);
    g.Text(style::kLabel, x + w, y, right, colour::kNormal, Edge::None, Align::Right);
    float by = y + kStatusHeight - 15;
    g.Fill(x, by, w, 15, colour::kBlack);  // the game's bar: a black frame of 2u, the empty part grey
    g.Fill(x + 3, by + 3, w - 6, 9, colour::kBar);
    if (progress > 0) g.Fill(x + 3, by + 3, (w - 6) * (progress > 1 ? 1 : progress), 9, colour::kGray);
    return top;
}

std::wstring Fit(ui::Ui& ui, const Style& s, std::wstring text, float maxW, bool front) {
    return ui.g.Fit(s, std::move(text), maxW, front);
}

namespace {
// The items as one list no higher than room
std::wstring Listed(gfx::Painter& g, const std::vector<std::wstring>& items, float w, float room) {
    const float line = g.LineHeight(style::kBody);
    std::wstring list;
    for (size_t i = 0; i < items.size() && i < 6; ++i) {
        std::wstring item = L"• " + items[i];
        for (std::wstring text = item; g.Wrapped(style::kBody, 0, 0, w, item, 0, false) > line * 2.5f;) {
            size_t space = text.rfind(L' ');
            if (space == std::wstring::npos || space < 3) break;
            text.resize(space);
            item = text + L"...";
        }
        room -= g.Wrapped(style::kBody, 0, 0, w, item, 0, false);
        if (room < 0) break;
        list += (i ? L"\n" : L"") + item;
    }
    return list;
}
}  // namespace

void News(ui::Ui& ui, float x, float y, float w, float bottom, std::wstring_view title, const std::vector<std::wstring>& items) {
    auto& g = ui.g;
    g.Text(style::kCard, x, y, title, colour::kGray);
    y += g.LineHeight(style::kCard) + 9.5f;
    // measured once, not at every frame of the characters' change
    static std::vector<std::wstring> of;
    static std::wstring list;
    static float room = -1;
    if (float now = bottom - y; now != room || items != of)
        list = Listed(g, items, w - 5, now), of = items, room = now;
    // the list stands a little right of its title, as in the design of the main screen (10.12)
    g.Wrapped(style::kBody, x + 5, y, w - 5, list, colour::kGray);
}

float Note(ui::Ui& ui, float x, float y, float w, std::wstring_view title, std::wstring_view text) {
    auto& g = ui.g;
    g.Text(style::kLabel, x, y, title, colour::kSelected);
    float h = g.LineHeight(style::kLabel) + 6;
    h += g.Wrapped(style::kBody, x, y + h, w, text, colour::kGray);
    return h;
}

namespace {
constexpr float kRowGap = 48;  // between a row's label and its value at their longest
float RowWidth(ui::Ui& ui, std::wstring_view label, std::wstring_view value) {
    return ui.g.Width(style::kItem, label) + ui.g.Width(style::kItem, value) + 120 + kRowGap;
}
}  // namespace

namespace {
// a list at x=30 ends its values before the screen's picture (384 wide in the top right corner): Ui::Row cuts a value
// that does not fit then
float Capped(ui::Ui& ui, float w) { return std::ceil(std::min(w, ui.W - 384 - 16 - 30 + 60)); }
}  // namespace

float RowsWidth(ui::Ui& ui, std::initializer_list<std::pair<std::wstring_view, std::wstring_view>> rows) {
    float w = 640;
    for (auto& [label, value] : rows) w = std::max(w, RowWidth(ui, label, value));
    return Capped(ui, w);
}

float RowsWidth(ui::Ui& ui, const std::vector<std::pair<std::wstring, std::wstring>>& rows) {
    float w = 640;
    for (auto& [label, value] : rows) w = std::max(w, RowWidth(ui, label, value));
    return Capped(ui, w);
}

int FileRow(ui::Ui& ui, const std::wstring& name, std::wstring_view value, float x, float y, float w, Colour valueColour, bool seen) {
    if (!seen) return ui.Area({x, y, w, ui.ItemHeight()}) ? 2 : 0;
    std::wstring shown = name;
    for (wchar_t& c : shown) c = c == L'[' || c == L'{' ? L'(' : c == L']' || c == L'}' ? L')' : wcschr(L"#*@^`|~", c) ? L'-' : c;
    return ui.Row(ui.g.Fit(style::kItem, shown, w - 120 - kRowGap - ui.g.Width(style::kItem, value)), value, x, y, w, valueColour);
}

bool Next(ui::Ui& ui, std::wstring_view label, float& x, float y, bool enabled) {
    float at = x;
    x += ui.ItemWidth(label) + 8;
    return ui.Item(label, at, y, enabled);
}

int Tabs(ui::Ui& ui, const std::vector<std::wstring>& names, int active, int& focus) {
    auto& g = ui.g;
    float x = 30;
    const float y = 126;
    int open = -1;
    for (int i = 0; i < (int)names.size(); ++i) {
        float at = x + 60;
        if (Next(ui, names[i], x, y)) open = i;
        if (i != active) continue;
        if (ui.Focus() != i) g.Text(style::kItem, at, y + 9, names[i], colour::kGray, Edge::Bold);
        g.Fill(at, y + 40, g.Width(style::kItem, names[i]), 3, colour::kSelected);
    }
    if (ui.Muted()) return -1;  // a box over the page: its focus is not the player's choice of a tab
    if (int now = ui.Focus(); now != focus) {
        if (now < (int)names.size() && focus >= 0 && !ui.In().moved) open = now;
        focus = now;
    }
    return open == active ? -1 : open;
}

void NoteBeside(ui::Ui& ui, float listX, float listW, float listBottom, std::wstring_view title, std::wstring_view text) {
    // beside the list under the picture; under it only when there is no room, as it may run into the items below
    float x = listX + listW + 40, room = ui.W - 40 - x;
    if (room >= 240) Note(ui, x, 420, std::min(470.0f, room), title, text);
    else Note(ui, 90, listBottom + 24, 640, title, text);
}

float ValueRoom(ui::Ui& ui, float x, std::wstring_view label) {
    // the screen's picture is 384 wide in the top right corner; the value ends where the row's label, value and gaps
    // (RowWidth: 60 before the label, kRowGap and 60 after the value) put it
    return ui.W - 384 - 16 - x - ui.g.Width(style::kItem, label) - 60 - kRowGap;
}

}  // namespace coop::launcher::widgets
