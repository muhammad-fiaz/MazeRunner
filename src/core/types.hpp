// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <compare>

namespace mr {

struct Vec2i {
    int x = 0;
    int y = 0;
    auto operator<=>(const Vec2i&) const = default;
    bool operator==(const Vec2i&) const = default;
};

inline Vec2i operator+(Vec2i a, Vec2i b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2i operator-(Vec2i a, Vec2i b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2i operator*(Vec2i a, int s) { return {a.x * s, a.y * s}; }
inline Vec2i& operator+=(Vec2i& a, Vec2i b) { a.x += b.x; a.y += b.y; return a; }

struct Vec2d {
    double x = 0.0;
    double y = 0.0;
};

inline int manhattan(Vec2i a, Vec2i b) {
    int dx = a.x > b.x ? a.x - b.x : b.x - a.x;
    int dy = a.y > b.y ? a.y - b.y : b.y - a.y;
    return dx + dy;
}

enum class Dir : std::uint8_t { None, Up, Down, Left, Right };

constexpr Vec2i dirDelta(Dir d) {
    switch (d) {
        case Dir::Up: return {0, -1};
        case Dir::Down: return {0, 1};
        case Dir::Left: return {-1, 0};
        case Dir::Right: return {1, 0};
        case Dir::None: return {0, 0};
    }
    return {0, 0};
}

constexpr Dir oppositeDir(Dir d) {
    switch (d) {
        case Dir::Up: return Dir::Down;
        case Dir::Down: return Dir::Up;
        case Dir::Left: return Dir::Right;
        case Dir::Right: return Dir::Left;
        case Dir::None: return Dir::None;
    }
    return Dir::None;
}

constexpr Dir dirFromDelta(Vec2i d) {
    if (d.x == 0 && d.y == -1) return Dir::Up;
    if (d.x == 0 && d.y == 1) return Dir::Down;
    if (d.x == -1 && d.y == 0) return Dir::Left;
    if (d.x == 1 && d.y == 0) return Dir::Right;
    return Dir::None;
}

enum class Difficulty : std::uint8_t { Relaxed, Normal, Hardcore };
enum class ThemeKind : std::uint8_t { Ember, Spectre, Mono };
enum class WallStyle : std::uint8_t { Block, Classic, Box, Hatch };

inline const char* difficultyName(Difficulty d) {
    switch (d) {
        case Difficulty::Relaxed: return "Relaxed";
        case Difficulty::Normal: return "Normal";
        case Difficulty::Hardcore: return "Hardcore";
    }
    return "Normal";
}

inline const char* themeName(ThemeKind t) {
    switch (t) {
        case ThemeKind::Ember: return "Ember";
        case ThemeKind::Spectre: return "Spectre";
        case ThemeKind::Mono: return "Mono";
    }
    return "Ember";
}

inline const char* wallStyleName(WallStyle w) {
    switch (w) {
        case WallStyle::Block: return "Block";
        case WallStyle::Classic: return "Classic";
        case WallStyle::Box: return "Box";
        case WallStyle::Hatch: return "Hatch";
    }
    return "Block";
}

} // namespace mr
