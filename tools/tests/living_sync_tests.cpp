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

int main() {
    PropFormat();
    OlderGameIgnores();
    Visibility();
    Migration();
    std::printf("%d checks passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
