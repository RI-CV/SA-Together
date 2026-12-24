#pragma once
// Where the player moved a part of its car (the Mod Menu's workshop, 2.2.0): how far from the place the game gives the part,
// how it is turned and how far it is stretched each way. In the car's axes (x to its right, y ahead, z up), about the part's own origin, so the
// two halves of a pair take the same numbers with the right one mirrored. No game code here: tools/tests/freeroam_tests.cpp
// builds this file.
#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <string>

#include "common/lib/buffer/Buffer.h"

namespace coop::carparts {

constexpr float kMaxMove = 2.5f;                     // metres along each axis
constexpr float kMaxTurn = 180.0f;                   // degrees about each axis
constexpr float kMinSize = 0.2f, kMaxSize = 5.0f;

struct Adjust {
    float move[3] = {0, 0, 0};
    float turn[3] = {0, 0, 0};  // degrees about x (tilt), then y (roll), then z (heading)
    float size[3] = {1, 1, 1};  // its width, length and height along the car's axes, stretched before it is turned

    bool operator==(const Adjust&) const = default;
    bool None() const { return *this == Adjust{}; }
    // a number out of its limits goes to the nearest, one that is no number to where the part was
    Adjust Safe() const {
        auto in = [](float v, float lo, float hi, float none) { return std::isfinite(v) ? std::clamp(v, lo, hi) : none; };
        Adjust a;
        for (int i = 0; i < 3; ++i) {
            a.move[i] = in(move[i], -kMaxMove, kMaxMove, 0.0f);
            a.turn[i] = in(turn[i], -kMaxTurn, kMaxTurn, 0.0f);
            a.size[i] = in(size[i], kMinSize, kMaxSize, 1.0f);
        }
        return a;
    }
    Adjust Mirrored() const {  // through the car's middle plane (x = 0): a turn about x stays, the other two change sides
        Adjust a = *this;
        a.move[0] = -a.move[0];
        a.turn[1] = -a.turn[1], a.turn[2] = -a.turn[2];
        return a;
    }
};

// The menu's rows: what an arrow changes, a small step or a big one (centimetres, degrees, percent), on whole steps so
// that a value brought back is exactly the one it had
enum Value { MOVE_X, MOVE_Y, MOVE_Z, TURN_X, TURN_Y, TURN_Z, SIZE_X, SIZE_Y, SIZE_Z, VALUES };
inline int Shown(const Adjust& a, Value v) {  // cm, degrees, %
    float f = v <= MOVE_Z ? a.move[v] * 100.0f : v <= TURN_Z ? a.turn[v - TURN_X] : a.size[v - SIZE_X] * 100.0f;
    return (int)std::lround(f);
}
inline Adjust With(Adjust a, Value v, int shown) {
    if (v <= MOVE_Z) a.move[v] = (float)shown / 100.0f;
    else if (v <= TURN_Z) a.turn[v - TURN_X] = (float)shown;
    else a.size[v - SIZE_X] = (float)shown / 100.0f;
    return a.Safe();
}
inline Adjust Stepped(const Adjust& a, Value v, int direction, bool big) {
    int step = v <= MOVE_Z ? (big ? 5 : 1) : v <= TURN_Z ? (big ? 15 : 1) : (big ? 10 : 1);
    int to = Shown(a, v) + direction * step;
    if (v >= TURN_X && v <= TURN_Z) {  // round and round, 180 once
        while (to > 180) to -= 360;
        while (to <= -180) to += 360;
    }
    return With(a, v, to);
}
// all three sizes at once, by as much each; it stops where the first of them does, so that the shape comes back the same
inline Adjust Resized(const Adjust& a, int direction, bool big) {
    int by = direction * (big ? 10 : 1);
    for (int v = SIZE_X; v <= SIZE_Z; ++v) {
        int shown = Shown(a, (Value)v);
        by = std::clamp(by, std::min(0, (int)std::lround(kMinSize * 100) - shown), std::max(0, (int)std::lround(kMaxSize * 100) - shown));
    }
    Adjust b = a;
    for (int v = SIZE_X; v <= SIZE_Z; ++v) b = With(b, (Value)v, Shown(a, (Value)v) + by);
    return b;
}

// A car's adjusted parts, by the part its list has (the left half of a pair). They go to the other games at the end of the
// car's look (G_VEH_STATUS), where one before 2.2.0 stops reading: u8 n, n x {u16 part, i16 cm x y z, i16 degrees x y z,
// i16 % x y z}, the menu's whole steps
using Adjusted = std::map<int, Adjust>;
constexpr int kCarParts = 15;  // CVehicle::m_anUpgrades
inline void KeepOn(Adjusted& all, const int16_t (&on)[kCarParts]) {  // only the parts that are on the car
    std::erase_if(all, [&](const auto& p) { return std::find(on, on + kCarParts, (int16_t)p.first) == on + kCarParts; });
}
inline void WriteAdjusted(Writer& w, const Adjusted& all) {
    int n = std::min((int)all.size(), kCarParts);
    w.U8((uint8_t)n);
    for (auto it = all.begin(); n-- > 0; ++it) {
        w.U16((uint16_t)it->first);
        for (int v = 0; v < VALUES; ++v) w.I16((int16_t)Shown(it->second, (Value)v));
    }
}
// false: no such list (cut short, more than a car holds). What is out of its limits goes to the nearest one, a part that is
// not on the car is left out. Nothing at all: a game before 2.2.0 runs the car now and says nothing of them, they stay as
// they were (`all` as it comes in) for the parts still on it
inline bool ReadAdjusted(Reader& r, const int16_t (&on)[kCarParts], Adjusted& all) {
    if (!r.Remaining()) return KeepOn(all, on), true;
    all.clear();
    int n = r.U8();
    if (!r.Ok() || n > kCarParts) return false;
    while (n-- > 0) {
        int part = r.U16();
        Adjust a;
        for (int v = 0; v < VALUES; ++v) a = With(a, (Value)v, r.I16());
        if (!r.Ok()) return all.clear(), false;
        if (!a.None()) all[part] = a;
    }
    KeepOn(all, on);
    return true;
}

// As a personal vehicle's line of vehicles.ini: the car's model, then each part with its values as the menu shows them,
// "560;1138 0 10 30 20 0 0 150 100 100;1026 ...". The model: a game before 2.2.0 leaves the line as it was and may put another car
// in the place
inline std::string AdjustedText(int model, const Adjusted& all) {
    if (all.empty()) return {};
    std::string s = std::to_string(model);
    for (const auto& [part, a] : all) {
        s += ';' + std::to_string(part);
        for (int v = 0; v < VALUES; ++v) s += ' ' + std::to_string(Shown(a, (Value)v));
    }
    return s;
}
inline Adjusted AdjustedFrom(const std::string& text, int model, const int16_t (&on)[kCarParts]) {
    Adjusted all;
    std::istringstream line(text);
    std::string one;
    if (!std::getline(line, one, ';') || one != std::to_string(model)) return all;
    while (std::getline(line, one, ';')) {
        std::istringstream values(one);
        int part = 0, shown[VALUES];
        values >> part;
        for (int v = 0; v <= SIZE_X; ++v) values >> shown[v];
        if (!values) continue;  // written by hand, not whole: that part as the game puts it
        if (!(values >> shown[SIZE_Y] >> shown[SIZE_Z])) shown[SIZE_Y] = shown[SIZE_Z] = shown[SIZE_X];  // one size, as at first
        Adjust a;
        for (int v = 0; v < VALUES; ++v) a = With(a, (Value)v, shown[v]);
        if (!a.None()) all[part] = a;
    }
    KeepOn(all, on);
    return all;
}

// A frame's place in its parent as RenderWare keeps it: a point p of the part is at p.x * axis[0] + p.y * axis[1] +
// p.z * axis[2] + pos
struct Pose {
    float axis[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    float pos[3] = {0, 0, 0};
};

inline void Turn(float (&v)[3], const float (&degrees)[3]) {
    for (int about = 0; about < 3; ++about) {
        float r = degrees[about] * 3.14159265f / 180.0f, c = std::cos(r), s = std::sin(r);
        int i = (about + 1) % 3, j = (about + 2) % 3;
        float a = v[i], b = v[j];
        v[i] = a * c - b * s;
        v[j] = a * s + b * c;
    }
}

// `about`: the point of the part that stays where it is as the part turns and grows (its own origin; for a part whose origin
// is far from what is drawn, as an exhaust's in the middle of the car, the middle of the drawing).
// `wheel`: its width is along its axle (its own x) and its length across that, whichever way it steers; rolling changes
// neither, so a stretched one keeps its outline
inline Pose Place(const Pose& own, const Adjust& a, const float (&about)[3] = {0, 0, 0}, bool wheel = false) {
    Pose p = own;
    float steer = wheel ? std::atan2(own.axis[0][1], own.axis[0][0]) : 0.0f, c = std::cos(steer), s = std::sin(steer);
    for (auto& axis : p.axis) {
        if (wheel) {
            float width = (axis[0] * c + axis[1] * s) * a.size[0], length = (axis[1] * c - axis[0] * s) * a.size[1];
            axis[0] = width * c - length * s;
            axis[1] = width * s + length * c;
        } else {
            axis[0] *= a.size[0];
            axis[1] *= a.size[1];
        }
        axis[2] *= a.size[2];
        if (a.turn[0] != 0.0f || a.turn[1] != 0.0f || a.turn[2] != 0.0f) Turn(axis, a.turn);
    }
    for (int i = 0; i < 3; ++i) {
        p.pos[i] += a.move[i];
        for (int r = 0; r < 3; ++r) p.pos[i] += about[r] * (own.axis[r][i] - p.axis[r][i]);
    }
    return p;
}

// `child` hung in `parent`: where it is in the parent's own parent
inline Pose Within(const Pose& child, const Pose& parent) {
    Pose p;
    auto turned = [&](const float (&v)[3], int i) { return v[0] * parent.axis[0][i] + v[1] * parent.axis[1][i] + v[2] * parent.axis[2][i]; };
    for (int i = 0; i < 3; ++i) {
        for (int row = 0; row < 3; ++row) p.axis[row][i] = turned(child.axis[row], i);
        p.pos[i] = turned(child.pos, i) + parent.pos[i];
    }
    return p;
}
// the child that hung in `parent` comes to `at`; false for a parent with no room in it (a size of 0)
inline bool ChildAt(const Pose& at, const Pose& parent, Pose& child) {
    const auto& m = parent.axis;
    float inv[3][3];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            inv[c][r] = m[(r + 1) % 3][(c + 1) % 3] * m[(r + 2) % 3][(c + 2) % 3] - m[(r + 1) % 3][(c + 2) % 3] * m[(r + 2) % 3][(c + 1) % 3];
    float det = m[0][0] * inv[0][0] + m[0][1] * inv[1][0] + m[0][2] * inv[2][0];
    if (!(std::fabs(det) > 1e-6f)) return false;
    Pose back;  // the parent undone
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) back.axis[r][c] = inv[r][c] / det;
    for (int i = 0; i < 3; ++i)
        back.pos[i] = -(parent.pos[0] * back.axis[0][i] + parent.pos[1] * back.axis[1][i] + parent.pos[2] * back.axis[2][i]);
    child = Within(at, back);
    return true;
}

}  // namespace coop::carparts
