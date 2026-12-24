#pragma once
#include <array>
#include <map>
#include <string>

namespace coop {

// Client settings, coop\coop.ini (written by the launcher, editable by hand).
enum Language : uint8_t { RUSSIAN, ENGLISH, SPANISH };

struct ClientConfig {
    // [player]
    std::string nickname = "Player";
    Language language = RUSSIAN;      // ru, en or es: the interface's
    std::string skin;                 // worn instead of CJ (features/skins): a model's number or an own skin's file, empty: CJ

    std::string favouriteSkins;       // the F4 window's favourites, as skin above, with | between them

    // [skins]
    bool skinShare = true;            // the own skins the other players wear are downloaded for the session, and ours given
    // [skins] public: in a public game (listed, or joined from the list) the others' skins come only once the player
    // accepted the notice of F9 (2.0.3): their files come straight from strangers
    bool skinPublicConsent = false;

    // [connect]
    bool autoConnect = false;  // the F9 menu by default; launchers and test setups switch it on
    std::string host = "127.0.0.1";
    int port = 7788;
    std::string password;
    bool wantsHost = false;   // started from "Create server" in the launcher
    int loadSlot = 0;         // host: save slot (1..8) to load automatically, -1 a new game, 0 = choose in the menu
    bool friendlyFire = false;  // host: the players can hurt each other
    bool partnerTeleport = true;  // host: the partners may use /tp and /tphere
    bool sharedLife = false;      // host: a partner's death fails the host's story mission
    bool partnerCheats = true;    // host: cheat codes work (0 bans everyone's, the host's too)
    // host: the Freeroam mode (2.1.0, in place of 2.0.4's vehicle_spawner): the Mod Menu for every player, also in a story
    // mission, and any vehicle called (the F5 window)
    bool freeroam = false;
    int modCheck = 2;             // host: a partner without our modloader vehicles and textures 2: does not get in, 1: is
                                  // told what it lacks, 0: no check
    bool reconnect = true;        // a lost connection: the game gets back in by itself
    int maxPlayers = 2;           // host: how many play, 2 to 8 (proto::kMaxPlayers; past 4 only games of 2.1.0 and later join)
    bool lobbyPublic = false;     // host: [lobby] public, the game is in the launcher's list of open games (features/lobby)
    bool directFriends = false;   // host: [lobby] direct_friends, a trusted friend's request is let in without a question
    bool publicSession = false;   // partner: [connect] from_list, this game was joined from the public list
    // partner: the last game it got into (F9's «Вернуться»): the host's name and what the join took. Apart from host and
    // password, which every attempt writes, a code typed wrong among them
    std::string lastHost, lastJoin, lastPassword;
    int lastPort = 7788;

    // [game]
    bool windowed = false;
    bool windowedStrict = false;      // test setups: quit at once if windowed mode could not be applied
    int windowX = -1, windowY = -1;   // -1 = centre
    int width = 0, height = 0;        // 0 = use the game's video mode
    bool borderless = false;          // windowed without a frame, up to the whole screen (a fullscreen look)
    std::string windowTitle;          // the window's caption (empty: the game's): tells two copies apart to a recorder
    bool multiInstance = false;       // allow several game copies (testing)
    bool runInBackground = true;      // keep simulating when the window is not focused
    bool streamCache = true;          // the game's files read through Windows' cache (off: past it, as the game does)
    bool noPauseMenu = true;          // the world keeps running while the pause menu is open
    std::string userDir;              // custom "GTA San Andreas User Files" directory (empty = auto)
    bool skipIntro = true;
    bool partnerBlip = true;          // the other players' marks on the radar and the map
    std::string markColour;           // our own mark's colour there, as the other players see it: white, red, green,
                                      // blue, yellow or RRGGBB (empty: the allies' blue)
    bool partnerCars = true;          // the other players' personal vehicles on the radar and the map
    bool partnerArrow = true;         // ...drawn as an arrow turned with their heading, as the game draws its player
    bool nameTags = true;             // their names, health and armour over their heads (off for a blind shoot-out)
    bool partyHud = true;             // the other players' health and armour in a panel at the left edge
    bool gps = true;                  // the road route to the map target on the radar while driving
    std::string voice = "skin";       // our player's voice (Players::ApplyOurVoice): "skin", "cj" or a game voice of Players::Voices
    int livingWorld = 2;              // ambient life of the random people (features/living-world): 0 off, 1 low, 2 medium, 3 high

    float menuOpacity = 1.0f;         // how solid the mod's windows are: 0.25 to 1, the background only
    bool project2dfx = false;         // features/project2dfx (Experimental in F9): the distant lights at night and the longer view; off until asked
    float pedDensity = 1.0f, carDensity = 1.0f;  // Experimental: 0.25 to 2, our taste on top of the people's and the cars' density
    float spawnDistance = 1.0f;  // Experimental: 0.75 to 1.5, how far the cars and the people appear (features/spawn-distance), 1 the game's
    float project2dfxDrawDistance = 2.0f;    // 1 to 4: the view's length (objects' distance and far clip), 1 the game's
    float project2dfxCoronaDistance = 2.5f;  // 1 to 4: how far the distant lights are seen, 2.5 Project2DFX's own

    // [voice]
    bool voiceEnabled = true;
    int voiceKey = 0x42;              // VK_B, push to talk
    bool voiceAlwaysOn = false;
    bool voiceToggle = false;         // a press of the key turns the microphone on, the next one off
    float voiceVolume = 1.0f;
    float micGain = 1.0f;
    int voiceProximity = 1;           // 0 one volume, 1 fades with distance to a floor, 2 silent past 60 m or in another interior
    int micDevice = -1;               // WAVE_MAPPER
    int speakerDevice = -1;
    std::string micName, speakerName;  // the devices chosen in the F9 window, by name (a number moves when one is plugged in);
                                       // empty: the numbers above

    // [discord]
    bool discordStatus = true;        // enabled: the player's status in Discord (features/discord, off without an application)
    // [steam]
    bool steamWay = true;             // enabled: invites and joins through Steam as Spacewar (features/steam-join)
    bool steamOverlay = true;         // overlay: Steam's overlay in the game; off by itself after a start it did not live

    // [keys]: 0 is no key. The four of the F9 window's tabs have none until the player gives them one
    int chatKey = 0x54;               // T
    int passengerKey = 0x47;          // G
    int playerListKey = 0;            // F9 on the players
    int skinsKey = 0;                 // on the skins

    int vehiclesKey = 0;              // on the vehicles
    int wheelKey = 0x79;              // F10: the emote wheel
    int animsKey = 0;                 // on the animations
    int modMenuKey = 0x75;            // F6: the Mod Menu of the Freeroam mode (widgets/mod-menu)
    int rampKey = 0x4A;               // J: a ramp ahead of our vehicle, the Freeroam mode's too
    bool rampKeyOn = true;            // the ramp key works (the Mod Menu's ramps page has the switch)
    // Any key above may be a side button of the mouse, VK_XBUTTON1 (back) or VK_XBUTTON2 (forward): Input::FeedSideButtons

    // [freeroam]: the player's own choices in the Mod Menu
    int rampCooldown = 3;             // seconds from one ramp to the next, 1 to 30
    int rampLifetime = 30;            // seconds a ramp stays before it goes by itself, 10 to 300
    int rampModel = 0;                // which ramp (freeroam::kRamps)

    // [wheel]
    std::array<int, 8> wheel{1, 6, 14, 11, 10, 18, 2, 301};  // slot1-slot8: the emotes' numbers (/anims), clockwise from the top

    // [debug]
    bool debugOverlay = false;
    bool cleanScreen = false;         // the mod draws nothing over the game (chat, names, menus): video recording
    bool verboseLog = false;
    bool forceRelay = false;          // invite codes: skip the direct attempt (relay tests)
    bool firewallPrompt = true;       // hosting: ask Windows to let the server through its firewall (off in test setups)
    std::string serverData = "server-data";  // the hosted server's folder in coop\ (test setups keep theirs apart)

    std::wstring coopDir;             // directory with coop.dll (…\coop\)
    std::wstring gameDir;             // directory with gta_sa.exe
    std::wstring iniPath;

    bool Load(const std::wstring& coopDirectory);
};

ClientConfig& Cfg();

// the Spanish of an English text of the interface, the text itself when there is none
const char* Spanish(const char* en) __attribute__((format_arg(1)));
const wchar_t* Spanish(const wchar_t* en);
// a text of the server's, sent in Russian and English (en empty: one for all), in the interface's language
std::string ServerText(const std::string& ru, const std::string& en);

}  // namespace coop

// A text of the interface in Russian and English, where it is used: TR("Подключиться", "Connect"). The Spanish one is in
// Spanish.cpp, by the English.
#define TR(ru, en) (::coop::Cfg().language == ::coop::RUSSIAN ? (ru) : ::coop::Cfg().language == ::coop::ENGLISH ? (en) : ::coop::Spanish(en))
