// The emote wheel (EmoteWheel.h). The emotes and what they do are the feature's (features/anims), as in the U window.
#include "widgets/anims-menu/EmoteWheel.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "common/lib/ini/Ini.h"
#include "common/lib/util/Util.h"
#include "features/anims/Emotes.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"
#include "shared/ui/input/Input.h"
#include "shared/ui/renderer/Renderer.h"
#include "shared/ui/widgets/Widgets.h"

namespace coop::ui {

namespace {
constexpr int kSlots = 8;
constexpr float kPi = 3.14159265f;
bool g_visible = false;
bool g_captured = false;
bool g_armed = false;  // the mouse button was up since it opened: one held from shooting is no click

const anims::Emote* SlotEmote(int slot) {
    int id = Cfg().wheel[(size_t)slot];
    return id > 0 && id <= 0xFFFF ? anims::Find((uint16_t)id) : nullptr;
}
}  // namespace

void SetWheelSlot(int slot, uint16_t emote) {
    if (slot < 0 || slot >= kSlots) return;
    Cfg().wheel[(size_t)slot] = emote;
    Ini ini;
    ini.Load(Cfg().iniPath);
    ini.SetInt("wheel", "slot" + std::to_string(slot + 1), emote);
    ini.Save(Cfg().iniPath);
}

void SetEmoteWheelVisible(bool visible) {
    if (visible == g_visible) return;
    g_visible = visible;
    g_armed = false;
    if (visible) {
        if (TheChat().IsOpen()) TheChat().Close();
        return;  // the keys and the mouse from its first frame on
    }
    if (!std::exchange(g_captured, false) || core::ConnectMenuVisible()) return;  // F9 opened over it keeps them
    In().SetKeyboardCapture(false);
    In().SetMouseCapture(false);
}

bool IsEmoteWheelVisible() { return g_visible; }

void ToggleEmoteWheel() {
    if (g_visible) return SetEmoteWheelVisible(false);
    if (!core::IsPlayerReady() || game::MenuActive() || core::ConnectMenuVisible() || Gfx().Failed()) return;
    if (std::string why = anims::WhyNot(); !why.empty()) return TheChat().AddError(why);
    SetEmoteWheelVisible(true);
}

void RenderEmoteWheel() {
    if (!g_visible) return;
    if (!core::IsPlayerReady() || game::MenuActive() || core::ConnectMenuVisible() || game::Ref<uint8_t>(0xB5F851))  // a cutscene
        return SetEmoteWheelVisible(false);
    bool first = !g_captured;
    if (first) {
        In().SetKeyboardCapture(true);
        In().SetMouseCapture(true);
        g_captured = true;
    }
    auto& g = Gfx();
    auto& st = In().State();
    float s = g.Scale();
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), mh = g.LineHeight(FONT_MENU);
    float mx = g.Width() * 0.5f, my = g.Height() * 0.5f, rx = 310 * s, ry = 220 * s;
    float bw = 236 * s, bh = lh + 22 * s;

    int play = -1;
    if (!first)
        for (int vk : st.keyDowns) {
            if (vk >= '1' && vk <= '8') play = vk - '1';
            if (vk >= VK_NUMPAD1 && vk <= VK_NUMPAD8) play = vk - VK_NUMPAD1;
        }
    // the one the mouse points at from the middle, the first at the top and the rest clockwise
    float dx = (st.mouseX - mx) / rx, dy = (st.mouseY - my) / ry;
    int lit = -1;
    if (dx * dx + dy * dy > 0.04f) lit = ((int)std::lround(std::atan2(dx, -dy) / (kPi / 4)) + kSlots) % kSlots;
    if (g_armed && st.lmbPressed && lit >= 0) play = lit;
    if (!st.lmb) g_armed = true;

    for (int i = 0; i < kSlots; ++i) {
        float a = (float)i * kPi / 4;
        float x = mx + std::sin(a) * rx - bw * 0.5f, y = my - std::cos(a) * ry - bh * 0.5f;
        const anims::Emote* e = SlotEmote(i);
        g.Rect(x, y, bw, bh, w::Background(i == lit ? w::kSaRowLit : 0xF0000000));
        g.RectOutline(x, y, bw, bh, i == lit ? w::kSaBlue : w::kSaLine, std::max(1.0f, (i == lit ? 2 : 1) * s));
        g.Text(FONT_SMALL, x + 12 * s, y + (bh - sh) * 0.5f, std::to_string(i + 1), w::kSaMuted, TEXT_SHADOW);
        std::wstring name = Widen(e ? e->name : std::string(TR("пусто", "empty")));
        if (float room = bw - 46 * s; g.TextWidthW(FONT_NORMAL, name) > room) {
            while (!name.empty() && g.TextWidthW(FONT_NORMAL, name + L"\u2026") > room) name.pop_back();
            name += L"\u2026";
        }
        g.TextW(FONT_NORMAL, x + 34 * s, y + (bh - lh) * 0.5f, name, !e ? w::kSaSlate : i == lit ? w::kSaBlue : 0xFFE6E9EF, TEXT_SHADOW);
    }
    g.Text(FONT_MENU, mx, my - mh, TR("Эмоции", "Emotes"), w::kSaBlue, TEXT_CENTER | TEXT_OUTLINE);
    g.Text(FONT_SMALL, mx, my + 4 * s, TR("Щелчок или 1-8", "Click or 1-8"), 0xFFE6E9EF, TEXT_CENTER | TEXT_OUTLINE);
    g.Text(FONT_SMALL, mx, my + ry + bh * 0.5f + 16 * s, TR("Поменять эмоции: F9, «Анимации», цифра 1-8 на выбранной анимации",
                                                           "To change them: F9, Animations, 1-8 on the chosen animation"),
           0xFFE6E9EF, TEXT_CENTER | TEXT_OUTLINE);
    w::DrawCursor();
    if (play < 0) return;
    const anims::Emote* e = SlotEmote(play);
    if (!e) return;
    SetEmoteWheelVisible(false);
    std::string why;
    if (!anims::Play(*e, why)) TheChat().AddError(why);
}

}  // namespace coop::ui
