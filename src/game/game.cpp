// SPDX-License-Identifier: GPL-3.0-only
#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <random>

#include "maze/pathfinding.hpp"

namespace mr {
namespace {

Maze fallbackMaze(int level) {
    Maze m;
    mazeSizeForLevel(level, m.width, m.height);
    m.level = level;
    m.tiles.assign(static_cast<std::size_t>(m.width * m.height), Tile::Floor);
    for (int x = 0; x < m.width; ++x) {
        m.mutAt({x, 0}) = Tile::Wall;
        m.mutAt({x, m.height - 1}) = Tile::Wall;
    }
    for (int y = 0; y < m.height; ++y) {
        m.mutAt({0, y}) = Tile::Wall;
        m.mutAt({m.width - 1, y}) = Tile::Wall;
        if (y % 3 == 0) {
            for (int x = 2; x < m.width - 2; ++x) m.mutAt({x, y}) = Tile::Wall;
            m.mutAt({m.width / 2, y}) = Tile::Floor;
        }
    }
    m.playerSpawn = {1, 1};
    m.enemySpawns = {{m.width - 2, m.height - 2}, {m.width - 2, 1}, {1, m.height - 2}};
    m.wardenPost = {m.width / 2, m.height / 2};
    for (int y = 1; y < m.height - 1; ++y) {
        for (int x = 1; x < m.width - 1; ++x) {
            if ((x + y) % 3 == 0 && m.traversable({x, y})) m.shards.push_back({x, y});
        }
    }
    m.flares = {{m.width - 2, 1}, {1, m.height - 2}};
    m.items.push_back({{m.width - 3, m.height - 3}, ItemKind::Shield});
    return m;
}

double baseSpeedFor(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Hunter: return 5.2;
        case EnemyKind::Ambusher: return 5.0;
        case EnemyKind::Stalker: return 5.4;
        case EnemyKind::Warden: return 4.8;
        case EnemyKind::Phantom: return 4.9;
        case EnemyKind::Mimic: return 5.3;
        case EnemyKind::Crawler: return 5.0;
        case EnemyKind::Twin: return 5.1;
        case EnemyKind::Boss: return 4.6;
    }
    return 5.0;
}

std::vector<UpgradeOffer> upgradePool() {
    return {
        {"speed", "Swift Boots", "Move 8% faster, permanently."},
        {"dashcd", "Quick Dash", "Dash recharges 20% faster."},
        {"decoy", "Longer Decoy", "Your decoy lasts 1.5s longer."},
        {"walldur", "Thicker Wall", "Temporary walls last 1s longer."},
        {"fright", "Bright Flare", "Flares frighten enemies 1s longer."},
        {"magnet", "Wide Magnet", "Magnet pulls shards from further away."},
        {"gold", "Greedy Charm", "Treasure and bonus score worth 50% more."},
        {"shield", "Guard Charm", "Start every level with +1 shield."},
        {"light", "Brighter Lantern", "See further during blackouts."},
        {"score", "Score Sigil", "+1 score multiplier for everything."},
        {"life", "Extra Life", "Gain a life, right now."},
    };
}

} // namespace

const std::array<std::string, 12>& Game::storyNotes() {
    static const std::array<std::string, 12> notes{
        "Keeper's note, day 1: The maze grows a new skin each night. I chart it, it forgets me.",
        "Day 9: The shards hum when the hunters are near. Collect them all, or be collected.",
        "Day 14: A flare is not a weapon. It is a promise that nothing here owns you.",
        "Day 21: The Stalker does not hate you. It simply has never been seen seeing.",
        "Day 30: I buried one treasure for every year I wanted to stay. The Mimic found them first.",
        "Day 44: When the lights die, walk by heartbeat. When hearts agree, run.",
        "Day 52: The Warden guards the brightest cluster because brightness is what it misses.",
        "Day 61: Twins share one shadow. Break the shadow, break the pair.",
        "Day 70: Phantoms flash before they pass through stone. Count the flash. Move.",
        "Day 83: Slime, dust, thunder - every hunter leaves a signature. Learn to read them.",
        "Day 97: The deep boss charges in straight lines because it only knows one way home.",
        "Day ??? : If you found all of this, you are not lost. You are the way out. Keep going.",
    };
    return notes;
}

std::string Game::itemName(ItemKind kind) {
    switch (kind) {
        case ItemKind::Shield: return "Shield";
        case ItemKind::Speed: return "Speed burst";
        case ItemKind::Freeze: return "Freeze";
        case ItemKind::Magnet: return "Shard magnet";
        case ItemKind::MapReveal: return "Map reveal";
        case ItemKind::ExtraLife: return "Extra life";
    }
    return "Item";
}

void Game::startRun(std::uint64_t seed, Difficulty difficulty) {
    runSeed_ = seed;
    difficulty_ = difficulty;
    score_ = 0;
    lives_ = (difficulty == Difficulty::Hardcore) ? 3 : 5;
    level_ = 1;
    upgrades_ = Upgrades{};
    runStats_ = RunStats{};
    rng_ = Rng(hashCombine(seed, 0x5eedULL));
    started_ = true;
    loadLevel(1);
}

void Game::restoreRun(std::uint64_t seed, int level, long score, int lives, const Upgrades& up,
                      const RunStats& stats, Difficulty difficulty) {
    runSeed_ = seed;
    difficulty_ = difficulty;
    score_ = score;
    lives_ = std::max(1, lives);
    level_ = std::max(1, level);
    upgrades_ = up;
    runStats_ = stats;
    rng_ = Rng(hashCombine(seed, 0x5eedULL));
    started_ = true;
    loadLevel(level_);
}

void Game::loadLevel(int level) {
    level_ = level;
    auto generated = generateMaze(runSeed_, level);
    maze_ = generated ? std::move(*generated) : fallbackMaze(level);
    event_ = eventForLevel(runSeed_, level);
    shards_.clear();
    for (Vec2i s : maze_.shards) shards_.insert(s);
    flares_.clear();
    for (Vec2i f : maze_.flares) flares_.insert(f);
    items_.clear();
    for (const auto& it : maze_.items) items_[it.pos] = it.kind;
    notesLeft_.clear();
    for (Vec2i n : maze_.notes) notesLeft_.insert(n);
    levelStats_ = LevelStats{};
    comboChain_ = 0;
    bestComboLevel_ = 0;
    freezeTimer_ = 0.0;
    slime_.clear();
    barriers_.clear();
    lockdownWalls_.clear();
    lockdownTimer_ = 0.0;
    lockdownCycle_ = 8.0;
    shiftTimer_ = 6.0;
    treasureTimer_ = 0.0;
    treasureSpawnTimer_ = 12.0;
    trapCooldown_ = 0.0;
    decoyTimer_ = 0.0;
    modeTimer_ = 0.0;
    globalChase_ = false;
    pendingNote_.reset();
    resetActorsForLevel();
    phase_ = GamePhase::Intro;
    introTimer_ = 1.6;
    addFeed("LEVEL " + std::to_string(level) + " - " + levelEventName(event_));
    Vec2i spawnPos = maze_.playerSpawn;
    (void)spawnPos;
    for (const Enemy& e : enemies_) {
        if (e.kind == EnemyKind::Boss) addFeed("The Warden-Boss wakes...");
    }
}

void Game::resetActorsForLevel() {
    player_ = PlayerState{};
    player_.mover.snapTo(maze_.playerSpawn);
    player_.mover.dir = Dir::Right;
    player_.mover.desired = Dir::Right;
    player_.shieldCharges = upgrades_.startShield;
    player_.lastSafeCell = maze_.playerSpawn;

    enemies_.clear();
    std::vector<EnemyKind> roster = rosterForLevel(level_);
    double levelSpeedBonus = std::min(0.7, static_cast<double>(level_ - 1) * 0.04);
    int twinIndex = 0;
    for (std::size_t i = 0; i < roster.size(); ++i) {
        Enemy e;
        e.kind = roster[i];
        e.id = static_cast<int>(i);
        Vec2i spawn = maze_.enemySpawns.empty()
                          ? Vec2i{maze_.width - 2, maze_.height - 2}
                          : maze_.enemySpawns[i % maze_.enemySpawns.size()];
        if (e.kind == EnemyKind::Boss && !maze_.enemySpawns.empty()) spawn = maze_.enemySpawns[0];
        // Never spawn next to the player.
        if (manhattan(spawn, maze_.playerSpawn) < 6) {
            for (Vec2i cand : maze_.enemySpawns) {
                if (manhattan(cand, maze_.playerSpawn) >= 6) {
                    spawn = cand;
                    break;
                }
            }
        }
        e.mover.snapTo(spawn);
        e.mover.dir = Dir::Left;
        e.mover.desired = Dir::Left;
        e.baseSpeed = baseSpeedFor(e.kind) + levelSpeedBonus;
        e.denCell = spawn;
        e.anchor = spawn;
        if (e.kind == EnemyKind::Warden) e.anchor = maze_.wardenPost;
        const Vec2i corners[4] = {{1, 1},
                                  {maze_.width - 2, 1},
                                  {1, maze_.height - 2},
                                  {maze_.width - 2, maze_.height - 2}};
        e.scatterTarget = maze_.traversable(corners[i % 4]) ? corners[i % 4] : spawn;
        if (e.kind == EnemyKind::Twin) {
            e.twinLead = (twinIndex++ % 2 == 0);
        }
        e.state = EnemyState::Scatter;
        enemies_.push_back(e);
    }
    bossDefeated_ = false;
    for (const Enemy& e : enemies_) {
        if (e.kind == EnemyKind::Boss) bossDefeated_ = false;
    }
}

void Game::placePlayerAtSpawn() {
    player_.mover.snapTo(maze_.playerSpawn);
    player_.mover.dir = Dir::Right;
    player_.mover.desired = Dir::Right;
    player_.invulnTimer = 2.0;
    player_.dashTimer = 0.0;
    player_.slowTimer = 0.0;
    player_.portalCooldown = 0.0;
    player_.lastSafeCell = maze_.playerSpawn;
    for (Enemy& e : enemies_) {
        e.mover.snapTo(e.denCell);
        e.mover.dir = Dir::Left;
        e.mover.desired = Dir::Left;
        if (e.state != EnemyState::Returning) e.state = EnemyState::Scatter;
        if (e.kind == EnemyKind::Mimic) e.revealed = false;
        e.frightenedTimer = 0.0;
        e.ghosting = false;
        e.bossCharging = false;
    }
    modeTimer_ = 0.0;
    comboChain_ = 0;
}

double Game::difficultySpeedMult() const {
    switch (difficulty_) {
        case Difficulty::Relaxed: return 0.75;
        case Difficulty::Normal: return 0.9;
        case Difficulty::Hardcore: return 1.1;
    }
    return 0.9;
}

double Game::frightDuration() const {
    double base = difficulty_ == Difficulty::Relaxed ? 10.0
                  : difficulty_ == Difficulty::Hardcore ? 6.0 : 8.0;
    return base + upgrades_.frightDurationBonus;
}

int Game::lightRadius() const {
    if (event_ != LevelEvent::Blackout) return 999;
    return 5 + upgrades_.lightBonus;
}

BlockedSet Game::buildBlocked() const {
    BlockedSet blocked = lockdownWalls_;
    for (const auto& [cell, _timer] : barriers_) blocked.push_back(cell);
    return blocked;
}

EnemyContext Game::enemyContext() const {
    EnemyContext ctx;
    ctx.playerCell = player_.cell();
    ctx.playerDir = player_.mover.desired != Dir::None ? player_.mover.desired : player_.mover.dir;
    ctx.decoyActive = decoyTimer_ > 0.0;
    ctx.decoyCell = decoyPos_;
    ctx.frozen = freezeTimer_ > 0.0;
    ctx.difficultySpeedMult = difficultySpeedMult();
    ctx.blocked = buildBlocked();
    ctx.maze = &maze_;
    return ctx;
}

bool Game::playerCanEnter(Vec2i raw) const {
    if (!maze_.inBounds(raw)) {
        Vec2i wrapped = raw;
        if (wrapped.x < 0) wrapped.x = maze_.width - 1;
        if (wrapped.x >= maze_.width) wrapped.x = 0;
        return maze_.isTunnelRow(raw.y) && maze_.traversable(wrapped) &&
               !isBlocked(lockdownWalls_, wrapped);
    }
    return maze_.traversable(raw) && !isBlocked(lockdownWalls_, raw);
}

void Game::onPlayerCentre(Vec2i c) {
    // Wrap tunnels.
    if (c.x < 0) {
        player_.mover.snapTo({maze_.width - 1, c.y});
        c = player_.mover.cell();
    } else if (c.x >= maze_.width) {
        player_.mover.snapTo({0, c.y});
        c = player_.mover.cell();
    }
    if (!maze_.inBounds(c)) return;
    if (c.x == 0 && maze_.at(c) == Tile::Tunnel) {
        // entering from the wrap keeps the same row
    }
    // Portals.
    if (player_.portalCooldown <= 0.0 && maze_.isPortal(c)) {
        Vec2i dest = maze_.portalLink(c);
        if (dest != c) {
            player_.mover.snapTo(dest);
            player_.portalCooldown = 0.6;
            c = dest;
        }
    }
    player_.lastSafeCell = c;
    collectAt(c);

    // Buffered turn logic.
    Dir desired = player_.mover.desired;
    Dir current = player_.mover.dir;
    auto canGo = [&](Dir d) {
        if (d == Dir::None) return false;
        Vec2i target{c.x + dirDelta(d).x, c.y + dirDelta(d).y};
        return playerCanEnter(target);
    };
    if (desired != Dir::None && canGo(desired)) {
        player_.mover.dir = desired;
    } else if (current != Dir::None && canGo(current)) {
        player_.mover.dir = current;
    } else {
        // Stop at centre when the way ahead is blocked; wait for a new direction.
        player_.mover.dir = Dir::None;
    }
}

void Game::collectAt(Vec2i c) {
    if (!maze_.inBounds(c)) return;
    if (auto it = shards_.find(c); it != shards_.end()) {
        shards_.erase(it);
        long value = 10L * upgrades_.scoreMult * (event_ == LevelEvent::GoldRush ? 2 : 1);
        score_ += value;
        levelStats_.scoreFromShards += value;
        levelStats_.shards += 1;
        runStats_.shards += 1;
        if (shards_.empty() && phase_ == GamePhase::Playing) {
            finishLevel();
            return;
        }
    }
    if (flares_.contains(c)) {
        flares_.erase(c);
        triggerFlare();
    }
    if (auto it = items_.find(c); it != items_.end()) {
        ItemKind kind = it->second;
        items_.erase(it);
        levelStats_.items += 1;
        runStats_.items += 1;
        long value = 50L * upgrades_.scoreMult;
        score_ += value;
        levelStats_.scoreFromBonuses += value;
        switch (kind) {
            case ItemKind::Shield:
                player_.shieldCharges = std::min(2, player_.shieldCharges + 1);
                break;
            case ItemKind::Speed: player_.speedTimer = 8.0; break;
            case ItemKind::Freeze: freezeTimer_ = 4.0; break;
            case ItemKind::Magnet: player_.magnetTimer = 10.0; break;
            case ItemKind::MapReveal: player_.mapTimer = 15.0; break;
            case ItemKind::ExtraLife: lives_ += 1; break;
        }
        addFeed("Pickup: " + itemName(kind) + " (+" + std::to_string(value) + ")");
    }
    if (notesLeft_.contains(c)) {
        notesLeft_.erase(c);
        const auto& notes = storyNotes();
        std::size_t idx = static_cast<std::size_t>(
                              (static_cast<long>(c.x * 31 + c.y * 17 + level_ * 7) % 12 + 12) % 12);
        pendingNote_ = notes[idx];
        score_ += 25L * upgrades_.scoreMult;
        runStats_.shards += 0; // notes tracked through items count only
        addFeed("Story note found (+25)");
    }
    if (maze_.at(c) == Tile::Trap && trapCooldown_ <= 0.0 && player_.slowTimer <= 0.0) {
        player_.slowTimer = 1.2;
        trapCooldown_ = 2.0;
        addFeed("Trap! You are slowed.");
    }
    if (treasureTimer_ > 0.0 && c == treasurePos_) {
        long value = static_cast<long>(500.0 * upgrades_.goldMult *
                                       (event_ == LevelEvent::GoldRush ? 3.0 : 1.0)) *
                     upgrades_.scoreMult;
        score_ += value;
        levelStats_.scoreFromBonuses += value;
        levelStats_.treasures += 1;
        runStats_.treasures += 1;
        treasureTimer_ = 0.0;
        addFeed("Treasure! +" + std::to_string(value));
    }
}

void Game::triggerFlare() {
    comboChain_ = 0;
    double duration = frightDuration();
    for (Enemy& e : enemies_) {
        if (!e.active || e.state == EnemyState::Returning) continue;
        if (e.state == EnemyState::Stunned) continue;
        e.state = EnemyState::Frightened;
        e.frightenedTimer = duration;
        if (e.kind == EnemyKind::Mimic) e.revealed = true;
        if (e.kind == EnemyKind::Boss) e.bossCharging = false;
    }
    addFeed("FLARE! Banish frightened hunters for combo points!");
}

void Game::banishEnemy(Enemy& e) {
    levelStats_.banishes += 1;
    runStats_.banishes += 1;
    if (e.kind == EnemyKind::Boss) {
        e.bossHits += 1;
        long value = 2000L * upgrades_.scoreMult;
        score_ += value;
        levelStats_.scoreFromEnemies += value;
        e.bossCharging = false;
        e.frightenedTimer = 0.0;
        if (e.bossHits >= 3) {
            e.active = false;
            bossDefeated_ = true;
            long bonus = 5000L * upgrades_.scoreMult;
            score_ += bonus;
            levelStats_.scoreFromEnemies += bonus;
            addFeed("BOSS BANISHED! +" + std::to_string(value + bonus));
        } else {
            e.state = EnemyState::Returning;
            e.invulnTimer = 4.0;
            addFeed("Boss banished (" + std::to_string(e.bossHits) + "/3) +" +
                    std::to_string(value));
        }
        return;
    }
    int step = std::min(comboChain_, 3);
    long value = (200L << step) * upgrades_.scoreMult;
    score_ += value;
    levelStats_.scoreFromEnemies += value;
    comboChain_ += 1;
    bestComboLevel_ = std::max(bestComboLevel_, comboChain_);
    runStats_.bestCombo = std::max(runStats_.bestCombo, comboChain_);
    e.state = EnemyState::Returning;
    e.frightenedTimer = 0.0;
    addFeed(std::string(enemyName(e.kind)) + " banished! +" + std::to_string(value));
}

void Game::onPlayerCaught(Enemy& attacker) {
    if (player_.shieldCharges > 0) {
        player_.shieldCharges -= 1;
        player_.invulnTimer = 2.5;
        for (Enemy& e : enemies_) {
            if (e.active && e.state != EnemyState::Returning && e.state != EnemyState::Stunned) {
                e.state = EnemyState::Scatter;
                e.frightenedTimer = 0.0;
            }
        }
        addFeed("Shield saved you! The hunters scatter.");
        return;
    }
    lives_ -= 1;
    levelStats_.tookDamage = true;
    comboChain_ = 0;
    if (lives_ <= 0) {
        phase_ = GamePhase::GameOver;
        addFeed(std::string("Caught by the ") + enemyName(attacker.kind) + ". The dark keeps this run.");
        return;
    }
    addFeed(std::string("Caught by the ") + enemyName(attacker.kind) + "! Lives left: " +
            std::to_string(lives_));
    placePlayerAtSpawn();
}

void Game::finishLevel() {
    if (phase_ != GamePhase::Playing) return;
    long timeBonus = std::max(0L, 1500L - static_cast<long>(levelStats_.timeSeconds) * 5L);
    long noDamage = levelStats_.tookDamage ? 0 : 2000L;
    long clearBonus = 1000L * upgrades_.scoreMult;
    long total = timeBonus + noDamage + clearBonus;
    score_ += total;
    levelStats_.scoreFromBonuses += total;
    runStats_.levelsCleared += 1;
    if (!levelStats_.tookDamage) runStats_.hadNoDamageLevel = true;
    addFeed("Level clear! Bonus +" + std::to_string(total) +
            (noDamage > 0 ? " (no damage!)" : ""));
    // Generate upgrade offers.
    std::vector<UpgradeOffer> pool = upgradePool();
    std::vector<UpgradeOffer> eligible;
    for (const auto& o : pool) {
        if (o.id == "life" && lives_ >= 5) continue;
        if (o.id == "shield" && upgrades_.startShield >= 2) continue;
        if (o.id == "speed" && upgrades_.speedBonus >= 2.0) continue;
        if (o.id == "light" && upgrades_.lightBonus >= 3) continue;
        if (o.id == "score" && upgrades_.scoreMult >= 3) continue;
        eligible.push_back(o);
    }
    std::shuffle(eligible.begin(), eligible.end(),
                 std::mt19937(static_cast<unsigned>(rng_.next() & 0xffffffffULL)));
    offers_.clear();
    for (std::size_t i = 0; i < eligible.size() && offers_.size() < 3; ++i) {
        offers_.push_back(eligible[i]);
    }
    phase_ = GamePhase::LevelComplete;
}

void Game::applyUpgrade(std::size_t index) {
    if (index >= offers_.size() || phase_ != GamePhase::LevelComplete) return;
    std::string id = offers_[index].id;
    offers_.clear();
    // Inline id application (kept in sync with applyUpgradeId behaviour).
    applyUpgradeIdImpl(id);
    loadLevel(level_ + 1);
}

void Game::applyUpgradeId(const std::string& id) { applyUpgradeIdImpl(id); }

void Game::applyUpgradeIdImpl(const std::string& id) {
    if (id == "speed") upgrades_.speedBonus = std::min(2.0, upgrades_.speedBonus + 0.5);
    else if (id == "dashcd") upgrades_.dashCooldownMult = std::max(0.5, upgrades_.dashCooldownMult * 0.8);
    else if (id == "decoy") upgrades_.decoyDurationBonus += 1.5;
    else if (id == "walldur") upgrades_.wallDurationBonus += 1.0;
    else if (id == "fright") upgrades_.frightDurationBonus += 1.0;
    else if (id == "magnet") upgrades_.magnetRadiusBonus += 1.0;
    else if (id == "gold") upgrades_.goldMult += 0.5;
    else if (id == "shield") upgrades_.startShield = std::min(2, upgrades_.startShield + 1);
    else if (id == "light") upgrades_.lightBonus = std::min(3, upgrades_.lightBonus + 1);
    else if (id == "score") upgrades_.scoreMult = std::min(3, upgrades_.scoreMult + 1);
    else if (id == "life") lives_ += 1;
    upgrades_.ids.push_back(id);
}

bool Game::bossPresent() const {
    for (const Enemy& e : enemies_) {
        if (e.kind == EnemyKind::Boss && e.active) return true;
    }
    return false;
}

bool Game::update(double dt, const Actions& actions) {
    if (!started_) return false;
    if (phase_ == GamePhase::Intro) {
        introTimer_ -= dt;
        if (introTimer_ <= 0.0) {
            phase_ = GamePhase::Playing;
            addFeed("Go! Collect every shard (.).");
            return true;
        }
        return false;
    }
    if (phase_ != GamePhase::Playing) return false;

    dt = std::clamp(dt, 0.0, 0.1);
    levelStats_.timeSeconds += dt;
    runStats_.timeSeconds += dt;

    // Timers.
    player_.dashCooldown = std::max(0.0, player_.dashCooldown - dt);
    player_.decoyCooldown = std::max(0.0, player_.decoyCooldown - dt);
    player_.wallCooldown = std::max(0.0, player_.wallCooldown - dt);
    player_.dashTimer = std::max(0.0, player_.dashTimer - dt);
    player_.invulnTimer = std::max(0.0, player_.invulnTimer - dt);
    player_.slowTimer = std::max(0.0, player_.slowTimer - dt);
    player_.speedTimer = std::max(0.0, player_.speedTimer - dt);
    player_.magnetTimer = std::max(0.0, player_.magnetTimer - dt);
    player_.mapTimer = std::max(0.0, player_.mapTimer - dt);
    player_.portalCooldown = std::max(0.0, player_.portalCooldown - dt);
    trapCooldown_ = std::max(0.0, trapCooldown_ - dt);
    freezeTimer_ = std::max(0.0, freezeTimer_ - dt);
    decoyTimer_ = std::max(0.0, decoyTimer_ - dt);
    for (auto it = barriers_.begin(); it != barriers_.end();) {
        it->second -= dt;
        if (it->second <= 0.0) it = barriers_.erase(it);
        else ++it;
    }
    for (auto it = slime_.begin(); it != slime_.end();) {
        it->second -= dt;
        if (it->second <= 0.0) it = slime_.erase(it);
        else ++it;
    }

    // Abilities.
    if (actions.dash && player_.dashCooldown <= 0.0 && player_.dashTimer <= 0.0) {
        player_.dashTimer = 0.35;
        player_.dashCooldown = 3.0 * upgrades_.dashCooldownMult;
    }
    if (actions.decoy && player_.decoyCooldown <= 0.0) {
        decoyPos_ = player_.cell();
        decoyTimer_ = 6.0 + upgrades_.decoyDurationBonus;
        player_.decoyCooldown = 10.0;
        addFeed("Decoy deployed!");
    }
    if (actions.wall && player_.wallCooldown <= 0.0) {
        Dir facing = player_.mover.dir != Dir::None ? player_.mover.dir : player_.mover.desired;
        Vec2i behind = player_.cell() - dirDelta(facing == Dir::None ? Dir::Right : facing);
        bool occupied = false;
        for (const Enemy& e : enemies_) occupied = occupied || (e.cell() == behind);
        bool exists = false;
        for (const auto& [cell, _t] : barriers_) exists = exists || (cell == behind);
        if (maze_.inBounds(behind) && maze_.traversable(behind) && behind != player_.cell() &&
            !occupied && !exists && !maze_.isPortal(behind)) {
            barriers_.push_back({behind, 4.0 + upgrades_.wallDurationBonus});
            player_.wallCooldown = 8.0;
            addFeed("Temporary wall raised behind you!");
        } else {
            addFeed("No room for a wall here.");
            player_.wallCooldown = 1.0;
        }
    }

    // Scatter/chase mode schedule.
    modeTimer_ += dt;
    if (modeTimer_ >= 27.0) modeTimer_ -= 27.0;
    globalChase_ = modeTimer_ >= 7.0;

    updateEvents(dt);
    updateTreasure(dt);

    // Player movement.
    double speed = player_.baseSpeed + upgrades_.speedBonus;
    if (player_.dashTimer > 0.0) speed *= 2.1;
    if (player_.speedTimer > 0.0) speed *= 1.3;
    if (player_.slowTimer > 0.0) speed *= 0.55;
    if (slime_.contains(player_.cell())) speed *= 0.55;
    player_.mover.step(speed * dt,
                       [&](Vec2i raw) { return playerCanEnter(raw); },
                       [&](Vec2i c) { onPlayerCentre(c); });
    if (phase_ != GamePhase::Playing) return true; // finished during movement
    collectAt(player_.cell());

    // Magnet sweep.
    if (player_.magnetTimer > 0.0 && phase_ == GamePhase::Playing) {
        int radius = 2 + static_cast<int>(upgrades_.magnetRadiusBonus);
        std::vector<Vec2i> pulled;
        for (Vec2i s : shards_) {
            if (manhattan(s, player_.cell()) <= radius) pulled.push_back(s);
        }
        for (Vec2i s : pulled) collectAt(s);
        if (phase_ != GamePhase::Playing) return true;
    }

    updateEnemies(dt);
    if (phase_ != GamePhase::Playing) return true;

    // Mimic proximity reveal (stepping onto its tile is handled here too).
    for (Enemy& e : enemies_) {
        if (!e.active) continue;
        double dx = e.mover.pos.x - player_.mover.pos.x;
        double dy = e.mover.pos.y - player_.mover.pos.y;
        double dist = std::sqrt(dx * dx + dy * dy);
        if (e.kind == EnemyKind::Mimic && !e.revealed && dist < 1.6) {
            e.revealed = true;
            e.state = EnemyState::Chase;
            e.phaseTimer = 0.0;
            addFeed("That treasure was a Mimic!");
            continue; // fair warning: no instant catch
        }
        if (dist >= 0.55) continue;
        if (e.state == EnemyState::Returning) continue;
        if (e.isVulnerable() && e.invulnTimer <= 0.0) {
            banishEnemy(e);
            continue;
        }
        if (player_.invulnTimer > 0.0) continue;
        onPlayerCaught(e);
        if (phase_ == GamePhase::GameOver) return true;
        break; // positions reset; stop colliding this frame
    }
    return phase_ != GamePhase::Playing;
}

void Game::updateEnemies(double dt) {
    EnemyContext ctx = enemyContext();
    for (Enemy& e : enemies_) {
        if (!e.active) continue;
        Vec2i before = e.cell();
        updateEnemy(e, ctx, dt, rng_, globalChase_);
        if (e.kind == EnemyKind::Crawler && e.state != EnemyState::Returning) {
            Vec2i now = e.cell();
            if (now != before && maze_.inBounds(now)) {
                slime_[now] = 6.0;
            }
        }
    }
}

void Game::updateEvents(double dt) {
    if (event_ == LevelEvent::Lockdown) {
        if (lockdownTimer_ > 0.0) {
            lockdownTimer_ -= dt;
            if (lockdownTimer_ <= 0.0) {
                lockdownWalls_.clear();
                addFeed("Lockdown lifted.");
            }
        } else {
            lockdownCycle_ -= dt;
            if (lockdownCycle_ <= 0.0) {
                lockdownCycle_ = 14.0;
                lockdownTimer_ = 6.0;
                std::vector<Vec2i> cands;
                for (int y = 1; y < maze_.height - 1; ++y) {
                    for (int x = 1; x < maze_.width - 1; ++x) {
                        Vec2i p{x, y};
                        if (!maze_.traversable(p) || maze_.isPortal(p)) continue;
                        if (p == player_.cell() || shards_.contains(p) || items_.contains(p) ||
                            flares_.contains(p)) {
                            continue;
                        }
                        bool enemyThere = false;
                        for (const Enemy& e : enemies_) enemyThere = enemyThere || (e.cell() == p);
                        if (!enemyThere) cands.push_back(p);
                    }
                }
                std::shuffle(cands.begin(), cands.end(),
                             std::mt19937(static_cast<unsigned>(rng_.next() & 0xffffffffULL)));
                lockdownWalls_.clear();
                for (std::size_t i = 0; i < cands.size() && lockdownWalls_.size() < 3; ++i) {
                    lockdownWalls_.push_back(cands[i]);
                }
                // Never seal the player in: a sealed player still has the
                // lockdown lift, but verify an open neighbour exists.
                bool hasOpen = false;
                for (Dir d : std::array<Dir, 4>{Dir::Up, Dir::Down, Dir::Left, Dir::Right}) {
                    Vec2i n{player_.cell().x + dirDelta(d).x, player_.cell().y + dirDelta(d).y};
                    if (playerCanEnter(n)) hasOpen = true;
                }
                if (!hasOpen) lockdownWalls_.clear();
                else addFeed("LOCKDOWN! Walls seal parts of the maze!");
            }
        }
    }
    if (event_ == LevelEvent::ShiftingWalls) {
        shiftTimer_ -= dt;
        if (shiftTimer_ <= 0.0) {
            shiftTimer_ = 8.0;
            for (int attempt = 0; attempt < 12; ++attempt) {
                Vec2i cand{rng_.range(1, maze_.width - 2), rng_.range(1, maze_.height - 2)};
                if (cand == player_.cell()) continue;
                bool entityThere = false;
                for (const Enemy& e : enemies_) entityThere = entityThere || (e.cell() == cand);
                if (entityThere) continue;
                Maze copy = maze_;
                Tile cur = copy.at(cand);
                if (cur == Tile::Wall) {
                    int open = 0;
                    for (Dir d : std::array<Dir, 4>{Dir::Up, Dir::Down, Dir::Left, Dir::Right}) {
                        Vec2i n{cand.x + dirDelta(d).x, cand.y + dirDelta(d).y};
                        if (copy.traversable(n)) ++open;
                    }
                    if (open < 3) continue;
                    copy.mutAt(cand) = Tile::Floor;
                } else if (cur == Tile::Floor && !shards_.contains(cand) && !items_.contains(cand) &&
                           !flares_.contains(cand) && !notesLeft_.contains(cand) &&
                           cand != maze_.playerSpawn) {
                    copy.mutAt(cand) = Tile::Wall;
                } else {
                    continue;
                }
                if (verifyWinnable(copy)) {
                    maze_.tiles = copy.tiles;
                    addFeed("The maze shifts...");
                    break;
                }
            }
        }
    }
}

void Game::updateTreasure(double dt) {
    if (treasureTimer_ > 0.0) {
        treasureTimer_ -= dt;
        if (treasureTimer_ <= 0.0) {
            treasureTimer_ = 0.0;
            addFeed("The bonus treasure vanished.");
        }
        return;
    }
    treasureSpawnTimer_ -= dt;
    if (treasureSpawnTimer_ <= 0.0) spawnTreasure();
}

void Game::spawnTreasure() {
    std::vector<Vec2i> cands;
    for (int y = 1; y < maze_.height - 1; ++y) {
        for (int x = 1; x < maze_.width - 1; ++x) {
            Vec2i p{x, y};
            if (!maze_.traversable(p)) continue;
            if (manhattan(p, player_.cell()) < 6) continue;
            if (shards_.contains(p) || items_.contains(p) || flares_.contains(p)) continue;
            cands.push_back(p);
        }
    }
    treasureSpawnTimer_ = event_ == LevelEvent::GoldRush ? 9.0 : 18.0;
    if (cands.empty()) return;
    treasurePos_ = rng_.pick(cands);
    treasureTimer_ = 8.0;
    std::vector<int> dist = bfsDistances(maze_, player_.cell());
    (void)dist;
    addFeed("Bonus treasure appeared somewhere in the maze ($).");
}

double Game::nearestEnemyDistance() const {
    if (enemies_.empty()) return 99.0;
    std::vector<int> dist = bfsDistances(maze_, player_.cell());
    double best = 99.0;
    for (const Enemy& e : enemies_) {
        if (!e.active || e.state == EnemyState::Returning) continue;
        int d = distanceAt(dist, maze_, e.cell());
        if (d >= 0) best = std::min(best, static_cast<double>(d));
    }
    return best;
}

bool Game::enemyVisible(const Enemy& e) const {
    if (!e.active) return false;
    double dx = e.mover.pos.x - player_.mover.pos.x;
    double dy = e.mover.pos.y - player_.mover.pos.y;
    double dist = std::sqrt(dx * dx + dy * dy);
    if (e.kind == EnemyKind::Stalker && e.state != EnemyState::Frightened) {
        return dist <= 6.0;
    }
    if (event_ == LevelEvent::Blackout && player_.mapTimer <= 0.0) {
        return manhattan(e.cell(), player_.cell()) <= lightRadius();
    }
    return true;
}

} // namespace mr
