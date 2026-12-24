// Eight players (2.1.0): the handshake's messages with eight full slots, the public list's "X/8", a living-world scene's
// owner among eight, and the numbers every game gives its own objects. Run by tools/tests/run_freeroam_tests.py.
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "common/api/lobby/Lobby.h"
#include "common/api/protocol/Protocol.h"
#include "common/config/version/Version.h"
#include "features/living-world/LivingSync.h"

using namespace coop;

static int g_failed = 0, g_checks = 0;
#define CHECK(c)                                                     \
    do {                                                             \
        ++g_checks;                                                  \
        if (!(c)) {                                                  \
            ++g_failed;                                              \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
        }                                                            \
    } while (0)

static void Handshake() {
    CHECK(proto::kMaxPlayers == 8 && proto::kOldMaxPlayers == 4 && kProtocolVersion == 68);
    proto::Hello h;
    h.protocol = kProtocolVersion, h.version = "2.1.0", h.name = "Player8", h.password = "pw";
    Writer w(proto::C_HELLO);
    h.Write(w);
    Reader r(w.Data() + 1, w.Size() - 1);
    proto::Hello back;
    CHECK(back.Read(r) && back.slots == 8 && back.name == "Player8" && back.password == "pw");
    // 2.0.4's hello stops before the slots: four
    std::vector<uint8_t> old(w.Data() + 1, w.Data() + w.Size() - 1);
    Reader ro(old.data(), old.size());
    proto::Hello older;
    CHECK(older.Read(ro) && older.slots == proto::kOldMaxPlayers);

    // the eighth player's welcome: the seven others listed, none cut
    proto::Welcome wel;
    wel.yourId = 7, wel.hostId = 0, wel.serverName = "eight";
    for (uint8_t i = 0; i < 7; ++i) wel.players.push_back({i, "Player" + std::to_string(i + 1), i == 0});
    wel.freeroam = true;
    Writer ww(proto::S_WELCOME);
    wel.Write(ww);
    Reader rw(ww.Data() + 1, ww.Size() - 1);
    proto::Welcome wb;
    CHECK(wb.Read(rw) && wb.yourId == 7 && wb.players.size() == 7 && wb.freeroam);
    std::set<uint8_t> ids;
    for (const proto::PlayerEntry& p : wb.players) CHECK(p.id < proto::kMaxPlayers && ids.insert(p.id).second);
    CHECK(!ids.count(wb.yourId) && wb.players[0].isHost && !wb.players[6].isHost && wb.players[6].name == "Player7");

    // the pings of eight
    Writer wp(proto::S_PINGS);
    wp.U8(8);
    for (uint8_t i = 0; i < 8; ++i) wp.U8(i), wp.U16((uint16_t)(20 + i));
    Reader rp(wp.Data() + 1, wp.Size() - 1);
    uint8_t n = rp.U8();
    int sum = 0;
    for (uint8_t i = 0; i < n; ++i) rp.U8(), sum += rp.U16();
    CHECK(rp.Ok() && n == 8 && sum == 8 * 20 + 28 && rp.Remaining() == 0);
    std::printf("handshake with 8 slots, welcome with 7 others, pings of 8: ok\n");
}

static void PublicList() {
    lobby::Session s = lobby::NewSession();
    lobby::Game g = s.game;
    g.version = "2.1.0/68", g.host = "Host", g.mission = "Freeroam", g.language = "es";
    for (int max = 2; max <= 8; ++max)
        for (int players = 1; players <= max; ++players) {
            g.players = players, g.max = max;
            lobby::Game back;
            lobby::End end;
            CHECK(lobby::Parse(lobby::Announce(g), back, end) && back.players == players && back.max == max);
        }
    g.players = 8, g.max = 8;
    lobby::Game back;
    lobby::End end;
    CHECK(lobby::Parse(lobby::Announce(g), back, end));
    std::string shown = std::to_string(back.players) + "/" + std::to_string(back.max);  // JoinPage's cell
    CHECK(shown == "8/8");
    g.max = 9;  // no game holds nine
    CHECK(!lobby::Parse(lobby::Announce(g), back, end));
    g.max = 8, g.players = 9;
    CHECK(!lobby::Parse(lobby::Announce(g), back, end));
    std::printf("public list: 2..8 players, shown %s: ok\n", shown.c_str());
}

static void Ownership() {
    namespace ls = coop::living::sync;
    // the scene's owner leaves: the nearest of the seven others within range, the lower number on a tie
    std::vector<ls::NearPlayer> near;
    for (uint8_t i = 0; i < 8; ++i) near.push_back({i, 10.0f + (float)((i * 37) % 8) * 5.0f});
    uint8_t heir = ls::HandoffTo(near, 0, ls::kSceneRange);
    CHECK(heir != 0xFF && heir != 0 && heir < 8);
    for (const ls::NearPlayer& p : near)
        if (p.id != 0) CHECK(p.dist >= near[heir].dist);
    std::vector<ls::NearPlayer> tie = {{5, 20}, {7, 20}, {3, 20}, {0, 1}};
    CHECK(ls::HandoffTo(tie, 0, ls::kSceneRange) == 3);
    std::vector<ls::NearPlayer> far = {{6, 200}, {7, 81}};
    CHECK(ls::HandoffTo(far, 0, ls::kSceneRange) == 0xFF);
    // every pair of claims settles on one, whoever asks, for players 0..7
    for (uint8_t host = 0; host < 8; ++host)
        for (uint8_t a = 0; a < 8; ++a)
            for (uint8_t b = 0; b < 8; ++b)
                for (int runs = 0; runs < 4; ++runs) {
                    bool ar = runs & 1, br = (runs & 2) != 0;
                    uint8_t w1 = ls::Winner(a, ar, b, br, host), w2 = ls::Winner(b, br, a, ar, host);
                    CHECK((w1 == a || w1 == b) && w1 == w2);
                }
    // the numbers each game gives its own people, cars and fires: ((id + 1) << 12) | n, apart for the eight
    std::set<uint16_t> seen;
    for (int id = 0; id < proto::kMaxPlayers; ++id)
        for (int k : {0, 1, 0x0FFE, 0x0FFF}) {
            uint32_t net = ((uint32_t)(id + 1) << 12) | (uint32_t)(k & 0x0FFF);
            CHECK(net <= 0xFFFF && (net >> 12) == (uint32_t)id + 1);
            CHECK(seen.insert((uint16_t)net).second);
        }
    std::printf("ownership among 8: hand-over, claims, the games' own numbers: ok\n");
}

int main() {
    Handshake();
    PublicList();
    Ownership();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
