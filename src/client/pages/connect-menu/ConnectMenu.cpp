#include "pages/connect-menu/ConnectMenu.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "common/api/nat-traversal/NatTraversal.h"
#include "common/config/version/Version.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/player/Players.h"
#include "entities/session/Flow.h"
#include "features/lobby/Lobby.h"
#include "features/lobby/OpenGames.h"
#include "features/steam-join/SteamJoin.h"
#include "features/skin-share/SkinShare.h"
#include "features/voice/Voice.h"
#include "pages/connect-menu/SaMenu.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/lib/steam/Steam.h"
#include "shared/ui/chat/Chat.h"
#include "shared/ui/input/Input.h"
#include "shared/ui/renderer/Renderer.h"
#include "shared/ui/widgets/Widgets.h"

namespace coop::ui {

namespace {
bool g_visible = false;
bool g_autoShown = false;
enum { TAB_JOIN, TAB_HOST, TAB_GAMES, TAB_COUNT };  // the last: the list of open games, or a link's request (features/lobby)
int g_tab = TAB_JOIN;
int g_settings = -1;  // the settings' page open instead: 0 the keys, 1 the voice, 2 the game, 3 the graphics; -1 none
int g_capture = -1;   // the key of that action is being chosen (the next key pressed)
uint64_t g_gamesRefreshed = 0;
int g_gamesTop = 0;        // the first row shown (the wheel scrolls)
std::string g_gamesError;  // why a game was not asked (full, a bad nickname)
opengames::Game g_link;    // an invite link's game, asked for again by hand
std::wstring g_nick, g_addr, g_port, g_password;
std::string g_formError;
int g_slotIndex = 0;  // index into the slot list
std::vector<flow::SaveSlotInfo> g_slots;
uint64_t g_slotsTime = 0;
uint64_t g_copiedMs = 0;
constexpr size_t kAddrLen = 256;  // an invite link is 138 characters

bool CopyToClipboard(const std::string& utf8) {
    std::wstring text = Utf8ToWide(utf8);
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    bool done = false;
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t))) {
        memcpy(GlobalLock(mem), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(mem);
        done = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        if (!done) GlobalFree(mem);
    }
    CloseClipboard();
    return done;
}

// the save slots and, after them, a new game (the host plays its prologue alone, partners join at the bike)
void RefreshSlots() {
    g_slots = flow::ListSaveSlots();
    flow::SaveSlotInfo fresh;
    fresh.slot = -1;
    fresh.exists = true;
    fresh.title = TR("Новая игра", "New game");
    g_slots.push_back(fresh);
    g_slotsTime = NowMs();
}

void LoadFields() {
    auto& cfg = Cfg();
    g_nick = Widen(cfg.nickname);
    g_addr = Widen(cfg.host);
    g_port = std::to_wstring(cfg.port);
    g_password = Widen(cfg.password);
    g_tab = cfg.wantsHost ? TAB_HOST : TAB_JOIN;
    g_formError.clear();
    RefreshSlots();
    // preselect the first save; without any, the new game
    g_slotIndex = 0;
    for (size_t i = 0; i < g_slots.size(); ++i)
        if (g_slots[i].exists) {
            g_slotIndex = (int)i;
            break;
        }
}

bool ApplyNick() {
    std::string nick = SanitizeNickname(Narrow(g_nick));
    if (nick.size() < 2) {
        g_formError = TR("В нике должно быть от 2 до 20 символов (буквы, цифры, знаки _-.[]).",
                         "A nickname needs 2 to 20 characters (letters, digits, _-.[]).");
        w::SetFocus("nick");
        return false;
    }
    g_formError.clear();
    Cfg().nickname = nick;
    g_nick = Widen(nick);
    return true;
}

uint16_t PortValue() {
    int p = _wtoi(g_port.c_str());
    if (p <= 0 || p > 65535) p = 7788;
    return (uint16_t)p;
}

// An invite link: a request to its host, as a game of the list, on a page of its own (LinkAsked)
void AskByLink(const opengames::Game& game) {
    g_link = game;
    opengames::Ask(game, Cfg().nickname);
    g_tab = TAB_GAMES, g_settings = -1, g_gamesError.clear();
}
bool LinkAsked() { return opengames::Asked() != opengames::Answer::None && opengames::AskedHost().empty(); }  // a link names nobody

// the host said yes: its code starts the join at once
void JoinAccepted() {
    std::string code = opengames::Code(), password = opengames::Password();
    opengames::Forget();
    g_tab = TAB_JOIN;
    flow::Join(code, (uint16_t)Cfg().port, password);
}

// «Подключиться» with what the address field holds. It takes an invite link too, when the browser did not open it
void JoinTyped() {
    std::string addr = Trim(Narrow(g_addr));
    opengames::Game game;
    int link = lobby::ParseLink(addr, game);
    if (!link) return flow::Join(addr, PortValue(), Narrow(g_password));
    if (link < 0) {
        g_formError = TR("Эта ссылка не подходит. Попросите у хоста новую.", "This link does not work. Ask the host for a new one.");
        return;
    }
    AskByLink(game);
}

// the keys of the keys page, in its order
int* const* BoundKeys() {
    static int* const keys[] = {&Cfg().chatKey, &Cfg().voiceKey, &Cfg().playerListKey, &Cfg().passengerKey,
                                &Cfg().skinsKey, &Cfg().animsKey, &Cfg().wheelKey, &Cfg().vehiclesKey};
    return keys;
}
constexpr int kBoundKeys = 8, kWindowKeys = 4;  // from the second on: the windows' own

// a letter or a digit as on the key cap whatever the layout ("Е" for T in a Russian one), the rest by Windows' names
std::string KeyName(int vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, (char)vk);
    if (vk == VK_XBUTTON1) return TR("Мышь: назад", "Mouse: back");  // the mouse's side buttons (Input::FeedSideButtons)
    if (vk == VK_XBUTTON2) return TR("Мышь: вперёд", "Mouse: forward");
    UINT sc = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC);
    switch (vk) {  // the extended ones, else Windows names the numpad's
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN: case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
        case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_RCONTROL: case VK_RMENU: sc |= 0x100;
    }
    wchar_t name[64];
    if (sc && GetKeyNameTextW((LONG)(sc << 16), name, 64) > 0) return Narrow(name);
    return Format("#%d", vk);
}
}  // namespace

bool ConnectMenuKey(int vk) {
    if (!g_visible || g_capture < 0) return false;
    if (vk == VK_ESCAPE) return g_capture = -1, true;
    // F9 opens this window, Alt and Windows' keys belong to Windows
    if (vk == VK_F9 || vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_LWIN || vk == VK_RWIN) return true;
    int* const* keys = BoundKeys();
    for (int i = 0; i < kBoundKeys; ++i)
        if (i != g_capture && *keys[i] == vk) *keys[i] = *keys[g_capture];  // the action that had it takes the old one
    *keys[g_capture] = vk;
    g_capture = -1;
    flow::SaveConnectSettings();
    return true;
}

void SetConnectMenuVisible(bool visible) {
    if (visible == g_visible) return;
    g_visible = visible;
    g_settings = g_capture = -1;
    opengames::Forget();  // a request goes with the window, as with the launcher's page
    if (visible) {
        LoadFields();
        if (TheChat().IsOpen()) TheChat().Close();
        In().SetKeyboardCapture(true);
        In().SetMouseCapture(true);
    } else {
        In().SetKeyboardCapture(false);
        In().SetMouseCapture(false);
    }
}

bool IsConnectMenuVisible() { return g_visible; }

void ShowOpenGames() {
    SetConnectMenuVisible(true);
    g_tab = TAB_GAMES, g_gamesTop = 0, g_gamesError.clear();
    g_gamesRefreshed = NowMs();
}

bool OpenInviteLink(const std::string& text) {
    opengames::Game game;
    if (lobby::ParseLink(text, game) != 1) return false;
    if (Net().Online() || flow::GetPhase() != flow::Phase::Idle) {
        TheChat().AddSystem(TR("Вы уже в игре по сети. Отключитесь и откройте ссылку снова.",
                               "You are in a network game already. Disconnect and open the link again."));
        return true;
    }
    SetConnectMenuVisible(false);  // open on another page, or waiting for another host: begun anew
    SetConnectMenuVisible(true);
    g_tab = TAB_JOIN;
    LOGI("Invite link: opened in the F9 window");
    // the browser has asked the player already: the request goes by itself (15.12)
    if (ApplyNick()) AskByLink(game);
    else g_addr = Widen(lobby::Link(game));  // the form, for a nickname first
    return true;
}

void ProcessConnectMenu() {
    sa::AddCross();
    // Show the window once on the first main-menu frame so the player sees how to start co-op.
    if (!g_autoShown && game::GameState() == game::GAME_STATE_FRONTEND_IDLE && !Cfg().autoConnect) {
        g_autoShown = true;
        SetConnectMenuVisible(true);
    }
    if (g_visible && NowMs() - g_slotsTime > 3000) RefreshSlots();
}

namespace {
// ---- the pages at the right. Each fills its Page from the top; the column at the left (RenderConnectMenu) opens them

bool InPlay() { return core::IsPlayerReady(); }
int Percent(float v) { return (int)std::lround(v * 100.0f); }

// what the column's first items open. A request to a host goes with its page
void OpenTab(int tab) {
    if (g_tab == TAB_GAMES) g_gamesError.clear(), opengames::Forget();
    g_tab = tab, g_settings = -1, g_capture = -1;
    g_formError.clear();
    if (tab == TAB_GAMES) {
        g_gamesTop = 0, g_gamesRefreshed = NowMs();
        opengames::Refresh();
    }
}

void PageKeys(sa::Page& p) {
    const char* names[kBoundKeys] = {TR("Чат", "Chat"), TR("Микрофон", "Microphone"), TR("Список игроков", "Player list"),
                                     TR("Сесть пассажиром", "Enter as a passenger"), TR("Скины", "Skins"),
                                     TR("Анимации", "Animations"), TR("Колесо эмоций", "Emote wheel"),
                                     TR("Личный транспорт", "Personal vehicles")};
    for (int i = 0; i < kBoundKeys; ++i) {
        if (i == 0) p.Section(TR("Во время игры", "While playing"));
        if (i == kWindowKeys) p.Section(TR("Окна мода", "The mod's windows"));
        bool waiting = g_capture == i;
        if (p.Key(names[i], waiting ? TR("нажмите клавишу", "press a key") : KeyName(*BoundKeys()[i]), waiting)) g_capture = waiting ? -1 : i;
    }
    p.Gap(18);
    p.Note(TR("Щёлкните по действию и нажмите новую клавишу. Esc оставит прежнюю.",
              "Click an action and press its new key. Esc keeps the old one."));
}

void PageVoice(sa::Page& p) {
    auto& g = Gfx();
    auto& cfg = Cfg();
    int mode = !cfg.voiceEnabled ? 3 : cfg.voiceAlwaysOn ? 2 : cfg.voiceToggle ? 1 : 0;
    const char* modes[] = {TR("пока клавиша зажата", "while the key is held"),
                           TR("нажатие включает и выключает", "a press turns it on and off"), TR("всегда включена", "always on"),
                           TR("выключена", "off")};
    if (int d = p.Choice(TR("Голосовая связь", "Voice chat"), modes[mode], mode == 3)) {
        mode = (mode + d + 4) % 4;
        cfg.voiceEnabled = mode != 3;
        cfg.voiceAlwaysOn = mode == 2;
        cfg.voiceToggle = mode == 1;
        flow::SaveConnectSettings();
    }
    // a device by its name: Windows' default one first, then those plugged in; one that is not there now stays chosen
    static VoiceDevices known;
    known = VoiceKnownDevices();
    auto device = [&](const char* name, const std::vector<std::string>& names, std::string& chosen) {
        int at = 0, n = (int)names.size() + 1;
        for (int i = 1; i < n; ++i)
            if (names[i - 1] == chosen) at = i;
        if (int d = p.Choice(name, chosen.empty() ? std::string(TR("как в Windows", "Windows' default")) : chosen)) {
            at = (at + d + n) % n;
            chosen = at ? names[at - 1] : std::string();
            VoiceDevicesChosen();
            flow::SaveConnectSettings();
        }
    };

    p.Section(TR("Что вы слышите", "What you hear"));
    device(TR("Динамики", "Speakers"), known.speakers, cfg.speakerName);
    const char* reach[] = {TR("везде одинаково", "the same everywhere"), TR("вдали тише", "quieter far away"),
                           TR("только рядом, до 60 м", "only near, up to 60 m")};
    if (int d = p.Choice(TR("Слышно напарников", "Partners are heard"), reach[cfg.voiceProximity])) {
        cfg.voiceProximity = (cfg.voiceProximity + d + 3) % 3;
        flow::SaveConnectSettings();
    }
    if (p.Bar("volume", TR("Громкость голосов", "Voices' volume"), Format("%d%%", Percent(cfg.voiceVolume)), cfg.voiceVolume, 0.0f, 2.0f))
        flow::SaveConnectSettings();

    p.Section(TR("Ваш микрофон", "Your microphone"));
    device(TR("Микрофон", "Microphone"), known.microphones, cfg.micName);
    if (p.Bar("gain", TR("Усиление микрофона", "Microphone gain"), Format("%d%%", Percent(cfg.micGain)), cfg.micGain, 0.0f, 4.0f))
        flow::SaveConnectSettings();
    float s = g.Scale(), h = p.RowHeight();
    p.Row(TR("Уровень микрофона", "Microphone level"));
    if (float level = VoiceMicLevel(); level >= 0.0f) {
        float from = p.x + p.w * 0.5f, bw = p.x + p.w - from, by = p.y + (h - 8 * s) * 0.5f;
        g.Rect(from, by, bw, 8 * s, sa::kLine);
        g.Rect(from, by, bw * level, 8 * s, level > 0.95f ? sa::kError : sa::kGood);
    } else {
        g.Text(FONT_NORMAL, p.x + p.w, p.y + (h - g.LineHeight(FONT_NORMAL)) * 0.5f, TR("виден во время игры", "shown during a game"),
               sa::kItem, TEXT_RIGHT | TEXT_SHADOW);
    }
    p.y += h;
    p.Gap(18);
    p.Note(TR("Громкость каждого игрока меняется в списке игроков.", "Each player's own volume is in the player list."));
}

void PageGame(sa::Page& p) {
    auto& cfg = Cfg();
    bool changed = false;
    p.Section(TR("Напарники", "Partners"));
    changed |= p.Switch(TR("Чужие скины", "Others' skins"), cfg.skinShare, TR("загружать надетые", "download the worn ones"),
                        TR("не загружать и не отдавать", "neither download nor share"));
    changed |= p.Switch(TR("Панель группы", "Group panel"), cfg.partyHud, TR("показывать", "shown"), TR("скрыть", "hidden"));
    changed |= p.Switch(TR("Транспорт напарников", "Partners' vehicles"), cfg.partnerCars, TR("на карте", "on the map"), TR("скрыть", "hidden"));
    // the colour of our own mark on the other players' radar (also /blip in the chat), saved and sent at once
    if (cfg.partnerBlip) {
        static const char* const kColours[] = {"", "white", "red", "green", "yellow"};
        const char* names[] = {TR("обычный (синий)", "default (blue)"), TR("белый", "white"), TR("красный", "red"),
                               TR("зелёный", "green"), TR("жёлтый", "yellow")};
        int i = 0;
        while (i < 5 && cfg.markColour != kColours[i]) ++i;  // 5: a colour of one's own (RRGGBB)
        if (int d = p.Choice(TR("Цвет вашей метки у напарника", "Your mark's colour for your partner"), i < 5 ? names[i] : cfg.markColour))
            Players::Instance().SetMarkColour(kColours[((i < 5 ? i : 0) + d + 5) % 5]);
    }

    p.Section(TR("Персонаж и город", "Character and city"));
    const auto& voices = Players::Voices();  // after "skin" and "cj"; one not in the list reads as the skin's
    int count = (int)voices.size() + 2, at = cfg.voice == "cj" ? 1 : 0;
    for (int i = 0; i < (int)voices.size(); ++i)
        if (cfg.voice == voices[i].id) at = i + 2;
    if (int d = p.Choice(TR("Голос персонажа", "Character's voice"),
                         at == 0 ? TR("голос скина", "the skin's") : at == 1 ? TR("голос CJ", "CJ's") : voices[at - 2].name)) {
        at = (at + d + count) % count;
        cfg.voice = at == 0 ? "skin" : at == 1 ? "cj" : voices[at - 2].id;
        flow::SaveConnectSettings();
        Players::ApplyOurVoice();  // at once, in the skin worn
    }
    const char* life[] = {TR("выключено", "off"), TR("низкая", "low"), TR("средняя", "medium"), TR("высокая", "high")};
    int level = std::clamp(cfg.livingWorld, 0, 3);
    if (int d = p.Choice(TR("Жизнь на улицах", "Ambient life"), life[level], !level)) cfg.livingWorld = (level + d + 4) % 4, changed = true;

    p.Section(TR("Связь", "Connection"));
    changed |= p.Switch(TR("Обрыв связи", "Lost connection"), cfg.reconnect, TR("возвращаться самому", "get back in by itself"),
                        TR("не возвращаться", "stay out"));
    changed |= p.Switch("Steam", cfg.steamWay, TR("приглашения (с нового запуска)", "invites (from the next start)"), TR("выключено", "off"));
    if (changed) flow::SaveConnectSettings();
}

void PageGraphics(sa::Page& p) {
    auto& cfg = Cfg();
    bool changed = false, off = !cfg.project2dfx;
    p.Section(TR("Даль и огни", "Distance and lights"));
    changed |= p.Switch("Project2DFX", cfg.project2dfx, TR("включено", "on"), TR("выключено", "off"));  // a name: the same in every language
    changed |= p.Bar("p2dfxdraw", TR("Дальность обзора", "View distance"), Format("x%.1f", cfg.project2dfxDrawDistance),
                     cfg.project2dfxDrawDistance, 1.0f, 4.0f, off);
    changed |= p.Bar("p2dfxlights", TR("Дальность огней", "Lights' reach"), Format("x%.1f", cfg.project2dfxCoronaDistance),
                     cfg.project2dfxCoronaDistance, 1.0f, 4.0f, off);
    p.Section(TR("Окна мода", "The mod's windows"));
    changed |= p.Bar("opacity", TR("Непрозрачность окон", "Window opacity"), Format("%d%%", Percent(cfg.menuOpacity)), cfg.menuOpacity, 0.25f, 1.0f);
    if (changed) flow::SaveConnectSettings();
}

// in a session: who we are, the code for the friend, the players
void PageSession(sa::Page& p) {
    auto& g = Gfx();
    auto& net = Net();
    float s = g.Scale(), lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), ch = g.LineHeight(FONT_MENU_SMALL), h = p.RowHeight();
    bool host = net.IsHost();
    p.Title(host ? TR("Сервер запущен", "Server running") : TR("Вы в игре", "Connected"));
    if (!host) p.Note(Format(TR("Сервер «%s»", "Server \"%s\""), net.ServerName().c_str()), sa::kName, FONT_NORMAL);
    if (host) {
        p.Section(TR("Код для друга", "Code for your friend"));
        p.Gap(6);
        // our wide capitals, not the game's pricedown: translations swap letters in that font
        // (a Russian build drew 2QMY as "2qmy")
        const std::string& code = net.InviteCode();
        if (code.empty()) {
            p.Note(TR("Узнаём внешний адрес...", "Finding out the external address..."), sa::kName, FONT_NORMAL);
        } else {
            // the code's 20 characters may be wider than the page in the big capitals: the menu's then
            FontId codeFont = g.TextWidth(FONT_BIG, code) <= p.w ? FONT_BIG : FONT_MENU;
            g.Text(codeFont, p.x, p.y, code, sa::kGold, TEXT_OUTLINE);
            p.y += g.LineHeight(codeFont) + 8 * s;
            // its actions in one line, the second in its place while the first says "Copied"
            bool copied = NowMs() - g_copiedMs < 1500;
            const char *copy = TR("Скопировать", "Copy"), *done = TR("Скопировано", "Copied");
            float ih = g.LineHeight(FONT_MENU) + 12 * s, cw = std::max(g.TextWidth(FONT_MENU, copy), g.TextWidth(FONT_MENU, done));
            if (sa::Item(p.x, p.y, cw, ih, copied ? done : copy, false, true, copied) && CopyToClipboard(code)) g_copiedMs = NowMs();
            if (steamjoin::CanInvite()) {  // the game's Steam lobby: a friend joins by Steam's invite
                const char* steam = TR("Пригласить через Steam", "Invite through Steam");
                float sw = g.TextWidth(FONT_MENU, steam), sx = p.x + cw + 60 * s;
                if (sx + sw > p.x + p.w) sx = p.x, p.y += ih;  // a long translation: under it
                if (sa::Item(sx, p.y, sw, ih, steam, false)) steamjoin::Invite();
            }
            p.y += ih + 4 * s;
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
        if (!lan.empty()) p.Note(Format(TR("В той же сети: %s", "In the same network: %s"), lan.c_str()));
    }

    p.Section(host ? Format(TR("Игроки: %d из %d", "Players: %d of %d"), 1 + (int)net.Peers().size(), Cfg().maxPlayers)
                   : Format(TR("Игроки: %d", "Players: %d"), 1 + (int)net.Peers().size()));
    auto row = [&](const std::string& name, bool isHost, uint32_t ping, bool me) {
        g.Text(FONT_NORMAL, p.x, p.y + (h - lh) * 0.5f, me ? name + TR(" (вы)", " (you)") : name, me ? 0xFFFFFFFF : sa::kText, TEXT_SHADOW);
        g.Text(FONT_MENU_SMALL, p.x + p.w * 0.55f, p.y + (h - ch) * 0.5f, isHost ? TR("хост", "host") : TR("напарник", "partner"),
               isHost ? sa::kLit : sa::kItem);
        g.Text(FONT_SMALL, p.x + p.w, p.y + (h - sh) * 0.5f, Format(TR("%u мс", "%u ms"), ping), sa::kName, TEXT_RIGHT);
        p.y += h;
    };
    row(Cfg().nickname, host, net.Rtt(), true);
    for (auto& [id, peer] : net.Peers()) row(peer.name, peer.isHost, peer.ping, false);
    std::string ignored, asks = host ? lobbyhost::Text(ignored) : std::string();
    if (!asks.empty()) {
        // A request to join, in the place of the player it would be: its question in the middle of the screen, with Y
        // and N, is not drawn under this window, and the host who copied the link here waits with it open.
        lobbyhost::Shown();
        g.Rect(p.x - 12 * s, p.y, p.w + 24 * s, h, sa::kGlow);
        float right = p.x + p.w;
        const char* answers[] = {TR("Отказать", "Refuse"), TR("Принять", "Let in")};
        for (int yes = 0; yes < 2; ++yes) {
            if (sa::Small(right, p.y + (h - ch) * 0.5f, answers[yes], yes != 0, true)) lobbyhost::Key(yes != 0);
            right -= g.TextWidth(FONT_MENU_SMALL, answers[yes]) + 24 * s;
        }
        FontId f = g.TextWidth(FONT_NORMAL, asks) <= right - p.x ? FONT_NORMAL : FONT_SMALL;  // a long nickname
        g.Clip(p.x, p.y, right - p.x, h);
        g.Text(f, p.x, p.y + (h - g.LineHeight(f)) * 0.5f, asks, sa::kLit, TEXT_SHADOW);
        g.ClipEnd();
        p.y += h;
    } else if (host && net.Peers().empty()) {
        p.Note(TR("Ждём друга...", "Waiting for your friend..."));
    }
    if (std::string coming = skinshare::Status(); !coming.empty()) p.Gap(6), p.Note(coming, sa::kLit);

    // the host changes it in the game: the row shows the session's own, the server's answer to everyone; kept in coop.ini
    // for the next game hosted, as the row of the "Host a game" page keeps it
    if (host) {
        p.Section(TR("Правила", "Rules"));
        bool spawner = net.VehicleSpawner();
        if (p.Switch(TR("Можно вызвать любой транспорт", "Any vehicle can be called"), spawner, TR("да", "yes"), TR("нет", "no"))) {
            net.SetVehicleSpawner(spawner);
            Cfg().vehicleSpawner = spawner;
            flow::SaveConnectSettings();
        }
    }
}

// an invite link: only how its request goes
void PageLink(sa::Page& p) {
    p.Title(TR("Вход по ссылке", "Join by a link"));
    p.Gap(18);
    opengames::Answer answer = opengames::Asked();
    if (answer == opengames::Answer::Yes) return JoinAccepted();
    if (answer == opengames::Answer::Waiting) {
        p.Note(TR("Заявка отправлена. Ждём ответа хоста.", "The request is sent. Waiting for the host."), sa::kText, FONT_NORMAL);
        if (InPlay()) {
            p.Gap(10);
            p.Note(TR("Текущая игра закроется. Вместо неё загрузится мир друга.",
                      "Your current game will close, and your friend's world will load instead."));
        }
        p.Gap(18);
    } else {
        p.Error(answer == opengames::Answer::No ? TR("Хост не принял заявку.", "The host did not let you in.")
                                                : TR("Хост не ответил. Попробуйте ещё раз. Если не поможет, попросите код.",
                                                     "The host did not answer. Try again. If that does not help, ask for the code."));
        p.Gap(18);
        if (p.Action(TR("Попробовать ещё раз", "Try again"))) AskByLink(g_link);
    }
    if (p.Action(TR("Назад", "Back"))) OpenTab(TAB_JOIN);
}

// the open games (features/lobby): the hosts that let strangers in. A request, the host answers with Y.
void PageGames(sa::Page& p) {
    auto& g = Gfx();
    float s = g.Scale(), lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), ch = g.LineHeight(FONT_MENU_SMALL), h = p.RowHeight();
    if (NowMs() - g_gamesRefreshed > 20000 && opengames::Asked() != opengames::Answer::Waiting)
        opengames::Refresh(), g_gamesRefreshed = NowMs();
    p.Gap(6);
    if (sa::Small(p.x + p.w, p.y, TR("Обновить", "Refresh"), false, true)) opengames::Refresh(), g_gamesRefreshed = NowMs();
    p.Note(TR("Выберите игру, и её хост получит вашу заявку.", "Pick a game, and its host gets your request."));
    // the launcher's columns: the host, its mission (the rest), the players, the language. The last two as wide as their
    // heads at least: the window's small capitals ran «ИГРОКИ» into «ЯЗЫК» in 110 px (11.12)
    const char* heads[] = {TR("Хост", "Host"), TR("Миссия", "Mission"), TR("Игроки", "Players"), TR("Язык", "Language")};
    float colPlayers = std::max(90 * s, g.TextWidth(FONT_MENU_SMALL, heads[2]) + 14 * s),
          colLang = std::max(50 * s, g.TextWidth(FONT_MENU_SMALL, heads[3])), colHost = 238 * s,
          colMission = p.w - colHost - colPlayers - colLang;
    float colX[] = {p.x, p.x + colHost, p.x + colHost + colMission, p.x + colHost + colMission + colPlayers};
    p.Gap(18);
    for (int i = 0; i < 4; ++i) g.Text(FONT_MENU_SMALL, colX[i], p.y, heads[i], sa::kItem);
    p.y += ch + 6 * s;
    g.Rect(p.x, p.y, p.w, std::max(1.0f, s), sa::kLine);
    p.y += 6 * s;
    opengames::State state = opengames::Status();
    std::vector<opengames::Game> list = opengames::List();
    float statusY = p.bottom - 2 * lh;  // two lines for the request's state
    if (list.empty()) {
        p.Gap(6);
        p.Note(state == opengames::State::Loading  ? TR("Загружаем список...", "Loading the list...")
               : state == opengames::State::Failed ? TR("Список не загрузился. Нет связи с сервером списка.",
                                                        "The list did not load. No connection to its server.")
                                                   : TR("Открытых игр пока нет.", "No open games yet."),
               sa::kName, FONT_NORMAL);
    } else {
        auto& st = In().State();
        int rows = std::max(1, (int)((statusY - 10 * s - p.y) / h));
        g_gamesTop = std::clamp(g_gamesTop - st.wheel, 0, std::max(0, (int)list.size() - rows));
        for (int i = g_gamesTop; i < (int)list.size() && i < g_gamesTop + rows; ++i) {
            const opengames::Game& game = list[i];
            bool can = game.Compatible();
            bool hover = p.Row("", can);
            uint32_t c = !can ? sa::kOff : hover ? sa::kLit : sa::kText;
            std::string what = can ? (game.mission.empty() ? "-" : game.mission)
                                   : TR("Другая версия мода: ", "Mod version ") + game.modVersion;  // the English one fits its narrower column
            const std::string cells[] = {game.host, what, Format(TR("%d из %d", "%d of %d"), game.players, game.max),
                                         game.language == "en" ? "EN" : game.language == "es" ? "ES" : "RU"};
            const float widths[] = {colHost, colMission, colPlayers, colLang};
            for (int k = 0; k < 4; ++k) {  // a stranger's name or title as long as the list lets it: inside its column
                float room = widths[k] - (k < 3 ? 6 * s : 0.0f);
                FontId f = k == 1 ? FONT_SMALL : FONT_NORMAL;
                std::string cell = sa::Fit(cells[k], room, f);
                g.Text(f, colX[k], p.y + (h - (f == FONT_SMALL ? sh : lh)) * 0.5f, cell, c, TEXT_SHADOW);
            }
            if (hover && st.lmbPressed && opengames::Asked() != opengames::Answer::Waiting) {
                if (game.players >= game.max) {
                    g_gamesError = TR("В этой игре нет мест.", "This game is full.");
                } else if (!ApplyNick()) {
                    g_gamesError = g_formError;
                } else {
                    g_gamesError.clear();
                    opengames::Ask(game, Cfg().nickname);
                }
            }
            p.y += h;
        }
    }
    // the request's state: the host's yes starts the join at once
    p.y = statusY;
    std::string host = opengames::AskedHost();
    switch (opengames::Asked()) {
        case opengames::Answer::None:
            if (!g_gamesError.empty()) p.Error(g_gamesError);
            break;
        case opengames::Answer::Waiting:
            p.Note(Format(TR("Заявка отправлена. Ждём ответа хоста %s.", "The request is sent. Waiting for the host %s."), host.c_str()), sa::kLit,
                   FONT_NORMAL);
            break;
        case opengames::Answer::Yes:
            JoinAccepted();
            break;
        case opengames::Answer::No:
            p.Error(Format(TR("%s не принял заявку.", "%s did not let you in."), host.c_str()));
            break;
        case opengames::Answer::Silent:
            p.Error(Format(TR("%s не ответил. Возможно, он сейчас в миссии.", "%s did not answer. Maybe the host is in a mission."), host.c_str()));
            break;
    }
}

// connecting / starting / loading, in the middle of the page
void PageBusy(sa::Page& p, flow::Phase phase) {
    auto& g = Gfx();
    float s = g.Scale(), barH = 8 * s;
    p.y += std::max(0.0f, (p.bottom - p.y - (g.LineHeight(FONT_MENU) * 2 + 18 * s + barH + 16 * s + g.LineHeight(FONT_SMALL))) * 0.5f);
    p.Note(flow::StatusText(), sa::kLit, FONT_MENU, true);
    p.Gap(18);
    g.Rect(p.x, p.y, p.w, barH, sa::kLine);
    float done = phase == flow::Phase::WaitingWorld ? Net().WorldProgress() : -1.0f;
    if (done >= 0) {
        g.Rect(p.x, p.y, p.w * std::clamp(done, 0.0f, 1.0f), barH, sa::kLit);
    } else {  // nothing to measure: a block sliding back and forth
        float t = (float)(NowMs() % 1600) / 800.0f;
        float bw = p.w * 0.25f;
        g.Rect(p.x + (p.w - bw) * (t < 1 ? t : 2 - t), p.y, bw, barH, sa::kLit);
    }
    p.y += barH + 16 * s;
    nat::Endpoint ep;
    uint64_t secret = 0;
    if (phase == flow::Phase::Connecting && nat::ParseInviteCode(Cfg().host, ep, secret))  // the field may hold a link
        p.Note(TR("Подключение по коду может занять до 20 секунд.", "Connecting by code can take up to 20 seconds."), sa::kName, FONT_SMALL, true);
    if (phase == flow::Phase::WaitingWorld && done < 0)
        p.Note(TR("Хост сохраняет мир. Скоро он загрузится у вас.", "The host is saving the world. It will load for you soon."), sa::kName,
               FONT_SMALL, true);
}

// the password and, at the end of its row, the port: few need either. True on Enter
bool PasswordAndPort(sa::Page& p) {
    auto& g = Gfx();
    float s = g.Scale(), h = p.RowHeight(), from = p.x + p.w * 0.42f, portW = 92 * s, right = p.x + p.w;
    const char* port = TR("Порт", "Port");
    float passW = right - from - portW - g.TextWidth(FONT_NORMAL, port) - 34 * s;
    if (p.Row(TR("Пароль", "Password")) && In().State().lmbPressed) w::SetFocus("pass");
    g.Text(FONT_NORMAL, right - portW - 12 * s, p.y + (h - g.LineHeight(FONT_NORMAL)) * 0.5f, port, sa::kName, TEXT_RIGHT | TEXT_SHADOW);
    bool enter = w::TextBox("pass", from, p.y + 2 * s, passW, h - 4 * s, g_password, 32, true, false, TR("необязательно", "optional"));
    enter |= w::TextBox("port", right - portW, p.y + 2 * s, portW, h - 4 * s, g_port, 5, false, true);
    p.y += h;
    return enter;
}

// under the main action: what went wrong, or else what it will do
void Outcome(sa::Page& p, const char* hint) {
    p.Gap(14);
    std::string error = !g_formError.empty() ? g_formError : flow::LastError();
    if (!error.empty()) p.Error(error, true);
    else if (hint) p.Note(hint, sa::kName, FONT_SMALL, true);
}

void PageJoin(sa::Page& p) {
    auto& g = Gfx();
    float s = g.Scale();
    const auto& cfg = Cfg();
    // the last game this partner got into, again (11.12: the players asked how to come back)
    if (!cfg.lastJoin.empty()) {
        std::string back = cfg.lastHost.empty() ? TR("Вернуться в прошлую игру", "Back to the last game")
                                                : Format(TR("Вернуться к %s", "Back to %s"), cfg.lastHost.c_str());
        if (p.Action(back) && ApplyNick())
            flow::Join(cfg.lastJoin, (uint16_t)cfg.lastPort, cfg.lastPassword,
                       steam::RouteFor(cfg.lastJoin));  // the way it went: Steam's, if this game joined so
        p.Gap(14);
    }
    bool enter = p.Field("nick", TR("Ник", "Nickname"), g_nick, 20);
    p.Gap(18);
    g.Text(FONT_NORMAL, p.x, p.y, TR("Код или IP-адрес", "Invite code or IP address"), sa::kName, TEXT_SHADOW);
    if (sa::Small(p.x + p.w, p.y + 6 * s, TR("Вставить", "Paste"), false, true)) {
        std::string clip = Trim(Narrow(w::ClipboardText()));
        lobby::Game game;
        if (lobby::ParseLink(clip, game) == 1) clip = lobby::Link(game);  // out of the message it was copied with
        if (!clip.empty()) g_addr = Widen(clip).substr(0, kAddrLen);
    }
    p.y += g.LineHeight(FONT_NORMAL) + 6 * s;
    float boxH = p.RowHeight() + 6 * s;
    enter |= w::TextBox("addr", p.x, p.y, p.w, boxH, g_addr, kAddrLen, false, false,
                        "4QMY7-KAPJR-8Y2TD-N6WXZ");  // how a code looks; with "for example" it did not fit the box
    p.y += boxH + 12 * s;
    enter |= PasswordAndPort(p);
    p.Gap(26);
    bool can = !Trim(Narrow(g_addr)).empty();
    if ((p.Main(TR("Подключиться", "Connect"), can) || (enter && can)) && ApplyNick()) JoinTyped();
    Outcome(p, InPlay() ? TR("Текущая игра закроется. Вместо неё загрузится мир друга.",
                             "Your current game will close, and your friend's world will load instead.")
                        : nullptr);
}

void PageHost(sa::Page& p) {
    auto& cfg = Cfg();
    bool inGame = InPlay();
    int hostSlot = 0;
    bool enter = p.Field("nick", TR("Ник", "Nickname"), g_nick, 20);
    if (inGame) {
        p.Fixed(TR("Сохранение", "Save"), TR("Текущая игра", "Current game"));
    } else {
        if (int d = p.Choice(TR("Сохранение", "Save"), g_slots[g_slotIndex].title, !g_slots[g_slotIndex].exists))
            g_slotIndex = (g_slotIndex + d + (int)g_slots.size()) % (int)g_slots.size();
        if (g_slots[g_slotIndex].exists) hostSlot = g_slots[g_slotIndex].slot;
    }
    if (int d = p.Choice(TR("Игроков", "Players"), std::to_string(cfg.maxPlayers)))
        cfg.maxPlayers = 2 + (cfg.maxPlayers - 2 + d + proto::kMaxPlayers - 1) % (proto::kMaxPlayers - 1);

    // the host decides for the whole game; saved with the other settings when the server starts
    const char *yes = TR("да", "yes"), *no = TR("нет", "no"), *allowed = TR("разрешены", "allowed"), *banned = TR("запрещены", "not allowed");
    p.Section(TR("Правила", "Rules"));
    p.Switch(TR("Урон по напарнику", "Friendly fire"), cfg.friendlyFire, yes, no);
    p.Switch(TR("Общая жизнь", "Shared life"), cfg.sharedLife, yes, no);
    p.Switch(TR("Можно вызвать любой транспорт", "Any vehicle can be called"), cfg.vehicleSpawner, yes, no);
    p.Switch(TR("/tp, /tphere и /goto напарников", "Partners' /tp, /tphere and /goto"), cfg.partnerTeleport, allowed, banned);
    p.Switch(TR("Чит-коды", "Cheat codes"), cfg.partnerCheats, allowed, banned);

    p.Section(TR("Кто может войти", "Who can join"));
    // the list of open games (features/lobby): strangers ask, the host lets them in with Y
    p.Switch(TR("В списке игр", "In the games list"), cfg.lobbyPublic, yes, no);
    bool sameMods = cfg.modCheck == 2;
    if (p.Switch(TR("Только с моими модами", "My mods are required"), sameMods, yes, no)) cfg.modCheck = sameMods ? 2 : 1;
    enter |= PasswordAndPort(p);

    p.Gap(20);
    bool can = inGame || hostSlot != 0;
    if ((p.Main(TR("Создать сервер", "Start the server"), can) || (enter && can)) && ApplyNick())
        flow::Host(inGame ? 0 : hostSlot, PortValue(), Narrow(g_password));
    Outcome(p, inGame         ? nullptr
               : !hostSlot    ? TR("В этом слоте нет сохранения.", "This slot has no save.")
               : hostSlot < 0 ? TR("Пролог вы пройдёте сами, а друг появится рядом, когда CJ сядет на велосипед.",
                                   "You play the prologue alone, and your friend appears next to you when CJ gets on the bike.")
                              : nullptr);
}
}  // namespace

void RenderConnectMenu() {
    if (!g_visible) return;
    auto& g = Gfx();
    float s = g.Scale();
    bool online = Net().Online();
    auto phase = flow::GetPhase();
    bool busy = phase == flow::Phase::StartingServer || phase == flow::Phase::Connecting ||
                phase == flow::Phase::WaitingWorld || phase == flow::Phase::LoadingWorld || phase == flow::Phase::Reconnecting;
    if ((online || busy) && g_tab == TAB_GAMES) g_tab = TAB_JOIN, opengames::Forget();  // a join that came another way (Steam)

    // the column at the left, as wide as the widest it can hold: the page keeps its place while the items change
    const char* tabs[TAB_COUNT] = {TR("Подключиться", "Join a game"), TR("Создать игру", "Host a game"), TR("Открытые игры", "Open games")};
    const char* parts[] = {TR("Клавиши", "Keys"), TR("Голос", "Voice"), TR("Игра", "Game"), TR("Графика", "Graphics")};
    const char *session = TR("Сеанс", "Session"), *leave = TR("Отключиться", "Disconnect"), *alone = TR("Одиночная игра", "Single player");
    float column = 0;
    for (const char* t : {tabs[0], tabs[1], tabs[2], parts[0], parts[1], parts[2], parts[3], session, leave, alone})
        column = std::max(column, g.TextWidth(FONT_MENU, t));

    float edge = 64 * s, gap = 56 * s, W = std::min(edge + column + gap + 720 * s + edge, g.Width() - 24 * s), H = 820 * s;
    float x = (g.Width() - W) * 0.5f, y = (g.Height() - H) * 0.5f, right = x + W - edge;
    g.Rect(0, 0, g.Width(), g.Height(), w::Background(0x99000000));
    g.Rect(x, y, W, H, w::Background(sa::kSheet));
    sa::Look look;
    w::BeginFrame();

    // ---- the title as "Main Menu" on the game's pages; at its right the language switch (saved at once) and the version
    g.GameText(GAME_FONT_GOTHIC, x + edge, y + 26 * s, COOP_NAME, 66 * s, sa::kLit);
    float hy = y + 54 * s, lx = right;
    g.Text(FONT_MENU_SMALL, lx, hy, "v" COOP_VERSION_STR, sa::kQuiet, TEXT_RIGHT);
    lx -= g.TextWidth(FONT_MENU_SMALL, "v" COOP_VERSION_STR) + 34 * s;
    for (Language lang : {SPANISH, ENGLISH, RUSSIAN}) {  // from the right
        const char* label = lang == SPANISH ? "ES" : lang == ENGLISH ? "EN" : "RU";
        if (sa::Small(lx, hy, label, Cfg().language == lang, true) && Cfg().language != lang) {
            Cfg().language = lang;
            flow::SaveConnectSettings();
            RefreshSlots();
        }
        lx -= g.TextWidth(FONT_MENU_SMALL, label) + 24 * s;
    }

    // ---- the column: the game first, its settings under it, the way out at the bottom
    float ih = g.LineHeight(FONT_MENU) + 14 * s, cx = x + edge, top = y + 124 * s, cy = top, bottom = y + H - 40 * s;
    if (online || busy) {
        if (sa::Item(cx, cy, column, ih, session, g_settings < 0)) g_settings = g_capture = -1;
        cy += ih;
    } else {
        for (int t = 0; t < TAB_COUNT; ++t, cy += ih)
            if (sa::Item(cx, cy, column, ih, tabs[t], g_settings < 0 && g_tab == t) && (g_settings >= 0 || g_tab != t || LinkAsked())) OpenTab(t);
    }
    cy += 30 * s;
    g.Text(FONT_MENU_SMALL, cx, cy, TR("Настройки", "Settings"), sa::kQuiet);
    cy += g.LineHeight(FONT_MENU_SMALL) + 6 * s;
    for (int i = 0; i < 4; ++i, cy += ih)
        if (sa::Item(cx, cy, column, ih, parts[i], g_settings == i) && g_settings != i) {
            if (g_tab == TAB_GAMES) OpenTab(TAB_JOIN);  // a request goes with its page
            g_settings = i, g_capture = -1;
            VoiceAskDevices();
        }
    bool closed = sa::Item(cx, bottom - ih, column, ih, online || busy || InPlay() ? TR("Закрыть", "Close") : alone, false);
    if ((online || busy) && sa::Item(cx, bottom - 2 * ih, column, ih, online ? leave : TR("Отмена", "Cancel"), false)) flow::Leave();

    // ---- the page, its first row level with the column's first item
    float px = cx + column + gap, py = top + (ih - g.LineHeight(FONT_NORMAL) - 10 * s) * 0.5f;
    sa::Page page{px, py, right - px, bottom, py};
    if (g_settings == 0) PageKeys(page);
    else if (g_settings == 1) PageVoice(page);
    else if (g_settings == 2) PageGame(page);
    else if (g_settings == 3) PageGraphics(page);
    else if (online) PageSession(page);
    else if (busy) PageBusy(page, phase);
    else if (g_tab == TAB_GAMES && LinkAsked()) PageLink(page);
    else if (g_tab == TAB_GAMES) PageGames(page);
    else if (g_tab == TAB_HOST) PageHost(page);
    else PageJoin(page);

    if (closed) SetConnectMenuVisible(false);
    w::EndFrame();
    w::DrawCursor();
    // Esc closes even when a text box is focused (handled in OnKeyDown)
}

}  // namespace coop::ui
