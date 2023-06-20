// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ai/enemy.hpp"
#include "core/rng.hpp"
#include "game/movement.hpp"
#include "maze/maze.hpp"

namespace mr {

enum class GamePhase : std::uint8_t { Intro, Playing, LevelComplete, GameOver };

struct Actions {
    bool dash = false;
    bool decoy = false;
    bool wall = false;
};

struct PlayerState {
    Mover mover;
    double baseSpeed = 6.4;
    double dashCooldown = 0.0;
    double decoyCooldown = 0.0;
    double wallCooldown = 0.0;
    double dashTimer = 0.0;
    double invulnTimer = 0.0;
    double slowTimer = 0.0;   // slime / trap
    double speedTimer = 0.0;  // speed item
    double magnetTimer = 0.0;
    double mapTimer = 0.0;
    int shieldCharges = 0;
    double portalCooldown = 0.0;
    Vec2i lastSafeCell{1, 1};

    [[nodiscard]] Vec2i cell() const { return mover.cell(); }
};

struct Upgrades {
    double speedBonus = 0.0;
    double dashCooldownMult = 1.0;
    double decoyDurationBonus = 0.0;
    double wallDurationBonus = 0.0;
    double frightDurationBonus = 0.0;
    double magnetRadiusBonus = 0.0;
    double goldMult = 1.0;
    int startShield = 0;
    int lightBonus = 0;
    int scoreMult = 1;
    std::vector<std::string> ids;
};

struct UpgradeOffer {
    std::string id;
    std::string name;
    std::string description;
};

struct LevelStats {
    long shards = 0;
    long banishes = 0;
    long treasures = 0;
    long items = 0;
    double timeSeconds = 0.0;
    bool tookDamage = false;
    long scoreFromShards = 0;
    long scoreFromEnemies = 0;
    long scoreFromBonuses = 0;
};

struct RunStats {
    long shards = 0;
    long banishes = 0;
    long treasures = 0;
    long items = 0;
    long levelsCleared = 0;
    double timeSeconds = 0.0;
    int bestCombo = 0;
    bool hadNoDamageLevel = false;
};

class Game {
public:
    Game() = default;

    void startRun(std::uint64_t seed, Difficulty difficulty);
    void restoreRun(std::uint64_t seed, int level, long score, int lives, const Upgrades& up,
                    const RunStats& stats, Difficulty difficulty);
    void loadLevel(int level);
    bool update(double dt, const Actions& actions);

    // Movement input (buffered turn).
    void setDesiredDir(Dir d) { player_.mover.desired = d; }

    [[nodiscard]] GamePhase phase() const { return phase_; }
    [[nodiscard]] const Maze& maze() const { return maze_; }
    [[nodiscard]] const PlayerState& player() const { return player_; }
    [[nodiscard]] const std::vector<Enemy>& enemies() const { return enemies_; }
    [[nodiscard]] int level() const { return level_; }
    [[nodiscard]] long score() const { return score_; }
    [[nodiscard]] int lives() const { return lives_; }
    [[nodiscard]] LevelEvent event() const { return event_; }
    [[nodiscard]] const RunStats& runStats() const { return runStats_; }
    [[nodiscard]] const LevelStats& levelStats() const { return levelStats_; }
    [[nodiscard]] const Upgrades& upgrades() const { return upgrades_; }
    [[nodiscard]] std::size_t shardsRemaining() const { return shards_.size(); }
    [[nodiscard]] bool hasShard(Vec2i p) const { return shards_.contains(p); }
    [[nodiscard]] bool hasFlare(Vec2i p) const { return flares_.contains(p); }
    [[nodiscard]] const std::map<Vec2i, ItemKind>& items() const { return items_; }
    [[nodiscard]] const std::set<Vec2i>& notesRemaining() const { return notesLeft_; }
    [[nodiscard]] const std::map<Vec2i, double>& slime() const { return slime_; }
    [[nodiscard]] const std::vector<std::pair<Vec2i, double>>& barriers() const { return barriers_; }
    [[nodiscard]] const BlockedSet& lockdownWalls() const { return lockdownWalls_; }
    [[nodiscard]] int comboChain() const { return comboChain_; }
    [[nodiscard]] bool decoyActive() const { return decoyTimer_ > 0.0; }
    [[nodiscard]] Vec2i decoyCell() const { return decoyPos_; }
    [[nodiscard]] bool treasureActive() const { return treasureTimer_ > 0.0; }
    [[nodiscard]] Vec2i treasurePos() const { return treasurePos_; }
    [[nodiscard]] double treasureTimer() const { return treasureTimer_; }
    [[nodiscard]] bool frozen() const { return freezeTimer_ > 0.0; }
    [[nodiscard]] double freezeTimer() const { return freezeTimer_; }
    [[nodiscard]] int lightRadius() const;
    [[nodiscard]] double nearestEnemyDistance() const;
    [[nodiscard]] bool enemyVisible(const Enemy& e) const;
    [[nodiscard]] bool mapRevealActive() const { return player_.mapTimer > 0.0; }
    [[nodiscard]] double introTimer() const { return introTimer_; }
    [[nodiscard]] std::vector<UpgradeOffer> upgradeOffers() const { return offers_; }
    [[nodiscard]] const std::optional<std::string>& pendingNote() const { return pendingNote_; }
    void clearPendingNote() { pendingNote_.reset(); }
    [[nodiscard]] std::vector<std::string> drainFeed() {
        auto out = feed_;
        feed_.clear();
        return out;
    }
    [[nodiscard]] Difficulty difficulty() const { return difficulty_; }
    [[nodiscard]] double globalModeTimer() const { return modeTimer_; }

    void applyUpgrade(std::size_t index);
    void applyUpgradeId(const std::string& id);
    [[nodiscard]] bool bossPresent() const;
    [[nodiscard]] bool bossDefeated() const { return bossDefeated_; }

    static const std::array<std::string, 12>& storyNotes();
    static std::string itemName(ItemKind kind);

private:
    void applyUpgradeIdImpl(const std::string& id);
    void resetActorsForLevel();
    void placePlayerAtSpawn();
    void onPlayerCentre(Vec2i c);
    void collectAt(Vec2i c);
    void triggerFlare();
    void banishEnemy(Enemy& e);
    void onPlayerCaught(Enemy& attacker);
    void finishLevel();
    void nextLevel();
    bool playerCanEnter(Vec2i raw) const;
    BlockedSet buildBlocked() const;
    void updateEvents(double dt);
    void updateTreasure(double dt);
    void updateEnemies(double dt);
    void spawnTreasure();
    void addFeed(std::string msg) { feed_.push_back(std::move(msg)); }
    double difficultySpeedMult() const;
    double frightDuration() const;
    EnemyContext enemyContext() const;

    Maze maze_;
    Rng rng_{1};
    std::uint64_t runSeed_ = 1;
    int level_ = 1;
    long score_ = 0;
    int lives_ = 3;
    Difficulty difficulty_ = Difficulty::Normal;
    GamePhase phase_ = GamePhase::Intro;
    PlayerState player_;
    std::vector<Enemy> enemies_;
    std::set<Vec2i> shards_;
    std::set<Vec2i> flares_;
    std::map<Vec2i, ItemKind> items_;
    std::set<Vec2i> notesLeft_;
    std::map<Vec2i, double> slime_;
    std::vector<std::pair<Vec2i, double>> barriers_;
    Vec2i decoyPos_{1, 1};
    double decoyTimer_ = 0.0;
    Vec2i treasurePos_{-1, -1};
    double treasureTimer_ = 0.0;
    double treasureSpawnTimer_ = 10.0;
    double freezeTimer_ = 0.0;
    double introTimer_ = 0.0;
    double modeTimer_ = 0.0; // 0..7 scatter, 7..27 chase
    bool globalChase_ = false;
    LevelEvent event_ = LevelEvent::None;
    BlockedSet lockdownWalls_;
    double lockdownTimer_ = 0.0;
    double lockdownCycle_ = 8.0;
    double shiftTimer_ = 6.0;
    int comboChain_ = 0;
    int bestComboLevel_ = 0;
    bool bossDefeated_ = false;
    Upgrades upgrades_;
    std::vector<UpgradeOffer> offers_;
    RunStats runStats_;
    LevelStats levelStats_;
    std::vector<std::string> feed_;
    std::optional<std::string> pendingNote_;
    double trapCooldown_ = 0.0;
    bool started_ = false;
};

} // namespace mr
