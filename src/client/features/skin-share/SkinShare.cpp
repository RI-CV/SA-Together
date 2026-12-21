// The players' own skins given to each other (SkinShare.h), the user's wish (08.12): a partner who joined without the
// host's files, or the host without the partner's, saw CJ in place of the skin.
//  * Each game says what it has when it enters a session, when another player joins and when its folder changes: the
//    names, and the size and CRC-32 of each skin's .dff, .txd, .ini and portrait (G_SKIN_FILES, list).
//  * Who lacks one asks for it piece by piece (want, piece), one skin at a time: those somebody wears now (skin::Worn),
//    given up when its player takes it off, and after them the host's pack once the player asked for it, the small ones
//    first. All of them came by themselves at first: the user wished only the worn ones, for the session (08.12). The
//    pieces asked for ahead grow while the ping stays low and shrink when it rises, the sender's too: a host's upload
//    filled with files would make every player lag.
//  * The files are written to coop\skins-incoming and moved once whole and checked, a skin half there is never listed: a
//    worn one to coop\skins-temp, emptied when the session ends, the pack's to coop\skins. Ours are never replaced: one of
//    the same name with other files stays ours, the chat says so once.
//  * A name from the network is made a path only after skin::SafeName, the extensions are these four, nothing that runs.
//    The model is checked before the game gets it, as any own skin's (entities/skin).
//  * The disk is another thread's work: reading hundreds of MB would stand the game still.
//  * Through an older server (protocol 67) a piece goes to everybody and counts as the game's own traffic, 8 MB in 10 s
//    and the sender is kicked: there it goes at 400 KB/s at most.
#include "features/skin-share/SkinShare.h"

#include <windows.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <utility>

#include "common/api/protocol/Protocol.h"
#include "common/lib/ini/Ini.h"
#include "common/lib/log/Log.h"
#include "common/lib/rw-check/RwCheck.h"
#include "common/lib/util/Util.h"
#include "entities/skin/OwnSkins.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"

namespace coop::skinshare {

namespace {
using skin::kFiles;

enum Op : uint8_t { LIST = 1, WANT = 2, PIECE = 3, GONE = 4 };
constexpr uint32_t kPiece = proto::kFilePiece;
constexpr uint32_t kMaxModel = 64u << 20, kMaxIni = 64 * 1024, kPicture = skin::kPortrait * skin::kPortrait * 4;
constexpr size_t kMaxSkins = 512;
constexpr uint64_t kMaxSession = 2ull << 30, kDiskLeft = 300ull << 20;
constexpr uint64_t kSilentMs = 60000;  // the sender's game stands still while it loads a save
constexpr int kTries = 3;
const wchar_t* const kExt[kFiles] = {L".dff", L".txd", L".ini", L".rgba"};

struct File {
    uint32_t size = 0, crc = 0;
};
using Files = std::array<File, kFiles>;
using Paths = std::array<std::wstring, kFiles>;

bool GoodSizes(const Files& f) {
    return f[0].size && f[0].size <= kMaxModel && f[1].size && f[1].size <= kMaxModel && f[2].size <= kMaxIni &&
           (!f[3].size || (f[3].size == kPicture && f[2].size));
}
uint64_t Bytes(const Files& f) { return (uint64_t)f[0].size + f[1].size + f[2].size + f[3].size; }

// ---- the disk's thread: jobs in their order, what they bring back is run on the game's thread (OnFrame)

struct Worker {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::function<void()>> jobs, done;
    bool started = false;
};
Worker& W() {
    static Worker* w = new Worker;  // never destroyed: its thread ends with the process
    return *w;
}

void Job(std::function<void()> f) {
    Worker& w = W();
    std::lock_guard<std::mutex> lock(w.mutex);
    w.jobs.push_back(std::move(f));
    if (!std::exchange(w.started, true))
        std::thread([&w] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            for (;;) {
                std::function<void()> job;
                {
                    std::unique_lock<std::mutex> l(w.mutex);
                    w.wake.wait(l, [&] { return !w.jobs.empty(); });
                    job = std::move(w.jobs.front());
                    w.jobs.pop_front();
                }
                job();
            }
        }).detach();
    w.wake.notify_one();
}
void Done(std::function<void()> f) {  // from a job
    std::lock_guard<std::mutex> lock(W().mutex);
    W().done.push_back(std::move(f));
}

// the worker's own: the file being written, the one read last, the sums known by path, size and time
HANDLE g_write = INVALID_HANDLE_VALUE, g_read = INVALID_HANDLE_VALUE;
std::wstring g_readPath;
struct Sum {
    uint32_t size, crc;
    FILETIME time;
};
std::map<std::wstring, Sum> g_sums;

void CloseFile(HANDLE& h) {
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    h = INVALID_HANDLE_VALUE;
}

HANDLE OpenToRead(const std::wstring& path) {
    return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN,
                       nullptr);
}

File SumOf(const std::wstring& path, uint32_t most) {
    WIN32_FILE_ATTRIBUTE_DATA at;
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &at) || at.nFileSizeHigh || !at.nFileSizeLow ||
        at.nFileSizeLow > most)
        return {};
    if (auto it = g_sums.find(path);
        it != g_sums.end() && it->second.size == at.nFileSizeLow && !CompareFileTime(&it->second.time, &at.ftLastWriteTime))
        return {it->second.size, it->second.crc};
    HANDLE h = OpenToRead(path);
    if (h == INVALID_HANDLE_VALUE) return {};
    File f;
    std::vector<uint8_t> part(1 << 18);
    DWORD n = 0;
    while (ReadFile(h, part.data(), (DWORD)part.size(), &n, nullptr) && n) f.crc = Crc32(part.data(), n, f.crc), f.size += n;
    CloseHandle(h);
    if (f.size != at.nFileSizeLow) return {};
    g_sums[path] = {f.size, f.crc, at.ftLastWriteTime};
    return f;
}

// ---- the game's thread

struct Ours {
    Files files;
    Paths paths;
};
std::map<std::string, Ours> g_ours;
std::map<uint8_t, std::map<std::string, Files>> g_theirs;
bool g_indexed = false, g_indexing = false, g_indexAgain = false;
std::vector<std::string> g_indexNames;  // the folder as it was listed last
uint32_t g_session = 0;                 // what a job brings back belongs to the session that asked
std::set<std::pair<uint8_t, std::string>> g_toldConflict;
uint64_t g_lookMs = 0;

struct Download {
    bool on = false, closing = false;
    uint8_t from = 0;
    std::string name;
    Files files;
    int file = 0;
    uint32_t asked = 0, got = 0, crc = 0;
    uint64_t lastMs = 0;
} g_dl;
float g_window = 2.0f;                    // pieces asked for ahead
uint32_t g_lowOurs = 0, g_lowTheirs = 0;  // the lowest pings seen, ours and the sender's
std::map<std::string, int> g_failed;      // tries that came to nothing; kTries: no more in this session
uint64_t g_cameBytes = 0;
bool g_stopped = false, g_toldTemporary = false, g_toldPack = false, g_toldConsent = false;

std::set<std::string> g_pack;  // the host's skins the player asked for, all of them till the last is here; empty: none
uint8_t g_packFrom = 0;
int g_packCame = 0, g_packLost = 0;
uint64_t g_packBytes = 0;

std::deque<std::pair<uint8_t, Writer>> g_out;  // the pieces read, to go out
std::map<uint8_t, int> g_serving;              // ... and those still being read, by who asked
double g_allow = 0.0;
uint64_t g_allowMs = 0;

std::wstring Incoming() { return Cfg().coopDir + L"skins-incoming\\"; }

Writer Message(uint8_t to, Op op) {
    Writer w(proto::G_SKIN_FILES);
    w.U8(to);
    w.U8(op);
    return w;
}

void SendList() {
    Writer w = Message(proto::kServerId, LIST);
    size_t n = std::min(g_ours.size(), kMaxSkins);
    w.U16((uint16_t)n);
    for (auto& [name, o] : g_ours) {
        if (!n--) break;
        w.Str(name, 64);
        for (const File& f : o.files) w.U32(f.size), w.U32(f.crc);
    }
    Net().Send(proto::CH_BULK, w);
}

const Files* TheirFiles(uint8_t id, const std::string& name) {
    auto it = g_theirs.find(id);
    if (it == g_theirs.end()) return nullptr;
    auto f = it->second.find(name);
    return f == it->second.end() ? nullptr : &f->second;
}

// the skin a player wears is in our folder with other files: each keeps its own and sees its own
void TellConflicts() {
    for (auto& [id, name] : skin::Worn()) {
        const Files* files = TheirFiles(id, name);
        auto it = g_ours.find(name);
        if (!files || it == g_ours.end() || (it->second.files[0].crc == (*files)[0].crc && it->second.files[1].crc == (*files)[1].crc) ||
            !g_toldConflict.insert({id, name}).second)
            continue;
        ui::TheChat().AddSystem(Format(TR("Скин %s у %s другой, чем ваш с тем же именем. Вы видите свой.",
                                          "Skin %s of %s is not the same as yours of that name. You see yours."),
                                       name.c_str(), Net().PeerName(id).c_str()));
    }
}

Pack PackOffer() {
    Pack p;
    auto it = Net().IsHost() ? g_theirs.end() : g_theirs.find(Net().HostId());
    p.coming = !g_pack.empty();
    if (it == g_theirs.end()) return p;
    const auto& own = skin::OwnNames();
    for (auto& [name, files] : it->second)
        if (!std::binary_search(own.begin(), own.end(), name)) ++p.skins, p.bytes += Bytes(files);
    return p;
}

void TellPack() {
    Pack p = g_indexed && !g_toldPack ? PackOffer() : Pack{};
    if (!p.skins) return;
    g_toldPack = true;
    ui::TheChat().AddSystem(Format(TR("У хоста есть скины, которых нет у вас: %d (%.1f МБ). Скачать их: F9, «Скины», вкладка «Игроки».",
                                      "The host has skins you lack: %d (%.1f MB). To download them: F9, Skins, Players tab."),
                                   p.skins, (double)p.bytes / 1048576.0));
}

// what our folder has, summed by the worker; then everybody is told
void Index() {
    if (g_indexing) {
        g_indexAgain = true;
        return;
    }
    g_indexing = true;
    g_indexNames = skin::OwnNames();
    std::vector<std::pair<std::string, Paths>> todo;
    for (const std::string& name : g_indexNames)
        if (skin::SafeName(name)) todo.push_back({name, skin::FilesOf(name)});
    Job([todo = std::move(todo), session = g_session] {
        auto ours = std::make_shared<std::map<std::string, Ours>>();
        uint64_t from = NowMs(), bytes = 0;
        for (auto& [name, paths] : todo) {
            Ours o{{}, paths};
            const uint32_t most[kFiles] = {kMaxModel, kMaxModel, kMaxIni, kPicture};
            for (int i = 0; i < kFiles; ++i) o.files[i] = SumOf(paths[i], most[i]);
            if (o.files[3].size != kPicture || !o.files[2].size) o.files[3] = {};
            if (GoodSizes(o.files)) bytes += Bytes(o.files), ours->emplace(name, std::move(o));
        }
        LOGI("Skins to share: %zu, %llu MB, looked through in %llu ms", ours->size(), (unsigned long long)(bytes >> 20),
             (unsigned long long)(NowMs() - from));
        Done([ours, session] {
            if (session != g_session) return;
            g_indexing = false;
            if (!Net().Online() || !Cfg().skinShare) return;
            g_ours = std::move(*ours);
            g_indexed = true;
            if (std::exchange(g_indexAgain, false)) return Index();
            SendList();
            TellConflicts();
            TellPack();
        });
    });
}

// ---- what comes

bool Lacks(const std::string& name) {
    auto it = g_failed.find(name);
    return !skin::Listed(name) && (it == g_failed.end() || it->second < kTries);
}

// the skins still to come, and from whom: those worn by somebody now, from that player, and the pack's
struct Want {
    uint8_t from;
    bool worn;
};
std::map<std::string, Want> Wanted() {
    std::map<std::string, Want> v;
    for (auto& [id, name] : skin::Worn())
        if (TheirFiles(id, name) && Lacks(name)) v.emplace(name, Want{id, true});
    for (const std::string& name : g_pack)
        if (TheirFiles(g_packFrom, name) && Lacks(name)) v.emplace(name, Want{g_packFrom, false});
    return v;
}

// the mod's own folders only: skins-incoming and skins-temp
void RemoveFolder(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((dir + fd.cFileName).c_str());
    while (FindNextFileW(h, &fd));
    FindClose(h);
    RemoveDirectoryW(dir.c_str());
}

void DropIncoming() {
    Job([dir = Incoming()] {
        CloseFile(g_write);
        RemoveFolder(dir);
    });
}

// after what the worker still moves there
void DropTemporary() {
    skin::ForgetPlayers();
    Job([dir = skin::TemporaryFolder()] { RemoveFolder(dir); });
}

void EndPack() { g_pack.clear(), g_packCame = g_packLost = 0, g_packBytes = 0; }

void TellPackHere() {
    ui::TheChat().AddSystem(Format(TR("Пак хоста получен, скинов: %d. Они во вкладке «Свои».",
                                      "The host's pack is here, skins: %d. They are in the Own tab."), g_packCame));
    if (g_packLost) ui::TheChat().AddError(Format(TR("Не удалось получить скинов: %d.", "Skins that could not be received: %d."), g_packLost));
    EndPack();
}

void Stop(const std::string& why) {  // for this session
    g_stopped = true;
    EndPack();
    g_dl = {};
    DropIncoming();
    ui::TheChat().AddError(why);
}

void GiveUp(const char* why, int tries) {
    LOGW("Skin %s from player %d: %s", g_dl.name.c_str(), g_dl.from, why);
    if ((g_failed[g_dl.name] += tries) >= kTries && g_pack.count(g_dl.name)) ++g_packLost;
    g_dl = {};
    DropIncoming();
}

// The model and the textures of another player's skin are looked at before they go into our folder: the game's reader
// trusts every count in them (common/lib/rw-check). Empty: nothing wrong
std::string CheckFiles(const std::wstring& in, const std::wstring& base) {
    for (int i : {0, 1}) {
        std::vector<uint8_t> bytes;
        std::wstring path = in + base + kExt[i];
        if (!FileExists(path)) continue;
        if (!ReadFileBytes(path, bytes)) return "it could not be read back";
        std::string why = i == 0 ? rwcheck::WhatIsWrongDff(bytes.data(), bytes.size()) : rwcheck::WhatIsWrongTxd(bytes.data(), bytes.size());
        if (!why.empty()) return Format("%s failed the check (%s)", i == 0 ? "the model" : "the textures", why.c_str());
    }
    return "";
}

void Finish() {
    g_dl.closing = true;
    bool keep = g_pack.count(g_dl.name) != 0;
    Job([keep, name = g_dl.name, files = g_dl.files, in = Incoming(), to = keep ? skin::OwnFolder() : skin::TemporaryFolder(),
         session = g_session] {
        CloseFile(g_write);
        std::wstring base = Utf8ToWide(name);
        std::string bad = CheckFiles(in, base);
        if (!bad.empty()) {
            for (int i = 0; i < 4; ++i) DeleteFileW((in + base + kExt[i]).c_str());
            RemoveDirectoryW(in.c_str());
            Done([=] {
                if (session != g_session || !g_dl.on || g_dl.name != name) return;
                GiveUp(bad.c_str(), kTries);  // not asked for again in this game
            });
            return;
        }
        CreateDirectoryW(to.c_str(), nullptr);
        if (files[3].size) {  // its picture's name in the sender's folder may be another
            Ini ini;
            if (ini.Load(in + base + L".ini")) ini.Set("skin", "portrait", name + ".rgba"), ini.Save(in + base + L".ini");
        }
        bool there = FileExists(to + base + L".dff") || FileExists(to + base + L".txd"), ok = !there;
        DWORD error = 0;
        for (int i : {2, 3, 1, 0}) {  // the model last: with it the skin is there
            if (!ok || !files[i].size) continue;
            std::wstring target = to + base + kExt[i];
            if (MoveFileExW((in + base + kExt[i]).c_str(), target.c_str(), MOVEFILE_COPY_ALLOWED)) continue;
            error = GetLastError();
            ok = i >= 2 && FileExists(target);  // an old .ini of ours stays
        }
        if (!ok && !there) DeleteFileW((to + base + L".txd").c_str());  // put there just now
        RemoveDirectoryW(in.c_str());  // empty; the next skin makes it again
        Done([=] {
            if (session != g_session || !g_dl.on || g_dl.name != name) {
                if (ok && keep) skin::Arrived(name, false);
                return;
            }
            if (there) return GiveUp("its files are in our folder already", kTries);
            if (!ok)
                return Stop(Format(TR("Скин не записался в папку coop\\skins (ошибка %lu). Загрузка скинов остановлена.",
                                      "A skin could not be written to coop\\skins (error %lu). Downloading skins has stopped."), error));
            LOGI("Skin %s came from player %d (%llu KB)", name.c_str(), g_dl.from, (unsigned long long)(Bytes(files) >> 10));
            skin::Arrived(name, !keep);
            std::string why;
            if (!keep && g_pack.count(name)) skin::Keep(name, why);  // the pack was asked for while it was moved
            g_cameBytes += Bytes(files);
            if (keep && !g_pack.empty()) ++g_packCame, g_packBytes += Bytes(files);
            if (!keep && !std::exchange(g_toldTemporary, true))
                ui::TheChat().AddSystem(Format(TR("Скин %s загружен на эту игру. Сохранить его: F9, «Скины», вкладка «Игроки».",
                                                  "The skin of %s is here for this session. To keep it: F9, Skins, Players tab."),
                                               Net().PeerName(g_dl.from).c_str()));
            g_dl = {};
        });
    });
}

// asks for the pieces the window lets out; a whole file is checked and the next one begun
void Pump() {
    while (g_dl.on && !g_dl.closing) {
        const File& f = g_dl.files[g_dl.file];
        if (g_dl.got == f.size) {
            if (f.size && g_dl.crc != f.crc) return GiveUp("a file came damaged or was changed meanwhile", kTries);
            g_dl.asked = g_dl.got = g_dl.crc = 0;
            if (++g_dl.file == kFiles) return Finish();
            continue;
        }
        if (g_dl.asked >= f.size || g_dl.asked - g_dl.got >= (uint32_t)g_window * kPiece) return;
        Writer w = Message(g_dl.from, WANT);
        w.Str(g_dl.name, 64);
        w.U8((uint8_t)g_dl.file);
        w.U32(g_dl.asked);
        Net().Send(proto::CH_BULK, w);
        g_dl.asked = std::min(g_dl.asked + kPiece, f.size);
    }
}

// In a public game the others' skins come only with the player's yes (F9, «Skins de otros jugadores en partidas públicas»)
bool MayDownload() {
    const bool publicGame = Net().IsHost() ? Cfg().lobbyPublic : Cfg().publicSession;
    return !publicGame || Cfg().skinPublicConsent;
}

void Next() {
    if (!MayDownload()) {
        if (!std::exchange(g_toldConsent, true))
            ui::TheChat().AddSystem(TR("Это открытая игра: чужие скины не загружаются, пока вы не разрешите это в F9, «Игра».",
                                       "This is a public game: other players' skins are not downloaded until you allow it in F9, Game."));
        return;
    }
    auto wanted = Wanted();
    if (!g_pack.empty() && std::none_of(wanted.begin(), wanted.end(), [](auto& w) { return g_pack.count(w.first); })) {
        TellPackHere();
    }
    if (wanted.empty()) return;
    if (!g_pack.empty() && skin::OwnNames().size() >= kMaxSkins) {
        EndPack();
        return ui::TheChat().AddError(TR("В папке coop\\skins уже 512 скинов. Загрузка пака остановлена.",
                                         "coop\\skins already has 512 skins. Downloading the pack has stopped."));
    }
    auto pick = wanted.begin();
    auto order = [](const auto& w) { return std::pair(!w.second.worn, Bytes(*TheirFiles(w.second.from, w.first))); };
    for (auto it = wanted.begin(); it != wanted.end(); ++it)
        if (order(*it) < order(*pick)) pick = it;
    const Files& files = *TheirFiles(pick->second.from, pick->first);
    ULARGE_INTEGER left{};
    if (!GetDiskFreeSpaceExW(skin::OwnFolder().c_str(), &left, nullptr, nullptr)) left.QuadPart = ~0ull;
    if (left.QuadPart < Bytes(files) + kDiskLeft)
        return Stop(TR("На диске мало места. Загрузка скинов остановлена.", "The disk is almost full. Downloading skins has stopped."));
    if (g_cameBytes + Bytes(files) > kMaxSession)
        return Stop(TR("За эту игру получено 2 ГБ скинов. Остальные придут в следующий раз.",
                       "2 GB of skins came in this game. The rest will come next time."));
    g_dl = {};
    g_dl.on = true;
    g_dl.from = pick->second.from;
    g_dl.name = pick->first;
    g_dl.files = files;
    g_dl.lastMs = NowMs();
    Pump();
}

void HandlePiece(uint8_t from, Reader& r) {
    std::string name = r.Str(64);
    uint8_t file = r.U8();
    uint32_t offset = r.U32(), theirs = r.U16();
    auto bytes = std::make_shared<std::vector<uint8_t>>(r.Bytes(kPiece));
    // of a skin given up meanwhile, or never asked for
    if (!r.Ok() || !g_dl.on || g_dl.closing || from != g_dl.from || name != g_dl.name || file != g_dl.file || offset != g_dl.got ||
        g_dl.asked <= offset || bytes->size() != std::min(kPiece, g_dl.files[file].size - offset))
        return;
    g_dl.crc = Crc32(bytes->data(), bytes->size(), g_dl.crc);
    g_dl.got += (uint32_t)bytes->size();
    g_dl.lastMs = NowMs();
    Job([bytes, offset, path = Incoming() + Utf8ToWide(name) + kExt[file], dir = Incoming(), session = g_session] {
        if (!offset) {
            CloseFile(g_write);
            CreateDirectoryW(dir.c_str(), nullptr);
            g_write = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
        DWORD n = 0;
        if (g_write != INVALID_HANDLE_VALUE && WriteFile(g_write, bytes->data(), (DWORD)bytes->size(), &n, nullptr) && n == bytes->size())
            return;
        DWORD error = GetLastError();
        Done([=] {
            if (session == g_session && !g_stopped)
                Stop(Format(TR("Скин не записался на диск (ошибка %lu). Загрузка скинов остановлена.",
                               "A skin could not be written to the disk (error %lu). Downloading skins has stopped."), error));
        });
    });
    // The line: what we ask for ahead waits in front of the game's own messages. Our ping tells of our line, the sender's of
    // its own (a host's game is at 0 ms from its server: a partner's full upload shows in the partner's ping only)
    uint32_t ours = std::max(Net().Rtt(), 1u);
    theirs = std::max(theirs, 1u);
    g_lowOurs = g_lowOurs ? std::min(g_lowOurs, ours) : ours;
    g_lowTheirs = g_lowTheirs ? std::min(g_lowTheirs, theirs) : theirs;
    uint32_t rise = std::max(ours - g_lowOurs, theirs - g_lowTheirs);
    if (rise > 120) g_window *= 0.7f;
    else if (rise < 50) g_window += 0.1f;
    g_window = std::clamp(g_window, 1.0f, core::IsInGame() ? 4.0f : 8.0f);
    Pump();
}

// ---- what goes

void HandleWant(uint8_t from, Reader& r) {
    std::string name = r.Str(64);
    uint8_t file = r.U8();
    uint32_t offset = r.U32();
    if (!r.Ok() || file >= kFiles || offset % kPiece) return;
    auto it = g_ours.find(name);
    if (it == g_ours.end() || offset >= it->second.files[file].size) {
        Writer w = Message(from, GONE);
        w.Str(name, 64);
        return Net().Send(proto::CH_BULK, w);
    }
    if (g_serving[from] >= 32) return;  // nobody asks for so many ahead
    ++g_serving[from];
    uint32_t size = std::min(kPiece, it->second.files[file].size - offset);
    bool last = offset + size == it->second.files[file].size;
    Job([=, path = it->second.paths[file], session = g_session] {
        if (path != g_readPath || g_read == INVALID_HANDLE_VALUE) CloseFile(g_read), g_read = OpenToRead(path), g_readPath = path;
        auto bytes = std::make_shared<std::vector<uint8_t>>(size);
        LARGE_INTEGER at;
        at.QuadPart = offset;
        DWORD n = 0;
        bool ok = g_read != INVALID_HANDLE_VALUE && SetFilePointerEx(g_read, at, nullptr, FILE_BEGIN) &&
                  ReadFile(g_read, bytes->data(), size, &n, nullptr) && n == size;
        if (last) CloseFile(g_read);  // held open, the player could not replace it
        Done([=] {
            if (session != g_session || !g_serving.count(from)) return;
            --g_serving[from];
            Writer w = Message(from, ok ? PIECE : GONE);
            w.Str(name, 64);
            if (ok) {
                w.U8(file);
                w.U32(offset);
                w.U16((uint16_t)std::min<uint32_t>(Net().Rtt(), 65535));
                w.Bytes(bytes->data(), bytes->size());
            }
            g_out.push_back({from, std::move(w)});
        });
    });
}

void HandleList(uint8_t from, Reader& r) {
    std::map<std::string, Files> skins;
    uint16_t n = r.U16();
    for (int i = 0; i < n && r.Ok(); ++i) {
        std::string name = r.Str(64);
        Files f;
        for (File& one : f) one.size = r.U32(), one.crc = r.U32();
        if (r.Ok() && skins.size() < kMaxSkins && skin::SafeName(name) && GoodSizes(f)) skins.emplace(name, f);
    }
    if (!r.Ok()) return;
    LOGI("Player %d has %zu skins of its own", from, skins.size());
    g_theirs[from] = std::move(skins);
    TellConflicts();
    TellPack();
}

void Handle(uint8_t from, Reader& r) {
    uint8_t to = r.U8(), op = r.U8();
    if (!r.Ok() || !Cfg().skinShare || (to != proto::kServerId && to != Net().MyId())) return;
    if (op == LIST) HandleList(from, r);
    else if (op == WANT) HandleWant(from, r);
    else if (op == PIECE) HandlePiece(from, r);
    else if (op == GONE && g_dl.on && !g_dl.closing && from == g_dl.from && r.Str(64) == g_dl.name) GiveUp("the sender has it no more", kTries);
}

void Deliver(uint64_t now) {
    bool fast = Net().FileRelay();
    g_allow = std::min(g_allow + (double)(now - std::exchange(g_allowMs, now)) * 400.0, 64.0 * 1024.0);
    while (!g_out.empty() && (fast || g_allow > 0.0)) {
        g_allow = fast ? 0.0 : g_allow - (double)g_out.front().second.Size();
        Net().Send(proto::CH_BULK, g_out.front().second);
        g_out.pop_front();
    }
}

void Reset() {
    ++g_session;
    g_ours.clear(), g_theirs.clear(), g_toldConflict.clear(), g_failed.clear(), g_out.clear(), g_serving.clear(), g_indexNames.clear();
    g_indexed = g_indexing = g_indexAgain = g_stopped = g_toldTemporary = g_toldPack = g_toldConsent = false;
    EndPack();
    g_dl = {};
    g_window = 2.0f;
    g_lowOurs = g_lowTheirs = 0;
    g_cameBytes = 0;
}

class SkinShare : public Module {
public:
    const char* Name() const override { return "SkinShare"; }
    void OnInstallHooks() override { Net().SetHandler(proto::G_SKIN_FILES, &Handle); }

    void OnSessionStart() override {
        Reset();
        DropIncoming(), DropTemporary();  // left by a game that crashed
        if (Cfg().skinShare) Index();
    }
    void OnSessionEnd() override {
        Reset();
        DropIncoming(), DropTemporary();
    }
    void OnGameExit() override {  // the worker ends with the process: here and now
        skin::ForgetPlayers();
        RemoveFolder(skin::TemporaryFolder());
    }
    void OnPeerJoin(uint8_t) override {
        if (Cfg().skinShare) Index();
    }
    void OnPeerLeave(uint8_t id) override {
        g_theirs.erase(id), g_serving.erase(id);
        std::erase_if(g_toldConflict, [id](auto& t) { return t.first == id; });
        if (g_packFrom == id) EndPack();
        std::erase_if(g_out, [id](auto& p) { return p.first == id; });
        if (g_dl.on && !g_dl.closing && g_dl.from == id) g_dl = {}, DropIncoming();  // another player may have it
    }

    void OnFrame() override {
        std::deque<std::function<void()>> done;
        {
            std::lock_guard<std::mutex> lock(W().mutex);
            done.swap(W().done);
        }
        for (auto& f : done) f();
        if (!Net().Online()) return;
        uint64_t now = NowMs();
        if (!Cfg().skinShare) {  // turned off meanwhile
            if (g_dl.on && !g_dl.closing) g_dl = {}, DropIncoming();
            g_out.clear(), g_serving.clear();
            g_indexed = false;
            EndPack();
            return;
        }
        Deliver(now);
        if (now - g_lookMs >= 1000) {
            g_lookMs = now;
            if (g_indexed) TellConflicts();
            // the F4 window read the folder anew, skins came, or sharing was turned on: told once all that comes is in
            if (!g_dl.on && !g_indexing && (!g_indexed || g_indexNames != skin::OwnNames()) && (g_stopped || Wanted().empty())) Index();
        }
        if (g_stopped || g_dl.closing) return;
        if (g_dl.on && now - g_dl.lastMs > kSilentMs) GiveUp("nothing came for a minute", 1);
        if (g_dl.on) {  // taken off meanwhile; or one of the pack while somebody stands here as CJ for want of another
            auto wanted = Wanted();
            auto it = wanted.find(g_dl.name);
            if (it == wanted.end() || (!it->second.worn && std::any_of(wanted.begin(), wanted.end(), [](auto& w) { return w.second.worn; }))) {
                LOGI("Skin %s: left for now", g_dl.name.c_str());
                g_dl = {};
                DropIncoming();
            }
        }
        if (!g_dl.on) Next();
    }
} g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;
}  // namespace

std::string Status() {
    if (!g_dl.on) return "";
    uint64_t here = g_dl.got;
    for (int i = 0; i < g_dl.file && i < kFiles; ++i) here += g_dl.files[i].size;
    if (!g_pack.count(g_dl.name))
        return Format(TR("Загружаем скин %s (%d%%)", "Downloading the skin of %s (%d%%)"), Net().PeerName(g_dl.from).c_str(),
                      (int)(here * 100 / std::max<uint64_t>(Bytes(g_dl.files), 1)));
    uint64_t left = 0;
    int skins = 0;
    for (const std::string& name : g_pack)
        if (const Files* f = TheirFiles(g_packFrom, name); f && Lacks(name)) left += Bytes(*f), ++skins;
    return Format(TR("Загружаем пак хоста: %d из %d (%d%%)", "Downloading the host's pack: %d of %d (%d%%)"), g_packCame + 1,
                  g_packCame + std::max(skins, 1),
                  (int)std::min<uint64_t>(100, (g_packBytes + here) * 100 / std::max<uint64_t>(g_packBytes + left, 1)));
}

Pack HostPack() { return Net().Online() && Cfg().skinShare ? PackOffer() : Pack{}; }

std::string GetHostPack() {
    std::string why;
    if (!HostPack().skins) return why;
    uint8_t host = Net().HostId();
    EndPack();
    g_packFrom = host;
    g_stopped = false;
    g_failed.clear();
    const auto temporary = skin::Temporary();  // what is here for the session is not downloaded again
    for (const std::string& name : temporary)
        if (TheirFiles(host, name) && skin::Keep(name, why)) ++g_packCame;
    for (auto& [name, files] : g_theirs[host])
        if (Lacks(name)) g_pack.insert(name);
    LOGI("The host's pack asked for: %zu skins to come, %d were here", g_pack.size(), g_packCame);
    if (g_pack.empty() && g_packCame) TellPackHere();
    return why;
}

void StopHostPack() { EndPack(); }

}  // namespace coop::skinshare
