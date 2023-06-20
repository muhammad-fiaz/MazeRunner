// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "game/game.hpp"
#include "platform/terminal.hpp"
#include "renderer.hpp"
#include "storage/save.hpp"

namespace mr {

class App {
public:
    App(Terminal& terminal, SaveStore& store, Settings settings, bool forceNoColor,
        std::optional<std::uint64_t> startSeed);
    int run();

private:
    enum class Screen : std::uint8_t {
        Main,
        Playing,
        Paused,
        LevelComplete,
        Upgrade,
        GameOver,
        Settings,
        HighScores,
        Achievements,
        Bestiary,
        HowToPlay,
        About,
        Confirm,
        TextEntry,
        Note
    };
    enum class ConfirmAction : std::uint8_t { QuitToMenu, ResetProgress, QuitGame };
    enum class TextPurpose : std::uint8_t { Seed, PlayerName };

    void handleKey(const KeyEvent& ev);
    void handleMainKey(const KeyEvent& ev);
    void handlePlayingKey(const KeyEvent& ev);
    void handlePausedKey(const KeyEvent& ev);
    void handleSettingsKey(const KeyEvent& ev);
    void handleTextEntryKey(const KeyEvent& ev);
    void handleConfirmKey(const KeyEvent& ev);
    void handleSimpleListKey(const KeyEvent& ev, int count, int& sel);

    void startNewRun(std::uint64_t seed);
    void continueRun();
    void startDailyRun();
    void autosaveRun();
    void accountRunOnce();
    void handleGameOverTransition();
    void recordSeenEnemies();
    void checkAchievements();
    void unlockAchievement(const std::string& id, const std::string& name);
    [[nodiscard]] bool hasContinueSave();
    [[nodiscard]] std::uint64_t dailySeed() const;
    static std::uint64_t randomSeed();

    void renderFrame();
    void drawGame(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawHudPanel(FrameBuffer& frame, int x, int y, int w, int h, const Theme& theme);
    void drawMinimap(FrameBuffer& frame, int x, int y, int w, int h, const Theme& theme);
    void drawCenterPanel(FrameBuffer& frame, int w, int h, const Theme& theme, int panelW,
                         int panelH);
    void drawMainMenu(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawPaused(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawLevelComplete(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawUpgrade(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawGameOver(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawSettings(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawHighScores(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawAchievements(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawBestiary(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawHowToPlay(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawAbout(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawTextEntry(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawNote(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawConfirm(FrameBuffer& frame, int w, int h, const Theme& theme);
    void drawMenuList(FrameBuffer& frame, int x, int y, const std::vector<std::string>& items,
                      int sel, const Theme& theme);
    [[nodiscard]] std::string settingsRowValue(int row) const;
    void cycleSettingsRow(int row, int delta);
    void activateSettingsRow(int row);

    Terminal& term_;
    Renderer renderer_;
    SaveStore& store_;
    Settings settings_;
    bool forceNoColor_ = false;
    std::optional<std::uint64_t> startSeed_;
    ProgressData progress_;
    std::vector<HighScore> scores_;

    Screen screen_ = Screen::Main;
    Screen settingsReturn_ = Screen::Main;
    Screen textReturn_ = Screen::Main;
    int menuSel_ = 0;
    int pauseSel_ = 0;
    int settingsSel_ = 0;
    int upgradeSel_ = 0;
    int gameOverSel_ = 0;
    int confirmSel_ = 1;
    ConfirmAction confirmAction_ = ConfirmAction::QuitToMenu;
    std::string confirmText_;
    TextPurpose textPurpose_ = TextPurpose::Seed;
    std::string textInput_;
    int keyCaptureRow_ = -1;

    std::unique_ptr<Game> game_;
    Actions pendingActions_{};
    std::deque<std::string> hudFeed_;
    std::string toastText_;
    double toastTimer_ = 0.0;
    double elapsed_ = 0.0;
    bool quit_ = false;
    bool runAccounted_ = true;
    bool currentRunDaily_ = false;
    std::uint64_t runSeed_ = 1;
    bool dirty_ = true;
    double lastBellSecond_ = -1.0;
};

} // namespace mr
