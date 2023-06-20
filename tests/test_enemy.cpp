// SPDX-License-Identifier: GPL-3.0-only
#include "test_support.hpp"

#include "ai/enemy.hpp"
#include "core/rng.hpp"

using namespace mr;

namespace {

Maze openMaze(int w, int h) {
    Maze m;
    m.width = w;
    m.height = h;
    m.level = 1;
    m.tiles.assign(static_cast<std::size_t>(w * h), Tile::Floor);
    for (int x = 0; x < w; ++x) {
        m.mutAt({x, 0}) = Tile::Wall;
        m.mutAt({x, h - 1}) = Tile::Wall;
    }
    for (int y = 0; y < h; ++y) {
        m.mutAt({0, y}) = Tile::Wall;
        m.mutAt({w - 1, y}) = Tile::Wall;
    }
    m.playerSpawn = {1, 1};
    return m;
}

Enemy makeEnemy(EnemyKind kind, Vec2i pos) {
    Enemy e;
    e.kind = kind;
    e.mover.snapTo(pos);
    e.mover.dir = Dir::Right;
    e.mover.desired = Dir::Right;
    e.baseSpeed = 5.0;
    e.denCell = pos;
    e.anchor = pos;
    e.scatterTarget = {1, 1};
    return e;
}

EnemyContext contextFor(const Maze& maze, Vec2i playerCell) {
    EnemyContext ctx;
    ctx.maze = &maze;
    ctx.playerCell = playerCell;
    ctx.playerDir = Dir::Right;
    return ctx;
}

} // namespace

TEST("roster introduces enemies gradually") {
    auto l1 = rosterForLevel(1);
    REQUIRE(l1.size() == 1);
    CHECK(l1[0] == EnemyKind::Hunter);
    auto l5 = rosterForLevel(5);
    bool hasBoss = false;
    for (auto k : l5) hasBoss = hasBoss || k == EnemyKind::Boss;
    CHECK(hasBoss);
    auto l8 = rosterForLevel(8);
    int twins = 0;
    for (auto k : l8) twins += (k == EnemyKind::Twin) ? 1 : 0;
    CHECK(twins == 2);
    bool hasPhantom = false;
    for (auto k : rosterForLevel(9)) hasPhantom = hasPhantom || k == EnemyKind::Phantom;
    CHECK(hasPhantom);
}

TEST("enemy glyphs and info") {
    CHECK(enemyGlyph(EnemyKind::Hunter) == 'H');
    CHECK(enemyGlyph(EnemyKind::Boss) == 'B');
    CHECK(enemyGlyph(EnemyKind::Twin) == 'T');
    CHECK(std::string(enemyDescription(EnemyKind::Phantom)).size() > 10);
    CHECK(std::string(enemyTip(EnemyKind::Boss)).size() > 10);
}

TEST("hunter chases by shortest path") {
    Maze maze = openMaze(9, 9);
    Rng rng(11);
    Enemy e = makeEnemy(EnemyKind::Hunter, {1, 1});
    auto ctx = contextFor(maze, {7, 7});
    int startDist = manhattan(e.cell(), {7, 7});
    for (int i = 0; i < 240 && e.cell() != Vec2i{7, 7}; ++i) {
        updateEnemy(e, ctx, 1.0 / 60.0, rng, true);
    }
    CHECK(manhattan(e.cell(), {7, 7}) < startDist);
}

TEST("ambusher cuts towards the predicted tile") {
    Maze maze = openMaze(11, 9);
    Rng rng(5);
    Enemy e = makeEnemy(EnemyKind::Ambusher, {5, 1});
    auto ctx = contextFor(maze, {5, 7});
    ctx.playerDir = Dir::Right; // predicted tile is to the right of the player
    for (int i = 0; i < 30; ++i) updateEnemy(e, ctx, 1.0 / 60.0, rng, true);
    CHECK(e.mover.pos.y > 1.0); // heading down towards the player row
}

TEST("frightened enemies flee rather than hunt") {
    Maze maze = openMaze(11, 9);
    Rng rng(3);
    Enemy e = makeEnemy(EnemyKind::Hunter, {5, 4});
    e.state = EnemyState::Frightened;
    e.frightenedTimer = 6.0;
    auto ctx = contextFor(maze, {9, 4});
    for (int i = 0; i < 120; ++i) {
        e.frightenedTimer = 6.0; // keep frightened for the test window
        updateEnemy(e, ctx, 1.0 / 60.0, rng, true);
    }
    // It wanders (seeded); the key property is it never settles on the player tile.
    CHECK(e.cell().x < 9);
}

TEST("mimic reveals when the player gets close") {
    Maze maze = openMaze(11, 9);
    Rng rng(9);
    Enemy e = makeEnemy(EnemyKind::Mimic, {5, 4});
    e.anchor = {5, 4};
    // Player is far away: mimic should stay disguised.
    auto far = contextFor(maze, {1, 1});
    e.mover.snapTo({5, 4});
    e.mover.dir = Dir::None;
    for (int i = 0; i < 10 && !e.revealed; ++i) updateEnemy(e, far, 1.0 / 60.0, rng, false);
    CHECK_FALSE(e.revealed);

    // Player steps close: mimic reveals.
    auto nearCtx = contextFor(maze, {6, 4});
    e.mover.snapTo({5, 4});
    e.mover.dir = Dir::None;
    e.revealed = false;
    e.state = EnemyState::Scatter;
    for (int i = 0; i < 10 && !e.revealed; ++i) updateEnemy(e, nearCtx, 1.0 / 60.0, rng, false);
    CHECK(e.revealed);
}

TEST("phantom ghosts through walls after its warning") {
    Maze maze = openMaze(9, 5);
    maze.mutAt({4, 1}) = Tile::Wall;
    maze.mutAt({4, 2}) = Tile::Wall;
    maze.mutAt({4, 3}) = Tile::Wall; // solid divider
    Rng rng(13);
    Enemy e = makeEnemy(EnemyKind::Phantom, {2, 2});
    e.phaseTimer = 5.95; // enters ghost window almost immediately
    auto ctx = contextFor(maze, {7, 2});
    bool enteredWall = false;
    for (int i = 0; i < 600; ++i) {
        updateEnemy(e, ctx, 1.0 / 60.0, rng, true);
        if (maze.isWall(e.cell())) enteredWall = true;
        if (e.cell().x >= 5) break;
    }
    CHECK(enteredWall);
    CHECK(e.cell().x >= 5);
}

TEST("boss is stunned when its charge hits a wall") {
    Maze maze = openMaze(9, 5);
    Rng rng(17);
    Enemy e = makeEnemy(EnemyKind::Boss, {6, 2});
    e.mover.dir = Dir::Right;
    e.bossCharging = true;
    e.phaseTimer = 2.0; // inside the charge window of the 9s cycle
    e.bossChargeDir = Dir::Right;
    e.state = EnemyState::Chase;
    auto ctx = contextFor(maze, {1, 2});
    for (int i = 0; i < 300 && e.state != EnemyState::Stunned; ++i) {
        updateEnemy(e, ctx, 1.0 / 60.0, rng, true);
    }
    CHECK(e.state == EnemyState::Stunned);
    CHECK(e.isVulnerable());
}
