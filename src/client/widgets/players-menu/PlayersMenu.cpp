// The players in the F9 window (PlayersMenu.h). Our own money is read from the game, the others' is what their games said last (Money.cpp).
#include "widgets/players-menu/PlayersMenu.h"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "common/api/lobby/Favorites.h"
#include "common/api/lobby/HostIdentity.h"
#include "common/api/nat-traversal/NatTraversal.h"
#include "common/lib/util/Util.h"
#include "entities/player/Players.h"
#include "entities/session/Flow.h"
#include "features/lobby/Lobby.h"
#include "features/money/Money.h"
#include "features/session-stats/SessionStats.h"
#include "features/skin-share/SkinShare.h"
#include "features/steam-join/SteamJoin.h"
#include "features/teleport/Teleport.h"
#include "features/voice/Voice.h"
#include "features/weapon-gift/WeaponGift.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/input/Input.h"
#include "shared/ui/renderer/Renderer.h"
#include "shared/ui/sa-menu/SaMenu.h"
#include "shared/ui/widgets/Widgets.h"

namespace coop::ui {

namespace {
uint8_t g_giveTo = 0xFF;  // the player whose gift is being typed
bool g_giveGun = false;   // a weapon of ours, not money
int g_gun = 0;            // which one
uint8_t g_voiceOf = 0xFF;  // the player whose voice is being set
bool g_stats = false;      // the session's figures shown under the players
std::wstring g_amount;
std::string g_note;  // what the last action did, shown a while
bool g_noteError = false;
uint64_t g_noteUntil = 0;
uint64_t g_copiedMs = 0, g_idCopiedMs = 0;

void Note(const std::string& text, bool error) { g_note = text, g_noteError = error, g_noteUntil = NowMs() + 6000; }

// $1 234 567 (ru), $1,234,567 (en)
std::string MoneyText(int32_t m) {
    std::string digits = std::to_string(m < 0 ? -(int64_t)m : (int64_t)m), out;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i && (digits.size() - i) % 3 == 0) out += TR(" ", ",");
        out += digits[i];
    }
    return (m < 0 ? "-$" : "$") + out;
}

std::string Duration(uint32_t s) { return Format("%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60); }
std::string Km(float km) { return Format(TR("%.1f км", "%.1f km"), km); }

// the figures' table: a column each, as wide as its longest text
struct StatCol {
    std::string (*text)(const session_stats::Figures&);
};
const StatCol* StatCols(size_t& n) {
    static const StatCol cols[] = {
        {[](const session_stats::Figures& f) { return Duration(f.seconds); }},
        {[](const session_stats::Figures& f) { return std::to_string(f.deaths); }},
        {[](const session_stats::Figures& f) { return std::to_string(f.kills); }},
        {[](const session_stats::Figures& f) { return std::to_string(f.wrecked); }},
        {[](const session_stats::Figures& f) { return Km(f.footKm); }},
        {[](const session_stats::Figures& f) { return Km(f.roadKm + f.waterKm); }},
        {[](const session_stats::Figures& f) { return Km(f.airKm); }},
        {[](const session_stats::Figures& f) { return MoneyText(f.earned); }},
    };
    n = sizeof(cols) / sizeof(cols[0]);
    return cols;
}
const char* StatHead(int i) {
    switch (i) {
        case 0: return TR("Время", "Time");
        case 1: return TR("Смерти", "Deaths");
        case 2: return TR("Убийства", "Kills");
        case 3: return TR("Уничтожено", "Wrecked");
        case 4: return TR("Пешком", "On foot");
        case 5: return TR("За рулём", "Driving");
        case 6: return TR("В воздухе", "Flying");
        default: return TR("Заработано", "Earned");
    }
}

// with several others the numbers /tp and /tphere take
std::string Label(uint8_t id, const std::string& name) { return Net().Peers().size() > 1 ? Format("[%d] %s", id, name.c_str()) : name; }

bool Hovered(float x, float y, float w, float h) {
    auto& st = In().State();
    return st.mouseX >= x && st.mouseX < x + w && st.mouseY >= y && st.mouseY < y + h;
}

// a small picture that is a button: lit under the mouse, or while what it opened is shown. True when clicked
bool Pressed(float x, float y, float size, bool enabled, bool open, uint32_t& colour) {
    bool hover = enabled && Hovered(x, y, size, size);
    if (hover || open) Gfx().Rect(x, y, size, size, sa::kGlow);
    colour = !enabled ? sa::kOff : hover || open ? sa::kLit : sa::kName;
    return hover && In().State().lmbPressed;
}

// the game's own money sign (the HUD's pricedown $)
bool MoneyButton(float x, float y, float size, bool enabled, bool open) {
    uint32_t c;
    bool pressed = Pressed(x, y, size, enabled, open, c);
    float th = size * 0.68f;
    Gfx().GameText(GAME_FONT_PRICEDOWN, x + size * 0.5f, y + (size - th) * 0.5f, "$", th, enabled && c == sa::kName ? sa::kGood : c, TEXT_CENTER);
    return pressed;
}

// a pistol of three bars
bool GunButton(float x, float y, float size, bool enabled, bool open) {
    auto& g = Gfx();
    uint32_t c;
    bool pressed = Pressed(x, y, size, enabled, open, c);
    float u = size / 16.0f;
    g.Rect(x + 3 * u, y + 5 * u, 10 * u, 3 * u, c);      // the barrel
    g.Rect(x + 3.5f * u, y + 8 * u, 3 * u, 4.5f * u, c);  // the grip
    g.Rect(x + 6.5f * u, y + 8 * u, 2 * u, 1.5f * u, c);  // the trigger
    return pressed;
}

// an arrow, to the right (/tp: over to that player) or to the left (/tphere: to us)
bool GoButton(float x, float y, float size, bool enabled, bool left) {
    uint32_t c;
    bool pressed = Pressed(x, y, size, enabled, false, c);
    float u = size / 16.0f;
    auto bar = [&](float bx, float by, float bw, float bh) { Gfx().Rect(x + (left ? 16 - bx - bw : bx) * u, y + by * u, bw * u, bh * u, c); };
    bar(3, 7, 7, 2);        // the shaft
    bar(9, 4, 2, 8);        // the head, narrowing
    bar(11, 5.5f, 1.5f, 5);
    bar(12.5f, 7, 1.5f, 2);
    return pressed;
}

// a loudspeaker, crossed out in red for a muted player
bool VoiceButton(float x, float y, float size, bool muted, bool open) {
    uint32_t c;
    bool pressed = Pressed(x, y, size, true, open, c);
    if (muted) c = sa::kError;
    float u = size / 16.0f;
    auto bar = [&](float bx, float by, float bw, float bh) { Gfx().Rect(x + bx * u, y + by * u, bw * u, bh * u, c); };
    bar(3, 6, 2.5f, 4);  // the box and the cone, widening
    bar(5.5f, 4.8f, 1.4f, 6.4f);
    bar(6.9f, 3.5f, 1.4f, 9);
    if (muted) {
        for (int i = 0; i < 5; ++i) bar(9.6f + i, 5.5f + i, 1.2f, 1.2f), bar(13.6f - i, 5.5f + i, 1.2f, 1.2f);
    } else {
        bar(9.8f, 6, 1, 4);  // the sound
        bar(11.8f, 4.5f, 1, 7);
    }
    return pressed;
}

std::wstring Rounds(int ammo) { return std::to_wstring(std::max(ammo, 0)); }

void Submit() {
    int64_t amount = std::min<int64_t>(g_amount.empty() ? 0 : _wtoi64(g_amount.c_str()), INT32_MAX);
    std::string error;
    if (g_giveGun) {
        if (!weapon_gift::Give(g_giveTo, g_gun, (int)amount, error)) return Note(error, true);
        Note(Format(TR("Вы передали игроку %s: %s.", "You gave %s: %s."), Net().PeerName(g_giveTo).c_str(), weapon_gift::Name(g_gun)),
             false);
    } else {
        if (!money::Give(g_giveTo, (int32_t)amount, error)) return Note(error, true);
        Note(Format(TR("Вы передали %s игроку %s.", "You gave %s to %s."), MoneyText((int32_t)amount).c_str(),
                    Net().PeerName(g_giveTo).c_str()),
             false);
    }
    g_giveTo = 0xFF;
    g_amount.clear();
    w::SetFocus("");
}

// the players, a row each: who they are, and what we can do for the others
// crowded: five to eight players (2.1.0), the rows as tall as the page's own: eight of them, the host's part and a strip
// under them did not fit on the page
void Rows(sa::Page& p, const std::vector<PeerInfo>& all, bool play, bool crowded) {
    auto& g = Gfx();
    auto& net = Net();
    float s = g.Scale(), h = p.RowHeight() + (crowded ? 0.0f : 4 * s);
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), ch = g.LineHeight(FONT_MENU_SMALL);
    // the columns as wide as their longest texts, counted from the right: the buttons, the ping, the money, the role; the
    // nickname has the rest. /tp and /tphere by a click, the commands' own rules hold; with several others the rows show
    // the numbers those commands take
    bool tp = net.IsHost() || net.PartnerTeleport();
    bool tight = p.w < 1000 * s;  // a 4:3 screen: the nicknames need the role's place, the host's is in its colour
    float bs = h - 6 * s, bgap = 10 * s, colGap = (tight ? 18 : 32) * s;
    float pctW = g.TextWidth(FONT_SMALL, "200%") + 6 * s;  // a changed volume beside the speaker: easily forgotten
    float actW = all.size() < 2 ? 0.0f : (tp ? 5 : 3) * bs + (tp ? 4 : 2) * bgap + pctW + colGap;
    float pingW = std::max(g.TextWidth(FONT_SMALL, TR("999 мс", "999 ms")), g.TextWidth(FONT_MENU_SMALL, TR("Пинг", "Ping")));
    float moneyW = std::max(g.TextWidth(FONT_NORMAL, MoneyText(-99999999)), g.TextWidth(FONT_MENU_SMALL, TR("Деньги", "Money")));
    float roleW = tight ? 0.0f : std::max({g.TextWidth(FONT_MENU_SMALL, TR("напарник", "partner")), g.TextWidth(FONT_MENU_SMALL, TR("хост", "host")),
                            g.TextWidth(FONT_MENU_SMALL, TR("Роль", "Role"))});
    float colAct = p.x + p.w - actW + colGap, colPing = p.x + p.w - actW, colMoney = colPing - pingW - colGap,
          colRole = colMoney - moneyW - colGap - roleW;
    g.Text(FONT_MENU_SMALL, p.x, p.y, TR("Ник", "Nickname"), sa::kItem);
    if (!tight) g.Text(FONT_MENU_SMALL, colRole, p.y, TR("Роль", "Role"), sa::kItem);
    g.Text(FONT_MENU_SMALL, colMoney, p.y, TR("Деньги", "Money"), sa::kItem, TEXT_RIGHT);
    g.Text(FONT_MENU_SMALL, colPing, p.y, TR("Пинг", "Ping"), sa::kItem, TEXT_RIGHT);
    p.y += ch + 6 * s;
    for (const PeerInfo& one : all) {
        bool me = one.id == net.MyId();
        const std::string& name = one.name;
        if (Hovered(p.x - 12 * s, p.y, p.w + 24 * s, h)) g.Rect(p.x - 12 * s, p.y, p.w + 24 * s, h, sa::kGlow);
        float ty = p.y + (h - lh) * 0.5f;
        bool talking = me ? VoiceIsTransmitting() : VoiceIsSpeaking(one.id);
        FontId font = FONT_NORMAL;
        std::string shown = sa::Fit(Label(one.id, name) + (me ? TR(" (вы)", " (you)") : ""), colRole - p.x - 40 * s, font);
        g.Text(font, p.x, p.y + (h - g.LineHeight(font)) * 0.5f, (talking ? TalkingMark() : std::string()) + shown,
               tight && one.isHost ? sa::kLit : me ? 0xFFFFFFFF : sa::kText, TEXT_SHADOW);
        if (!tight) g.Text(FONT_MENU_SMALL, colRole, p.y + (h - ch) * 0.5f, one.isHost ? TR("хост", "host") : TR("напарник", "partner"),
               one.isHost ? sa::kLit : sa::kItem);
        int32_t m = 0;
        if (play && (me ? (m = game::PlayerInfos()[0].money, true) : money::Of(one.id, m)))
            g.Text(FONT_NORMAL, colMoney, ty, MoneyText(m), sa::kGood, TEXT_RIGHT | TEXT_SHADOW);
        g.Text(FONT_SMALL, colPing, p.y + (h - sh) * 0.5f, Format(TR("%u мс", "%u ms"), one.ping), sa::kName, TEXT_RIGHT);
        if (!me) {
            const RemotePlayer* rp = Players::Instance().Get(one.id);
            bool inGame = play && rp && rp->hasState;
            float by = p.y + (h - bs) * 0.5f, bx = colAct;
            // the button under the mouse says at the bottom what it does
            auto next = [&](const char* what) {
                if (Hovered(bx, by, bs, bs)) p.hint = Format(what, name.c_str());
                return std::exchange(bx, bx + bs + bgap);
            };
            bool gun = GunButton(next(TR("Передать оружие игроку %s", "Give a weapon to %s")), by, bs, inGame, g_giveTo == one.id && g_giveGun);
            bool cash = MoneyButton(next(TR("Передать деньги игроку %s", "Give money to %s")), by, bs, inGame, g_giveTo == one.id && !g_giveGun);
            if (tp && GoButton(next(TR("Переместиться к игроку %s (/tp)", "Go to %s (/tp)")), by, bs, inGame, false))
                teleport::Command("tp", {std::to_string(one.id)});
            if (tp && GoButton(next(TR("Позвать игрока %s к себе (/tphere)", "Bring %s to you (/tphere)")), by, bs, inGame, true))
                teleport::Command("tphere", {std::to_string(one.id)});
            bool muted = VoiceMutedOf(name);
            if (VoiceButton(next(TR("Громкость голоса игрока %s", "Voice volume of %s")), by, bs, muted, g_voiceOf == one.id))
                g_voiceOf = g_voiceOf == one.id ? 0xFF : one.id, g_giveTo = 0xFF;
            if (int volume = VoiceVolumeOf(name); !muted && volume != 100)
                g.Text(FONT_SMALL, bx - bgap + 6 * s, p.y + (h - sh) * 0.5f, Format("%d%%", volume), sa::kName, TEXT_SHADOW);
            if (gun || cash) {
                g_giveTo = g_giveTo == one.id && g_giveGun == gun ? 0xFF : one.id;
                g_giveGun = gun;
                g_voiceOf = 0xFF;
                g_amount.clear();
                if (auto ours = weapon_gift::Ours(); gun && !ours.empty()) g_gun = ours[0].type, g_amount = Rounds(ours[0].ammo);
                if (g_giveTo != 0xFF) w::SetFocus("amount");
            }
        }
        p.y += h;
    }
}

// under the players: how loud one is, or what is given to one
void Strip(sa::Page& p) {
    auto& g = Gfx();
    float s = g.Scale(), h = p.RowHeight();
    std::string who = Net().PeerName(g_voiceOf != 0xFF ? g_voiceOf : g_giveTo);
    p.Gap(10);
    if (g_voiceOf != 0xFF) {  // how loud that player is here, saved by the nickname
        int vol = VoiceVolumeOf(who);
        bool muted = VoiceMutedOf(who);
        p.Note(muted ? Format(TR("Вы не слышите игрока %s", "You do not hear %s"), who.c_str())
                     : Format(TR("Громкость голоса %s: %d%%", "Voice volume of %s: %d%%"), who.c_str(), vol),
               muted ? sa::kError : sa::kName);
        p.Gap(4);
        float right = p.x + p.w;
        bool over = Hovered(p.x, p.y, p.w, h);
        if (p.Act(right, muted ? TR("Включить звук", "Unmute") : TR("Заглушить", "Mute"))) SetVoiceMutedOf(who, !muted);
        // the wheel and the arrows move it while the cursor is over the strip
        if (w::Slider("voice", p.x, p.y, right - p.x, h, vol, 0, kVoiceVolumeMax, 5, over, 100, muted))
            SetVoiceVolumeOf(who, vol), SetVoiceMutedOf(who, false);  // a volume set is one to hear
        p.y += h;
        return;
    }
    bool amount = true, enter = false;  // amount: there is something to give and it is counted
    std::vector<weapon_gift::Owned> guns = g_giveGun ? weapon_gift::Ours() : std::vector<weapon_gift::Owned>{};
    if (!g_giveGun) {
        p.Note(Format(TR("Сколько передать игроку %s (у вас %s)", "How much to give %s (you have %s)"), who.c_str(),
                      MoneyText(game::PlayerInfos()[0].money).c_str()));
    } else if (guns.empty()) {
        p.Note(TR("У вас нет оружия, которое можно передать.", "You have no weapon to give."));
    } else {
        size_t i = 0;
        while (i < guns.size() && guns[i].type != g_gun) ++i;
        if (i == guns.size()) i = 0, g_gun = guns[0].type, g_amount = Rounds(guns[0].ammo);  // gone meanwhile
        std::string label = guns[i].whole ? std::string(weapon_gift::Name(guns[i].type))
                                          : Format(TR("%s, патроны: %d", "%s, ammo: %d"), weapon_gift::Name(guns[i].type), guns[i].ammo);
        if (int step = p.Choice(Format(TR("Что передать игроку %s", "What to give %s"), who.c_str()), label)) {
            i = (i + guns.size() + step) % guns.size();
            g_gun = guns[i].type;
            g_amount = Rounds(guns[i].ammo);
        }
        amount = !guns[i].whole;
    }
    p.Gap(4);
    bool some = !g_giveGun || !guns.empty();
    if (some && amount)
        enter = w::TextBox("amount", p.x, p.y, 300 * s, h, g_amount, g_giveGun ? 5 : 9, false, true,
                           g_giveGun ? TR("патроны", "rounds") : TR("сумма", "amount"));
    float right = p.x + p.w;
    bool cancel = p.Act(right, TR("Отмена", "Cancel")), give = some && p.Act(right, TR("Передать", "Give"));
    if (give || enter) Submit();
    else if (cancel) g_giveTo = 0xFF;
    p.y += h;
}

// the session's figures, each player's as its game counts them (features/session-stats)
void Stats(sa::Page& p, const std::vector<PeerInfo>& all) {
    auto& g = Gfx();
    float s = g.Scale(), sh = g.LineHeight(FONT_SMALL), h = sh + (all.size() > 4 ? 6 : 12) * s;  // eight rows fit
    size_t n = 0;
    const StatCol* cols = StatCols(n);
    p.Section(TR("Эта сессия", "This session"));
    std::vector<float> right(n);  // the columns' right edges, from the right
    float x = p.x + p.w;
    for (size_t c = n; c-- > 0;) {
        float widest = g.TextWidth(FONT_SMALL, StatHead((int)c));
        session_stats::Figures f;
        for (const PeerInfo& one : all)
            if (session_stats::Of(one.id, f)) widest = std::max(widest, g.TextWidth(FONT_SMALL, cols[c].text(f)));
        right[c] = x, x -= widest + 18 * s;
        g.Text(FONT_SMALL, right[c], p.y, StatHead((int)c), sa::kItem, TEXT_RIGHT | TEXT_SHADOW);
    }
    p.y += sh + 4 * s;
    for (const PeerInfo& one : all) {
        FontId font = FONT_SMALL;
        g.Text(FONT_SMALL, p.x, p.y + (h - sh) * 0.5f, sa::Fit(Label(one.id, one.name), x - p.x, font), one.id == Net().MyId() ? 0xFFFFFFFF : sa::kText,
               TEXT_SHADOW);
        session_stats::Figures f;
        bool known = session_stats::Of(one.id, f);
        for (size_t c = 0; c < n; ++c)
            g.Text(FONT_SMALL, right[c], p.y + (h - sh) * 0.5f, known ? cols[c].text(f) : std::string("-"), c == n - 1 ? sa::kGood : sa::kText,
                   TEXT_RIGHT | TEXT_SHADOW);
        p.y += h;
    }
}

// the host's: the code for a friend, and the rule that changes during the game. Crowded (five to eight players): the code
// in the menu's letters, and the address in the same network only where the rule's row still fits under it
void Host(sa::Page& p, bool crowded) {
    auto& g = Gfx();
    auto& net = Net();
    float s = g.Scale();
    p.Section(TR("Код для друга", "Code for your friend"));
    p.Gap(4);
    // our wide capitals, not the game's pricedown: translations swap letters in that font
    // (a Russian build drew 2QMY as "2qmy")
    const std::string& code = net.InviteCode();
    if (code.empty()) {
        p.Note(TR("Узнаём внешний адрес...", "Finding out the external address..."), sa::kName, FONT_NORMAL);
    } else {
        // the code's 20 characters may be wider than the page in the big capitals: the menu's then
        FontId codeFont = !crowded && g.TextWidth(FONT_BIG, code) <= p.w ? FONT_BIG : FONT_MENU;
        g.Text(codeFont, p.x, p.y, code, sa::kGold, TEXT_OUTLINE);
        p.y += g.LineHeight(codeFont) + 4 * s;
        // its actions in one line, the second in its place while the first says "Copied"
        bool copied = NowMs() - g_copiedMs < 1500;
        const char *copy = TR("Скопировать", "Copy"), *done = TR("Скопировано", "Copied");
        float ih = g.LineHeight(FONT_MENU) + 12 * s, cw = std::max(g.TextWidth(FONT_MENU, copy), g.TextWidth(FONT_MENU, done));
        if (sa::Item(p.x, p.y, cw, ih, copied ? done : copy, false, true, copied) && w::CopyText(code)) g_copiedMs = NowMs();
        if (steamjoin::CanInvite()) {  // the game's Steam lobby: a friend joins by Steam's invite
            const char* steam = TR("Пригласить через Steam", "Invite through Steam");
            float sw = g.TextWidth(FONT_MENU, steam), sx = p.x + cw + 60 * s;
            if (sx + sw > p.x + p.w) sx = p.x, p.y += ih;  // a long translation: under it
            if (sa::Item(sx, p.y, sw, ih, steam, false)) steamjoin::Invite();
        }
        p.y += ih + 2 * s;
    }
    // for a friend in the same network (a phone on the same Wi-Fi): the address to type in place of the code,
    // which leads through the router's outer address and back (30.11.2026: such a join fell again and again)
    static std::string lan;
    static uint64_t lanMs = 0;
    if (!lanMs || NowMs() - lanMs > 3000) {
        lanMs = NowMs();
        uint32_t ip = nat::LocalIp();
        lan = ip && nat::IsPrivateIp(ip) ? Format("%s:%d", nat::IpToString(ip).c_str(), Cfg().port) : std::string();
    }
    float rules = 22 * s + g.LineHeight(FONT_MENU_SMALL) + p.RowHeight();  // the section and its row
    if (!lan.empty() && p.y + g.LineHeight(FONT_NORMAL) + rules <= p.bottom)
        p.Note(Format(TR("В той же сети: %s", "In the same network: %s"), lan.c_str()));

    // the session's own, the server's answer to everyone; kept in coop.ini for the next game hosted, as the row of the
    // "Host a game" page keeps it
    p.Section(TR("Правила", "Rules"));
    // 2.0.4's "Any vehicle can be called" was here: the Freeroam mode has it, and the Mod Menu for everyone
    bool freeroam = net.Freeroam();
    if (p.Switch(TR("Режим Freeroam", "Freeroam mode"), freeroam, TR("да", "yes"), TR("нет", "no"))) {
        net.SetFreeroam(freeroam);
        Cfg().freeroam = freeroam;
        flow::SaveConnectSettings();
    }
    p.Hint(TR("Мод-меню у всех игроков, и в миссиях истории. Его клавиша: «Клавиши».",
              "The Mod Menu for every player, in story missions too. Its key: Keys."));
}
}  // namespace

uint64_t g_passCopiedMs = 0, g_regenArmedMs = 0, g_regenDoneMs = 0;
std::string g_blockArmedId;  // "Block" clicked once on this server_id's line
uint64_t g_blockArmedMs = 0;
std::string g_joinedHostId, g_joinedHost;

void SetJoinedHost(const std::string& serverId, const std::string& host) { g_joinedHostId = serverId, g_joinedHost = host; }

void HostIdRow(sa::Page& p) {
    const identity::Key key = identity::Own();
    const std::string id = key.serverId;
    if (id.empty() || p.y + p.RowHeight() > p.bottom) return;
    const uint64_t now = NowMs();
    const bool copied = now - g_idCopiedMs < 1500;
    // with our nickname after it: the launcher's favourites take both in one paste
    if (p.Key(TR("ID хоста", "Your host ID"), copied ? TR("Скопировано", "Copied") : id, false) && w::CopyText(id + " " + Cfg().nickname))
        g_idCopiedMs = now;
    p.Hint(TR("Щелчок копирует ID. Кто его сохранит, узнает ваши игры.", "Click to copy it. Friends who save it recognize your games."));
    if (p.y + p.RowHeight() > p.bottom) return;
    if (p.Key(TR("Ваш пропуск друга", "Your friend's pass"), now - g_passCopiedMs < 1500 ? TR("Скопирован", "Copied") : TR("Скопировать", "Copy"), false) &&
        w::CopyText(identity::PassOf(key, Cfg().nickname))) {
        g_passCopiedMs = now;
        identity::MarkPassShared();  // from now on a private game is announced to its holders
    }
    p.Hint(TR("Дайте его только друзьям: они увидят ваши закрытые игры и смогут доверять вам.",
              "Give it to friends only: they see your private games and can trust you."));
    if (p.y + p.RowHeight() > p.bottom) return;
    const bool armed = now - g_regenArmedMs < 4000;
    const char* value = now - g_regenDoneMs < 2000 ? TR("Готово", "Done") : armed ? TR("Нажмите ещё раз", "Click again") : TR("Сменить", "Regenerate");
    if (p.Key(TR("Ключ доверия", "Trust key"), value, false)) {
        if (!armed) g_regenArmedMs = now;
        else if (identity::RegenerateTrust()) g_regenArmedMs = 0, g_regenDoneMs = now;
    }
    p.Hint(TR("Новый ключ: выданные пропуска перестают работать.", "A new key: every pass given before stops working."));
}

void FriendRows(sa::Page& p) {
    const float h = p.RowHeight();
    auto line = [&](const std::string& nick, const std::string& id) {
        if (p.y + h > p.bottom) return;
        const bool trusted = favorites::Trusted(id);
        float right = p.x + p.w;
        const bool armed = g_blockArmedId == id && NowMs() - g_blockArmedMs < 4000;  // a second click within 4 s blocks
        bool block = p.Act(right, armed ? TR("Нажмите ещё раз", "Click again") : TR("Заблокировать", "Block"));
        bool trust = p.Act(right, trusted ? TR("Не доверять", "Remove trust") : TR("Доверять", "Trust"));
        auto& g = Gfx();
        FontId font = FONT_NORMAL;  // Fit may take the small letters
        std::string text = sa::Fit(nick + (trusted ? TR(" · доверенный друг", " · trusted friend") : TR(" · ID подтверждён", " · ID verified")), right - p.x, font);
        g.Text(font, p.x, p.y + (h - g.LineHeight(font)) * 0.5f, text, trusted ? sa::kLit : sa::kText, TEXT_SHADOW);
        p.y += h;
        if (trust) favorites::SetTrusted(id, nick, !trusted);
        if (block && !armed) g_blockArmedId = id, g_blockArmedMs = NowMs();
        else if (block) g_blockArmedId.clear(), favorites::Block(id, nick);
    };
    if (Net().IsHost())
        for (const auto& [nick, id] : lobbyhost::VerifiedPlayers()) line(nick, id);
    else if (!g_joinedHostId.empty() && !favorites::Blocked(g_joinedHostId))
        line(g_joinedHost.empty() ? g_joinedHostId : g_joinedHost, g_joinedHostId);
}

void ResetPlayersView() {
    g_giveTo = g_voiceOf = 0xFF;
    g_giveGun = false;
    g_amount.clear();
    g_noteUntil = 0;
}

bool ClosePlayersStrip() {
    if (g_voiceOf == 0xFF && g_giveTo == 0xFF) return false;
    g_voiceOf = g_giveTo = 0xFF;
    w::SetFocus("");
    return true;
}

void RenderPlayersView(sa::Page& p) {
    auto& net = Net();
    auto& g = Gfx();
    bool host = net.IsHost(), play = core::IsPlayerReady() && !game::MenuActive();
    if (g_giveTo != 0xFF && (!play || !net.Peers().count(g_giveTo))) g_giveTo = 0xFF;
    if (g_voiceOf != 0xFF && !net.Peers().count(g_voiceOf)) g_voiceOf = 0xFF;
    std::vector<PeerInfo> all(1);
    all[0].id = net.MyId(), all[0].name = Cfg().nickname, all[0].isHost = host, all[0].ping = (uint16_t)net.Rtt();
    for (auto& [id, peer] : net.Peers()) all.push_back(peer), all.back().id = id;

    // the figures take the place of the host's part: both and four players do not fit (eight: the rows tighter, Rows)
    if (play && sa::Small(p.x + p.w, p.y + g.Scale() * 8, g_stats ? TR("Скрыть статистику", "Hide stats") : TR("Статистика", "Stats"), g_stats, true))
        g_stats = !g_stats;
    float full = p.w;
    if (play) p.w -= g.TextWidth(FONT_MENU_SMALL, TR("Скрыть статистику", "Hide stats")) + 24 * g.Scale();
    p.Section(host ? Format(TR("Игроки: %d из %d", "Players: %d of %d"), (int)all.size(), Cfg().maxPlayers)
                   : Format(TR("Игроки: %d", "Players: %d"), (int)all.size()));
    p.w = full;
    if (!host) p.Note(Format(TR("Сервер «%s»", "Server \"%s\""), net.ServerName().c_str())), p.Gap(6);
    bool crowded = all.size() > 4;
    Rows(p, all, play, crowded);
    if (host && all.size() < 2) p.Note(TR("Ждём друга...", "Waiting for your friend..."));
    if (g_voiceOf != 0xFF || g_giveTo != 0xFF) Strip(p);
    if (NowMs() < g_noteUntil) p.Gap(6), p.Note(g_note, g_noteError ? sa::kError : sa::kLit);
    if (std::string coming = skinshare::Status(); !coming.empty()) p.Gap(6), p.Note(coming, sa::kLit);
    if (g_stats && play) Stats(p, all);
    else if (host) Host(p, crowded);
    if (!g_stats || !play) p.Gap(host ? 0.0f : 10.0f), FriendRows(p), HostIdRow(p);
}

}  // namespace coop::ui
