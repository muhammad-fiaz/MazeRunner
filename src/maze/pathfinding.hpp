// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <vector>

#include "core/types.hpp"
#include "maze/maze.hpp"

namespace mr {

// Extra cells treated as walls (temporary barriers, lockdown doors).
using BlockedSet = std::vector<Vec2i>;

inline bool isBlocked(const BlockedSet& blocked, Vec2i p) {
    for (Vec2i b : blocked) {
        if (b == p) return true;
    }
    return false;
}

// Neighbours of p that are walkable and not in `blocked`.
std::vector<Vec2i> openNeighbours(const Maze& maze, Vec2i p, const BlockedSet& blocked,
                                  bool ignoreWalls = false);

// One step from `from` along a shortest path to `to`, or Dir::None when
// already there / unreachable. A distance field towards `to` is used.
Dir nextStepTowards(const Maze& maze, Vec2i from, Vec2i to, const BlockedSet& blocked,
                    bool ignoreWalls = false);

// First open direction (deterministic order) from p other than `exclude`.
Dir pickOpenDir(const Maze& maze, Vec2i p, const BlockedSet& blocked, Dir exclude = Dir::None);

} // namespace mr
