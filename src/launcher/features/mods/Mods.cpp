#include "features/mods/Mods.h"

#include <algorithm>

#include "common/lib/util/Util.h"
#include "entities/game/Game.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/shell/Shell.h"

namespace coop::launcher::mods {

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

// Never listed, never touched: the mod itself (its switch is on the start page)
bool Protected(const std::wstring& folder, const std::wstring& lower) { return folder.empty() && lower == L"coop.asi"; }

std::wstring Dir(const std::wstring& folder) { return folder.empty() ? game::CurrentDir() : game::CurrentDir() + folder + L"\\"; }

Conflict Classify(const std::wstring& lower) {
    // SkyGfx (skygfx.asi, skygfx1.asi, skygfx2.asi): it lives with SA:Together and its Project2DFX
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

// The mod's own window gives way to it (client, app/patches: YieldToWindowMod)
std::wstring WindowMod() {
    for (const Item& m : List()) {
        std::wstring lower = Lower(m.file);
        if (m.enabled && (lower == L"iii.vc.sa.windowedmode.asi" || lower == L"windowedmode.asi")) return m.file;
    }
    return L"";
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

const wchar_t* Label(Conflict c) {
    return c == Conflict::Project2dfx  ? TR(L"Уже в SA:Together", L"Built in already")
           : c == Conflict::CloseCrash ? TR(L"Вылет при выходе", L"Crash on exit")
                                       : TR(L"Конфликт", L"Conflict");
}

const wchar_t* Reason(Conflict c) {
    switch (c) {
    case Conflict::Project2dfx:
        return TR(L"Project2DFX уже встроен в SA:Together. С этим модом огни и дальность обзора применялись бы дважды, поэтому встроенный "
                  L"выключен, пока этот включён.",
                  L"SA:Together has Project2DFX built in. With this one the distant lights and the view distance would be applied twice, so "
                  L"its own stays off while this one is on.");
    case Conflict::Samp:
        return TR(L"SA-MP - другой мультиплеер. Он меняет те же части игры, что и SA:Together, и игра может вылететь при запуске.",
                  L"SA-MP is another multiplayer. It changes the same parts of the game as SA:Together, and the game may crash on start.");
    case Conflict::Duplicate:
        return TR(L"Ещё одна копия coop.asi: игра загрузила бы SA:Together дважды. Нужна только та, что в папке игры.",
                  L"Another copy of coop.asi: the game would load SA:Together twice. Only the one in the game folder belongs.");
    case Conflict::Limits:
        return TR(L"Этот мод расширяет те же пределы игры, что и SA:Together. Они мешают друг другу, и игра может вылететь.",
                  L"This mod raises the same limits of the game as SA:Together. They clash, and the game may crash.");
    default:
        return TR(L"С этим модом игра может вылетать при закрытии. Выключите его, если видите ошибку при выходе.",
                  L"With this mod the game may crash while closing. Turn it off if you see an error on exit.");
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
    return shell::Recycle({item.Path()}) || (error = ERROR_ACCESS_DENIED, false);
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
        EnsureDirectory(dir);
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

}  // namespace coop::launcher::mods
