// SPDX-License-Identifier: GPL-3.0-only
#include "test_support.hpp"

#include <filesystem>
#include <fstream>

#include "storage/save.hpp"

using namespace mr;

namespace {

struct TempDir {
    std::filesystem::path path;
    TempDir() {
        path = std::filesystem::temp_directory_path() / "mazerunner_tests_storage";
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void writeText(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

} // namespace

TEST("settings round-trip") {
    TempDir tmp;
    SaveStore store(tmp.path);
    Settings s = store.loadSettings();
    s.playerName = "Fiaz";
    s.difficulty = Difficulty::Hardcore;
    s.theme = ThemeKind::Spectre;
    s.wallStyle = WallStyle::Box;
    s.bell = false;
    s.dashKey = "Space";
    s.decoyKey = "Q";
    auto saved = store.saveSettings(s);
    REQUIRE(saved.has_value());
    Settings loaded = store.loadSettings();
    CHECK(loaded.playerName == "Fiaz");
    CHECK(loaded.difficulty == Difficulty::Hardcore);
    CHECK(loaded.theme == ThemeKind::Spectre);
    CHECK(loaded.wallStyle == WallStyle::Box);
    CHECK_FALSE(loaded.bell);
    CHECK(loaded.decoyKey == "Q");
}

TEST("corrupted settings recover to defaults with a backup") {
    TempDir tmp;
    SaveStore store(tmp.path);
    writeText(tmp.path / "settings.txt", "this is not a settings file at all\n");
    Settings loaded = store.loadSettings();
    CHECK(loaded.playerName == "Runner");
    CHECK(std::filesystem::exists(tmp.path / "settings.txt.bak"));
}

TEST("high scores keep the top ten sorted") {
    TempDir tmp;
    SaveStore store(tmp.path);
    for (int i = 0; i < 15; ++i) {
        HighScore hs;
        hs.name = "P" + std::to_string(i);
        hs.score = i * 100L;
        hs.level = i;
        hs.shards = i * 10L;
        REQUIRE(store.addHighScore(hs).has_value());
    }
    auto scores = store.loadHighScores();
    REQUIRE(scores.size() == 10);
    CHECK(scores.front().score == 1400);
    CHECK(scores.back().score == 500);
    for (std::size_t i = 1; i < scores.size(); ++i) {
        CHECK(scores[i - 1].score >= scores[i].score);
    }
}

TEST("run save round-trips including a huge seed") {
    TempDir tmp;
    SaveStore store(tmp.path);
    RunData run;
    run.seed = 18446744073709551615ULL;
    run.level = 7;
    run.score = 123456;
    run.lives = 2;
    run.upgradeIds = {"speed", "score", "life"};
    run.runShards = 321;
    REQUIRE(store.saveRun(run).has_value());
    CHECK(store.hasRun());
    auto loaded = store.loadRun();
    REQUIRE(loaded.has_value());
    CHECK(loaded->seed == 18446744073709551615ULL);
    CHECK(loaded->level == 7);
    CHECK(loaded->score == 123456);
    CHECK(loaded->upgradeIds.size() == 3);
}

TEST("corrupted run save reports an error") {
    TempDir tmp;
    SaveStore store(tmp.path);
    writeText(tmp.path / "savegame.txt", "garbage without a version\nseed=nope\n");
    auto loaded = store.loadRun();
    CHECK_FALSE(loaded.has_value());
}

TEST("progress round-trips") {
    TempDir tmp;
    SaveStore store(tmp.path);
    ProgressData p;
    p.lifetimeShards = 555;
    p.achievements.insert("first-shard");
    p.seenEnemies.insert("Hunter");
    REQUIRE(store.saveProgress(p).has_value());
    ProgressData loaded = store.loadProgress();
    CHECK(loaded.lifetimeShards == 555);
    CHECK(loaded.achievements.contains("first-shard"));
    CHECK(loaded.seenEnemies.contains("Hunter"));
}
