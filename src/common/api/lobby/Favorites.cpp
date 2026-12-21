#include "common/api/lobby/Favorites.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <functional>

#include "common/lib/ini/Ini.h"
#include "common/lib/log/Log.h"
#include "common/lib/shared-data/SharedData.h"
#include "common/lib/util/Util.h"

namespace coop::favorites {

namespace {

constexpr const char *kHost = "apodo_host", *kServerId = "server_id", *kSection = "favorito_";

std::wstring Path() {
    static const std::wstring folder = shared_data::Folder(), path = folder.empty() ? L"" : folder + L"favorites.ini";
    return path;
}

// an entry with neither a server_id nor a nickname a host can have is passed over and stays in the file
bool Read(const Ini& ini, const std::string& section, Favorite& out) {
    out.host = ini.Get(section, kHost);
    out.serverId = identity::ParseServerId(ini.Get(section, kServerId));
    if (!CanKeep(out.host)) out.host.clear();
    return section.rfind(kSection, 0) == 0 && !out.Name().empty();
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
FILETIME g_time{};
std::atomic<bool> g_read{false};  // Learn has a thread of its own
uint64_t g_checked = 0;

bool Change(const std::function<bool(Ini&)>& change) {
    const std::wstring path = Path();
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
    return ok;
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
        if (!words.In(game.host, game.mission)) continue;
        for (Match want : {Match::Proven, Match::Possible})  // the one known by its id before one of the same nickname
            for (const Favorite& f : favorites)
                if (Favorite now; !r.favorite && Same(f, game, now) == want) r.favorite = true, r.possible = want == Match::Possible, r.who = now;
        rows.push_back(r);
    }
    return rows;
}

std::vector<Row> FavoriteRows(const std::vector<lobby::Listed>& games, bool known, const Filter& filter) {
    const Words words(filter.text);
    std::vector<Row> found, absent;
    for (const Favorite& f : List()) {
        int n = 0;  // two hosts of one nickname, or one that fell and hosts again: a line each
        const std::string key = (f.serverId.empty() ? f.host : f.serverId) + "\n";
        for (Match want : {Match::Proven, Match::Possible}) {
            if (n) break;  // found by its id: another of its nickname is somebody else
            for (const lobby::Listed& game : games) {
                Row r;
                if (Same(f, game, r.who) != want) continue;
                r.key = key + std::to_string(n++), r.favorite = true, r.possible = want == Match::Possible, r.game = game;
                if (words.In(r.who.Name(), game.mission)) found.push_back(r);
            }
        }
        if (n || !words.In(f.Name(), "")) continue;
        Row r;
        r.key = key + "0", r.who = f, r.favorite = true;
        r.presence = known ? Presence::NotSeen : Presence::Unknown;
        absent.push_back(r);
    }
    found.insert(found.end(), absent.begin(), absent.end());
    return found;
}

const Row* Find(const std::vector<Row>& rows, const std::string& key) {
    for (const Row& r : rows)
        if (!key.empty() && r.key == key) return &r;
    return nullptr;
}

}  // namespace coop::favorites
