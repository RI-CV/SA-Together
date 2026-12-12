#include "features/mods/Mods.h"

#include <algorithm>

#include "common/lib/util/Util.h"
#include "shared/config/Settings.h"

namespace launcher::mods {

namespace {

constexpr const wchar_t* kDisabled = L".disabled";
constexpr const wchar_t* kFolders[] = {L"", L"scripts", L"cleo"};

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

bool EndsWith(const std::wstring& s, const std::wstring& tail) {
    return s.size() >= tail.size() && !s.compare(s.size() - tail.size(), tail.size(), tail);
}

bool ModFile(const std::wstring& lower) {
    return EndsWith(lower, L".asi") || EndsWith(lower, L".cs") || EndsWith(lower, L".cleo");
}

// Never listed, never touched: the mod itself (its switch is on the home page)
bool Protected(const std::wstring& folder, const std::wstring& lower) { return folder.empty() && lower == L"coop.asi"; }

std::wstring Dir(const std::wstring& folder) { return folder.empty() ? GameDir() : GameDir() + folder + L"\\"; }

}  // namespace

std::wstring Item::Path() const { return Dir(folder) + file + (enabled ? L"" : kDisabled); }

std::vector<Item> List() {
    std::vector<Item> out;
    for (const wchar_t* folder : kFolders) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((Dir(folder) + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::wstring name = fd.cFileName, lower = Lower(name);
            bool enabled = true;
            if (EndsWith(lower, kDisabled)) {
                enabled = false;
                name.resize(name.size() - wcslen(kDisabled));
                lower.resize(name.size());
            }
            if (!ModFile(lower) || Protected(folder, lower)) continue;
            out.push_back({folder, name, enabled});
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(out.begin(), out.end(), [](const Item& a, const Item& b) {
        return a.folder != b.folder ? a.folder < b.folder : Lower(a.file) < Lower(b.file);
    });
    return out;
}

bool SetEnabled(const Item& item, bool on, DWORD& error) {
    error = 0;
    if (item.enabled == on) return true;
    if (Protected(item.folder, Lower(item.file))) return error = ERROR_ACCESS_DENIED, false;
    std::wstring plain = Dir(item.folder) + item.file, off = plain + kDisabled;
    if (!MoveFileExW((on ? off : plain).c_str(), (on ? plain : off).c_str(), MOVEFILE_REPLACE_EXISTING))
        return error = GetLastError(), false;
    return true;
}

bool Remove(const Item& item, DWORD& error) {
    error = 0;
    if (Protected(item.folder, Lower(item.file))) return error = ERROR_ACCESS_DENIED, false;
    if (!DeleteFileW(item.Path().c_str())) return error = GetLastError(), false;
    return true;
}

int Add(const std::vector<std::wstring>& files, DWORD& error, std::wstring& failed) {
    error = 0;
    int added = 0;
    for (const std::wstring& f : files) {
        size_t slash = f.find_last_of(L"\\/");
        std::wstring name = slash == std::wstring::npos ? f : f.substr(slash + 1), lower = Lower(name);
        if (!ModFile(lower)) continue;
        std::wstring folder = EndsWith(lower, L".asi") ? L"" : L"cleo";
        if (Protected(folder, lower)) continue;
        std::wstring dir = Dir(folder);
        coop::EnsureDirectory(dir);
        if (!CopyFileW(f.c_str(), (dir + name).c_str(), FALSE)) {
            error = GetLastError();
            failed = name;
            break;
        }
        DeleteFileW((dir + name + kDisabled).c_str());
        ++added;
    }
    return added;
}

}  // namespace launcher::mods
