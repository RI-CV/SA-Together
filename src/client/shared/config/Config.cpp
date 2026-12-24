#include "shared/config/Config.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>

#include "common/api/protocol/Protocol.h"
#include "common/config/coop-ini/DefaultIni.h"
#include "common/config/version/Version.h"
#include "common/lib/ini/Ini.h"
#include "common/lib/secret/Secret.h"
#include "common/lib/util/Util.h"

namespace coop {

ClientConfig& Cfg() {
    static ClientConfig cfg;
    return cfg;
}

bool ClientConfig::Load(const std::wstring& coopDirectory) {
    coopDir = coopDirectory;
    gameDir = ModuleDir(nullptr);
    iniPath = coopDir + L"coop.ini";
    // SATOGETHER_CONFIG=<file> (environment) selects another config: several game copies on one PC,
    // test setups. The command line is avoided because modloader chokes on unknown arguments.
    wchar_t env[MAX_PATH];
    DWORD envLen = GetEnvironmentVariableW(L"SATOGETHER_CONFIG", env, MAX_PATH);
    bool absolute = envLen > 1 && (env[1] == L':' || (env[0] == L'\\' && env[1] == L'\\'));  // tests keep theirs aside
    if (envLen > 0 && envLen < MAX_PATH) iniPath = absolute ? std::wstring(env) : coopDir + env;
    int argc = 0;
    if (wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i + 1 < argc; ++i)
            if (_wcsicmp(argv[i], L"-coopcfg") == 0) iniPath = coopDir + argv[i + 1];
        LocalFree(argv);
    }
    Ini ini;
    if (!ini.Load(iniPath)) return false;
    bool dropped = coopini::DropOldTabKeys(ini), moved = coopini::MoveSpawnerToFreeroam(ini);  // both, each time
    if (dropped || moved) ini.Save(iniPath);

    nickname = SanitizeNickname(ini.Get("player", "name", nickname));
    if (nickname.size() < 2) nickname = "Player";
    std::string lang = ToLower(ini.Get("player", "language", "ru"));  // configs made before the switch were Russian
    language = lang == "en" ? ENGLISH : lang == "es" ? SPANISH : RUSSIAN;
    skin = ini.Get("player", "skin", skin);
    favouriteSkins = ini.Get("player", "favourite_skins", "");

    skinShare = ToLower(ini.Get("skins", "share", "worn")) != "off";

    autoConnect = ini.GetBool("connect", "auto_connect", autoConnect);
    host = ini.Get("connect", "host", host);
    port = ini.GetInt("connect", "port", kDefaultPort);
    // sealed for this Windows user (2.0.3); a plain one of an older version is sealed at once, one of another PC is dropped
    std::string stored = ini.Get("connect", "password", ""), storedLast = ini.Get("connect", "last_password", "");
    bool reseal = false;
    for (auto [from, to] : {std::pair{&stored, &password}, std::pair{&storedLast, &lastPassword}}) {
        secret::Read r = secret::Reveal(*from, *to);
        if (r == secret::Read::Plain && !to->empty()) ini.Set("connect", from == &stored ? "password" : "last_password", secret::Protect(*to)), reseal = true;
        if (r == secret::Read::Failed) ini.Set("connect", from == &stored ? "password" : "last_password", ""), reseal = true;
    }
    if (reseal) ini.Save(iniPath);
    wantsHost = ToLower(ini.Get("connect", "mode", "join")) == "host";
    loadSlot = ini.GetInt("connect", "load_slot", 0);
    friendlyFire = ini.GetBool("connect", "friendly_fire", friendlyFire);
    partnerTeleport = ini.GetBool("connect", "partner_teleport", partnerTeleport);
    sharedLife = ini.GetBool("connect", "shared_life", sharedLife);
    partnerCheats = ini.GetBool("connect", "partner_cheats", partnerCheats);
    freeroam = ini.GetBool("connect", "freeroam", freeroam);
    reconnect = ini.GetBool("connect", "reconnect", reconnect);
    modCheck = std::clamp(ini.GetInt("connect", "mod_check", modCheck), 0, 2);
    maxPlayers = std::clamp(ini.GetInt("connect", "max_players", maxPlayers), 2, proto::kMaxPlayers);
    lastHost = ini.Get("connect", "last_host", "");
    lastJoin = ini.Get("connect", "last_join", "");
    lastPort = ini.GetInt("connect", "last_port", kDefaultPort);
    lobbyPublic = ini.GetBool("lobby", "public", lobbyPublic);
    directFriends = ini.GetBool("lobby", "direct_friends", directFriends);
    publicSession = ini.GetBool("connect", "from_list", publicSession);
    skinPublicConsent = ini.GetBool("skins", "public", skinPublicConsent);

    windowed = ini.GetBool("game", "windowed", windowed);
    windowedStrict = ini.GetBool("game", "windowed_strict", windowedStrict);
    windowX = ini.GetInt("game", "window_x", windowX);
    windowY = ini.GetInt("game", "window_y", windowY);
    width = ini.GetInt("game", "width", 0);
    height = ini.GetInt("game", "height", 0);
    borderless = ini.GetBool("game", "borderless", borderless);
    windowTitle = ini.Get("game", "window_title", "");
    multiInstance = ini.GetBool("game", "multi_instance", multiInstance);
    runInBackground = ini.GetBool("game", "run_in_background", runInBackground);
    streamCache = ini.GetBool("game", "stream_cache", streamCache);
    noPauseMenu = ini.GetBool("game", "no_pause_menu", noPauseMenu);
    userDir = ini.Get("game", "user_dir", "");
    skipIntro = ini.GetBool("game", "skip_intro", skipIntro);
    partnerBlip = ini.GetBool("game", "partner_blip", partnerBlip);
    markColour = ini.Get("game", "mark_colour", "");
    partnerArrow = ini.GetBool("game", "partner_arrow", partnerArrow);
    nameTags = ini.GetBool("game", "name_tags", nameTags);
    gps = ini.GetBool("game", "gps", gps);
    livingWorld = std::clamp(ini.GetInt("game", "living_world", livingWorld), 0, 3);
    voice = ini.Get("game", "voice", voice);
    partyHud = ini.GetBool("game", "party_hud", partyHud);
    partnerCars = ini.GetBool("game", "partner_vehicles", partnerCars);
    menuOpacity = ini.GetFloat("game", "menu_opacity", menuOpacity);
    menuOpacity = menuOpacity >= 0.25f ? std::min(menuOpacity, 1.0f) : 0.25f;  // a NaN too
    project2dfx = ini.GetBool("game", "project2dfx_enabled", project2dfx);
    for (auto [key, value] : {std::pair{"project2dfx_draw_distance", &project2dfxDrawDistance},
                              std::pair{"project2dfx_corona_distance", &project2dfxCoronaDistance}}) {
        *value = ini.GetFloat("game", key, *value);
        *value = *value >= 1.0f ? std::min(*value, 4.0f) : 1.0f;  // a NaN too
    }

    spawnDistance = ini.GetFloat("game", "spawn_distance", spawnDistance);
    spawnDistance = spawnDistance >= 0.75f ? std::min(spawnDistance, 1.5f) : 0.75f;  // a NaN too
    for (auto [key, value] : {std::pair{"ped_density", &pedDensity}, std::pair{"car_density", &carDensity}}) {
        *value = ini.GetFloat("game", key, *value);
        *value = *value >= 0.25f ? std::min(*value, 2.0f) : 0.25f;  // a NaN too
    }

    voiceEnabled = ini.GetBool("voice", "enabled", voiceEnabled);
    voiceKey = ini.GetInt("voice", "push_to_talk_key", voiceKey);
    voiceAlwaysOn = ini.GetBool("voice", "always_on", voiceAlwaysOn);
    voiceToggle = ini.GetBool("voice", "toggle", voiceToggle);
    voiceVolume = ini.GetFloat("voice", "volume", voiceVolume);
    micGain = ini.GetFloat("voice", "mic_gain", micGain);
    // a number since #155 (2: past 60 m or in another interior nobody is heard); a word as GetBool reads it is 1 or 0
    if (!ini.Get("voice", "proximity", "").empty())
        voiceProximity = ini.GetBool("voice", "proximity", false) ? 1 : std::clamp(ini.GetInt("voice", "proximity", 0), 0, 2);
    micDevice = ini.GetInt("voice", "mic_device", micDevice);
    discordStatus = ini.GetBool("discord", "enabled", discordStatus);
    steamWay = ini.GetBool("steam", "enabled", steamWay);
    steamOverlay = ini.GetBool("steam", "overlay", steamOverlay);
    speakerDevice = ini.GetInt("voice", "speaker_device", speakerDevice);
    micName = ini.Get("voice", "microphone", "");
    speakerName = ini.Get("voice", "speakers", "");

    chatKey = ini.GetInt("keys", "chat", chatKey);
    passengerKey = ini.GetInt("keys", "enter_as_passenger", passengerKey);
    playerListKey = ini.GetInt("keys", "player_list", playerListKey);
    skinsKey = ini.GetInt("keys", "skins", skinsKey);
    vehiclesKey = ini.GetInt("keys", "vehicles", vehiclesKey);
    wheelKey = ini.GetInt("keys", "emote_wheel", wheelKey);
    animsKey = ini.GetInt("keys", "anims", animsKey);
    modMenuKey = ini.GetInt("keys", "mod_menu", modMenuKey);
    rampKey = ini.GetInt("keys", "ramp", rampKey);
    rampKeyOn = ini.GetBool("freeroam", "ramp_key_enabled", rampKeyOn);
    rampCooldown = std::clamp(ini.GetInt("freeroam", "ramp_cooldown", rampCooldown), 1, 30);
    rampLifetime = std::clamp(ini.GetInt("freeroam", "ramp_lifetime", rampLifetime), 10, 300);
    rampModel = std::max(ini.GetInt("freeroam", "ramp_model", rampModel), 0);  // past the list: its first (ModMenu)
    for (size_t i = 0; i < wheel.size(); ++i) wheel[i] = ini.GetInt("wheel", "slot" + std::to_string(i + 1), wheel[i]);

    debugOverlay = ini.GetBool("debug", "overlay", debugOverlay);
    cleanScreen = ini.GetBool("debug", "clean_screen", cleanScreen);
    verboseLog = ini.GetBool("debug", "verbose_log", verboseLog);
    forceRelay = ini.GetBool("debug", "force_relay", forceRelay);
    firewallPrompt = ini.GetBool("debug", "firewall_prompt", firewallPrompt);
    serverData = ini.Get("debug", "server_data", serverData);
    while (!serverData.empty() && (serverData.back() == '\\' || serverData.back() == '/')) serverData.pop_back();
    if (serverData.empty()) serverData = "server-data";  // a trailing backslash would escape the quote around it
    return true;
}

}  // namespace coop
