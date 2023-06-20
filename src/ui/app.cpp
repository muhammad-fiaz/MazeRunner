// SPDX-License-Identifier: GPL-3.0-only
#include "app.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iostream>
#include <thread>

namespace mr {
namespace {

std::string canonicalKeyName(const KeyEvent& ev) {
    switch (ev.kind) {
        case KeyKind::Escape: return "Escape";
        case KeyKind::Enter: return "Enter";
        case KeyKind::Backspace: return "Backspace";
        case KeyKind::Tab: return "Tab";
        case KeyKind::ArrowUp: return "Up";
        case KeyKind::ArrowDown: return "Down";
        case KeyKind::ArrowLeft: return "Left";
        case KeyKind::ArrowRight: return "Right";
        case KeyKind::Char: {
            if (ev.ch == ' ') return "Space";
            if (ev.ch >= 'a' && ev.ch <= 'z') {
                return std::string(1, static_cast<char>(ev.ch - 'a' + 'A'));
            }
            return std::string(1, ev.ch);
        }
        default: return "Unknown";
    }
}

bool keyMatches(const KeyEvent& ev, const std::string& binding) {
    std::string name = canonicalKeyName(ev);
    std::string want = binding;
    for (char& c : want) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    if (want == "SPACE") want = "Space";
    return name == want;
}

bool isUp(const KeyEvent& ev) {
    return ev.kind == KeyKind::ArrowUp || (ev.kind == KeyKind::Char && ev.ch == 'w');
}
bool isDown(const KeyEvent& ev) {
    return ev.kind == KeyKind::ArrowDown || (ev.kind == KeyKind::Char && ev.ch == 's');
}
bool isLeft(const KeyEvent& ev) {
    return ev.kind == KeyKind::ArrowLeft || (ev.kind == KeyKind::Char && ev.ch == 'a');
}
bool isRight(const KeyEvent& ev) {
    return ev.kind == KeyKind::ArrowRight || (ev.kind == KeyKind::Char && ev.ch == 'd');
}
bool isConfirm(const KeyEvent& ev) {
    return ev.kind == KeyKind::Enter || (ev.kind == KeyKind::Char && ev.ch == ' ');
}

void wrapSelection(int& sel, int delta, int count) {
    if (count <= 0) return;
    sel = ((sel + delta) % count + count) % count;
}

struct AchievementDef {
    const char* id;
    const char* name;
    const char* desc;
};

const std::vector<AchievementDef>& achievementDefs() {
    static const std::vector<AchievementDef> defs{
        {"first-shard", "First Light", "Collect your first shard."},
        {"shards-100", "Shard Gatherer", "Collect 100 shards over your runs."},
        {"shards-500", "Shard Cartographer", "Collect 500 shards over your runs."},
        {"banish-1", "Banisher", "Banish a frightened hunter."},
        {"banish-25", "Hunter's Bane", "Banish 25 hunters over your runs."},
        {"combo-4", "Chain Reaction", "Chain 4 banishes on one flare."},
        {"level-5", "Deeper", "Reach level 5."},
        {"level-10", "Into the Deep", "Reach level 10."},
        {"boss-slayer", "Boss Slayer", "Banish the Warden-Boss completely."},
        {"survivor", "Untouched", "Clear a level without taking damage."},
        {"treasure-10", "Gold Rush Heart", "Collect 10 bonus treasures."},
        {"daily", "Daily Runner", "Start a Daily Run."},
        {"marathon", "Marathon", "Survive 10 minutes in one run."},
    };
    return defs;
}

} // namespace

App::App(Terminal& terminal, SaveStore& store, Settings settings, bool forceNoColor,
         std::optional<std::uint64_t> startSeed)
    : term_(terminal),
      renderer_(terminal),
      store_(store),
      settings_(std::move(settings)),
      forceNoColor_(forceNoColor),
      startSeed_(startSeed) {
    progress_ = store_.loadProgress();
    scores_ = store_.loadHighScores();
}

std::uint64_t App::randomSeed() {
    auto now = std::chrono::system_clock::now().time_since_epoch();
    auto ticks = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    return hashCombine(static_cast<std::uint64_t>(ticks), 0x9e3779b9ULL);
}

std::uint64_t App::dailySeed() const {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    auto ymd = static_cast<std::uint64_t>((tm.tm_year + 1900) * 10000 +
                                          (tm.tm_mon + 1) * 100 + tm.tm_mday);
    return hashCombine(ymd, 0xd411ULL);
}

bool App::hasContinueSave() { return store_.loadRun().has_value(); }

void App::startNewRun(std::uint64_t seed) {
    game_ = std::make_unique<Game>();
    game_->startRun(seed, settings_.difficulty);
    runSeed_ = seed;
    runAccounted_ = false;
    hudFeed_.clear();
    pendingActions_ = Actions{};
    progress_.gamesPlayed += 1;
    progress_.bestLevelEver = std::max(progress_.bestLevelEver, 1);
    (void)store_.saveProgress(progress_);
    recordSeenEnemies();
    autosaveRun();
    screen_ = Screen::Playing;
    dirty_ = true;
}

void App::continueRun() {
    auto run = store_.loadRun();
    if (!run) {
        toastText_ = "No readable save found.";
        toastTimer_ = 3.0;
        return;
    }
    Game probe;
    Upgrades up;
    for (const std::string& id : run->upgradeIds) probe.applyUpgradeId(id);
    up = probe.upgrades();
    RunStats stats;
    stats.shards = run->runShards;
    stats.banishes = run->runBanishes;
    stats.treasures = run->runTreasures;
    stats.items = run->runItems;
    stats.levelsCleared = run->levelsCleared;
    stats.timeSeconds = run->runTimeSeconds;
    stats.bestCombo = run->bestCombo;
    stats.hadNoDamageLevel = run->hadNoDamageLevel;
    game_ = std::make_unique<Game>();
    game_->restoreRun(run->seed, run->level, run->score, run->lives, up, stats,
                      settings_.difficulty);
    runSeed_ = run->seed;
    runAccounted_ = false;
    currentRunDaily_ = false;
    hudFeed_.clear();
    recordSeenEnemies();
    screen_ = Screen::Playing;
    dirty_ = true;
}

void App::startDailyRun() {
    currentRunDaily_ = true;
    startNewRun(dailySeed());
    checkAchievements();
}

void App::autosaveRun() {
    if (!game_ || game_->phase() == GamePhase::GameOver) return;
    RunData run;
    run.seed = runSeed_;
    run.level = game_->level();
    run.score = game_->score();
    run.lives = std::max(1, game_->lives());
    run.upgradeIds = game_->upgrades().ids;
    run.runShards = game_->runStats().shards;
    run.runBanishes = game_->runStats().banishes;
    run.runTreasures = game_->runStats().treasures;
    run.runItems = game_->runStats().items;
    run.levelsCleared = game_->runStats().levelsCleared;
    run.runTimeSeconds = game_->runStats().timeSeconds;
    run.bestCombo = game_->runStats().bestCombo;
    run.hadNoDamageLevel = game_->runStats().hadNoDamageLevel;
    (void)store_.saveRun(run);
}

void App::accountRunOnce() {
    if (runAccounted_ || !game_) return;
    const RunStats& s = game_->runStats();
    progress_.lifetimeShards += s.shards;
    progress_.lifetimeBanishes += s.banishes;
    progress_.lifetimeTreasures += s.treasures;
    progress_.bestLevelEver = std::max(progress_.bestLevelEver, game_->level());
    progress_.bestScoreEver = std::max(progress_.bestScoreEver, game_->score());
    (void)store_.saveProgress(progress_);
    runAccounted_ = true;
}

void App::handleGameOverTransition() {
    accountRunOnce();
    (void)store_.clearRun();
    if (game_) {
        HighScore hs;
        hs.name = sanitizeName(settings_.playerName);
        hs.score = game_->score();
        hs.level = game_->level();
        hs.shards = game_->runStats().shards;
        if (hs.score > 0) {
            (void)store_.addHighScore(hs);
            scores_ = store_.loadHighScores();
        }
    }
    checkAchievements();
    gameOverSel_ = 0;
    screen_ = Screen::GameOver;
    dirty_ = true;
}

void App::recordSeenEnemies() {
    if (!game_) return;
    bool changed = false;
    for (const Enemy& e : game_->enemies()) {
        std::string name = enemyName(e.kind);
        if (!progress_.seenEnemies.contains(name)) {
            progress_.seenEnemies.insert(name);
            changed = true;
            hudFeed_.push_back(std::string("New hunter sighted: ") + name + " - " +
                               enemyWarning(e.kind));
        }
    }
    if (changed) (void)store_.saveProgress(progress_);
}

void App::unlockAchievement(const std::string& id, const std::string& name) {
    if (progress_.achievements.contains(id)) return;
    progress_.achievements.insert(id);
    (void)store_.saveProgress(progress_);
    toastText_ = std::string("Achievement unlocked: ") + name;
    toastTimer_ = 4.5;
}

void App::checkAchievements() {
    auto check = [&](const char* id, bool cond) {
        if (!cond) return;
        for (const auto& def : achievementDefs()) {
            if (std::string(def.id) == id) unlockAchievement(def.id, def.name);
        }
    };
    long shards = progress_.lifetimeShards + (game_ ? game_->runStats().shards : 0);
    long banishes = progress_.lifetimeBanishes + (game_ ? game_->runStats().banishes : 0);
    long treasures = progress_.lifetimeTreasures + (game_ ? game_->runStats().treasures : 0);
    check("first-shard", shards >= 1);
    check("shards-100", shards >= 100);
    check("shards-500", shards >= 500);
    check("banish-1", banishes >= 1);
    check("banish-25", banishes >= 25);
    check("combo-4", game_ && game_->runStats().bestCombo >= 4);
    int lvl = game_ ? game_->level() : 0;
    check("level-5", lvl >= 5 || progress_.bestLevelEver >= 5);
    check("level-10", lvl >= 10 || progress_.bestLevelEver >= 10);
    check("boss-slayer", game_ && game_->bossDefeated());
    check("survivor", game_ && game_->runStats().hadNoDamageLevel);
    check("treasure-10", treasures >= 10);
    check("daily", currentRunDaily_);
    check("marathon", game_ && game_->runStats().timeSeconds >= 600.0);
}

void App::handleSimpleListKey(const KeyEvent& ev, int count, int& sel) {
    if (isUp(ev)) wrapSelection(sel, -1, count);
    else if (isDown(ev)) wrapSelection(sel, 1, count);
    dirty_ = true;
}

void App::handleKey(const KeyEvent& ev) {
    if (ev.kind == KeyKind::CtrlC) {
        quit_ = true;
        return;
    }
    if (keyCaptureRow_ >= 0 && screen_ == Screen::Settings) {
        handleSettingsKey(ev);
        return;
    }
    switch (screen_) {
        case Screen::Main: handleMainKey(ev); break;
        case Screen::Playing: handlePlayingKey(ev); break;
        case Screen::Paused: handlePausedKey(ev); break;
        case Screen::Settings: handleSettingsKey(ev); break;
        case Screen::TextEntry: handleTextEntryKey(ev); break;
        case Screen::Confirm: handleConfirmKey(ev); break;
        case Screen::LevelComplete:
            if (ev.kind == KeyKind::Enter || (ev.kind == KeyKind::Char && ev.ch == ' ')) {
                upgradeSel_ = 0;
                screen_ = Screen::Upgrade;
                dirty_ = true;
            }
            break;
        case Screen::Upgrade: {
            int count = game_ ? static_cast<int>(game_->upgradeOffers().size()) : 0;
            if (isLeft(ev) || isUp(ev)) wrapSelection(upgradeSel_, -1, count);
            else if (isRight(ev) || isDown(ev)) wrapSelection(upgradeSel_, 1, count);
            else if (ev.kind == KeyKind::Char && ev.ch >= '1' && ev.ch <= '3') {
                int idx = ev.ch - '1';
                if (idx < count) upgradeSel_ = idx;
            } else if (ev.kind == KeyKind::Enter && game_ && count > 0) {
                game_->applyUpgrade(static_cast<std::size_t>(upgradeSel_));
                recordSeenEnemies();
                checkAchievements();
                autosaveRun();
                screen_ = Screen::Playing;
            }
            dirty_ = true;
            break;
        }
        case Screen::GameOver: {
            handleSimpleListKey(ev, 3, gameOverSel_);
            if (ev.kind == KeyKind::Enter || (ev.kind == KeyKind::Char && ev.ch == 'r')) {
                if (gameOverSel_ == 0) {
                    currentRunDaily_ = false;
                    startNewRun(runSeed_);
                } else if (gameOverSel_ == 1) {
                    currentRunDaily_ = false;
                    startNewRun(randomSeed());
                } else {
                    screen_ = Screen::Main;
                    menuSel_ = 0;
                }
                dirty_ = true;
            }
            break;
        }
        case Screen::HighScores:
        case Screen::Achievements:
        case Screen::Bestiary:
        case Screen::HowToPlay:
        case Screen::About:
            if (ev.kind == KeyKind::Escape || ev.kind == KeyKind::Backspace ||
                ev.kind == KeyKind::Enter) {
                screen_ = Screen::Main;
                dirty_ = true;
            }
            break;
        case Screen::Note:
            if (ev.kind == KeyKind::Enter || ev.kind == KeyKind::Char) {
                if (game_) game_->clearPendingNote();
                screen_ = Screen::Playing;
                dirty_ = true;
            }
            break;
    }
}

void App::handleMainKey(const KeyEvent& ev) {
    static const std::vector<std::string> items{
        "New Game",       "Continue",    "Daily Run",   "Enter Seed", "Settings",
        "High Scores",    "Achievements", "Bestiary",   "How to Play", "About",
        "Quit",
    };
    handleSimpleListKey(ev, static_cast<int>(items.size()), menuSel_);
    if (!isConfirm(ev) && ev.kind != KeyKind::Enter) return;
    switch (menuSel_) {
        case 0:
            currentRunDaily_ = false;
            startNewRun(startSeed_.value_or(randomSeed()));
            break;
        case 1: continueRun(); break;
        case 2: startDailyRun(); break;
        case 3:
            textPurpose_ = TextPurpose::Seed;
            textReturn_ = Screen::Main;
            textInput_.clear();
            screen_ = Screen::TextEntry;
            break;
        case 4:
            settingsReturn_ = Screen::Main;
            settingsSel_ = 0;
            screen_ = Screen::Settings;
            break;
        case 5: screen_ = Screen::HighScores; break;
        case 6: screen_ = Screen::Achievements; break;
        case 7: screen_ = Screen::Bestiary; break;
        case 8: screen_ = Screen::HowToPlay; break;
        case 9: screen_ = Screen::About; break;
        case 10: quit_ = true; break;
        default: break;
    }
    dirty_ = true;
}

void App::handlePlayingKey(const KeyEvent& ev) {
    if (isUp(ev)) {
        if (game_) game_->setDesiredDir(Dir::Up);
        return;
    }
    if (isDown(ev)) {
        if (game_) game_->setDesiredDir(Dir::Down);
        return;
    }
    if (isLeft(ev)) {
        if (game_) game_->setDesiredDir(Dir::Left);
        return;
    }
    if (isRight(ev)) {
        if (game_) game_->setDesiredDir(Dir::Right);
        return;
    }
    if (ev.kind == KeyKind::Escape || keyMatches(ev, settings_.pauseKey)) {
        pauseSel_ = 0;
        screen_ = Screen::Paused;
        dirty_ = true;
        return;
    }
    if (ev.kind == KeyKind::Char && ev.ch == 'q') {
        confirmAction_ = ConfirmAction::QuitToMenu;
        confirmText_ = "Quit to menu? Your run is autosaved between levels.";
        confirmSel_ = 1;
        screen_ = Screen::Confirm;
        dirty_ = true;
        return;
    }
    if (keyMatches(ev, settings_.dashKey)) pendingActions_.dash = true;
    else if (keyMatches(ev, settings_.decoyKey)) pendingActions_.decoy = true;
    else if (keyMatches(ev, settings_.wallKey)) pendingActions_.wall = true;
}

void App::handlePausedKey(const KeyEvent& ev) {
    handleSimpleListKey(ev, 4, pauseSel_);
    if (ev.kind == KeyKind::Escape || keyMatches(ev, settings_.pauseKey)) {
        if (keyCaptureRow_ < 0) {
            screen_ = Screen::Playing;
            dirty_ = true;
            return;
        }
    }
    if (ev.kind != KeyKind::Enter) return;
    switch (pauseSel_) {
        case 0: screen_ = Screen::Playing; break;
        case 1:
            settingsReturn_ = Screen::Paused;
            settingsSel_ = 0;
            screen_ = Screen::Settings;
            break;
        case 2:
            currentRunDaily_ = false;
            startNewRun(randomSeed());
            break;
        case 3:
            confirmAction_ = ConfirmAction::QuitToMenu;
            confirmText_ = "Quit to menu? Your run is autosaved between levels.";
            confirmSel_ = 1;
            screen_ = Screen::Confirm;
            break;
        default: break;
    }
    dirty_ = true;
}

std::string App::settingsRowValue(int row) const {
    switch (row) {
        case 0: return difficultyName(settings_.difficulty);
        case 1: return settings_.playerName;
        case 2: return settings_.dashKey;
        case 3: return settings_.decoyKey;
        case 4: return settings_.wallKey;
        case 5: return settings_.pauseKey;
        case 6: return themeName(settings_.theme);
        case 7: return wallStyleName(settings_.wallStyle);
        case 8: return settings_.bell ? "On" : "Off";
        case 9: return settings_.flashes ? "On" : "Off";
        case 10: return settings_.unicode ? "On" : "Off";
        case 11: return (settings_.color && !forceNoColor_) ? "On" : "Off";
        case 12: return "(clears scores, progress & save)";
        case 13: return "";
        default: return "";
    }
}

void App::cycleSettingsRow(int row, int delta) {
    auto cycleDifficulty = [&](int d) {
        int v = static_cast<int>(settings_.difficulty) + d;
        v = ((v % 3) + 3) % 3;
        settings_.difficulty = static_cast<Difficulty>(v);
    };
    auto cycleTheme = [&](int d) {
        int v = static_cast<int>(settings_.theme) + d;
        v = ((v % 3) + 3) % 3;
        settings_.theme = static_cast<ThemeKind>(v);
    };
    auto cycleWall = [&](int d) {
        int v = static_cast<int>(settings_.wallStyle) + d;
        v = ((v % 4) + 4) % 4;
        settings_.wallStyle = static_cast<WallStyle>(v);
    };
    switch (row) {
        case 0: cycleDifficulty(delta); break;
        case 6: cycleTheme(delta); break;
        case 7: cycleWall(delta); break;
        case 8: settings_.bell = !settings_.bell; break;
        case 9: settings_.flashes = !settings_.flashes; break;
        case 10: settings_.unicode = !settings_.unicode; break;
        case 11: settings_.color = !settings_.color; break;
        default: break;
    }
    (void)store_.saveSettings(settings_);
    dirty_ = true;
}

void App::activateSettingsRow(int row) {
    switch (row) {
        case 0: cycleSettingsRow(0, 1); break;
        case 1:
            textPurpose_ = TextPurpose::PlayerName;
            textReturn_ = Screen::Settings;
            textInput_ = settings_.playerName;
            screen_ = Screen::TextEntry;
            break;
        case 2:
        case 3:
        case 4:
        case 5: keyCaptureRow_ = row; break;
        case 6: cycleSettingsRow(6, 1); break;
        case 7: cycleSettingsRow(7, 1); break;
        case 8:
        case 9:
        case 10:
        case 11: cycleSettingsRow(row, 1); break;
        case 12:
            confirmAction_ = ConfirmAction::ResetProgress;
            confirmText_ = "Reset all progress? Scores, achievements and your saved run will be cleared.";
            confirmSel_ = 1;
            screen_ = Screen::Confirm;
            break;
        case 13: screen_ = settingsReturn_; break;
        default: break;
    }
    dirty_ = true;
}

void App::handleSettingsKey(const KeyEvent& ev) {
    constexpr int kRows = 14;
    if (keyCaptureRow_ >= 0) {
        if (ev.kind == KeyKind::Escape) {
            keyCaptureRow_ = -1;
            dirty_ = true;
            return;
        }
        std::string name = canonicalKeyName(ev);
        if (name == "Unknown") return;
        switch (keyCaptureRow_) {
            case 2: settings_.dashKey = name; break;
            case 3: settings_.decoyKey = name; break;
            case 4: settings_.wallKey = name; break;
            case 5: settings_.pauseKey = name; break;
            default: break;
        }
        keyCaptureRow_ = -1;
        (void)store_.saveSettings(settings_);
        dirty_ = true;
        return;
    }
    if (isUp(ev)) wrapSelection(settingsSel_, -1, kRows);
    else if (isDown(ev)) wrapSelection(settingsSel_, 1, kRows);
    else if (isLeft(ev)) cycleSettingsRow(settingsSel_, -1);
    else if (isRight(ev)) cycleSettingsRow(settingsSel_, 1);
    else if (ev.kind == KeyKind::Enter) activateSettingsRow(settingsSel_);
    else if (ev.kind == KeyKind::Escape) {
        screen_ = settingsReturn_;
    }
    dirty_ = true;
}

void App::handleTextEntryKey(const KeyEvent& ev) {
    if (ev.kind == KeyKind::Escape) {
        screen_ = textReturn_;
        dirty_ = true;
        return;
    }
    if (ev.kind == KeyKind::Backspace) {
        if (!textInput_.empty()) textInput_.pop_back();
        dirty_ = true;
        return;
    }
    if (ev.kind == KeyKind::Enter) {
        if (textPurpose_ == TextPurpose::Seed) {
            std::uint64_t seed = randomSeed();
            if (!textInput_.empty()) {
                try {
                    seed = static_cast<std::uint64_t>(std::stoull(textInput_));
                } catch (...) {
                    seed = randomSeed();
                }
            }
            currentRunDaily_ = false;
            startNewRun(seed);
        } else {
            settings_.playerName = sanitizeName(textInput_);
            (void)store_.saveSettings(settings_);
            screen_ = textReturn_;
        }
        dirty_ = true;
        return;
    }
    if (ev.kind == KeyKind::Char) {
        if (textPurpose_ == TextPurpose::Seed) {
            if (ev.ch >= '0' && ev.ch <= '9' && textInput_.size() < 19) textInput_.push_back(ev.ch);
        } else if (textInput_.size() < 24) {
            textInput_.push_back(ev.ch);
        }
        dirty_ = true;
    }
}

void App::handleConfirmKey(const KeyEvent& ev) {
    if (isLeft(ev) || isRight(ev) || isUp(ev) || isDown(ev)) {
        confirmSel_ = 1 - confirmSel_;
        dirty_ = true;
        return;
    }
    if (ev.kind == KeyKind::Escape) {
        screen_ = confirmAction_ == ConfirmAction::ResetProgress ? Screen::Settings
                                                                  : (game_ ? Screen::Paused
                                                                             : Screen::Main);
        dirty_ = true;
        return;
    }
    if (ev.kind == KeyKind::Enter) {
        if (confirmSel_ == 0) {
            switch (confirmAction_) {
                case ConfirmAction::QuitToMenu:
                    accountRunOnce();
                    autosaveRun();
                    screen_ = Screen::Main;
                    menuSel_ = 0;
                    break;
                case ConfirmAction::ResetProgress: {
                    (void)store_.clearHighScores();
                    (void)store_.clearRun();
                    progress_ = ProgressData{};
                    (void)store_.saveProgress(progress_);
                    scores_.clear();
                    currentRunDaily_ = false;
                    screen_ = Screen::Settings;
                    break;
                }
                case ConfirmAction::QuitGame: quit_ = true; break;
            }
        } else {
            screen_ = confirmAction_ == ConfirmAction::ResetProgress ? Screen::Settings
                                                                      : Screen::Main;
            if (confirmAction_ == ConfirmAction::QuitToMenu && screen_ == Screen::Main &&
                confirmSel_ == 1) {
                // Declined quit from in-game: return to pause, not the menu.
                if (game_ && game_->phase() == GamePhase::Playing) screen_ = Screen::Paused;
            }
        }
        dirty_ = true;
    }
}

int App::run() {
    std::string error;
    if (!term_.init(error)) {
        std::cerr << "MazeRunner: cannot initialise terminal: " << error << "\n";
        return 1;
    }
    if (startSeed_.has_value()) {
        currentRunDaily_ = false;
        startNewRun(*startSeed_);
    }

    constexpr double kStep = 1.0 / 60.0;
    constexpr double kFrame = 1.0 / 30.0;
    auto lastNow = std::chrono::steady_clock::now();
    auto lastRender = std::chrono::steady_clock::now() - std::chrono::duration<double>(kFrame);
    double accumulator = 0.0;

    while (!quit_) {
        auto now = std::chrono::steady_clock::now();
        double delta = std::chrono::duration<double>(now - lastNow).count();
        lastNow = now;
        delta = std::clamp(delta, 0.0, 0.25);
        elapsed_ += delta;
        toastTimer_ = std::max(0.0, toastTimer_ - delta);

        auto [tw, th] = term_.size();
        bool tooSmall = tw < 60 || th < 20;

        // Drain all pending input.
        while (auto ev = term_.pollKey()) {
            handleKey(*ev);
            if (quit_) break;
        }
        if (quit_) break;

        if (!tooSmall && screen_ == Screen::Playing && game_) {
            accumulator += delta;
            int steps = 0;
            while (accumulator >= kStep && steps < 5) {
                Actions actions = pendingActions_;
                pendingActions_ = Actions{};
                game_->update(kStep, actions);
                accumulator -= kStep;
                ++steps;
                dirty_ = true;
                for (const std::string& msg : game_->drainFeed()) {
                    hudFeed_.push_back(msg);
                    while (hudFeed_.size() > 4) hudFeed_.pop_front();
                }
                if (game_->pendingNote().has_value()) {
                    screen_ = Screen::Note;
                    accumulator = 0.0;
                    break;
                }
                if (game_->phase() == GamePhase::LevelComplete) {
                    recordSeenEnemies();
                    checkAchievements();
                    autosaveRun();
                    screen_ = Screen::LevelComplete;
                    accumulator = 0.0;
                    break;
                }
                if (game_->phase() == GamePhase::GameOver) {
                    handleGameOverTransition();
                    accumulator = 0.0;
                    break;
                }
            }
            if (steps >= 5) accumulator = 0.0;
            checkAchievements();
        } else {
            accumulator = 0.0;
        }

        double sinceRender = std::chrono::duration<double>(now - lastRender).count();
        if (dirty_ || sinceRender >= kFrame) {
            renderFrame();
            lastRender = std::chrono::steady_clock::now();
            dirty_ = false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return 0;
}

} // namespace mr
