// The host's modloader vehicles and textures against a partner's, the user's wish (08.12): files like these are not sent,
// the partner is told what to install before it can play.
//  * The host gives its list to the server (C_MODS) as it enters the session; a partner gets it right after the welcome,
//    before the host's world (S_MODS). Files are matched by name, wherever in modloader they lie.
//  * Something missing: with mod_check = 2 the partner leaves before the world loads, with 1 it is told and plays. All of
//    it goes to coop\missing-mods.txt, the window has room for the first few mods.
//  * A file of the same name and another size is another version of it: the partner is told and plays.
//  * A model modloader adds under the name of one of the host's own skins is left out: those are sent (skin-share).
#include <windows.h>

#include <utility>

#include "common/api/protocol/Protocol.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/mods/Mods.h"
#include "entities/session/Flow.h"
#include "entities/skin/OwnSkins.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"

namespace coop {

namespace {
constexpr uint8_t kFormat = 1;
constexpr size_t kMaxName = 780;  // 260 characters in UTF-8

std::wstring MissingPath() { return Cfg().coopDir + L"missing-mods.txt"; }

void SendOurs() {
    if (!Net().IsHost() || !Cfg().modCheck) return;
    Writer list;
    list.U8(kFormat);
    list.U8((uint8_t)Cfg().modCheck);
    size_t sent = 0, left = 0;
    for (auto& [mod, files] : mods::Read())
        for (auto& [file, f] : files) {
            if (skin::Listed(file.substr(0, file.rfind('.')))) continue;
            if (list.Size() + mod.size() + file.size() + 16 > proto::kMaxModList) {
                ++left;
                continue;
            }
            list.Bool(true);
            list.Str(mod, kMaxName);
            list.Str(file, kMaxName);
            list.U32(f.size);
            list.Bool(f.vehicle);
            ++sent;
        }
    list.Bool(false);
    if (left) LOGW("Mods: %zu files did not fit into the list for the partners", left);
    Writer w(proto::C_MODS);
    w.Bytes(list.Data(), list.Size());
    Net().Send(proto::CH_RELIABLE, w);
    LOGI("Mods: %zu files told to the server for the partners", sent);
}

// another game's text in our window and file: one line, no colour codes
std::string Plain(std::string s) {
    std::erase_if(s, [](char c) { return (unsigned char)c < 0x20 || c == '{' || c == '}'; });
    return s;
}

// "Infernus HD" (infernus.dff, infernus.txd), "Roads" (12 files)
std::string Short(const mods::List& list, size_t most) {
    std::string out;
    size_t n = 0;
    for (auto& [mod, files] : list) {
        if (n++ == most) {
            out += Format(TR(" и ещё модов: %zu", " and %zu more"), list.size() - most);
            break;
        }
        std::string names;
        if (files.size() <= 3)
            for (auto& [file, f] : files) names += (names.empty() ? "" : ", ") + file;
        else names = Format(TR("файлов: %zu", "%zu files"), files.size());
        out += (out.empty() ? "\"" : ", \"") + mod + "\" (" + names + ")";
    }
    return out;
}

void WriteList(const mods::List& missing) {
    std::string text = "\xEF\xBB\xBF";
    text += TR("Моды хоста, которых нет в вашей папке modloader:\r\n", "The host's mods your modloader folder lacks:\r\n");
    for (auto& [mod, files] : missing) {
        text += "\r\n" + mod + "\r\n";
        for (auto& [file, f] : files) text += "    " + file + (f.vehicle ? TR(" (транспорт)", " (vehicle)") : "") + "\r\n";
    }
    WriteFileBytes(MissingPath(), text.data(), text.size(), false);
}

void Compare(Reader& r) {
    uint8_t format = r.U8(), mode = r.U8();
    if (!r.Ok() || format != kFormat) return;
    mods::Files ours;
    for (auto& [mod, files] : mods::Read()) ours.insert(files.begin(), files.end());
    mods::List missing, other;
    size_t all = 0, lacks = 0;
    while (r.Ok() && r.Bool()) {
        std::string mod = Plain(r.Str(kMaxName)), file = Plain(r.Str(kMaxName));
        mods::File f;
        f.size = r.U32();
        f.vehicle = r.Bool();
        if (!r.Ok()) break;
        ++all;
        auto it = ours.find(file);
        if (it == ours.end()) missing[mod][file] = f, ++lacks;
        else if (it->second.size != f.size) other[mod][file] = f;
    }
    if (!r.Ok()) return;
    LOGI("Mods: the host has %zu files, we lack %zu in %zu mods, another version in %zu mods", all, lacks, missing.size(), other.size());
    DeleteFileW(MissingPath().c_str());  // an earlier game's
    if (!missing.empty()) {
        WriteList(missing);
        bool playing = flow::GetPhase() == flow::Phase::Playing;  // the host changed meanwhile: nobody is thrown out of a game
        if (mode == 2 && !playing)
            return flow::Refuse(Format(TR("У вас нет модов хоста: %s. Установите их в папку modloader, перезапустите игру и подключитесь "
                                          "снова. Полный список: coop\\missing-mods.txt.",
                                          "You lack the host's mods: %s. Install them in the modloader folder, restart the game and join "
                                          "again. The full list: coop\\missing-mods.txt."),
                                       Short(missing, 5).c_str()));
        ui::TheChat().AddError(Format(TR("У вас нет модов хоста: %s. Полный список: coop\\missing-mods.txt.",
                                         "You lack the host's mods: %s. The full list: coop\\missing-mods.txt."),
                                      Short(missing, 3).c_str()));
    }
    if (!other.empty())
        ui::TheChat().AddSystem(Format(TR("У вас другая версия модов хоста: %s.", "Your version of these mods differs from the host's: %s."),
                                       Short(other, 3).c_str()));
}

class ModCheck : public Module {
public:
    const char* Name() const override { return "ModCheck"; }
    void OnInstallHooks() override { Net().onMods = &Compare; }
    void OnFrame() override { mods::Start(); }  // the first one: the hooks are installed in DllMain
    void OnSessionStart() override { SendOurs(); }
    void OnHostChanged(uint8_t) override { SendOurs(); }
} g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;
}  // namespace

}  // namespace coop
