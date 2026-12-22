#pragma once
// What the living world tells the other games (2.0.4): its messages and the rules every game applies to them the same
// way. Pure logic (no game in it), so tools/tests/living_sync_tests.cpp checks it as it is.
//
// G_PED_PROP: what a person of the sender's game carries and does. Its owner decides (PedAmbientBehavior); a copy only
// draws what it is told. Only for a person the sender owns and announced (Peds); sent on a change and every 5 s.
//   u16 net id, u8 prop (kNoProp: none), u32 seed (which model of the kind: PropClump), u8 flags (PF_*), u8 routine
//   (0 none, 1..kRoutineCount-1: kRoutineAnims)
// G_BAR_SCENE: who runs a bar's scene (BarLife). One game builds it; the others build nothing and see its people and
// cars as copies (Peds, Vehicles).
//   u8 op, u16 bar, u8 room (1: its room), then by op:
//   HELLO    -                      this game shares the bars' scenes (bar and room 0)
//   CLAIM    -                      the sender would run it (its player came near)
//   SCENE    u8 hour, u8 level, u8 flags (SF_*), u8 n, n x u16 people's net ids, u8 m, m x u16 cars' net ids,
//            u8 radio, radio ? 4 x f32 (x, y, z, heading)
//   RELEASE  -                      over: nobody within 80 m (or out of the room); anyone near may claim it
//   HANDOFF  u8 to, u8 hour, u8 level, u8 flags   the owner goes: `to` runs it from now on (built again unless spent)
//   PANIC    3 x f32               the sender's player aimed or shot near: the owner's people react
//   TAKE     u16 car net id, u8 how (0 being taken, 1 driven off, 2 hit)   the sender's player took one of its cars
#include <cstdint>
#include <vector>

#include "common/lib/buffer/Buffer.h"

namespace coop::living::sync {

// ----- G_PED_PROP
constexpr uint8_t kNoProp = 10;  // AssetLoader's PROP_KINDS (checked there with a static_assert)
enum : uint8_t {
    PF_LEFT = 1,          // in the left hand
    PF_ROUTINE_PROP = 2,  // it came with the routine and goes with it
};
// the routines' animations, by number: the game's own blocks
struct RoutineAnim {
    const char* anim;
    const char* block;
};
constexpr RoutineAnim kRoutineAnims[] = {{nullptr, nullptr},
                                         {"Coplook_watch", "COP_AMBIENT"},
                                         {"M_smkstnd_loop", "SMOKING"},
                                         {"M_smklean_loop", "SMOKING"},
                                         {"F_smklean_loop", "SMOKING"},
                                         {"dnk_stndM_loop", "BAR"},
                                         {"dnk_stndF_loop", "BAR"}};
constexpr uint8_t kRoutineCount = (uint8_t)(sizeof(kRoutineAnims) / sizeof(kRoutineAnims[0]));

struct PropWire {
    uint16_t netId = 0;
    uint8_t kind = kNoProp;
    uint32_t seed = 0;
    uint8_t flags = 0;
    uint8_t routine = 0;
    bool Empty() const { return kind == kNoProp && routine == 0; }
    bool operator==(const PropWire& o) const {
        return netId == o.netId && kind == o.kind && (kind == kNoProp || seed == o.seed) && flags == o.flags &&
               routine == o.routine;
    }
    bool operator!=(const PropWire& o) const { return !(*this == o); }
};

inline void WriteProp(Writer& w, const PropWire& p) {
    w.U16(p.netId);
    w.U8(p.kind);
    w.U32(p.seed);
    w.U8(p.flags);
    w.U8(p.routine);
}
// false: short, or a prop or routine this game does not know (a newer game's): nothing is drawn
inline bool ReadProp(Reader& r, PropWire& p) {
    p.netId = r.U16();
    p.kind = r.U8();
    p.seed = r.U32();
    p.flags = r.U8();
    p.routine = r.U8();
    return r.Ok() && p.netId != 0 && p.kind <= kNoProp && p.routine < kRoutineCount && !(p.flags & ~3u);
}

// a message is taken from the person's owner only; before its announcement (no owner here yet) from anyone
inline bool AcceptProp(uint8_t ownerHere /*0xFF: unknown*/, uint8_t from) { return ownerHere == 0xFF || ownerHere == from; }

// What becomes of what a copy carries, each frame.
//  KEEP: still another game's copy;  WAIT: not announced here yet (the message came first);
//  INHERIT: the person is this game's own now (its owner handed it over, or left) and this game's living world runs:
//           it carries on with it;  CLEAR: gone, or nobody here to carry on with it: taken away.
enum class CopyFate : uint8_t { KEEP, WAIT, INHERIT, CLEAR };
inline CopyFate FateOf(uint8_t ownerHere, uint8_t myId, bool pedAlive, bool everShown, bool livingOn, bool hasProp,
                       uint64_t ageMs) {
    if (ownerHere != 0xFF && ownerHere != myId) return CopyFate::KEEP;
    if (ownerHere == myId || (everShown && pedAlive)) return livingOn && hasProp ? CopyFate::INHERIT : CopyFate::CLEAR;
    if (!everShown && ageMs < 3000) return CopyFate::WAIT;
    return CopyFate::CLEAR;
}
// the prop the heir keeps: a routine's own prop goes with the routine (the heir does not carry the routine on)
inline bool KeepsProp(const PropWire& p) { return p.kind != kNoProp && !(p.routine && (p.flags & PF_ROUTINE_PROP)); }

// ----- G_BAR_SCENE
enum class BarOp : uint8_t { HELLO = 1, CLAIM, SCENE, RELEASE, HANDOFF, PANIC, TAKE };
enum : uint8_t {
    SF_BUILT = 1,     // its people and cars are made
    SF_PANICKED = 2,  // they fled or ducked
    SF_ANGRY = 4,     // a parked car was taken: some went for the player
};
constexpr bool Spent(uint8_t flags) { return (flags & (SF_PANICKED | SF_ANGRY)) != 0; }  // not built again on a hand-over
constexpr float kSceneRange = 80.0f;        // the scene goes past this from the bar's door (outside)
constexpr uint64_t kClaimSettleMs = 700;    // a claim waits this long for another before the scene is built
constexpr uint64_t kHandoffWaitMs = 1500;   // the heir builds after the old owner's copies are gone

inline int SceneKey(int bar, bool room) { return bar * 2 + (room ? 1 : 0); }

// Two games claim the same scene: the one already running it keeps it; else the host; else the lower player number.
// Every game reaches the same answer from the same two claims.
inline uint8_t Winner(uint8_t a, bool aRuns, uint8_t b, bool bRuns, uint8_t host) {
    if (aRuns != bRuns) return aRuns ? a : b;
    if (a == host || b == host) return a == host ? a : b;
    return a < b ? a : b;
}

// the owner goes: the scene passes to the nearest other player still within range (the lower number on a tie), 0xFF:
// nobody, it is over
struct NearPlayer {
    uint8_t id;
    float dist;
};
inline uint8_t HandoffTo(const std::vector<NearPlayer>& players, uint8_t owner, float range) {
    uint8_t best = 0xFF;
    float bestD = range;
    for (const NearPlayer& p : players) {
        if (p.id == owner || p.dist > range) continue;
        if (best == 0xFF || p.dist < bestD || (p.dist == bestD && p.id < best)) best = p.id, bestD = p.dist;
    }
    return best;
}

struct SceneWire {
    uint8_t hour = 0, level = 0, flags = 0;
    std::vector<uint16_t> peds, cars;
    bool radio = false;
    float radioAt[4]{};
};
inline void WriteScene(Writer& w, const SceneWire& s) {
    w.U8(s.hour);
    w.U8(s.level);
    w.U8(s.flags);
    size_t n = s.peds.size() < 32 ? s.peds.size() : 32, m = s.cars.size() < 16 ? s.cars.size() : 16;
    w.U8((uint8_t)n);
    for (size_t i = 0; i < n; ++i) w.U16(s.peds[i]);
    w.U8((uint8_t)m);
    for (size_t i = 0; i < m; ++i) w.U16(s.cars[i]);
    w.U8(s.radio);
    if (s.radio)
        for (float f : s.radioAt) w.F32(f);
}
inline bool ReadScene(Reader& r, SceneWire& s) {
    s = {};
    s.hour = r.U8(), s.level = r.U8(), s.flags = r.U8();
    uint8_t n = r.U8();
    if (n > 32) return false;
    for (uint8_t i = 0; i < n && r.Ok(); ++i) s.peds.push_back(r.U16());
    uint8_t m = r.U8();
    if (m > 16) return false;
    for (uint8_t i = 0; i < m && r.Ok(); ++i) s.cars.push_back(r.U16());
    s.radio = r.U8() != 0;
    if (s.radio)
        for (float& f : s.radioAt) f = r.F32();
    return r.Ok() && s.hour < 24 && s.level >= 1 && s.level <= 3 && !(s.flags & ~7u);
}

}  // namespace coop::living::sync
