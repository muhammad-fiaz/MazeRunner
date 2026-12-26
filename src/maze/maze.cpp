// SPDX-License-Identifier: GPL-3.0-only
#include "maze/maze.hpp"

#include <algorithm>
#include <queue>
#include <set>

#include "core/rng.hpp"

namespace mr {
namespace {

constexpr std::array<Dir, 4> kDirs{Dir::Up, Dir::Down, Dir::Left, Dir::Right};

std::vector<Vec2i> shuffled(std::vector<Vec2i> v, Rng& rng) {
    for (std::size_t i = v.size(); i > 1; --i) {
        std::size_t j = static_cast<std::size_t>(rng.below(i));
        std::swap(v[i - 1], v[j]);
    }
    return v;
}

void carveOpenArea(Maze& m, Vec2i topLeft, int w, int h) {
    for (int y = topLeft.y; y < topLeft.y + h; ++y) {
        for (int x = topLeft.x; x < topLeft.x + w; ++x) {
            if (m.inBounds({x, y}) && m.at({x, y}) == Tile::Wall) m.mutAt({x, y}) = Tile::Floor;
        }
    }
}

Maze buildMaze(std::uint64_t seed, int level) {
    Maze m;
    m.seed = seed;
    m.level = level;
    mazeSizeForLevel(level, m.width, m.height);
    m.tiles.assign(static_cast<std::size_t>(m.width * m.height), Tile::Wall);
    Rng rng(seed);

    // Recursive backtracker over the odd-coordinate lattice.
    const int cols = (m.width - 1) / 2;
    const int rows = (m.height - 1) / 2;
    std::vector<char> visited(static_cast<std::size_t>(cols * rows), 0);
    auto lattice = [](int cx, int cy) { return Vec2i{cx * 2 + 1, cy * 2 + 1}; };
    std::vector<Vec2i> stack{{0, 0}};
    visited[0] = 1;
    m.mutAt(lattice(0, 0)) = Tile::Floor;
    while (!stack.empty()) {
        Vec2i cur = stack.back();
        std::vector<Vec2i> options;
        for (Dir d : kDirs) {
            Vec2i n{cur.x + dirDelta(d).x, cur.y + dirDelta(d).y};
            if (n.x >= 0 && n.y >= 0 && n.x < cols && n.y < rows &&
                !visited[static_cast<std::size_t>(n.y * cols + n.x)]) {
                options.push_back(n);
            }
        }
        if (options.empty()) {
            stack.pop_back();
            continue;
        }
        Vec2i nxt = rng.pick(options);
        Vec2i wall{(lattice(cur.x, cur.y).x + lattice(nxt.x, nxt.y).x) / 2,
                   (lattice(cur.x, cur.y).y + lattice(nxt.x, nxt.y).y) / 2};
        m.mutAt(wall) = Tile::Floor;
        m.mutAt(lattice(nxt.x, nxt.y)) = Tile::Floor;
        visited[static_cast<std::size_t>(nxt.y * cols + nxt.x)] = 1;
        stack.push_back(nxt);
    }

    // Braid: knock out some remaining walls to create loops, few dead ends.
    for (int y = 1; y + 1 < m.height; ++y) {
        for (int x = 1; x + 1 < m.width; ++x) {
            if (m.at({x, y}) != Tile::Wall) continue;
            bool horiz = m.traversable({x - 1, y}) && m.traversable({x + 1, y});
            bool vert = m.traversable({x, y - 1}) && m.traversable({x, y + 1});
            if ((horiz || vert) && rng.chance(0.28)) m.mutAt({x, y}) = Tile::Floor;
        }
    }

    // A few open areas so chases have room to breathe.
    for (int i = 0; i < 3; ++i) {
        int ox = rng.range(2, m.width - 5);
        int oy = rng.range(2, m.height - 5);
        carveOpenArea(m, {ox, oy}, 3, 3);
    }

    m.playerSpawn = {1, 1};
    m.mutAt(m.playerSpawn) = Tile::Floor;

    std::vector<int> dist = bfsDistances(m, m.playerSpawn);
    auto farthest = [&](int minDist) {
        std::vector<Vec2i> best;
        int bestD = -1;
        for (int y = 0; y < m.height; ++y) {
            for (int x = 0; x < m.width; ++x) {
                Vec2i p{x, y};
                if (!m.traversable(p)) continue;
                int d = distanceAt(dist, m, p);
                if (d >= minDist && d > bestD) {
                    bestD = d;
                    best = {p};
                } else if (d == bestD && d >= minDist) {
                    best.push_back(p);
                }
            }
        }
        if (best.empty()) return m.playerSpawn;
        return rng.pick(best);
    };

    // Enemy den: a carved pocket near the farthest reachable cell.
    Vec2i denAnchor = farthest(6);
    Vec2i denTop{std::clamp(denAnchor.x - 1, 1, m.width - 4),
                 std::clamp(denAnchor.y - 1, 1, m.height - 4)};
    for (int y = denTop.y; y < denTop.y + 3; ++y) {
        for (int x = denTop.x; x < denTop.x + 3; ++x) {
            m.mutAt({x, y}) = Tile::Den;
        }
    }
    // Make sure the den connects to the maze.
    bool denConnected = false;
    for (int y = denTop.y; y < denTop.y + 3 && !denConnected; ++y) {
        for (int x = denTop.x; x < denTop.x + 3 && !denConnected; ++x) {
            for (Dir d : kDirs) {
                Vec2i n{x + dirDelta(d).x, y + dirDelta(d).y};
                if (m.traversable(n) && m.at(n) != Tile::Den) denConnected = true;
            }
        }
    }
    if (!denConnected) {
        // Punch a corridor from the den towards the player spawn.
        Vec2i cur = denTop;
        while (cur != m.playerSpawn) {
            if (cur.x > m.playerSpawn.x) cur.x -= 1;
            if (cur.y > m.playerSpawn.y) cur.y -= 1;
            if (m.at(cur) == Tile::Wall) m.mutAt(cur) = Tile::Floor;
            if (cur.x < m.playerSpawn.x) cur.x += 1;
            if (cur.y < m.playerSpawn.y) cur.y += 1;
        }
    }
    dist = bfsDistances(m, m.playerSpawn);

    std::vector<Vec2i> denCells;
    for (int y = denTop.y; y < denTop.y + 3; ++y) {
        for (int x = denTop.x; x < denTop.x + 3; ++x) {
            Vec2i p{x, y};
            if (distanceAt(dist, m, p) >= 6 && manhattan(p, m.playerSpawn) >= 6) denCells.push_back(p);
        }
    }
    std::vector<Vec2i> farCells;
    for (int y = 0; y < m.height; ++y) {
        for (int x = 0; x < m.width; ++x) {
            Vec2i p{x, y};
            if (m.traversable(p) && distanceAt(dist, m, p) >= 8) farCells.push_back(p);
        }
    }
    farCells = shuffled(farCells, rng);
    m.enemySpawns = denCells;
    for (Vec2i p : farCells) {
        if (m.enemySpawns.size() >= 12) break;
        bool dup = false;
        for (Vec2i q : m.enemySpawns) dup = dup || (q == p);
        if (!dup) m.enemySpawns.push_back(p);
    }
    // Ensure we have enough spawns and none are too close to the player.
    std::vector<Vec2i> safe;
    for (Vec2i p : m.enemySpawns) {
        if (distanceAt(dist, m, p) >= 6 && manhattan(p, m.playerSpawn) >= 6) safe.push_back(p);
    }
    for (Vec2i p : farCells) {
        if (safe.size() >= 12) break;
        bool dup = false;
        for (Vec2i q : safe) dup = dup || (q == p);
        if (!dup && distanceAt(dist, m, p) >= 6 && manhattan(p, m.playerSpawn) >= 6) safe.push_back(p);
    }
    if (safe.empty()) {
        Vec2i f = farthest(6);
        if (manhattan(f, m.playerSpawn) < 6) f = {m.width - 2, m.height - 2};
        safe.push_back(f);
    }
    m.enemySpawns = std::move(safe);

    auto allFloors = [&]() {
        std::vector<Vec2i> floors;
        for (int y = 0; y < m.height; ++y) {
            for (int x = 0; x < m.width; ++x) {
                Vec2i p{x, y};
                if (m.traversable(p)) floors.push_back(p);
            }
        }
        return floors;
    };
    auto farFloor = [&](const std::set<Vec2i>& avoid, int minPlayerDist) {
        std::vector<Vec2i> cands;
        for (Vec2i p : allFloors()) {
            if (avoid.contains(p)) continue;
            if (distanceAt(dist, m, p) < minPlayerDist || distanceAt(dist, m, p) < 0) continue;
            cands.push_back(p);
        }
        if (cands.empty()) return Vec2i{-1, -1};
        return rng.pick(cands);
    };

    std::set<Vec2i> reserved{m.playerSpawn};
    for (Vec2i p : m.enemySpawns) reserved.insert(p);

    // Wrap-around tunnel on a middle row.
    int tunnelY = (m.height / 2) | 1;
    if (tunnelY < 1) tunnelY = 1;
    if (tunnelY > m.height - 2) tunnelY = m.height - 2;
    for (int x = 1; x < m.width - 1; ++x) {
        if (m.at({x, tunnelY}) == Tile::Wall && rng.chance(0.5)) {
            m.mutAt({x, tunnelY}) = Tile::Floor;
        }
    }
    m.mutAt({0, tunnelY}) = Tile::Tunnel;
    m.mutAt({m.width - 1, tunnelY}) = Tile::Tunnel;
    if (m.at({1, tunnelY}) == Tile::Wall) m.mutAt({1, tunnelY}) = Tile::Floor;
    if (m.at({m.width - 2, tunnelY}) == Tile::Wall) m.mutAt({m.width - 2, tunnelY}) = Tile::Floor;
    dist = bfsDistances(m, m.playerSpawn);

    // Two portal pairs linking distant floors.
    for (int pair = 0; pair < 2; ++pair) {
        Vec2i a = farFloor(reserved, 5);
        if (a.x < 0) break;
        reserved.insert(a);
        Vec2i b = farFloor(reserved, 5);
        if (b.x < 0) break;
        reserved.insert(b);
        m.mutAt(a) = Tile::Portal;
        m.mutAt(b) = Tile::Portal;
        m.portalPairs.push_back({a, b});
    }
    dist = bfsDistances(m, m.playerSpawn);

    // Traps on mid-distance floors.
    for (int i = 0; i < 4; ++i) {
        Vec2i t = farFloor(reserved, 4);
        if (t.x < 0) break;
        reserved.insert(t);
        m.mutAt(t) = Tile::Trap;
        m.traps.push_back(t);
    }

    // Shards: a good share of all floors, never beside the spawn.
    std::vector<Vec2i> shardPool;
    for (Vec2i p : allFloors()) {
        if (reserved.contains(p)) continue;
        int d = distanceAt(dist, m, p);
        if (d < 3) continue;
        shardPool.push_back(p);
    }
    shardPool = shuffled(shardPool, rng);
    int shardTarget = std::clamp(static_cast<int>(allFloors().size()) / 3, 24, 130);
    for (int i = 0; i < shardTarget && i < static_cast<int>(shardPool.size()); ++i) {
        m.shards.push_back(shardPool[static_cast<std::size_t>(i)]);
        reserved.insert(shardPool[static_cast<std::size_t>(i)]);
    }

    // Flares at the far end of the maze, spread out.
    for (int i = 0; i < 4; ++i) {
        Vec2i f = farFloor(reserved, 7);
        if (f.x < 0) break;
        reserved.insert(f);
        m.flares.push_back(f);
    }

    // One pickup of most kinds per level; extra life rarely.
    auto placeItem = [&](ItemKind kind) {
        Vec2i p = farFloor(reserved, 4);
        if (p.x < 0) return;
        reserved.insert(p);
        m.items.push_back({p, kind});
    };
    placeItem(ItemKind::Shield);
    placeItem(ItemKind::Speed);
    placeItem(ItemKind::Speed);
    placeItem(ItemKind::Freeze);
    placeItem(ItemKind::Magnet);
    placeItem(ItemKind::MapReveal);
    if (level % 3 == 0 || rng.chance(0.3)) placeItem(ItemKind::ExtraLife);

    // Story notes.
    for (int i = 0; i < 3; ++i) {
        Vec2i n = farFloor(reserved, 4);
        if (n.x < 0) break;
        reserved.insert(n);
        m.notes.push_back(n);
    }

    // Densest shard cluster -> the Warden's post.
    int bestScore = -1;
    Vec2i best = m.playerSpawn;
    for (Vec2i s : m.shards) {
        int score = 0;
        for (Vec2i o : m.shards) {
            if (manhattan(s, o) <= 2) ++score;
        }
        if (score > bestScore) {
            bestScore = score;
            best = s;
        }
    }
    m.wardenPost = m.traversable(best) ? best : m.playerSpawn;

    m.tiles.shrink_to_fit();
    return m;
}

} // namespace

void mazeSizeForLevel(int level, int& width, int& height) {
    int grow = std::clamp(level - 1, 0, 40);
    width = 31 + grow * 2;
    height = 19 + grow;
    if (width > 101) width = 101;
    if (height > 49) height = 49;
    if (width % 2 == 0) width -= 1;
    if (height % 2 == 0) height -= 1;
}

std::vector<Vec2i> walkableNeighbours(const Maze& maze, Vec2i p, bool ignoreWalls) {
    std::vector<Vec2i> out;
    for (Dir d : std::array<Dir, 4>{Dir::Up, Dir::Down, Dir::Left, Dir::Right}) {
        Vec2i n{p.x + dirDelta(d).x, p.y + dirDelta(d).y};
        // Wrap-around tunnel edges.
        if (n.x < 0 && maze.isTunnelRow(p.y)) n.x = maze.width - 1;
        if (n.x >= maze.width && maze.isTunnelRow(p.y)) n.x = 0;
        if (!maze.inBounds(n)) continue;
        if (!ignoreWalls && maze.isWall(n)) continue;
        out.push_back(n);
    }
    // Portal link is an extra edge (used by BFS distance fields).
    if (maze.isPortal(p)) out.push_back(maze.portalLink(p));
    return out;
}

std::vector<int> bfsDistances(const Maze& maze, Vec2i from, bool ignoreWalls) {
    std::vector<int> dist(static_cast<std::size_t>(maze.width * maze.height), -1);
    if (!maze.inBounds(from)) return dist;
    std::queue<Vec2i> q;
    q.push(from);
    dist[static_cast<std::size_t>(from.y * maze.width + from.x)] = 0;
    while (!q.empty()) {
        Vec2i cur = q.front();
        q.pop();
        int cd = dist[static_cast<std::size_t>(cur.y * maze.width + cur.x)];
        for (Vec2i n : walkableNeighbours(maze, cur, ignoreWalls)) {
            std::size_t idx = static_cast<std::size_t>(n.y * maze.width + n.x);
            if (dist[idx] != -1) continue;
            dist[idx] = cd + 1;
            q.push(n);
        }
    }
    return dist;
}

int distanceAt(const std::vector<int>& dist, const Maze& maze, Vec2i p) {
    if (!maze.inBounds(p)) return -1;
    return dist[static_cast<std::size_t>(p.y * maze.width + p.x)];
}

bool verifyWinnable(const Maze& maze) {
    if (maze.shards.empty()) return false;
    std::vector<int> dist = bfsDistances(maze, maze.playerSpawn);
    auto reachable = [&](Vec2i p) { return distanceAt(dist, maze, p) >= 0; };
    for (Vec2i s : maze.shards) if (!reachable(s)) return false;
    for (Vec2i f : maze.flares) if (!reachable(f)) return false;
    for (const auto& it : maze.items) if (!reachable(it.pos)) return false;
    for (Vec2i n : maze.notes) if (!reachable(n)) return false;
    for (Vec2i e : maze.enemySpawns) if (!reachable(e)) return false;
    return reachable(maze.wardenPost);
}

LevelEvent eventForLevel(std::uint64_t seed, int level) {
    Rng rng(hashCombine(seed, static_cast<std::uint64_t>(level * 7919 + 104729)));
    double roll = rng.uniform();
    if (level < 2) return LevelEvent::None;
    if (roll < 0.16) return LevelEvent::Blackout;
    if (roll < 0.32) return LevelEvent::Lockdown;
    if (roll < 0.48) return LevelEvent::ShiftingWalls;
    if (roll < 0.66) return LevelEvent::GoldRush;
    return LevelEvent::None;
}

std::expected<Maze, std::string> generateMaze(std::uint64_t seed, int level) {
    for (int attempt = 0; attempt < 24; ++attempt) {
        std::uint64_t s = hashCombine(seed, static_cast<std::uint64_t>(level) * 2654435761ULL +
                                                static_cast<std::uint64_t>(attempt * 97 + 13));
        Maze m = buildMaze(s, level);
        if (verifyWinnable(m)) return m;
    }
    return std::unexpected<std::string>("could not generate a winnable maze");
}

} // namespace mr
