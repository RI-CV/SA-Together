// Checks of the living world's messages and rules (src/client/features/living-world/LivingSync.h): their format, an
// older game ignoring them, and the hand-overs of a person's prop and of a bar's scene between games.
// Built and run by tools/tests/run_living_sync_tests.py.
#include <cstdio>
#include <map>
#include <set>
#include <vector>

#include "client/features/living-world/LivingSync.h"
#include "common/api/protocol/Protocol.h"

using namespace coop;
using namespace coop::living::sync;

static int g_failed = 0, g_passed = 0;
#define CHECK(x)                                                         \
    do {                                                                 \
        if (x) ++g_passed;                                               \
        else ++g_failed, std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x); \
    } while (0)

// the bytes after the message's id, as Session hands them to a handler
static Reader After(const Writer& w) { return Reader(w.Data() + 1, w.Size() - 1); }

// ----- part 1: G_PED_PROP
static void PropFormat() {
    PropWire p;
    p.netId = 0x2A31, p.kind = 6, p.seed = 0xDEADBEEF, p.flags = PF_LEFT | PF_ROUTINE_PROP, p.routine = 5;
    Writer w(proto::G_PED_PROP);
    WriteProp(w, p);
    CHECK(w.Size() == 10);  // id, u16, u8, u32, u8, u8
    CHECK(w.Data()[0] == 196);
    Reader r = After(w);
    PropWire q;
    CHECK(ReadProp(r, q));
    CHECK(q == p && q.seed == p.seed);
    CHECK(proto::IsRelayed(proto::G_PED_PROP) && proto::IsRelayed(proto::G_BAR_SCENE));  // the server relays them as any G_

    // short, an unknown prop or routine, flags of a newer game, net id 0: nothing is drawn
    for (int cut = 1; cut < 10; ++cut) {
        Reader s(w.Data() + 1, (size_t)cut - 1);
        PropWire x;
        CHECK(!ReadProp(s, x));
    }
    auto bad = [](PropWire x) {
        Writer b(proto::G_PED_PROP);
        WriteProp(b, x);
        Reader r2 = After(b);
        PropWire y;
        return !ReadProp(r2, y);
    };
    PropWire k = p;
    k.kind = kNoProp + 1;
    CHECK(bad(k));
    k = p, k.routine = kRoutineCount;
    CHECK(bad(k));
    k = p, k.flags = 8;
    CHECK(bad(k));
    k = p, k.netId = 0;
    CHECK(bad(k));
    PropWire none;
    none.netId = 7;
    CHECK(none.Empty() && !bad(none));
    // the seed of nothing does not count: no message for it
    PropWire none2 = none;
    none2.seed = 99;
    CHECK(none == none2);
}

// A game of 2.0.3 has no handler for 196 or 197: Session calls none, the rest goes on
static void OlderGameIgnores() {
    using Handler = void (*)(uint8_t, Reader&);
    static int handled = 0;
    Handler handlers[256] = {};
    handlers[proto::G_PED_SYNC] = [](uint8_t, Reader&) { ++handled; };
    for (uint8_t id : {(uint8_t)proto::G_PED_PROP, (uint8_t)proto::G_BAR_SCENE, (uint8_t)proto::G_PED_SYNC}) {
        uint8_t body[4] = {};
        Reader r(body, sizeof body);
        if (handlers[id]) handlers[id](1, r);  // Session::Update's dispatch
    }
    CHECK(handled == 1);
}

static void Visibility() {
    // a copy of another game's person is drawn whatever this game's living world is set to
    for (bool livingOn : {false, true}) {
        CHECK(FateOf(2, 1, true, true, livingOn, true, 10) == CopyFate::KEEP);
        CHECK(FateOf(2, 1, false, false, livingOn, true, 10) == CopyFate::KEEP);  // its copy not made yet
    }
    // the message came before the announcement: it waits, then goes
    CHECK(FateOf(0xFF, 1, false, false, true, true, 500) == CopyFate::WAIT);
    CHECK(FateOf(0xFF, 1, false, false, true, true, 3000) == CopyFate::CLEAR);
    // only the owner is listened to
    CHECK(AcceptProp(2, 2) && !AcceptProp(2, 3) && AcceptProp(0xFF, 3));
}

// Two games, A (1) and B (2). A owns a person announced as 0x2001 with a bottle; B draws it on its copy. A hands it to B
// (Peds: G_PED_OWNER), whose copy becomes its own (Adopt, then the number forgotten) and is announced again as 0x3001.
struct Game {
    uint8_t id = 0;
    bool livingOn = false;
    std::map<int, PropWire> carried;   // this game's own people (by handle) and what they carry
    std::map<uint16_t, PropWire> copies;  // what the other game said of its people
    std::map<uint16_t, int> net;  // net id -> handle of a person here (ours or a copy)
    std::map<uint16_t, uint8_t> owner;  // net id -> owner here
};
static int PropsOn(const Game& g, int handle) {  // props drawn on one person of this game
    int n = g.carried.count(handle) && g.carried.at(handle).kind != kNoProp;
    for (auto& [id, w] : g.copies)
        if (g.net.count(id) && g.net.at(id) == handle && w.kind != kNoProp) ++n;
    return n;
}
static void Tick(Game& g, uint64_t age) {  // TickCopies' rules
    for (auto it = g.copies.begin(); it != g.copies.end();) {
        uint8_t ow = g.owner.count(it->first) ? g.owner[it->first] : 0xFF;
        bool alive = g.net.count(it->first) > 0;
        CopyFate f = FateOf(ow, g.id, alive, true, g.livingOn, KeepsProp(it->second), age);
        if (f == CopyFate::KEEP || f == CopyFate::WAIT) {
            ++it;
            continue;
        }
        if (f == CopyFate::INHERIT) {
            PropWire k = it->second;
            k.routine = 0;
            g.carried[g.net[it->first]] = k;
        }
        it = g.copies.erase(it);
    }
}
static void Migration() {
    for (bool livingOn : {true, false}) {
        Game a, b;
        a.id = 1, a.livingOn = true, b.id = 2, b.livingOn = livingOn;
        const int pedA = 100, pedB = 200;  // the same person in each game
        PropWire bottle;
        bottle.netId = 0x2001, bottle.kind = 6, bottle.seed = 42;
        a.carried[pedA] = bottle, a.net[0x2001] = pedA, a.owner[0x2001] = 1;
        b.net[0x2001] = pedB, b.owner[0x2001] = 1;
        if (AcceptProp(b.owner[0x2001], 1)) b.copies[0x2001] = bottle;
        Tick(b, 0);
        CHECK(PropsOn(a, pedA) == 1 && PropsOn(b, pedB) == 1);
        // A gives it away: its own is deleted (and its prop with it), B adopts and forgets the number
        a.carried.erase(pedA), a.net.erase(0x2001), a.owner.erase(0x2001);
        b.owner.erase(0x2001);
        Tick(b, 0);
        b.net.erase(0x2001);
        CHECK(b.copies.empty());                      // nothing left hanging under the old number
        CHECK(PropsOn(b, pedB) == (livingOn ? 1 : 0));  // inherited, or taken away when B's living world is off
        CHECK(PropsOn(a, pedA) == 0);
        // a late message of A's for the old number is not taken (A no longer owns it: unknown here, waits, then goes)
        if (AcceptProp(0xFF, 1)) b.copies[0x2001] = bottle;
        Tick(b, 0);
        CHECK(PropsOn(b, pedB) == (livingOn ? 1 : 0));
        Tick(b, 5000);
        CHECK(b.copies.empty());
        // B announces it again as 0x3001 and tells A what it carries
        const int copyA = 101;
        b.net[0x3001] = pedB, b.owner[0x3001] = 2;
        a.net[0x3001] = copyA, a.owner[0x3001] = 2;
        if (livingOn) {
            PropWire again = b.carried[pedB];
            again.netId = 0x3001;
            if (AcceptProp(a.owner[0x3001], 2)) a.copies[0x3001] = again;
        }
        Tick(a, 0);
        CHECK(PropsOn(a, copyA) == (livingOn ? 1 : 0));  // each game shows it once, the same model
        if (livingOn) CHECK(a.copies[0x3001].seed == 42);
        // the person goes (G_PED_REMOVE): both let the prop go in the same frame
        a.net.erase(0x3001), a.owner.erase(0x3001);
        b.carried.erase(pedB);
        Tick(a, 0);
        CHECK(a.copies.empty() && PropsOn(a, copyA) == 0 && PropsOn(b, pedB) == 0);
    }
    // a routine's own prop goes with the routine: the heir does not keep it
    PropWire smoke;
    smoke.kind = 7, smoke.routine = 2, smoke.flags = PF_ROUTINE_PROP;
    CHECK(!KeepsProp(smoke));
    smoke.flags = 0;
    CHECK(KeepsProp(smoke));
    CHECK(FateOf(0xFF, 2, true, true, true, false, 0) == CopyFate::CLEAR);
}

// ----- part 2: G_BAR_SCENE
static void SceneFormat() {
    SceneWire s;
    s.hour = 23, s.level = 3, s.flags = SF_BUILT | SF_ANGRY, s.peds = {0x2001, 0x2002, 0x2003}, s.cars = {0x2101};
    s.radio = true, s.radioAt[0] = 1.5f, s.radioAt[1] = -2.0f, s.radioAt[2] = 13.0f, s.radioAt[3] = 270.0f;
    Writer w(proto::G_BAR_SCENE);
    w.U8((uint8_t)BarOp::SCENE), w.U16(41), w.U8(0);
    WriteScene(w, s);
    Reader r = After(w);
    CHECK(r.U8() == (uint8_t)BarOp::SCENE && r.U16() == 41 && r.U8() == 0);
    SceneWire q;
    CHECK(ReadScene(r, q));
    CHECK(q.hour == 23 && q.level == 3 && q.flags == s.flags && q.peds == s.peds && q.cars == s.cars && q.radio);
    CHECK(q.radioAt[3] == 270.0f && r.Remaining() == 0);
    // out of range: an hour of 24, level 0, flags of a newer game, too many people, short
    for (int which = 0; which < 4; ++which) {
        SceneWire b = s;
        if (which == 0) b.hour = 24;
        if (which == 1) b.level = 0;
        if (which == 2) b.flags = 8;
        Writer m;
        WriteScene(m, b);
        if (which == 3) {
            Writer big;
            big.U8(1), big.U8(1), big.U8(0), big.U8(33);
            Reader rb(big.Data(), big.Size());
            SceneWire x;
            CHECK(!ReadScene(rb, x));
            continue;
        }
        Reader rm(m.Data(), m.Size());
        SceneWire x;
        CHECK(!ReadScene(rm, x));
    }
    Writer m;
    WriteScene(m, s);
    Reader shortR(m.Data(), m.Size() - 1);
    SceneWire x;
    CHECK(!ReadScene(shortR, x));
    CHECK(SceneKey(41, false) == 82 && SceneKey(41, true) == 83);
    CHECK(Spent(SF_BUILT | SF_PANICKED) && Spent(SF_ANGRY) && !Spent(SF_BUILT));
}

// Every game reaches the same owner from the same claims, whatever order they came in
static void OwnerRule() {
    for (uint8_t host = 0; host < 4; ++host)
        for (uint8_t a = 0; a < 4; ++a)
            for (uint8_t b = 0; b < 4; ++b) {
                if (a == b) continue;
                for (int runs = 0; runs < 4; ++runs) {
                    bool ar = runs & 1, br = runs & 2;
                    uint8_t w1 = Winner(a, ar, b, br, host), w2 = Winner(b, br, a, ar, host);
                    CHECK(w1 == w2 && (w1 == a || w1 == b));
                    if (ar != br) CHECK(w1 == (ar ? a : b));  // the one already running it keeps it
                    else if (a == host || b == host) CHECK(w1 == host);
                    else CHECK(w1 == (a < b ? a : b));
                }
            }
    // three games claim the same bar at once: each folds the claims it saw, in its own order, to the same owner
    uint8_t host = 2;
    std::vector<uint8_t> claims = {3, 1, 2};
    std::set<uint8_t> owners;
    for (int start = 0; start < 3; ++start) {
        uint8_t owner = claims[start];
        for (int k = 1; k < 3; ++k) owner = Winner(owner, false, claims[(start + k) % 3], false, host);
        owners.insert(owner);
    }
    CHECK(owners.size() == 1 && *owners.begin() == host);
    // no host among them: the lower number
    owners.clear();
    for (int start = 0; start < 3; ++start) {
        uint8_t owner = claims[start];
        for (int k = 1; k < 3; ++k) owner = Winner(owner, false, claims[(start + k) % 3], false, 0);
        owners.insert(owner);
    }
    CHECK(owners.size() == 1 && *owners.begin() == 1);
}

// The owner goes: to the nearest other player within 80 m, or to nobody (the scene ends everywhere)
static void Handoff() {
    CHECK(HandoffTo({{2, 30.0f}, {3, 12.0f}}, 1, kSceneRange) == 3);
    CHECK(HandoffTo({{2, 12.0f}, {3, 12.0f}}, 1, kSceneRange) == 2);  // a tie: the lower number
    CHECK(HandoffTo({{2, 80.5f}, {3, 200.0f}}, 1, kSceneRange) == 0xFF);
    CHECK(HandoffTo({{1, 5.0f}}, 1, kSceneRange) == 0xFF);  // never to itself
    CHECK(HandoffTo({}, 1, kSceneRange) == 0xFF);
    CHECK(HandoffTo({{2, 80.0f}}, 1, kSceneRange) == 2);    // 80 m still counts
}

// A bar with three games; each keeps who runs the scene as the messages say (BarLife's HandleBar, its rules only).
// Whatever happens, at most one game runs it, and when the last player leaves its 80 m nobody does.
struct BarGame {
    uint8_t id;
    float dist;          // its player from the door
    uint8_t owner = 0xFF;  // who runs it, as this game knows
    bool runs = false;     // this game has the scene's people and cars
};
static void Deliver(std::vector<BarGame>& gs, uint8_t from, BarOp op, uint8_t to = 0xFF) {
    for (BarGame& g : gs) {
        if (g.id == from) continue;
        if (op == BarOp::CLAIM) {
            if (g.runs) continue;  // it answers with SCENE: the claimer yields (Winner: running beats claiming)
            g.owner = g.owner == 0xFF ? from : Winner(g.owner, true, from, false, 0);
        } else if (op == BarOp::RELEASE) {
            if (g.owner == from) g.owner = 0xFF;
        } else if (op == BarOp::HANDOFF) {
            g.owner = to;
            if (to == g.id) {
                if (g.dist <= kSceneRange) g.runs = true;  // made again here
                else g.owner = 0xFF, Deliver(gs, g.id, BarOp::RELEASE);
            }
        }
    }
}
static int Running(const std::vector<BarGame>& gs) {
    int n = 0;
    for (const BarGame& g : gs) n += g.runs;
    return n;
}
static void Leave(std::vector<BarGame>& gs, BarGame& g) {  // LeaveScene
    if (g.runs) {
        std::vector<NearPlayer> near;
        for (const BarGame& o : gs) near.push_back({o.id, o.dist});
        uint8_t to = HandoffTo(near, g.id, kSceneRange);
        g.runs = false, g.owner = to;
        Deliver(gs, g.id, to != 0xFF ? BarOp::HANDOFF : BarOp::RELEASE, to);
    }
}
static void Cleanup() {
    std::vector<BarGame> gs = {{1, 10.0f}, {2, 40.0f}, {3, 300.0f}};
    gs[0].runs = true, gs[0].owner = 1;
    Deliver(gs, 1, BarOp::CLAIM);
    CHECK(gs[1].owner == 1 && gs[2].owner == 1 && Running(gs) == 1);
    // 1 goes past 80 m: 2 is within, 3 is not: 2 runs it
    gs[0].dist = 120.0f;
    Leave(gs, gs[0]);
    CHECK(gs[1].runs && Running(gs) == 1 && gs[0].owner == 2 && gs[2].owner == 2);
    // 2 goes too, nobody within 80 m: over everywhere
    gs[1].dist = 81.0f;
    Leave(gs, gs[1]);
    CHECK(Running(gs) == 0);
    for (const BarGame& g : gs) CHECK(g.owner == 0xFF);
    // handed to one whose player went meanwhile: it ends it at once
    gs = {{1, 10.0f}, {2, 40.0f}};
    gs[0].runs = true, gs[0].owner = gs[1].owner = 1;
    gs[0].dist = 100.0f;
    std::vector<NearPlayer> near = {{2, 40.0f}};
    uint8_t to = HandoffTo(near, 1, kSceneRange);
    gs[1].dist = 90.0f;  // before the message came
    gs[0].runs = false, gs[0].owner = to;  // LeaveScene: the heir is the owner here now
    Deliver(gs, 1, BarOp::HANDOFF, to);
    CHECK(Running(gs) == 0 && gs[0].owner == 0xFF && gs[1].owner == 0xFF);
}

int main() {
    PropFormat();
    OlderGameIgnores();
    Visibility();
    Migration();
    SceneFormat();
    OwnerRule();
    Handoff();
    Cleanup();
    std::printf("%d checks passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
