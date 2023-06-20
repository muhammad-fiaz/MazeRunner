// SPDX-License-Identifier: GPL-3.0-only
#include "pathfinding.hpp"

#include <algorithm>
#include <queue>

namespace mr {
namespace {

std::vector<int> bfsBlocked(const Maze& maze, Vec2i from, const BlockedSet& blocked,
                            bool ignoreWalls) {
    std::vector<int> dist(static_cast<std::size_t>(maze.width * maze.height), -1);
    if (!maze.inBounds(from) || isBlocked(blocked, from)) return dist;
    std::queue<Vec2i> q;
    q.push(from);
    dist[static_cast<std::size_t>(from.y * maze.width + from.x)] = 0;
    while (!q.empty()) {
        Vec2i cur = q.front();
        q.pop();
        int cd = dist[static_cast<std::size_t>(cur.y * maze.width + cur.x)];
        for (Vec2i n : walkableNeighbours(maze, cur, ignoreWalls)) {
            if (isBlocked(blocked, n)) continue;
            std::size_t idx = static_cast<std::size_t>(n.y * maze.width + n.x);
            if (dist[idx] != -1) continue;
            dist[idx] = cd + 1;
            q.push(n);
        }
    }
    return dist;
}

Vec2i stepCell(Vec2i p, Dir d, const Maze& maze) {
    Vec2i n{p.x + dirDelta(d).x, p.y + dirDelta(d).y};
    if (n.x < 0 && maze.isTunnelRow(p.y)) n.x = maze.width - 1;
    if (n.x >= maze.width && maze.isTunnelRow(p.y)) n.x = 0;
    return n;
}

} // namespace

std::vector<Vec2i> openNeighbours(const Maze& maze, Vec2i p, const BlockedSet& blocked,
                                  bool ignoreWalls) {
    std::vector<Vec2i> out;
    for (Vec2i n : walkableNeighbours(maze, p, ignoreWalls)) {
        if (maze.isPortal(p) && n == maze.portalLink(p)) {
            out.push_back(n);
            continue;
        }
        if (!isBlocked(blocked, n)) out.push_back(n);
    }
    return out;
}

Dir nextStepTowards(const Maze& maze, Vec2i from, Vec2i to, const BlockedSet& blocked,
                    bool ignoreWalls) {
    if (from == to) return Dir::None;
    std::vector<int> dist = bfsBlocked(maze, to, blocked, ignoreWalls);
    if (distanceAt(dist, maze, from) < 0) return Dir::None;
    Dir best = Dir::None;
    int bestDist = distanceAt(dist, maze, from);
    for (Dir d : std::array<Dir, 4>{Dir::Up, Dir::Left, Dir::Down, Dir::Right}) {
        Vec2i n = stepCell(from, d, maze);
        if (!maze.inBounds(n)) continue;
        if (isBlocked(blocked, n)) continue;
        int nd = distanceAt(dist, maze, n);
        if (nd >= 0 && nd < bestDist) {
            bestDist = nd;
            best = d;
        }
    }
    // Portal shortcut: stepping onto a portal that lands closer still.
    if (best == Dir::None && maze.isPortal(from)) return Dir::None;
    return best;
}

Dir pickOpenDir(const Maze& maze, Vec2i p, const BlockedSet& blocked, Dir exclude) {
    for (Dir d : std::array<Dir, 4>{Dir::Up, Dir::Left, Dir::Down, Dir::Right}) {
        if (d == exclude) continue;
        Vec2i n = stepCell(p, d, maze);
        if (!maze.inBounds(n)) continue;
        if (!maze.traversable(n) || isBlocked(blocked, n)) continue;
        return d;
    }
    if (exclude != Dir::None) {
        Vec2i n = stepCell(p, exclude, maze);
        if (maze.inBounds(n) && maze.traversable(n) && !isBlocked(blocked, n)) return exclude;
    }
    return Dir::None;
}

} // namespace mr
