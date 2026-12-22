#include "features/lobby/Lobby.h"

#include <windows.h>

#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#include "common/api/lobby/HostIdentity.h"
#include "common/api/lobby/Favorites.h"
#include "common/api/lobby/Lobby.h"
#include "common/api/nat-traversal/NatTraversal.h"
#include "common/api/protocol/Protocol.h"
#include "common/config/version/Version.h"
#include "common/lib/log/Log.h"
#include "common/lib/save/SaveTitle.h"
#include "common/lib/util/Util.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"
#include "shared/ui/input/Input.h"

namespace coop::lobbyhost {

namespace {

constexpr uint64_t kAskKeptMs = 60000;  // a request not answered in a minute is dropped (the launcher waits 75 s)
constexpr size_t kMaxAsks = 8;          // a flood of requests asks no more than this

struct Pending {
    lobby::Ask ask;
    uint64_t until = 0;
    bool friendNow = false;  // a trusted friend, and the host lets them in at once: answered on the game's thread
};

std::mutex g_mutex;
std::deque<Pending> g_asks;  // filled by the signalling threads, answered on the game's
lobby::Session g_session;    // the key, the id and the end secret of this hosting
std::unique_ptr<nat::SignalHub> g_hub;
// The request on screen: Y and N take it only after it stood there a second (the security check of 09.12: a request that
// came as the host pressed Y for something else would take the yes, and a stranger would get the code and the password)
constexpr uint64_t kAnswerAfterMs = 1000;
std::string g_shownReply;
uint64_t g_shownSince = 0, g_shownMs = 0;
uint64_t g_nextAnnounce = 0, g_lastAnnounce = 0;
bool g_changed = false;  // the places or the save changed since the last announcement
std::string g_mission;  // the title of the save the host loaded: the list shows how far its story is
bool g_started = false;  // an earlier run's game ended in the list, if it fell there
bool g_byLink = false;   // the invite link was copied: requests by it, until this server ends
bool g_listed = false;   // announced in the list: its end goes there

identity::Key g_key;     // our lasting identity: who we are to those who keep us as a favourite
uint64_t g_nextId = 0;
std::string g_idName;    // the nickname signed in its last announcement
std::shared_ptr<nat::SignalReplies> g_idSent;

// a private game: sealed for the holders of our pass, on a topic of its own and seldom (lobby::kPrivateTopic)
bool g_private = false;
uint64_t g_nextPrivate = 0, g_lastPrivate = 0;
std::shared_ptr<nat::SignalReplies> g_privateSent;  // the last sealed announcement on its way
bool g_privateTold = false;                          // its first arrival is in coop.log, and each failure
uint8_t g_sealedFor[identity::kTrustLen] = {};  // the trust secret its announcements were sealed with: the end goes the same way
std::map<std::string, std::string> g_verified;  // nickname -> server_id of those let in by a signed request

std::wstring EndFile() { return Cfg().coopDir + lobby::kEndFile; }

int Players() { return (int)Net().Peers().size() + 1; }

// the save the game loaded (CGenericGameStorage::ms_LoadFileName): its name is the last mission passed, or the player's
std::string LoadedSaveTitle() {
    const char* loaded = (const char*)0xC15FC8;
    std::string path(loaded, strnlen(loaded, 260));
    size_t at = path.rfind("GTASAsf");
    if (core::InPrologue() || at == std::string::npos || path.size() != at + 10) return "";
    int slot = path[at + 7] - '0';
    std::vector<uint8_t> data;
    if (slot < 1 || slot > 8 || !ReadFileBytes(core::SlotPath(slot), data)) return "";
    return save::Title(data);
}

lobby::Game ThisGame() {
    lobby::Game g = g_session.game;
    g.players = Players();
    g.max = Cfg().maxPlayers;
    g.language = Cfg().language == RUSSIAN ? "ru" : Cfg().language == SPANISH ? "es" : "en";
    g.version = Format("%s/%u", COOP_VERSION_STR, (unsigned)kProtocolVersion);
    g.host = Cfg().nickname;
    g.mission = g_mission;
    return g;
}

void Announce() { nat::SignalPublishAsync(lobby::kTopic, lobby::Announce(ThisGame())); }

// The game and our signature for it, sealed with the pass's secret: only friends open it, and they see the server_id proven
void AnnouncePrivate() {
    g_key = identity::Own();  // a new trust secret takes effect at once
    if (!g_key.Valid()) return;
    memcpy(g_sealedFor, g_key.trust, sizeof g_sealedFor);
    std::string inner = lobby::Announce(ThisGame()) + "\n" + lobby::AnnounceHostId(g_key, g_session.game.id, Cfg().nickname);
    g_privateSent = nat::SignalPublishAsync(lobby::kPrivateTopic, lobby::SealPrivate(g_key.trust, inner));
    g_private = true;
}

// How the sealed announcement went: a failed one goes again a minute later
void CheckPrivate(uint64_t now) {
    if (!g_privateSent || !g_privateSent->Finished()) return;
    if (!g_privateSent->ok) {
        LOGW("Lobby: the private game's announcement reached no server; again in %d s", lobby::kPrivateChangeGapSec);
        g_nextPrivate = now + lobby::kPrivateChangeGapSec * 1000ull, g_privateTold = false;
    } else if (!std::exchange(g_privateTold, true)) {
        LOGI("Lobby: the private game is announced, sealed for the holders of the friend's pass (every %d s)", lobby::kPrivateEverySec);
    }
    g_privateSent.reset();
}

// Our server_id beside the game in the list: as it opens, with a new nickname and once an hour
void AnnounceId(uint64_t now) {
    if (g_idSent && g_idSent->Finished()) {
        if (!g_idSent->ok) g_nextId = now + lobby::kIdRetrySec * 1000ull;  // no server took it
        g_idSent.reset();
    }
    if (!g_key.Valid() || (now < g_nextId && g_idName == Cfg().nickname)) return;
    g_nextId = now + lobby::kIdEverySec * 1000ull;
    g_idName = Cfg().nickname;
    g_idSent = nat::SignalPublishAsync(lobby::kIdTopic, lobby::AnnounceHostId(g_key, g_session.game.id, g_idName));
}

// The host waits for the friend in the messenger the link went by, and a request stands a minute: the game's button in the
// taskbar blinks until the game is in front
void Blink() {
    HWND window = (HWND)game::GameWindow();
    if (!window || GetForegroundWindow() == window) return;
    FLASHWINFO f{sizeof f, window, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0};
    FlashWindowEx(&f);
}

void Start() {
    lobby::SendEnd(EndFile());
    g_session = lobby::NewSession();
    g_mission = LoadedSaveTitle();
    g_nextAnnounce = 0, g_lastAnnounce = 0, g_changed = false;
    g_key = identity::Own();
    g_nextId = 0, g_idSent.reset();
    g_nextPrivate = 0, g_lastPrivate = 0, g_privateSent.reset(), g_privateTold = false;  // a new game: announced at once
    g_hub = std::make_unique<nat::SignalHub>();
    g_hub->Start(lobby::AskTopic(g_session.game.id), [](const std::string& text) {
        lobby::Ask ask;
        if (!lobby::ParseAsk(text, ask, g_session.game.id)) return;
        ask.nickname = SanitizeNickname(ask.nickname);
        if (ask.nickname.empty()) return;
        // a blocked server_id gets no answer and no question (favorites: bloqueados.ini)
        if (!ask.askerId.empty() && favorites::Blocked(ask.askerId)) return LOGI("Lobby: a request of a blocked server_id dropped");
        const bool friendNow = Cfg().directFriends && !ask.askerId.empty() && favorites::Trusted(ask.askerId);
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            int same = 0;
            for (const Pending& p : g_asks) {
                if (p.ask.reply == ask.reply) return;
                same += p.ask.nickname == ask.nickname;
            }
            // The same player again: its first request may be one nobody listens to any more (the link opened once more), so
            // a second is asked about too. It does not take the first one's place: the name may be another player's.
            if (same > 1 || g_asks.size() >= kMaxAsks) return;
            if (friendNow) g_asks.push_front({ask, NowMs() + kAskKeptMs, true});
            else g_asks.push_back({ask, NowMs() + kAskKeptMs});
        }
        if (!friendNow) Blink();  // not under the lock: it may wait for the game's thread, and that one for the lock
    });
    LOGI("Lobby: requests to join taken (%s)", Cfg().lobbyPublic ? "the list of open games" : "the invite link");
}

void Stop(int waitMs = 0) {
    if (!g_hub) return;
    g_byLink = false;  // the next session has another key: this link leads nowhere now
    if (std::exchange(g_listed, false) && !lobby::SendEnd(EndFile(), waitMs))
        nat::SignalPublishAsync(lobby::kTopic, lobby::Gone(g_session));  // no file could be kept
    if (std::exchange(g_private, false))  // its end to the friends, sealed as its announcements were
        nat::SignalPublishAsync(lobby::kPrivateTopic, lobby::SealPrivate(g_sealedFor, lobby::Gone(g_session)));
    g_verified.clear();
    // Stop waits for the subscriptions' threads: off the game's
    std::thread([hub = std::shared_ptr<nat::SignalHub>(g_hub.release())] { hub->Stop(); }).detach();
    std::lock_guard<std::mutex> lock(g_mutex);
    g_asks.clear();
    LOGI("Lobby: no requests taken now");
}

void SendAnswer(const lobby::Ask& ask, bool yes) {
    nat::SignalPublishAsync(lobby::ReplyTopic(ask.reply),
                            lobby::Answer(g_session.pair, ask, g_session.game.id, yes, Net().InviteCode(), Cfg().password, g_key));
    LOGI("Lobby: a request %s", yes ? "accepted" : "refused");
    if (yes && !ask.askerId.empty()) g_verified[ask.nickname] = ask.askerId;
}

// a trusted friend's request, when the host lets them in at once: the code goes without a question
void LetFriendsIn() {
    std::lock_guard<std::mutex> lock(g_mutex);
    while (!g_asks.empty() && g_asks.front().friendNow) {
        SendAnswer(g_asks.front().ask, true);
        ui::TheChat().AddSystem(Format(TR("%s (доверенный друг) входит без вопроса.", "%s (trusted friend) joins without a question."),
                                       g_asks.front().ask.nickname.c_str()));
        g_asks.pop_front();
    }
}

void DropStale() {
    uint64_t now = NowMs();
    while (!g_asks.empty() && now >= g_asks.front().until) g_asks.pop_front();
    // A full game drops the requests without an answer: nobody is asked about a place there is not, and every answer is
    // four messages of the host's daily quota on the signalling servers, which its invite code needs too (09.12: a flood
    // of requests to a full game would have spent it). The player's launcher says the host did not answer.
    if (!g_asks.empty() && Players() >= Cfg().maxPlayers) {
        LOGI("Lobby: the game is full, %u request(s) dropped", (unsigned)g_asks.size());
        g_asks.clear();
    }
}

class Module : public coop::Module {
public:
    const char* Name() const override { return "Lobby"; }
    void OnSessionEnd() override { Stop(); }
    void OnGameStarted() override {
        if (g_hub) g_mission = LoadedSaveTitle(), g_changed = true;  // another save of the host
    }
    void OnPeerJoin(uint8_t) override { g_changed = true; }  // the places left change
    void OnPeerLeave(uint8_t) override { g_changed = true; }
    void OnGameExit() override { Stop(); }
    void OnPostProcess() override {
        if (!std::exchange(g_started, true)) lobby::SendEnd(EndFile());
        bool serving = Net().Online() && Net().IsHost() && !Net().InviteCode().empty();
        // a private game is announced to the pass's holders once it was copied (identity: pase_compartido)
        const bool friends = serving && !Cfg().lobbyPublic && identity::Own().passShared;
        bool want = serving && (Cfg().lobbyPublic || g_byLink || friends);
        if (want && !g_hub) Start();
        else if (!want && g_hub) Stop();
        if (!g_hub) return;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            DropStale();
        }
        LetFriendsIn();
        uint64_t now = NowMs();
        if (friends) {
            CheckPrivate(now);
            if (now >= g_nextPrivate || (g_changed && now - g_lastPrivate >= lobby::kPrivateChangeGapSec * 1000ull)) {
                g_nextPrivate = now + lobby::kPrivateEverySec * 1000ull;
                g_lastPrivate = now, g_changed = false;
                AnnouncePrivate();
            }
            return;
        }
        if (std::exchange(g_private, false))  // made public meanwhile: the friends' entry ends
            nat::SignalPublishAsync(lobby::kPrivateTopic, lobby::SealPrivate(g_sealedFor, lobby::Gone(g_session)));
        if (!Cfg().lobbyPublic) return;
        if (now >= g_nextAnnounce || (g_changed && now - g_lastAnnounce >= lobby::kChangeGapSec * 1000ull)) {
            g_nextAnnounce = now + lobby::kAnnounceEverySec * 1000ull;
            g_lastAnnounce = now, g_changed = false;
            if (!std::exchange(g_listed, true)) lobby::KeepEnd(EndFile(), g_session);  // only a listed game has an end to send
            Announce();
        }
        AnnounceId(now);
    }
};

Module g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;

}  // namespace

std::string Text(std::string& hint) {
    std::lock_guard<std::mutex> lock(g_mutex);
    DropStale();
    if (g_asks.empty() || g_asks.front().friendNow) return "";
    hint = ui::AnswerHint(TR("принять", "let in"), TR("отказать", "refuse"));
    const lobby::Ask& a = g_asks.front().ask;
    // who asks, as far as a signature proves it: a trusted friend, a known server_id, or a nickname anybody can take
    const char* who = a.askerId.empty()                ? ""
                      : favorites::Trusted(a.askerId) ? TR(" (доверенный друг, ID подтверждён)", " (trusted friend, ID verified)")
                                                      : TR(" (ID подтверждён)", " (ID verified)");
    return Format(TR("%s просится в игру%s", "%s asks to join the game%s"), a.nickname.c_str(), who);
}

std::map<std::string, std::string> VerifiedPlayers() {
    std::map<std::string, std::string> out;
    for (const auto& [id, peer] : Net().Peers()) {
        auto it = g_verified.find(Net().PeerName(id));
        if (it != g_verified.end()) out.insert(*it);
    }
    return out;
}

void Shown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_asks.empty()) return;
    uint64_t now = NowMs();
    // another request in front, or this one back after another question covered it: its second starts again
    if (g_asks.front().ask.reply != g_shownReply || now - g_shownMs > 250) g_shownSince = now;
    g_shownReply = g_asks.front().ask.reply;
    g_shownMs = now;
}

void Leave() { Stop(1500); }

std::string ShareLink() {
    if (!Net().Online() || !Net().IsHost() || Net().InviteCode().empty()) return "";
    g_byLink = true;
    if (!g_hub) Start();  // the list's session when the game is in it: one id for both
    return lobby::Link(g_session.game);
}

bool Key(bool yes) {
    std::lock_guard<std::mutex> lock(g_mutex);
    DropStale();
    uint64_t now = NowMs();
    // only the request the overlay draws now (it shows any other question first), and not in its first second
    if (g_asks.empty() || g_asks.front().ask.reply != g_shownReply || now - g_shownMs > 250) return false;
    if (now - g_shownSince < kAnswerAfterMs) return true;  // on screen: the key is not the game's either
    SendAnswer(g_asks.front().ask, yes);
    if (yes) ui::TheChat().AddSystem(Format(TR("%s получил код и сейчас войдёт.", "%s got the code and joins now."), g_asks.front().ask.nickname.c_str()));
    g_asks.pop_front();
    return true;
}

}  // namespace coop::lobbyhost
