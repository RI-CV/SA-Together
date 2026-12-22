#include "common/api/lobby/Favorites.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <functional>

#include "common/lib/ini/Ini.h"
#include "common/lib/log/Log.h"
#include "common/lib/secret/Secret.h"
#include "common/lib/shared-data/SharedData.h"
#include "common/lib/util/Util.h"

namespace coop::favorites {

namespace {

constexpr const char *kHost = "apodo_host", *kServerId = "server_id", *kSection = "favorito_", *kTrusted = "confianza", *kPass = "pase";
constexpr const char* kBlockedSection = "bloqueados";

std::wstring Path() {
    static const std::wstring folder = shared_data::Folder(), path = folder.empty() ? L"" : folder + L"favorites.ini";
    return path;
}

// an entry with neither a server_id nor a nickname a host can have is passed over and stays in the file
bool Read(const Ini& ini, const std::string& section, Favorite& out) {
    out.host = ini.Get(section, kHost);
    out.serverId = identity::ParseServerId(ini.Get(section, kServerId));
    if (!CanKeep(out.host)) out.host.clear();
    out.trusted = !out.serverId.empty() && ini.GetBool(section, kTrusted);
    out.pass.clear();
    // a pass sealed on another PC opens nothing here: the friend stays, its private games do not show until it is pasted again
    if (!out.serverId.empty() && secret::Reveal(ini.Get(section, kPass), out.pass) == secret::Read::Failed) out.pass.clear();
    if (out.pass.size() != 2 * identity::kTrustLen || out.pass.find_first_not_of("0123456789abcdef") != std::string::npos) out.pass.clear();
    return section.rfind(kSection, 0) == 0 && !out.Name().empty();
}

std::wstring BlockedPath() {
    static const std::wstring folder = shared_data::Folder(), path = folder.empty() ? L"" : folder + L"bloqueados.ini";
    return path;
}

// False when the file is there and cannot be read (another program holds it): it must not be taken for an empty one
bool Load(const std::wstring& path, Ini& ini) {
    for (int i = 0; i < 5; ++i) {
        if (ini.Load(path) || !FileExists(path)) return true;
        Sleep(20);
    }
    return false;
}

std::vector<Favorite> g_list;
std::vector<BlockedOne> g_blocked;
std::atomic<bool> g_blockedRead{false};
uint64_t g_blockedChecked = 0;
FILETIME g_time{};
std::atomic<bool> g_read{false};  // Learn has a thread of its own
uint64_t g_checked = 0;

bool Change(const std::function<bool(Ini&)>& change, const std::wstring& path = Path()) {
    if (path.empty()) return false;
    shared_data::Lock lock(L"Local\\SA-Together-favorites");  // the launcher or the game
    Ini ini;
    bool ok = lock.Held() && Load(path, ini);
    if (ok && change(ini)) {
        EnsureDirectory(shared_data::Folder());
        ok = false;
        for (int i = 0; i < 5 && !ok; ++i)  // the other program may be reading it this very moment
            if (!(ok = ini.Save(path))) Sleep(20);
    }
    if (!ok) LOGW("Favorites: the file was not changed (error %lu)", GetLastError());
    g_read = false;  // read anew by the next List
    g_blockedRead = false;
    return ok;
}

// the entry of a server_id, or a new one
std::string EntryOf(Ini& ini, const std::string& id) {
    std::vector<std::string> sections = ini.Sections();
    for (const std::string& s : sections)
        if (Favorite f; Read(ini, s, f) && f.serverId == id) return s;
    int n = 1;
    while (std::find(sections.begin(), sections.end(), kSection + std::to_string(n)) != sections.end()) ++n;
    std::string section = kSection + std::to_string(n);
    ini.Set(section, kServerId, id);
    return section;
}

enum class Match { No, Possible, Proven };

// now: the favourite with the nickname its host signs with at present
Match Same(const Favorite& f, const lobby::Listed& game, Favorite& now) {
    now = f;
    if (!f.serverId.empty()) {
        for (const lobby::HostId& h : game.hostIds)
            if (h.id == f.serverId) return now.host = h.host, Match::Proven;
        if (!game.hostIds.empty()) return Match::No;  // another id is another host, whatever its nickname
    }
    return !f.host.empty() && f.host == game.host ? Match::Possible : Match::No;
}

class Words {
public:
    explicit Words(const std::wstring& text) {
        for (const std::string& w : Split(WideToUtf8(SearchText(text)), ' '))
            if (!w.empty()) m_words.push_back(w);
    }
    bool In(const std::string& host, const std::string& mission) const {
        if (m_words.empty()) return true;
        std::string in = WideToUtf8(SearchText(Utf8ToWide(host + "\n" + mission)));
        return std::all_of(m_words.begin(), m_words.end(), [&](const std::string& w) { return in.find(w) != std::string::npos; });
    }

private:
    std::vector<std::string> m_words;
};

}  // namespace

bool CanKeep(const std::string& host) { return host.size() >= 2 && Utf8ToWide(host).size() >= 2 && SanitizeNickname(host) == host; }

std::vector<Favorite> List() {
    uint64_t now = NowMs();
    if (g_read && now - g_checked < 1000) return g_list;
    g_checked = now;
    WIN32_FILE_ATTRIBUTE_DATA at{};
    FILETIME time = GetFileAttributesExW(Path().c_str(), GetFileExInfoStandard, &at) ? at.ftLastWriteTime : FILETIME{};
    if (g_read && CompareFileTime(&time, &g_time) == 0) return g_list;
    Ini ini;
    if (time.dwHighDateTime && !ini.Load(Path())) return g_list;  // held this moment: the next second again
    g_time = time, g_read = true;
    g_list.clear();
    for (const std::string& section : ini.Sections()) {
        Favorite f;
        if (Read(ini, section, f)) g_list.push_back(f);
    }
    return g_list;
}

bool Add(const std::string& host, const std::string& serverId) {
    const std::string id = identity::ParseServerId(serverId);
    if (id.empty() ? !serverId.empty() || !CanKeep(host) : !host.empty() && !CanKeep(host)) return false;
    if (!id.empty()) Unblock(id);  // kept on purpose: no longer blocked
    return Change([&](Ini& ini) {
        std::vector<std::string> sections = ini.Sections();
        std::string bare;  // the entry of this nickname without an id
        for (const std::string& s : sections) {
            Favorite f;
            if (!Read(ini, s, f)) continue;
            if (id.empty() && f.host == host) return false;
            if (!id.empty() && f.serverId == id) {
                if (host.empty() || f.host == host) return false;
                ini.Set(s, kHost, host);
                return true;
            }
            // an id there that does not read as one is not replaced either
            if (bare.empty() && !host.empty() && f.host == host && ini.Get(s, kServerId).empty()) bare = s;
        }
        if (!bare.empty()) {
            ini.Set(bare, kServerId, id);
            return true;
        }
        int n = 1;
        while (std::find(sections.begin(), sections.end(), kSection + std::to_string(n)) != sections.end()) ++n;
        std::string section = kSection + std::to_string(n);
        ini.Set(section, kHost, host);
        ini.Set(section, kServerId, id);
        return true;
    });
}

bool AddPass(const identity::Pass& pass) {
    if (pass.serverId.empty()) return false;
    if (pass.serverId == identity::Own().serverId)  // our own pass: we watch our own games; Friends() takes the trust secret
        return Change([&](Ini& ini) {               // of now, so a new one leaves no stale copy here
            std::string s = EntryOf(ini, pass.serverId);
            if (!pass.host.empty() && CanKeep(pass.host)) ini.Set(s, kHost, pass.host);
            ini.SetInt(s, kTrusted, 1);
            ini.RemoveKey(s, kPass);
            return true;
        });
    Unblock(pass.serverId);
    std::string hex;
    for (uint8_t b : pass.trust) hex += Format("%02x", b);
    std::string sealed = secret::Protect(hex);
    SecureZeroMemory(hex.data(), hex.size());
    return Change([&](Ini& ini) {
        std::string s = EntryOf(ini, pass.serverId);
        if (!pass.host.empty() && CanKeep(pass.host)) ini.Set(s, kHost, pass.host);
        ini.SetInt(s, kTrusted, 1);
        ini.Set(s, kPass, sealed);
        return true;
    });
}

bool SetTrusted(const std::string& serverId, const std::string& host, bool trusted) {
    const std::string id = identity::ParseServerId(serverId);
    if (id.empty() || (trusted && Blocked(id))) return false;
    return Change([&](Ini& ini) {
        std::string s = EntryOf(ini, id);
        if (ini.Get(s, kHost).empty() && CanKeep(host)) ini.Set(s, kHost, host);
        ini.SetInt(s, kTrusted, trusted ? 1 : 0);
        return true;
    });
}

bool Trusted(const std::string& serverId) {
    if (serverId.empty()) return false;
    for (const Favorite& f : List())
        if (f.serverId == serverId) return f.trusted;
    return false;
}

std::vector<lobby::Friend> Friends() {
    std::vector<lobby::Friend> out;
    const identity::Key own = identity::Own();
    for (const Favorite& f : List()) {
        lobby::Friend fr;
        if (!own.serverId.empty() && f.serverId == own.serverId) {  // ourselves, trusted: our private games show to us too
            if (!f.trusted) continue;
            fr.serverId = own.serverId;
            memcpy(fr.trust, own.trust, sizeof fr.trust);
            out.push_back(fr);
            continue;
        }
        if (f.pass.size() != 2 * identity::kTrustLen || Blocked(f.serverId)) continue;
        fr.serverId = f.serverId;
        for (size_t i = 0; i < identity::kTrustLen; ++i) fr.trust[i] = (uint8_t)strtol(f.pass.substr(2 * i, 2).c_str(), nullptr, 16);
        out.push_back(fr);
    }
    return out;
}

std::vector<BlockedOne> BlockedList() {
    uint64_t now = NowMs();
    if (g_blockedRead && now - g_blockedChecked < 1000) return g_blocked;
    g_blockedChecked = now;
    Ini ini;
    if (FileExists(BlockedPath()) && !ini.Load(BlockedPath())) return g_blocked;
    g_blocked.clear();
    for (const std::string& id : ini.Keys(kBlockedSection)) {
        std::string sid = identity::ParseServerId(id);
        if (!sid.empty()) g_blocked.push_back({sid, ini.Get(kBlockedSection, id)});
    }
    g_blockedRead = true;
    return g_blocked;
}

bool Blocked(const std::string& serverId) {
    if (serverId.empty()) return false;
    for (const BlockedOne& b : BlockedList())
        if (b.serverId == serverId) return true;
    return false;
}

bool Block(const std::string& serverId, const std::string& host) {
    const std::string id = identity::ParseServerId(serverId);
    if (id.empty() || id == identity::Own().serverId) return false;
    Favorite f;
    f.serverId = id;
    Remove(f);
    bool ok = Change([&](Ini& ini) {
        ini.Set(kBlockedSection, id, CanKeep(host) ? host : "");
        return true;
    }, BlockedPath());
    LOGI("Favorites: a server_id blocked");
    return ok;
}

bool Unblock(const std::string& serverId) {
    if (!Blocked(serverId)) return true;
    return Change([&](Ini& ini) { return ini.RemoveKey(kBlockedSection, serverId); }, BlockedPath());
}

bool Remove(const Favorite& who) {
    return Change([&](Ini& ini) {
        bool any = false;
        for (const std::string& s : ini.Sections())
            if (Favorite f; Read(ini, s, f) && f.serverId == who.serverId && (!f.serverId.empty() || f.host == who.host)) ini.RemoveSection(s), any = true;
        return any;
    });
}

void Learn(const std::vector<lobby::Listed>& games) {
    if (std::all_of(games.begin(), games.end(), [](const lobby::Listed& g) { return g.hostIds.empty(); }) || !FileExists(Path())) return;
    Change([&](Ini& ini) {
        bool any = false;
        for (const std::string& s : ini.Sections()) {
            Favorite f, now;
            if (!Read(ini, s, f)) continue;
            for (const lobby::Listed& game : games) {
                if (Same(f, game, now) != Match::Proven || now.host == f.host || !CanKeep(now.host)) continue;
                ini.Set(s, kHost, f.host = now.host);
                any = true;
            }
        }
        return any;
    });
}

void Filter::NextLanguage() { language = language.empty() ? "es" : language == "es" ? "en" : language == "en" ? "ru" : ""; }

std::vector<Row> PublicRows(const std::vector<lobby::Listed>& games, const Filter& filter) {
    const std::vector<Favorite> favorites = List();
    const Words words(filter.text);
    std::vector<Row> rows;
    for (const lobby::Listed& game : games) {
        Row r;
        r.key = game.id, r.game = game, r.who = {game.host, game.ServerId()};
        if (filter.onlyAvailable && !r.CanAsk()) continue;
        if (!filter.language.empty() && game.language != filter.language) continue;
        if (game.privateGame || Blocked(game.ServerId())) continue;  // a friend's private game is under its favourite only
        if (!words.In(game.host, game.mission)) continue;
        for (Match want : {Match::Proven, Match::Possible})  // the one known by its id before one of the same nickname
            for (const Favorite& f : favorites)
                if (Favorite now; !r.favorite && Same(f, game, now) == want) r.favorite = true, r.possible = want == Match::Possible, r.who = now;
        r.trusted = r.favorite && !r.possible && r.who.trusted;
        rows.push_back(r);
    }
    std::stable_partition(rows.begin(), rows.end(), [](const Row& r) { return r.trusted; });  // the friends first
    return rows;
}

std::vector<Row> FavoriteRows(const std::vector<lobby::Listed>& games, bool known, const Filter& filter) {
    const Words words(filter.text);
    std::vector<Row> found, absent;
    for (const Favorite& f : List()) {
        if (!f.serverId.empty() && Blocked(f.serverId)) continue;  // kept by hand or by an older version: hidden like its games
        int n = 0;  // two hosts of one nickname, or one that fell and hosts again: a line each
        const std::string key = (f.serverId.empty() ? f.host : f.serverId) + "\n";
        for (Match want : {Match::Proven, Match::Possible}) {
            if (n) break;  // found by its id: another of its nickname is somebody else
            for (const lobby::Listed& game : games) {
                Row r;
                if (Same(f, game, r.who) != want) continue;
                // a private game only by the server_id it was opened for
                if (game.privateGame && (want != Match::Proven || game.ServerId() != f.serverId)) continue;
                r.key = key + std::to_string(n++), r.favorite = true, r.possible = want == Match::Possible, r.game = game;
                r.trusted = f.trusted && !r.possible;
                if (words.In(r.who.Name(), game.mission)) found.push_back(r);
            }
        }
        if (n || !words.In(f.Name(), "")) continue;
        Row r;
        r.key = key + "0", r.who = f, r.favorite = true, r.trusted = f.trusted;
        r.presence = known ? Presence::NotSeen : Presence::Unknown;
        absent.push_back(r);
    }
    // the trusted friends first, online before the others
    std::stable_partition(found.begin(), found.end(), [](const Row& r) { return r.trusted; });
    std::stable_partition(absent.begin(), absent.end(), [](const Row& r) { return r.trusted; });
    found.insert(found.end(), absent.begin(), absent.end());
    return found;
}

const Row* Find(const std::vector<Row>& rows, const std::string& key) {
    for (const Row& r : rows)
        if (!key.empty() && r.key == key) return &r;
    return nullptr;
}

}  // namespace coop::favorites
