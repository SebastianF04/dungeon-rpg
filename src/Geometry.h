#pragma once

#include <cmath>

// Plain maths types for game logic. Units are world pixels, y points down.

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 v, float s) { return {v.x * s, v.y * s}; }

inline float length(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline Vec2 lerp(Vec2 a, Vec2 b, float t) { return a + (b - a) * t; }

// Axis-aligned box; (x, y) is the top-left corner.
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

inline Rect squareAt(Vec2 center, float size) {
    return {center.x - size / 2, center.y - size / 2, size, size};
}
inline Vec2 centerOf(Rect r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

// Boxes that only share an edge do not overlap.
inline bool overlaps(Rect a, Rect b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
