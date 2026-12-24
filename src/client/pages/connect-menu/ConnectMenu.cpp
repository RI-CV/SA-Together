#include "pages/connect-menu/ConnectMenu.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "common/api/lobby/Favorites.h"
#include "common/api/nat-traversal/NatTraversal.h"
#include "common/config/version/Version.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/personal-car/PersonalCars.h"
#include "entities/player/Players.h"
#include "entities/session/Flow.h"
#include "features/lobby/Lobby.h"
#include "features/lobby/OpenGames.h"
#include "features/anims/Emotes.h"
#include "features/skins/Skins.h"
#include "features/voice/Voice.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/lib/steam/Steam.h"
#include "shared/ui/chat/Chat.h"
#include "shared/ui/input/Input.h"
#include "shared/ui/renderer/Renderer.h"
#include "shared/ui/sa-menu/SaMenu.h"
#include "shared/ui/widgets/Widgets.h"
#include "widgets/anims-menu/AnimsMenu.h"
#include "widgets/overlay/Overlay.h"
#include "widgets/players-menu/PlayersMenu.h"
#include "widgets/skins-menu/SkinsMenu.h"
#include "widgets/vehicles-menu/VehiclesMenu.h"

namespace coop::ui {

namespace {
bool g_visible = false;
bool g_captured = false;  // the keys and the mouse are taken: from the first frame drawn (SetConnectMenuVisible)
bool g_autoShown = false;
enum { TAB_JOIN, TAB_HOST, TAB_GAMES, TAB_COUNT };  // the last: the list of open games, or a link's request (features/lobby)
int g_tab = TAB_JOIN;
int g_settings = -1;  // the settings' page open instead: 0 the keys, 1 the voice, 2 the game, 3 the graphics, 4 the experimental; -1 none
MenuTab g_view = MenuTab::Home;  // the tab of the game open instead; Home: the players, or joining and hosting
std::string g_viewWhy;           // why that one cannot be used now
uint64_t g_animsMs = 0;          // when its key opened the window on the animations
bool g_hostMore = false;         // hosting: the advanced options are unfolded
int g_capture = -1;   // the key of that action is being chosen (the next key pressed)
uint64_t g_gamesRefreshed = 0;
int g_gamesTop = 0;        // the first row shown (the wheel scrolls)
bool g_gamesFavorites = false;     // the open games' second tab: the favourite hosts
favorites::Filter g_gamesFilter;
std::string g_gamesChosen;         // the line chosen (favorites::Row::key)
std::string g_gamesError;  // why a game was not asked (a bad nickname), or the favourites not written
std::string g_gamesInfo;   // what a button did (a friend's pass taken)
std::string g_armedAct;    // "Remove" or "Block" of a line clicked once: a second click within 4 s does it
uint64_t g_armedMs = 0;

// A notice that takes the page until it is answered (2.0.3): the others' skins in public games, and the IP a direct
// connection to a public game's host shows
enum class Notice { None, Skins, Ip };
Notice g_notice = Notice::None;
favorites::Row g_noticeRow;  // the game the IP notice is about
opengames::Game g_link;    // an invite link's game, asked for again by hand
std::wstring g_nick, g_addr, g_port, g_password;
std::string g_formError;
int g_slotIndex = 0;  // index into the slot list
std::vector<flow::SaveSlotInfo> g_slots;
uint64_t g_slotsTime = 0;
constexpr size_t kAddrLen = 256;  // an invite link is 138 characters

// the save slots and, after them, a new game (the host plays its prologue alone, partners join at the bike)
void RefreshSlots() {
    g_slots = flow::ListSaveSlots();
    flow::SaveSlotInfo fresh;
    fresh.slot = -1;
    fresh.exists = true;
    fresh.title = TR("Новая игра", "New game");
    g_slots.push_back(fresh);
    if (g_slotsTime) {
        g_slotIndex = std::min(g_slotIndex, (int)g_slots.size() - 1);
    } else {  // the window is just open: the first save chosen; without any, the new game
        g_slotIndex = 0;
        while (!g_slots[g_slotIndex].exists) ++g_slotIndex;
    }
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
    g_slotsTime = 0;  // read by the page that shows them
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
    Cfg().publicSession = opengames::AskedPublic();  // its strangers' skins wait for the player's yes
    SetJoinedHost(opengames::AskedServerId(), opengames::AskedHost());
    opengames::Forget();
    g_tab = TAB_JOIN;
    flow::Join(code, (uint16_t)Cfg().port, password);
}

// «Подключиться» with what the address field holds. It takes an invite link too, when the browser did not open it
void JoinTyped() {
    Cfg().publicSession = false;  // a code or a link from somebody the player knows
    SetJoinedHost("", "");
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
    static int* const keys[] = {&Cfg().chatKey, &Cfg().voiceKey, &Cfg().passengerKey, &Cfg().wheelKey, &Cfg().modMenuKey,
                                &Cfg().rampKey, &Cfg().playerListKey, &Cfg().skinsKey, &Cfg().animsKey, &Cfg().vehiclesKey};
    return keys;
}
constexpr int kBoundKeys = 10, kTabKeys = 6;  // from kTabKeys on: those that open this window on a tab

// a letter or a digit as on the key cap whatever the layout ("Е" for T in a Russian one), the rest by Windows' names
std::string KeyName(int vk) {
    if (!vk) return TR("не назначена", "not set");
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

bool InPlay() { return core::IsPlayerReady(); }
// the tabs of the game can be used: played, not in its pause menu or a cutscene
bool GameTabs() { return InPlay() && !game::MenuActive() && !game::Ref<uint8_t>(0xB5F851); }

std::string WhyNot(MenuTab tab) {
    return tab == MenuTab::Skins ? skins::WhyNot() : tab == MenuTab::Anims ? anims::WhyNot() : std::string();
}

// the only place that opens and leaves the game's tabs; ours: the vehicles on the personal ones
void ShowView(MenuTab tab, bool ours = false) {
    if (g_view == MenuTab::Home) ResetPlayersView();
    else if (g_view == MenuTab::Skins) ShowSkinsView(false);
    else if (g_view == MenuTab::Anims) ShowAnimsView(false);
    else ShowVehiclesView(false);
    g_view = tab;
    g_viewWhy = WhyNot(tab);
    w::SetFocus("");
    if (tab == MenuTab::Home) return;
    g_settings = g_capture = -1;
    if (g_tab == TAB_GAMES) g_tab = TAB_JOIN, g_gamesError.clear(), opengames::Forget();  // a request goes with its page
    if (tab == MenuTab::Vehicles) ShowVehiclesView(true, ours);
    else if (tab == MenuTab::Skins && g_viewWhy.empty()) ShowSkinsView(true);
    else if (tab == MenuTab::Anims && g_viewWhy.empty()) ShowAnimsView(true);
}

// a letter pressed now is text, not a key of ours
bool Typing() { return w::AnyTextFocused() || (g_view == MenuTab::Skins && SkinsViewSearching()); }

// the letter of a key taken here, queued already by TranslateMessage, would go into the skins' search
void DropLetter() {
    MSG m;
    PeekMessageW(&m, nullptr, WM_CHAR, WM_CHAR, PM_REMOVE);
}

// the key an action of the keys page waits for
void TakeKey(int vk) {
    if (vk == VK_ESCAPE) return void(g_capture = -1);
    // F9 opens this window, Alt and Windows' keys belong to Windows
    if (vk == VK_F9 || vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_LWIN || vk == VK_RWIN) return;
    if (vk == VK_DELETE) vk = 0;  // no key for it
    int* const* keys = BoundKeys();
    for (int i = 0; i < kBoundKeys; ++i)
        if (vk && i != g_capture && *keys[i] == vk) *keys[i] = *keys[g_capture];  // the action that had it takes the old one
    *keys[g_capture] = vk;
    g_capture = -1;
    flow::SaveConnectSettings();
}
}  // namespace

void ConnectMenuKey(int vk) {
    if (!g_visible) return;
    if (g_capture >= 0) return TakeKey(vk);
    if (vk == VK_F9) return SetConnectMenuVisible(false);
    if (vk == VK_ESCAPE) {
        bool strip = g_view == MenuTab::Home && g_settings < 0 && Net().Online() && ClosePlayersStrip();
        if (!strip) SetConnectMenuVisible(false);
        return;
    }
    // another player's call, shown over the window (Banner)
    if ((vk == 'Y' || vk == 'N') && !Typing() && PendingCall().answers && AnswerCall(vk == 'Y')) return DropLetter();
    // the tabs' own keys: from one to another, or away from the one open. A letter among them types where a text is
    // taken; the skins' tab takes any letter, but its own key's closes it
    const auto& cfg = Cfg();
    const std::pair<int, MenuTab> keys[] = {{cfg.playerListKey, MenuTab::Home}, {cfg.skinsKey, MenuTab::Skins},
                                            {cfg.animsKey, MenuTab::Anims}, {cfg.vehiclesKey, MenuTab::Vehicles}};
    bool letter = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_CHAR) != 0;
    for (auto [key, tab] : keys)
        if (vk == key && !(letter && (Typing() || (g_view == MenuTab::Skins && tab != MenuTab::Skins)))) {
            if (letter) DropLetter();
            return ToggleConnectMenuTab(tab);
        }
}

void ToggleConnectMenuTab(MenuTab tab) {
    if (tab == MenuTab::Home && !Net().Online()) return;
    if (g_visible && g_settings < 0 && g_view == tab) return SetConnectMenuVisible(false);
    if (Gfx().Failed() || !(tab == MenuTab::Home ? InPlay() && !game::MenuActive() : GameTabs())) return;
    if (std::string why = WhyNot(tab); !g_visible && !why.empty()) return TheChat().AddError(why);
    bool closed = !g_visible;
    SetConnectMenuVisible(true);
    g_settings = g_capture = -1;
    ShowView(tab);
    if (closed && tab == MenuTab::Anims) g_animsMs = NowMs();
}

uint64_t ConnectMenuAnimsMs() { return g_visible ? g_animsMs : 0; }

void SetConnectMenuVisible(bool visible) {
    if (visible == g_visible) return;
    if (!visible) ShowView(MenuTab::Home);
    g_visible = visible;
    g_settings = g_capture = -1;
    g_animsMs = 0;
    w::SetFocus("");
    opengames::Forget();  // a request goes with the window, as with the launcher's page
    if (visible) {
        LoadFields();
        if (TheChat().IsOpen()) TheChat().Close();
        return;  // the keys are taken from the first frame on: the U that opens it still reaches the game (a cheat code)
    }
    if (!std::exchange(g_captured, false)) return;
    In().SetKeyboardCapture(false);
    In().SetMouseCapture(false);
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
}

namespace {
// ---- the pages at the right. Each fills its Page from the top; the column at the left (RenderConnectMenu) opens them

int Percent(float v) { return (int)std::lround(v * 100.0f); }

// what the column's first items open. A request to a host goes with its page
void OpenTab(int tab) {
    if (g_tab == TAB_GAMES) g_gamesError.clear(), opengames::Forget();
    if (g_view != MenuTab::Home) ShowView(MenuTab::Home);
    g_tab = tab, g_settings = -1, g_capture = -1;
    g_formError.clear();
    if (tab == TAB_GAMES) {
        g_gamesTop = 0, g_gamesRefreshed = NowMs(), g_gamesChosen.clear();
        opengames::Refresh();
    }
}

void PageKeys(sa::Page& p) {
    const char* names[kBoundKeys] = {TR("Чат", "Chat"), TR("Микрофон", "Microphone"), TR("Сесть пассажиром", "Enter as a passenger"),
                                     TR("Колесо эмоций", "Emote wheel"), TR("Мод-меню (Freeroam)", "Mod Menu (Freeroam)"),
                                     TR("Рампа перед машиной", "Ramp ahead of the car"), TR("Игроки", "Players"), TR("Скины", "Skins"),
                                     TR("Анимации", "Animations"), TR("Транспорт", "Vehicles")};
    bool any = false;
    for (int i = 0; i < kBoundKeys; ++i) {
        if (i == 0) p.Section(TR("Во время игры", "While playing"));
        if (i == kTabKeys) p.Section(TR("Быстрый доступ к вкладкам F9", "Shortcuts to the tabs of F9"));
        bool waiting = g_capture == i;
        if (p.Key(names[i], waiting ? TR("нажмите клавишу", "press a key") : KeyName(*BoundKeys()[i]), waiting)) g_capture = waiting ? -1 : i;
        p.Hint(TR("Щёлкните и нажмите новую клавишу. Delete уберёт её, Esc оставит прежнюю.",
                  "Click and press the new key. Delete leaves it without one, Esc keeps the old one."));
        any |= i >= kTabKeys && *BoundKeys()[i];
    }
    if (!any) return;
    p.Gap(10);
    if (p.Action(TR("Убрать эти клавиши, оставить только F9", "Clear these shortcuts, leave only F9"))) {
        for (int i = kTabKeys; i < kBoundKeys; ++i) *BoundKeys()[i] = 0;
        g_capture = -1;
        flow::SaveConnectSettings();
    }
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
    p.Hint(TR("Громкость каждого игрока меняется в списке игроков.", "Each player's own volume is in the player list."));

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
}

void PageGame(sa::Page& p) {
    auto& cfg = Cfg();
    bool changed = false;
    p.Section(TR("Напарники", "Partners"));
    changed |= p.Switch(TR("Чужие скины", "Others' skins"), cfg.skinShare, TR("загружать надетые", "download the worn ones"),
                        TR("не загружать и не отдавать", "neither download nor share"));
    // in a public game they come only after the notice was accepted: turning it on shows the notice first
    bool consent = cfg.skinPublicConsent;
    if (p.Switch(TR("Чужие скины в открытых играх", "Others' skins in public games"), consent, TR("загружать", "download"),
                 TR("не загружать", "do not download"))) {
        if (consent) g_notice = Notice::Skins;
        else cfg.skinPublicConsent = false, changed = true;
    }
    p.Hint(TR("Файлы приходят от незнакомых игроков. Перед включением будет предупреждение.",
              "The files come from players you do not know. A notice comes before it is turned on."));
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
    changed |= p.Switch(TR("Прямой вход доверенных друзей", "Direct entry for trusted friends"), cfg.directFriends, TR("да", "yes"), TR("нет", "no"));
    p.Hint(TR("Хост пускает доверенных друзей без вопроса. Их ID подтверждается подписью.",
              "As host, trusted friends get in without a question. Their ID is proven by a signature."));
    if (changed) flow::SaveConnectSettings();
}

// Experimental: what may bring bugs or instability, off or at the game's own values until the player asks
void PageExperimental(sa::Page& p) {
    auto& cfg = Cfg();
    bool changed = false, off = !cfg.project2dfx;
    p.Note(TR("Эти настройки могут вызвать сбои или нестабильность игры. По умолчанию всё выключено.",
              "These settings may bring bugs or an unstable game. Everything is off by default."), sa::kQuiet, FONT_NORMAL);
    p.Section(TR("Даль и огни", "Distance and lights"));
    changed |= p.Switch("Project2DFX", cfg.project2dfx, TR("включено", "on"), TR("выключено", "off"));  // a name: the same in every language
    changed |= p.Bar("p2dfxdraw", TR("Дальность обзора", "View distance"), Format("x%.1f", cfg.project2dfxDrawDistance),
                     cfg.project2dfxDrawDistance, 1.0f, 4.0f, off);
    changed |= p.Bar("p2dfxlights", TR("Дальность огней", "Lights' reach"), Format("x%.1f", cfg.project2dfxCoronaDistance),
                     cfg.project2dfxCoronaDistance, 1.0f, 4.0f, off);
    p.Section(TR("Плотность", "Density"));
    changed |= p.Bar("pedden", TR("Плотность пешеходов", "People's density"), Format("%d%%", Percent(cfg.pedDensity)), cfg.pedDensity, 0.25f, 2.0f);
    changed |= p.Bar("carden", TR("Плотность машин", "Cars' density"), Format("%d%%", Percent(cfg.carDensity)), cfg.carDensity, 0.25f, 2.0f);
    p.Section(TR("Появление", "Appearance"));
    changed |= p.Bar("spawndist", TR("Дальность машин (появление и прорисовка)", "Distance of vehicles (appear and draw)"), Format("x%.2f", cfg.spawnDistance), cfg.spawnDistance, 0.75f, 1.5f);
    if (changed) flow::SaveConnectSettings();
}

void PageGraphics(sa::Page& p) {
    auto& cfg = Cfg();
    bool changed = false;
    p.Section(TR("Окна мода", "The mod's windows"));
    changed |= p.Bar("opacity", TR("Непрозрачность окон", "Window opacity"), Format("%d%%", Percent(cfg.menuOpacity)), cfg.menuOpacity, 0.25f, 1.0f);
    if (changed) flow::SaveConnectSettings();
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

void AskFor(const favorites::Row& row) {
    if (ApplyNick()) g_gamesError.clear(), opengames::Ask(row.game, Cfg().nickname, row.ProofId());
    else g_gamesError = g_formError;
}

// The notice in place of the page: formal and calm, two answers
void PageNotice(sa::Page& p) {
    const bool skins = g_notice == Notice::Skins;
    p.Title(skins ? TR("Скины других игроков", "Other players' skins") : TR("Прямое подключение", "Direct connection"));
    p.Gap(14);
    p.Note(skins ? TR("В открытых играх файлы скинов (.dff и .txd) приходят напрямую с компьютеров других пользователей. "
                      "SA:Together проверяет их структуру перед использованием, но повреждённый или изменённый файл может вызвать "
                      "закрытие игры или ошибки, когда движок игры его обрабатывает. Включая эту настройку, вы соглашаетесь "
                      "загружать их и принимаете эти риски. Её можно выключить в любой момент.",
                      "In public games, skin files (.dff and .txd) come directly from other users' computers. SA:Together checks "
                      "their structure before using them, but a damaged or modified file can cause crashes or errors when the game "
                      "engine processes it. By turning this option on, you agree to download them and accept those risks. You can "
                      "turn it off at any time.")
                 : TR("Чтобы играть в этой открытой игре, ваш компьютер подключится напрямую к хосту. Ваш IP-адрес увидит хост и, "
                      "в некоторых случаях, другие игроки. По нему можно примерно определить ваше местоположение или направить "
                      "вам нежелательный трафик. В SA:Together нет ретранслятора, который скрывает IP: если вы не хотите его "
                      "показывать, играйте только с людьми, которым доверяете.",
                      "To play this public game, your computer will connect directly to the host. Your IP address will be visible "
                      "to the host and, in some cases, to other players. It could be used to estimate your approximate location or "
                      "to send you unwanted traffic. SA:Together has no relay that hides the IP: if you prefer not to show it, play "
                      "only with people you trust."),
           sa::kText, FONT_NORMAL);
    p.Gap(24);
    if (p.Action(skins ? TR("Принять и продолжить", "Accept and continue") : TR("Продолжить с прямым подключением", "Continue with a direct connection"))) {
        if (skins) Cfg().skinPublicConsent = true, flow::SaveConnectSettings();
        else AskFor(g_noticeRow);
        LOGI("Notice: %s accepted", skins ? "the public games' skins" : "the direct connection");
        g_notice = Notice::None;
    }
    if (p.Action(skins ? TR("Отменить и оставить выключенным", "Cancel and keep it off") : TR("Отмена", "Cancel"))) g_notice = Notice::None;
}

// a line of the open games or of the favourite hosts. True: clicked
bool GameLine(sa::Page& p, const favorites::Row& row, const float (&widths)[4], float h) {
    auto& g = Gfx();
    float s = g.Scale(), lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL);
    const opengames::Game& game = row.game;
    const bool chosen = row.key == g_gamesChosen;
    if (chosen) g.Rect(p.x - 12 * s, p.y, p.w + 24 * s, h, sa::kGlow);
    const bool hover = p.Row("", true, h);
    const uint32_t c = hover || chosen ? sa::kLit : row.Listed() && game.Compatible() ? sa::kText : sa::kOff;
    std::string cells[] = {row.who.Name(), "-", "-", "-"};
    if (row.Listed()) {
        cells[1] = !game.Compatible() ? TR("Другая версия мода: ", "Mod version ") + game.modVersion  // the English one fits its narrower column
                   : game.mission.empty() ? "-" : game.mission;
        cells[2] = Format("%d/%d", game.players, game.max);
        cells[3] = game.language == "en" ? "EN" : game.language == "es" ? "ES" : "RU";
    }
    const bool idOnly = row.who.host.empty();  // longer than its column, which the mission's empty one lends
    if (idOnly) cells[1].clear();
    const float one = p.RowHeight();
    float x = p.x;
    for (int k = 0; k < 4; x += widths[k++]) {  // a stranger's name or title as long as the list lets it: inside its column
        FontId f = k == 1 ? FONT_SMALL : FONT_NORMAL;
        std::string cell = sa::Fit(cells[k], widths[k] + (k == 0 && idOnly ? widths[1] : 0.0f) - (k < 3 ? 6 * s : 0.0f), f);
        g.Text(f, x, p.y + (one - (f == FONT_SMALL ? sh : lh)) * 0.5f, cell, c, TEXT_SHADOW);
    }
    if (h > one) {  // a favourite: whether it plays, in a public or a private game (a friend's sealed announcement)
        std::string state = !row.Listed()                                  ? ""
                            : row.game.privateGame                         ? TR("В сети · Закрытая", "Online · Private")
                                                                           : TR("В сети · Открытая", "Online · Public");
        if (!row.Listed()) state = row.presence == favorites::Presence::NotSeen ? TR("Не видно", "Not visible") : TR("Состояние неизвестно", "Unknown status");
        if (row.Listed()) state += row.possible ? TR(", возможное совпадение", ", possible match") : TR(", ID подтверждён", ", ID confirmed");
        if (!row.who.serverId.empty() && row.who.serverId == identity::Own().serverId) state = std::string(TR("Вы (этот ПК) · ", "You (this PC) · ")) + state;
        else if (row.trusted) state = std::string(TR("Доверенный друг · ", "Trusted friend · ")) + state;
        g.Text(FONT_SMALL, p.x, p.y + one - 4 * s, state, row.Listed() ? sa::kItem : sa::kOff, TEXT_SHADOW);
    }
    p.y += h;
    return hover && In().State().lmbPressed;
}

const char* NoGames(bool none) {
    if (g_gamesFavorites)
        return !favorites::List().empty() ? TR("В избранном никого не нашлось.", "No favorite matches the search.")
                                          : TR("В избранном пока никого. Сохраните хоста из открытых игр.",
                                               "No favorites yet. Save a host from the public games.");
    if (!none) return TR("Под фильтры не подходит ни одна игра.", "No game matches the filters.");
    opengames::State state = opengames::Status();
    return state == opengames::State::Loading  ? TR("Загружаем список...", "Loading the list...")
           : state == opengames::State::Failed ? TR("Список не загрузился. Нет связи с сервером списка.",
                                                    "The list did not load. No connection to its server.")
                                               : TR("Открытых игр пока нет.", "No open games yet.");
}

// the open games (features/lobby), the hosts that let strangers in, and the favourite hosts looked up among them. A click
// chooses a line; its button asks the host, who answers with Y.
void PageGames(sa::Page& p) {
    auto& g = Gfx();
    float s = g.Scale(), lh = g.LineHeight(FONT_NORMAL), ch = g.LineHeight(FONT_MENU_SMALL), h = p.RowHeight();
    const bool waiting = opengames::Asked() == opengames::Answer::Waiting;
    if (NowMs() - g_gamesRefreshed > 20000 && !waiting) opengames::Refresh(), g_gamesRefreshed = NowMs();
    p.Gap(6);
    if (sa::Small(p.x + p.w, p.y, TR("Обновить", "Refresh"), false, true)) opengames::Refresh(), g_gamesRefreshed = NowMs();
    if (p.Tabs({TR("Открытые", "Public"), TR("Избранные", "Favorite hosts")}, g_gamesFavorites) >= 0)
        g_gamesFavorites = !g_gamesFavorites, g_gamesTop = 0, g_gamesChosen.clear(), g_gamesError.clear(), g_gamesInfo.clear();
    // a friend's pass from the clipboard: kept as a trusted friend, its private games shown here
    if (g_gamesFavorites && sa::Small(p.x + p.w * 0.38f + 34 * s, p.y, TR("Вставить пропуск друга", "Paste a friend's pass"))) {
        identity::Pass pass;
        g_gamesError.clear(), g_gamesInfo.clear();
        if (!identity::ParsePass(w::PasteText(), pass)) g_gamesError = TR("В буфере обмена нет пропуска друга.", "The clipboard holds no friend's pass.");
        else if (!favorites::AddPass(pass)) g_gamesError = TR("Не удалось записать избранное.", "Could not save the favorites.");
        else g_gamesInfo = Format(TR("%s теперь доверенный друг.", "%s is now a trusted friend."), (pass.host.empty() ? pass.serverId : pass.host).c_str()), opengames::Refresh();
    }

    // what to look for, all of it here: the servers are not asked again
    const float findY = p.y + (g_gamesFavorites ? 0.0f : ch + 7 * s - h * 0.5f);  // in the middle of the two at its right
    w::TextBox("find", p.x, findY, p.w * 0.38f, h, g_gamesFilter.text, 32, false, false, TR("Хост или миссия", "Host or mission"));
    if (!g_gamesFavorites) {
        std::string only = std::string(TR("Только доступные", "Only available")) + ": " + (g_gamesFilter.onlyAvailable ? TR("да", "yes") : TR("нет", "no"));
        std::string language = g_gamesFilter.language == "en" ? "EN" : g_gamesFilter.language == "es" ? "ES" : g_gamesFilter.language == "ru" ? "RU" : TR("Все", "All");
        language = std::string(TR("Язык", "Language")) + ": " + language;
        const float at = p.x + p.w * 0.38f + 34 * s;
        if (sa::Small(at, p.y, language)) g_gamesFilter.NextLanguage();
        if (sa::Small(at, p.y + ch + 14 * s, only)) g_gamesFilter.onlyAvailable = !g_gamesFilter.onlyAvailable;
    }
    p.y += (g_gamesFavorites ? h : 2 * ch + 14 * s) + 16 * s;

    // the launcher's columns: the host, its mission (the rest), the players, the language. The last two as wide as their
    // heads at least: the window's small capitals ran «ИГРОКИ» into «ЯЗЫК» in 110 px (11.12)
    const char* heads[] = {TR("Хост", "Host"), TR("Миссия", "Mission"), TR("Игроки", "Players"), TR("Язык", "Language")};
    float widths[4] = {238 * s, 0, std::max(90 * s, g.TextWidth(FONT_MENU_SMALL, heads[2]) + 14 * s),
                       std::max(50 * s, g.TextWidth(FONT_MENU_SMALL, heads[3]))};
    widths[1] = p.w - widths[0] - widths[2] - widths[3];
    float hx = p.x;
    for (int i = 0; i < 4; hx += widths[i++]) g.Text(FONT_MENU_SMALL, hx, p.y, heads[i], sa::kItem);
    p.y += ch + 8 * s;

    opengames::Status();  // takes the servers' answers
    const std::vector<opengames::Game> list = opengames::List();
    const std::vector<favorites::Row> rows =
        g_gamesFavorites ? favorites::FavoriteRows(list, opengames::Known(), g_gamesFilter) : favorites::PublicRows(list, g_gamesFilter);
    // at the bottom two lines for the request's state, over them the buttons of the line chosen
    const float statusY = p.bottom - 2 * lh, mainH = g.LineHeight(FONT_BIG) + 14 * s, actionsY = statusY - mainH - ch - 26 * s;
    if (rows.empty()) {
        p.Gap(6);
        p.Note(NoGames(list.empty()), sa::kName, FONT_NORMAL);
    }
    const float rowH = g_gamesFavorites ? h + g.LineHeight(FONT_SMALL) : h;
    const int shown = std::max(1, (int)((actionsY - 10 * s - p.y) / rowH));
    g_gamesTop = std::clamp(g_gamesTop - In().State().wheel, 0, std::max(0, (int)rows.size() - shown));
    for (int i = g_gamesTop; i < (int)rows.size() && i < g_gamesTop + shown; ++i)
        if (GameLine(p, rows[i], widths, rowH) && g_gamesChosen != rows[i].key) {
            g_gamesChosen = rows[i].key;
            g_gamesError.clear();
            if (!waiting) opengames::Forget();  // the answer of another host
        }

    const favorites::Row* row = favorites::Find(rows, g_gamesChosen);
    if (row) {
        sa::Page act = p;
        const char* ask = TR("Попроситься", "Ask to join");
        act.y = actionsY, act.w = g.TextWidth(FONT_BIG, ask) + 56 * s;
        if (act.Main(ask, row->CanAsk() && !waiting)) {
            // a public game's host gets our address: told first, unless it is a trusted friend's
            if (!row->game.privateGame && !row->trusted) g_notice = Notice::Ip, g_noticeRow = *row;
            else AskFor(*row);
        }
        float side = p.x;
        const float sy = actionsY + mainH + 12 * s;
        auto small = [&](const char* label) {
            bool hit = sa::Small(side, sy, label);
            side += g.TextWidth(FONT_MENU_SMALL, label) + 34 * s;
            return hit;
        };
        bool ok = true;
        const std::string id = row->possible ? "" : row->favorite ? row->who.serverId : row->game.ServerId();
        // Removing and blocking drop the friend's pass too: the first click tells what happens, the second does it
        const uint64_t now = NowMs();
        auto twice = [&](const char* label, const char* act, const std::string& told) {
            const std::string key = std::string(act) + "\n" + row->key;
            const bool armed = g_armedAct == key && now - g_armedMs < 4000;
            if (!small(armed ? TR("Нажмите ещё раз", "Click again") : label)) return false;
            if (armed) return g_armedAct.clear(), true;
            g_armedAct = key, g_armedMs = now, g_gamesInfo = told, g_gamesError.clear();
            return false;
        };
        const std::string name = row->who.Name();
        if (row->favorite) {
            if (twice(TR("Убрать", "Remove"), "remove",
                      Format(TR("Нажмите ещё раз, чтобы убрать %s из избранного вместе с пропуском друга.",
                                "Click again to remove %s from your favorites, with the friend's pass."), name.c_str()))) {
                ok = favorites::Remove(row->who);
                g_gamesInfo.clear(), g_gamesChosen.clear();
            }
            // kept by the nickname alone, and this host has an id: from now on it is known by that
            if (row->CanTakeId() && small(TR("Сохранить его ID", "Save its ID"))) ok = favorites::Add(row->who.host, row->game.ServerId());
            if (!id.empty() && small(row->trusted ? TR("Не доверять", "Remove trust") : TR("Доверять", "Trust")))
                ok = favorites::SetTrusted(id, row->who.host, !row->trusted);
        } else if (favorites::CanKeep(row->who.host) && small(TR("В избранное", "Save to favorites"))) {
            ok = favorites::Add(row->who.host, row->who.serverId);
        }
        if (!id.empty() && id != identity::Own().serverId &&
            twice(TR("Заблокировать", "Block"), "block",
                  Format(TR("Нажмите ещё раз, чтобы заблокировать %s: его игры и заявки будут скрыты, а сам он уйдёт из избранного вместе с пропуском.",
                            "Click again to block %s: their games and requests will be hidden, and they leave your favorites with the pass."), name.c_str()))) {
            ok = favorites::Block(id, row->who.host);
            if (ok) g_gamesInfo = Format(TR("%s заблокирован: его игры и заявки не видны.", "%s is blocked: its games and requests are hidden."), row->who.Name().c_str());
            g_gamesChosen.clear();
        }
        if (!ok) g_gamesError = TR("Не удалось записать избранное.", "Could not save the favorites.");
    }

    // the request's state: the host's yes starts the join at once
    p.y = statusY;
    std::string host = opengames::AskedHost();
    if (!g_gamesError.empty() && opengames::Asked() != opengames::Answer::Yes) return p.Error(g_gamesError);
    if (!g_gamesInfo.empty() && opengames::Asked() == opengames::Answer::None) return p.Note(g_gamesInfo, sa::kLit, FONT_NORMAL);
    switch (opengames::Asked()) {
        case opengames::Answer::None:
            if (row && row->Full()) p.Note(TR("В этой игре нет мест.", "This game is full."));
            else if (row && row->presence == favorites::Presence::NotSeen)
                p.Note(TR("Возможно, хост играет без списка или не в игре.", "The host may be playing privately, or not playing."));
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
        case opengames::Answer::NotProven:
            p.Error(Format(TR("%s не подтвердил свой ID хоста. Подключение отменено.", "%s could not prove the host ID. The game was not joined."), host.c_str()));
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
        if (!g_slotsTime || NowMs() - g_slotsTime > 3000) RefreshSlots();
        if (int d = p.Choice(TR("Сохранение", "Save"), g_slots[g_slotIndex].title, !g_slots[g_slotIndex].exists))
            g_slotIndex = (g_slotIndex + d + (int)g_slots.size()) % (int)g_slots.size();
        if (g_slots[g_slotIndex].exists) hostSlot = g_slots[g_slotIndex].slot;
    }
    if (int d = p.Choice(TR("Игроков", "Players"), std::to_string(cfg.maxPlayers)))
        cfg.maxPlayers = 2 + (cfg.maxPlayers - 2 + d + proto::kMaxPlayers - 1) % (proto::kMaxPlayers - 1);
    p.Hint(TR("От 2 до 8. Больше 4 могут войти только игроки с SA:Together 2.1.0 и новее.",
              "2 to 8. Past 4 only players with SA:Together 2.1.0 or later get in."));

    const char *yes = TR("да", "yes"), *no = TR("нет", "no"), *allowed = TR("разрешены", "allowed"), *banned = TR("запрещены", "not allowed");
    // in place of 2.0.4's "Any vehicle can be called": that and the Mod Menu, for everyone, in story missions too
    p.Switch(TR("Режим Freeroam", "Freeroam mode"), cfg.freeroam, yes, no);
    p.Hint(TR("Мод-меню у всех игроков, и в миссиях истории: транспорт, рампы, телепорт, оружие, статистика, читы.",
              "The Mod Menu for every player, in story missions too: vehicles, ramps, teleport, weapons, stats, cheats."));
    // the list of open games (features/lobby): strangers ask, the host lets them in with Y
    p.Switch(TR("В списке игр", "In the games list"), cfg.lobbyPublic, yes, no);
    p.Hint(TR("Игру увидят все. Войдёт только тот, кого вы примете.", "Everybody sees the game. Only those you let in join."));

    if (!g_hostMore) HostIdRow(p);  // unfolded, the page has no room

    // the rest, folded; a password set there is told on its row
    p.Gap(6);
    p.Fold(TR("Дополнительно", "Advanced options"), g_password.empty() || g_hostMore ? "" : TR("пароль задан", "password set"), g_hostMore);
    if (g_hostMore) {
        enter |= PasswordAndPort(p);
        p.Hint(TR("Без пароля войдёт любой, у кого есть код.", "Without a password anyone with the code gets in."));
        bool sameMods = cfg.modCheck == 2;
        if (p.Switch(TR("Только с моими модами", "My mods are required"), sameMods, yes, no)) cfg.modCheck = sameMods ? 2 : 1;
        // the host decides for the whole game; saved with the other settings when the server starts
        p.Section(TR("Правила", "Rules"));
        p.Switch(TR("Урон по напарнику", "Friendly fire"), cfg.friendlyFire, yes, no);
        p.Switch(TR("Общая жизнь", "Shared life"), cfg.sharedLife, yes, no);
        p.Hint(TR("Если напарник погибнет, сюжетная миссия хоста провалится.", "If a partner dies, the host's story mission fails."));
        p.Switch(TR("/tp, /tphere и /goto напарников", "Partners' /tp, /tphere and /goto"), cfg.partnerTeleport, allowed, banned);
        p.Switch(TR("Чит-коды", "Cheat codes"), cfg.partnerCheats, allowed, banned);
        p.Hint(TR("Запрет действует и на вас.", "The ban holds for you too."));
    }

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

// another player's call, whose place in the middle of the screen this window takes: over it, with its answers
void Banner(float x, float bottom, float width) {
    Call call = PendingCall();
    if (!call.answers) return;
    auto& g = Gfx();
    float s = g.Scale(), pad = 28 * s, mh = g.LineHeight(FONT_MENU), h = mh + g.LineHeight(FONT_SMALL) + 26 * s, y = bottom - h;
    g.Rect(x, y, width, h, w::Background(sa::kSheet));
    g.Rect(x, bottom - 2 * s, width, 2 * s, sa::kLit);
    float right = x + width - pad;
    for (int no = call.answers - 1; no >= 0; --no) {  // from the right
        const char* label = no ? TR("нет", "no") : TR("да", "yes");
        float tw = g.TextWidth(FONT_MENU, label);
        if (sa::Item(right - tw, y, tw, h, label, false)) AnswerCall(!no);
        right -= tw + 56 * s;
    }
    FontId font = FONT_MENU;
    std::string text = sa::Fit(call.text, right - x - pad, font);
    g.Text(font, x + pad, y + 10 * s, text, sa::kLit, TEXT_SHADOW);
    g.Text(FONT_SMALL, x + pad, y + 14 * s + mh, call.hint, sa::kName, TEXT_SHADOW);
}
}  // namespace

void RenderConnectMenu() {
    // our aircraft landed where they are kept: the window by itself, its buttons put it away or open the workshop
    if (cars::OpenWindow() && !g_visible && GameTabs() && !In().KeyboardCaptured() && !game::cam::WideScreenOn())
        SetConnectMenuVisible(true), ShowView(MenuTab::Vehicles, true);
    if (!g_visible) return;
    if (g_view != MenuTab::Home && !GameTabs()) return SetConnectMenuVisible(false);
    if (!g_captured) {
        In().SetKeyboardCapture(true);
        In().SetMouseCapture(true);
        g_captured = true;
        In().State().keyDowns.clear();  // older than the window: the key that opened it, the Enter of the chat's /anims
        In().State().chars.clear();
    }
    auto& g = Gfx();
    float s = g.Scale();
    bool online = Net().Online(), play = GameTabs();
    auto phase = flow::GetPhase();
    bool busy = phase == flow::Phase::StartingServer || phase == flow::Phase::Connecting ||
                phase == flow::Phase::WaitingWorld || phase == flow::Phase::LoadingWorld || phase == flow::Phase::Reconnecting;
    if ((online || busy) && g_tab == TAB_GAMES) g_tab = TAB_JOIN, opengames::Forget();  // a join that came another way (Steam)

    // the column at the left, as wide as the widest it can hold: the page keeps its place while the items change
    const char* tabs[TAB_COUNT] = {TR("Подключиться", "Join a game"), TR("Создать игру", "Host a game"), TR("Открытые игры", "Open games")};
    const std::pair<const char*, MenuTab> views[] = {{TR("Скины", "Skins"), MenuTab::Skins}, {TR("Анимации", "Animations"), MenuTab::Anims},
                                                     {TR("Транспорт", "Vehicles"), MenuTab::Vehicles}};
    const char* parts[] = {TR("Клавиши", "Keys"), TR("Голос", "Voice"), TR("Игра", "Game"), TR("Графика", "Graphics"), TR("Эксперименты", "Experimental")};
    const char *session = TR("Сеанс", "Session"), *players = TR("Игроки", "Players"), *leave = TR("Отключиться", "Disconnect"),
               *alone = TR("Одиночная игра", "Single player");
    float column = 0;
    for (const char* t : {tabs[0], tabs[1], tabs[2], views[0].first, views[1].first, views[2].first, parts[0], parts[1], parts[2], parts[3], parts[4],
                          session, players, leave, alone})
        column = std::max(column, g.TextWidth(FONT_MENU, t));

    // the players and the game's tabs need more room than the forms of the main menu
    float edge = 64 * s, gap = 56 * s, wide = online || InPlay() ? 1080 * s : 720 * s;
    float W = std::min(edge + column + gap + wide + edge, g.Width() - 24 * s), H = 820 * s;
    float x = (g.Width() - W) * 0.5f, y = (g.Height() - H) * 0.5f, right = x + W - edge;
    g.Rect(0, 0, g.Width(), g.Height(), w::Background(0x99000000));
    g.Rect(x, y, W, H, w::Background(sa::kSheet));
    sa::Look look;
    w::BeginFrame();
    Banner(x, y - 12 * s, W);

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
            if (g_slotsTime) RefreshSlots();
        }
        lx -= g.TextWidth(FONT_MENU_SMALL, label) + 24 * s;
    }

    // ---- the column: the session or the ways into one, the game's tabs, the settings under them, the way out at the bottom
    float ih = g.LineHeight(FONT_MENU) + 14 * s, cx = x + edge, top = y + 124 * s, cy = top, bottom = y + H - 40 * s;
    bool home = g_settings < 0 && g_view == MenuTab::Home;
    if (online || busy) {
        if (sa::Item(cx, cy, column, ih, online ? players : session, home) && !home) g_settings = g_capture = -1, ShowView(MenuTab::Home);
        cy += ih;
    } else {
        for (int t = 0; t < TAB_COUNT; ++t, cy += ih)
            if (sa::Item(cx, cy, column, ih, tabs[t], home && g_tab == t) && (!home || g_tab != t || LinkAsked())) OpenTab(t);
    }
    if (InPlay())
        for (auto [label, tab] : views) {
            bool open = g_settings < 0 && g_view == tab;
            if (sa::Item(cx, cy, column, ih, label, open, play) && !open) ShowView(tab);
            cy += ih;
        }
    cy += 22 * s;
    g.Text(FONT_MENU_SMALL, cx, cy, TR("Настройки", "Settings"), sa::kQuiet);
    cy += g.LineHeight(FONT_MENU_SMALL) + 4 * s;
    for (int i = 0; i < 5; ++i, cy += ih)
        if (sa::Item(cx, cy, column, ih, parts[i], g_settings == i) && g_settings != i) {
            if (g_tab == TAB_GAMES) OpenTab(TAB_JOIN);  // a request goes with its page
            ShowView(MenuTab::Home);
            g_settings = i, g_capture = -1;
            VoiceAskDevices();
        }
    bool closed = sa::Item(cx, bottom - ih, column, ih, online || busy || InPlay() ? TR("Закрыть", "Close") : alone, false);
    if ((online || busy) && sa::Item(cx, bottom - 2 * ih, column, ih, online ? leave : TR("Отмена", "Cancel"), false)) flow::Leave();

    // ---- the page, its first row level with the column's first item
    float px = cx + column + gap, py = top + (ih - g.LineHeight(FONT_NORMAL) - 10 * s) * 0.5f;
    sa::Page page{px, py, right - px, bottom, py};
    if (!g_viewWhy.empty() && (g_viewWhy = WhyNot(g_view)).empty()) ShowView(g_view);  // it can be used again
    bool form = g_settings >= 0 || (g_view == MenuTab::Home && !online && (busy || g_tab != TAB_GAMES || LinkAsked()));
    if (form) page.w = std::min(page.w, 800 * s);  // a value too far from its name is hard to follow
    if (g_notice != Notice::None) PageNotice(page);
    else if (g_settings == 0) PageKeys(page);
    else if (g_settings == 1) PageVoice(page);
    else if (g_settings == 2) PageGame(page);
    else if (g_settings == 3) PageGraphics(page);
    else if (g_settings == 4) PageExperimental(page);
    else if (!g_viewWhy.empty()) page.Note(g_viewWhy, sa::kName, FONT_NORMAL);
    else if (g_view == MenuTab::Skins) RenderSkinsView(page);
    else if (g_view == MenuTab::Anims) RenderAnimsView(page);
    else if (g_view == MenuTab::Vehicles) RenderVehiclesView(page);
    else if (online) RenderPlayersView(page);
    else if (busy) PageBusy(page, phase);
    else if (g_tab == TAB_GAMES && LinkAsked()) PageLink(page);
    else if (g_tab == TAB_GAMES) PageGames(page);
    else if (g_tab == TAB_HOST) PageHost(page);
    else PageJoin(page);

    if (!page.hint.empty()) {  // what the row under the mouse does, in one line at the bottom
        FontId font = FONT_SMALL;
        std::string hint = sa::Fit(page.hint, right - px, font);
        g.Text(font, px, bottom + 8 * s, hint, sa::kName, TEXT_SHADOW);
    }
    if (closed) SetConnectMenuVisible(false);
    w::EndFrame();
    w::DrawCursor();
    // Esc closes even when a text box is focused (handled in OnKeyDown)
}

}  // namespace coop::ui
