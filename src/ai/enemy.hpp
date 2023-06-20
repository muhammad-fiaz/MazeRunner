// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/types.hpp"
#include "game/movement.hpp"
#include "maze/maze.hpp"
#include "maze/pathfinding.hpp"

namespace mr {

enum class EnemyKind : std::uint8_t {
    Hunter,
    Ambusher,
    Stalker,
    Warden,
    Phantom,
    Mimic,
    Crawler,
    Twin,
    Boss
};

enum class EnemyState : std::uint8_t { Scatter, Chase, Frightened, Returning, Frozen, Stunned };

inline char enemyGlyph(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Hunter: return 'H';
        case EnemyKind::Ambusher: return 'A';
        case EnemyKind::Stalker: return 'S';
        case EnemyKind::Warden: return 'W';
        case EnemyKind::Phantom: return 'P';
        case EnemyKind::Mimic: return 'M';
        case EnemyKind::Crawler: return 'C';
        case EnemyKind::Twin: return 'T';
        case EnemyKind::Boss: return 'B';
    }
    return '?';
}

inline const char* enemyName(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Hunter: return "Hunter";
        case EnemyKind::Ambusher: return "Ambusher";
        case EnemyKind::Stalker: return "Stalker";
        case EnemyKind::Warden: return "Warden";
        case EnemyKind::Phantom: return "Phantom";
        case EnemyKind::Mimic: return "Mimic";
        case EnemyKind::Crawler: return "Crawler";
        case EnemyKind::Twin: return "Twin";
        case EnemyKind::Boss: return "The Warden-Boss";
    }
    return "Unknown";
}

struct EnemyContext {
    Vec2i playerCell{1, 1};
    Dir playerDir = Dir::Right;
    bool decoyActive = false;
    Vec2i decoyCell{1, 1};
    bool frozen = false;
    double difficultySpeedMult = 1.0;
    BlockedSet blocked; // temporary walls + lockdown doors
    const Maze* maze = nullptr;
};

struct Enemy {
    EnemyKind kind = EnemyKind::Hunter;
    int id = 0;
    Mover mover;
    EnemyState state = EnemyState::Scatter;
    double baseSpeed = 5.0; // cells per second
    Vec2i scatterTarget{1, 1};
    Vec2i denCell{1, 1};
    Vec2i anchor{1, 1}; // warden post / mimic disguise spot
    double frightenedTimer = 0.0;
    double phaseTimer = 0.0;  // phantom cycle / boss pattern / mimic reveal
    double slimeTimer = 0.0;  // crawler
    bool active = true;
    bool ghosting = false;
    bool revealed = false;    // mimic has shown its true form
    bool twinLead = true;
    int bossHits = 0;         // banishes needed: 3
    bool bossCharging = false;
    Dir bossChargeDir = Dir::Right;
    double invulnTimer = 0.0; // boss brief protection after a banish
    double portalCooldown = 0.0;

    [[nodiscard]] Vec2i cell() const { return mover.cell(); }
    [[nodiscard]] bool isFrightened() const { return state == EnemyState::Frightened; }
    [[nodiscard]] bool isVulnerable() const {
        return active && (state == EnemyState::Frightened || state == EnemyState::Stunned);
    }
};

// Enemies introduced on a level (boss every 5th level replaces the tail).
std::vector<EnemyKind> rosterForLevel(int level);

std::string enemyDescription(EnemyKind kind);
std::string enemyWarning(EnemyKind kind);
std::string enemyTip(EnemyKind kind);

// Advance one enemy by dt seconds. `decideAtCentre` is supplied by the
// caller as a lambda capturing gameplay state as needed; this function
// owns movement, state timers and per-kind target selection.
void updateEnemy(Enemy& enemy, const EnemyContext& ctx, double dt, class Rng& rng,
                 bool globalChase);

} // namespace mr
