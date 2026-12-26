// SPDX-License-Identifier: GPL-3.0-only
#include "test_support.hpp"

#include "game/game.hpp"
#include "maze/pathfinding.hpp"

using namespace mr;

namespace {

void stepGame(Game& game, int steps, const Actions& actions = {}) {
    for (int i = 0; i < steps; ++i) {
        game.update(1.0 / 60.0, i == 0 ? actions : Actions{});
        (void)game.drainFeed();
    }
}

void driveToShard(Game& game, int maxSteps) {
    for (int i = 0; i < maxSteps && game.phase() == GamePhase::Playing; ++i) {
        if (game.levelStats().shards > 0) return;
        // Find nearest remaining shard by BFS.
        Vec2i playerCell = game.player().cell();
        std::vector<int> dist = bfsDistances(game.maze(), playerCell);
        Vec2i target{-1, -1};
        int best = 1000000;
        for (int y = 0; y < game.maze().height; ++y) {
            for (int x = 0; x < game.maze().width; ++x) {
                Vec2i c{x, y};
                if (!game.hasShard(c)) continue;
                int d = distanceAt(dist, game.maze(), c);
                if (d >= 0 && d < best) {
                    best = d;
                    target = c;
                }
            }
        }
        if (target.x < 0) return;
        Dir step = nextStepTowards(game.maze(), playerCell, target, {});
        if (step != Dir::None) game.setDesiredDir(step);
        game.update(1.0 / 60.0, {});
        (void)game.drainFeed();
        if (game.levelStats().shards > 0) return;
    }
}

} // namespace

TEST("run starts with intro then play") {
    Game game;
    game.startRun(42, Difficulty::Normal);
    CHECK(game.level() == 1);
    CHECK(game.lives() == 5);
    CHECK(game.phase() == GamePhase::Intro);
    stepGame(game, 120);
    CHECK(game.phase() == GamePhase::Playing);
    CHECK_FALSE(game.enemies().empty());
    for (const Enemy& e : game.enemies()) {
        CHECK(manhattan(e.cell(), game.player().cell()) >= 4);
    }
}

TEST("player moves smoothly and collects shards for score") {
    Game game;
    game.startRun(42, Difficulty::Relaxed);
    stepGame(game, 110); // through intro
    REQUIRE(game.phase() == GamePhase::Playing);
    Vec2i start = game.player().cell();
    Dir chosen = Dir::None;
    for (Dir d : std::array<Dir, 4>{Dir::Right, Dir::Down, Dir::Left, Dir::Up}) {
        Vec2i n{start.x + dirDelta(d).x, start.y + dirDelta(d).y};
        if (game.maze().inBounds(n) && game.maze().traversable(n)) {
            chosen = d;
            break;
        }
    }
    REQUIRE(chosen != Dir::None);
    game.setDesiredDir(chosen);
    stepGame(game, 30);
    bool moved = std::abs(game.player().mover.pos.x - static_cast<double>(start.x)) > 0.01 ||
                 std::abs(game.player().mover.pos.y - static_cast<double>(start.y)) > 0.01;
    CHECK(moved);

    long scoreBefore = game.score();
    driveToShard(game, 3000);
    CHECK(game.levelStats().shards >= 1);
    CHECK(game.score() > scoreBefore);
    CHECK(game.score() >= scoreBefore + 10);
}

TEST("dash decoy and wall abilities respect cooldowns") {
    Game game;
    game.startRun(7, Difficulty::Relaxed);
    stepGame(game, 110);
    REQUIRE(game.phase() == GamePhase::Playing);
    game.setDesiredDir(Dir::Right);
    stepGame(game, 40);

    Actions dash;
    dash.dash = true;
    stepGame(game, 1, dash);
    CHECK(game.player().dashTimer > 0.0);
    CHECK(game.player().dashCooldown > 0.0);

    Actions decoy;
    decoy.decoy = true;
    stepGame(game, 1, decoy);
    CHECK(game.decoyActive());

    Actions wall;
    wall.wall = true;
    stepGame(game, 1, wall);
    CHECK(game.player().wallCooldown > 0.0);
}

TEST("upgrades apply and advance the level") {
    Game game;
    game.startRun(99, Difficulty::Normal);
    game.applyUpgradeId("speed");
    CHECK_NEAR(game.upgrades().speedBonus, 0.5, 0.0001);
    game.applyUpgradeId("life");
    CHECK(game.lives() == 4);
    game.applyUpgradeId("score");
    CHECK(game.upgrades().scoreMult == 2);
}

TEST("daily-style seed replays identically") {
    Game a;
    Game b;
    a.startRun(20261227, Difficulty::Normal);
    b.startRun(20261227, Difficulty::Normal);
    CHECK(a.maze().shards == b.maze().shards);
    CHECK(a.enemies().size() == b.enemies().size());
    CHECK(a.enemies().front().kind == b.enemies().front().kind);
}

TEST("boss level spawns the boss") {
    Game game;
    game.startRun(5, Difficulty::Normal);
    game.loadLevel(5);
    CHECK(game.bossPresent());
    bool bossSeen = false;
    for (const Enemy& e : game.enemies()) bossSeen = bossSeen || e.kind == EnemyKind::Boss;
    CHECK(bossSeen);
}

TEST("heartbeat distance is finite while hunters live") {
    Game game;
    game.startRun(21, Difficulty::Normal);
    stepGame(game, 110);
    double d = game.nearestEnemyDistance();
    CHECK(d >= 1.0);
    CHECK(d < 99.0);
}
