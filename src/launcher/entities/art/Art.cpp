#include "entities/art/Art.h"

#include <windows.h>

#include <algorithm>

#include "common/lib/ini/Ini.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "shared/lib/paths/Paths.h"
#include "shared/lib/res/Resources.h"
#include "shared/lib/shell/Shell.h"

namespace coop::launcher::art {

using gfx::Pic;

namespace {
constexpr size_t kMost = 60;  // pictures of the folder the menu takes
constexpr const char* kModes[] = {"game", "own", "mixed"};
constexpr const char* kKindNames[] = {"hero", "back", "viewer"};
constexpr const wchar_t* kFolders[] = {L"personajes", L"fondos", L"skins"};

std::vector<Item> g_items;
Mode g_mode = Mode::Game;
int g_chosen = -1;

std::wstring Root() { return paths::Data() + L"arte\\"; }
std::wstring IniPath() { return Root() + L"arte.ini"; }
std::wstring PathOf(const Item& i) { return Folder(i.kind) + i.file; }

// A name no file of the folder has yet
std::wstring FreeName(Kind kind, const std::wstring& stem, const std::wstring& ext) {
    std::wstring name = stem + ext;
    for (int i = 2; FileExists(Folder(kind) + name); ++i) name = stem + L"-" + std::to_wstring(i) + ext;
    return name;
}

bool IsPicture(const std::wstring& file) {
    size_t dot = file.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    for (const wchar_t* ext : {L".png", L".jpg", L".jpeg", L".bmp"})
        if (_wcsicmp(file.c_str() + dot, ext) == 0) return true;
    return false;
}

bool SameName(const std::wstring& a, const std::wstring& b) { return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL; }

void Look(const Item& i) {
    if (i.state != Item::State::Ready) return;
    gfx::View view;
    if (i.kind != Kind::Hero) view = {1 + 2 * i.size, i.x, i.y, true};
    gfx::Gfx().Look(i.pic, view);
}

std::vector<int> Of(Kind kind) {
    std::vector<int> out;
    if (g_mode == Mode::Game) return out;
    for (size_t i = 0; i < g_items.size(); ++i)
        if (g_items[i].kind == kind && !g_items[i].hidden && Ready(g_items[i])) out.push_back((int)i);
    return out;
}
}  // namespace

std::wstring Folder(Kind kind) { return Root() + kFolders[(int)kind] + L"\\"; }

std::vector<Item>& All() { return g_items; }
Mode Current() { return g_mode; }
int& Chosen() { return g_chosen; }

void SetMode(Mode mode) {
    g_mode = mode;
    Save();
}

void Load() {
    g_items.clear();
    Ini ini;
    if (ini.Load(IniPath())) {
        std::string mode = ini.Get("art", "mode");
        for (int i = 0; i < 3; ++i)
            if (mode == kModes[i]) g_mode = (Mode)i;
        int count = std::min(ini.GetInt("pictures", "count", 0), (int)kMost);
        for (int i = 1; i <= count; ++i) {
            const std::string n = std::to_string(i);
            Item item;
            item.file = Utf8ToWide(ini.Get("pictures", "file" + n));
            // a plain name of this folder, nothing that leads out of it
            if (item.file.find_first_of(L"\\/:") != std::wstring::npos || !IsPicture(item.file)) continue;
            std::string kind = ini.Get("pictures", "kind" + n);
            for (int k = 0; k < kKinds; ++k)
                if (kind == kKindNames[k]) item.kind = (Kind)k;
            item.hidden = ini.GetBool("pictures", "hidden" + n, false);
            auto part = [&](const char* key, float def) {
                float v = ini.GetFloat("pictures", key + n, def);
                return v >= 0 && v <= 1 ? v : def;
            };
            item.size = part("size", item.kind == Kind::Hero ? 0.5f : 0.0f), item.x = part("x", 0.5f), item.y = part("y", item.kind == Kind::Hero ? 0.0f : 0.5f);
            g_items.push_back(std::move(item));
        }
    }
    Refresh();
}

void Refresh() {
    struct File {
        std::wstring name;
        Kind kind;
        uint64_t stamp;
        bool known = false;
    };
    std::vector<File> files;
    for (int k = 0; k < kKinds; ++k) {
        const std::wstring folder = Folder((Kind)k);
        EnsureDirectory(folder);  // the player finds where each picture goes
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((folder + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !IsPicture(fd.cFileName)) continue;
            uint64_t time = (uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32 | fd.ftLastWriteTime.dwLowDateTime;
            files.push_back({fd.cFileName, (Kind)k, time ^ (uint64_t)fd.nFileSizeLow << 20});
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    const size_t had = g_items.size();
    std::erase_if(g_items, [&](Item& i) {
        auto f = std::find_if(files.begin(), files.end(), [&](const File& f) { return f.kind == i.kind && SameName(f.name, i.file); });
        const bool gone = f == files.end() || f->known;
        if (!gone) f->known = true;
        if (gone || (i.stamp && i.stamp != f->stamp)) {
            if (i.state == Item::State::Ready) gfx::Gfx().Drop(i.pic);
            i.state = Item::State::Unread;
        }
        if (!gone) i.stamp = f->stamp;
        return gone;
    });
    bool changed = g_items.size() != had;
    if (changed) g_chosen = -1;
    for (const File& f : files) {
        if (f.known || g_items.size() >= kMost) continue;
        Item item;  // put there by hand
        item.file = f.name, item.kind = f.kind, item.stamp = f.stamp;
        Reset(item);
        g_items.push_back(std::move(item));
        changed = true;
    }
    if (changed) Save();
}

void Save() {
    EnsureDirectory(Root());
    Ini ini;
    ini.Set("art", "mode", kModes[(int)g_mode]);
    ini.SetInt("pictures", "count", (int)g_items.size());
    for (size_t i = 0; i < g_items.size(); ++i) {
        const Item& it = g_items[i];
        const std::string n = std::to_string(i + 1);
        ini.Set("pictures", "file" + n, WideToUtf8(it.file));
        ini.Set("pictures", "kind" + n, kKindNames[(int)it.kind]);
        ini.SetInt("pictures", "hidden" + n, it.hidden);
        ini.Set("pictures", "size" + n, Format("%.3f", it.size));
        ini.Set("pictures", "x" + n, Format("%.3f", it.x));
        ini.Set("pictures", "y" + n, Format("%.3f", it.y));
    }
    if (!ini.Save(IniPath())) LOGW("Art: arte.ini was not written");
}

bool Ready(Item& item) {
    if (item.state == Item::State::Unread) {
        bool clear;
        gfx::Loaded r = gfx::Gfx().Load(PathOf(item), item.pic, clear);
        item.state = r == gfx::Loaded::Ok ? Item::State::Ready : r == gfx::Loaded::TooBig ? Item::State::TooBig : Item::State::Damaged;
        if (r != gfx::Loaded::Ok) LOGW("Art: %s is not shown (%s)", WideToUtf8(item.file).c_str(), r == gfx::Loaded::TooBig ? "too big" : "damaged");
        Look(item);
    }
    return item.state == Item::State::Ready;
}

void Changed(Item& item) { Look(item); }

bool Move(Item& item, Kind kind) {
    if (kind == item.kind) return true;
    const size_t dot = item.file.find_last_of(L'.');
    EnsureDirectory(Folder(kind));
    const std::wstring name = FreeName(kind, item.file.substr(0, dot), item.file.substr(dot));
    if (!MoveFileW(PathOf(item).c_str(), (Folder(kind) + name).c_str())) return false;
    item.file = name, item.kind = kind;
    Reset(item);
    Save();
    return true;
}

void Reset(Item& item) {
    item.size = item.kind == Kind::Hero ? 0.5f : 0.0f;
    item.x = 0.5f, item.y = item.kind == Kind::Hero ? 0.0f : 0.5f;
    Look(item);
}

Place PlaceOf(const Item& item) {
    // as high as the game's characters, and no wider than the place right of the menu
    float aspect = gfx::Gfx().Aspect(item.pic), h = std::min(651.0f, 640.0f / aspect) * (0.5f + item.size);
    return {item.pic, (0.5f - item.x) * 800, h * aspect, h, item.y * 600};  // only down: lifted, its cut lower edge would show
}

Added Add(const std::vector<std::wstring>& files, Kind kind) {
    Added out;
    EnsureDirectory(Folder(kind));
    for (const std::wstring& from : files) {
        std::wstring name = from.substr(from.find_last_of(L'\\') + 1);
        Item item;
        bool clear = false;
        gfx::Loaded r = g_items.size() >= kMost ? gfx::Loaded::TooBig : gfx::Gfx().Load(from, item.pic, clear);
        if (r != gfx::Loaded::Ok) {
            (r == gfx::Loaded::TooBig ? out.tooBig : out.damaged).push_back(name);
            continue;
        }
        // the copy is what was read: no larger than the menu needs, nothing of a photograph's hidden data in it
        std::wstring stem = name.substr(0, name.find_last_of(L'.'));
        if (stem.size() > 60) stem.resize(60);
        item.kind = kind;
        item.file = FreeName(kind, stem, L".png");
        if (!gfx::Gfx().Save(item.pic, PathOf(item))) {
            DeleteFileW(PathOf(item).c_str());
            gfx::Gfx().Drop(item.pic);
            out.error = true;
            break;
        }
        item.state = Item::State::Ready;
        if (kind == Kind::Hero && !clear) out.solid.push_back(name);
        Reset(item);
        g_items.push_back(std::move(item));
        ++out.count;
    }
    if (out.count) Save();
    return out;
}

Originals SaveOriginals() {
    static constexpr struct {
        const wchar_t *resource, *file;
        Kind kind;
    } kOfGame[] = {
        {L"PIC_SCREEN01", L"screen01.png", Kind::Hero}, {L"PIC_SCREEN02", L"screen02.png", Kind::Hero}, {L"PIC_SCREEN04", L"screen04.png", Kind::Hero},
        {L"PIC_SCREEN07", L"screen07.png", Kind::Hero}, {L"PIC_SCREEN09", L"screen09.png", Kind::Hero}, {L"PIC_SCREEN11", L"screen11.png", Kind::Hero},
        {L"PIC_SCREEN14", L"screen14.png", Kind::Hero}, {L"PIC_SCREEN15", L"screen15.png", Kind::Hero}, {L"PIC_BACK2", L"back2.jpg", Kind::Back},
        {L"PIC_BACK3", L"back3.jpg", Kind::Back},       {L"PIC_BACK4", L"back4.jpg", Kind::Back},       {L"PIC_BACK5", L"back5.jpg", Kind::Back},
        {L"PIC_BACK6", L"back6.jpg", Kind::Back},       {L"PIC_BACK7", L"back7.jpg", Kind::Back},       {L"PIC_BACK8", L"back8.jpg", Kind::Back},
        {L"PIC_GROVE", L"grove.jpg", Kind::Viewer},
    };
    Originals out;
    Refresh();  // makes the folders
    for (const auto& p : kOfGame) {
        const std::wstring path = Folder(p.kind) + p.file;
        if (FileExists(path)) {
            ++out.kept;
            continue;
        }
        if (g_items.size() >= kMost) {
            out.full = true;
            break;
        }
        const auto data = res::Bytes(p.resource);
        if (data.empty() || !WriteFileBytes(path, data.data(), data.size(), false)) {
            out.error = true;
            break;
        }
        Item item;
        item.file = p.file, item.kind = p.kind, item.hidden = true;
        Reset(item);
        g_items.push_back(std::move(item));
        ++out.written;
    }
    if (out.written) Save();
    return out;
}

bool Remove(int index) {
    if (index < 0 || index >= (int)g_items.size()) return false;
    const Item item = g_items[index];
    if (!shell::Recycle({PathOf(item)})) return false;
    if (item.state == Item::State::Ready) gfx::Gfx().Drop(item.pic);
    g_items.erase(g_items.begin() + index);
    g_chosen = -1;
    Save();
    return true;
}

std::vector<int> Heroes() { return Of(Kind::Hero); }

Pic Backdrop(Pic game) {
    std::vector<int> own = Of(Kind::Back);
    // each screen keeps its picture: the main one has the first of the player's; mixed, every second screen the game's
    int screen = (int)Pic::Back8 - (int)game;
    if (own.empty() || screen < 0 || game < Pic::Back2 || (g_mode == Mode::Mixed && screen % 2)) return game;
    if (g_mode == Mode::Mixed) screen /= 2;
    return g_items[own[screen % own.size()]].pic;
}

Pic Stage() {
    std::vector<int> own = Of(Kind::Viewer);
    return own.empty() ? Pic::Grove : g_items[own.front()].pic;
}

}  // namespace coop::launcher::art
