// SPDX-License-Identifier: GPL-3.0-only
#include "test_support.hpp"

#include "core/rng.hpp"
#include "maze/maze.hpp"
#include "maze/pathfinding.hpp"

using namespace mr;

TEST("rng is deterministic for a seed") {
    Rng a(42);
    Rng b(42);
    for (int i = 0; i < 100; ++i) CHECK(a.next() == b.next());
    Rng c(43);
    Rng d(42);
    bool differ = false;
    for (int i = 0; i < 10; ++i) differ = differ || (c.next() != d.next());
    CHECK(differ);
}

TEST("rng respects bounds") {
    Rng rng(7);
    for (int i = 0; i < 1000; ++i) {
        int v = rng.range(3, 9);
        CHECK(v >= 3);
        CHECK(v <= 9);
        double u = rng.uniform();
        CHECK(u >= 0.0);
        CHECK(u < 1.0);
    }
}

TEST("maze sizes scale and cap") {
    int w1 = 0;
    int h1 = 0;
    int wBig = 0;
    int hBig = 0;
    mazeSizeForLevel(1, w1, h1);
    mazeSizeForLevel(1000, wBig, hBig);
    CHECK(w1 < wBig);
    CHECK(wBig <= 101);
    CHECK(hBig <= 49);
    CHECK(wBig % 2 == 1);
    CHECK(hBig % 2 == 1);
}

TEST("generated mazes are winnable") {
    for (std::uint64_t seed = 1; seed <= 60; ++seed) {
        int level = static_cast<int>(seed % 12) + 1;
        auto maze = generateMaze(seed * 7919, level);
        REQUIRE(maze.has_value());
        CHECK(verifyWinnable(*maze));
        CHECK_FALSE(maze->shards.empty());
        CHECK_FALSE(maze->enemySpawns.empty());
        for (Vec2i s : maze->enemySpawns) {
            CHECK(manhattan(s, maze->playerSpawn) >= 6);
        }
        // Seeded replay is identical.
        auto again = generateMaze(seed * 7919, level);
        REQUIRE(again.has_value());
        CHECK(again->shards == maze->shards);
        CHECK(again->playerSpawn == maze->playerSpawn);
    }
}

TEST("10000 generated levels are valid") {
    for (int i = 0; i < 10000; ++i) {
        int level = (i % 30) + 1;
        auto maze = generateMaze(static_cast<std::uint64_t>(i * 2654435761ULL + 97), level);
        REQUIRE(maze.has_value());
        REQUIRE(verifyWinnable(*maze));
        if (i % 500 == 0) {
            // Player can reach every portal pair and the warden post.
            std::vector<int> dist = bfsDistances(*maze, maze->playerSpawn);
            for (const auto& [a, b] : maze->portalPairs) {
                CHECK(distanceAt(dist, *maze, a) >= 0);
                CHECK(distanceAt(dist, *maze, b) >= 0);
            }
            CHECK(distanceAt(dist, *maze, maze->wardenPost) >= 0);
        }
    }
}

TEST("pathfinding steps towards the target") {
    auto maze = generateMaze(12345, 3);
    REQUIRE(maze.has_value());
    BlockedSet blocked;
    Vec2i from = maze->playerSpawn;
    Vec2i to = maze->shards.front();
    Dir step = nextStepTowards(*maze, from, to, blocked);
    CHECK(step != Dir::None);
    Vec2i next{from.x + dirDelta(step).x, from.y + dirDelta(step).y};
    CHECK(maze->traversable(next));
    std::vector<int> dist = bfsDistances(*maze, to);
    CHECK(distanceAt(dist, *maze, next) < distanceAt(dist, *maze, from));
}

TEST("level events are deterministic") {
    CHECK(eventForLevel(99, 1) == LevelEvent::None);
    LevelEvent a = eventForLevel(99, 7);
    LevelEvent b = eventForLevel(99, 7);
    CHECK(a == b);
}
