#include "features/updater/Updater.h"

#include <windows.h>

#include <cstdio>
#include <vector>

#include "common/lib/ini/Ini.h"
#include "common/lib/util/Util.h"
#include "entities/game/Game.h"
#include "shared/api/http/Http.h"
#include "shared/config/Settings.h"
#include "shared/i18n/Lang.h"
#include "shared/lib/zip/Zip.h"

namespace launcher::updater {

namespace {

std::wstring TempDir() {
    wchar_t tmp[MAX_PATH + 1];
    DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
    std::wstring dir = n ? std::wstring(tmp, n) : GameDir();
    if (dir.back() != L'\\') dir += L'\\';
    dir += L"SA-Together\\";
    coop::EnsureDirectory(dir);
    return dir;
}

// The player's settings stay as they are; the package's keys they lack are added (a new option of a new version).
bool MergeIni(const std::wstring& path, const std::vector<uint8_t>& defaults) {
    coop::Ini user;
    if (!user.Load(path)) return coop::WriteFileBytes(path, defaults.data(), defaults.size(), false);
    std::string text(defaults.begin(), defaults.end());
    if (text.size() >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF)
        text = text.substr(3);
    std::string section;
    int added = 0;
    for (const std::string& raw : coop::Split(text, '\n')) {
        std::string t = coop::Trim(raw);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        if (t[0] == '[' && t.back() == ']') {
            section = coop::Trim(t.substr(1, t.size() - 2));
            continue;
        }
        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string key = coop::Trim(t.substr(0, eq)), value = coop::Trim(t.substr(eq + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        if (user.Get(section, key, "\x01") != "\x01") continue;
        user.Set(section, key, value);
        ++added;
    }
    return !added || user.Save(path);
}

bool SafeName(const std::string& rel) {
    if (rel.empty() || rel[0] == '/' || rel.find(':') != std::string::npos) return false;
    for (const std::string& part : coop::Split(rel, '/'))
        if (part == "..") return false;
    return true;
}

}  // namespace

Result Install(const release::Release& r, const std::function<void(int, int)>& progress) {
    Result res;
    res.version = r.version.Str();
    std::string lower = coop::ToLower(r.assetName);
    if (!r.HasPackage() || lower.size() < 4 || lower.compare(lower.size() - 4, 4, ".zip"))
        return res.error = Tr(S::ErrNoAsset), res;  // only the .zip package, never the .exe beside it
    if (game::Running()) return res.error = Tr(S::ErrGameRunning), res;

    std::wstring zipPath = TempDir() + coop::Utf8ToWide(r.assetName.empty() ? r.tag + ".zip" : r.assetName);
    std::wstring why;
    int last = -1;
    auto onData = [&](uint64_t got, uint64_t total) {
        if (!total) total = r.assetSize;
        int pm = total ? (int)(got * 1000 / total) : 0;
        if (pm != last) progress(0, last = pm);
    };
    if (!http::Download(coop::Utf8ToWide(r.assetUrl), zipPath, onData, why))
        return res.error = Fmt(Tr(S::ErrDownload), why.c_str()), res;

    char magic[2] = {};  // a zip begins "PK": a page of errors or an .exe does not
    if (FILE* f = _wfopen(zipPath.c_str(), L"rb")) {
        fread(magic, 1, 2, f);
        fclose(f);
    }
    zip::Reader z;
    if (magic[0] != 'P' || magic[1] != 'K' || !z.Open(zipPath)) {
        DeleteFileW(zipPath.c_str());
        return res.error = Fmt(Tr(S::ErrBadZip), L"zip"), res;
    }
    // the files lie at the archive's root, or in one folder of it
    std::string prefix;
    bool found = false;
    for (const zip::Entry& e : z.Entries()) {
        std::string lower = coop::ToLower(e.name);
        if (lower == "coop.asi") {
            prefix.clear();
            found = true;
            break;
        }
        size_t slash = lower.find('/');
        if (!found && slash != std::string::npos && lower.compare(slash + 1, std::string::npos, "coop.asi") == 0) {
            prefix = e.name.substr(0, slash + 1);
            found = true;
        }
    }
    if (!found) {
        z.Close();
        DeleteFileW(zipPath.c_str());
        return res.error = Tr(S::ErrNoCoop), res;
    }
    uint64_t total = 0, done = 0;
    for (const zip::Entry& e : z.Entries())
        if (!e.IsDir() && e.name.compare(0, prefix.size(), prefix) == 0) total += e.size;

    bool asiDisabled = game::State() == game::ModState::Disabled;
    std::vector<uint8_t> data;
    last = -1;
    for (const zip::Entry& e : z.Entries()) {
        if (e.IsDir() || e.name.compare(0, prefix.size(), prefix) != 0) continue;
        std::string rel = e.name.substr(prefix.size());
        if (!SafeName(rel)) continue;
        std::string lower = coop::ToLower(rel);
        std::wstring relW = coop::Utf8ToWide(rel);
        for (auto& c : relW)
            if (c == L'/') c = L'\\';
        std::wstring target = GameDir() + relW;
        if (lower == "sa_together.exe" && !_wcsicmp(target.c_str(), LauncherExe().c_str())) {  // this very exe runs
            target += L".new";
            res.restart = true;
        } else if (lower == "coop.asi" && asiDisabled) {
            target = game::DisabledAsiPath();
        }
        if (!z.Extract(e, data)) {
            res.error = Fmt(Tr(S::ErrBadZip), relW.c_str());
            break;
        }
        coop::EnsureDirectory(target.substr(0, target.find_last_of(L'\\')));
        bool ok = (lower == "coop/coop.ini" || lower == "coop/server.ini") && coop::FileExists(target)
                      ? MergeIni(target, data)
                      : coop::WriteFileBytes(target, data.data(), data.size(), false);
        if (!ok) {
            res.error = Fmt(Tr(S::ErrWrite), relW.c_str(), GetLastError());
            break;
        }
        done += e.size;
        int pm = total ? (int)(done * 1000 / total) : 1000;
        if (pm != last) progress(1, last = pm);
    }
    z.Close();
    DeleteFileW(zipPath.c_str());
    if (res.error.empty()) game::RefreshAsiLoader();  // our vorbisFile.dll in the game folder, as the package's
    // run from elsewhere (Downloads) and the package without a launcher of its own (an older one): this one goes along
    std::wstring inGame = GameDir() + L"sa_together.exe";
    if (res.error.empty() && !RunsFromGameDir() && !coop::FileExists(inGame) &&
        !CopyFileW(LauncherExe().c_str(), inGame.c_str(), TRUE))
        res.error = Fmt(Tr(S::ErrWrite), L"sa_together.exe", GetLastError());
    res.ok = res.error.empty();
    return res;
}

bool StartRestart() {
    std::wstring exe = LauncherExe(), fresh = exe + L".new";
    if (!coop::FileExists(fresh)) return false;
    std::string exeA = coop::WideToUtf8(exe), freshA = coop::WideToUtf8(fresh);
    // The move fails while this exe runs (its image is locked) and is retried each second, up to a minute. Only cmd's
    // own commands and System32's ping: another find or timeout first in the PATH (Git's) broke a wait built on them.
    std::string script = "@echo off\r\n"
                         "chcp 65001 >nul\r\n"
                         "set n=0\r\n"
                         ":retry\r\n"
                         "move /Y \"" + freshA + "\" \"" + exeA + "\" >nul 2>&1\r\n"
                         "if not errorlevel 1 goto done\r\n"
                         "set /a n+=1\r\n"
                         "if %n% geq 60 goto done\r\n"
                         "\"%SystemRoot%\\System32\\PING.EXE\" -n 2 127.0.0.1 >nul\r\n"
                         "goto retry\r\n"
                         ":done\r\n"
                         "start \"\" \"" + exeA + "\"\r\n"
                         "del \"%~f0\"\r\n";
    std::wstring cmdPath = TempDir() + L"sa_together_update.cmd";
    if (!coop::WriteFileBytes(cmdPath, script.data(), script.size(), true)) return false;
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring shell = std::wstring(sys) + L"\\cmd.exe";
    std::wstring cmd = L"\"" + shell + L"\" /d /c \"\"" + cmdPath + L"\"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(shell.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, GameDir().c_str(),
                        &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace launcher::updater
