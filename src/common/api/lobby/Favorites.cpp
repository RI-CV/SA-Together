#include "common/api/lobby/Favorites.h"

#include <windows.h>

#include <algorithm>
#include <functional>

#include "common/lib/ini/Ini.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"

namespace coop::favorites {

namespace {

constexpr const char *kHost = "apodo_host", *kServerId = "server_id", *kSection = "favorito_";

std::wstring Folder() {
    wchar_t dir[MAX_PATH];
    for (const wchar_t* name : {L"SATOGETHER_LAUNCHER_DATA", L"LOCALAPPDATA"}) {  // the first: tests, as the launcher's Paths
        DWORD n = GetEnvironmentVariableW(name, dir, MAX_PATH);
        if (!n || n >= MAX_PATH) continue;
        std::wstring out = dir;
        if (out.back() != L'\\') out += L'\\';
        return name[0] == L'L' ? out + L"SA-Together\\" : out;
    }
    return L"";
}
std::wstring Path() {
    static const std::wstring path = Folder().empty() ? L"" : Folder() + L"favorites.ini";
    return path;
}

// one of the two programs at a time from reading the file to writing it
struct Lock {
    HANDLE h = CreateMutexW(nullptr, FALSE, L"Local\\SA-Together-favorites");
    bool held = false;
    Lock() {
        DWORD r = h ? WaitForSingleObject(h, 1500) : WAIT_FAILED;
        held = r == WAIT_OBJECT_0 || r == WAIT_ABANDONED;
    }
    ~Lock() {
        if (held) ReleaseMutex(h);
        if (h) CloseHandle(h);
    }
};

// an entry without a nickname, or with one no host can have, is passed over and stays in the file
bool Read(const Ini& ini, const std::string& section, Favorite& out) {
    out.host = ini.Get(section, kHost);
    out.serverId = ini.Get(section, kServerId);
    return section.rfind(kSection, 0) == 0 && CanKeep(out.host);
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
bool g_read = false;
uint64_t g_checked = 0;

bool Change(const std::function<bool(Ini&)>& change) {
    const std::wstring path = Path();
    if (path.empty()) return false;
    Lock lock;
    Ini ini;
    bool ok = lock.held && Load(path, ini);
    if (ok && change(ini)) {
        EnsureDirectory(Folder());
        ok = false;
        for (int i = 0; i < 5 && !ok; ++i)  // the other program may be reading it this very moment
            if (!(ok = ini.Save(path))) Sleep(20);
    }
    if (!ok) LOGW("Favorites: the file was not changed (error %lu)", GetLastError());
    g_read = false;  // read anew by the next List
    return ok;
}

// the host's lasting id: the list's message has no field for it yet
std::string ServerId(const lobby::Listed&) { return {}; }

bool Same(const Favorite& f, const lobby::Listed& game, bool& possible) {
    std::string id = ServerId(game);
    possible = f.serverId.empty() || id.empty();
    return possible ? f.host == game.host : f.serverId == id;  // another id is another host, whatever its nickname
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

bool Add(const std::string& host) {
    if (!CanKeep(host)) return false;
    return Change([&](Ini& ini) {
        std::vector<std::string> sections = ini.Sections();
        for (const std::string& s : sections)
            if (Favorite f; Read(ini, s, f) && f.host == host) return false;
        int n = 1;
        while (std::find(sections.begin(), sections.end(), kSection + std::to_string(n)) != sections.end()) ++n;
        std::string section = kSection + std::to_string(n);
        ini.Set(section, kHost, host);
        ini.Set(section, kServerId, "");
        return true;
    });
}

bool Remove(const Favorite& who) {
    return Change([&](Ini& ini) {
        bool any = false;
        for (const std::string& s : ini.Sections())
            if (Favorite f; Read(ini, s, f) && f.host == who.host && f.serverId == who.serverId) ini.RemoveSection(s), any = true;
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
        r.key = game.id, r.game = game, r.who.host = game.host;
        if (filter.onlyAvailable && !r.CanAsk()) continue;
        if (!filter.language.empty() && game.language != filter.language) continue;
        if (!words.In(game.host, game.mission)) continue;
        for (const Favorite& f : favorites)
            if (bool possible; !r.favorite && Same(f, game, possible)) r.favorite = true, r.possible = possible, r.who = f;
        rows.push_back(r);
    }
    return rows;
}

std::vector<Row> FavoriteRows(const std::vector<lobby::Listed>& games, bool known, const Filter& filter) {
    const Words words(filter.text);
    std::vector<Row> found, absent;
    for (const Favorite& f : List()) {
        int n = 0;  // two hosts of one nickname, or one that fell and hosts again: a line each
        const std::string key = f.host + "\n" + f.serverId + "\n";
        for (const lobby::Listed& game : games) {
            Row r;
            if (!Same(f, game, r.possible)) continue;
            r.key = key + std::to_string(n++), r.who = f, r.favorite = true, r.game = game;
            if (words.In(f.host, game.mission)) found.push_back(r);
        }
        if (n || !words.In(f.host, "")) continue;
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
