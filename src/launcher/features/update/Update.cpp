#include "features/update/Update.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <mutex>
#include <set>

#include "common/lib/ini/Ini.h"
#include "common/lib/log/Log.h"
#include "common/lib/release-sign/ReleaseSign.h"
#include "common/lib/util/Util.h"
#include "entities/game/Game.h"
#include "entities/release/Releases.h"
#include "entities/settings/Settings.h"
#include "shared/lib/http/Http.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/paths/Paths.h"
#include "shared/lib/task/Task.h"
#include "shared/lib/zip/Zip.h"

namespace coop::launcher::update {

namespace {

constexpr DWORD kNotSigned = 0xE0000001;  // WriteEntry's error for a file the signed list does not name so
constexpr uint64_t kGroupBytes = 32ull << 20;  // files next to each other in the archive come in one request up to this
constexpr const wchar_t* kManifest = L"coop\\launcher-files.txt";  // the files the launcher put: obsolete ones go

std::mutex g_lock;
Status g_status;
std::atomic<bool> g_cancel{false}, g_working{false};
std::wstring g_comparedDir;
std::string g_compared;  // the newest version the mod was compared with

void Change(const std::function<void(Status&)>& f) {
    std::lock_guard<std::mutex> lock(g_lock);
    f(g_status);
}

// A device's name in any folder and with any extension on Windows 10 and older (CON, AUX.txt, COM1...): writing there
// talks to the device (the security check of 09.12)
bool DeviceName(std::wstring part) {
    part = part.substr(0, part.find(L'.'));
    while (!part.empty() && part.back() == L' ') part.pop_back();
    for (auto& c : part) c = (wchar_t)towupper(c);
    if (part == L"CON" || part == L"PRN" || part == L"AUX" || part == L"NUL" || part == L"CONIN$" || part == L"CONOUT$") return true;
    if (part.size() != 4 || (part.compare(0, 3, L"COM") != 0 && part.compare(0, 3, L"LPT") != 0)) return false;
    return (part[3] >= L'0' && part[3] <= L'9') || part[3] == 0xB9 || part[3] == 0xB2 || part[3] == 0xB3;  // and superscript 1, 2, 3
}

// A name in the archive as a path in the game folder, empty when it would lead out of it or is no plain file name
std::wstring Target(const std::wstring& dir, const std::string& name) {
    std::wstring w = Utf8ToWide(name);
    std::replace(w.begin(), w.end(), L'/', L'\\');
    if (w.empty() || w[0] == L'\\') return L"";
    for (wchar_t c : w)
        if (c < 32 || wcschr(L":*?\"<>|", c)) return L"";
    size_t start = 0;
    while (start <= w.size()) {
        size_t end = w.find(L'\\', start);
        if (end == std::wstring::npos) end = w.size();
        std::wstring part = w.substr(start, end - start);
        // Windows drops a part's trailing dots and spaces: "coop." would be "coop", and ". ." would be "."
        if (part.empty() || part.back() == L'.' || part.back() == L' ' || DeviceName(part)) return L"";
        start = end + 1;
    }
    return dir + w;
}

FILETIME EntryTime(const zip::Entry& e) {
    FILETIME local{}, utc{};
    DosDateTimeToFileTime(e.dosDate, e.dosTime, &local);
    LocalFileTimeToFileTime(&local, &utc);
    return utc;
}

uint64_t AsNumber(const FILETIME& t) { return ((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime; }

uint32_t CrcOfFile(const std::wstring& path, bool& ok) {
    ok = false;
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return 0;
    std::vector<char> buf(1 << 20);
    uint32_t crc = 0;
    size_t n;
    while ((n = fread(buf.data(), 1, buf.size(), f)) > 0) crc = Crc32(buf.data(), n, crc);
    ok = !ferror(f);
    fclose(f);
    return crc;
}

// The same file as in the archive: by size and time (the launcher gives each file the archive's time), else by checksum
bool Same(const std::wstring& path, const zip::Entry& e, bool verify) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    if ((((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow) != e.size) return false;
    uint64_t have = AsNumber(a.ftLastWriteTime), want = AsNumber(EntryTime(e));
    uint64_t diff = have > want ? have - want : want - have;
    if (!verify && diff <= 20000000ull) return true;  // DOS time has 2 s steps
    bool ok;
    uint32_t crc = CrcOfFile(path, ok);
    return ok && crc == e.crc;
}

// A running exe or a loaded DLL cannot be replaced, but it can be renamed: it then goes when nothing holds it
bool PutInPlace(const std::wstring& from, const std::wstring& to) {
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    std::wstring old = to + L".satogether-old";
    DeleteFileW(old.c_str());
    if (MoveFileExW(to.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
        MoveFileExW(old.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    return false;
}

// sha256: what the release's signed list names for it; the file goes in place only when its bytes give it
bool WriteEntry(const zip::Entry& e, std::string_view packed, const std::wstring& target, const std::string& sha256, DWORD& error) {
    size_t slash = target.find_last_of(L'\\');
    if (slash != std::wstring::npos) EnsureDirectory(target.substr(0, slash));
    std::wstring tmp = target + L".satogether-new";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) {
        error = GetLastError();
        return false;
    }
    uint32_t crc = 0;
    uint64_t size = 0;
    release_sign::Sha256 hash;
    auto sink = [&](const uint8_t* p, size_t n) {
        // no byte past the entry's own size: 65 KB of deflate wrote 64 MB before the size was compared (09.12)
        if (n > e.size - size) return false;
        crc = Crc32(p, n, crc);
        hash.Add(p, n);
        size += n;
        return fwrite(p, 1, n, f) == n && !g_cancel;
    };
    bool ok = e.method == 8 ? zip::Inflate(packed, sink) : e.method == 0 ? sink((const uint8_t*)packed.data(), packed.size()) : false;
    ok = fclose(f) == 0 && ok;
    if (ok && crc == e.crc && size == e.size && hash.Hex() != sha256) {
        LOGW("Update: %s is not the file the signed list names: it is not installed", e.name.c_str());
        DeleteFileW(tmp.c_str());
        error = kNotSigned;
        return false;
    }
    if (!ok || crc != e.crc || size != e.size) {
        LOGW("Update: %s came broken (crc %08X/%08X, size %llu/%llu)", e.name.c_str(), crc, e.crc, (unsigned long long)size,
             (unsigned long long)e.size);
        DeleteFileW(tmp.c_str());
        error = ERROR_INVALID_DATA;
        return false;
    }
    FILETIME t = EntryTime(e);
    HANDLE h = CreateFileW(tmp.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        SetFileTime(h, nullptr, nullptr, &t);
        CloseHandle(h);
    }
    if (!PutInPlace(tmp, target)) {
        error = GetLastError();
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

// The player's own settings: never written over, never taken for obsolete (the packages of SA:Together carry both)
bool IsSettings(const std::string& name) {
    std::string n = ToLower(name);
    return n == "coop/coop.ini" || n == "coop/server.ini";
}

// The keys of the package's file that the player's lacks (an option of a new version) are added to it
bool MergeSettings(const std::wstring& path, std::string text, bool& changed) {
    changed = false;
    Ini user;
    if (!user.Load(path)) return false;
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);
    std::string section;
    for (const std::string& raw : Split(text, '\n')) {
        std::string line = Trim(raw);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[' && line.back() == ']') {
            section = Trim(line.substr(1, line.size() - 2));
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        if (user.Get(section, key, "\x01") != "\x01") continue;
        user.Set(section, key, value);
        changed = true;
    }
    return !changed || user.Save(path);
}

// install.bat's work: the ASI loader goes in when the game has none, and a loader the old install.bat hid comes back
void FixLoader(const std::wstring& dir) {
    game::Check c = game::Inspect(dir);
    if (c.oldOursOverOther) {
        if (DeleteFileW((dir + L"vorbisFile.dll").c_str())) MoveFileW((dir + L"vorbisHooked.dll").c_str(), (dir + L"vorbisFile.dll").c_str());
        LOGI("Update: the player's own ASI loader is back in place");
    } else if (c.loader != game::Loader::Present || game::LoaderStale(dir)) {
        DWORD error = 0;
        bool done = game::PutLoader(dir, error);
        LOGI("Update: the ASI loader is %s (%lu)", done ? "installed" : "not installed", error);
    }
}


// Every file of the sorted list starts before the directory: one past it made its span wrap, and the launcher closed in
// its allocation (the security check of 09.12)
bool BeforeDirectory(const std::vector<zip::Entry>& sorted, uint64_t cdOffset) {
    return !sorted.empty() && sorted.back().offset < cdOffset;
}

void Fail(const std::wstring& error, bool admin = false) {
    LOGW("Update failed: %s", WideToUtf8(error).c_str());
    Change([&](Status& s) {
        s.phase = Phase::Failed;
        s.error = error;
        s.needsAdmin = admin;
    });
    g_working = false;
    task::Post([] {});
}

std::wstring Unsigned() {
    return TR(L"Обновление отменено: у файлов нет действительной подписи SA:Together. Скачайте его только со страницы Releases проекта.",
              L"The update was cancelled: its files lack a valid SA:Together signature. Download it only from the project's Releases page.");
}

// The release's signed list (tools/sign_release.py), checked before a single file is written: without it nothing is installed
bool SignedList(const release::Release& rel, release_sign::Manifest& out, std::wstring& error) {
    std::string url = std::string(release::kAssets) + "v" + rel.version + "/SA-Together-v" + rel.version + ".sig";
    http::Result r = http::Get(url, 0, 0, {}, 1 << 20);
    if (!r.status) return error = TR(L"Нет связи с GitHub.", L"No connection to GitHub."), false;
    if (r.status == 404) {
        LOGW("Update: %s has no signed list (%s)", rel.version.c_str(), url.c_str());
        return error = Unsigned(), false;
    }
    if (r.status != 200) return error = TR(L"GitHub не отдал архив. Попробуйте позже.", L"GitHub did not give the archive. Try again later."), false;
    release_sign::Check c = release_sign::Verify(r.body, rel.version, out);
    if (c == release_sign::Check::Ok) return true;
    LOGW("Update: the signed list of %s does not check out (%d)", rel.version.c_str(), (int)c);
    return error = Unsigned(), false;
}

void Work(std::wstring dir, release::Release rel, bool verify, bool newest) {
    if (!rel.zipUrl.empty() && !rel.zipSize) {  // the feed names no sizes: an older version's comes with its download
        http::Result whole = http::Get(rel.zipUrl, 0, 0, [](const char*, size_t) { return false; });
        if (!whole.status) return Fail(TR(L"Нет связи с GitHub.", L"No connection to GitHub."));
        if (whole.status == 200) rel.zipSize = whole.length;
    }
    if (rel.zipUrl.empty() || rel.zipSize < 22) return Fail(TR(L"В релизе нет архива мода.", L"The release has no archive of the mod."));
    uint64_t tailLen = std::min<uint64_t>(rel.zipSize, 1 << 16), tailStart = rel.zipSize - tailLen;
    http::Result tail = http::Get(rel.zipUrl, tailStart, tailLen);
    if (tail.status != 206 || tail.body.size() != tailLen)
        return Fail(tail.status ? TR(L"GitHub не отдал архив. Попробуйте позже.", L"GitHub did not give the archive. Try again later.")
                                : TR(L"Нет связи с GitHub.", L"No connection to GitHub."));
    uint64_t cdOffset = 0, cdSize = 0;
    std::string cd;
    if (!zip::Locate(tail.body, rel.zipSize, cdOffset, cdSize)) return Fail(TR(L"Архив релиза повреждён.", L"The release archive is broken."));
    if (cdOffset >= tailStart) cd = tail.body.substr((size_t)(cdOffset - tailStart), (size_t)cdSize);
    else cd = http::Get(rel.zipUrl, cdOffset, cdSize).body;
    std::vector<zip::Entry> entries;
    if (cd.size() != cdSize || !zip::Directory(cd, entries)) return Fail(TR(L"Архив релиза повреждён.", L"The release archive is broken."));
    std::sort(entries.begin(), entries.end(), [](const zip::Entry& a, const zip::Entry& b) { return a.offset < b.offset; });
    if (!BeforeDirectory(entries, cdOffset)) return Fail(TR(L"Архив релиза повреждён.", L"The release archive is broken."));
    release_sign::Manifest signedList;
    std::wstring signError;
    if (!SignedList(rel, signedList, signError)) return Fail(signError);
    for (const zip::Entry& e : entries) {  // a file the list does not name, or names with another size: someone else's archive
        if (e.name.empty() || e.name.back() == '/' || Target(dir, e.name).empty()) continue;
        auto it = signedList.files.find(e.name);
        if (it == signedList.files.end() || it->second.size != e.size) {
            LOGW("Update: %s of the archive is not in the signed list", e.name.c_str());
            return Fail(Unsigned());
        }
    }
    LOGI("Update: the signed list of %s checks out (%u files)", rel.version.c_str(), (unsigned)signedList.files.size());

    // what to fetch: whole spans of the archive, from a local header to the next one
    std::vector<size_t> need;
    std::vector<uint64_t> spanEnd(entries.size());
    std::set<std::wstring> names;
    const bool aside = !FileExists(dir + L"coop.asi") && FileExists(dir + L"coop.asi.disabled");  // turned off: it stays so
    uint64_t total = 0;
    for (size_t i = 0; i < entries.size(); ++i) {
        spanEnd[i] = i + 1 < entries.size() ? entries[i + 1].offset : cdOffset;
        if (!entries[i].name.empty() && entries[i].name.back() == '/') continue;  // a folder
        std::wstring target = Target(dir, entries[i].name);
        if (target.empty()) {
            LOGW("Update: %s is skipped (its path leads out of the game folder)", entries[i].name.c_str());
            continue;
        }
        names.insert(target);
        if (aside && entries[i].name == "coop.asi") target += L".disabled";
        // an older package never puts its launcher over this one: it could not come back by itself
        if (!newest && entries[i].name == "sa_together.exe" && FileExists(target)) continue;
        if (Same(target, entries[i], verify)) continue;
        need.push_back(i);
        total += spanEnd[i] - entries[i].offset;
        if (g_cancel) return Fail(TR(L"Отменено.", L"Cancelled."));
    }
    LOGI("Update to %s: %u of %u files differ, %llu bytes", rel.version.c_str(), (unsigned)need.size(), (unsigned)entries.size(),
         (unsigned long long)total);
    Change([&](Status& s) { s.total = total, s.done = 0, s.files = 0; });
    EnsureDirectory(dir + L"coop");
    WriteFileBytes(dir + game::kUnfinished, rel.version.data(), rel.version.size());

    for (size_t gi = 0; gi < need.size();) {
        size_t first = need[gi], last = first;
        size_t gj = gi + 1;
        while (gj < need.size() && need[gj] == last + 1 && spanEnd[need[gj]] - entries[first].offset <= kGroupBytes) last = need[gj++];
        uint64_t from = entries[first].offset, len = spanEnd[last] - from;
        std::string data;
        data.reserve((size_t)len);
        http::Result r = http::Get(rel.zipUrl, from, len, [&](const char* p, size_t n) {
            data.append(p, n);
            Change([&](Status& s) { s.done += n; });
            return !g_cancel.load();
        });
        if (g_cancel) return Fail(TR(L"Отменено.", L"Cancelled."));
        if (r.status != 206 || data.size() != len) return Fail(TR(L"Загрузка оборвалась. Попробуйте ещё раз.", L"The download broke off. Try again."));
        for (size_t i = first; i <= last; ++i) {
            const zip::Entry& e = entries[i];
            std::string_view at = std::string_view(data).substr((size_t)(e.offset - from));
            size_t head = zip::LocalHeaderSize(at.substr(0, 30));
            if (!head || head + e.packed > at.size()) return Fail(TR(L"Архив релиза повреждён.", L"The release archive is broken."));
            DWORD error = 0;
            std::wstring target = Target(dir, e.name);
            if (aside && e.name == "coop.asi") target += L".disabled";
            if (IsSettings(e.name) && FileExists(target)) {
                std::string text;
                bool changed = false;
                auto sink = [&](const uint8_t* p, size_t n) {
                    if (n > e.size - text.size()) return false;
                    text.append((const char*)p, n);
                    return true;
                };
                std::string_view packed = at.substr(head, (size_t)e.packed);
                bool read = e.method == 8 ? zip::Inflate(packed, sink) : e.method == 0 && sink((const uint8_t*)packed.data(), packed.size());
                if (read && release_sign::Sha256Hex(text.data(), text.size()) != signedList.files[e.name].sha256) {
                    LOGW("Update: %s is not the file the signed list names", e.name.c_str());
                    return Fail(Unsigned());
                }
                if (!read || !MergeSettings(target, text, changed)) LOGW("Update: %s stays as it is", e.name.c_str());
                if (changed) Change([&](Status& s) { s.files++; });
                continue;
            }
            if (!WriteEntry(e, at.substr(head, (size_t)e.packed), target, signedList.files[e.name].sha256, error)) {
                if (error == kNotSigned) return Fail(Unsigned());
                if (error == ERROR_ACCESS_DENIED)
                    return Fail(TR(L"Нет прав на запись в папку игры.", L"No rights to write into the game folder."), true);
                if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION)
                    return Fail(TR(L"Файл занят: закройте игру и сервер.", L"A file is in use: close the game and its server."));
                return Fail(std::wstring(TR(L"Не записался файл ", L"Could not write ")) + Utf8ToWide(e.name));
            }
            Change([&](Status& s) { s.files++; });
        }
        gi = gj;
    }

    FixLoader(dir);
    // files of the last version that this one has no more (only those the launcher put there)
    std::vector<uint8_t> old;
    if (ReadFileBytes(dir + kManifest, old))
        for (const std::string& line : Split(std::string(old.begin(), old.end()), '\n')) {
            std::wstring path = Target(dir, Trim(line));
            // a package without a launcher or with other settings takes neither away
            if (IsSettings(Trim(line)) || ToLower(Trim(line)) == "sa_together.exe") continue;
            if (!path.empty() && !names.count(path) && DeleteFileW(path.c_str())) LOGI("Update: %s is gone from the release, removed", line.c_str());
        }
    std::string list;
    for (const auto& e : entries)
        if (!e.name.empty() && e.name.back() != '/') list += e.name + "\n";
    WriteFileBytes(dir + kManifest, list.data(), list.size(), false);
    DeleteFileW((dir + game::kUnfinished).c_str());

    g_working = false;
    task::Post([dir, verify, newest] {
        // an older version chosen by the player stays; only once it is there, a failed try holds nothing
        for (settings::Folder& f : settings::Get().folders)
            if (!verify && f.path == dir && f.keep == newest) {
                f.keep = !newest;
                settings::Save();
            }
        game::Recheck();
        Change([](Status& s) {
            s.phase = Phase::Done;
            s.have = game::Current().mod;
        });
    });
}

}  // namespace

Status Get() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_status;
}

bool Working() { return g_working; }

namespace {
bool g_autoHeld = false;  // HoldAuto
std::string g_lastVersion;  // of the last Run, for Retry
bool g_lastVerify = false;
}  // namespace

void Tick() {
    const std::wstring& dir = game::CurrentDir();
    if (dir != g_comparedDir) g_compared.clear(), g_comparedDir = dir;
    if (g_working || release::Status() != release::State::Ready || !release::Latest()) return;
    // the list kept on disk comes first and GitHub's after it: compared once, a new version was offered only at the
    // launcher's next start (16.12)
    std::string have = game::Current().mod, latest = release::Latest()->version;
    if (g_compared == latest) return;
    g_compared = latest;
    bool older = have.empty() || have == "?" || release::Compare(have, latest) < 0;
    Change([&](Status& s) {
        s.have = have, s.latest = latest;
        if (s.phase != Phase::Done) s.phase = older ? Phase::Available : Phase::Ready;
    });
    // an update by itself, never a first install (that is the player's choice on the install page) or with the game on
    // and never another co-op mod into SA:Together, the player's choice on the main screen
    if (older && !have.empty() && !game::Current().foreign && settings::Get().autoUpdate && !settings::Current()->keep && !g_autoHeld && !dir.empty() && !game::Running(dir)) Run(false);
}

void Run(bool verify, const std::string& version) {
    const std::wstring& dir = game::CurrentDir();
    const release::Release* latest = release::Latest();
    if (g_working || dir.empty()) return;
    if (!latest) return Fail(TR(L"Нет связи с GitHub.", L"No connection to GitHub."));
    const release::Release* chosen = latest;
    // a check mends the version that is there, not the newest one
    const std::string want = !version.empty() ? version : verify ? game::Current().mod : "";
    for (const release::Release& r : release::All())
        if (r.version == want) chosen = &r;
    if (game::Running(dir)) return Fail(TR(L"Закройте игру и сервер, потом обновите мод.", L"Close the game and its server, then update the mod."));
    // a test build newer than the release is the player's choice: its files would go back to the release's
    if (const std::string& have = game::Current().mod; version.empty() && !have.empty() && have != "?" && release::Compare(have, latest->version) > 0) {
        LOGI("Update: the mod %s is newer than the release %s: left alone", have.c_str(), latest->version.c_str());
        return;
    }
    g_cancel = false;
    g_working = true;
    bool install = game::Current().mod.empty(), newest = chosen->version == latest->version;
    g_lastVersion = version, g_lastVerify = verify;
    Change([&](Status& s) {
        s.phase = Phase::Working;
        s.done = s.total = 0;
        s.files = 0;
        s.error.clear();
        s.needsAdmin = false;
        s.install = install;
        s.latest = chosen->version;
    });
    task::Async([dir, rel = *chosen, verify, newest] { Work(dir, rel, verify, newest); });
}

void Retry() { Run(g_lastVerify, g_lastVersion); }

void Cancel() { g_cancel = true; }

void HoldAuto() { g_autoHeld = true; }

void Tidy() {
    std::vector<std::wstring> dirs{paths::Exe()};
    if (const std::wstring& dir = game::CurrentDir(); !dir.empty()) dirs.push_back(dir), dirs.push_back(game::CoopDir(dir));
    for (const std::wstring& dir : dirs)
        for (const wchar_t* mask : {L"*.satogether-old", L"*.satogether-new"}) {
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW((dir + mask).c_str(), &fd);
            if (h == INVALID_HANDLE_VALUE) continue;
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((dir + fd.cFileName).c_str());  // a held one stays
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
}

}  // namespace coop::launcher::update
