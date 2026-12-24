#pragma once
// Where the player moved a part of its car (the Mod Menu's workshop, 2.2.0): how far from the place the game gives the part,
// how it is turned and its size. In the car's axes (x to its right, y ahead, z up), about the part's own origin, so the
// two halves of a pair take the same numbers with the right one mirrored. No game code here: tools/tests/freeroam_tests.cpp
// builds this file.
#include <algorithm>
#include <cmath>

namespace coop::carparts {

constexpr float kMaxMove = 0.5f;                     // metres along each axis
constexpr float kMaxTurn = 180.0f;                   // degrees about each axis
constexpr float kMinSize = 0.5f, kMaxSize = 2.0f;

struct Adjust {
    float move[3] = {0, 0, 0};
    float turn[3] = {0, 0, 0};  // degrees about x (tilt), then y (roll), then z (heading)
    float size = 1.0f;

    bool operator==(const Adjust&) const = default;
    bool None() const { return *this == Adjust{}; }
    // a number out of its limits goes to the nearest, one that is no number to where the part was
    Adjust Safe() const {
        auto in = [](float v, float lo, float hi, float none) { return std::isfinite(v) ? std::clamp(v, lo, hi) : none; };
        Adjust a;
        for (int i = 0; i < 3; ++i) {
            a.move[i] = in(move[i], -kMaxMove, kMaxMove, 0.0f);
            a.turn[i] = in(turn[i], -kMaxTurn, kMaxTurn, 0.0f);
        }
        a.size = in(size, kMinSize, kMaxSize, 1.0f);
        return a;
    }
    Adjust Mirrored() const {  // through the car's middle plane (x = 0): a turn about x stays, the other two change sides
        Adjust a = *this;
        a.move[0] = -a.move[0];
        a.turn[1] = -a.turn[1], a.turn[2] = -a.turn[2];
        return a;
    }
};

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

inline Pose Place(const Pose& own, const Adjust& a) {
    Pose p = own;
    for (auto& axis : p.axis) {
        if (a.turn[0] != 0.0f || a.turn[1] != 0.0f || a.turn[2] != 0.0f) Turn(axis, a.turn);
        for (float& v : axis) v *= a.size;
    }
    for (int i = 0; i < 3; ++i) p.pos[i] += a.move[i];
    return p;
}

}  // namespace coop::carparts
