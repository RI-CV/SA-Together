#include "features/mods/Mods.h"

#include <algorithm>

#include "common/lib/util/Util.h"
#include "shared/config/Settings.h"

namespace launcher::mods {

namespace {

constexpr const wchar_t* kDisabled = L".disabled";
constexpr const wchar_t* kFolders[] = {L"", L"scripts", L"cleo", L"modloader"};  // modloader with its folders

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

bool StartsWith(const std::wstring& s, const std::wstring& head) { return !s.compare(0, head.size(), head); }

// Never listed, never touched: the mod itself (its switch is on the home page)
bool Protected(const std::wstring& folder, const std::wstring& lower) { return folder.empty() && lower == L"coop.asi"; }

std::wstring Dir(const std::wstring& folder) { return folder.empty() ? GameDir() : GameDir() + folder + L"\\"; }

Conflict Classify(const std::wstring& lower) {
    // SkyGfx (skygfx.asi, skygfx1.asi, skygfx2.asi): recommended, it lives with SA:Together and its Project2DFX
    if (StartsWith(lower, L"skygfx") && EndsWith(lower, L".asi")) return Conflict::None;
    if (lower == L"sa.project2dfx.asi" || lower == L"salodlights.asi" || lower == L"2dfx.asi" || lower == L"project2dfx.asi")
        return Conflict::Project2dfx;
    if (lower == L"samp.dll" || lower == L"samp.asi") return Conflict::Samp;
    if (lower == L"coop.asi") return Conflict::Duplicate;  // the game folder's is Protected, not listed
    if (StartsWith(lower, L"openlimitadjuster") || StartsWith(lower, L"fastman92limitadjuster") ||
        lower == L"iii.vc.sa.limitadjuster.asi")  // Open Limit Adjuster's file in Project2DFX's package
        return Conflict::Limits;
    if (lower == L"frameratevigilante.sa.asi") return Conflict::CloseCrash;
    return Conflict::None;
}

void Scan(const std::wstring& folder, int depth, std::vector<Item>& out) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((Dir(folder) + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring name = fd.cFileName, lower = Lower(name);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth > 0 && name != L"." && name != L".." && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                Scan(folder + L"\\" + name, depth - 1, out);
            continue;
        }
        bool enabled = true;
        if (EndsWith(lower, kDisabled)) {
            enabled = false;
            name.resize(name.size() - wcslen(kDisabled));
            lower.resize(name.size());
        }
        if (!(ModFile(lower) || (folder.empty() && lower == L"samp.dll")) || Protected(folder, lower)) continue;
        out.push_back({folder, name, enabled, Classify(lower)});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

}  // namespace

std::wstring Item::Path() const { return Dir(folder) + file + (enabled ? L"" : kDisabled); }

std::vector<Item> List() {
    std::vector<Item> out;
    for (const wchar_t* folder : kFolders) Scan(folder, wcscmp(folder, L"modloader") ? 0 : 6, out);
    std::sort(out.begin(), out.end(), [](const Item& a, const Item& b) {
        return a.folder != b.folder ? a.folder < b.folder : Lower(a.file) < Lower(b.file);
    });
    return out;
}

std::vector<Item> Conflicts() {
    std::vector<Item> out;
    for (Item& m : List())
        if (m.enabled && m.conflict != Conflict::None) out.push_back(std::move(m));
    return out;
}

int DisableConflicts(DWORD& error, std::wstring& failed) {
    error = 0;
    int done = 0;
    for (const Item& m : Conflicts()) {
        DWORD err = 0;
        if (SetEnabled(m, false, err)) ++done;
        else if (!error) error = err, failed = m.file;
    }
    return done;
}

S ConflictLabel(Conflict c) {
    return c == Conflict::Project2dfx ? S::ConflictReplaced : c == Conflict::CloseCrash ? S::ConflictRisk : S::ConflictClash;
}

S ConflictReason(Conflict c) {
    switch (c) {
        case Conflict::Project2dfx: return S::ReasonProject2dfx;
        case Conflict::Samp: return S::ReasonSamp;
        case Conflict::Duplicate: return S::ReasonDuplicate;
        case Conflict::Limits: return S::ReasonLimits;
        default: return S::ReasonCloseCrash;
    }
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
        if (EndsWith(lower, L".asi")) {  // its .ini beside it, when it has one
            std::wstring ini = f.substr(0, f.size() - 4) + L".ini", iniName = name.substr(0, name.size() - 4) + L".ini";
            if (GetFileAttributesW(ini.c_str()) != INVALID_FILE_ATTRIBUTES)
                CopyFileW(ini.c_str(), (dir + iniName).c_str(), FALSE);
        }
        ++added;
    }
    return added;
}

const std::vector<Recommended>& RecommendedMods() {
    static const std::vector<Recommended> list = {
        {L"SA - SkyGfx Extended", S::RecSkyGfx, L"https://www.mixmods.com.br/2024/03/sa-skygfx/"},
        {L"Real Traffic Fix v2.2 Beta", S::RecTrafficFix,
         L"https://libertycity.net/files/gta-san-andreas/135698-real-traffic-fix-v2.2-beta.html"},
        {L"Project Props - Map Revival v2.2", S::RecProjectProps,
         L"https://libertycity.net/files/gta-san-andreas/165205-project-props-map-revival-v2.2.html"},
        {L"Baxotic Limit Adjuster", S::RecBaxotic,
         L"https://libertycity.net/files/gta-san-andreas/246566-baxotic-limit-adjuster.html"},
    };
    return list;
}

}  // namespace launcher::mods
