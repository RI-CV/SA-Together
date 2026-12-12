#include "features/skins/Skins.h"

#include <algorithm>
#include <set>

#include "common/lib/util/Util.h"
#include "shared/config/Settings.h"

namespace launcher::skins {

namespace {

std::wstring DisabledFolder() { return CoopDir() + L"skins-disabled\\"; }

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

void Scan(const std::wstring& dir, bool enabled, std::vector<Item>& out) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.dff").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring name = fd.cFileName;
        name.resize(name.size() - 4);
        out.push_back({name, enabled, coop::FileExists(dir + name + L".txd")});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

bool CopyPair(const std::wstring& srcDir, const std::wstring& name, AddResult& r) {
    std::wstring dst = Folder();
    coop::EnsureDirectory(dst);
    for (const wchar_t* ext : {L".dff", L".txd"}) {
        if (!CopyFileW((srcDir + name + ext).c_str(), (dst + name + ext).c_str(), FALSE)) {
            r.error = GetLastError();
            r.failed = name + ext;
            return false;
        }
        DeleteFileW((DisabledFolder() + name + ext).c_str());  // the new one replaces a set aside one
    }
    ++r.added;
    return true;
}

}  // namespace

std::wstring Folder() { return CoopDir() + L"skins\\"; }

std::wstring PathOf(const Item& item, const wchar_t* ext) {
    return (item.enabled ? Folder() : DisabledFolder()) + item.name + ext;
}

std::vector<Item> List() {
    std::vector<Item> out;
    Scan(Folder(), true, out);
    Scan(DisabledFolder(), false, out);
    std::sort(out.begin(), out.end(), [](const Item& a, const Item& b) { return Lower(a.name) < Lower(b.name); });
    return out;
}

AddResult AddFiles(const std::vector<std::wstring>& files) {
    AddResult r;
    std::set<std::pair<std::wstring, std::wstring>> pairs;  // folder, name: a .dff and its .txd picked together
    for (const std::wstring& f : files) {
        size_t slash = f.find_last_of(L"\\/"), dot = f.find_last_of(L'.');
        if (slash == std::wstring::npos || dot == std::wstring::npos || dot < slash) continue;
        std::wstring ext = Lower(f.substr(dot));
        if (ext != L".dff" && ext != L".txd") continue;
        pairs.insert({f.substr(0, slash + 1), f.substr(slash + 1, dot - slash - 1)});
    }
    for (auto& [dir, name] : pairs) {
        if (!coop::FileExists(dir + name + L".dff")) continue;  // a lone .txd: no skin
        if (!coop::FileExists(dir + name + L".txd")) {
            r.missingTxd.push_back(name);
            continue;
        }
        if (!CopyPair(dir, name, r)) break;
    }
    return r;
}

AddResult AddFolder(const std::wstring& dirIn) {
    std::wstring dir = dirIn;
    if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.dff").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(dir + fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return AddFiles(files);
}

bool SetEnabled(const Item& item, bool on, DWORD& error) {
    error = 0;
    if (item.enabled == on) return true;
    std::wstring from = on ? DisabledFolder() : Folder(), to = on ? Folder() : DisabledFolder();
    coop::EnsureDirectory(to);
    for (const wchar_t* ext : {L".dff", L".txd"}) {
        std::wstring src = from + item.name + ext;
        if (!coop::FileExists(src)) continue;
        if (!MoveFileExW(src.c_str(), (to + item.name + ext).c_str(), MOVEFILE_REPLACE_EXISTING))
            return error = GetLastError(), false;
    }
    return true;
}

bool Remove(const Item& item, DWORD& error) {
    error = 0;
    std::wstring dir = item.enabled ? Folder() : DisabledFolder();
    for (const wchar_t* ext : {L".dff", L".txd"}) {
        std::wstring path = dir + item.name + ext;
        if (coop::FileExists(path) && !DeleteFileW(path.c_str())) return error = GetLastError(), false;
    }
    return true;
}

}  // namespace launcher::skins
