// The animations in the F9 window (AnimsMenu.h). The emotes, what they do and the preview's picture are the feature's (features/anims).
#include "widgets/anims-menu/AnimsMenu.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "common/lib/util/Util.h"
#include "features/anims/Emotes.h"
#include "widgets/anims-menu/EmoteWheel.h"
#include "shared/config/Config.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/input/Input.h"
#include "shared/ui/renderer/Renderer.h"

namespace coop::ui {

namespace {
using anims::Emote;

anims::Kind g_kind = anims::EMOTION;
int g_sel[anims::KINDS] = {};  // each tab's chosen row
int g_scroll = 0;
float g_view = 0.0f;      // the row at the list's top on screen: it glides to g_scroll, a notch of the wheel jumped rows
uint64_t g_viewMs = 0;
bool g_reveal = false;   // the chosen row brought into sight on the next frame (set from outside the window's keys)
uint16_t g_clickId = 0;  // a second click on a row soon after plays it
uint64_t g_clickMs = 0;
float g_dragX = -1.0f;  // the preview turned by dragging it
std::string g_note;
bool g_noteError = false;
uint64_t g_noteUntil = 0;

void Note(const std::string& text, bool error) { g_note = text, g_noteError = error, g_noteUntil = NowMs() + 6000; }

// a letter in capitals, Cyrillic too (CharUpperW takes one character in the pointer's low word)
wchar_t Upper(wchar_t c) { return (wchar_t)(uintptr_t)CharUpperW((LPWSTR)(uintptr_t)c); }

bool Hovered(float x, float y, float w, float h) {
    auto& st = In().State();
    return st.mouseX >= x && st.mouseX < x + w && st.mouseY >= y && st.mouseY < y + h;
}

std::vector<const Emote*> Items(anims::Kind k) {
    std::vector<const Emote*> v;
    for (const Emote& e : anims::List())
        if (e.kind == k) v.push_back(&e);
    return v;
}

// the text cut to the width with an ellipsis (a long name of a player's own file)
std::string Fit(FontId f, std::string text, float width) {
    auto& g = Gfx();
    if (g.TextWidth(f, text) <= width) return text;
    std::wstring w = Widen(text);
    while (!w.empty() && g.TextWidthW(f, w + L"…") > width) w.pop_back();
    return Narrow(w + L"…");
}

void PlayChosen(const Emote* e) {
    std::string why;
    if (!e) return;
    if (anims::Play(*e, why)) core::ShowConnectMenu(false);
    else Note(why, true);
}
}  // namespace

void ShowAnimsView(bool visible) {
    g_noteUntil = 0;
    g_dragX = -1.0f;
    if (!visible) anims::PreviewHide();
}

void RenderAnimsView(sa::Page& p) {
    auto& g = Gfx();
    auto& st = In().State();
    float s = g.Scale(), lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), cx = p.x, cw = p.w;

    // the keys: up and down the list, left and right between the tabs, Enter plays, Page Up and Down, Home and End, and a
    // letter typed (in the keyboard's language) goes to the next pack whose title starts with it
    bool play = false, moved = false, home = false, end = false;
    int pages = 0;
    wchar_t letter = 0;
    int slot = -1;  // 1-8: the chosen one into that place of the emote wheel
    for (int vk : st.keyDowns) {
        if (vk == VK_UP || vk == VK_DOWN) g_sel[g_kind] += vk == VK_UP ? -1 : 1, moved = true;
        if (vk == VK_LEFT || vk == VK_RIGHT)
            g_kind = (anims::Kind)((g_kind + (vk == VK_LEFT ? anims::KINDS - 1 : 1)) % anims::KINDS), g_scroll = 0, g_view = 0.0f;
        if (vk == VK_RETURN) play = true;
        if (vk == VK_PRIOR || vk == VK_NEXT) pages += vk == VK_PRIOR ? -1 : 1;
        if (vk == VK_HOME) home = true;
        if (vk == VK_END) end = true;
    }
    for (wchar_t c : st.chars)
        if (IsCharAlphaW(c)) letter = Upper(c);
        else if (c >= L'1' && c <= L'8') slot = c - L'1';

    std::vector<std::string> names;
    for (int k = 0; k < anims::KINDS; ++k) names.push_back(anims::KindName((anims::Kind)k));
    if (int k = p.Tabs(names, (int)g_kind); k >= 0) g_kind = (anims::Kind)k, g_scroll = 0, g_view = 0.0f;
    p.Gap(6);

    float rowH = lh + 12 * s, cy = p.y, top = cy;
    float footY = p.bottom - p.RowHeight();  // the button
    float bodyH = footY - sh - 22 * s - cy;
    float pv = std::min(bodyH, cw * 0.45f);  // the preview's square
    float listW = cw - pv - 28 * s;

    // the list; in the packs' tab each pack's rows go under its title. A row is an item's index, or -1 - i for the
    // title over item i
    auto items = Items(g_kind);
    std::vector<int> rows;
    for (int i = 0; i < (int)items.size(); ++i) {
        if (!items[i]->pack.empty() && (i == 0 || items[i]->pack != items[i - 1]->pack)) rows.push_back(-1 - i);
        rows.push_back(i);
    }
    int n = (int)items.size(), nr = (int)rows.size(), shown = std::max(1, (int)(bodyH / rowH));
    int& sel = g_sel[g_kind];
    if (pages) sel += pages * std::max(1, shown - 1), moved = true;
    if (home) sel = 0, moved = true;
    if (end) sel = n - 1, moved = true;
    sel = n ? std::clamp(sel, 0, n - 1) : 0;
    for (int k = 1; letter && k <= n; ++k) {  // the next block of that letter, round to the top
        int i = (sel + k) % n;
        const std::string& p = items[i]->pack;
        if (!p.empty() && (i == 0 || items[i - 1]->pack != p) && Upper(Widen(p)[0]) == letter) {
            sel = i, moved = true;
            break;
        }
    }
    int selRow = (int)(std::find(rows.begin(), rows.end(), sel) - rows.begin());
    float listH = (float)shown * rowH - 3 * s;
    if (st.wheel && Hovered(cx, cy, listW, listH)) g_scroll -= st.wheel * 3;
    if (moved || std::exchange(g_reveal, false)) {  // the chosen row in sight, with its pack's title when it is the first
        int top = selRow > 0 && rows[selRow - 1] < 0 ? selRow - 1 : selRow, low = selRow - shown + 1;
        g_scroll = std::clamp(g_scroll, low, std::max(low, top));
    }
    g_scroll = std::clamp(g_scroll, 0, std::max(0, nr - shown));
    uint64_t nowMs = NowMs();
    g_view += ((float)g_scroll - g_view) * (1.0f - std::exp(-(float)std::min<uint64_t>(nowMs - g_viewMs, 100) / 60.0f));
    g_viewMs = nowMs;
    if (std::fabs((float)g_scroll - g_view) < 0.01f) g_view = (float)g_scroll;
    const Emote* chosen = n ? items[sel] : nullptr;
    g.Clip(cx, cy, listW, listH);
    for (int r = (int)g_view; r < std::min(nr, (int)g_view + shown + 1); ++r) {
        float ry = cy + ((float)r - g_view) * rowH;
        if (rows[r] < 0) {
            g.Text(FONT_SMALL, cx + 10 * s, ry + (rowH - sh) * 0.5f, Fit(FONT_SMALL, items[-1 - rows[r]]->pack, listW - 20 * s),
                   sa::kItem, TEXT_SHADOW);
            continue;
        }
        int i = rows[r];
        bool hover = Hovered(cx, ry, listW, rowH) && Hovered(cx, cy, listW, listH);
        if (i == sel || hover) g.Rect(cx, ry, listW, rowH - 3 * s, sa::kGlow);
        g.Text(FONT_SMALL, cx + 58 * s, ry + (rowH - sh) * 0.5f, std::to_string(items[i]->id), sa::kItem, TEXT_RIGHT);
        g.Text(FONT_NORMAL, cx + 74 * s, ry + (rowH - lh) * 0.5f, Fit(FONT_NORMAL, items[i]->name, listW - 90 * s),
               i == sel ? sa::kLit : sa::kText, TEXT_SHADOW);
        if (hover && st.lmbPressed) {
            if (i == sel && g_clickId == items[i]->id && NowMs() - g_clickMs < 450) play = true;
            sel = i, chosen = items[i], g_clickId = items[i]->id, g_clickMs = NowMs();
        }
    }
    g.ClipEnd();
    if (nr > shown) {  // where the list is scrolled to
        float bh = listH * (float)shown / (float)nr, by = cy + listH * g_view / (float)nr;
        g.Rect(cx + listW - 4 * s, by, 3 * s, bh, sa::kItem);
    }
    if (!n && g_kind == anims::PACKS)
        for (auto& line : g.Wrap(FONT_SMALL,
                                 Widen(Format(TR("В папке %s нет паков анимаций.", "There are no animation packs in the %s folder."),
                                              anims::PacksFolder().c_str())),
                                 listW))
            g.TextW(FONT_SMALL, cx, cy, line, sa::kName, TEXT_SHADOW), cy += sh;
    if (!n && g_kind == anims::CUSTOM)
        for (auto& line : g.Wrap(FONT_SMALL,
                                 Widen(Format(TR("Свои анимации берутся из файлов .ifp в папке %s. Игра читает их при запуске.",
                                                 "Own animations come from .ifp files in the %s folder. The game reads them when it starts."),
                                              anims::CustomFolder().c_str())),
                                 listW))
            g.TextW(FONT_SMALL, cx, cy, line, sa::kName, TEXT_SHADOW), cy += sh;

    // the preview: a copy of CJ playing the chosen one, turned by dragging it
    float px = cx + listW + 28 * s, py = top;
    g.Rect(px, py, pv, pv, sa::kField);
    if (void* tex = anims::PreviewTexture()) g.Image(tex, px, py, pv, pv);
    if (st.lmb && (g_dragX >= 0.0f || (st.lmbPressed && Hovered(px, py, pv, pv)))) {
        if (g_dragX >= 0.0f) anims::PreviewTurn((st.mouseX - g_dragX) * 0.01f);
        g_dragX = st.mouseX;
    } else {
        g_dragX = -1.0f;
    }
    anims::PreviewShow(chosen, pv);
    if (slot >= 0 && chosen) {
        if (chosen->kind == anims::CUSTOM) {  // their numbers go by the files there are: another one's after a change
            Note(TR("Свои анимации в колесо не ставятся.", "Own animations cannot go on the wheel."), true);
        } else {
            SetWheelSlot(slot, chosen->id);
            Note(Format(TR("Колесо эмоций, место %d: %s", "Emote wheel, place %d: %s"), slot + 1, chosen->name.c_str()), false);
        }
    }

    // under it: what plays it from the chat, or what the last try said
    float ny = footY - sh - 12 * s;
    if (NowMs() < g_noteUntil) g.Text(FONT_SMALL, cx, ny, Fit(FONT_SMALL, g_note, cw), g_noteError ? sa::kError : sa::kLit, TEXT_SHADOW);
    else if (chosen) g.Text(FONT_SMALL, cx, ny, Format(TR("В чате: /anims %u · 1-8: поставить в колесо эмоций", "In the chat: /anims %u · 1-8: put it on the emote wheel"),
                                   chosen->id), sa::kName, TEXT_SHADOW);
    p.y = footY;
    float right = cx + cw;
    if (p.Act(right, TR("Включить", "Play"), chosen != nullptr)) play = true;
    if (play) PlayChosen(chosen);
}

}  // namespace coop::ui
