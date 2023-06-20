// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "core/types.hpp"

namespace mr {

enum class Tile : std::uint8_t { Wall, Floor, Portal, Trap, Den, Tunnel };

enum class ItemKind : std::uint8_t { Shield, Speed, Freeze, Magnet, MapReveal, ExtraLife };

struct ItemPlacement {
    Vec2i pos;
    ItemKind kind = ItemKind::Speed;
};

enum class LevelEvent : std::uint8_t { None, Blackout, Lockdown, ShiftingWalls, GoldRush };

inline const char* levelEventName(LevelEvent e) {
    switch (e) {
        case LevelEvent::None: return "Calm Dark";
        case LevelEvent::Blackout: return "BLACKOUT";
        case LevelEvent::Lockdown: return "LOCKDOWN";
        case LevelEvent::ShiftingWalls: return "SHIFTING WALLS";
        case LevelEvent::GoldRush: return "GOLD RUSH";
    }
    return "Calm Dark";
}

struct Maze {
    int width = 0;
    int height = 0;
    int level = 1;
    std::uint64_t seed = 0;
    std::vector<Tile> tiles;
    Vec2i playerSpawn{1, 1};
    std::vector<Vec2i> enemySpawns; // den cells first, then far cells
    std::vector<Vec2i> shards;
    std::vector<Vec2i> flares;
    std::vector<ItemPlacement> items;
    std::vector<Vec2i> traps;
    std::vector<Vec2i> notes;
    std::vector<std::pair<Vec2i, Vec2i>> portalPairs;
    Vec2i wardenPost{1, 1};

    [[nodiscard]] bool inBounds(Vec2i p) const {
        return p.x >= 0 && p.y >= 0 && p.x < width && p.y < height;
    }
    [[nodiscard]] Tile at(Vec2i p) const {
        if (!inBounds(p)) return Tile::Wall;
        return tiles[static_cast<std::size_t>(p.y * width + p.x)];
    }
    [[nodiscard]] Tile& mutAt(Vec2i p) {
        return tiles[static_cast<std::size_t>(p.y * width + p.x)];
    }
    [[nodiscard]] bool isWall(Vec2i p) const { return at(p) == Tile::Wall; }
    [[nodiscard]] bool traversable(Vec2i p) const { return at(p) != Tile::Wall; }
    [[nodiscard]] bool isTunnelRow(int y) const {
        return y >= 0 && y < height &&
               (at({0, y}) == Tile::Tunnel || at({width - 1, y}) == Tile::Tunnel);
    }
    // Linked portal cell, or the cell itself when not a portal.
    [[nodiscard]] Vec2i portalLink(Vec2i p) const {
        for (const auto& [a, b] : portalPairs) {
            if (a == p) return b;
            if (b == p) return a;
        }
        return p;
    }
    [[nodiscard]] bool isPortal(Vec2i p) const {
        if (at(p) != Tile::Portal) return false;
        return portalLink(p) != p;
    }
};

// All walkable neighbours of p, honouring wrap tunnels and portal links.
// When ignoreWalls is set, walls are also traversable (phantom movement).
std::vector<Vec2i> walkableNeighbours(const Maze& maze, Vec2i p, bool ignoreWalls = false);

// BFS distance field from `from` (-1 = unreachable). Portal and wrap edges count.
std::vector<int> bfsDistances(const Maze& maze, Vec2i from, bool ignoreWalls = false);

[[nodiscard]] int distanceAt(const std::vector<int>& dist, const Maze& maze, Vec2i p);

bool verifyWinnable(const Maze& maze);
LevelEvent eventForLevel(std::uint64_t seed, int level);
void mazeSizeForLevel(int level, int& width, int& height);

// Generate a braided maze, verify every shard/item/flare is reachable, and
// retry with derived seeds until a winnable map is produced.
[[nodiscard]] std::expected<Maze, std::string> generateMaze(std::uint64_t seed, int level);

} // namespace mr
