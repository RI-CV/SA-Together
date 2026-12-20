// The game's modloader mods (Mods.h).
//  * Only what changes what both players see or drive: models, textures, collisions, archives, placements and the
//    vehicles' data. Not the programs, scripts and sounds, nor the interface's textures (fonts, HUD, loading screens) and the
//    effects': each player's own business.
//  * The mods modloader leaves out are left out: modloader.ini and .profiles\*.ini, as its Profiles.md describes them.
#include "entities/mods/Mods.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>
#include <thread>
#include <vector>

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "shared/config/Config.h"

namespace coop::mods {

namespace {
namespace fs = std::filesystem;

List g_list;
std::thread* g_thread = nullptr;  // never destroyed: a game played alone closes with it not waited for

// modloader's wildcards: * any run, ? one; both in small letters, \ between folders
bool Matches(const char* mask, const char* s) {
    const char *star = nullptr, *back = nullptr;
    while (*s) {
        if (*mask == '*') star = ++mask, back = s;
        else if (*mask && (*mask == '?' || *mask == *s)) ++mask, ++s;
        else if (star) mask = star, s = ++back;
        else return false;
    }
    while (*mask == '*') ++mask;
    return !*mask;
}
bool MatchesAny(const std::set<std::string>& masks, const std::string& s) {
    return std::any_of(masks.begin(), masks.end(), [&](const std::string& m) { return Matches(m.c_str(), s.c_str()); });
}

struct Profile {
    std::set<std::string> ignoreMods, includeMods, ignoreFiles;
    std::set<std::string> foreign;  // other profiles' exclusive mods
    bool ignoreAll = false, excludeAll = false;
};

using Sections = std::map<std::string, std::vector<std::string>>;  // lines in small letters by section

void ReadIni(const fs::path& path, Sections& into) {
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(path.wstring(), bytes) || bytes.size() > (1u << 20)) return;
    std::string section;
    for (const std::string& raw : Split(std::string(bytes.begin(), bytes.end()), '\n')) {
        std::string line = ToLower(Trim(raw.substr(0, raw.find(';'))));
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') section = Trim(line.substr(1, line.find(']') - 1));
        else into[section].push_back(line);
    }
}

std::string Value(const Sections& s, const std::string& section, const std::string& key) {
    auto it = s.find(section);
    if (it != s.end())
        for (const std::string& line : it->second)
            if (size_t eq = line.find('='); eq != std::string::npos && Trim(line.substr(0, eq)) == key) return Trim(line.substr(eq + 1));
    return "";
}

std::string MaskOf(const std::string& line) {
    std::string mask = Trim(line.substr(0, line.find('=')));
    std::replace(mask.begin(), mask.end(), '/', '\\');
    return mask;
}

void AddProfile(const Sections& s, const std::string& name, Profile& p, std::set<std::string>& seen) {
    if (!seen.insert(name).second) return;
    std::string at = "profiles." + name + ".";
    auto add = [&](const char* what, std::set<std::string>& to) {
        auto it = s.find(at + what);
        if (it != s.end())
            for (const std::string& line : it->second) to.insert(MaskOf(line));
    };
    add("ignoremods", p.ignoreMods);
    add("includemods", p.includeMods);
    add("exclusivemods", p.includeMods);
    add("ignorefiles", p.ignoreFiles);
    auto yes = [&](const char* key) {
        std::string v = Value(s, at + "config", key);
        return v == "true" || v == "1";
    };
    p.ignoreAll = p.ignoreAll || yes("ignoreallmods") || yes("ignoreallfiles");
    p.excludeAll = p.excludeAll || yes("excludeallmods");
    std::string parents = Value(s, at + "config", "parents");
    if (parents.find("$none") != std::string::npos) return;
    for (const std::string& parent : Split(parents, ','))
        if (std::string n = Trim(parent); !n.empty() && n[0] != '$') AddProfile(s, n, p, seen);
}

Profile ReadProfile(const fs::path& root) {
    Sections s;
    ReadIni(root / L"modloader.ini", s);
    std::error_code ec;
    for (fs::directory_iterator it(root / L".profiles", ec), end; !ec && it != end; it.increment(ec))
        if (!_wcsicmp(it->path().extension().c_str(), L".ini")) ReadIni(it->path(), s);
    std::string name = Value(s, "folder.config", "profile");
    Profile p;
    std::set<std::string> seen;
    AddProfile(s, name.empty() ? "default" : name, p, seen);
    const std::string head = "profiles.", tail = ".exclusivemods";
    for (auto& [section, lines] : s) {
        if (section.size() <= head.size() + tail.size() || section.compare(0, head.size(), head) ||
            section.compare(section.size() - tail.size(), tail.size(), tail) ||
            seen.count(section.substr(head.size(), section.size() - head.size() - tail.size())))
            continue;
        for (const std::string& line : lines) p.foreign.insert(MaskOf(line));
    }
    return p;
}

// the names of the vehicles' models and textures an .ide gives ("400, landstal, landstal, car, ..." in its cars section)
void ReadVehicles(const fs::path& path, std::set<std::string>& names) {
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(path.wstring(), bytes) || bytes.size() > (4u << 20)) return;
    bool cars = false;
    for (const std::string& raw : Split(std::string(bytes.begin(), bytes.end()), '\n')) {
        std::string line = ToLower(Trim(raw));
        if (line == "cars") cars = true;
        else if (line == "end") cars = false;
        else if (cars && !line.empty() && line[0] != '#')
            if (auto w = Split(line, ','); w.size() > 3) names.insert(Trim(w[1])), names.insert(Trim(w[2]));
    }
}

bool VehicleData(const std::string& stem) { return stem == "vehicles" || stem == "handling" || stem == "carcols" || stem == "carmods"; }

bool Shared(const std::string& stem, const std::string& ext) {
    if (ext == ".cfg" || ext == ".dat") return VehicleData(stem) || stem == "gta" || stem == "default";
    if (ext == ".txd") {  // the interface's and the effects'
        for (const char* head : {"fronten", "loadsc", "splash", "intro", "outro", "ld_", "pcbtns", "effectspc"})
            if (stem.rfind(head, 0) == 0) return false;
        return stem != "hud" && stem != "fonts" && stem != "particle" && stem != "misc" && stem != "logo";
    }
    return ext == ".dff" || ext == ".col" || ext == ".img" || ext == ".ide" || ext == ".ipl";
}

void Scan(std::wstring game) {
    uint64_t from = NowMs();
    fs::path root = fs::path(game) / L"modloader";
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return;
    Profile profile = ReadProfile(root);
    if (profile.ignoreAll) return;
    std::set<std::string> vehicles;
    ReadVehicles(fs::path(game) / L"data\\vehicles.ide", vehicles);
    size_t count = 0;
    for (fs::directory_iterator mod(root, ec), end; !ec && mod != end; mod.increment(ec)) {
        std::error_code sub;
        std::string shown = WideToUtf8(mod->path().filename().wstring()), name = ToLower(shown);
        if (!mod->is_directory(sub) || name[0] == '.') continue;
        bool included = MatchesAny(profile.includeMods, name);
        if (MatchesAny(profile.ignoreMods, name) || (!included && (profile.excludeAll || MatchesAny(profile.foreign, name)))) continue;
        size_t skip = mod->path().wstring().size() + 1;
        for (fs::recursive_directory_iterator it(mod->path(), fs::directory_options::skip_permission_denied, sub), last; !sub && it != last;
             it.increment(sub)) {
            std::error_code one;
            if (!it->is_regular_file(one)) continue;
            std::string inside = ToLower(WideToUtf8(it->path().wstring().substr(skip)));
            std::string file = inside.substr(inside.rfind('\\') + 1);  // npos + 1: all of it
            size_t dot = file.rfind('.');
            if (dot == std::string::npos || !Shared(file.substr(0, dot), file.substr(dot)) || MatchesAny(profile.ignoreFiles, inside) ||
                MatchesAny(profile.ignoreFiles, file))
                continue;
            if (file.substr(dot) == ".ide") ReadVehicles(it->path(), vehicles);
            uintmax_t size = it->file_size(one);
            g_list[shown][file].size = one ? 0 : (uint32_t)std::min<uintmax_t>(size, 0xFFFFFFFFu);
            ++count;
        }
    }
    for (auto& [mod, files] : g_list)
        for (auto& [file, f] : files) {
            std::string stem = file.substr(0, file.rfind('.'));
            f.vehicle = VehicleData(stem);
            while (!vehicles.count(stem) && !stem.empty() && isdigit((unsigned char)stem.back())) stem.pop_back();  // a paint job: elegy1.txd
            f.vehicle = f.vehicle || vehicles.count(stem);
        }
    LOGI("modloader: %zu models, textures and data files in %zu mods, read in %llu ms", count, g_list.size(), (unsigned long long)(NowMs() - from));
}
}  // namespace

void Start() {
    if (!g_thread) g_thread = new std::thread(Scan, Cfg().gameDir);
}

const List& Read() {
    Start();
    if (g_thread->joinable()) g_thread->join();
    return g_list;
}

}  // namespace coop::mods
