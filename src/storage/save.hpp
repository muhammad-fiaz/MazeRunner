// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <expected>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "core/types.hpp"

namespace mr {

inline constexpr int kSaveVersion = 1;

struct Settings {
    int version = kSaveVersion;
    std::string playerName = "Runner";
    Difficulty difficulty = Difficulty::Normal;
    ThemeKind theme = ThemeKind::Ember;
    WallStyle wallStyle = WallStyle::Block;
    bool bell = true;
    bool flashes = true;
    bool unicode = true;
    bool color = true;
    // Key bindings stored as stable names ("Space", "E", ...).
    std::string dashKey = "Space";
    std::string decoyKey = "E";
    std::string wallKey = "F";
    std::string pauseKey = "P";
};

struct HighScore {
    std::string name;
    long score = 0;
    int level = 0;
    long shards = 0;
};

struct ProgressData {
    long lifetimeShards = 0;
    long lifetimeBanishes = 0;
    long lifetimeTreasures = 0;
    long gamesPlayed = 0;
    int bestLevelEver = 0;
    long bestScoreEver = 0;
    std::set<std::string> achievements;
    std::set<std::string> seenEnemies;
};

struct RunData {
    int version = kSaveVersion;
    std::uint64_t seed = 1;
    int level = 1;
    long score = 0;
    int lives = 3;
    std::vector<std::string> upgradeIds;
    long runShards = 0;
    long runBanishes = 0;
    long runTreasures = 0;
    long runItems = 0;
    long levelsCleared = 0;
    double runTimeSeconds = 0.0;
    int bestCombo = 0;
    bool hadNoDamageLevel = false;
};

// Platform data directory (created on demand by the store).
std::filesystem::path defaultDataDir();

// Versioned text-file store with atomic writes and corruption recovery:
// unreadable files are renamed to `<name>.bak` and defaults are returned.
class SaveStore {
public:
    explicit SaveStore(std::filesystem::path dataDir);

    [[nodiscard]] const std::filesystem::path& dir() const { return dir_; }

    Settings loadSettings() const;
    std::expected<void, std::string> saveSettings(const Settings& settings) const;

    std::vector<HighScore> loadHighScores() const;
    std::expected<void, std::string> addHighScore(const HighScore& entry) const;
    std::expected<void, std::string> clearHighScores() const;

    ProgressData loadProgress() const;
    std::expected<void, std::string> saveProgress(const ProgressData& progress) const;

    std::expected<RunData, std::string> loadRun() const;
    std::expected<void, std::string> saveRun(const RunData& run) const;
    std::expected<void, std::string> clearRun() const;

    [[nodiscard]] bool hasRun() const;

private:
    std::filesystem::path dir_;
    [[nodiscard]] std::filesystem::path settingsPath() const { return dir_ / "settings.txt"; }
    [[nodiscard]] std::filesystem::path highScoresPath() const { return dir_ / "highscores.txt"; }
    [[nodiscard]] std::filesystem::path progressPath() const { return dir_ / "progress.txt"; }
    [[nodiscard]] std::filesystem::path runPath() const { return dir_ / "savegame.txt"; }
};

std::string sanitizeName(const std::string& name);

} // namespace mr
