// SPDX-License-Identifier: GPL-3.0-only
#include "enemy.hpp"

#include <algorithm>
#include <cmath>

#include "core/rng.hpp"

namespace mr {
namespace {

Vec2i nearestOpen(const Maze& maze, Vec2i want, const BlockedSet& blocked) {
    if (maze.traversable(want) && !isBlocked(blocked, want)) return want;
    for (int r = 1; r < 5; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                Vec2i p{want.x + dx, want.y + dy};
                if (maze.inBounds(p) && maze.traversable(p) && !isBlocked(blocked, p)) return p;
            }
        }
    }
    return want;
}

Dir chooseDir(const Maze& maze, Vec2i from, Vec2i target, const BlockedSet& blocked, Rng& rng,
              bool ignoreWalls) {
    Vec2i goal = nearestOpen(maze, target, blocked);
    Dir step = nextStepTowards(maze, from, goal, blocked, ignoreWalls);
    if (step != Dir::None) return step;
    if (from == goal) return pickOpenDir(maze, from, blocked, Dir::None);
    // Unreachable target: wander.
    std::vector<Dir> options;
    for (Dir d : std::array<Dir, 4>{Dir::Up, Dir::Down, Dir::Left, Dir::Right}) {
        Vec2i n{from.x + dirDelta(d).x, from.y + dirDelta(d).y};
        if (n.x < 0 && maze.isTunnelRow(from.y)) n.x = maze.width - 1;
        if (n.x >= maze.width && maze.isTunnelRow(from.y)) n.x = 0;
        if (maze.inBounds(n) && (ignoreWalls || maze.traversable(n)) && !isBlocked(blocked, n)) {
            options.push_back(d);
        }
    }
    if (options.empty()) return Dir::None;
    return rng.pick(options);
}

void handlePortal(Maze const& maze, Enemy& e, Vec2i c) {
    if (e.portalCooldown > 0.0) return;
    if (maze.inBounds(c) && maze.isTunnelRow(c.y) && c.x == -1) {
        e.mover.snapTo({maze.width - 1, c.y});
        e.portalCooldown = 0.4;
        return;
    }
    if (!maze.inBounds(c)) return;
    if (maze.isPortal(c) && e.state != EnemyState::Returning) {
        Vec2i dest = maze.portalLink(c);
        if (dest != c) {
            e.mover.snapTo(dest);
            e.portalCooldown = 0.6;
        }
    }
}

} // namespace

std::vector<EnemyKind> rosterForLevel(int level) {
    std::vector<EnemyKind> roster;
    roster.push_back(EnemyKind::Hunter);
    if (level >= 2) roster.push_back(EnemyKind::Ambusher);
    if (level >= 3) roster.push_back(EnemyKind::Crawler);
    if (level >= 4) roster.push_back(EnemyKind::Stalker);
    if (level >= 6) roster.push_back(EnemyKind::Warden);
    if (level >= 7) roster.push_back(EnemyKind::Mimic);
    if (level >= 8) {
        roster.push_back(EnemyKind::Twin);
        roster.push_back(EnemyKind::Twin);
    }
    if (level >= 9) roster.push_back(EnemyKind::Phantom);
    if (level % 5 == 0) {
        // Boss levels: the Boss plus a lean escort.
        std::vector<EnemyKind> bossRoster{EnemyKind::Boss, EnemyKind::Hunter};
        if (level >= 10) bossRoster.push_back(EnemyKind::Ambusher);
        if (level >= 15) bossRoster.push_back(EnemyKind::Phantom);
        return bossRoster;
    }
    if (roster.size() > 9) roster.resize(9);
    return roster;
}

std::string enemyDescription(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Hunter: return "Hunter (H) - relentless. Always takes the shortest path to you.";
        case EnemyKind::Ambusher: return "Ambusher (A) - predicts where you are heading and cuts you off.";
        case EnemyKind::Stalker: return "Stalker (S) - stalks unseen beyond your light. You only see it up close.";
        case EnemyKind::Warden: return "Warden (W) - guards the densest cluster of shards. Lure it away first.";
        case EnemyKind::Phantom: return "Phantom (P) - flashes a warning, then slips through a wall towards you.";
        case EnemyKind::Mimic: return "Mimic (M) - disguised as bonus treasure ($). Step close and it reveals itself.";
        case EnemyKind::Crawler: return "Crawler (C) - slow, but leaves slime that drags your speed down.";
        case EnemyKind::Twin: return "Twins (T) - a pair that hunts as one: one chases, one cuts across your path.";
        case EnemyKind::Boss: return "Boss (B) - every 5th level. Charges in straight lines; banish it 3 times while it is frightened or stunned.";
    }
    return "";
}

std::string enemyWarning(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Hunter: return "It knows the shortest way to you.";
        case EnemyKind::Ambusher: return "It is already waiting where you are going.";
        case EnemyKind::Stalker: return "Something just moved where the light ends.";
        case EnemyKind::Warden: return "The densest shards are guarded.";
        case EnemyKind::Phantom: return "The walls are about to stop working.";
        case EnemyKind::Mimic: return "That treasure was breathing.";
        case EnemyKind::Crawler: return "The floor is turning slick.";
        case EnemyKind::Twin: return "One chases. The other is already ahead of you.";
        case EnemyKind::Boss: return "The deep warden wakes. Watch its charge lines.";
    }
    return "";
}

std::string enemyTip(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Hunter: return "Loop around corners to shake it; dash around bends.";
        case EnemyKind::Ambusher: return "Change direction unexpectedly near junctions.";
        case EnemyKind::Stalker: return "Keep moving; when the heartbeat spikes, turn and face it.";
        case EnemyKind::Warden: return "Clear the edges of the cluster before entering its heart.";
        case EnemyKind::Phantom: return "Its flash gives you a second - break line of sight then.";
        case EnemyKind::Mimic: return "Approach treasure slowly; a flare exposes it safely.";
        case EnemyKind::Crawler: return "Do not run in straight lines through its slime (glyph ~).";
        case EnemyKind::Twin: return "Split them with a wall ability or a decoy.";
        case EnemyKind::Boss: return "Lure its charge into a wall to stun it, then strike - a flare works too.";
    }
    return "";
}

void updateEnemy(Enemy& enemy, const EnemyContext& ctx, double dt, Rng& rng, bool globalChase) {
    if (!enemy.active || ctx.maze == nullptr) return;
    const Maze& maze = *ctx.maze;
    enemy.portalCooldown = std::max(0.0, enemy.portalCooldown - dt);
    enemy.invulnTimer = std::max(0.0, enemy.invulnTimer - dt);

    // State timers.
    if (enemy.state == EnemyState::Frightened) {
        enemy.frightenedTimer -= dt;
        if (enemy.frightenedTimer <= 0.0) {
            enemy.state = globalChase ? EnemyState::Chase : EnemyState::Scatter;
        }
    }
    if (enemy.state != EnemyState::Frightened && enemy.state != EnemyState::Returning &&
        enemy.state != EnemyState::Stunned) {
        enemy.state = (enemy.kind == EnemyKind::Boss && enemy.state == EnemyState::Chase)
                          ? EnemyState::Chase
                          : (globalChase ? EnemyState::Chase : EnemyState::Scatter);
        if (enemy.kind == EnemyKind::Mimic && !enemy.revealed) enemy.state = EnemyState::Scatter;
    }

    // Kind-specific cycles.
    bool ignoreWalls = false;
    if (enemy.kind == EnemyKind::Phantom) {
        enemy.phaseTimer += dt;
        double cycle = std::fmod(enemy.phaseTimer, 8.0);
        bool wasGhost = enemy.ghosting;
        enemy.ghosting = cycle > 6.0 && cycle < 7.4;
        if (enemy.ghosting && maze.isWall(enemy.cell())) enemy.ghosting = true; // finish crossing
        if (!wasGhost && enemy.ghosting) enemy.revealed = true;
        ignoreWalls = enemy.ghosting;
    }
    if (enemy.kind == EnemyKind::Boss && enemy.state != EnemyState::Frightened &&
        enemy.state != EnemyState::Returning && enemy.state != EnemyState::Stunned) {
        enemy.phaseTimer += dt;
        double cycle = std::fmod(enemy.phaseTimer, 9.0);
        if (cycle < 0.9) {
            enemy.bossCharging = false; // telegraph: aim chosen at centre decisions
        } else if (cycle < 3.4) {
            enemy.bossCharging = true;
        } else {
            enemy.bossCharging = false;
        }
        if (cycle >= 0.9 && cycle < 1.0 && enemy.mover.dir == Dir::None) {
            enemy.bossChargeDir = enemy.mover.desired;
        }
    }
    if (enemy.kind == EnemyKind::Boss && enemy.state == EnemyState::Stunned) {
        enemy.frightenedTimer -= dt; // reused as stun timer
        if (enemy.frightenedTimer <= 0.0) {
            enemy.state = EnemyState::Chase;
            enemy.phaseTimer = 0.0;
        }
        return; // stunned: no movement
    }

    if (ctx.frozen && enemy.kind != EnemyKind::Boss) return;
    if (ctx.frozen && enemy.kind == EnemyKind::Boss && enemy.state != EnemyState::Frightened) return;

    // Speed selection.
    double speed = enemy.baseSpeed * ctx.difficultySpeedMult;
    if (enemy.state == EnemyState::Frightened) speed *= 0.55;
    if (enemy.state == EnemyState::Returning) speed = std::max(speed, 9.0);
    if (enemy.kind == EnemyKind::Phantom && enemy.ghosting) speed *= 1.15;
    if (enemy.kind == EnemyKind::Mimic && !enemy.revealed) speed *= 0.35;
    if (enemy.kind == EnemyKind::Boss && enemy.bossCharging) speed *= 1.9;
    if (enemy.kind == EnemyKind::Crawler) speed *= 0.82;

    auto canEnterRaw = [&](Vec2i raw) {
        if (!maze.inBounds(raw)) {
            // Wrap tunnel exit.
            Vec2i wrapped = raw;
            if (wrapped.x < 0) wrapped.x = maze.width - 1;
            if (wrapped.x >= maze.width) wrapped.x = 0;
            return maze.isTunnelRow(raw.y) && maze.traversable(wrapped) &&
                   !isBlocked(ctx.blocked, wrapped);
        }
        if (ignoreWalls) return true;
        return maze.traversable(raw) && !isBlocked(ctx.blocked, raw);
    };

    auto decide = [&](Vec2i c) {
        // Wrap teleport for raw out-of-bounds centres.
        if (c.x < 0) {
            enemy.mover.snapTo({maze.width - 1, c.y});
            c = enemy.mover.cell();
        } else if (c.x >= maze.width) {
            enemy.mover.snapTo({0, c.y});
            c = enemy.mover.cell();
        }
        handlePortal(maze, enemy, c);
        c = enemy.mover.cell();
        if (!maze.inBounds(c)) {
            enemy.mover.dir = Dir::None;
            return;
        }

        Dir chosen = Dir::None;
        if (enemy.state == EnemyState::Returning) {
            chosen = chooseDir(maze, c, enemy.denCell, ctx.blocked, rng, false);
            if (c == enemy.denCell || manhattan(c, enemy.denCell) == 0) {
                enemy.state = EnemyState::Scatter;
                enemy.frightenedTimer = 0.0;
                enemy.revealed = enemy.kind != EnemyKind::Mimic;
                if (enemy.kind == EnemyKind::Phantom) enemy.ghosting = false;
            }
        } else if (enemy.state == EnemyState::Frightened) {
            Dir cur = enemy.mover.dir;
            Vec2i ahead{c.x + dirDelta(cur).x, c.y + dirDelta(cur).y};
            bool aheadOpen = maze.inBounds(ahead) && maze.traversable(ahead) &&
                             !isBlocked(ctx.blocked, ahead) && cur != Dir::None;
            if (aheadOpen && rng.chance(0.8)) {
                chosen = cur;
            } else {
                chosen = pickOpenDir(maze, c, ctx.blocked,
                                     cur == Dir::None ? Dir::None : oppositeDir(cur));
                if (chosen == Dir::None) chosen = pickOpenDir(maze, c, ctx.blocked, Dir::None);
            }
        } else if (enemy.kind == EnemyKind::Boss && enemy.bossCharging) {
            // Charge straight; hitting a wall stuns the boss (weak point).
            Dir cur = enemy.mover.dir != Dir::None ? enemy.mover.dir : enemy.bossChargeDir;
            Vec2i ahead{c.x + dirDelta(cur).x, c.y + dirDelta(cur).y};
            if (!maze.inBounds(ahead) || !maze.traversable(ahead) || isBlocked(ctx.blocked, ahead)) {
                enemy.state = EnemyState::Stunned;
                enemy.frightenedTimer = 3.0;
                enemy.bossCharging = false;
                enemy.mover.dir = Dir::None;
                return;
            }
            chosen = cur;
            enemy.bossChargeDir = cur;
        } else if (enemy.kind == EnemyKind::Mimic && !enemy.revealed) {
            // Sit near its anchor, drifting slowly when the player is far.
            double distPlayer = std::sqrt(std::pow(static_cast<double>(c.x - ctx.playerCell.x), 2) +
                                          std::pow(static_cast<double>(c.y - ctx.playerCell.y), 2));
            if (distPlayer < 4.5) {
                enemy.revealed = true;
                enemy.state = EnemyState::Chase;
                enemy.phaseTimer = 0.0;
                chosen = chooseDir(maze, c, ctx.playerCell, ctx.blocked, rng, false);
            } else if (manhattan(c, enemy.anchor) <= 1) {
                chosen = pickOpenDir(maze, c, ctx.blocked, Dir::None);
            } else {
                chosen = chooseDir(maze, c, enemy.anchor, ctx.blocked, rng, false);
            }
        } else {
            // Chase / scatter target selection per kind.
            bool chasing = enemy.state == EnemyState::Chase;
            Vec2i target = enemy.scatterTarget;
            if (chasing) {
                Vec2i goal = ctx.playerCell;
                if (ctx.decoyActive && enemy.kind != EnemyKind::Phantom &&
                    enemy.kind != EnemyKind::Boss) {
                    goal = ctx.decoyCell;
                }
                switch (enemy.kind) {
                    case EnemyKind::Ambusher: {
                        Vec2i ahead = ctx.playerCell + dirDelta(ctx.playerDir) * 3;
                        goal = nearestOpen(maze, ahead, ctx.blocked);
                        break;
                    }
                    case EnemyKind::Warden: {
                        int dAnchor = manhattan(ctx.playerCell, enemy.anchor);
                        int dSelf = manhattan(c, enemy.anchor);
                        goal = (dAnchor <= 5 || dSelf <= 2) ? ctx.playerCell : enemy.anchor;
                        break;
                    }
                    case EnemyKind::Twin: {
                        if (!enemy.twinLead) {
                            Vec2i ahead = ctx.playerCell + dirDelta(ctx.playerDir) * 2;
                            goal = nearestOpen(maze, ahead, ctx.blocked);
                        }
                        break;
                    }
                    case EnemyKind::Mimic:
                        goal = ctx.playerCell;
                        break;
                    case EnemyKind::Boss:
                        goal = ctx.playerCell;
                        break;
                    default:
                        break;
                }
                target = goal;
            } else if (enemy.kind == EnemyKind::Warden) {
                target = enemy.anchor;
            } else if (enemy.kind == EnemyKind::Mimic && !enemy.revealed) {
                target = enemy.anchor;
            }
            chosen = chooseDir(maze, c, target, ctx.blocked, rng, ignoreWalls);
        }

        if (chosen != Dir::None) {
            enemy.mover.desired = chosen;
            enemy.mover.dir = chosen;
            if (enemy.kind == EnemyKind::Boss && enemy.bossCharging) enemy.bossChargeDir = chosen;
        } else {
            enemy.mover.dir = Dir::None;
        }
    };

    enemy.mover.step(speed * dt, canEnterRaw, decide);

    // Crawler slime handled by the game via cell tracking; mimic reveal
    // timer expires back into disguise away from the player.
    if (enemy.kind == EnemyKind::Mimic && enemy.revealed) {
        enemy.phaseTimer += dt;
        if (enemy.phaseTimer > 7.0 && manhattan(enemy.cell(), ctx.playerCell) > 6) {
            enemy.revealed = false;
            enemy.state = EnemyState::Scatter;
            enemy.phaseTimer = 0.0;
        }
    }
}

} // namespace mr
