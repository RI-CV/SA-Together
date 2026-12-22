// The group's panel (Party.h). The tags over the heads show the same only while the player is in sight: far off, behind a
// house or in an interior nobody knew how the others were doing.
#include "widgets/party/Party.h"

#include <algorithm>
#include <string>

#include "common/lib/util/Util.h"
#include "entities/player/Players.h"
#include "features/voice/Voice.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/renderer/Renderer.h"
#include "shared/ui/widgets/Widgets.h"

namespace coop::ui {

namespace {
// what stands at the right of the name
std::string Where(const RemotePlayer* rp, bool silent, game::CPlayerPed* me) {
    if (!rp || !rp->hasState) return TR("загрузка", "loading");
    if (silent) return TR("нет связи", "no signal");
    if (rp->state.health == 0) return TR("погиб", "wasted");
    if (rp->state.area != me->AreaCode()) return rp->state.area ? TR("в здании", "indoors") : TR("на улице", "outdoors");
    float d = (rp->state.pos - me->GetPosition()).Length();
    return d < 1000.0f ? Format(TR("%d м", "%d m"), (int)d) : Format(TR("%.1f км", "%.1f km"), d / 1000.0f);
}
}  // namespace

void RenderParty() {
    auto& net = Net();
    // not in a scene with the bars up, as the game shows no HUD there
    if (!Cfg().partyHud || !net.Online() || net.Peers().empty() || !core::IsPlayerReady() || game::MenuActive() ||
        core::ConnectMenuVisible() || game::cam::WideScreenOn())
        return;
    auto& g = Gfx();
    // more than three partners (up to seven, 2.1.0): thinner rows, the armour inside the health's bar, so that the list
    // still starts under the chat's lines
    bool compact = net.Peers().size() > 3;
    float s = g.Scale(), lh = g.LineHeight(FONT_SMALL), pad = (compact ? 4 : 8) * s, bar = (compact ? 4 : 6) * s, gap = (compact ? 3 : 6) * s;
    float W = 250 * s, rowH = compact ? pad + lh + 2 * s + bar + pad : pad + lh + 3 * s + bar + 2 * s + bar * 0.6f + pad;
    float x = 24 * s, y = g.Height() * 0.61f - net.Peers().size() * (rowH + gap);  // under the chat, over our own microphone's mark
    game::CPlayerPed* me = game::FindPlayerPed(0);
    for (auto& [id, p] : net.Peers()) {
        const RemotePlayer* rp = Players::Instance().Get(id);
        bool known = rp && rp->hasState, silent = known && NowMs() - rp->stateRecvMs > 4000;
        float alpha = known && !silent ? 1.0f : 0.5f;
        g.Rect(x, y, W, rowH, 0x70000000);
        g.Rect(x, y, 3 * s, rowH, WithAlpha(NameColour(id), alpha));
        float cx = x + 3 * s + pad, cw = W - 3 * s - 2 * pad, cy = y + pad * 0.7f;
        std::string where = Where(rp, silent, me);
        float room = cw - g.TextWidth(FONT_SMALL, where) - 8 * s;
        std::wstring name = Utf8ToWide(p.name);
        std::string mark = VoiceIsSpeaking(id) ? TalkingMark() : std::string();
        if (!mark.empty()) room -= g.TextWidth(FONT_SMALL, mark);
        if (g.TextWidthW(FONT_SMALL, name) > room) {  // a long nickname: its beginning
            while (name.size() > 1 && g.TextWidthW(FONT_SMALL, name + L"...") > room) name.pop_back();
            name += L"...";
        }
        g.Text(FONT_SMALL, cx, cy, mark + WideToUtf8(name), WithAlpha(0xFFFFFFFF, alpha), TEXT_OUTLINE);
        g.Text(FONT_SMALL, cx + cw, cy, where, WithAlpha(known && rp->state.health == 0 ? 0xFFFF6A6A : 0xFFC8D0DA, alpha),
               TEXT_RIGHT | TEXT_OUTLINE);
        cy += lh + (compact ? 2 : 3) * s;
        float health = known ? rp->HealthShare(rp->state.health) : 0.0f, armour = known ? rp->ArmourShare(rp->state.armour) : 0.0f;
        g.Rect(cx, cy, cw, bar, WithAlpha(0xFF501414, alpha));  // the name tags' colours
        g.Rect(cx, cy, cw * health, bar, WithAlpha(0xFFDC3232, alpha));
        if (compact) {
            if (armour > 0.0f) g.Rect(cx, cy, cw * armour, bar * 0.35f, WithAlpha(0xFFE6E6E6, alpha));
        } else if (cy += bar + 2 * s; armour > 0.0f) {
            g.Rect(cx, cy, cw, bar * 0.6f, WithAlpha(0xFF3C3C3C, alpha));
            g.Rect(cx, cy, cw * armour, bar * 0.6f, WithAlpha(0xFFE6E6E6, alpha));
        }
        y += rowH + gap;
    }
}

}  // namespace coop::ui
