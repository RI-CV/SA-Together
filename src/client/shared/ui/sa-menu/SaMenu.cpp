#include "shared/ui/sa-menu/SaMenu.h"

#include <algorithm>

#include "shared/ui/input/Input.h"
#include "shared/ui/widgets/Widgets.h"

namespace coop::ui::sa {

namespace {
constexpr wchar_t kCrossIcon = 0xE002;  // after Renderer.h's two
constexpr const char* kCrossIconUtf8 = "\xEE\x80\x82";

bool Inside(float x, float y, float w, float h) {
    auto& st = In().State();
    if (st.lmb && !st.lmbPressed) return false;  // a bar is being dragged over it
    return st.mouseX >= x && st.mouseX < x + w && st.mouseY >= y && st.mouseY < y + h;
}
bool Pressed() { return In().State().lmbPressed; }
float Middle(FontId f, float y, float h) { return y + (h - Gfx().LineHeight(f)) * 0.5f; }
}  // namespace

std::string Fit(const std::string& text, float max, FontId& font) {
    auto& g = Gfx();
    if (g.TextWidth(font, text) <= max) return text;
    font = FONT_SMALL;
    std::wstring cut = Widen(text);
    if (g.TextWidthW(font, cut) <= max) return text;
    while (!cut.empty() && g.TextWidthW(font, cut + L"...") > max) cut.pop_back();
    return Narrow(cut + L"...");
}

void AddCross() {
    if (Gfx().HasIcon(kCrossIcon)) return;
    Gfx().SetIcon(kCrossIcon,
                  "<svg viewBox=\"0 0 48 48\"><path d=\"M24 0L29 5L26.5 9L26.5 12L33 12L37 9L42 14.5L37 20L33 17L27 17L24.6 48"
                  "L23.4 48L21 17L15 17L11 20L6 14.5L11 9L15 12L21.5 12L21.5 9L19 5Z\"/></svg>");
}

Look::Look() { w::SetLook({kLit, kItem, kItem, kLine, kField, 0xFF1C2630, false}); }
Look::~Look() { w::SetLook({}); }

bool Item(float x, float y, float w, float h, const std::string& label, bool active, bool enabled, bool lit) {
    auto& g = Gfx();
    bool hover = enabled && Inside(x - 40 * g.Scale(), y, w + 40 * g.Scale(), h);
    uint32_t colour = !enabled ? kOff : active || lit || hover ? kLit : kItem;
    if (active && g.HasIcon(kCrossIcon))
        g.Text(FONT_BIG, x - 24 * g.Scale(), Middle(FONT_BIG, y, h) + 2 * g.Scale(), kCrossIconUtf8, kLit, TEXT_CENTER | TEXT_SHADOW);
    g.Text(FONT_MENU, x, Middle(FONT_MENU, y, h), label, colour, TEXT_SHADOW);
    return hover && Pressed();
}

bool Small(float x, float y, const std::string& label, bool active, bool right) {
    auto& g = Gfx();
    float s = g.Scale(), tw = g.TextWidth(FONT_MENU_SMALL, label);
    if (right) x -= tw;
    bool hover = Inside(x - 8 * s, y - 8 * s, tw + 16 * s, g.LineHeight(FONT_MENU_SMALL) + 16 * s);
    g.Text(FONT_MENU_SMALL, x, y, label, active || hover ? kLit : kItem, TEXT_SHADOW);
    return hover && Pressed();
}

float Page::RowHeight() const { return Gfx().LineHeight(FONT_NORMAL) + 10 * Gfx().Scale(); }
void Page::Gap(float units) { y += units * Gfx().Scale(); }

void Page::Title(const std::string& text) {
    Gfx().Text(FONT_BIG, x, y, text, kLit, TEXT_SHADOW);
    y += Gfx().LineHeight(FONT_BIG) + 4 * Gfx().Scale();
}

void Page::Section(const std::string& text) {
    auto& g = Gfx();
    float s = g.Scale(), ch = g.LineHeight(FONT_MENU_SMALL), tw = g.TextWidth(FONT_MENU_SMALL, text) + 14 * s;
    if (y > start + 1.0f) Gap(16);
    else Gap(8);
    g.Text(FONT_MENU_SMALL, x, y, text, kItem, TEXT_SHADOW);
    g.Rect(x + tw, y + ch * 0.5f, w - tw, std::max(1.0f, s), kLine);
    y += ch + 6 * s;
}

void Page::Note(const std::string& text, uint32_t colour, FontId font, bool centre) {
    auto& g = Gfx();
    for (const std::wstring& line : g.Wrap(font, Widen(text), w)) {
        g.TextW(font, centre ? x + w * 0.5f : x, y, line, colour, TEXT_SHADOW | (centre ? TEXT_CENTER : 0));
        y += g.LineHeight(font);
    }
}

void Page::Error(const std::string& text, bool centre) {
    Note(text, kError, Gfx().Wrap(FONT_NORMAL, Widen(text), w).size() <= 2 ? FONT_NORMAL : FONT_SMALL, centre);
}

bool Page::Row(const std::string& name, bool enabled, float height) {
    auto& g = Gfx();
    float pad = 12 * g.Scale(), h = height > 0 ? height : RowHeight();
    bool hover = lit = enabled && Inside(x - pad, y, w + 2 * pad, h);
    if (hover) g.Rect(x - pad, y, w + 2 * pad, h, kGlow);
    g.Text(FONT_NORMAL, x, Middle(FONT_NORMAL, y, h), name, !enabled ? kOff : hover ? kLit : kName, TEXT_SHADOW);
    return hover;
}

int Page::Tabs(const std::vector<std::string>& names, int active) {
    auto& g = Gfx();
    float s = g.Scale(), line = g.LineHeight(FONT_MENU_SMALL) + 14 * s, sum = 0.0f, tx = x;
    for (const std::string& n : names) sum += g.TextWidth(FONT_MENU_SMALL, n);
    float gap = names.size() < 2 ? 0.0f : std::min((w - sum) / (float)(names.size() - 1), 34 * s);
    if (gap < 14 * s) gap = 26 * s;  // in two lines then
    int clicked = -1;
    for (int i = 0; i < (int)names.size(); ++i) {
        float tw = g.TextWidth(FONT_MENU_SMALL, names[i]);
        if (tx > x && tx + tw > x + w + 1.0f) tx = x, y += line;
        if (Small(tx, y, names[i], i == active) && i != active) clicked = i;
        if (i == active) g.Rect(tx, y + line - 11 * s, tw, std::max(1.0f, 2 * s), kLit);
        tx += tw + gap;
    }
    y += line + 6 * s;
    return clicked;
}

bool Page::Act(float& right, const std::string& label, bool enabled) {
    auto& g = Gfx();
    float tw = g.TextWidth(FONT_MENU, label);
    bool clicked = Item(right - tw, y, tw, RowHeight(), label, false, enabled);
    right -= tw + 56 * g.Scale();
    return clicked;
}

bool Page::Fold(const std::string& name, const std::string& value, bool& open) {
    auto& g = Gfx();
    float h = RowHeight();
    bool hover = Row(name);
    g.Text(FONT_NORMAL, x + w - 58 * g.Scale(), Middle(FONT_NORMAL, y, h), value, kItem, TEXT_RIGHT | TEXT_SHADOW);
    g.Text(FONT_MENU, x + w, Middle(FONT_MENU, y, h), open ? "-" : "+", hover ? kLit : kItem, TEXT_RIGHT);
    y += h;
    if (!hover || !Pressed()) return false;
    open = !open;
    return true;
}

int Page::Choice(const std::string& name, const std::string& value, bool dim) {
    auto& g = Gfx();
    auto& st = In().State();
    float s = g.Scale(), h = RowHeight(), aw = 24 * s, right = x + w, end = right - 2 * aw - 10 * s;
    bool hover = Row(name);
    bool back = hover && st.mouseX >= right - 2 * aw && st.mouseX < right - aw;
    const char* arrows[] = {"<", ">"};
    for (int i = 0; i < 2; ++i)
        g.Text(FONT_MENU_SMALL, right - (i ? 0.5f : 1.5f) * aw, Middle(FONT_MENU_SMALL, y, h), arrows[i],
               !hover ? kOff : back == !i ? kLit : kItem, TEXT_CENTER);
    FontId font = FONT_NORMAL;
    std::string shown = Fit(value, end - x - g.TextWidth(FONT_NORMAL, name) - 20 * s, font);
    g.Text(font, end, Middle(font, y, h), shown, hover ? kLit : dim ? kItem : kText, TEXT_RIGHT | TEXT_SHADOW);
    y += h;
    return hover && Pressed() ? (back ? -1 : 1) : 0;
}

bool Page::Switch(const std::string& name, bool& value, const char* on, const char* off) {
    if (!Choice(name, value ? on : off, !value)) return false;
    value = !value;
    return true;
}

void Page::Fixed(const std::string& name, const std::string& value) {
    auto& g = Gfx();
    Row(name, false);
    g.Text(FONT_NORMAL, x + w - 58 * g.Scale(), Middle(FONT_NORMAL, y, RowHeight()), value, kText, TEXT_RIGHT | TEXT_SHADOW);  // under Choice's values
    y += RowHeight();
}

bool Page::Key(const std::string& name, const std::string& key, bool waiting) {
    auto& g = Gfx();
    float h = RowHeight();
    bool hover = Row(name);
    if (waiting && !hover) g.Rect(x - 12 * g.Scale(), y, w + 24 * g.Scale(), h, kGlow);
    g.Text(FONT_NORMAL, x + w, Middle(FONT_NORMAL, y, h), key, waiting ? kGold : hover ? kLit : kText, TEXT_RIGHT | TEXT_SHADOW);
    y += h;
    return hover && Pressed();
}

bool Page::Bar(const char* id, const std::string& name, const std::string& shown, float& value, float lo, float hi, bool dim) {
    auto& g = Gfx();
    float s = g.Scale(), h = RowHeight(), from = x + w * 0.5f, end = x + w - 72 * s;
    bool hover = Row(name);
    bool done = w::Slider(id, from, y + (h - 20 * s) * 0.5f, end - from, 20 * s, value, lo, hi);
    g.Text(FONT_NORMAL, x + w, Middle(FONT_NORMAL, y, h), shown, hover ? kLit : dim ? kItem : kText, TEXT_RIGHT | TEXT_SHADOW);
    y += h;
    return done;
}

bool Page::Field(const char* id, const std::string& name, std::wstring& value, size_t maxLen) {
    float s = Gfx().Scale(), h = RowHeight(), from = x + w * 0.42f;
    if (Row(name) && Pressed()) w::SetFocus(id);
    bool enter = w::TextBox(id, from, y + 2 * s, x + w - from, h - 4 * s, value, maxLen);
    y += h;
    return enter;
}

bool Page::Action(const std::string& name) {
    auto& g = Gfx();
    float h = RowHeight();
    bool hover = Row(name);
    g.Text(FONT_MENU_SMALL, x + w, Middle(FONT_MENU_SMALL, y, h), ">", hover ? kLit : kItem, TEXT_RIGHT);
    y += h;
    return hover && Pressed();
}

bool Page::Main(const std::string& label, bool enabled) {
    auto& g = Gfx();
    float h = g.LineHeight(FONT_BIG) + 14 * g.Scale();
    bool hover = enabled && Inside(x, y, w, h);
    g.Rect(x, y, w, h, hover ? kLit : enabled ? 0xFF18222D : 0xFF0C1116);
    g.Text(FONT_BIG, x + w * 0.5f, Middle(FONT_BIG, y, h), label, !enabled ? kOff : hover ? 0xFF05070A : kLit,
           TEXT_CENTER | (hover ? 0 : TEXT_SHADOW));
    y += h;
    return hover && Pressed();
}

}  // namespace coop::ui::sa
